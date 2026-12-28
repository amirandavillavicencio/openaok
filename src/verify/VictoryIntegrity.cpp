#include "verify/Harness.h"
#include <cstdio>
#include "core/ConfigManager.h"
#include "ecs/Simulation.h"
#include "ecs/Victory.h"
#include "ecs/Score.h"
#include "ecs/Diplomacy.h"
#include "save/Save.h"
#include "ai/Brain.h"
#include "ai/Census.h"
#include "ai/Catalog.h"
#include "ai/Placement.h"
#include "ai/Interpreter.h"
#include "ecs/Vision.h"
#include "ecs/components/Identity.h"
#include "ecs/components/Owner.h"
#include "ecs/components/Relic.h"
#include "ecs/components/Transform.h"

namespace Verify {
bool CheckVictoryIntegrity() {
    bool ok = true;
    auto expect = [&](bool pass, const char* name) {
        std::printf("[VictoryIntegrity] %s=%s\n", name, pass ? "ok" : "FAIL");
        ok &= pass;
    };
    {
        auto setup = Core::DefaultSetup();
        setup.population_limit = 10000;
        setup.players[2].computer = true;
        ECS::Simulation sim;
        sim.Init(setup);
        const auto* brains = sim.GetRegistry().ctx().find<AI::Brains>();
        bool found = false;
        if (brains) for (const auto& brain : brains->brains) for (const auto& constant : brain.program.constants) {
            if (constant.first == "five-percent-pop") {
                found = true;
                expect(constant.second == 10, "total-war-ai-keeps-original-resignation-threshold");
            }
        }
        expect(found, "real-ai-resignation-constant-loaded");
        auto census = AI::Take(sim.GetRegistry(), 2);
        const int camp = AI::Catalog::DropSite(sim.GetRegistry(), 2, Core::ResourceType::Wood);
        census.buildings.push_back({entt::null, camp, false, false});
        AI::Mind mind;
        mind.sn[static_cast<size_t>(AI::Lang::SN::CampMaxDistance)] = 50;
        mind.sn[static_cast<size_t>(AI::Lang::SN::MaximumTownSize)] = 50;
        AI::Turn turn;
        turn.registry = &sim.GetRegistry();
        turn.grid = &sim.GetGrid();
        turn.census = &census;
        turn.mind = &mind;
        turn.setup = &sim.Setup();
        turn.player = 2;
        ECS::Vision::ToggleExploreAll(sim.GetRegistry(), 2);
        int x = 0, y = 0;
        expect(camp >= 0 && AI::Placement::Site(turn, camp, false, x, y), "queued-drop-site-has-no-transform");
    }
    {
        auto setup = Core::DefaultSetup();
        setup.victory = Core::VictoryKind::Score;
        setup.victory_score = 100000;
        ECS::Simulation sim;
        sim.Init(setup);
        sim.GetRegistry().ctx().get<ECS::Score::Table>().sheets[1].total = 100001;
        sim.Update(16);
        expect(!ECS::Victory::Read(sim.GetRegistry())->over, "previous-tick-score-cannot-win");
    }
    {
        auto setup = Core::DefaultSetup();
        setup.players[3] = {true, 3, 0, false};
        setup.lock_teams = false;
        ECS::Simulation sim;
        sim.Init(setup);
        auto& reg = sim.GetRegistry();
        ECS::Victory::Resign(reg, sim.GetGrid(), 2);
        sim.Update(1000);
        expect(!ECS::Victory::Read(reg)->over, "one-resignation-leaves-other-enemy");
        ECS::Diplomacy::SetStance(reg, 1, 3, ECS::Diplomacy::Stance::Ally);
        ECS::Diplomacy::SetAlliedVictory(reg, 1, true);
        sim.Update(1000);
        expect(!ECS::Victory::Read(reg)->over, "one-way-alliance-no-win");
        ECS::Diplomacy::SetStance(reg, 3, 1, ECS::Diplomacy::Stance::Ally);
        ECS::Diplomacy::SetAlliedVictory(reg, 3, true);
        sim.Update(1000);
        expect(ECS::Victory::Read(reg)->Won(1) && ECS::Victory::Read(reg)->Won(3) &&
               !ECS::Victory::Read(reg)->Won(2), "mutual-allied-surviving-side-wins");
    }
    {
        ECS::Simulation sim;
        sim.Init();
        auto& reg = sim.GetRegistry();
        ECS::Victory::Win(reg, 1);
        ECS::Victory::Setup(reg, sim.Setup());
        expect(!ECS::Victory::Read(reg)->over && ECS::Victory::Read(reg)->winners == 0, "reset-clears-terminal-state");
        std::vector<uint8_t> bytes;
        std::string error;
        expect(Save::Write(sim, bytes) && Save::Read(sim, bytes, &error), "ongoing-save-restore");
        sim.Update(16);
        expect(!ECS::Victory::Read(sim.GetRegistry())->over, "restored-ongoing-game-continues");
        ECS::Victory::Declare(sim.GetRegistry(), static_cast<uint16_t>((1u << 2) | (1u << 8)));
        expect(ECS::Victory::Read(sim.GetRegistry())->Won(2) && !ECS::Victory::Read(sim.GetRegistry())->Won(8), "mixed-scenario-mask-valid-winner-only");
    }
    for (Core::PlayerId invalid : {Core::PlayerId(0), Core::PlayerId(8)}) {
        ECS::Simulation sim;
        sim.Init();
        auto& reg = sim.GetRegistry();
        ECS::Victory::Declare(reg, static_cast<uint16_t>(1u << invalid));
        expect(!ECS::Victory::Read(reg)->over, "inactive-scenario-winner-rejected");
    }
    {
        ECS::Simulation sim;
        sim.Init();
        ECS::Victory::Win(sim.GetRegistry(), 8);
        expect(!ECS::Victory::Read(sim.GetRegistry())->over, "inactive-explicit-winner-rejected");
    }
    // A dangling/duplicate relic entry is not possession of real relics.
    for (bool duplicate : {false, true}) {
        auto setup = Core::DefaultSetup();
        setup.relic_years = 1;
        ECS::Simulation sim;
        sim.Init(setup);
        auto& reg = sim.GetRegistry();
        const int relic = Core::ConfigManager::Get().GetUnitIdByName("RELIC");
        std::vector<entt::entity> relics;
        auto ids = reg.view<ECS::Components::Identity>();
        for (auto e : ids) if (ids.get<ECS::Components::Identity>(e).unit_id == relic) relics.push_back(e);
        expect(relics.size() > 1, "relic-fixture");
        if (relics.size() < 2) continue;
        const auto home = reg.create();
        reg.emplace<ECS::Components::Owner>(home, 1);
        auto& shrine = reg.emplace<ECS::Components::RelicShrine>(home);
        if (duplicate) {
            shrine.relics.assign(relics.size(), relics.front());
        } else {
            shrine.relics = relics;
            for (auto e : relics) reg.destroy(e);
            // Keep the same total, but now no reference in the shrine is valid.
            for (size_t i = 0; i < relics.size(); ++i) {
                auto e = reg.create();
                reg.emplace<ECS::Components::Identity>(e, relic);
            }
        }
        for (int t = 0; t < 400; ++t) ECS::Victory::Update(reg, sim.GetGrid(), 16);
        expect(!ECS::Victory::Read(reg)->over, duplicate ? "duplicate-relics-no-win" : "stale-relics-no-win");
    }
    std::printf("victoryintegrity=%s\n", ok ? "ok" : "FAIL");
    return ok;
}
}
