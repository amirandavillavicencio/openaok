#include "verify/Harness.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <variant>
#include <vector>

#include "core/Command.h"
#include "core/ConfigManager.h"
#include "core/GameSetup.h"
#include "core/Profile.h"
#include "ecs/Orders.h"
#include "ecs/Players.h"
#include "ecs/Population.h"
#include "ecs/Production.h"
#include "ecs/ScenarioWorld.h"
#include "ecs/Simulation.h"
#include "ecs/components/Building.h"
#include "ecs/components/Identity.h"
#include "ecs/components/Owner.h"
#include "ecs/components/ProductionQueue.h"
#include "ecs/components/Resource.h"
#include "ecs/components/Transform.h"
#include "ecs/components/Worker.h"
#include "net/Wire.h"
#include "pathfinding/Pathfinder.h"
#include "save/Save.h"

namespace Verify {

namespace {

bool HasPopLimit(int value) {
    for (int limit : Core::kPopulationLimits) {
        if (limit == value) return true;
    }
    return false;
}

bool HasMapSize(int tiles) {
    for (const Core::MapSize& size : Core::kMapSizes) {
        if (size.tiles == tiles) return true;
    }
    return false;
}

bool HasSpeed(int percent) {
    for (int s : Core::Profile::kGameSpeedPercent) {
        if (s == percent) return true;
    }
    return false;
}

entt::entity FirstBuildingOf(const entt::registry& reg, Core::PlayerId player, int unit_id) {
    auto view = reg.view<const ECS::Components::Building, const ECS::Components::Identity,
                         const ECS::Components::Owner>();
    for (auto e : view) {
        if (view.get<const ECS::Components::Owner>(e).player_id == player &&
            view.get<const ECS::Components::Identity>(e).unit_id == unit_id &&
            view.get<const ECS::Components::Building>(e).state == ECS::Components::BuildingState::Complete) {
            return e;
        }
    }
    return entt::null;
}

} // namespace

// Verifies the Total War additions while keeping classic options intact:
// - population limits (classic 25..200 plus 2000, 5000, 10000),
// - game speeds (classic 100/150/200 plus 300/500/1000),
// - giant maps (512x512 and 1024x1024, generation and >256-tile routing),
// - mass recruitment batches (10, 50, 100) respecting resources & pop cap,
// - infinite resources and fast economy (off by default, serialized cleanly).
bool CheckTotalWar() {
    const char* verdict = "ok";

    // 1. Population limits, map sizes, speeds and default setup flags.
    for (int n : {25, 50, 75, 100, 125, 150, 175, 200, 2000, 5000, 10000}) {
        if (!HasPopLimit(n)) verdict = "a required population limit is missing";
    }
    for (int t : {120, 144, 168, 200, 220, 240, 512, 1024}) {
        if (!HasMapSize(t)) verdict = "a required map size is missing";
    }
    for (int s : {100, 150, 200, 300, 500, 1000}) {
        if (!HasSpeed(s)) verdict = "a required game speed is missing";
    }
    const Core::GameSetup defaults = Core::DefaultSetup();
    if (defaults.infinite_resources || defaults.fast_economy) {
        verdict = "economy options are not off by default";
    }

    // 2. Wire round-trip for giant map, 10000 pop, economy flags and batch TrainCommand.
    if (std::strcmp(verdict, "ok") == 0) {
        Core::GameSetup sent = defaults;
        sent.map_size = 1024;
        sent.population_limit = 10000;
        sent.infinite_resources = true;
        sent.fast_economy = true;
        Net::Wire::Writer w;
        Net::Wire::Write(w, sent);
        Core::Command cmd = Core::TrainCommand{static_cast<entt::entity>(42), 83, 1, {}, 100};
        Net::Wire::Write(w, cmd);
        Net::Wire::Reader r(w.bytes);
        Core::GameSetup got;
        Core::Command got_cmd;
        if (!Net::Wire::Read(r, got) || !Net::Wire::Read(r, got_cmd) || !r.ok) {
            verdict = "wire serialization failed for Total War fields";
        } else if (got.map_size != 1024 || got.population_limit != 10000 ||
                   !got.infinite_resources || !got.fast_economy) {
            verdict = "GameSetup Total War fields changed on the wire";
        } else if (const auto* tc = std::get_if<Core::TrainCommand>(&got_cmd);
                   tc == nullptr || tc->count != 100) {
            verdict = "TrainCommand batch count changed on the wire";
        }
    }

    // 3. Mass recruitment in batches of 10, 50 and 100 respecting resources and population.
    if (std::strcmp(verdict, "ok") == 0) {
        Core::GameSetup setup = Core::DefaultSetup();
        setup.population_limit = 2000;
        ECS::Simulation sim;
        sim.Init(setup);
        auto& reg = sim.GetRegistry();
        auto& grid = sim.GetGrid();
        const auto& cfg = Core::ConfigManager::Get();
        const int tc_id = cfg.GetUnitIdByName("RTWC");
        const int house_id = cfg.GetUnitIdByName("HOUS");
        const int villager_id = cfg.GetUnitIdByName("VMBAS");
        const entt::entity tc = FirstBuildingOf(reg, 1, tc_id);
        ECS::Players::Player* p1 = ECS::Players::Find(reg, 1);
        if (tc == entt::null || p1 == nullptr || house_id < 0 || villager_id < 0) {
            verdict = "failed to set up mass recruitment world";
        } else {
            const auto& start = sim.player_starts[0];
            // Add 4 houses -> capacity 25 (TC 5 + 4*5 = 25).
            for (int i = 0; i < 4; ++i) {
                ECS::ScenarioWorld::Place(reg, grid, house_id, 1,
                                          {Core::Fixed32(start.first - 14 + i * 4),
                                           Core::Fixed32(start.second + 8)},
                                          {}, 0);
            }
            ECS::Players::AddStock(*p1, Core::ResourceType::Food, 10000);
            const int cap = ECS::Population::Capacity(reg, 1);
            const int used = ECS::Population::Used(reg, 1);
            const int expected_room = std::max(0, cap - used);
            // Request batch of 50 -> must cap at available population headroom.
            ECS::Orders::Execute(reg, grid, Core::TrainCommand{tc, villager_id, 1, {}, 50});
            const int queued_after_pop = ECS::Population::Queued(reg, 1);
            if (queued_after_pop != expected_room) {
                verdict = "mass recruitment did not respect population capacity";
            } else {
                // Cancel all, expand capacity past 150, set exact food for 10 villagers,
                // request batch of 100 -> must cap at resources (10).
                ECS::Production::Abandon(reg, tc);
                for (int i = 0; i < 30; ++i) {
                    ECS::ScenarioWorld::Place(reg, grid, house_id, 1,
                                              {Core::Fixed32(start.first - 24 + (i % 10) * 4),
                                               Core::Fixed32(start.second + 14 + (i / 10) * 4)},
                                              {}, 0);
                }
                const int stock_now = ECS::Players::Stock(*p1, Core::ResourceType::Food);
                ECS::Players::AddStock(*p1, Core::ResourceType::Food, 500 - stock_now);
                ECS::Orders::Execute(reg, grid, Core::TrainCommand{tc, villager_id, 1, {}, 100});
                const int queued_after_res = ECS::Population::Queued(reg, 1);
                if (queued_after_res != 10) {
                    verdict = "mass recruitment did not respect available resources";
                } else {
                    // Give plenty of food and request a batch of 100 -> queues 100.
                    ECS::Production::Abandon(reg, tc);
                    ECS::Players::AddStock(*p1, Core::ResourceType::Food, 10000);
                    ECS::Orders::Execute(reg, grid, Core::TrainCommand{tc, villager_id, 1, {}, 100});
                    if (ECS::Population::Queued(reg, 1) != 100) {
                        verdict = "mass recruitment could not queue a batch of 100";
                    }
                }
            }
        }
    }

    // 4. Infinite resources & fast economy simulation + save setup round-trip.
    if (std::strcmp(verdict, "ok") == 0) {
        auto run_gather = [](bool infinite, bool fast, int& node_delta, int& food_gained) {
            Core::GameSetup setup = Core::DefaultSetup();
            setup.infinite_resources = infinite;
            setup.fast_economy = fast;
            ECS::Simulation sim;
            sim.Init(setup);
            auto& reg = sim.GetRegistry();
            auto& grid = sim.GetGrid();
            entt::entity villager = entt::null;
            auto workers = reg.view<ECS::Components::Worker, ECS::Components::Owner, ECS::Components::Transform>();
            for (auto e : workers) {
                if (workers.get<ECS::Components::Owner>(e).player_id == 1) {
                    villager = e;
                    break;
                }
            }
            entt::entity node = entt::null;
            int best_d2 = 1 << 30;
            if (villager != entt::null) {
                const auto& vp = reg.get<ECS::Components::Transform>(villager).position;
                auto res = reg.view<ECS::Components::Resource, ECS::Components::Transform>();
                for (auto e : res) {
                    if (res.get<ECS::Components::Resource>(e).type != Core::ResourceType::Wood) continue;
                    const auto& rp = res.get<ECS::Components::Transform>(e).position;
                    const int dx = (rp.x - vp.x).ToInt();
                    const int dy = (rp.y - vp.y).ToInt();
                    const int d2 = dx * dx + dy * dy;
                    if (d2 < best_d2) {
                        best_d2 = d2;
                        node = e;
                    }
                }
            }
            if (villager == entt::null || node == entt::null) {
                node_delta = -1;
                food_gained = -1;
                return;
            }
            const int before_node = reg.get<ECS::Components::Resource>(node).current_amount;
            ECS::Orders::Execute(reg, grid, Core::GatherCommand{villager, node, 1});
            for (int t = 0; t < 1800; ++t) sim.Update(16);
            const int after_node = reg.valid(node) && reg.all_of<ECS::Components::Resource>(node)
                ? reg.get<ECS::Components::Resource>(node).current_amount : 0;
            node_delta = before_node - after_node;
            const auto& w = reg.get<ECS::Components::Worker>(villager);
            const ECS::Players::Player* p1 = ECS::Players::Find(reg, 1);
            food_gained = w.carried[static_cast<int>(Core::ResourceType::Wood)] +
                          (p1 != nullptr ? ECS::Players::Stock(*p1, Core::ResourceType::Wood) - 200 : 0);
        };
        int normal_delta = 0, normal_wood = 0;
        int inf_delta = 0, inf_wood = 0;
        int fast_delta = 0, fast_wood = 0;
        run_gather(false, false, normal_delta, normal_wood);
        run_gather(true, false, inf_delta, inf_wood);
        run_gather(false, true, fast_delta, fast_wood);
        if (normal_wood <= 0 || inf_wood <= 0 || normal_delta <= 0 || fast_delta <= 0) {
            verdict = "economy verification villager gathered nothing";
        } else if (inf_delta != 0) {
            verdict = "infinite resources still depleted a resource node";
        } else if (fast_wood <= normal_wood) {
            verdict = "fast economy did not gather faster than standard economy";
        }
    }

    // 5. Giant map (512x512) generation, save header round-trip, and >256-tile routing.
    if (std::strcmp(verdict, "ok") == 0) {
        Core::GameSetup giant = Core::DefaultSetup();
        giant.map_size = 512;
        giant.population_limit = 5000;
        giant.infinite_resources = true;
        giant.fast_economy = true;
        ECS::Simulation sim;
        sim.Init(giant);
        const auto& grid = sim.GetGrid();
        if (grid.GetWidth() != 512 || grid.GetHeight() != 512) {
            verdict = "512x512 giant map did not keep its size";
        } else if (sim.player_starts.size() < 2) {
            verdict = "512x512 giant map did not place both players";
        } else {
            const auto& a = sim.player_starts[0];
            const auto& b = sim.player_starts[1];
            const auto route = Pathfinding::AStar::FindRoute(
                grid, {Core::Fixed32(a.first + 4), Core::Fixed32(a.second)},
                {Core::Fixed32(b.first - 4), Core::Fixed32(b.second)},
                Physics::kLand, Core::Fixed32(2) / Core::Fixed32(10));
            std::vector<uint8_t> bytes;
            Core::GameSetup loaded;
            if (route.waypoints.empty()) {
                verdict = "pathfinding failed to route across 512x512 giant map";
            } else if (!Save::Write(sim, bytes) || !Save::ReadSetup(bytes, loaded) ||
                       loaded.map_size != 512 || !loaded.infinite_resources || !loaded.fast_economy) {
                verdict = "giant map save round-trip lost Total War settings";
            }
        }
    }

    std::printf("totalwar=%s\n", verdict);
    return std::strcmp(verdict, "ok") == 0;
}

} // namespace Verify
