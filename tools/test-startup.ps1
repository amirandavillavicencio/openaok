param([Parameter(Mandatory=$true)][string]$TestBuild)
# TestBuild must be a private, independent build folder with ../assets and
# ../original_game_1999 prepared locally. Never use the playable installation.
$ErrorActionPreference = 'Stop'
$testDir = (Resolve-Path -LiteralPath $TestBuild).Path
$exe = Join-Path $testDir 'OpenAoK.exe'
$oldMatrix = $env:AOE_STARTUP_MATRIX
$oldOnly = $env:AOE_VERIFY_ONLY
try {
    $env:AOE_STARTUP_MATRIX = '1'
    $out = Join-Path $testDir 'startup-matrix.out'
    $err = Join-Path $testDir 'startup-matrix.err'
    $p = Start-Process -FilePath $exe -ArgumentList '--game' -WorkingDirectory $testDir -WindowStyle Hidden -Wait -PassThru -RedirectStandardOutput $out -RedirectStandardError $err
    if ($p.ExitCode -ne 0) { throw "Startup matrix exited $($p.ExitCode); inspect $out and $err" }
    $passed = @(Select-String -LiteralPath $out -Pattern '^\[StartupCheck\] passed ')
    if ($passed.Count -ne 15) { throw "Expected 15 completed games, got $($passed.Count)" }
    foreach ($size in @(120,200,240,512,1024)) {
        foreach ($mode in @(0,1,2)) {
            $capture = Get-Item -LiteralPath (Join-Path $testDir "startup-$size-$mode.bmp")
            if ($capture.Length -le 54) { throw "Empty capture: $capture" }
        }
    }
    $env:AOE_STARTUP_MATRIX = $null
    $env:AOE_VERIFY_ONLY = 'totalwar,modes,fontfallback'
    $verifyOut = Join-Path $testDir 'startup-verify.out'
    $p = Start-Process -FilePath $exe -ArgumentList '--verify','120' -WorkingDirectory $testDir -WindowStyle Hidden -Wait -PassThru -RedirectStandardOutput $verifyOut -RedirectStandardError (Join-Path $testDir 'startup-verify.err')
    if ($p.ExitCode -ne 0) { throw "Verification exited $($p.ExitCode)" }
    foreach ($name in @('totalwar','modes','fontfallback')) {
        if (!(Select-String -LiteralPath $verifyOut -Pattern "^$name=ok$")) { throw "Missing $name=ok" }
    }
    Write-Output 'startup-matrix=ok (15 games, captures and clean process exit); totalwar,modes,fontfallback=ok'
} finally {
    $env:AOE_STARTUP_MATRIX = $oldMatrix
    $env:AOE_VERIFY_ONLY = $oldOnly
}
