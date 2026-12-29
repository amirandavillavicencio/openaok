param([Parameter(Mandatory=$true)][string]$TestBuild, [switch]$Quick, [switch]$SurvivalOnly)
# Use a private build folder prepared with local licensed resources.
$ErrorActionPreference = 'Stop'
$testDir = (Resolve-Path -LiteralPath $TestBuild).Path
$oldOnly = $env:AOE_VERIFY_ONLY
$oldMode = $env:AOE_ENDURANCE_MODE
$oldLog = $env:AOE_VICTORY_LOG
try {
    $names = @('victoryintegrity','victoryboundaries','victory','cheats','modes','garrison','spies','score','lobbyvictory','scenariovictory','totalwar','fontfallback')
    if (!$Quick) { $names += 'victoryendurance' }
    if ($SurvivalOnly) { $names = @('survivalfive') }
    Remove-Item Env:AOE_ENDURANCE_MODE -ErrorAction SilentlyContinue
    $env:AOE_VICTORY_LOG = Join-Path $testDir 'victory-validation-audit.jsonl'
    $env:AOE_VERIFY_ONLY = $names -join ','
    $out = Join-Path $testDir 'victory-validation.out'
    $p = Start-Process -FilePath (Join-Path $testDir 'OpenAoK.exe') -ArgumentList '--verify','120' -WorkingDirectory $testDir -WindowStyle Hidden -Wait -PassThru -RedirectStandardOutput $out -RedirectStandardError (Join-Path $testDir 'victory-validation.err')
    if ($p.ExitCode -ne 0) { throw "Victory validation exited $($p.ExitCode); inspect $out" }
    foreach ($name in $names) {
        if (!(Select-String -LiteralPath $out -Pattern "^$name=ok$")) { throw "Missing $name=ok" }
    }
    Write-Output "victory-validation=ok ($($names.Count) groups, clean process exit; quick=$Quick)"
} finally {
    $env:AOE_VERIFY_ONLY = $oldOnly
    $env:AOE_ENDURANCE_MODE = $oldMode
    $env:AOE_VICTORY_LOG = $oldLog
}
