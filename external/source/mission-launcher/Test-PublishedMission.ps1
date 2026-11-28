# Exercise the launcher's GitHub resolver against a synthetic published mission.
$ErrorActionPreference = 'Stop'
$ast = [Management.Automation.Language.Parser]::ParseFile(
    "$PSScriptRoot/Start-GCMission.ps1", [ref]$null, [ref]$null)
foreach ($fn in $ast.FindAll({ param($node) $node -is [Management.Automation.Language.FunctionDefinitionAst] }, $false)) {
    . ([scriptblock]::Create($fn.Extent.Text))
}
Add-Type -Path "$PSScriptRoot/GcNativeBlock.cs"
$requested = Get-Resource '{AAAAAAAAAAAAAAAA}Missions/Test.conf' '.conf'
function Invoke-RestMethod { @{object=@{sha=('a' * 40)}} }
function Invoke-WebRequest($Uri, [switch]$UseBasicParsing, $OutFile, $TimeoutSec) {
    $package = $Uri.Contains('/PublishedMissionPackages/AAAAAAAAAAAAAAAA/addon/')
    if ($package -and $mode -in @('legacy','unavailable')) {
        $errorRecord = [Exception]::new('HTTP error')
        $status = if ($mode -eq 'legacy') { 404 } else { 503 }
        $errorRecord | Add-Member Response ([pscustomobject]@{StatusCode=$status})
        throw $errorRecord
    }
    $owner = if ($package) { '1111111111111111' } else { '2222222222222222' }
    $content = switch -Wildcard ($Uri) {
        '*/addon.gproj' { "GameProject { ID ""Test"" GUID ""$owner"" }" }
        '*.meta' {
            if ($mode -eq 'bad') { 'MetaFileClass { Name "{BBBBBBBBBBBBBBBB}Missions/Test.conf" }' }
            else { 'MetaFileClass { Name "{AAAAAAAAAAAAAAAA}Missions/Test.conf" }' }
        }
        '*.conf' { 'GC_MissionHeader { World "{CCCCCCCCCCCCCCCC}Worlds/Test.ent" m_GC_GeneratedMetadata GC_GeneratedMissionMetadata { m_iSchemaVersion 2 m_sResourceCoverage "authored_container_graph_partial" m_sWorld "{CCCCCCCCCCCCCCCC}Worlds/Test.ent" m_aLoadedAddons {} m_aReferencedAddonIds {} } }' }
        default { throw "Unexpected URI $Uri" }
    }
    [IO.File]::WriteAllText($OutFile,$content)
}
foreach ($mode in @('standalone','legacy','unavailable','bad')) {
    $failure = $null
    try { $result = Get-GitHubMission $requested } catch { $failure = $_ }
    switch ($mode) {
        'standalone' { if ($failure -or $result.githubOwner -ne '1111111111111111') { throw "Standalone lookup failed: $failure" } }
        'legacy' { if ($failure -or $result.githubOwner -ne '2222222222222222') { throw "Legacy lookup failed: $failure" } }
        'unavailable' { if ("$failure" -notlike '*HTTP error*') { throw 'Unexpected fallback on server error' } }
        'bad' { if ("$failure" -notlike '*disagrees*') { throw 'Accepted invalid registered scenario' } }
    }
}
