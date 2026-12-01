#requires -Version 5.1
# Only run the profile handoff function, never launch the engine.
$ErrorActionPreference = 'Stop'
$source = Join-Path $PSScriptRoot 'Start-GCMission.ps1'
$ast = [Management.Automation.Language.Parser]::ParseFile($source,[ref]$null,[ref]$null)
$fn = $ast.Find({param($node) $node -is [Management.Automation.Language.FunctionDefinitionAst] -and $node.Name -eq 'Enter-LaunchProfile'},$false)
. ([scriptblock]::Create($fn.Extent.Text))
$profilePath = [IO.Directory]::CreateDirectory((Join-Path $env:TEMP ('gc-profile-test-' + [guid]::NewGuid()))).FullName
$marker = Join-Path $profilePath 'gc-launch.active'
$id = [guid]::NewGuid()
$stop = Join-Path $profilePath "gc-launch.stop.$id"
$valid = "Launch $id, scenario {65AC7EBEA742E690}Missions/Raid.conf, profile $profilePath"
$exe = 'ArmaReforgerServer.exe'
$held = $null
function Get-CimInstance { if ($script:queryFails) { throw 'CIM unavailable' }; $script:processes }
function ExpectBlocked([scriptblock]$action) {
    try { $unexpected = & $action } catch { return }
    if ($unexpected -is [IDisposable]) { $unexpected.Dispose() }
    throw 'Expected the profile claim to fail.'
}
try {
    $script:processes = @([pscustomobject]@{Name=$exe;ProcessId=123})
    [IO.File]::WriteAllText($marker,$valid)
    ExpectBlocked { Enter-LaunchProfile $profilePath $exe $true }
    $script:processes = @()
    $script:queryFails = $true
    ExpectBlocked { Enter-LaunchProfile $profilePath $exe $true }
    if ([IO.File]::ReadAllText($marker) -ne $valid) { throw 'Live or uninspectable marker changed.' }
    $script:queryFails = $false
    [IO.File]::WriteAllText($marker,'unknown owner')
    ExpectBlocked { Enter-LaunchProfile $profilePath $exe $true }
    if ([IO.File]::ReadAllText($marker) -ne 'unknown owner') { throw 'Unknown marker changed.' }
    [IO.File]::WriteAllText($marker,$valid)
    [IO.File]::WriteAllText($stop,'')
    $held = Enter-LaunchProfile $profilePath $exe $true
    if ([IO.File]::Exists($marker) -or [IO.File]::Exists($stop)) { throw 'Orphan state survived recovery.' }
    ExpectBlocked { Enter-LaunchProfile $profilePath $exe $false }
    $held.Dispose()
    # A live owner releases its actual exclusive file lock in response to the stop signal.
    $job = Start-Job -ArgumentList $profilePath,$marker,$valid,$stop -ScriptBlock {
        param($dir,$marker,$valid,$stop)
        $lock = [IO.File]::Open((Join-Path $dir 'gc-launch.lock'),'OpenOrCreate','ReadWrite','None')
        try {
            [IO.File]::WriteAllText($marker,$valid)
            $timer = [Diagnostics.Stopwatch]::StartNew()
            while (![IO.File]::Exists($stop) -and $timer.Elapsed.TotalSeconds -lt 10) { Start-Sleep -Milliseconds 50 }
            if (![IO.File]::Exists($stop)) { throw 'No handoff signal.' }
            [IO.File]::Delete($stop); [IO.File]::Delete($marker)
        } finally { $lock.Dispose() }
    }
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while (![IO.File]::Exists($marker) -and $timer.Elapsed.TotalSeconds -lt 10) { Start-Sleep -Milliseconds 50 }
    $held = Enter-LaunchProfile $profilePath $exe $true
    $null = Wait-Job $job -Timeout 10
    Receive-Job $job
    Write-Host 'PASS: orphan recovery, child process protection, failed inspection, unknown marker, exclusive lock and live handoff.'
} finally {
    if ($held) { $held.Dispose() }
    if ($job) { Remove-Job $job -Force }
    foreach ($name in @($marker,$stop,(Join-Path $profilePath 'gc-launch.lock'))) { [IO.File]::Delete($name) }
    [IO.Directory]::Delete($profilePath)
}
