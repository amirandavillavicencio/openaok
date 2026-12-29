#include "verify/Harness.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "core/Command.h"
#include "core/ConfigManager.h"
#include "core/GameSetup.h"
#include "core/Rules.h"
#include "ecs/Buildings.h"
#include "ecs/Mortality.h"
#include "ecs/Orders.h"
#include "ecs/Players.h"
#include "ecs/Population.h"
#include "ecs/Production.h"
#include "ecs/ScenarioWorld.h"
#include "ecs/Simulation.h"
#include "ecs/components/Building.h"
#include "ecs/components/Health.h"
#include "ecs/components/Identity.h"
#include "ecs/components/Mortal.h"
#include "ecs/components/Owner.h"
#include "ecs/components/Resource.h"
#include "ecs/components/Transform.h"
#include "ecs/components/Worker.h"

namespace Verify {

namespace {

namespace C = ECS::Components;

constexpr int kTicksPerSecond = 1000 / 16;
// What each source is cut down to before the villager starts: far below the
// map's figure, so that gathering several times it is quick to prove.
constexpr int kSmall = 4;
constexpr int kSeconds = 300;

enum class Source { Gold, Stone, Wood, Berries, Fish, Farm, Sheep, Deer, Boar };

const char* NameOf(Source s) {
    switch (s) {
    case Source::Gold: return "gold";
    case Source::Stone: return "stone";
    case Source::Wood: return "wood";
    case Source::Berries: return "berries";
    case Source::Fish: return "fish";
    case Source::Farm: return "farm";
    case Source::Sheep: return "sheep";
    case Source::Deer: return "deer";
    case Source::Boar: return "boar";
    }
    return "?";
}

Core::ResourceType TypeOf(Source s) {
    switch (s) {
    case Source::Gold: return Core::ResourceType::Gold;
    case Source::Stone: return Core::ResourceType::Stone;
    case Source::Wood: return Core::ResourceType::Wood;
    default: return Core::ResourceType::Food;
    }
}

struct Outcome {
    bool set_up = false;
    bool source_alive = false;  // the source entity still stands
    int source_amount = 0;      // what it holds at the end
    int deposited = 0;          // reached the stockpile
    int carried = 0;            // still in the villager's hands
};

// The nearest natural source of `type` to `from`: no hit points, no building.
entt::entity Nearest(entt::registry& reg, Core::ResourceType type, const C::Vector2D& from, int unit_class) {
    entt::entity best = entt::null;
    int best_d2 = 1 << 30;
    auto res = reg.view<C::Resource, C::Identity, C::Transform>();
    for (auto e : res) {
        if (res.get<C::Resource>(e).type != type) continue;
        if (reg.any_of<C::Health, C::Building, C::Corpse>(e)) continue;
        const Core::Rules::UnitRules* rules = Core::Rules::Unit(res.get<C::Identity>(e).unit_id);
        if (rules == nullptr || rules->cls != unit_class) continue;
        const auto& p = res.get<C::Transform>(e).position;
        const int dx = (p.x - from.x).ToInt();
        const int dy = (p.y - from.y).ToInt();
        const int d2 = dx * dx + dy * dy;
        if (d2 < best_d2) {
            best_d2 = d2;
            best = e;
        }
    }
    return best;
}

Outcome Run(Source source, bool infinite) {
    Outcome out;
    Core::GameSetup setup = Core::DefaultSetup();
    setup.seed = 1;
    setup.infinite_resources = infinite;
    ECS::Simulation sim;
    sim.Init(setup);
    auto& reg = sim.GetRegistry();
    auto& grid = sim.GetGrid();
    const auto& cfg = Core::ConfigManager::Get();
    ECS::Players::Player* p1 = ECS::Players::Find(reg, 1);
    if (p1 == nullptr || sim.player_starts.empty()) return out;

    entt::entity villager = entt::null;
    auto workers = reg.view<C::Worker, C::Owner, C::Transform>();
    for (auto e : workers) {
        if (workers.get<C::Owner>(e).player_id == 1) {
            villager = e;
            break;
        }
    }
    if (villager == entt::null) return out;
    const C::Vector2D from = reg.get<C::Transform>(villager).position;
    const auto& start = sim.player_starts[0];

    auto open_tile = [&]() {
        for (int radius = 3; radius <= 8; ++radius) {
            for (int dy = -radius; dy <= radius; ++dy) {
                for (int dx = -radius; dx <= radius; ++dx) {
                    if (std::abs(dx) != radius && std::abs(dy) != radius) continue;
                    const int x = start.first + dx;
                    const int y = start.second + dy;
                    if (grid.InBounds(x, y) && grid.IsWalkable(x, y))
                        return C::Vector2D{Core::Fixed32(x), Core::Fixed32(y)};
                }
            }
        }
        return C::Vector2D{};
    };

    entt::entity node = entt::null;
    if (source == Source::Farm) {
        node = ECS::Buildings::Place(reg, grid, cfg.GetUnitIdByName("FARM"), 1, start.first + 4, start.second + 4, true);
    } else if (source == Source::Fish) {
        // Shore fish is villager-gatherable. Put one on an open tile near the
        // Town Center so this check measures gathering, not coastal routing.
        for (int radius = 3; radius <= 8 && node == entt::null; ++radius) {
            for (int dy = -radius; dy <= radius && node == entt::null; ++dy) {
                for (int dx = -radius; dx <= radius && node == entt::null; ++dx) {
                    if (std::abs(dx) != radius && std::abs(dy) != radius) continue;
                    const int x = start.first + dx;
                    const int y = start.second + dy;
                    if (!grid.InBounds(x, y) || !grid.IsWalkable(x, y)) continue;
                    node = ECS::ScenarioWorld::Place(reg, grid, cfg.GetUnitIdByName("FISHS"),
                                                     Core::PLAYER_GAIA,
                                                     {Core::Fixed32(x), Core::Fixed32(y)}, {}, 0);
                }
            }
        }
    } else if (source == Source::Sheep || source == Source::Deer || source == Source::Boar) {
        const char* animal = source == Source::Sheep ? "SHEEPG" : source == Source::Deer ? "DEER" : "BOAR";
        node = ECS::ScenarioWorld::Place(reg, grid, cfg.GetUnitIdByName(animal), Core::PLAYER_GAIA,
                                         open_tile(), {}, 0);
    } else {
        const int unit_class = source == Source::Gold ? 32 : source == Source::Stone ? 8
                             : source == Source::Wood ? 15 : source == Source::Berries ? 7 : 33;
        node = Nearest(reg, TypeOf(source), from, unit_class);
    }
    if (node == entt::null || !reg.valid(node)) return out;
    if (source != Source::Sheep && source != Source::Deer && source != Source::Boar) {
        reg.get<C::Resource>(node).current_amount = kSmall;
    }

    const Core::ResourceType type = TypeOf(source);
    const int slot = static_cast<int>(type);
    const int stock_before = ECS::Players::Stock(*p1, type);
    if (source == Source::Deer || source == Source::Boar) {
        // Predators on the generated map are outside this carcass check.
        // Keep its hunter alive long enough to exercise the resource path.
        if (auto* health = reg.try_get<C::Health>(villager)) {
            health->current_hp = 1000000;
            health->max_hp = 1000000;
        }
    }
    ECS::Orders::Execute(reg, grid, Core::GatherCommand{villager, node, 1});
    // Deer and boar flee from a villager. Kill the placed animal after the
    // gather order so the test measures the lasting carcass resource, without
    // turning five minutes of path chasing into a navigation test.
    if (source == Source::Deer || source == Source::Boar) ECS::Mortality::Kill(reg, grid, node);
    // A short fixed-seed carcass run avoids unrelated predators on the random
    // map killing the worker while still gathering well beyond four units.
    const int seconds = source == Source::Deer || source == Source::Boar ? 60 : kSeconds;
    for (int t = 0; t < seconds * kTicksPerSecond; ++t) {
        sim.Update(16);
        // A hunted animal is killed first; its carcass is the source from then on.
        if ((source == Source::Sheep || source == Source::Deer || source == Source::Boar) &&
            !reg.valid(node) && reg.valid(villager)) {
            const entt::entity carcass = reg.get<C::Worker>(villager).target_resource;
            if (reg.valid(carcass) && reg.all_of<C::Corpse, C::Resource>(carcass)) {
                node = carcass;
                reg.get<C::Resource>(node).current_amount = kSmall;
            }
        }
    }
    out.set_up = reg.valid(villager);
    if (!out.set_up) return out;
    out.source_alive = reg.valid(node) && reg.all_of<C::Resource>(node);
    out.source_amount = out.source_alive ? reg.get<C::Resource>(node).current_amount : 0;
    out.deposited = ECS::Players::Stock(*p1, type) - stock_before;
    out.carried = reg.get<C::Worker>(villager).carried[slot];
    return out;
}

// The price of a villager is what it always was after an eternal harvest.
bool PriceKept() {
    Core::GameSetup setup = Core::DefaultSetup();
    setup.infinite_resources = true;
    ECS::Simulation sim;
    sim.Init(setup);
    auto& reg = sim.GetRegistry();
    auto& grid = sim.GetGrid();
    const auto& cfg = Core::ConfigManager::Get();
    const int tc_id = cfg.GetUnitIdByName("RTWC");
    const int villager_id = cfg.GetUnitIdByName("VMBAS");
    ECS::Players::Player* p1 = ECS::Players::Find(reg, 1);
    if (p1 == nullptr) return false;
    entt::entity tc = entt::null;
    auto view = reg.view<const C::Building, const C::Identity, const C::Owner>();
    for (auto e : view) {
        if (view.get<const C::Owner>(e).player_id == 1 && view.get<const C::Identity>(e).unit_id == tc_id) tc = e;
    }
    const auto* rules = ECS::Players::UnitOf(reg, 1, villager_id);
    if (tc == entt::null || rules == nullptr) return false;
    int food_price = 0;
    for (int i = 0; i < rules->cost_count; ++i) {
        if (rules->costs[i].paid && rules->costs[i].resource == 0) food_price += rules->costs[i].amount;
    }
    const int before = ECS::Players::Stock(*p1, Core::ResourceType::Food);
    ECS::Orders::Execute(reg, grid, Core::TrainCommand{tc, villager_id, 1, {}, 1});
    const int after = ECS::Players::Stock(*p1, Core::ResourceType::Food);
    return food_price > 0 && before - after == food_price;
}

} // namespace

// Inexhaustible natural resources (Total War's "Recursos inagotables"): every
// kind of source -- gold and stone mines, trees, berry bushes, farms and a
// hunted carcass -- is cut to a few units and worked for minutes. With the
// option the source stands with its amount unchanged while many times that
// amount reaches the stockpile by the ordinary walk to a drop site; without it
// the same source runs dry. Prices are untouched. Prints "inexhaustible=".
bool CheckInexhaustible() {
    const char* verdict = "ok";
    static char why[160];
    for (Source s : {Source::Gold, Source::Stone, Source::Wood, Source::Berries, Source::Fish,
                     Source::Farm, Source::Sheep, Source::Deer, Source::Boar}) {
        const Outcome inf = Run(s, true);
        const Outcome fin = Run(s, false);
        std::printf("inexhaustible-%s infinite: alive=%d amount=%d deposited=%d carried=%d | finite: alive=%d amount=%d deposited=%d\n",
                    NameOf(s), inf.source_alive, inf.source_amount, inf.deposited, inf.carried,
                    fin.source_alive, fin.source_amount, fin.deposited);
        if (!inf.set_up || !fin.set_up) {
            std::snprintf(why, sizeof why, "%s: world could not be set up", NameOf(s));
            verdict = why;
        } else if (!inf.source_alive || inf.source_amount != kSmall) {
            std::snprintf(why, sizeof why, "%s: inexhaustible source was depleted or removed", NameOf(s));
            verdict = why;
        } else if (inf.deposited < 3 * kSmall) {
            std::snprintf(why, sizeof why, "%s: gathering did not continue past the source's amount", NameOf(s));
            verdict = why;
        } else if (fin.source_alive && fin.source_amount > 0) {
            std::snprintf(why, sizeof why, "%s: finite source did not run dry", NameOf(s));
            verdict = why;
        }
        if (std::strcmp(verdict, "ok") != 0) break;
    }
    if (std::strcmp(verdict, "ok") == 0 && !PriceKept()) verdict = "a villager's price changed";
    std::printf("inexhaustible=%s\n", verdict);
    return std::strcmp(verdict, "ok") == 0;
}

} // namespace Verify
