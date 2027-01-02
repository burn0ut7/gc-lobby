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
        if ($mode -eq 'duplicate') { $paths += @{type='blob';path='Configs/Missions/Other/Test.conf'} }
        if ($mode -eq 'configs') { $paths = @(@{type='blob';path='Configs/Missions/Test.conf'}) }
        return @{tree=$paths;truncated=$false}
    }
    @{object=@{sha=('a' * 40)}}
}
function Invoke-WebRequest($Uri, [switch]$UseBasicParsing, $OutFile, $TimeoutSec) {
    if ($Uri -like '*/PublishedMissionPackages/*') { throw 'Expected the shared mission repository' }
    if ($mode -eq 'unavailable') { throw 'HTTP error' }
    $owner = if ($mode -eq 'launch-capture') { '62D55563549DA97C' } else { '2222222222222222' }
    if ($mode -in @('capture','launch-capture','bad-capture') -and $Uri -like '*.conf') {
        $capturedWorld = if ($mode -eq 'bad-capture') { 'DDDDDDDDDDDDDDDD' } else { 'CCCCCCCCCCCCCCCC' }
        [IO.File]::WriteAllText($OutFile, ('GC_MissionHeader {{ World "{{CCCCCCCCCCCCCCCC}}Worlds/Test.ent" m_sCapturedWorldGuid "{0}" m_aCapturedAddonIds {{ "3333333333333333" }} m_bExternalCatalog 1 }}' -f $capturedWorld))
        return
    }
    if ($mode -in @('runtime','configs') -and $Uri -like '*.conf') {
        [IO.File]::WriteAllText($OutFile, 'GC_MissionHeader { World "{CCCCCCCCCCCCCCCC}Worlds/Test.ent" m_aRuntimeAddonIds { "3333333333333333" } m_GC_GeneratedMetadata GC_GeneratedMissionMetadata { m_aReferencedAddonIds { "UnusedGuns" } } }')
        return
    }
    $content = switch -Wildcard ($Uri) {
        '*/addon.gproj' { 'GameProject {{ ID "Test" GUID "{0}" Dependencies {{ "" "1111111111111111" "" "2222222222222223" "" }} }}' -f $owner }
        '*.meta' {
            if ($mode -eq 'bad') { 'MetaFileClass { Name "{BBBBBBBBBBBBBBBB}Missions/Test.conf" }' }
            elseif ($mode -eq 'configs') { 'MetaFileClass { Name "{AAAAAAAAAAAAAAAA}Configs/Missions/Test.conf" }' }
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
if (($byName.githubOwnerDependencies -join ',') -ne '1111111111111111,2222222222222223') { throw 'Unexpected GitHub project dependencies' }
$mode = 'configs'
$byConfig = Get-GitHubMission ([pscustomobject]@{id=$null;path='Test.conf'})
if ($byConfig.scenario -ne '{AAAAAAAAAAAAAAAA}Configs/Missions/Test.conf') { throw 'Create Mission Data header not resolved' }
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
foreach ($mode in @('runtime','capture','bad-capture','legacy','unavailable','bad')) {
    $failure = $null
    $result = $null
    try { $result = Get-GitHubMission $requested } catch { $failure = $_ }
    switch ($mode) {
        'runtime' { if ($failure -or ($result.requiredAddonIds -join ',') -ne '2222222222222222,3333333333333333') { throw "Shared mission lookup failed: $failure" } }
        'capture' { if ("$failure" -notlike '*no verified runtime addon list*') { throw "Accepted unverified capture requirements: $failure" } }
        'bad-capture' { if ("$failure" -notlike '*no verified runtime addon list*') { throw "Accepted unverified bad-capture requirements: $failure" } }
        'legacy' { if ("$failure" -notlike '*no verified runtime addon list*') { throw "Accepted unverified legacy requirements: $failure" } }
        'unavailable' { if ("$failure" -notlike '*HTTP error*') { throw 'Unexpected fallback on server error' } }
        'bad' { if ($result -or $failure) { throw 'Accepted invalid registered scenario' } }
    }
}

$root = [IO.Directory]::CreateDirectory((Join-Path $env:TEMP ([guid]::NewGuid().ToString()))).FullName
try {
    $mode = 'launch-capture'
    $owner = '62D55563549DA97C'
    $logs = [IO.Directory]::CreateDirectory((Join-Path $root 'logs/current'))
    $addon = [IO.Directory]::CreateDirectory((Join-Path $root 'addons/Missions'))
    $target = '{AAAAAAAAAAAAAAAA}Missions/Test.conf'
    [IO.File]::WriteAllText((Join-Path $logs.FullName 'console.log'), "-gcLaunchId current -config test.json`nUnable to read the mission header '$target'")
    [IO.File]::WriteAllText((Join-Path $addon.FullName 'addon.gproj'), "GameProject { ID ""Test"" GUID ""$owner"" }")
    [IO.File]::WriteAllText((Join-Path $addon.FullName 'ServerData.json'), '{"id":"62D55563549DA97C","revision":{"version":"1.0.15","scenarios":[]}}')
    # Empty PAC1 archive. The scenario catalogue alone cannot establish absence.
    [IO.File]::WriteAllBytes((Join-Path $addon.FullName 'data.pak'), [Text.Encoding]::ASCII.GetBytes("FORM`0`0`0$([char]4)PAC1"))
    if (Get-HeaderFailureHint $root 'previous' $target $owner $root) { throw 'Used a stale launch log' }
    if (Get-HeaderFailureHint $root 'current' 'another.conf' $owner $root) { throw 'Used a different scenario' }
    $hint = Get-HeaderFailureHint $root 'current' $target $owner $root
    if ($hint -notlike '*version 1.0.15 has no readable Missions/Test.conf*') { throw "Missing Workshop diagnosis: $hint" }
    $launch = [pscustomobject]@{githubOwner=$owner; scenario=$target}
    function Get-WorkshopRelease($id) { [pscustomobject]@{version=$latest} }
    $latest = '1.0.15'
    try {
        Assert-WorkshopMissionReady $root $launch
        throw 'Allowed a known missing mission before server handoff'
    } catch { if ($_.Exception.Message -notlike '*Stopped before server handoff*') { throw } }
    $latest = '1.0.16'
    Assert-WorkshopMissionReady $root $launch
    Assert-WorkshopMissionReady (Join-Path $root 'cold') $launch
    $entries = @{}
    $entries[$owner] = @{version='1.0.15';required=$true}
    $packages = Get-Projects @() @((Join-Path $root 'addons'))
    Confirm-WorkshopPins $entries $packages $true
    try {
        Assert-WorkshopMissionReady $root $launch
        throw 'Allowed a known bad pinned mission'
    } catch { if ($_.Exception.Message -notlike '*Stopped before server handoff*') { throw } }
    $entries[$owner].version = '1.0.14'
    $latest = '1.0.15'
    Assert-WorkshopMissionReady $root $launch
    try {
        Confirm-WorkshopPins $entries $packages $true
        throw 'Accepted the wrong installed version'
    } catch { if ($_.Exception.Message -notlike 'Installed addon version mismatch*') { throw } }
    $entries = @{}

    $console = Join-Path $logs.FullName 'console.log'
    $diagnostics = Join-Path $root 'gc-launch.log'
    $state = @{offset=0;partial=''}
    $pins = @{$owner='1.0.19'}
    $prefix = "09:15:50.872 BACKEND      : Downloading $owner version "
    [IO.File]::WriteAllText($console, "09:15:47.722 ENGINE       : CLI Params: -gcLaunchId stale -config test.json`n${prefix}1.0.20`n")
    Read-WorkshopDownloads $state $root 'current' $pins $diagnostics
    if ($state.path) { throw 'Read downloads from a stale server' }
    [IO.File]::WriteAllText($console, "09:15:47.722 ENGINE       : CLI Params: -gcLaunchId current -config test.json`n${prefix}1.0.1")
    Read-WorkshopDownloads $state $root 'current' $pins $diagnostics
    [IO.File]::AppendAllText($console, "9`r`n")
    Read-WorkshopDownloads $state $root 'current' $pins $diagnostics
    Read-WorkshopDownloads $state $root 'current' $pins $diagnostics
    if ([IO.File]::ReadAllLines($diagnostics).Count -ne 1) { throw 'Lost or repeated download evidence' }
    [IO.File]::AppendAllText($console, "${prefix}1.0.20`n")
    try {
        Read-WorkshopDownloads $state $root 'current' $pins $diagnostics
        throw 'Allowed a conflicting download'
    } catch { if ($_.Exception.Message -notlike '*requested=1.0.19 downloading=1.0.20*') { throw } }
    # Existing installations report the source and destination of an update.
    $update = "22:52:01.511 BACKEND      : Updating $owner from"
    [IO.File]::AppendAllText($console, "$update 1.0.20 to 1.0.19`r`n")
    Read-WorkshopDownloads $state $root 'current' $pins $diagnostics
    if ([IO.File]::ReadAllLines($diagnostics).Count -ne 3) { throw 'Missed the requested downgrade' }
    [IO.File]::AppendAllText($console, "$update 1.0.19 to 1.0.20`r`n")
    try {
        Read-WorkshopDownloads $state $root 'current' $pins $diagnostics
        throw 'Allowed an update away from a pin'
    } catch { if ($_.Exception.Message -notlike '*requested=1.0.19 downloading=1.0.20*') { throw } }

    # Grey Dawn's terrain and its building pack both have empty dependency slots.
    $terrain = Join-Path $root 'terrain.gproj'
    $buildings = Join-Path $root 'buildings.gproj'
    [IO.File]::WriteAllText($terrain, 'GameProject { ID "ChernarusMinus" GUID "665D1AA55B5D8076" Dependencies { "" "672166DE5926F11F" "" } }')
    [IO.File]::WriteAllText($buildings, 'GameProject { ID "MinusBuildingPack" GUID "672166DE5926F11F" Dependencies { "" } }')
    $installed = Get-Projects @($terrain,$buildings) @()
    $resolved = Get-Dependencies $installed @('665D1AA55B5D8076')
    if ($resolved.Count -ne 2 -or !$resolved.ContainsKey('672166DE5926F11F')) { throw 'Lost a real terrain dependency' }
    [IO.File]::WriteAllText($buildings, 'GameProject { ID "MinusBuildingPack" GUID "672166DE5926F11F" Dependencies { " " } }')
    try {
        $installed = Get-Projects @($terrain,$buildings) @()
        Get-Dependencies $installed @('665D1AA55B5D8076')
        throw 'Accepted a nonempty malformed project dependency'
    } catch { if ($_.Exception.Message -ne "Invalid addon GUID ' '") { throw } }
    try {
        Get-Dependencies $installed @('')
        throw 'Accepted an empty mission requirement'
    } catch { if ($_.Exception.Message -ne "Invalid addon GUID ''") { throw } }

    $config = Join-Path $root 'server.json'
    [IO.File]::WriteAllText($config, '{"game":{"mods":[]}}')
    [IO.File]::WriteAllText((Join-Path $root 'assignment.json'), '{"scenario":"{AAAAAAAAAAAAAAAA}Missions/Test.conf","world":"{CCCCCCCCCCCCCCCC}Worlds/Test.ent"}')
    try {
        & "$PSScriptRoot/Start-GCMission.ps1" -Mission '{AAAAAAAAAAAAAAAA}Missions/Test.conf' -Config $config -ProfileDirectory $root -WorkerDirectory $root -PlanOnly
        throw 'Managed launch accepted an editor snapshot.'
    } catch {
        if ($_.Exception.Message -notlike '*no verified runtime addon list*') { throw }
    }
} finally {
    [IO.Directory]::Delete($root, $true)
}

# Exercise the receipt path used after the game acknowledges a reviewed GC mission.
$scenario='{5C50C66D8367E646}Missions/Til/TrenchAssault.conf'
$world='{360FED920A0A73AC}worlds/Til/TrenchAssault/TrenchAssault.ent'
$worldPath=(Get-Resource $world '.ent').path
$nonce='62f27ae1-152e-4791-8e9b-d7317b146ec7'
$metadata=[pscustomobject]@{scenario=$scenario;world=$world;ownerId=$missions;githubOwner=$missions;coverage='reviewed mission runtime requirements';requiredAddonIds=@($missions,$coreId)}
$owner=[pscustomobject]@{name='GlobalConflictsMissionsDev';directory=$PSScriptRoot}
$selected=@{}; $selected[$missions]=$owner; $selected[$coreId]=[pscustomobject]@{name='Core'}
$receipt=[pscustomobject]@{version=1;launchId=$nonce;scenario=$scenario;world=$world;worldFile=$worldPath;headerWorldFile=$worldPath}
$mounted=@($missions,$coreId)
function Read-PackedMission { throw 'Packed header lookup attempted' }
Assert-RuntimeReceipt $receipt $nonce $scenario $world $null $selected $mounted
Confirm-InstalledMission $metadata $owner $requested $mounted
foreach ($field in 'launchId','scenario','world','worldFile','addons') {
    $bad=$receipt.psobject.Copy()
    $actual=$mounted
    if ($field -eq 'addons') { $actual=@($missions) } else { $bad.$field='wrong' }
    try {
        Assert-RuntimeReceipt $bad $nonce $scenario $world $null $selected $actual
        throw "Accepted incorrect $field"
    } catch { if ($_.Exception.Message -notlike 'Server receipt differs*') { throw } }
}
try {
    Confirm-InstalledMission $metadata $owner $requested @($missions)
    throw 'Accepted missing required addon'
} catch { if ($_.Exception.Message -notlike 'Required Workshop addon*') { throw } }
$metadata.coverage='authored_container_graph_partial'
Confirm-InstalledMission $metadata $owner $requested $mounted
$metadata.githubOwner=$null
try {
    Confirm-InstalledMission $metadata $owner $requested $mounted
    throw 'Skipped independent header validation for a local source'
} catch { if ($_.Exception.Message -ne 'Packed header lookup attempted') { throw } }
