# Exercise the launcher's GitHub resolver against a synthetic published mission.
$ErrorActionPreference = 'Stop'
$ast = [Management.Automation.Language.Parser]::ParseFile(
    "$PSScriptRoot/Start-GCMission.ps1", [ref]$null, [ref]$null)
foreach ($fn in $ast.FindAll({ param($node) $node -is [Management.Automation.Language.FunctionDefinitionAst] }, $false)) {
    . ([scriptblock]::Create($fn.Extent.Text))
}
Add-Type -Path "$PSScriptRoot/GcNativeBlock.cs"
$requested = Get-Resource '{AAAAAAAAAAAAAAAA}Missions/Test.conf' '.conf'
function Invoke-RestMethod($Uri) {
    if ($Uri -like '*/git/trees/*') {
        $paths = @(@{type='blob';path='Missions/Test.conf'})
        if ($mode -eq 'duplicate') { $paths += @{type='blob';path='Missions/Other/Test.conf'} }
        return @{tree=$paths;truncated=$false}
    }
    @{object=@{sha=('a' * 40)}}
}
function Invoke-WebRequest($Uri, [switch]$UseBasicParsing, $OutFile, $TimeoutSec) {
    if ($Uri -like '*/PublishedMissionPackages/*') { throw 'Expected the shared mission repository' }
    if ($mode -eq 'unavailable') { throw 'HTTP error' }
    $owner = '2222222222222222'
    if ($mode -eq 'capture' -and $Uri -like '*.conf') {
        [IO.File]::WriteAllText($OutFile, 'GC_MissionHeader { World "{CCCCCCCCCCCCCCCC}Worlds/Test.ent" m_sCapturedWorldGuid "CCCCCCCCCCCCCCCC" m_aCapturedAddonIds { "3333333333333333" } m_bExternalCatalog 1 }')
        return
    }
    if ($mode -eq 'runtime' -and $Uri -like '*.conf') {
        [IO.File]::WriteAllText($OutFile, 'GC_MissionHeader { World "{CCCCCCCCCCCCCCCC}Worlds/Test.ent" m_aRuntimeAddonIds { "3333333333333333" } m_GC_GeneratedMetadata GC_GeneratedMissionMetadata { m_aReferencedAddonIds { "UnusedGuns" } } }')
        return
    }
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

$mode = 'runtime'
$byName = Get-GitHubMission ([pscustomobject]@{id=$null;path='Test.conf'})
if ($byName.scenario -ne '{AAAAAAAAAAAAAAAA}Missions/Test.conf') { throw 'Cold filename resolution failed' }
$mode = 'duplicate'
try {
    Get-GitHubMission ([pscustomobject]@{id=$null;path='Test.conf'})
    throw 'Accepted an ambiguous filename'
} catch {
    if ($_.Exception.Message -notlike '*Expected one GC Missions header*') { throw }
}

$missions = '62D55563549DA97C'
$units = '6156F2F771D5D73E'
$coreId = '623555110E2B2CA1'
$unused = '62A711001B8FDEEA'
function Get-WorkshopRelease($id,$pin) {
    $deps = @{}
    if ($id -in @($missions,$units)) { $deps[$coreId] = 'Core' }
    if ($mode -eq 'stale' -and $id -eq $units) { $deps[$unused] = 'Unused rifles' }
    [pscustomobject]@{id=$id;name=$id;version='1.0.0';deps=$deps}
}
$roots = [ordered]@{}
$roots[$missions] = @{required=$true}
$roots[$units] = @{required=$true}
$mode = 'slim'
$review = Get-WorkshopReview $roots $true
if ($review.unexpected.Count -or !$review.addons.ContainsKey($coreId)) { throw 'Matching public libraries rejected' }
$mode = 'stale'
$review = Get-WorkshopReview $roots $true
if (!$review.unexpected.ContainsKey("$units/$unused") -or $review.addons.ContainsKey($unused)) { throw 'Stale optional dependency accepted' }
foreach ($mode in @('runtime','capture','legacy','unavailable','bad')) {
    $failure = $null
    try { $result = Get-GitHubMission $requested } catch { $failure = $_ }
    switch ($mode) {
        'runtime' { if ($failure -or ($result.requiredAddonIds -join ',') -ne '2222222222222222,3333333333333333') { throw "Shared mission lookup failed: $failure" } }
        'capture' { if ($failure -or $result.coverage -ne 'authored_container_graph_partial' -or ($result.requiredAddonIds -join ',') -ne '2222222222222222,3333333333333333') { throw "Captured addon set or coverage changed: $failure" } }
        'legacy' { if ($failure -or $result.githubOwner -ne '2222222222222222') { throw "Legacy lookup failed: $failure" } }
        'unavailable' { if ("$failure" -notlike '*HTTP error*') { throw 'Unexpected fallback on server error' } }
        'bad' { if ($result -or $failure) { throw 'Accepted invalid registered scenario' } }
    }
}

# A legacy editor scan may contain unused addons, but explicit requirements still apply.
$metadata = [pscustomobject]@{scenario='mission';world='world';ownerId=$missions;githubOwner=$missions;coverage='reviewed mission runtime requirements';requiredAddonIds=@($missions,$coreId)}
$published = [pscustomobject]@{scenario='mission';world='world';ownerId=$missions;coverage='authored_container_graph_partial';declaredAddonIds=@($coreId);requiredAddonIds=@($missions,$coreId,$unused)}
$mounted = @($missions,$coreId)
Assert-PublishedMission $metadata $published $mounted
foreach ($case in 'missingReviewed','missingDeclared','changedWorld','changedReviewed','localSource') {
    $expected = $metadata.psobject.Copy()
    $installed = $published.psobject.Copy()
    $receipt = $mounted
    switch ($case) {
        missingReviewed { $receipt = @($coreId) }
        missingDeclared { $installed.declaredAddonIds = @($unused) }
        changedWorld { $installed.world = 'different' }

        changedReviewed { $installed.coverage = $expected.coverage }
        localSource { $expected.githubOwner = $null }
    }
    $rejected = $false
    try { Assert-PublishedMission $expected $installed $receipt } catch { $rejected = $true }
    if (!$rejected) { throw "Published header check accepted $case" }
}

$published | Add-Member requiredAddonVersions @("$coreId=0.0.1")
Assert-PublishedMission $metadata $published $mounted
