#include "verify/Harness.h"
#include <cstdio>
#include "core/ConfigManager.h"
#include "ecs/Simulation.h"
#include "ecs/Victory.h"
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
