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
        if ($id -in @($owner,'623555110E2B2CA1')) {
            $asset.dependencies = @('',@{asset=@{id='65AD7D0D9941A380';name='ACE Core'}},@{asset=@{id=''}})
            $asset.versions[0].dependenciesCount = $asset.dependencies.Count
        }
        if ($id -eq '1111222233334444') {
            $asset.dependencies = @(@{asset=@{id='595F2BF2F44836FB';name='RHS'}})
            $asset.versions[0].dependenciesCount = 1
        }
        $body = @{props=@{pageProps=@{asset=$asset}}} | ConvertTo-Json -Depth 8 -Compress
        [pscustomobject]@{Content='<script id="__NEXT_DATA__">'+$body+'</script>'}
    }
    $options = @{Mission=$mission;Config=$config;PlanOnly=$true;ProfileDirectory=$root;AddonDownloadDirectory=$root}
    foreach ($includeBlood in @($true,$false)) {
        $mods = @(@{modId=$csi;name='CSI';required=$false;version='0.9.3'},@{modId=$owner;version='1.0.19'})
        if ($includeBlood) { $mods += @{modId=$blood;name='Improved Blood Effect';version=''} }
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
        if (($managed.mods | Where-Object modId -eq $csi).version -cne '0.9.3' -or
            ($managed.mods | Where-Object modId -eq $owner).version -cne '1.0.19' -or
            ($managed.mods | Where-Object { $_.modId -eq $blood -and $_.PSObject.Properties['version'] })) {
            throw 'Workshop version merge failed.'
        }
    }
    Write-Output 'Manual and managed plans match before and after editing the server baseline.'
    $web = @{standard=$true;include=@();exclude=@();optional=@();versions=@{}}
    foreach ($pin in @('', '1.0.18')) {
        if ($pin) { $web.versions[$owner]=$pin }
        @{scenario=$metadata.scenario;world=$metadata.world;modSelection=$web} |
            ConvertTo-Json -Depth 6 | Set-Content (Join-Path $root 'assignment.json')
        $plan = & $launcher @options -WorkerDirectory $root
        if ([string]($plan.mods | Where-Object modId -eq $owner).version -cne $pin -or
            ($plan.mods | Where-Object modId -eq $csi).version) { throw 'Website versions inherited config pins.' }
    }
    foreach ($bad in @('latest','1.2.x',123)) {
        @{game=@{mods=@(@{modId=$owner;version=$bad})}} | ConvertTo-Json -Depth 5 | Set-Content $config
        try { & $launcher @options; throw 'Accepted invalid pin' }
        catch { if ($_.Exception.Message -notmatch 'Invalid required addon version|Expected a version string') { throw } }
    }
    $bmp = '6730D59067916E3D'
    $fix = '68C322898FDCBBEA'
    foreach ($required in @($true,$false)) {
        @{game=@{mods=@(@{modId=$bmp;required=$required})}} |
            ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $config
        foreach ($params in @(@{},@{WorkerDirectory=$root})) {
            $result = & $launcher @options @params
            $patches = @($result.mods | Where-Object modId -eq $fix)
            if ($patches.Count -ne [int]$required -or ($required -and !$patches[0].required)) {
                throw "Incorrect Zagoria fix selection for required=$required"
            }
        }
    }
    $selection = @{standard=$false;exclude=@($fix);include=@($bmp);optional=@()}
    @{scenario=$metadata.scenario;world=$metadata.world;modSelection=$selection} |
        ConvertTo-Json -Depth 5 | Set-Content (Join-Path $root 'assignment.json')
    $result = & $launcher @options -WorkerDirectory $root
    if ($fix -in $result.mods.modId) { throw 'Excluded Zagoria fix was added.' }
    $patch = '69D0C0E789FF456C'
    foreach ($case in @(
        @{root='595F2BF2F44836FB';required=$true},
        @{root='1111222233334444';required=$true},
        @{root='595F2BF2F44836FB';required=$false},
        @{root='1337C0DE5DABBEEF';required=$true}
    )) {
        @{game=@{mods=@(@{modId=$case.root;required=$case.required})}} |
            ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $config
        $result = & $launcher @options
        if ($patch -in $result.mods.modId) {
            throw "Wrong patch selection for $($case.root), required=$($case.required)"
        }
    }
    $rhs = '595F2BF2F44836FB'
    $choice = @{standard=$false;exclude=@($patch);include=@($rhs);optional=@()}
    $job = @{scenario=$metadata.scenario;world=$metadata.world;modSelection=$choice}
    $job | ConvertTo-Json -Depth 5 | Set-Content (Join-Path $root 'assignment.json')
    $result = & $launcher @options -WorkerDirectory $root
    if ($patch -in $result.mods.modId) { throw 'An explicitly excluded patch was reintroduced.' }
    $choice.exclude = @()
    $choice.include = @($rhs,$patch)
    $job | ConvertTo-Json -Depth 5 | Set-Content (Join-Path $root 'assignment.json')
    try {
        & $launcher @options -WorkerDirectory $root
        throw 'Accepted a retired patch from a saved pack.'
    } catch {
        if ($_.Exception.Message -notlike 'Remove ACE RHS Compat Dev*') { throw }
    }
    $extra='CCCCCCCCCCCCCCCC'
    @{game=@{mods=@(@{modId=$owner;version='1.0.19'},@{modId=$csi;version='0.9.3'},@{modId=$extra;version='2.0.0'})}} |
        ConvertTo-Json -Depth 5 | Set-Content $config
    $choice=@{standard=$false;exclude=@($csi);include=@($extra);optional=@($extra)}
    $job=@{scenario=$metadata.scenario;world=$metadata.world;modSelection=$choice}
    $job | ConvertTo-Json -Depth 5 | Set-Content (Join-Path $root 'assignment.json')
    $custom=& $launcher @options -WorkerDirectory $root
    if ($custom.mods[0].version -cne '1.0.19' -or $custom.mods[1].version -cne '2.0.0') {
        throw 'Custom pack lost selected version pins.'
    }
    if (($custom.mods.modId -join ',') -ne "$owner,$extra" -or $custom.mods[1].required -ne $false) {
        throw 'Mod overrides did not replace baseline, omit the header root and add an optional root.'
    }
    $choice.exclude=@($owner)
    $job | ConvertTo-Json -Depth 5 | Set-Content (Join-Path $root 'assignment.json')
    try {
        & $launcher @options -WorkerDirectory $root
        throw 'Mission owner could be excluded.'
    } catch { if ($_.Exception.Message -notlike 'Cannot skip mission infrastructure*') { throw } }

    # Only the matching cache may trigger a compatibility patch for a historical pin.
    $package = [IO.Directory]::CreateDirectory((Join-Path $root 'addons/fixture')).FullName
    [IO.File]::WriteAllText((Join-Path $package 'addon.gproj'), "GameProject { ID ""Test"" GUID ""$csi"" Dependencies { ""$bmp"" } }")
    [IO.File]::WriteAllText((Join-Path $package 'ServerData.json'), (@{id=$csi;revision=@{version='0.9.2'}} | ConvertTo-Json))
    foreach ($version in '0.9.2','0.9.3') {
        @{game=@{mods=@(@{modId=$csi;version=$version})}} | ConvertTo-Json -Depth 5 | Set-Content $config
        $result = & $launcher @options
        if (($fix -in $result.mods.modId) -ne ($version -eq '0.9.2')) { throw "Wrong cached dependencies for $version" }
    }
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
    @{game=@{mods=@(@{modId=$owner;version='1.0.19'},@{modId=$csi;version='0.9.3'})}} |
        ConvertTo-Json -Depth 5 | Set-Content $config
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
    $generated = Get-Content (Join-Path $root 'gc-launch.generated.json') -Raw | ConvertFrom-Json
    if (($generated.game.mods | Where-Object modId -eq $owner).version -cne '1.0.19' -or
        ($generated.game.mods | Where-Object modId -eq $csi).version -cne '0.9.3') {
        throw 'Generated server config lost Workshop pins.'
    }
    Write-Output 'Only a successful SteamCMD update permits server startup.'
} finally {
    [IO.Directory]::Delete($root, $true)
}
