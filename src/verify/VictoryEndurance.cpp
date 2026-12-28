#include "verify/Harness.h"
#include <cstdio>
#include "verify/AIGame.h"
#include "verify/Stress.h"
#include "ecs/Simulation.h"
#include "ecs/Victory.h"
#include "ecs/Diplomacy.h"
#include "save/Save.h"

namespace Verify {
bool CheckVictoryEndurance() {
    for (int mode = 0; mode < 3; ++mode) {
        auto setup = Stress::Setup();
        setup.map_size = mode == 0 ? 240 : mode == 1 ? 512 : 1024;
        setup.population_limit = mode == 0 ? 200 : 10000;
        setup.regicide = mode == 2;
        setup.death_match = mode == 1;
        setup.resources = Core::StartingResources::DeathMatch;
        setup.fast_economy = mode != 0;
        setup.infinite_resources = mode != 0;
        for (int p = 1; p < Core::kMaxPlayers; ++p) {
            setup.players[p].active = p <= (mode == 0 ? 8 : 4);
            setup.players[p].team = p % 2 + 1;
        }
        ECS::Simulation sim;
        sim.Init(setup);
        Stress::Populate(sim);
        AIGame::Progress progress;
        for (int minute = 1; minute <= 30; ++minute) {
            AIGame::Minute(sim, nullptr, minute, progress);
            const auto* result = ECS::Victory::Read(sim.GetRegistry());
            std::printf("[VictoryEndurance] mode=%d size=%d minute=%d tick=%llu over=%d winners=%u defeated=%u trained=%d struck=%d\n",
                mode, setup.map_size, minute, static_cast<unsigned long long>(sim.Tick()),
                result->over, result->winners, result->defeated, progress.trained[1], progress.struck_enemy);
            std::fflush(stdout);
            // At any terminal state, no hostile surviving sides may be left
            // for conquest (these starts contain no wonders or held relics).
            if (result->over) {
                for (Core::PlayerId p = 1; p < Core::kMaxPlayers; ++p) {
                    if (setup.players[p].active && !result->Defeated(p) && !result->Won(p)) {
                        std::printf("victoryendurance=FAIL unaccounted survivor\n");
                        return false;
                    }
                }
            }
            if (minute == 10) {
                std::vector<uint8_t> bytes;
                std::string error;
                if (!Save::Write(sim, bytes) || !Save::Read(sim, bytes, &error)) {
                    std::printf("victoryendurance=FAIL save-restore %s\n", error.c_str());
                    return false;
                }
            }
        }
    }
    std::printf("victoryendurance=ok\n");
    return true;
}
}
