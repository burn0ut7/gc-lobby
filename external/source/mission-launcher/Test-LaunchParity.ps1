# An offline plan exercises the same merge used to generate the live server JSON.
$ErrorActionPreference = 'Stop'
$root = [IO.Directory]::CreateDirectory((Join-Path $env:TEMP ([guid]::NewGuid().ToString()))).FullName
try {
    $launcher = Join-Path $PSScriptRoot 'Start-GCMission.ps1'
    $owner = '62D55563549DA97C'
    $blood = '62FCEB51DF8527B6'
    $csi = '5B0D1E4380971EBD'
    $metadata = @{
        format='gc-mission-launch-v1'; scenario='{AAAAAAAAAAAAAAAA}Missions/Test.conf'
        world='{BBBBBBBBBBBBBBBB}Worlds/Test.ent'; ownerId=$owner
        coverage='reviewed mission runtime requirements'; requiredAddonIds=@($owner,$csi)
    }
    $mission = Join-Path $root 'mission.json'
    $config = Join-Path $root 'config.json'
    $metadata | ConvertTo-Json | Set-Content -LiteralPath $mission
    @{scenario=$metadata.scenario;world=$metadata.world;requiredAddonIds=@('CCCCCCCCCCCCCCCC')} |
        ConvertTo-Json | Set-Content -LiteralPath (Join-Path $root 'assignment.json')
    function Invoke-WebRequest($Uri, [switch]$UseBasicParsing, $TimeoutSec) {
        $id = [regex]::Match($Uri, '[0-9A-F]{16}').Value
        $asset = @{id=$id;name=$id;currentVersionNumber='1.0.0';dependencies=@()
            versions=@(@{version='1.0.0';published=$true;dependenciesCount=0})}
        $body = @{props=@{pageProps=@{asset=$asset}}} | ConvertTo-Json -Depth 8 -Compress
        [pscustomobject]@{Content='<script id="__NEXT_DATA__">'+$body+'</script>'}
    }
    $options = @{Mission=$mission;Config=$config;PlanOnly=$true;ProfileDirectory=$root}
    foreach ($includeBlood in @($true,$false)) {
        $mods = @(@{modId=$csi;name='CSI';required=$false;version='1.2.3'})
        if ($includeBlood) { $mods += @{modId=$blood;name='Improved Blood Effect'} }
        @{game=@{mods=$mods}} | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $config
        $manual = & $launcher @options
        $managed = & $launcher @options -WorkerDirectory $root
        if (($manual | ConvertTo-Json -Depth 8) -cne ($managed | ConvertTo-Json -Depth 8)) {
            throw 'Manual and managed launch plans differ.'
        }
        $expected = @($csi,$owner)
        if ($includeBlood) { $expected += $blood }
        if (Compare-Object $expected @($managed.mods.modId)) { throw 'Unexpected mod selection.' }
        if (!($managed.mods | Where-Object modId -eq $csi).required) { throw 'Mission requirement lost on overlap.' }
        if ($managed.mods | Where-Object { $_.PSObject.Properties['version'] }) { throw 'Workshop launch pinned a mod version.' }
    }
    Write-Output 'Manual and managed plans match before and after editing the server baseline.'
    # Reproduce the empty slots in Chernarus Minus and Minus Building Pack.
    & {
        $null = . $launcher @options
        $map = Join-Path $root 'map.gproj'
        $pack = Join-Path $root 'pack.gproj'
        'GameProject { ID "ChernarusMinus" GUID "665D1AA55B5D8076" Dependencies { "672166DE5926F11F" "" } }' | Set-Content $map
        'GameProject { ID "MinusBuildingPack" GUID "672166DE5926F11F" Dependencies { "58D0FB3206B6F859" "" } }' | Set-Content $pack
        $index = Get-Projects @($map,$pack) @()
        $found = Get-Dependencies $index @('665D1AA55B5D8076')
        if ($found.Count -ne 2 -or !$found.ContainsKey('672166DE5926F11F')) { throw 'Lost a real dependency.' }
        $index['672166DE5926F11F'].dependencies = @('bad')
        try { Get-Dependencies $index @('665D1AA55B5D8076'); throw 'Accepted malformed dependency.' }
        catch { if ($_.Exception.Message -notlike "*Invalid addon GUID 'bad'*MinusBuildingPack*") { throw } }
        $index.Remove('672166DE5926F11F')
        try { Get-Dependencies $index @('665D1AA55B5D8076'); throw 'Accepted missing dependency.' }
        catch { if ($_.Exception.Message -notlike '*Cannot verify dependency 672166DE5926F11F*') { throw } }
    }
    # A new mission can depend on unrelated projects with empty slots at any depth.
    & {
        $folder = [IO.Directory]::CreateDirectory((Join-Path $root 'Synthetic')).FullName
        $header = Join-Path $folder 'NewMission.conf'
        'GameProject { ID "Demo" GUID "1111111111111111" Dependencies { "" "2222222222222222" "" } }' | Set-Content "$folder/addon.gproj"
        'GC_MissionHeader { World "{4444444444444444}Worlds/Test.ent" m_aRuntimeAddonIds { "1111111111111111" } }' | Set-Content $header
        'MetaFileClass { Name "{3333333333333333}NewMission.conf" }' | Set-Content "$header.meta"
        'GameProject { ID "Library" GUID "2222222222222222" Dependencies { "" "" } }' | Set-Content "$root/library.gproj"
        '{"game":{"mods":[]}}' | Set-Content "$root/empty.json"
        $plan = & $launcher $header -Local -PlanOnly -Config "$root/empty.json" -Project "$root/library.gproj" -ProfileDirectory $root
        if (($plan.localAddonIds -join ',') -ne '1111111111111111,2222222222222222') { throw 'Unexpected synthetic mission dependencies.' }
    }
    $extra='CCCCCCCCCCCCCCCC'
    $choice=@{standard=$false;exclude=@($csi);include=@($extra);optional=@($extra)}
    $job=@{scenario=$metadata.scenario;world=$metadata.world;modSelection=$choice}
    $job | ConvertTo-Json -Depth 5 | Set-Content (Join-Path $root 'assignment.json')
    $custom=& $launcher @options -WorkerDirectory $root
    if (($custom.mods.modId -join ',') -ne "$owner,$extra" -or $custom.mods[1].required -ne $false) {
        throw 'Mod overrides did not replace baseline, omit the header root and add an optional root.'
    }
    $choice.exclude=@($owner)
    $job | ConvertTo-Json -Depth 5 | Set-Content (Join-Path $root 'assignment.json')
    try {
        & $launcher @options -WorkerDirectory $root
        throw 'Mission owner could be excluded.'
    } catch { if ($_.Exception.Message -notlike 'Cannot skip mission infrastructure*') { throw } }

    # Stand-ins exercise the real launch path without downloading or starting Reforger.
    $server = [IO.Directory]::CreateDirectory((Join-Path $root 'Test Server')).FullName
    $steam = Join-Path $root 'Steam Test.cmd'
    $exe = Join-Path $server 'ArmaReforgerServer.exe'
    Add-Type -OutputAssembly $exe -OutputType ConsoleApplication -TypeDefinition @'
public class TestServer {
    public static int Main() {
        System.IO.File.WriteAllText("started", "");
        return 17;
    }
}
'@
    $options.Remove('PlanOnly')
    $options.ServerExe = $exe
    $options.SteamCmd = $steam
    foreach ($code in 8,0) {
        @('@echo off','echo %* > "%~dp0args.txt"', "exit /b $code") | Set-Content -Encoding Ascii -LiteralPath $steam
        try { & $launcher @options; throw 'Expected launch to stop.' }
        catch {
            if ($code -and $_.Exception.Message -ne "SteamCMD server update failed (exit code $code).") { throw }
            if (!$code -and $_.Exception.Message -notlike '*exited before mission readiness (code 17)*') { throw }
        }
        $actual = (Get-Content -Raw -LiteralPath (Join-Path $root 'args.txt')).Trim()
        if ($actual -cne ('+@ShutdownOnFailedCommand 1 +force_install_dir "' + $server + '" +login anonymous +app_update 1874900 +quit')) {
            throw "Unexpected SteamCMD arguments: $actual"
        }
        if ((Test-Path -LiteralPath (Join-Path $server 'started')) -ne ($code -eq 0)) { throw 'Server update gate failed.' }
    }
    Write-Output 'Only a successful SteamCMD update permits server startup.'
} finally {
    [IO.Directory]::Delete($root, $true)
}
