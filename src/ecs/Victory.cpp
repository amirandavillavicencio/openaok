#include "ecs/Victory.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <set>
#include <vector>
#include "nlohmann/json.hpp"

#include "core/ConfigManager.h"
#include "core/Rules.h"
#include "ecs/Buildings.h"
#include "ecs/Combat.h"
#include "ecs/Diplomacy.h"
#include "ecs/Events.h"
#include "ecs/Mortality.h"
#include "ecs/Score.h"
#include "ecs/BuildingGeometry.h"
#include "ecs/Timeline.h"
#include "ecs/Vision.h"
#include "ecs/components/Building.h"
#include "ecs/components/Health.h"
#include "ecs/components/Garrison.h"
#include "ecs/components/Identity.h"
#include "ecs/components/Mortal.h"
#include "ecs/components/Owner.h"
#include "ecs/components/Relic.h"
#include "ecs/components/Transform.h"

namespace ECS::Victory {

namespace {

namespace R = Core::Rules;

using Core::kYearMs;

// How often standing is taken.
constexpr int32_t kCheckMs = 1000;
// What does not keep a player alive, by dat class: trade carts and cogs,
// transport and fishing ships, farms, fish traps, gates and walls (the
// lobby's LANGUAGE.DLL 30568). Relics are Gaia's.
constexpr int kExempt[] = {
    27,   // wall
    39,   // gate
    2,    // trade cog
    19,   // trade cart
    20,   // transport ship
    21,   // fishing ship
    49,   // farm, fish trap
};

bool Exempt(int cls) {
    for (int c : kExempt) {
        if (c == cls) return true;
    }
    return false;
}

// Takes everything `player` has off the map, in a fixed order so every
// machine does the same: its buildings come down and its units die.
void Eliminate(entt::registry& registry, Physics::Grid& grid, Core::PlayerId player) {
    std::vector<entt::entity> owned;
    auto view = registry.view<Components::Owner>();
    for (auto e : view) {
        if (view.get<Components::Owner>(e).player_id == player) owned.push_back(e);
    }
    std::sort(owned.begin(), owned.end());
    for (auto e : owned) {
        if (!registry.valid(e)) continue;
        if (registry.all_of<Components::Building>(e)) {
            Buildings::Destroy(registry, grid, e);
        } else if (const auto* health = registry.try_get<Components::Health>(e);
                   health != nullptr && health->current_hp > 0) {
            Mortality::Kill(registry, grid, e);
        }
    }
}

// Whether two players win together: allied each way, both with allied
// victory chosen -- team-mates from the lobby, or allies made in play.
bool OneSide(const entt::registry& registry, Core::PlayerId a, Core::PlayerId b) {
    return Diplomacy::SharesVictory(registry, a, b);
}

Core::PlayerId OwnerOf(const entt::registry& registry, entt::entity e) {
    const auto* owner = registry.try_get<Components::Owner>(e);
    return owner != nullptr ? owner->player_id : Core::PLAYER_GAIA;
}

bool Eligible(const State& state, Core::PlayerId p) {
    return p > 0 && p < Core::kMaxPlayers && state.setup.players[p].active && !state.outcome.Defeated(p);
}

bool Living(const entt::registry& registry, entt::entity e) {
    const auto* health = registry.try_get<Components::Health>(e);
    return health != nullptr && health->current_hp > 0 && !registry.all_of<Components::Dying>(e);
}

// Who still has something standing: a living unit or building, the exempt
// ones aside -- a unit sheltering in a building or aboard a transport among
// them, out of the world as it is.
uint16_t Standing(const entt::registry& registry) {
    uint16_t alive = 0;
    auto all = registry.view<const Components::Identity, const Components::Owner>();
    for (auto e : all) {
        const Core::PlayerId p = all.get<const Components::Owner>(e).player_id;
        if (p == Core::PLAYER_GAIA || p >= Core::kMaxPlayers || ((alive >> p) & 1u)) continue;
        if (!Living(registry, e)) continue;
        const auto* aboard = registry.try_get<Components::Garrisoned>(e);
        if (aboard != nullptr) {
            if (!registry.valid(aboard->building) || !Combat::Alive(registry, aboard->building)) continue;
        } else if (!Combat::Alive(registry, e)) {
            continue;
        }
        const auto* rules = R::Unit(all.get<const Components::Identity>(e).unit_id);
        if (rules != nullptr && Exempt(rules->cls)) continue;
        alive |= static_cast<uint16_t>(1u << p);
    }
    return alive;
}

// Diagnostic output is deliberately outside deterministic/save state. Every
// decision is flushed to disk; a process failure does not lose its cause.
void Audit(const entt::registry& registry, const State& state, const char* reason, Core::PlayerId candidate) {
    try {
        const auto* score = registry.ctx().find<Score::Table>();
        nlohmann::json entry = {{"reason", reason}, {"candidate", candidate},
            {"clock_ms", score ? score->clock_ms : 0}, {"seed", state.setup.seed},
            {"map", state.setup.map_script}, {"size", state.setup.map_size},
            {"population", state.setup.population_limit}, {"condition", static_cast<int>(state.setup.victory)},
            {"infinite_resources", state.setup.infinite_resources}, {"fast_economy", state.setup.fast_economy},
            {"all_techs", state.setup.all_techs}, {"starting_age", state.setup.starting_age},
            {"lock_teams", state.setup.lock_teams}, {"cheats", state.setup.cheats},
            {"wonder_years", Core::VictoryYears(state.setup, true)}, {"relic_years", Core::VictoryYears(state.setup, false)},
            {"regicide", state.setup.regicide}, {"death_match", state.setup.death_match},
            {"over", state.outcome.over}, {"winners", state.outcome.winners},
            {"defeated", state.outcome.defeated}, {"standing", Standing(registry)},
            {"score_goal", state.goal.score}, {"time_goal", state.goal.time},
            {"relic_holder", state.outcome.relic_holder}, {"relic_ms", state.outcome.relic_ms}};
        entry["condition_entities"] = nlohmann::json::array();
        auto identities = registry.view<const Components::Identity>();
        for (auto e : identities) {
            const auto id = identities.get<const Components::Identity>(e).unit_id;
            if (id != state.king_id && id != state.relic_id && id != state.wonder_id) continue;
            const auto* hp = registry.try_get<Components::Health>(e);
            const auto* inside = registry.try_get<Components::Garrisoned>(e);
            const auto* building = registry.try_get<Components::Building>(e);
            entry["condition_entities"].push_back({{"entity", static_cast<uint32_t>(e)},
                {"unit", id}, {"owner", OwnerOf(registry, e)}, {"hp", hp ? hp->current_hp : -1},
                {"dying", registry.all_of<Components::Dying>(e)}, {"has_transform", registry.all_of<Components::Transform>(e)},
                {"holder", inside ? static_cast<uint32_t>(inside->building) : static_cast<uint32_t>(entt::null)},
                {"holder_alive", inside && Combat::Alive(registry, inside->building)},
                {"building_state", building ? static_cast<int>(building->state) : -1}});
        }
        entry["relic_inventories"] = nlohmann::json::array();
        auto shrines = registry.view<const Components::RelicShrine>();
        for (auto e : shrines) {
            nlohmann::json inventory = nlohmann::json::array();
            for (auto relic : shrines.get<const Components::RelicShrine>(e).relics) {
                const auto* id = registry.try_get<Components::Identity>(relic);
                inventory.push_back({{"entity", static_cast<uint32_t>(relic)},
                    {"valid_relic", id && id->unit_id == state.relic_id},
                    {"on_ground", registry.all_of<Components::Transform>(relic)}});
            }
            entry["relic_inventories"].push_back({{"holder", static_cast<uint32_t>(e)},
                {"owner", OwnerOf(registry, e)}, {"alive", Combat::Alive(registry, e)}, {"entries", inventory}});
        }
        int owned[Core::kMaxPlayers] = {}, live[Core::kMaxPlayers] = {};
        auto entities = registry.view<const Components::Owner>();
        for (auto e : entities) {
            const auto p = entities.get<const Components::Owner>(e).player_id;
            if (p >= Core::kMaxPlayers) continue;
            ++owned[p];
            if (Living(registry, e)) ++live[p];
        }
        entry["players"] = nlohmann::json::array();
        for (Core::PlayerId p = 1; p < Core::kMaxPlayers; ++p) {
            nlohmann::json sides = nlohmann::json::array();
            for (Core::PlayerId q = 1; q < Core::kMaxPlayers; ++q) sides.push_back(OneSide(registry, p, q));
            entry["players"].push_back({{"id", p}, {"active", state.setup.players[p].active},
                {"computer", state.setup.players[p].computer}, {"team", state.setup.players[p].team},
                {"king", HasKing(registry, p)}, {"owned_entities", owned[p]}, {"living_entities", live[p]},
                {"score", Score::Of(registry, p) ? Score::Of(registry, p)->total : 0},
                {"wonder_ms", state.outcome.wonder_ms[p]}, {"shares_victory", sides}});
        }
        const char* path = std::getenv("AOE_VICTORY_LOG");
        std::ofstream log(path && *path ? path : "victory-audit.jsonl", std::ios::app);
        log << entry.dump() << '\n';
        log.flush();
        if (!log) std::fprintf(stderr, "[Victory] Cannot persist audit log\n");
    } catch (const std::exception& error) {
        std::fprintf(stderr, "[Victory] Audit error: %s\n", error.what());
    }
}

// The seats with a finished Wonder standing, a bit each.
uint16_t WonderHolders(const entt::registry& registry, const State& state) {
    if (state.wonder_id < 0) return 0;
    uint16_t holders = 0;
    auto buildings = registry.view<const Components::Building, const Components::Identity>();
    for (auto b : buildings) {
        if (buildings.get<const Components::Identity>(b).unit_id != state.wonder_id) continue;
        if (buildings.get<const Components::Building>(b).state != Components::BuildingState::Complete) continue;
        if (!Combat::Alive(registry, b)) continue;
        const Core::PlayerId p = OwnerOf(registry, b);
        if (Eligible(state, p)) holders |= static_cast<uint16_t>(1u << p);
    }
    return holders;
}

// Counts down every seat's Wonder: started when it has a finished one,
// stopped when it has none left. The seat whose count has run out first, or
// none.
Core::PlayerId CountWonders(const entt::registry& registry, State& state, int32_t dt) {
    Outcome& o = state.outcome;
    const uint16_t holders = WonderHolders(registry, state);
    Core::PlayerId first = 0;
    for (int p = 1; p < Core::kMaxPlayers; ++p) {
        const auto seat = static_cast<Core::PlayerId>(p);
        if (!((holders >> p) & 1u)) {
            o.wonders &= static_cast<uint16_t>(~(1u << p));
            o.wonder_ms[p] = 0;
            continue;
        }
        if (!o.CountingWonder(seat)) {
            o.wonders |= static_cast<uint16_t>(1u << p);
            o.wonder_ms[p] = Core::VictoryYears(state.setup, true) * kYearMs;
        }
        o.wonder_ms[p] -= dt;
        if (o.wonder_ms[p] <= 0 && (first == 0 || o.wonder_ms[p] < o.wonder_ms[first])) first = seat;
    }
    return first;
}

// The player whose side holds every relic on the map in its monasteries, or
// none.
Core::PlayerId RelicHolder(entt::registry& registry, const State& state) {
    if (state.relic_id < 0) return 0;
    std::set<entt::entity> held;
    std::vector<Core::PlayerId> holders;
    Core::PlayerId holder = 0;
    auto shrines = registry.view<const Components::RelicShrine>();
    for (auto s : shrines) {
        const auto& shrine = shrines.get<const Components::RelicShrine>(s);
        if (shrine.relics.empty()) continue;
        const Core::PlayerId p = OwnerOf(registry, s);
        if (!Eligible(state, p) || !Combat::Alive(registry, s)) continue;
        for (auto other : holders) if (!OneSide(registry, other, p)) return 0;
        holders.push_back(p);
        if (holder == 0) holder = p;
        for (auto relic : shrine.relics) {
            const auto* id = registry.try_get<Components::Identity>(relic);
            if (id != nullptr && id->unit_id == state.relic_id &&
                !registry.all_of<Components::Transform>(relic)) held.insert(relic);
        }
    }
    // Counted only when some are held: with none, nobody holds them all.
    if (held.empty()) return 0;
    // Authoritative count: cached totals must never authorize a terminal
    // decision after creation, destruction, load, or scenario replacement.
    int total = 0;
    auto relics = registry.view<const Components::Identity>();
    for (auto e : relics) {
        if (relics.get<const Components::Identity>(e).unit_id == state.relic_id) ++total;
    }
    return static_cast<int>(held.size()) == total ? holder : 0;
}

// The players still in the game, in seat order.
std::vector<Core::PlayerId> StillIn(const entt::registry& registry, const State& state) {
    std::vector<Core::PlayerId> in;
    const uint16_t standing = Standing(registry);
    for (int p = 1; p < Core::kMaxPlayers; ++p) {
        const auto player = static_cast<Core::PlayerId>(p);
        if (Eligible(state, player) && ((standing >> p) & 1u)) in.push_back(player);
    }
    return in;
}

int32_t TotalOf(const entt::registry& registry, Core::PlayerId player) {
    const Score::Sheet* sheet = Score::Of(registry, player);
    return sheet != nullptr ? sheet->total : 0;
}

// A score game: the first player still in, in seat order, whose score has
// reached the goal's; or none.
Core::PlayerId Scored(const entt::registry& registry, const State& state) {
    if (state.goal.score <= 0) return 0;
    for (Core::PlayerId p : StillIn(registry, state)) {
        if (TotalOf(registry, p) >= state.goal.score) return p;
    }
    return 0;
}

// The player still in with the highest score, the lower seat on a tie.
Core::PlayerId Highest(const entt::registry& registry, const State& state) {
    Core::PlayerId best = 0;
    int32_t best_score = 0;
    for (Core::PlayerId p : StillIn(registry, state)) {
        const int32_t score = TotalOf(registry, p);
        if (best == 0 || score > best_score) {
            best = p;
            best_score = score;
        }
    }
    return best;
}

// The relics `player`'s side holds: in its Monasteries and carried by its
// Monks.
int RelicsOfSide(const entt::registry& registry, Core::PlayerId player) {
    std::set<entt::entity> held;
    const auto* state = registry.ctx().find<State>();
    if (state == nullptr) return 0;
    auto add = [&](entt::entity relic) {
        const auto* id = registry.try_get<Components::Identity>(relic);
        if (id && id->unit_id == state->relic_id && !registry.all_of<Components::Transform>(relic)) held.insert(relic);
    };
    auto shrines = registry.view<const Components::RelicShrine, const Components::Owner>();
    for (auto e : shrines) {
        const auto owner = shrines.get<const Components::Owner>(e).player_id;
        if (Eligible(*state, owner) && OneSide(registry, player, owner) && Combat::Alive(registry, e)) {
            for (auto relic : shrines.get<const Components::RelicShrine>(e).relics) add(relic);
        }
    }
    auto bearers = registry.view<const Components::RelicBearer, const Components::Owner>();
    for (auto e : bearers) {
        const auto owner = bearers.get<const Components::Owner>(e).player_id;
        if (Eligible(*state, owner) && OneSide(registry, player, owner) && Living(registry, e)) {
            add(bearers.get<const Components::RelicBearer>(e).relic);
        }
    }
    return static_cast<int>(held.size());
}

// A custom game: the first player still in, in seat order, whose side meets
// the goal's conditions, every one of them or any, as the goal asks; or
// none. Conquest is met when nobody else is left off the side.
Core::PlayerId Custom(const entt::registry& registry, const State& state) {
    const Goal& g = state.goal;
    const std::vector<Core::PlayerId> in = StillIn(registry, state);
    for (Core::PlayerId p : in) {
        int asked = 0, met = 0;
        if (g.conquest) {
            ++asked;
            bool alone = true;
            for (Core::PlayerId q : in) alone = alone && OneSide(registry, p, q);
            met += alone ? 1 : 0;
        }
        if (g.relics > 0) {
            ++asked;
            met += RelicsOfSide(registry, p) >= g.relics ? 1 : 0;
        }
        if (g.explored > 0) {
            ++asked;
            bool explored = false;
            for (Core::PlayerId q : in) {
                if (!OneSide(registry, p, q)) continue;
                const Score::Sheet* sheet = Score::Of(registry, q);
                explored = explored || (sheet != nullptr && sheet->map_explored >= g.explored);
            }
            met += explored ? 1 : 0;
        }
        if (asked > 0 && (g.all ? met == asked : met > 0)) return p;
    }
    return 0;
}

// Counts down the relics: started when a side takes them all, reset when
// another side takes them or they are lost; passed between players of one
// side, the count goes on. True once it has run out.
bool CountRelics(const entt::registry& registry, Core::PlayerId holder, Core::PlayerId& counted, int32_t& left,
                 int years, int32_t dt) {
    if (holder == 0) {
        counted = 0;
        left = 0;
        return false;
    }
    if (holder != counted) {
        if (counted == 0 || !OneSide(registry, holder, counted)) left = years * kYearMs;
        counted = holder;
    }
    left -= dt;
    return left <= 0;
}

// Out of the game other than by resigning: the bit, the news, and the event
// on the player's history.
void Out(entt::registry& registry, State& state, Core::PlayerId player, const char* reason = "no-standing-entities") {
    Audit(registry, state, reason, player);
    state.outcome.defeated |= static_cast<uint16_t>(1u << player);
    Events::Emit(registry, {.kind = Events::Kind::Defeated, .player = player});
    const auto* score = registry.ctx().find<Score::Table>();
    Timeline::Defeated(registry, player, score != nullptr ? score->clock_ms : 0);
}

void Win(entt::registry& registry, State& state, Core::PlayerId side_of, const char* reason = "explicit-command") {
    if (state.outcome.over || !Eligible(state, side_of)) return;
    Audit(registry, state, reason, side_of);
    std::printf("[Victory] winner-side=%u reason=%s mode=%s condition=%d\n",
                static_cast<unsigned>(side_of), reason,
                state.setup.regicide ? "regicide" : state.setup.death_match ? "deathmatch" : "random-map",
                static_cast<int>(state.setup.victory));
    state.outcome.over = true;
    for (int p = 1; p < Core::kMaxPlayers; ++p) {
        if (!state.setup.players[p].active) continue;
        const auto player = static_cast<Core::PlayerId>(p);
        if (OneSide(registry, side_of, player) && !state.outcome.Defeated(player)) {
            state.outcome.winners |= static_cast<uint16_t>(1u << p);
            Events::Emit(registry, {.kind = Events::Kind::Won, .player = player});
        } else if (!state.outcome.Defeated(player)) {
            Out(registry, state, player, "opponent-victory");
        }
    }
    Audit(registry, state, "outcome", side_of);
}

} // namespace

void SetGoal(entt::registry& registry, const Goal& goal) {
    if (State* state = registry.ctx().find<State>()) state->goal = goal;
}

void Snapshot(const entt::registry& registry, const char* reason) {
    if (const auto* state = registry.ctx().find<State>()) Audit(registry, *state, reason, 0);
}

void Setup(entt::registry& registry, const Core::GameSetup& setup) {
    State state;
    state.setup = setup;
    state.check_ms = kCheckMs;
    auto& cfg = Core::ConfigManager::Get();
    state.wonder_id = cfg.GetUnitIdByName("WNDR");
    state.relic_id = cfg.GetUnitIdByName("RELIC");
    state.king_id = cfg.GetUnitIdByName(setup.regicide_king);
    // A lobby's time limit or score; a scenario's goal replaces it (SetGoal).
    state.goal.time = setup.victory_time;
    state.goal.score = setup.victory_score;
    registry.ctx().insert_or_assign(state);
    Audit(registry, state, "setup", 0);
}

bool HasKing(const entt::registry& registry, Core::PlayerId player) {
    const State* state = registry.ctx().find<State>();
    if (state == nullptr || state->king_id < 0) return false;
    // Kings always have Health, so including Health skips trees/resources.
    auto kings = registry.view<const Components::Identity, const Components::Owner,
                               const Components::Health>();
    for (auto k : kings) {
        if (kings.get<const Components::Identity>(k).unit_id != state->king_id) continue;
        if (kings.get<const Components::Owner>(k).player_id != player) continue;
        // A sheltered unit has no Transform, so Combat::Alive cannot be used
        // on it. Its holder being alive does not make a dead King alive.
        if (kings.get<const Components::Health>(k).current_hp <= 0 ||
            registry.all_of<Components::Dying>(k)) continue;
        if (const auto* inside = registry.try_get<Components::Garrisoned>(k)) {
            if (registry.valid(inside->building) && Combat::Alive(registry, inside->building)) return true;
            continue;
        }
        if (Combat::Alive(registry, k)) return true;
    }
    return false;
}

void Begun(entt::registry& registry, entt::entity site) {
    const State* state = registry.ctx().find<State>();
    const auto* identity = registry.try_get<Components::Identity>(site);
    const auto* at = registry.try_get<Components::Transform>(site);
    if (state == nullptr || identity == nullptr || at == nullptr || identity->unit_id != state->wonder_id) {
        return;
    }
    Buildings::ForEachFootprintTile(identity->unit_id, Physics::TileOf(at->position.x),
                                    Physics::TileOf(at->position.y), [&](int x, int y) {
        for (Core::PlayerId player = 1; player < Core::kMaxPlayers; ++player) {
            Vision::Explore(registry, player, x, y, 0);
        }
    });
}

void Win(entt::registry& registry, Core::PlayerId player) {
    State* state = registry.ctx().find<State>();
    if (state == nullptr || state->outcome.over || !Eligible(*state, player)) {
        return;
    }
    Win(registry, *state, player);
}

void Update(entt::registry& registry, Physics::Grid& grid, int32_t dt_ms) {
    State* state = registry.ctx().find<State>();
    if (state == nullptr || state->outcome.over) return;
    if (const auto* score = registry.ctx().find<Score::Table>(); score && score->clock_ms > 0 && score->clock_ms % 60000 == 0) {
        Audit(registry, *state, "periodic", 0);
    }

    // Regicide: a player without its King is out, and everything it has goes.
    if (state->setup.regicide) {
        for (int p = 1; p < Core::kMaxPlayers; ++p) {
            const auto player = static_cast<Core::PlayerId>(p);
            if (!state->setup.players[p].active || state->outcome.Defeated(player)) continue;
            if (HasKing(registry, player)) continue;
            std::printf("[Victory] player=%u eliminated: no living owned king\n", static_cast<unsigned>(player));
            Out(registry, *state, player, "missing-living-king");
            Eliminate(registry, grid, player);
        }
    }

    // Wonders and relics count every tick; standing is taken once a second.
    if (state->setup.victory == Core::VictoryKind::Standard) {
        if (const Core::PlayerId wonder = CountWonders(registry, *state, dt_ms); wonder != 0) {
            Win(registry, *state, wonder, "wonder-countdown");
            return;
        }
        const Core::PlayerId relics = RelicHolder(registry, *state);
        if (CountRelics(registry, relics, state->outcome.relic_holder, state->outcome.relic_ms,
                        Core::VictoryYears(state->setup, false), dt_ms)) {
            Win(registry, *state, relics, "relic-countdown");
            return;
        }
    }

    // A scenario's own goal: a score reached, the highest score at its time
    // limit, or its custom conditions met.
    switch (state->setup.victory) {
    case Core::VictoryKind::Score:
        if (const Core::PlayerId p = Scored(registry, *state); p != 0) {
            Win(registry, *state, p, "score-goal");
            return;
        }
        break;
    case Core::VictoryKind::TimeLimit: {
        const auto* score = registry.ctx().find<Score::Table>();
        const int64_t limit = static_cast<int64_t>(state->goal.time) * kYearMs / 10;
        if (score != nullptr && state->goal.time > 0 && score->clock_ms >= limit) {
            if (const Core::PlayerId p = Highest(registry, *state); p != 0) {
                Win(registry, *state, p, "time-limit");
            } else {
                state->outcome.over = true;
                Audit(registry, *state, "time-limit-no-eligible-winner", 0);
            }
            return;
        }
        break;
    }
    case Core::VictoryKind::Custom:
        if (const Core::PlayerId p = Custom(registry, *state); p != 0) {
            Win(registry, *state, p, "custom-goal");
            return;
        }
        break;
    default:
        break;
    }

    state->check_ms -= dt_ms;
    if (state->check_ms > 0) return;
    state->check_ms = kCheckMs;
    const uint16_t alive = Standing(registry);
    std::vector<Core::PlayerId> left;
    for (int p = 1; p < Core::kMaxPlayers; ++p) {
        if (!state->setup.players[p].active) continue;
        const auto player = static_cast<Core::PlayerId>(p);
        if (state->outcome.Defeated(player)) continue;
        if (!((alive >> p) & 1u)) {
            Out(registry, *state, player);
            continue;
        }
        left.push_back(player);
    }
    // One side left -- every player still standing winning with every other,
    // allied each way with allied victory -- has won. None at all: nobody has.
    if (left.empty()) {
        state->outcome.over = true;
        Audit(registry, *state, "no-surviving-sides", 0);
        return;
    }
    bool one_side = true;
    for (size_t i = 0; i < left.size() && one_side; ++i) {
        for (size_t j = i + 1; j < left.size() && one_side; ++j) {
            one_side = OneSide(registry, left[i], left[j]);
        }
    }
    // A game one player began alone is not won by being the last standing;
    // its triggers end it.
    int seated = 0;
    for (int p = 1; p < Core::kMaxPlayers; ++p) seated += state->setup.players[p].active ? 1 : 0;
    if (one_side && seated > 1) Win(registry, *state, left.back(), "last-surviving-side");
}

void Resign(entt::registry& registry, Physics::Grid& grid, Core::PlayerId player) {
    State* state = registry.ctx().find<State>();
    if (state == nullptr || state->outcome.over || !Eligible(*state, player)) return;
    Audit(registry, *state, "resign-command", player);
    state->outcome.defeated |= static_cast<uint16_t>(1u << player);
    Events::Emit(registry, {.kind = Events::Kind::Defeated, .player = player});
    // Its buildings come down and its units die.
    Eliminate(registry, grid, player);
}

void Declare(entt::registry& registry, uint16_t winners) {
    State* state = registry.ctx().find<State>();
    if (state == nullptr || state->outcome.over || winners == 0) return;
    uint16_t eligible = 0;
    for (Core::PlayerId p = 1; p < Core::kMaxPlayers; ++p) {
        if (Eligible(*state, p)) eligible |= static_cast<uint16_t>(1u << p);
    }
    winners &= eligible;
    if (winners == 0) {
        Audit(registry, *state, "rejected-invalid-scenario-winners", 0);
        return;
    }
    Audit(registry, *state, "scenario-declaration", 0);
    state->outcome.over = true;
    for (int p = 1; p < Core::kMaxPlayers; ++p) {
        if (!state->setup.players[p].active) continue;
        const auto player = static_cast<Core::PlayerId>(p);
        if (state->outcome.Defeated(player)) continue;
        bool wins = false;
        for (int q = 1; q < Core::kMaxPlayers && !wins; ++q) {
            wins = ((winners >> q) & 1u) != 0 && OneSide(registry, static_cast<Core::PlayerId>(q), player);
        }
        if (wins) {
            state->outcome.winners |= static_cast<uint16_t>(1u << p);
            Events::Emit(registry, {.kind = Events::Kind::Won, .player = player});
        } else {
            Out(registry, *state, player, "scenario-defeat");
        }
    }
    Audit(registry, *state, "scenario-outcome", 0);
}

const Outcome* Read(const entt::registry& registry) {
    const State* state = registry.ctx().find<State>();
    return state != nullptr ? &state->outcome : nullptr;
}

} // namespace ECS::Victory
