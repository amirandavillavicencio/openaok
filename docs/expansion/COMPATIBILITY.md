# Total War Expanded: compatibility milestone 1

Date: 2026-12-29. Base: `40a45f767964a09959da5625f218afaf7450efca`.
Development and publication branch: `total-war-expansion` only.

This is an engine/data investigation milestone, **not a playable Forgotten
Empires expansion**. No mod binary or resource package was available in this
workspace when the audit began. No new content is represented by placeholders.

## Researched candidates

| Project | Verified upstream information | Decision |
|---|---|---|
| Forgotten Empires classic | Requires original AoK and The Conquerors; official site says the mod is no longer available | First candidate; needs user-provided legal copy, exact version and permissions |
| Age of Chivalry: Hegemony | Total conversion for The Conquerors, replacing/altering civilizations and adding European factions and maps | Separate future profile; merging its replacement IDs into FE is unsafe |
| WololoKingdoms | Converts owned HD expansion content to AoC/UserPatch; converter GPL-3.0 | Reference for compatibility research; no code copied or converter run; GPL does not license the game assets |
| The Conquerors Updated | Requires AoC 1.0c and UserPatch; credits multiple AI and DE art contributors | Not a drop-in AoK data pack; per-resource permission and engine extensions unresolved |
| Portuguese Civ Mod III | AoC mod adding civilizations, a new age and a new resource | Later candidate; additional age/economy work beyond initial FE scope |

Sources consulted (no resource downloads):

- https://www.forgottenempires.net/install
- https://www.forgottenempires.net/forgotten-empires-age-of-empires-ii-hd
- https://www.forgottenempires.net/age-of-empires-2-hd-the-forgotten/the-story-so-far
- https://www.moddb.com/mods/age-of-chivalry-hegemony (indexed project description;
  direct retrieval unavailable)
- https://github.com/SiegeEngineers/WololoKingdoms (README and license)
- https://gamebanana.com/mods/454513 (The Conquerors Updated by AoC4ever)
- https://www.moddb.com/mods/portuguese-civ-mod-ii/downloads/portuguese-civ-mod-iii-v-40

The familiar FE candidate civilizations are Italians, Indians, Slavs, Magyars
and Incas. These are research targets, **not incorporated content**. Their
numeric IDs, units, technologies and balance must come from the user's exact
classic package, not from the HD/DE editions or a manually invented table.

## Source audit

| Area | Evidence in this repository | Required integration work |
|---|---|---|
| DAT reader | `tools/data/dump_dat.cpp` formerly selected only `GV_AoK`; vendored genieutils also has `GV_TC`, `GV_UP15`, `GV_Cysion` and later versions | Explicit diagnostic profiles added for AoC/UP15; real-package parse and field/reference comparison still required |
| DAT signature | Preparation expects `VER 5.7`; genieutils also maps that signature to TC | Signature cannot identify edition or UserPatch dialect; no automatic selection |
| Data preparation | `prepare_data.py` expects the 1999 CD/CAB, LANGUAGE.DLL and original executable; extractors use global output paths | Implement separate transactional profile preparation and language/archive layering after package audit |
| Civ selection | `Setup.cpp` has local list and random choice fixed at 13; `net/Lobby.cpp` clamps and randomizes at 13 | Shared validated civilization catalog, preserving data IDs, with lobby protocol/profile identity |
| Tech tree | `TechTree.cpp` fixes civ count at 13; extractor reads the DAT tree | Dynamic validated catalog and correct per-profile strings, icons and layout |
| Rules/IDs | `Core::Rules::Tables` uses vectors for units, techs, effects and civs; several graphics/sound IDs use signed 16-bit fields | Inventory actual ranges and cross-references before widening anything; no evidence of an arbitrary 13-civ rules-vector limit |
| Per-civ unit definitions | `DumpRules` exports full unit rules from the first playable civ with Gaia fallback; other civs export enabled IDs/resources, not their full unit overrides | A successful mod DAT dump is not a complete mod inventory; compare all civ tables and preserve overrides before runtime import |
| Effects | `Core::Rules::EffectType`/`ecs/Effects.cpp` cover types 0..6 and 101..103 | Detect and reject unsupported profile effect types/attributes before enabling play; implement only verified requirements |
| Graphics | Classic DRS/SLP readers exist; building-art extraction recognizes E/F/M/W architecture suffixes | Profile archive priority, palettes, new architecture names and per-civ HUD art; file extension alone is not proof of compatibility |
| AI | `Language.cpp` civ symbols cover Gaia + original 13; `Brain.cpp` loads original Petersen scripts from 60001..60027; `Things.cpp` caches 64 civs with fallback | Inventory PER/AI dependencies, constants, facts/actions and unsupported UserPatch commands; deterministic implementations and tests |
| Random maps | Existing generator interprets original scripts; extra mods may use new tokens/objects | Audit RMS dependencies, terrain/object IDs and unsupported directives on real scripts |
| Saves | `save/Save.cpp` uses magic, version 12 and a structure-layout fingerprint, not a resource-content fingerprint; civ and tech data are serialized | Include complete expansion identity/archive/script provenance and test matching/mismatched save loads |
| Diplomacy/victory | Existing corrected Total War logic and `SurvivalFiveCheck.cpp` retained | Re-run with every admitted profile, especially Regicide king IDs and AI resign scripts |

Classic mod packages commonly include DAT rules, DRS resource tables, SLP
sprites, language DLLs, PER/AI scripts and RMS maps. This is a format family,
not a verified manifest for any of the packages above. Exact dependencies,
graphics ownership, IDs, opcode usage and binary patches remain unknown until
their files can be audited. OpenAoK cannot execute UserPatch patches to the
original game executable: required behavior must be implemented in C++.

## Implemented boundary

- `dump_dat FILE [--game-version aok|aoc|up15]` selects the existing genieutils
  dialect explicitly. Default remains AoK. The bounded compressed-header guard
  rejects malformed or unsupported signatures before parsing tables. A matching
  signature is not a structural validation or an untrusted-input sandbox.
- AoC/UP15 modes are diagnostic only. They are not wired into the normal data
  preparation, menus or runtime, and are not claimed tested on a real mod DAT.
- `inspect_expansion.py` accepts only private copies under `private-expansion/`,
  refuses links/junctions, hashes files, probes DAT signatures and bounds-checks
  classic DRS directories without extracting resources or running executables.
  Zero exit status means the requested metadata checks passed, not playable.
- `private-expansion/` and the existing scratch/build locations are ignored by
  Git. Reports containing resource manifests must remain private as well.

## Incremental integration plan and rewrite boundary

1. Acquire a legal, exact FE classic package and AoC resources; copy once into
   private inputs, record checksums and permission evidence. Do not run installers.
2. Parse using a deliberately selected dialect in an isolated diagnostic
   process; compare counts, IDs, per-civ unit overrides, effects, strings, graphics,
   architecture and archive precedence. Reject missing references.
3. Implement a profile manifest and isolated, atomic preparation. Do not inject
   AoC JSON into existing AoK assets or expose unsupported civilizations.
4. Add a shared catalog to setup, random choice, tech tree, lobby and AI; bind
   saves and multiplayer to the complete profile identity.
5. Implement only the effect opcodes, AI/RMS commands and mechanics actually
   required by that package, each with focused engine checks. Measure Total War
   performance after integration. New art comes only from supplied resources.
6. Admit each civilization after production, research, age advance, construction,
   combat, AI, save/load and all three game-mode checks. General regression suite
   runs at the integration milestone, including the six-minute survival check.

If FE requires new global simulation mechanics or broad per-civ unit-table
semantics, that is a substantial engine extension across preparation, rules,
effects, AI and serialization. Stop at that boundary, document the observed
opcodes and proposed module changes before beginning that rewrite. There is no
basis yet to promise a complete AoC/UserPatch implementation or an effort estimate.
