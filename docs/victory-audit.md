# Victory audit and regression evidence — 2026-12-28

## Findings and scope

The specific reported victory on reaching 1,000 gold was **not reproduced**.
There is no gold-stock victory condition in `Victory.cpp`. In `Cheats.cpp`,
`robin hood` maps to `kGold`, adds 1,000 gold, and breaks; only `kWinner`
explicitly wins. Stock can increase economic score, which can legitimately
win a game configured for Score victory. Standard victory does not inspect
the score goal.

The original resource objectives distinguish Regicide Standard (enemy kings,
Wonder, or all relics) from Regicide Conquest (enemy kings). Thus a Standard
game can end with enemy kings alive after a valid Wonder/relic countdown.
These rules were preserved, not replaced with king-only victory in all modes.

An independently reproduced defect was fixed: `HasKing` accepted a garrisoned
king solely because its holder was alive, even if the king had zero health or
was dying. Garrison removes Transform, so `Combat::Alive(king)` alone cannot
replace this special case. The correction checks the king's health and Dying
state before checking its live holder. A living sheltered king still counts.
This defect can delay elimination or let an invalid survivor count; it is not
evidence of a gold-triggered premature victory.

Victory logs now report the winning side, mode, selected condition and cause:
explicit command, score goal, time limit, custom goal, Wonder/relic countdown,
or last surviving side. Missing living owned kings are logged on elimination.
This makes a future occurrence diagnosable without assuming gold caused it.

## Comparison with original OpenAoK 0.7.1

Compared against the local `v0.7.1` source tag and the official Windows release
from https://github.com/Zaydme/openaok/releases/tag/v0.7.1 . Release ZIP SHA-256:
`f1b79349337d3cf99acc840e0fe448540bb4cefa8223cedff747919a023dbbdf`.

Cheat handling and starting king creation are unchanged from that tag.
The original `HasKing` also omits the sheltered king's health check. Total War
had narrowed its ECS view to entities with Health, but had not added the
missing health-value/Dying checks. Both versions use selected victory goals,
not a 1,000-gold threshold. The original executable was also run with the same
local resources: `victory`, `cheats`, `modes`, `garrison` and `spies` all returned
`ok`, with process exit 0. Those existing tests did not cover the defect.

## Executed regression tests

All runs used `.local-test`, an ignored independent copy of licensed resources.
The playable installation was not modified and no resources were uploaded.

Before correction, Actions build of `12f0134` exited 3:

```text
victoryboundaries=FAIL size=200 mode=2 dead sheltered king counted alive, or other kings ignored
```

Final executable built from `038b2a3` by Actions:
https://github.com/amirandavillavicencio/openaok/actions/runs/52355445418

```powershell
./tools/test-victory.ps1 -TestBuild .local-test/build
```

Observed: `victory-validation=ok (11 groups, clean process exit)`.
The groups are victoryboundaries, victory, cheats, modes, garrison, spies,
score, lobbyvictory, scenariovictory, totalwar and fontfallback.

The new boundary suite covers Fortress at 200, 240, 512 and 1024 tiles, four
seats of different civilizations, a 10,000 population limit, and all three
modes. It tests stocks 999/1000/1001/20000 with refreshed economic score;
the gold cheat; enemy kings present at initialization; live and dead kings
in garrison; continuation with other enemy kings surviving; victory after
the final enemy kings disappear; conquest without kings in the other modes;
and selected Score victory at 1,000 points, with no victory at 999 points.
Existing groups additionally cover enabled/disabled cheats, explicit victory
cheats, resignation, Wonder/relic countdowns, time limits and scenario goals.

These are deterministic tests, not proof that every map seed creates a king.
They do not identify the cause of the user's specific episode without its
saved state or victory-cause log.

The previous shutdown repair was rechecked on this same executable using
`tools/test-startup.ps1`: all 15 successive graphical games (three modes,
120/200/240/512/1024 tiles) captured frames and exited cleanly with code 0.
The script reported `startup-matrix=ok` and the three accompanying checks
totalwar, modes and fontfallback returned ok again.

## Artifact

https://github.com/amirandavillavicencio/openaok/actions/runs/52355445418/artifacts/18076570121

ZIP SHA-256 (Actions artifact digest):
`4f241803f61f254db0dc98df144a964e999224770dc369dbe959e1c0f5eb70cc`

OpenAoK.exe SHA-256 (downloaded and tested locally):
`b910b2e0678b3b9d955d2ccddeb9ed8b14c347d26ca356f1d132e489a56cecac`
