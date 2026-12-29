# Milestone 1: actual build and test results

Date: 2026-12-29. Source commit built:
`1a917517411ba24883aef79cec5eddcecd84b093`.

Run: https://github.com/amirandavillavicencio/openaok/actions/runs/52530938614

Windows job `162523951967`: **success**. One build was started. No rerun.
The tag release job was skipped; no release tag, main/total-war commit or
playable installation was created.

## Executed successfully in GitHub Actions

- Existing simulation floating-point source gate.
- All 12 Python metadata tests, zero failures and zero skips; log reports
  `Ran 12 tests in 0.098s` and `OK`.
- Native C++17 compilation with `-Wall -Wextra -Werror` and execution of
  `test_dat_profile`: shared signature accepted for three explicit profiles,
  unknown profile/version, truncated/unterminated header, invalid compression
  and missing file rejected.
- MinGW-w64 compilation and linking of Windows `dump_dat.exe` and `OpenAoK.exe`.
- Windows PE resource-section checks for both executables.
- Packaging, file SHA-256 manifest generation and artifact upload.

Synthetic fixture tests do not establish full DAT parsing, DRS/SLP rendering,
AoC/FE gameplay, save compatibility or runtime determinism. The golden-state
determinism simulation and all game-mode checks remain **not executed** in
this milestone. The detailed required-game-test matrix is in STATUS.md.

## Artifact and checksums

Artifact `18150420122`, `OpenAoK-TotalWar-Expanded-dev`:
https://github.com/amirandavillavicencio/openaok/actions/runs/52530938614/artifacts/18150420122

Size reported by GitHub: 4,997,627 bytes. Expiration reported by GitHub:
2027-03-29. Download availability requires the usual GitHub artifact access.

**Outer GitHub artifact ZIP** SHA-256, from the upload log and artifact digest:

```text
f5c0de355568325775cb24eb5f08a3c85e15eb8d45edfd6005d6d130fbb6051c
```

**build/OpenAoK.exe** SHA-256, from the build's file checksum step:

```text
3131b03d5d1ce516f4bf8798839ff524cd20e8b39da6fc9bdeb3a601d4bd8d12
```

**build/data-tools/dump_dat.exe** SHA-256:

```text
385715f536db5c8b125c179e5295ef3e1ce5b04c6930fff2615aa3ccd169224b
```

The artifact contains `OpenAoK-TotalWar-Expanded-dev.zip`,
`ZIP-SHA256SUMS.txt` (the **inner** installation ZIP's checksum), and
`FILES-SHA256SUMS.txt`. The outer and inner ZIP checksums are different;
do not compare the outer digest above with the inner archive. The inner
checksum was generated but redirected to the Actions step summary and is
supplied in its checksum file rather than reproduced here.

These are provider/build results, not a local independent byte verification.
The artifact was retrieved through the authorized GitHub connector; its
reusable file reference is not a local installed copy. No local ZIP extraction
or Windows execution was performed.

The engine executable hash exactly matches the previous Actions engine hash
documented in `docs/survival-five-player.md`. `git diff --exit-code -- src`
also passed locally. This is strong evidence of engine preservation; it does
not turn earlier gameplay runs into new expansion tests. The DAT diagnostic
tool is the binary that changed.

## Publication and continuation

Commits on `total-war-expansion`:

1. `86f80b421d177ffaab81cf8a2ccb326d44161539`: DAT profiles, private inspector
   and synthetic fixture checks.
2. `1a917517411ba24883aef79cec5eddcecd84b093`: compatibility documents and
   Windows build/package workflow; this is the artifact's source commit.
3. A subsequent documentation-only checkpoint records these results and audit
   clarifications; it intentionally skips CI to avoid rebuilding unchanged code.

Local `.git` is read-only in this session. Local HEAD remains at the original
base, with the source changes preserved as working files; upstream metadata
still names origin/total-war. Only the expansion branch was updated remotely.
Do not force-push the old local HEAD over the published expansion history.
Continue from the remote expansion branch in a session with authorized Git
metadata write access, retaining these working files until synchronization is
reviewed. No elevation or policy change is requested.

**Blocking input:** legal user-provided classic Forgotten Empires and AoC
package paths/version and resource permission/readme files. No additional
content has been admitted; the incorporated-content inventory remains zero.
No automatic installation in `OpenAoK-TotalWar-Expanded` is authorized or done.
