param([Parameter(Mandatory=$true)][string]$TestBuild)
# Use a private build folder prepared with local licensed resources.
$ErrorActionPreference = 'Stop'
$testDir = (Resolve-Path -LiteralPath $TestBuild).Path
$oldOnly = $env:AOE_VERIFY_ONLY
try {
    $names = @('victoryboundaries','victory','cheats','modes','garrison','spies','score','lobbyvictory','scenariovictory','totalwar','fontfallback')
    $env:AOE_VERIFY_ONLY = $names -join ','
    $out = Join-Path $testDir 'victory-validation.out'
    $p = Start-Process -FilePath (Join-Path $testDir 'OpenAoK.exe') -ArgumentList '--verify','120' -WorkingDirectory $testDir -WindowStyle Hidden -Wait -PassThru -RedirectStandardOutput $out -RedirectStandardError (Join-Path $testDir 'victory-validation.err')
    if ($p.ExitCode -ne 0) { throw "Victory validation exited $($p.ExitCode); inspect $out" }
    foreach ($name in $names) {
        if (!(Select-String -LiteralPath $out -Pattern "^$name=ok$")) { throw "Missing $name=ok" }
    }
    Write-Output 'victory-validation=ok (11 groups, clean process exit)'
} finally {
    $env:AOE_VERIFY_ONLY = $oldOnly
}
