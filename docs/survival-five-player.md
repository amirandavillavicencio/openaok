# Five-player Fortress: last-surviving-side investigation

## Reproduced cause

The reported signature was reproduced through the real game menus in a
private copy of the local resources: Fortress, five active players, human
seat 1, four computer opponents, 10,000 population, Regicide, Conquest (1).

The instrumented reference recorded:

| Clock (ms) | Decision | Player | Standing mask | Already defeated |
|---:|---|---:|---:|---:|
| 302256 | resign-command | 2 | 62 | 0 |
| 302384 | resign-command | 3 | 58 | 4 |
| 302512 | resign-command | 4 | 50 | 12 |
| 302640 | resign-command | 5 | 34 | 28 |
| 303408 | last-surviving-side | 1 | 2 | 60 |

All five seats were active throughout. Before each opponent resigned, its
King was alive; the opponents had 22, 22, 23 and 20 living entities. Every
player had team 0 and shared victory only with itself. The result was not
caused by merging enemies through diplomacy or by missing starting Kings.

`Standing()` correctly reported everyone initially (`62`, bits 1..5).
`Resign()` then set each opponent's defeated bit and eliminated its entities.
`Victory::Update()` excluded those seats, leaving exactly `[1]`. With one
entry there are no pairwise calls to `OneSide()`, and `left.back()` is 1.
This explains the exact logged winner and the mask `60` (bits 2..5).

The upstream script viability constant `five-percent-pop` is 10 at the
scripts' supported 200 population. The population scaling inherited from
OpenAoK 0.7.1 also scaled this surrender threshold: at Total War's 10,000
population it became 500. The original scripts therefore requested
resignation after five minutes while still owning living Kings and forces.

The recovered repair is commit `61badea`: preserve the original viability
threshold while continuing to scale population capacity and the other
economic/military capacity constants. Resignation remains available.
The common AI loader applies this correction across game modes.

## Comparison with OpenAoK 0.7.1

`OneSide()` and `Diplomacy::SharesVictory()` retain the original mutual
alliance plus allied-victory rules. The last-side loop retains the original
pairwise test and seat ordering. The original AI population-scaling mechanism
already existed; expanding the population limits magnified its surrender
threshold problem. Changing the diplomacy predicate would not repair this
reproduction because its remaining list is a singleton.

The previous session's eligibility, live/garrisoned King, reference-validation,
world-reset, memory, font and build-hardening repairs remain on `total-war`.

## Focused executed evidence

The old real-menu run printed exactly:

```text
[MapGenerator] Generated "Fortress" for 5 players.
[Simulation] World initialized.
[Victory] winner-side=1 reason=last-surviving-side mode=regicide condition=1
```

Real-menu runs of the recovered corrected production code advanced 22,500
fixed ticks (six simulated minutes) per game. All used five players and
Conquest; the raw generated seeds and configuration are in the JSON evidence.

| Mode | Clock (ms) | Standing | Defeated | Winners | Over | Process exit |
|---|---:|---:|---:|---:|---|---:|
| Regicide | 360000 | 46 | 16 | 0 | false | 0 |
| Random Map | 360000 | 6 | 56 | 0 | false | 0 |
| Death Match | 360000 | 54 | 8 | 0 | false | 0 |

These tests ran the actual simulation and AI beyond the reproduced surrender
point. Individual eliminations occurred, but remaining hostile players kept
the game running. No proprietary resource files or screenshots are published.
The playable installation was read only.

## New independently selectable regression

`src/verify/SurvivalFiveCheck.cpp` adds six five-player survival cases
(three modes, with/without teams): first checks, a single resignation,
destruction of another enemy's real units/buildings, a remaining garrisoned
enemy King, and the correct final individual/team winner. A further six-minute
case uses the real AI scripts on Fortress 512 with population 10,000 and
asserts both the original viability threshold and preserved population cap.

```powershell
$env:AOE_VERIFY_ONLY = 'survivalfive'
./OpenAoK.exe --verify 120
```

The runner also supports `tools/test-victory.ps1 -TestBuild <private-build> -SurvivalOnly`.

## Artifact and verification limits

Actions succeeded for commit `0d0b676311c21b415a4acdc88c689d259b7e01d3`:
https://github.com/amirandavillavicencio/openaok/actions/runs/52507464873

Artifact:
https://github.com/amirandavillavicencio/openaok/actions/runs/52507464873/artifacts/18138983178

ZIP SHA-256 from GitHub Actions:
`3b615d8ef06966094534e8d41d1c2f0a033e9c2740be20f22fa97942b35b3270`

OpenAoK.exe SHA-256 from the Actions checksum step:
`3131b03d5d1ce516f4bf8798839ff524cd20e8b39da6fc9bdeb3a601d4bd8d12`

The real local runs used the previously downloaded `13fa3ac` executable,
SHA-256 `98e93514a8152e54d0ee815e3e380b4ffbfd64ca4a81301eb1f9afcf3990adbd`.
The new artifact adds verification code; its production game logic is the
same. The newly compiled `survivalfive` group was **not executed locally**:
native download was blocked by proxy 127.0.0.1. No elevation, proxy bypass,
security weakening or administrator process was used. The artifact was
retrieved by the authorized GitHub connector and the checksums above are
provider/build results, not a local ZIP hash verification.

The earlier interrupted broad runs were not restarted or counted as complete.
The original real game's save/full audit and seed were not supplied; this is
a causal reproduction of its exact signature, not proof about every possible
save or configuration.
