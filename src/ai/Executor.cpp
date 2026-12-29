#include "ai/Executor.h"

#include <algorithm>

#include "ai/Catalog.h"
#include "ai/Economy.h"
#include "ai/Facts.h"
#include "ai/Military.h"
#include "ai/Navy.h"
#include "ai/Relics.h"
#include "ai/Scouting.h"
#include "ai/Things.h"
#include "core/FixedMath.h"
#include "core/Rules.h"
#include "ecs/Buildings.h"
#include "ecs/Events.h"
#include "ecs/Players.h"
#include "ecs/Population.h"
#include "ecs/Production.h"
#include "ecs/Techs.h"
#include "ecs/components/Building.h"
#include "ecs/components/Health.h"
#include "ecs/components/Identity.h"
#include "ecs/components/Owner.h"
#include "ecs/components/ProductionQueue.h"
#include "ecs/components/Transform.h"
#include "ecs/components/Worker.h"

namespace AI::Executor {

namespace {

namespace R = Core::Rules;

int Sn(const Turn& turn, Lang::SN sn) { return turn.mind->sn[static_cast<size_t>(sn)]; }

// How far past the town's size (sn-maximum-town-size) from the Town Center a
// blow still counts as struck in the town, in tiles.
constexpr int kTownMargin = 4;

void MarkBusy(Census& census, entt::entity building) {
    for (Census::Site& site : census.buildings) {
        if (site.entity == building) site.idle = false;
    }
}

// What the event log says happened since the brain last looked: blows
// struck in its town by an enemy.
void News(Turn& turn) {
    const ECS::Events::Log* log = ECS::Events::Read(*turn.registry);
    if (log == nullptr) return;
    Brain& brain = *turn.brain;
    const uint64_t since = brain.events_tick;
    brain.events_tick = log->tick;
    // Tribute given to the player, for players-tribute and its memory.
    for (const ECS::Events::Event& e : log->events) {
        if (e.tick <= since || e.kind != ECS::Events::Kind::Tribute || e.player != turn.player) continue;
        if (e.from >= Core::kMaxPlayers || e.id < 0 || e.id > 3) continue;
        const auto r = static_cast<size_t>(Core::Rules::StockpileOf(e.id));
        turn.mind->tribute[e.from][r] += e.amount;
        turn.mind->tribute_memory[e.from][r] += e.amount;
    }
    // Blows from an ally: enough of them and, unless teams are locked, the
    // player turns on it.
    for (const ECS::Events::Event& e : log->events) {
        if (e.tick <= since || e.kind != ECS::Events::Kind::Struck || e.player != turn.player) continue;
        if (!turn.registry->valid(e.other)) continue;
        const auto* attacker = turn.registry->try_get<ECS::Components::Owner>(e.other);
        if (attacker == nullptr) continue;
        const Core::PlayerId p = attacker->player_id;
        if (p == turn.player || p == Core::PLAYER_GAIA || p >= Core::kMaxPlayers) continue;
        if (Facts::StanceToward(turn, p) != Lang::Stance::Ally) continue;
        int& hits = brain.ally_hits[p];
        ++hits;
        if (hits < Sn(turn, Lang::SN::HitsBeforeAllianceChange)) continue;
        if (turn.setup == nullptr || turn.setup->lock_teams) continue;
        hits = 0;
        Give(*turn.registry, *turn.grid,
             Core::DiplomacyCommand{p, Facts::DiplomacyStance(static_cast<int>(Lang::Stance::Enemy)), turn.player});
        turn.mind->stance[p] = static_cast<uint8_t>(Lang::Stance::Enemy);
    }
    if (turn.census->town_center == entt::null) return;
    const entt::registry& registry = *turn.registry;
    const Core::Fixed32 town(std::max(8, Sn(turn, Lang::SN::MaximumTownSize)) + kTownMargin);
    for (const ECS::Events::Event& e : log->events) {
        if (e.tick <= since || e.kind != ECS::Events::Kind::Struck) continue;
        if (!registry.valid(e.subject) || !registry.valid(e.other)) continue;
        const auto* victim = registry.try_get<ECS::Components::Owner>(e.subject);
        const auto* attacker = registry.try_get<ECS::Components::Owner>(e.other);
        if (victim == nullptr || attacker == nullptr || victim->player_id != turn.player) continue;
        const Core::PlayerId p = attacker->player_id;
        const bool in_town =
            Core::FixedMath::Distance(e.at.x - turn.census->home.x, e.at.y - turn.census->home.y) <= town;
        if (p != turn.player && p < Core::kMaxPlayers) turn.census->strikes.push_back({e.subject, e.other, e.at, in_town});
        if (p == turn.player || p == Core::PLAYER_GAIA || p >= Core::kMaxPlayers) continue;
        brain.struck_by_player = true;
        if (!in_town) continue;
        brain.town_struck_ms = turn.now_ms;
        brain.intruder = e.other;
    }
}

} // namespace

void Refresh(Turn& turn) {
    Census& c = *turn.census;
    if (const ECS::Players::Player* seat = ECS::Players::Find(*turn.registry, turn.player)) {
        for (int r = 0; r < 4; ++r) c.stock[r] = ECS::Players::Stock(*seat, static_cast<Core::ResourceType>(r));
    }
    c.population = ECS::Population::Used(*turn.registry, turn.player);
    c.capacity = ECS::Population::Capacity(*turn.registry, turn.player);
}

bool Train(Turn& turn, int slot) {
    const R::UnitRules* rules = ECS::Players::UnitOf(*turn.registry, turn.player, slot);
    if (rules == nullptr) return false;
    // The same criteria as the can-train fact.
    if (!Things::Affords(*turn.census, *turn.mind, rules->costs, rules->cost_count, false)) return false;
    if (!ECS::Population::HasRoom(*turn.registry, turn.player, ECS::Population::CostOf(*rules))) return false;
    const entt::entity at = Things::IdleAt(*turn.census, rules->train_loc);
    if (at == entt::null) return false;
    Give(*turn.registry, *turn.grid, Core::TrainCommand{at, slot, turn.player});
    MarkBusy(*turn.census, at);
    if (turn.world != nullptr) {
        Counts& own = turn.world->all[turn.player];
        const int form = rules->cls == 4 ? 83 : turn.world->form_of[turn.player][static_cast<size_t>(slot)];
        ++own.units_total[static_cast<size_t>(form)];
        ++own.unit_total;
    }
    Refresh(turn);
    return true;
}

bool Research(Turn& turn, int tech) {
    const R::TechRules* rules = R::Tech(tech);
    if (rules == nullptr || !ECS::Techs::Available(*turn.registry, turn.player, tech)) return false;
    int count = 0;
    const R::Cost* costs = Things::TechCosts(*turn.registry, turn.player, tech, count);
    if (costs == nullptr || !Things::Affords(*turn.census, *turn.mind, costs, count, false)) return false;
    const entt::entity at = Things::IdleAt(*turn.census, rules->location);
    if (at == entt::null) return false;
    Give(*turn.registry, *turn.grid, Core::ResearchCommand{at, tech, turn.player});
    MarkBusy(*turn.census, at);
    Refresh(turn);
    return true;
}

bool Build(Turn& turn, int slot, bool forward) {
    const R::UnitRules* rules = ECS::Players::UnitOf(*turn.registry, turn.player, slot);
    if (rules == nullptr) return false;
    if (!Things::Affords(*turn.census, *turn.mind, rules->costs, rules->cost_count, false)) return false;
    if (!Economy::Build(turn, slot, forward)) return false;
    Refresh(turn);
    return true;
}

void AttackNow(Turn& turn) { Military::AttackNow(turn); }

bool Delete(Turn& turn, int thing, bool building) {
    // Deletes exactly one of the given type: the newest.
    const Things::Line line = Things::LineOf(Lang::Things()[thing], turn.world->seats[turn.player].civ);
    if (line.count == 0) return false;
    const entt::registry& registry = *turn.registry;
    entt::entity pick = entt::null;
    auto view = registry.view<const ECS::Components::Identity, const ECS::Components::Owner,
                              const ECS::Components::Health>();
    for (auto e : view) {
        if (view.get<const ECS::Components::Owner>(e).player_id != turn.player) continue;
        if (registry.all_of<ECS::Components::Building>(e) != building) continue;
        if (view.get<const ECS::Components::Health>(e).current_hp <= 0) continue;
        int form = turn.world->form_of[turn.player][static_cast<size_t>(view.get<const ECS::Components::Identity>(e).unit_id)];
        if (const auto* w = registry.try_get<ECS::Components::Worker>(e); w != nullptr && w->gatherer < 0) form = 83;
        bool fits = false;
        for (int i = 0; i < line.count; ++i) {
            if ((line.member < 0 || i == line.member) && line.ids[i] == form) fits = true;
        }
        if (fits && (pick == entt::null || e > pick)) pick = e;
    }
    if (pick == entt::null) return false;
    Give(*turn.registry, *turn.grid, Core::DeleteCommand{pick, turn.player});
    Prune(*turn.registry, *turn.census);
    Refresh(turn);
    return true;
}

void Resign(Turn& turn) {
    if (turn.brain->resigned) return;
    turn.brain->resigned = true;
    Give(*turn.registry, *turn.grid, Core::ResignCommand{turn.player});
    Prune(*turn.registry, *turn.census);
}

// Large-scale macro management for Total War population limits (>200).
// Preserves original AI rules untouched for classic limits (<=200), while
// scaling town footprint, housing, multi-TC villager boom, production
// infrastructure and parallel batch recruitment for 2000-10000 unit battles.
void ScaleTotalWar(Turn& turn) {
    if (turn.setup == nullptr || turn.setup->population_limit <= 200) return;
    entt::registry& registry = *turn.registry;
    Census& c = *turn.census;
    if (c.town_center == entt::null) return;
    const int pop_limit = turn.setup->population_limit;

    // 1. Expand town size dynamically as the city grows so Placement::Site
    // never runs out of space on 512x512 and 1024x1024 maps.
    const int map_cap = std::max(32, std::min(96, turn.grid->GetWidth() / 3));
    const int desired_town = std::clamp(28 + static_cast<int>(c.buildings.size()) / 2, 28, map_cap);
    int& max_town = turn.mind->sn[static_cast<size_t>(Lang::SN::MaximumTownSize)];
    if (max_town < desired_town) max_town = desired_town;

    // 2. Proactive housing buffer: build up to 3 Houses per pass when room runs low.
    const int house_id = Catalog::House(registry, turn.player);
    const int headroom_buffer = std::clamp(pop_limit / 20, 20, 120);
    if (house_id >= 0 && c.capacity < pop_limit && c.capacity - c.population < headroom_buffer) {
        for (int i = 0; i < 3; ++i) {
            if (!Build(turn, house_id, false)) break;
        }
    }

    // 3. Large-scale villager boom & multiple Town Centers (Castle/Imperial).
    const int villager_id = Catalog::Villager(registry, turn.player);
    const R::UnitRules* vill_rules = villager_id >= 0 ? ECS::Players::UnitOf(registry, turn.player, villager_id) : nullptr;
    const int target_villagers = std::clamp(pop_limit / 5, 80, 350);
    if (vill_rules != nullptr) {
        if (c.age >= 2) {
            const int target_tcs = std::clamp(pop_limit / 400, 3, 10);
            if (c.Count(vill_rules->train_loc, false) < target_tcs) {
                // Find the buildable Town Center button unit whose placed unit matches train_loc.
                const ECS::Players::Player* seat = ECS::Players::Find(registry, turn.player);
                if (seat != nullptr) {
                    for (int u = 0; u < static_cast<int>(seat->units.size()); ++u) {
                        if (Catalog::Buildable(registry, turn.player, u) &&
                            ECS::Buildings::PlacedUnit(u) == vill_rules->train_loc) {
                            Build(turn, u, false);
                            break;
                        }
                    }
                }
            }
        }
        // The scripts advance at their own civilian thresholds. Leave the
        // Town Center's queue to drain then: can-research requires it idle.
        // Otherwise the Total War villager target keeps it busy for hours.
        static constexpr const char* kAgeThresholds[] = {
            "civ-dark-rush", "civ-dark", "civ-feudal",
        };
        int age_threshold = 0;
        const int next_age = ECS::Techs::NextAgeTech(registry, turn.player);
        const bool age_ready = c.age >= 0 && c.age < 3 && next_age >= 0 &&
            Script::Constant(*turn.program, kAgeThresholds[c.age], age_threshold) &&
            static_cast<int>(c.villagers.size()) >= age_threshold &&
            ECS::Techs::Available(registry, turn.player, next_age) &&
            [&] {
                // Only while the age can actually be paid for (escrow
                // included, which the scripts fill for it). Holding the queue
                // without the price froze villager production for good: a
                // Feudal AI short of food stayed at its civ-feudal count all
                // game, so it could never earn the Castle Age's price.
                int count = 0;
                const R::Cost* costs = Things::TechCosts(registry, turn.player, next_age, count);
                return costs != nullptr && Things::Affords(c, *turn.mind, costs, count, true);
            }();
        if (!age_ready && static_cast<int>(c.villagers.size()) < target_villagers) {
            std::vector<entt::entity> tcs;
            for (const Census::Site& s : c.buildings) {
                if (!s.complete || s.unit_id != vill_rules->train_loc) continue;
                const auto* q = registry.try_get<ECS::Components::ProductionQueue>(s.entity);
                if (q == nullptr || q->count < 3) tcs.push_back(s.entity);
            }
            if (!tcs.empty()) {
                const entt::entity first = tcs.front();
                tcs.erase(tcs.begin());
                const int batch = std::min<int>(static_cast<int>(tcs.size() + 1) * 2,
                                                std::max(1, target_villagers - static_cast<int>(c.villagers.size())));
                const int queued = ECS::Production::EnqueueBatch(registry, first, tcs, villager_id, turn.player,
                                                                 std::min(batch, 10), true);
                if (queued > 0) Refresh(turn);
            }
        }
    }

    // 4. Scale farms to feed hundreds of villagers & armies.
    const int farm_id = Catalog::Farm(registry, turn.player);
    if (farm_id >= 0 && c.idle_farms == 0 && c.stock[static_cast<int>(Core::ResourceType::Wood)] >= 180) {
        const int max_farms = std::max(16, target_villagers / 2);
        if (c.Count(farm_id, false) < max_farms) {
            for (int i = 0; i < 2; ++i) {
                if (!Build(turn, farm_id, false)) break;
            }
        }
    }

    // 5. Scale military production infrastructure & parallel batch recruitment
    // across all Barracks, Archery Ranges, Stables, Siege Workshops and Castles.
    if (c.age < 1 || static_cast<int>(c.villagers.size()) < 20) return;
    const std::vector<int> mil_buildings = Catalog::MilitaryBuildings(registry, turn.player);
    const int target_each = std::clamp(pop_limit / 200, 3, 18);
    int built_this_pass = 0;
    for (int b_slot : mil_buildings) {
        if (built_this_pass >= 2) break;
        const int placed = ECS::Buildings::PlacedUnit(b_slot);
        if (c.Count(placed, false) >= target_each) continue;
        // Reserve modest food/wood so villager boom is never starved.
        if (c.stock[static_cast<int>(Core::ResourceType::Wood)] < 260) continue;
        if (Build(turn, b_slot, false)) ++built_this_pass;
    }

    // Parallel mass training across every ready military building type.
    if (c.population >= c.capacity) return;
    std::vector<int> seen_types;
    for (const Census::Site& s : c.buildings) {
        if (!s.complete) continue;
        if (std::find(seen_types.begin(), seen_types.end(), s.unit_id) != seen_types.end()) continue;
        seen_types.push_back(s.unit_id);
        const int unit_id = Catalog::BestUnitAt(registry, turn.player, s.unit_id, true);
        if (unit_id < 0) continue;
        std::vector<entt::entity> ready;
        for (const Census::Site& other : c.buildings) {
            if (!other.complete || other.unit_id != s.unit_id) continue;
            const auto* q = registry.try_get<ECS::Components::ProductionQueue>(other.entity);
            if (q == nullptr || q->count < 8) ready.push_back(other.entity);
        }
        if (ready.empty()) continue;
        const entt::entity first = ready.front();
        ready.erase(ready.begin());
        const int batch = std::clamp(static_cast<int>(ready.size() + 1) * 2, 1, 20);
        const int queued = ECS::Production::EnqueueBatch(registry, first, ready, unit_id, turn.player, batch, true);
        if (queued > 0) Refresh(turn);
    }
}

void Run(Turn& turn) {
    // The rules' own orders this pass may have taken things out.
    Prune(*turn.registry, *turn.census);
    News(turn);
    Economy::Run(turn);
    ScaleTotalWar(turn);
    Scouting::Claim(turn);
    Relics::Run(turn);
    Military::Run(turn);
    Navy::Run(turn);
    Scouting::Run(turn);
}

} // namespace AI::Executor
