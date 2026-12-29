#include "verify/Harness.h"
#include <cstdio>
#include <vector>
#include "ai/Brain.h"
#include "core/ConfigManager.h"
#include "ecs/Garrisons.h"
#include "ecs/Mortality.h"
#include "ecs/Simulation.h"
#include "ecs/Victory.h"
#include "ecs/components/Health.h"
#include "ecs/components/Identity.h"
#include "ecs/components/Owner.h"

namespace Verify {
bool CheckSurvivalFive() {
    bool ok = true;
    auto expect = [&](bool pass, const char* name) {
        std::printf("[SurvivalFive] %s=%s\n", name, pass ? "ok" : "FAIL");
        ok &= pass;
    };
    for (int mode = 0; mode < 3; ++mode) {
        for (bool teams : {false, true}) {
            auto setup = Core::DefaultSetup();
            setup.map_script = "Fortress";
            setup.map_size = 200;
            setup.population_limit = 10000;
            setup.victory = Core::VictoryKind::Conquest;
            setup.regicide = mode == 2;
            setup.death_match = mode == 1;
            for (int p = 1; p <= 5; ++p) {
                setup.players[p] = {true, p, static_cast<Core::TeamId>(teams ? (p <= 2 ? 1 : 2) : 0), false};
            }
            ECS::Simulation sim;
            sim.Init(setup);
            auto& reg = sim.GetRegistry();
            auto tick = [&]() { ECS::Victory::Update(reg, sim.GetGrid(), 1000); };
            tick();
            expect(!ECS::Victory::Read(reg)->over && ECS::Victory::Read(reg)->defeated == 0,
                   "five-live-seats-continue-on-first-check");
            if (!teams) {
                ECS::Victory::Resign(reg, sim.GetGrid(), 2);
                tick();
                expect(!ECS::Victory::Read(reg)->over && ECS::Victory::Read(reg)->defeated == (1u << 2),
                       "one-resignation-does-not-remove-three-other-enemies");
            }
            // Destroy one enemy's real units/buildings, including its King
            // in Regicide. This is not a fabricated defeated-mask update.
            std::vector<entt::entity> targets;
            auto owned = reg.view<ECS::Components::Owner, ECS::Components::Health>();
            for (auto e : owned) if (owned.get<ECS::Components::Owner>(e).player_id == 3) targets.push_back(e);
            for (auto e : targets) ECS::Mortality::Kill(reg, sim.GetGrid(), e);
            tick();
            expect(!ECS::Victory::Read(reg)->over && ECS::Victory::Read(reg)->Defeated(3),
                   "destroying-one-enemy-keeps-other-enemies-relevant");
            if (setup.regicide) {
                entt::entity king = entt::null, castle = entt::null;
                auto ids = reg.view<ECS::Components::Identity, ECS::Components::Owner>();
                const auto& cfg = Core::ConfigManager::Get();
                for (auto e : ids) {
                    if (ids.get<ECS::Components::Owner>(e).player_id != 5) continue;
                    const int id = ids.get<ECS::Components::Identity>(e).unit_id;
                    if (id == cfg.GetUnitIdByName("KINGX")) king = e;
                    if (id == cfg.GetUnitIdByName("CSTL")) castle = e;
                }
                expect(king != entt::null && castle != entt::null, "last-enemy-king-created");
                if (king != entt::null && castle != entt::null) ECS::Garrisons::PutInside(reg, king, castle);
            }
            ECS::Victory::Resign(reg, sim.GetGrid(), 4);
            tick();
            expect(!ECS::Victory::Read(reg)->over && !ECS::Victory::Read(reg)->Defeated(5),
                   "last-enemy-survives-including-garrisoned-king");
            ECS::Victory::Resign(reg, sim.GetGrid(), 5);
            tick();
            const uint16_t winners = static_cast<uint16_t>(teams ? 6 : 2);
            expect(ECS::Victory::Read(reg)->over && ECS::Victory::Read(reg)->winners == winners,
                   "only-the-correct-final-side-wins");
            std::printf("[SurvivalFive] mode=%d teams=%d winners=%u\n", mode, teams, ECS::Victory::Read(reg)->winners);
        }
    }
    // The reported real-game configuration: human seat 1, four actual AIs,
    // large population and Fortress. Advance beyond the old five-minute
    // resignation threshold with the original scripts and local resources.
    auto setup = Core::DefaultSetup();
    setup.map_script = "Fortress";
    setup.map_size = 512;
    setup.population_limit = 10000;
    setup.regicide = true;
    setup.victory = Core::VictoryKind::Conquest;
    setup.resources = Core::StartingResources::DeathMatch;
    for (int p = 1; p <= 5; ++p) setup.players[p] = {true, p, 0, p != 1};
    ECS::Simulation sim;
    sim.Init(setup);
    bool threshold = false, capacity = false;
    const auto* brains = sim.GetRegistry().ctx().find<AI::Brains>();
    if (brains) for (const auto& brain : brains->brains) for (const auto& constant : brain.program.constants) {
        if (constant.first == "five-percent-pop") { threshold = true; expect(constant.second == 10, "original-viability-threshold"); }
        if (constant.first == "pop-cap") { capacity = true; expect(constant.second == 10000, "total-war-capacity-preserved"); }
    }
    expect(threshold && capacity, "real-ai-population-constants-loaded");
    for (int t = 0; t < 22500; ++t) sim.Update(16);
    const auto* result = ECS::Victory::Read(sim.GetRegistry());
    expect(result && !result->over && result->winners == 0, "five-player-real-ai-continues-after-six-minutes");
    ECS::Victory::Snapshot(sim.GetRegistry(), "survival-five-six-minute-check");
    std::printf("survivalfive=%s\n", ok ? "ok" : "FAIL");
    return ok;
}
}

