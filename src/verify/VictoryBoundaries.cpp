#include "verify/Harness.h"
#include <cstdio>
#include <vector>
#include "core/ConfigManager.h"
#include "core/GameSetup.h"
#include "ecs/Cheats.h"
#include "ecs/Garrisons.h"
#include "ecs/Players.h"
#include "ecs/Score.h"
#include "ecs/Simulation.h"
#include "ecs/Victory.h"
#include "ecs/components/Health.h"
#include "ecs/components/Identity.h"
#include "ecs/components/Owner.h"

namespace Verify {
namespace {
entt::entity Find(const entt::registry& reg, int unit, Core::PlayerId player) {
    auto view = reg.view<const ECS::Components::Identity, const ECS::Components::Owner>();
    for (auto e : view) {
        if (view.get<const ECS::Components::Identity>(e).unit_id == unit &&
            view.get<const ECS::Components::Owner>(e).player_id == player) return e;
    }
    return entt::null;
}
}

bool CheckVictoryBoundaries() {
    const auto& cfg = Core::ConfigManager::Get();
    const int king = cfg.GetUnitIdByName("KINGX");
    const int castle = cfg.GetUnitIdByName("CSTL");
    for (int size : {200, 240, 512, 1024}) {
        for (int mode = 0; mode < 3; ++mode) {
            auto setup = Core::DefaultSetup();
            setup.map_size = size;
            setup.map_script = "Fortress";
            setup.population_limit = 10000;
            setup.regicide = mode == 2;
            setup.death_match = mode == 1;
            setup.cheats = true;
            for (int p = 1; p <= 4; ++p) setup.players[p] = {true, p * 3, 0, false};
            ECS::Simulation sim;
            sim.Init(setup);
            auto& reg = sim.GetRegistry();
            auto& grid = sim.GetGrid();
            auto check = [&](bool pass, const char* message) {
                if (!pass) std::printf("victoryboundaries=FAIL size=%d mode=%d %s\n", size, mode, message);
                return pass;
            };
            if (setup.regicide) {
                for (Core::PlayerId p = 1; p <= 4; ++p) {
                    if (!check(ECS::Victory::HasKing(reg, p), "missing starting king")) return false;
                }
            }
            // Neither collected stock nor the gold cheat is a victory command.
            auto* player = ECS::Players::Find(reg, 1);
            for (int gold : {999, 1000, 1001, 20000}) {
                ECS::Players::AddStock(*player, Core::ResourceType::Gold,
                    gold - ECS::Players::Stock(*player, Core::ResourceType::Gold));
                ECS::Score::Update(reg);
                ECS::Victory::Update(reg, grid, 1000);
                if (!check(!ECS::Victory::Read(reg)->over, "gold stock ended game")) return false;
            }
            if (!check(ECS::Cheats::Recognise("robin hood") == ECS::Cheats::kGold &&
                       ECS::Cheats::Apply(reg, grid, 1, ECS::Cheats::kGold), "gold cheat not applied")) return false;
            ECS::Score::Update(reg);
            ECS::Victory::Update(reg, grid, 1000);
            if (!check(!ECS::Victory::Read(reg)->over, "gold cheat ended game")) return false;
            if (setup.regicide) {
                const auto enemy = Find(reg, king, 2);
                const auto home = Find(reg, castle, 2);
                if (!check(enemy != entt::null && home != entt::null, "missing enemy start")) return false;
                ECS::Garrisons::PutInside(reg, enemy, home);
                ECS::Victory::Update(reg, grid, 1000);
                if (!check(!ECS::Victory::Read(reg)->over && ECS::Victory::HasKing(reg, 2), "sheltered king lost")) return false;
                reg.get<ECS::Components::Health>(enemy).current_hp = 0;
                ECS::Victory::Update(reg, grid, 1000);
                if (!check(ECS::Victory::Read(reg)->Defeated(2) && !ECS::Victory::Read(reg)->over,
                           "dead sheltered king counted alive, or other kings ignored")) return false;
                for (Core::PlayerId p : {Core::PlayerId(3), Core::PlayerId(4)}) reg.destroy(Find(reg, king, p));
            } else {
                std::vector<entt::entity> enemies;
                auto owned = reg.view<ECS::Components::Owner>();
                for (auto e : owned) if (owned.get<ECS::Components::Owner>(e).player_id > 1) enemies.push_back(e);
                for (auto e : enemies) reg.destroy(e);
            }
            ECS::Victory::Update(reg, grid, 1000);
            if (!check(ECS::Victory::Read(reg)->Won(1), "last surviving side did not win")) return false;
            std::printf("[VictoryBoundaries] size=%d mode=%d passed\n", size, mode);
        }
    }
    // Score victory is intentional only when selected, independently of gold.
    for (int mode = 0; mode < 3; ++mode) {
        auto setup = Core::DefaultSetup();
        setup.regicide = mode == 2;
        setup.death_match = mode == 1;
        setup.victory = Core::VictoryKind::Score;
        setup.victory_score = 1000;
        ECS::Simulation sim;
        sim.Init(setup);
        auto& reg = sim.GetRegistry();
        auto& scores = reg.ctx().get<ECS::Score::Table>();
        for (auto& sheet : scores.sheets) sheet.total = 0;
        scores.sheets[1].total = 999;
        ECS::Victory::Update(reg, sim.GetGrid(), 1000);
        if (ECS::Victory::Read(reg)->over) {
            std::printf("victoryboundaries=FAIL score victory below goal\n");
            return false;
        }
        scores.sheets[1].total = 1000;
        ECS::Victory::Update(reg, sim.GetGrid(), 16);
        if (!ECS::Victory::Read(reg)->Won(1)) {
            std::printf("victoryboundaries=FAIL selected score goal did not win\n");
            return false;
        }
    }
    std::printf("victoryboundaries=ok\n");
    return true;
}
}
