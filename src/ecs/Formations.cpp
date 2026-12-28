#include "ecs/Formations.h"

#include <algorithm>
#include <unordered_map>

#include "core/FixedMath.h"
#include "ecs/Combat.h"
#include "ecs/components/Building.h"
#include "ecs/components/Formation.h"
#include "ecs/components/Transform.h"

namespace ECS::Formations {

namespace {

// Between neighbours in a rank: the spacing units keep when standing, so a
// formation arrives without anyone having to shuffle apart.
const Core::Fixed32 kSpacing = Core::Fixed32(7) / Core::Fixed32(10);

int IntSqrtCeil(int n) {
    int r = 0;
    while (r * r < n) ++r;
    return r;
}

struct Slot {
    int rank = 0;        // 0 is the front
    Core::Fixed32 side;  // across the line of march, in spacings from the middle
    Core::Fixed32 back;  // behind the front, in spacings
};

// Ranks of `width`, front to back, each centred.
void Ranks(int count, int width, Core::Fixed32 gap, bool stagger, std::vector<Slot>& out) {
    for (int i = 0; i < count; ++i) {
        const int rank = i / width;
        const int in_rank = std::min(width, count - rank * width);
        const int col = i % width;
        Slot slot;
        slot.rank = rank;
        Core::Fixed32 side = (Core::Fixed32(col * 2 - (in_rank - 1)) / Core::Fixed32(2)) * gap;
        if (stagger && (rank % 2) == 1) side = side + gap / Core::Fixed32(2);
        slot.side = side;
        slot.back = Core::Fixed32(rank) * gap;
        out.push_back(slot);
    }
}

} // namespace

std::vector<std::pair<entt::entity, Components::Vector2D>> Layout(
    const entt::registry& registry, const std::vector<entt::entity>& units,
    Components::Vector2D destination, Core::Formation formation) {
    std::vector<std::pair<entt::entity, Components::Vector2D>> out;

    // Who marches: units, front to back -- hand-to-hand fighters, then those
    // that shoot -- and within each, a fixed order so every machine agrees.
    std::vector<entt::entity> melee;
    std::vector<entt::entity> ranged;
    Core::Fixed32 cx{};
    Core::Fixed32 cy{};
    for (auto unit : units) {
        if (!registry.valid(unit) || registry.all_of<Components::Building>(unit)) continue;
        if (!registry.all_of<Components::Transform>(unit)) continue;
        const auto* rules = Combat::FightingRules(registry, unit);
        if (rules != nullptr && rules->speed.value <= 0) continue;
        const auto& at = registry.get<Components::Transform>(unit).position;
        cx = cx + at.x;
        cy = cy + at.y;
        (rules != nullptr && rules->projectile >= 0 ? ranged : melee).push_back(unit);
    }
    std::sort(melee.begin(), melee.end());
    std::sort(ranged.begin(), ranged.end());
    std::vector<entt::entity> order = melee;
    order.insert(order.end(), ranged.begin(), ranged.end());
    const int n = static_cast<int>(order.size());
    if (n == 0) return out;
    cx = cx / Core::Fixed32(n);
    cy = cy / Core::Fixed32(n);

    // Facing: from where the group is to where it is going. A group already
    // there faces down the screen.
    Core::Fixed32 fx = destination.x - cx;
    Core::Fixed32 fy = destination.y - cy;
    if (Core::FixedMath::Distance(fx, fy) < Core::Fixed32(1) / Core::Fixed32(10)) {
        fx = Core::Fixed32(1);
        fy = Core::Fixed32(1);
    }
    const auto forward = Core::FixedMath::NormalizeAndScale(fx, fy, Core::Fixed32(1));
    const Components::Vector2D across{Core::Fixed32(0) - forward.y, forward.x};

    // Fighters and shooters are ranked apart: the fighters' ranks first, the
    // shooters' starting a rank behind the last of them, never sharing one.
    auto ranked = [&](Core::Fixed32 gap, bool stagger, std::vector<Slot>& out) {
        const int width = std::max(1, IntSqrtCeil(n * 2));
        const int fighters = static_cast<int>(melee.size());
        Ranks(fighters, width, gap, stagger, out);
        std::vector<Slot> rear;
        Ranks(n - fighters, width, gap, stagger, rear);
        const int behind = fighters == 0 ? 0 : (fighters + width - 1) / width;
        for (auto slot : rear) {
            slot.rank += behind;
            slot.back = slot.back + Core::Fixed32(behind) * gap;
            out.push_back(slot);
        }
    };

    std::vector<Slot> slots;
    switch (formation) {
    case Core::Formation::Line:
        ranked(kSpacing, false, slots);
        break;
    case Core::Formation::Staggered:
        ranked(kSpacing * Core::Fixed32(2), true, slots);
        break;
    case Core::Formation::Flank: {
        // Two halves, a gap between them as wide as half the group's front.
        const int left = (n + 1) / 2;
        const int width = std::max(1, IntSqrtCeil(left));
        std::vector<Slot> half;
        Ranks(left, width, kSpacing, false, half);
        const Core::Fixed32 apart = Core::Fixed32(width) * kSpacing;
        for (auto s : half) { s.side = s.side - apart; slots.push_back(s); }
        half.clear();
        Ranks(n - left, width, kSpacing, false, half);
        for (auto s : half) { s.side = s.side + apart; slots.push_back(s); }
        break;
    }
    case Core::Formation::Box: {
        // Round the outside of a square first -- the fighters, who come first
        // in the order -- then filling in from the middle out.
        const int side = std::max(2, IntSqrtCeil(n));
        std::vector<Slot> ring;
        std::vector<Slot> inner;
        for (int r = 0; r < side; ++r) {
            for (int c = 0; c < side; ++c) {
                Slot s;
                s.rank = r;
                s.side = (Core::Fixed32(c * 2 - (side - 1)) / Core::Fixed32(2)) * kSpacing;
                s.back = Core::Fixed32(r) * kSpacing;
                const bool edge = r == 0 || c == 0 || r == side - 1 || c == side - 1;
                (edge ? ring : inner).push_back(s);
            }
        }
        slots = ring;
        slots.insert(slots.end(), inner.begin(), inner.end());
        slots.resize(static_cast<size_t>(n));
        break;
    }
    }

    // Each class's places handed out by where its units stand, so none cuts
    // across the rest on the way: those furthest forward to the front rank,
    // and along each rank from one side to the other.
    auto deal = [&](size_t first, size_t last) {
        struct Placed {
            entt::entity unit;
            Core::Fixed32 ahead;
            Core::Fixed32 side;
        };
        std::vector<Placed> placed;
        for (size_t i = first; i < last; ++i) {
            const auto& at = registry.get<Components::Transform>(order[i]).position;
            const Core::Fixed32 dx = at.x - cx, dy = at.y - cy;
            placed.push_back({order[i], dx * forward.x + dy * forward.y, dx * across.x + dy * across.y});
        }
        std::sort(placed.begin(), placed.end(), [](const Placed& a, const Placed& b) {
            return a.ahead != b.ahead ? a.ahead > b.ahead : a.unit < b.unit;
        });
        std::vector<size_t> seats;
        for (size_t i = first; i < last; ++i) seats.push_back(i);
        std::stable_sort(seats.begin(), seats.end(), [&](size_t a, size_t b) {
            return slots[a].rank != slots[b].rank ? slots[a].rank < slots[b].rank : slots[a].side < slots[b].side;
        });
        for (size_t k = 0; k < seats.size();) {
            size_t end = k;
            while (end < seats.size() && slots[seats[end]].rank == slots[seats[k]].rank) ++end;
            std::sort(placed.begin() + static_cast<std::ptrdiff_t>(k), placed.begin() + static_cast<std::ptrdiff_t>(end),
                      [](const Placed& a, const Placed& b) { return a.side != b.side ? a.side < b.side : a.unit < b.unit; });
            for (size_t j = k; j < end; ++j) {
                const Slot& s = slots[seats[j]];
                out.emplace_back(placed[j].unit, Components::Vector2D{
                    destination.x + across.x * s.side - forward.x * s.back,
                    destination.y + across.y * s.side - forward.y * s.back});
            }
            k = end;
        }
    };
    deal(0, melee.size());
    deal(melee.size(), static_cast<size_t>(n));
    return out;
}

// Runtime membership index per formation group so Lock, Leave, Disband and
// Members stay O(group_size) instead of scanning every unit in formation.
// Looked up only by group ID (never iterated), so determinism is preserved.
struct GroupIndex {
    std::unordered_map<uint32_t, std::vector<entt::entity>> by_group;
    bool hydrated = false;
};

GroupIndex& EnsureIndex(entt::registry& registry) {
    auto* idx = registry.ctx().find<GroupIndex>();
    if (idx == nullptr) idx = &registry.ctx().emplace<GroupIndex>();
    if (!idx->hydrated) {
        idx->by_group.clear();
        auto members = registry.view<const Components::InFormation>();
        for (auto e : members) {
            idx->by_group[members.get<const Components::InFormation>(e).group].push_back(e);
        }
        for (auto& [g, list] : idx->by_group) {
            (void)g;
            std::sort(list.begin(), list.end());
        }
        idx->hydrated = true;
    }
    return *idx;
}

void Lock(entt::registry& registry, const std::vector<entt::entity>& units, Core::Formation formation) {
    for (entt::entity unit : units) Leave(registry, unit);
    auto* groups = registry.ctx().find<Groups>();
    if (groups == nullptr) groups = &registry.ctx().emplace<Groups>();
    const uint32_t group = groups->next++;
    GroupIndex& idx = EnsureIndex(registry);
    auto& list = idx.by_group[group];
    list.clear();
    list.reserve(units.size());
    for (entt::entity unit : units) {
        if (registry.valid(unit)) {
            registry.emplace_or_replace<Components::InFormation>(unit, group, formation);
            list.push_back(unit);
        }
    }
    std::sort(list.begin(), list.end());
    list.erase(std::unique(list.begin(), list.end()), list.end());
    if (list.size() <= 1) {
        for (entt::entity e : list) registry.remove<Components::InFormation>(e);
        idx.by_group.erase(group);
    }
}

void Disband(entt::registry& registry, const std::vector<entt::entity>& units) {
    std::vector<uint32_t> groups;
    for (entt::entity unit : units) {
        if (const auto* in = registry.try_get<Components::InFormation>(unit)) groups.push_back(in->group);
    }
    if (groups.empty()) return;
    std::sort(groups.begin(), groups.end());
    groups.erase(std::unique(groups.begin(), groups.end()), groups.end());
    GroupIndex& idx = EnsureIndex(registry);
    for (uint32_t g : groups) {
        auto it = idx.by_group.find(g);
        if (it == idx.by_group.end()) continue;
        for (entt::entity e : it->second) {
            if (registry.valid(e)) registry.remove<Components::InFormation>(e);
        }
        idx.by_group.erase(it);
    }
}

void Leave(entt::registry& registry, entt::entity unit) {
    const auto* in = registry.try_get<Components::InFormation>(unit);
    if (in == nullptr) return;
    const uint32_t group = in->group;
    registry.remove<Components::InFormation>(unit);
    GroupIndex& idx = EnsureIndex(registry);
    auto it = idx.by_group.find(group);
    if (it == idx.by_group.end()) return;
    auto& list = it->second;
    auto pos = std::lower_bound(list.begin(), list.end(), unit);
    if (pos != list.end() && *pos == unit) list.erase(pos);
    // Drop any dead/stale entries while checking if only one survivor remains.
    list.erase(std::remove_if(list.begin(), list.end(),
                              [&](entt::entity e) {
                                  if (!registry.valid(e)) return true;
                                  const auto* f = registry.try_get<Components::InFormation>(e);
                                  return f == nullptr || f->group != group;
                              }),
               list.end());
    if (list.size() <= 1) {
        if (list.size() == 1) registry.remove<Components::InFormation>(list.front());
        idx.by_group.erase(it);
    }
}

std::vector<entt::entity> Members(const entt::registry& registry, entt::entity unit) {
    const auto* in = registry.try_get<Components::InFormation>(unit);
    if (in == nullptr) return {unit};
    std::vector<entt::entity> out;
    if (const auto* idx = registry.ctx().find<GroupIndex>(); idx != nullptr && idx->hydrated) {
        auto it = idx->by_group.find(in->group);
        if (it != idx->by_group.end()) {
            out.reserve(it->second.size());
            for (entt::entity e : it->second) {
                if (!registry.valid(e) || !registry.all_of<Components::Transform>(e)) continue;
                const auto* f = registry.try_get<Components::InFormation>(e);
                if (f != nullptr && f->group == in->group) out.push_back(e);
            }
            return out;
        }
    }
    auto members = registry.view<const Components::InFormation, const Components::Transform>();
    for (auto e : members) {
        if (members.get<const Components::InFormation>(e).group == in->group) out.push_back(e);
    }
    std::sort(out.begin(), out.end());
    return out;
}

} // namespace ECS::Formations
