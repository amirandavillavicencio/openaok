# OpenAoK Total War (Experimental — Branch `total-war`)

Based on OpenAoK 0.7.1, the `total-war` branch scales the C++20 / SDL2 / EnTT RTS
engine for massive battles (up to 10,000 units per player) and giant maps
(512x512 and 1024x1024), while preserving the original *Age of Empires II: The
Age of Kings* aesthetic, mechanics, deterministic 32.32 fixed-point simulation,
and classic default options.

---

## 1. Engine Audit & Bottlenecks Resolved

### Pathfinding & Physics (`src/pathfinding/`, `src/physics/`, `src/ecs/Navigation.cpp`, `src/ecs/systems/MovementSystem.cpp`)
- **64-bit Dijkstra keys**: Widened landmark Dijkstra open-set keys to 32-bit
  tile index + 32-bit distance so maps past 256x256 (512x512 = 262,144 tiles;
  1024x1024 = 1,048,576 tiles) never truncate tile indices.
- **Giant-map landmark & cache management**: Maps above 256x256 use 4 corner
  landmarks instead of 8 and evict inactive huge-grid caches.
- **Spine route sharing**: Large armies ordered to the same destination share
  a common route spine instead of running thousands of redundant A* searches.
- **Crowd separation caps**: Bounded per-unit neighbor separation checks in
  `MovementSystem` to avoid O(N^2) pileups in dense crowds.
- **Memory compaction**:
  - `Physics::Tile::elevation` compacted from `int` (4B) to `int8_t` (1B),
    shrinking `Physics::Tile` from 8 bytes to 5 bytes (~3 MB saved on 1024x1024).
  - `Pathfinding::Scratch::Cell` reordered and compacted (`int16_t standing`),
    shrinking from 24 to 20 bytes (~4 MB saved on 1024x1024).
  - Released temporary giant-map scratch buffers after map generation and
    landmark preparation (`Pathfinder::Measure`, `Connections::Generate`,
    `MapGenerator::GrowClump`), reclaiming ~40-56 MB of resident RAM on 1024x1024.
  - Compacted `ECS::Vision::Map::dirty_stamp` from `uint32_t` to `uint16_t`
    (~2 MB saved on 1024x1024).

### Simulation / ECS (`src/ecs/`)
- Eliminated O(N^2) entity scans across `Combat.cpp`, `Missiles.cpp`,
  `WorkerSystem.cpp`, `Formations.cpp`, `Vision.cpp`, `Duties.cpp`,
  `Monks.cpp`, `Score.cpp`, and `Victory.cpp`.
- Added dirty-tile tracking in `ECS::Vision` so shared sight (Cartography /
  Spies) updates only tiles whose visibility changed each tick rather than
  scanning all 1,048,576 tiles on a 1024x1024 map.

### Rendering & Minimap (`src/rendering/`)
- **Viewport terrain chunk culling**: `TerrainRenderer::DrawTerrain` projects
  viewport corners to chunk bounds so giant 1024x1024 maps inspect only ~40-100
  visible chunks per frame instead of all 16,384.
- **VRAM overview cap & background bake throttle**: Capped overview texture
  size and limited background overview baking to 1 chunk/frame on giant maps.
- **Batched entity marks & cached minimap**: Batched selection rings, occluders,
  and per-player minimap dots; cached terrain/fog minimap updates.

### Large-Army Selection & Input (`src/core/InputManager.cpp`, `src/rendering/UIRenderer.cpp`)
- Eliminated O(N*M) selection/command loops when commanding thousands of units.
- Grouped large-army selection cards by unit type with counts in the classic
  HUD panel when selection exceeds standard card slots.

### Large-Scale AI (`src/ai/`)
- Optimized `Census.cpp` (sorted farm lookup via `std::lower_bound`),
  `Economy.cpp` (resource drop-site bounding box pre-filter and giant-map
  candidate caps), and `Military.cpp` (scaled cluster candidates and attack
  groups for massive armies).
- Added `AI::Executor::ScaleTotalWar` (active **only** when
  `population_limit > 200`, keeping classic `<= 200` AI untouched): dynamically
  expands `MaximumTownSize`, builds proactive housing buffers, scales multi-TC
  villager boom, farms, military production buildings, and parallel batch
  recruitment across all ready production buildings.

---

## 2. New Gameplay Features (Classic Defaults Preserved)

1. **Population Limits (`src/core/GameSetup.h`)**: Preserves all original limits
   (`25..200`, plus `250..1000`) and adds `2000`, `5000`, and `10000` per player.
2. **Giant Maps (`src/core/GameSetup.h`, `src/core/MapGenerator.cpp`, `src/core/LandGenerator.cpp`, `src/core/Connections.cpp`)**:
   Preserves all 6 original map sizes (`120..240`) and adds selectable
   **Massive (512x512)** and **Colossal (1024x1024)** with A*-guided map
   connections and 8x8 block zone-avoidance acceleration.
3. **Mass Unit Recruitment (`src/ecs/Production.cpp`, `src/ecs/Orders.cpp`, `src/core/InputManager.cpp`, `src/rendering/UIRenderer.cpp`)**:
   - Classic parchment-styled `x1 / x10 / x50 / x100` selector on production
     building panels, plus click modifiers (`Shift = 5`, `Ctrl = 10`,
     `Alt = 50`, `Ctrl+Shift = 100`).
   - Expanded `ProductionQueue::kCapacity` to `120` and added
     `Production::EnqueueBatch` respecting both available resources and
     population capacity (and distributing across all selected alike buildings).
4. **Additional Game Speeds (`src/core/Profile.h`, `src/main.cpp`, `src/screens/GameDialogs.cpp`, `src/screens/Screens.cpp`)**:
   Preserves original **Slow (x1.0)**, **Normal (x1.5)**, **Fast (x2.0)** and
   adds **x3.0**, **x5.0**, and **x10.0**, selectable in Options and via speed
   hotkeys (`+`/`-`).
5. **Configurable Economy Options (`src/core/GameSetup.h`, `src/ecs/systems/WorkerSystem.cpp`, `src/ecs/Mortality.cpp`, `src/ecs/Trade.cpp`, `src/ecs/Relics.cpp`, `src/screens/Setup.cpp`)**:
   - **Inexhaustible Resources** (`--infinite-resources`): enabled by default
     in the local game lobby and can be turned off there. Gathered trees,
     mines, bushes, farms, fish, and animal carcasses do not deplete or rot
     away. The CLI and `GameSetup` defaults remain off.
   - **Fast Economy** (`--fast-economy`, off by default): 3x gathering speed,
     2x villager carry capacity, 2x construction speed, and 2x trade & relic gold.
   - Fast Economy is disabled by default. Both options are serialized in the
     multiplayer wire protocol (`src/net/Wire.cpp`) and saved games
     (`src/save/Save.cpp`).

---

## 3. Investigation: 12 and 16 Players Compatibility (Objective 7)

A full-engine audit was conducted to determine whether expanding playable seats
from 8 (`Core::kMaxPlayers = 9` with Gaia) to 12 or 16 is compatible with
OpenAoK 0.7.1 and verifiable without regressions:

| Subsystem | Current Limit / Constraint | Impact of 12 / 16 Players |
|---|---|---|
| **Palette & Player Colours** (`empires2.dat`, `50500.pal`, `src/hal/GraphicCache.cpp`, `src/core/GameSetup.h`) | Only **8 player colour ramps** exist in the original CD's 256-colour palette (`Core::kColours = 8`, `UIRenderer::kText[8]`, `Achievements::kFigureColour[8]`, `AchievementsTimeline::kShades[8]`). | Players 9-16 would either duplicate existing colours (breaking team readability and `ColoursCheck`) or require synthetic non-palette colours outside the original AoE2 aesthetic. |
| **16-bit Player Bitmasks** (`src/ecs/Vision.h`, `Building.h`, `Chat.h`, `Flares.h`, `Triggers.h`, `GraphicCache.h`) | `Vision::Map` (`explored`, `visible`, `own`, `explore_all`, `see_all`, `Seer::players`), `Building::seen`, `Chat::Line::to`, `Flares::Flare::to`, `Triggers::State::declared` are all `uint16_t` (bits 0..15). `GraphicCache::colour_slots` has size 16. | **16 players + Gaia = 17 slots (bits 0..16)** overflows `uint16_t` and `colour_slots[16]`. Widening tile masks to `uint32_t` doubles Vision bitmask RAM on 1024x1024 maps and requires rewriting the 2-byte `Vision::Gains` LUT. |
| **Fixed 800x600 Classic UI** (`src/screens/Setup.cpp`, `GameDialogs.cpp`, `Achievements.cpp`, `UIRenderer.cpp`) | Network lobby rows 0..7 end at `y=278` directly above the chat box (`kChatLabel.y = 283`). Achievements parchment table (`kRows = 8`), Diplomacy/Tribute dialog, and HUD score overlay are fixed for 8 players. | 12-16 rows collide with chat/buttons and break original 800x600 screen layouts unless custom scrollable tables replace the classic layouts. |
| **RMS & AI Scripts** (`src/core/LandGenerator.cpp`, `src/ai/Language.cpp`) | Standard AoE2 `.rms` map scripts size `land_percent` and spacing for 2..8 players; original `.per` AI scripts reference players 1..8 only. | High risk of cramped/unplaceable player starts on small/medium maps and incompatible `.per` script facts. |

**Conclusion**: Expanding to 12 and 16 players is **not cleanly compatible** with
OpenAoK 0.7.1 while preserving the original AoE2 8-ramp palette, classic
800x600 screens, and verifiable determinism. Per Objective 7, `kMaxPlayers` was
intentionally kept at `9` (Gaia + 8 players).

---

## 4. Verification, Real Limitations & Pending Tests

### Automated Checks Executed in CI (GitHub Actions — Windows 64-bit)
- **Fixed-point determinism gate** (`src/ecs`, `src/pathfinding`, `src/physics`,
  `src/ai`): Verified zero floating-point types/literals/calls (`float`,
  `double`, `ToFloat()`).
- **Strict C++20 Windows 64-bit Release build** (`windows/build.sh` via
  MinGW-w64 with `-Wall -Wextra -Wpedantic -Werror -O3` + LTO): Verified
  clean compilation and portable `OpenAoK-windows` artifact generation.

### New Verification Scenario Added
- `src/verify/TotalWarCheck.cpp` (registered as `totalwar` in `Verify::Run` and
  `tools/check_determinism.sh`): verifies population limits, game speeds, wire
  serialization, mass recruitment (10/50/100) resource & population enforcement,
  infinite resources, fast economy, and 512x512 giant map generation + >256-tile
  routing + save header round-trip.

### Real Limitations & Pending Local Tests
1. **Headless `--verify` suite requires local CD assets**: Because proprietary
   *Age of Empires II* CD files (`assets/original/`, `assets/extracted_data/`)
   are gitignored and never uploaded to GitHub, `--verify` cannot execute inside
   GitHub Actions. Run locally with prepared CD assets:
   ```sh
   AOE_VERIFY_ONLY=totalwar,population,maps,production,save,dropdownrows ./OpenAoK --verify 10
   bash tools/check_determinism.sh
   ```
2. **Real-world 10,000-unit + 1024x1024 gameplay profiling**: Frame-time and
   VRAM behavior at extreme unit counts depends on GPU/driver texture limits
   and CPU single-core throughput; test with `--perf` on target Windows hardware.
3. **Save compatibility**: Because `Physics::Tile` and `ProductionQueue`
   changed layout, saves created on `total-war` are cleanly distinguished via
   `Save::Fingerprint()` and are not binary-compatible with stock 0.7.1 saves.
4. **Multiplayer compatibility**: Both host and clients must run the `total-war`
   build due to the additional `GameSetup` economy flags and `TrainCommand::count`
   wire fields.
