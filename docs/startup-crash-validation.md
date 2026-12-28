# Windows crash investigation — 2026-12-28

Status: a reproducible shutdown access violation is fixed. The reported
Regicide startup fault is not yet confirmed fixed.

The working tree was clean at b292250; no Antigravity edits were discarded.
The playable installation was read only. Executables and licensed resources
were copied into the ignored `.local-test` directory. No game resources are
included in commits or artifacts.

## Reproduction and correction

The b292250 Windows executable, SHA-256
`956cdfdd0766b87ca567e50451a52913701794aeb4108340dd712c766ad0638e`,
generated screenshots but exited with -1073741819 in all 12 independent tests:
Random Map, Death Match and Regicide on Fortress with four seats, at normal,
giant, massive and colossal sizes. A Regicide giant run advanced 120 simulated
seconds also captured its frame then exited with that code.

The 2a213af diagnostic executable completed all 15 successive games in one
process, then also exited -1073741819. Captures alone are not a passing test.

`Window::Shutdown` destroyed SDL's renderer before the global GraphicCache
and TextureManager destructors freed their texture pointers. SDL already
destroys associated textures with the renderer. The correction empties those
caches while the renderer is still alive; subsequent static cleanup is empty.

## Validation of 6143661

Built by GitHub Actions (Windows workflow, existing hardening and PE resource
checks retained):
https://github.com/amirandavillavicencio/openaok/actions/runs/52349720032

Run from the repository with an independent resource-bearing build folder:

```powershell
./tools/test-startup.ps1 -TestBuild .local-test/build
```

Observed result:

```text
startup-matrix=ok (15 games, captures and clean process exit); totalwar,modes,fontfallback=ok
```

The matrix reuses one renderer across Random Map, Death Match and Regicide,
four seats of different civilizations, Fortress, 10,000 population limit,
and map sides 120, 200, 240, 512 and 1024. Each game runs 120 rendered frames.
The existing headless checks cover modes, Total War options, recruitment,
economy, serialization, routing and font fallback. This is startup/transition
coverage, not a sustained 10,000-unit-per-player stress test.

Executable SHA-256:
`6cc0de24dc99e034e660e5b1354726bf5fce27af258d9999868cae08047d9dad`

Actions artifact ZIP digest:
`fb19685f6db8ac51bc2738c71ed1ff5148445cec8e45eb0da5cc398b0e52edb6`

## Remaining investigation

The supplied logs describe Arabia followed by Fortress and stop after loading
40 textures (183 MB). Historical Windows events report RVA 0x1d950; disassembly
of b292250 places that instruction in retrieval of the Transform component
(EnTT type hash 0x00cddf62). A call stack and exact seed/setup are still missing.
The new matrix did not reproduce that startup fault. The resource-lifetime
fix must not be presented as proof that this separate startup fault is fixed.
