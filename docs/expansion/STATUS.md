# Delivery and verification record

## Isolation

Source edits and game operations are confined to `%USERPROFILE%\Downloads\OpenAoK-Expansion-Dev`, branch
`total-war-expansion`. Initial working tree was clean. Base commit:
`40a45f767964a09959da5625f218afaf7450efca`.
No protected playable directory or original game installation was inspected,
modified, tested or executed. No game assets were copied in this milestone.
No new playable installation was created.

## Content and licensing inventory

| Incorporated category | New entries |
|---|---:|
| Civilizations / civilization bonuses | 0 |
| Units / unique units / siege | 0 |
| Technologies / differentiated trees | 0 |
| Buildings / architecture sets | 0 |
| Maps / mod AI scripts | 0 |

Original Total War content and simulation sources are unchanged. Population
10,000, Massive/Colossal, batch recruitment, extra speeds, optional economy
and infinite resources, font/stability/victory fixes remain inherited from
the base; this is source preservation, not new execution evidence.
In particular `five-percent-pop` is still excluded from population scaling
in `src/ai/Brain.cpp`, preserving the original AI viability threshold of 10.

New tools/tests/documentation are original project code under the repository's
MIT license. The dumper still uses vendored genieutils under its existing LGPL
terms and its existing miniz/zlib dependency. Existing third-party notices and
licenses are retained. No mod code, proprietary binaries, graphics, music,
language resources or extracted game tables are included. No redistribution
permission has been established for any mod asset. A download link or author
credit does not establish such permission. Legal-copy ownership and resource
redistribution are distinct requirements.

## Executed checks and limits

- Repository path, clean starting tree, base commit, local branch and origin
  URL checked. Exclusive expansion branch did not exist remotely at first check.
- Source audit and upstream research completed as described in COMPATIBILITY.md.
- `git diff --check`: passed before publication.
- Local Python fixture suite attempted: blocked by access-denied errors on
  Python-created temporary directories, both institutional TEMP and workspace
  scratch. No privilege elevation or security changes requested. Tests moved
  from TemporaryDirectory to normal workspace fixture directories; their next
  execution is assigned to GitHub Actions, not another blocked local attempt.
  The first attempt used the Python default TEMP location; it was stopped.
  No blocked temporary directory was force-cleaned or had its ACL changed.
- No local CMake/C++ compiler found on PATH. Local compilation was not attempted.
- Direct Git network access failed through configured proxy `127.0.0.1`.
  That path was stopped. Authorized GitHub connector is used for publication;
  proxy settings are unchanged.
- Local `git add` failed because `.git/index.lock` cannot be created; `.git`
  is read-only under this session's filesystem policy. No retry or escalation.
  Commits are created on the authorized GitHub connector. Local working files
  remain present, but local HEAD/upstream metadata cannot be synchronized in
  this session (upstream still names origin/total-war; no push targets it).
- No `tools/check_determinism.sh` run: needs compiler and private original data.
  The existing CI simulation floating-point source gate remains enabled.
- New C++ header tests and Python metadata tests use generated fixtures only.
  They test identification, malformed/truncated inputs, bounded reads, DRS
  offsets, private-directory restrictions and read-only behavior. Synthetic
  fixtures are not real DATs, sprites or playable civilizations.

| Required game check | This milestone |
|---|---|
| Start game, original/new civ selection, create match | Not executed; original resources unavailable in workspace |
| Produce original/new units, research, age advance, build, combat | Not executed |
| AI, Regicide, Random Map, Death Match | Not executed |
| Legitimate victory/defeat, no premature surrender | Not executed; previous evidence in docs/survival-five-player.md belongs to earlier builds |
| High population, Massive/Colossal | Not executed |
| Save/load | Not executed |
| Windows compilation / new fixture tests | Passed in Actions; see BUILD-RESULTS.md for exact source commit, tests and hashes |

## Continue from here

First obtain the user's legal classic FE package path and version, AoC data and
permission/readme files. Copy into `private-expansion/forgotten/` without
modifying the source. Do not search protected installations indiscriminately.
Run `python tools/data/inspect_expansion.py private-expansion/forgotten` and save
the output outside the inspected directory, under private-expansion.
Then follow the compatibility document's integration sequence. Do not advertise
or install a playable expansion until the listed game checks have run.
