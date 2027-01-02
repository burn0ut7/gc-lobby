@echo off
setlocal DisableDelayedExpansion
rem Let Windows PowerShell discover its own modules when called from PowerShell 7.
set "PSModulePath="
if "%~1"=="" (
  echo Run Start-GCMission.bat RaceDayKunar.conf -Config "server.json"
  echo Drop a GC mission header or its .launch.json on this file.
  echo Or run Start-GCMission.bat "{GUID}Missions/Author/Mission.conf" [-AddonDirectory "addons folder"] [-ServerDirectory "server folder"] [-Config "server.json"] [-PlanOnly]
  exit /b 2
)
set "GC_LAUNCH_BUNDLE=%~f0"
set "GC_LAUNCH_TEMP=%TEMP%\gc-launch-%RANDOM%-%RANDOM%-%RANDOM%.ps1"
set "GC_LAUNCH_PS=%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe"
if /i "%~1"=="--website-launch" goto website_console
:run
"%GC_LAUNCH_PS%" -NoProfile -Command "$ErrorActionPreference='Stop'; $s=[IO.File]::ReadAllText($env:GC_LAUNCH_BUNDLE); $i=$s.IndexOf([char]10+'#requires -Version'); if ($i -lt 0) {throw 'Missing launcher payload'}; $b=[Text.Encoding]::UTF8.GetBytes($s.Substring($i+1)); $f=[IO.File]::Open($env:GC_LAUNCH_TEMP,'CreateNew','Write','None'); try {$f.Write($b,0,$b.Length)} finally {$f.Dispose()}"
if errorlevel 1 exit /b 1
if /i "%~1"=="--website-launch" goto website_launch
"%GC_LAUNCH_PS%" -NoProfile -ExecutionPolicy RemoteSigned -File "%GC_LAUNCH_TEMP%" %*
goto launch_finished
:website_launch
"%GC_LAUNCH_PS%" -NoProfile -ExecutionPolicy RemoteSigned -Command "$ErrorActionPreference='Stop'; $job=Get-Content -LiteralPath $env:GC_LOBBY_JOB -Raw -Encoding UTF8 | ConvertFrom-Json; $params=@{}; foreach($field in $job.PSObject.Properties){$params[$field.Name]=$field.Value}; $log=Join-Path $params.WorkerDirectory 'launcher.log'; Start-Transcript -LiteralPath $log | Out-Null; try { Write-Host ('Mission: '+$params.Mission); Write-Host ('Launcher transcript: '+$log); & $env:GC_LAUNCH_TEMP @params } catch { Write-Host ($_ | Out-String) -ForegroundColor Red; exit 1 } finally { Stop-Transcript | Out-Null }"
:launch_finished
set "GC_LAUNCH_EXIT=%ERRORLEVEL%"
"%GC_LAUNCH_PS%" -NoProfile -Command "[IO.File]::Delete($env:GC_LAUNCH_TEMP); if ($env:GC_LAUNCH_EXIT -ne '0') { $cmd=(Get-CimInstance Win32_Process -Filter ('ProcessId='+$PID)).ParentProcessId; $parent=(Get-CimInstance Win32_Process -Filter ('ProcessId='+$cmd)).ParentProcessId; if ((Get-Process -Id $parent -ErrorAction SilentlyContinue).ProcessName -eq 'explorer') { $null=Read-Host 'Press Enter to close' } }"
exit /b %GC_LAUNCH_EXIT%
:website_console
rem Explicitly attach launcher and engine streams to the new console, even when the worker redirects its own output.
call :run --website-launch <CON >CON 2>&1
set "GC_WEBSITE_EXIT=%ERRORLEVEL%"
if "%GC_WEBSITE_EXIT%"=="0" exit /b 0
echo Mission launcher exited with code %GC_WEBSITE_EXIT%. >CON
rem Keep this same console open for inspection while returning the failure immediately to the worker.
start "" /b "%ComSpec%" /d /c pause <CON >CON 2>&1
exit /b %GC_WEBSITE_EXIT%
#requires -Version 5.1
[CmdletBinding(DefaultParameterSetName='Launch')]
param(
    [Parameter(Mandatory,Position=0)][string]$Mission,
    [Parameter(ParameterSetName='Launch')][string]$Config,
    [Parameter(Mandatory,ParameterSetName='Export')][string]$ExportMetadata,
    [string[]]$AddonDirectory = @(),
    [string[]]$Project = @(),
    [string]$ServerDirectory = 'C:\steamCMD\steamapps\common\Arma Reforger Server',
    [string]$ServerExe,
    [string]$SteamCmd = 'C:\steamCMD\steamcmd.exe',
    [string]$ProfileDirectory = 'C:\Users\Administrator\Documents\My Games\ArmaReforger',
    [string]$AddonDownloadDirectory = 'C:\Users\Administrator\Documents\My Games\ArmaReforger',
    [switch]$PlanOnly,
    [string]$WorkerDirectory,
    [string]$DedicatedService,
    [switch]$NativeScenario,
    [switch]$Local,
    [string]$LocalBaseProject,
    [switch]$StopAfterReceipt,
    [ValidateRange(0,86400)][int]$StartupTimeoutSeconds = 0
)
$ErrorActionPreference = 'Stop'
if (!$PlanOnly -and !$ExportMetadata) {
    if (!$ServerExe) { $ServerExe = Join-Path $ServerDirectory 'ArmaReforgerServer.exe' }
    $exe = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($ServerExe)
    $installDir = Split-Path $exe
    if (![IO.Directory]::Exists($installDir)) { throw "Cannot find server folder: $installDir" }
    # Check prerequisites before mission lookup or taking a running server offline.
    if (!$Local) {
        if (!(Test-Path -LiteralPath $SteamCmd -PathType Leaf)) { throw "Cannot find SteamCMD: $SteamCmd" }
        $SteamCmd = (Get-Item -LiteralPath $SteamCmd).FullName
    }
    $exe = (Get-Item -LiteralPath $exe).FullName
}
if (-not ('GcNativeBlock' -as [type])) { Add-Type -TypeDefinition @'
using System;
using System.IO;
using System.Text.RegularExpressions;
using System.Collections.Generic;

// Read immediate fields of saved Enfusion text containers. Quoted resource
// GUIDs, comments and fields in nested objects do not affect brace depth.
public sealed class GcNativeBlock
{
    static readonly Regex Tokens = new Regex(@"\G(?:\s+|//[^\n]*|/\*[\s\S]*?\*/|""(?:\\[\s\S]|[^""\\])*""|[{}]|[^\s{}""]+)", RegexOptions.Compiled);
    readonly List<string> tokens;
    readonly Dictionary<int, int> ends;
    readonly int first, end;

    GcNativeBlock(List<string> tokens, Dictionary<int, int> ends, int open)
    {
        this.tokens = tokens;
        this.ends = ends;
        first = open + 1;
        end = ends[open];
    }

    public static GcNativeBlock Read(string path, string type)
    {
        return ReadRoot(path, new[] { type });
    }

    public static GcNativeBlock ReadMissionHeader(string path)
    {
        return ReadRoot(path, new[] { "GC_MissionHeader", "GC_ScenarioFrameworkMissionHeader" });
    }

    static GcNativeBlock ReadRoot(string path, string[] types)
    {
        return ParseRoot(File.ReadAllText(path), path, types);
    }

    public static GcNativeBlock ParseMissionHeader(string source, string path)
    {
        return ParseRoot(source, path, new[] { "GC_MissionHeader", "GC_ScenarioFrameworkMissionHeader" });
    }

    static GcNativeBlock ParseRoot(string source, string path, string[] types)
    {
        var tokens = new List<string>();
        var stack = new Stack<int>();
        var ends = new Dictionary<int, int>();
        int pos = 0;
        foreach (Match match in Tokens.Matches(source))
        {
            pos += match.Length;
            string s = match.Value;
            if (Char.IsWhiteSpace(s[0]) || s.StartsWith("//")) continue;
            if (s.StartsWith("/*"))
            {
                if (!s.EndsWith("*/")) throw new InvalidDataException("Unclosed comment in " + path);
                continue;
            }
            if (s == "{") stack.Push(tokens.Count);
            if (s == "}")
            {
                if (stack.Count == 0) throw new InvalidDataException("Unexpected closing brace in " + path);
                ends.Add(stack.Pop(), tokens.Count);
            }
            tokens.Add(s);
        }
        // Inherited root containers can have dependency-bearing fields in the
        // parent. Require a self-contained saved header/project for this reader.
        if (pos != source.Length || stack.Count != 0 || tokens.Count < 3 ||
            Array.IndexOf(types, tokens[0]) < 0 || tokens[1] != "{" || ends[1] != tokens.Count - 1)
            throw new InvalidDataException("Expected self-contained " + string.Join(" or ", types) + " in " + path);
        return new GcNativeBlock(tokens, ends, 1);
    }

    int Field(string name)
    {
        int found = -1;
        for (int i = first; i < end; i++)
        {
            if (tokens[i] == "{") i = ends[i];
            else if (tokens[i] == name)
            {
                if (found >= 0) throw new InvalidDataException("Duplicate field " + name);
                found = i + 1;
            }
        }
        return found;
    }

    static string Value(string s)
    {
        if (s == "{" || s == "}") throw new InvalidDataException("Expected native scalar");
        return s.StartsWith("\"") ? s.Substring(1, s.Length - 2) : s;
    }

    public string Text(string name)
    {
        int i = Field(name);
        return i < 0 ? null : Value(tokens[i]);
    }

    public GcNativeBlock Object(string name, string type)
    {
        int i = Field(name);
        if (i < 0) return null;
        if (type != null && type.Length > 0)
        {
            if (tokens[i++] != type) throw new InvalidDataException("Unexpected type of " + name);
            if (tokens[i].StartsWith("\"")) i++;
        }
        if (tokens[i] != "{") throw new InvalidDataException("Expected container " + name);
        return new GcNativeBlock(tokens, ends, i);
    }

    public string[] Strings(string name)
    {
        var block = Object(name, null);
        var result = new List<string>();
        if (block != null)
            for (int i = block.first; i < block.end; i++) result.Add(Value(tokens[i]));
        return result.ToArray();
    }

    public string[] ProjectDependencies()
    {
        // Chernarus Minus and Minus Building Pack serialize unused slots as "".
        // Mission requirements and nonempty project dependencies still need valid GUIDs.
        return Array.FindAll(Strings("Dependencies"), id => id.Length != 0);
    }

    public IEnumerable<GcNativeBlock> Rows(string type)
    {
        for (int i = first; i < end; i++)
        {
            if (tokens[i++] != type) throw new InvalidDataException("Expected " + type);
            if (tokens[i].StartsWith("\"")) i++;
            if (tokens[i] != "{") throw new InvalidDataException("Expected row");
            yield return new GcNativeBlock(tokens, ends, i);
            i = ends[i];
        }
    }
}


// Workshop PAC1 archives have big-endian chunk sizes, then a little-endian
// directory tree. Read only the catalogue and the selected header payload.
public static class GcPackedHeader
{
    static uint ChunkSize(BinaryReader reader)
    {
        var bytes = reader.ReadBytes(4);
        if (bytes.Length != 4) throw new EndOfStreamException();
        return ((uint)bytes[0] << 24) | ((uint)bytes[1] << 16) | ((uint)bytes[2] << 8) | bytes[3];
    }

    sealed class Entry { public uint offset, stored, size; public byte compression; }

    static void Visit(BinaryReader index, string parent, string wanted, int depth, ref Entry found)
    {
        if (depth > 128) throw new InvalidDataException("Invalid PAC1 directory depth");
        int kind = index.ReadByte();
        string name = System.Text.Encoding.UTF8.GetString(index.ReadBytes(index.ReadByte()));
        string path = parent.Length == 0 ? name : parent + "/" + name;
        if (kind == 0)
        {
            uint count = index.ReadUInt32();
            for (uint i = 0; i < count; i++) Visit(index, path, wanted, depth + 1, ref found);
            return;
        }
        if (kind != 1) throw new InvalidDataException("Unknown PAC1 directory entry");
        var entry = new Entry { offset = index.ReadUInt32(), stored = index.ReadUInt32(), size = index.ReadUInt32() };
        index.ReadUInt32();
        index.ReadUInt16();
        entry.compression = index.ReadByte();
        index.ReadByte();
        index.ReadUInt32();
        if (String.Equals(path, wanted, StringComparison.OrdinalIgnoreCase))
        {
            if (found != null) throw new InvalidDataException("Duplicate packed header: " + path);
            found = entry;
        }
    }

    public static byte[] Read(string archive, string wanted)
    {
        using (var r = new BinaryReader(File.OpenRead(archive)))
        {
            if (r.ReadUInt32() != 0x4D524F46) throw new InvalidDataException("Expected FORM");
            ChunkSize(r);
            if (r.ReadUInt32() != 0x31434150) throw new InvalidDataException("Expected PAC1");
            long start = 0, end = 0;
            Entry found = null;
            while (r.BaseStream.Position < r.BaseStream.Length)
            {
                uint tag = r.ReadUInt32(), length = ChunkSize(r);
                long next = r.BaseStream.Position + length;
                if (next > r.BaseStream.Length) throw new InvalidDataException("Invalid PAC1 chunk length");
                if (tag == 0x41544144) { start = r.BaseStream.Position; end = next; } // DATA
                if (tag == 0x454C4946) // FILE
                {
                    if (length > 64 * 1024 * 1024) throw new InvalidDataException("Oversized PAC1 index");
                    using (var index = new BinaryReader(new MemoryStream(r.ReadBytes((int)length))))
                        Visit(index, "", wanted, 0, ref found);
                }
                r.BaseStream.Position = next;
            }
            if (found == null || found.offset < start || (long)found.offset + found.stored > end ||
                found.stored > 32 * 1024 * 1024 || found.size > 32 * 1024 * 1024)
                throw new InvalidDataException("Invalid or missing packed header: " + wanted);
            r.BaseStream.Position = found.offset;
            byte[] data = r.ReadBytes((int)found.stored);
            if (found.compression == 0 && data.Length == found.size) return data;
            if (found.compression != 1 || data.Length < 6 || (data[0] & 15) != 8)
                throw new InvalidDataException("Unsupported packed header encoding");
            using (var input = new MemoryStream(data, 2, data.Length - 6))
            using (var inflater = new System.IO.Compression.DeflateStream(input, System.IO.Compression.CompressionMode.Decompress))
            using (var output = new BinaryReader(inflater))
            {
                byte[] result = output.ReadBytes((int)found.size);
                if (result.Length != found.size || inflater.ReadByte() != -1)
                    throw new InvalidDataException("Packed header size mismatch");
                uint a = 1, b = 0;
                foreach (byte value in result) { a = (a + value) % 65521; b = (b + a) % 65521; }
                int tail = data.Length - 4;
                uint checksum = ((uint)data[tail] << 24) | ((uint)data[tail + 1] << 16) |
                    ((uint)data[tail + 2] << 8) | data[tail + 3];
                if (checksum != ((b << 16) | a)) throw new InvalidDataException("Packed header checksum mismatch");
                return result;
            }
        }
    }
}
'@
 }
$stock = @('5614BBCCBB55ED1C','58D0FB3206B6F859','6566A2D70498DA6B')

function Get-AddonGuid([string]$value) {
    if ($value -notmatch '^[a-f0-9]{16}$') { throw "Invalid addon GUID '$value'" }
    $value.ToUpperInvariant()
}

function Get-AddonVersionPins($values) {
    $pins = @{}
    foreach ($value in $values) {
        if ($value -isnot [string] -or $value -notmatch '^([0-9a-fA-F]{16})=([0-9]+(?:\.[0-9]+){1,3})$') {
            throw "Invalid required addon version '$value'"
        }
        $id = $Matches[1].ToUpperInvariant()
        $version = $Matches[2]
        if ($id -in $stock -or $pins.ContainsKey($id)) { throw "Duplicate or vanilla required addon version $id" }
        $pins[$id] = $version
    }
    return $pins
}

function Get-Resource([string]$value, [string]$extension) {
    if ($value -notmatch '^\{([0-9A-Fa-f]{16})\}([^:{}"<>|?*\x00-\x1f]+)$') { throw "Invalid resource '$value'" }
    $id = $Matches[1].ToUpperInvariant()
    $relative = $Matches[2].Replace('\','/')
    if (($relative.Split('/') | Where-Object { $_ -in @('', '.', '..') } | Measure-Object).Count -or
        [IO.Path]::GetExtension($relative) -ne $extension) { throw "Invalid resource path '$relative'" }
    [pscustomobject]@{ id = $id; path = $relative }
}

function Set-Field($object, $name, $value) {
    $object | Add-Member -MemberType NoteProperty -Name $name -Value $value -Force
}

function Get-SourceTextHash($path) {
    $text = [IO.File]::ReadAllText($path).Replace("`r`n", "`n")
    $sha = [Security.Cryptography.SHA256]::Create()
    try { [BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($text))).Replace('-','') }
    finally { $sha.Dispose() }
}

function Read-MissionHeader([string]$path) {
    $header = Get-Item -LiteralPath $path
    $owner = $header.Directory
    while ($owner) {
        $projects = @(Get-ChildItem -LiteralPath $owner.FullName -File -Filter '*.gproj')
        if ($projects.Count -gt 1) { throw "Ambiguous mission owner in $($owner.FullName)" }
        if ($projects.Count -eq 1) { break }
        $owner = $owner.Parent
    }
    if (!$owner) { throw 'A loose .conf lacks its scenario and owner IDs. Drop the header from its source addon, or drop its exported .launch.json.' }
    $scenario = [GcNativeBlock]::Read("$($header.FullName).meta",'MetaFileClass').Text('Name')
    $resource = Get-Resource $scenario '.conf'
    if ([IO.Path]::GetFullPath((Join-Path $owner.FullName $resource.path)) -ne $header.FullName) { throw 'Scenario .meta does not match the deployed header path' }
    $body = if ($NativeScenario) { [GcNativeBlock]::Read($header.FullName,'SCR_MissionHeader') }
        else { [GcNativeBlock]::ReadMissionHeader($header.FullName) }
    Get-HeaderMetadata $body $scenario $projects[0] (Get-FileHash -LiteralPath $header.FullName).Hash
}

function Get-HeaderMetadata($body, $scenario, $missionProject, $hash) {
    $world = $body.Text('World')
    $worldResource = Get-Resource $world '.ent'
    $catalog = $body.Object('m_GC_Catalog','GC_CatalogMissionMetadata')
    $pins = Get-AddonVersionPins ($body.Strings('m_aRequiredAddonVersions'))
    $declared = @($pins.Keys)
    if ($catalog) {
        if ($catalog.Text('m_sMissionType') -in @('Broken','BROKEN')) { throw 'Mission is marked broken' }
        $declared += $catalog.Strings('m_aRequiredAddonIds')
    }
    $required = @($declared)
    $ownerProject = [GcNativeBlock]::Read($missionProject.FullName,'GameProject')
    $ownerId = Get-AddonGuid $ownerProject.Text('GUID')
    $ownerName = $ownerProject.Text('ID')
    $runtime = $body.Strings('m_aRuntimeAddonIds')
    if ($runtime.Count) {
        $coverage = 'reviewed mission runtime requirements'
        $required += $runtime
    } elseif ($NativeScenario -and $ownerId -ne '62D55563549DA97C') {
        $coverage = 'native mission owner and declared requirements'
    } else {
        throw 'This mission has no verified runtime addon list. Run the saved-file dependency scanner before launching.'
    }

    $required = @(@($ownerId) + $required | ForEach-Object { Get-AddonGuid $_ } | Where-Object { $_ -notin $stock } | Sort-Object -Unique)
    $knownWorldFile = $null
    $ownerMeta = Join-Path $missionProject.DirectoryName ($worldResource.path + '.meta')
    if (Test-Path -LiteralPath $ownerMeta) {
        $savedWorld = Get-Resource ([GcNativeBlock]::Read($ownerMeta,'MetaFileClass').Text('Name')) '.ent'
        if ($savedWorld.id -ne $worldResource.id -or (!$NativeScenario -and $savedWorld.path -ne $worldResource.path)) { throw 'World .meta identity mismatch' }
        $knownWorldFile = '$' + $ownerProject.Text('ID') + ':' + $worldResource.path
    }
    $metadata = [pscustomobject]@{
        format='gc-mission-launch-v1'; scenario=$scenario; world=$world; worldFile=$knownWorldFile
        coverage=$coverage; declaredAddonIds=@($declared | ForEach-Object { Get-AddonGuid $_ } | Sort-Object -Unique); requiredAddonIds=$required; headerSha256=$hash
        ownerProject=$missionProject.FullName; ownerId=$ownerId
    }
    if ($pins.Count) {
        $versions = @($pins.Keys | Sort-Object | ForEach-Object { "$_=$($pins[$_])" })
        Set-Field $metadata requiredAddonVersions $versions
    }
    $metadata
}

function Assert-RuntimeReceipt($receipt, $nonce, $scenario, $world, $knownWorldFile, $selected, $actual) {
    $resource = Get-Resource $scenario '.conf'
    $worldResource = Get-Resource $world '.ent'
    $allowedWorlds = @($knownWorldFile)
    if (!$knownWorldFile) {
        $allowedWorlds = foreach ($name in @('core','ArmaReforger') + @($selected.Values.name)) { '$' + $name + ':' + $worldResource.path }
    }
    # Workshop builds can report both engine paths relative to their mount.
    # The receipt's world GUID is checked independently below.
    if (!$Local -and !$knownWorldFile -and $receipt.headerWorldFile -eq $worldResource.path) {
        $allowedWorlds += $worldResource.path
    }
    if ($receipt.launchId -cne $nonce -or $receipt.version -ne 1 -or $receipt.scenario -notin @($scenario,$resource.id) -or
        $receipt.world -notin @($world,$worldResource.id) -or $receipt.worldFile -notin $allowedWorlds -or
        (Compare-Object @($selected.Keys) $actual)) { throw 'Server receipt differs from the requested scenario, world or addon set' }
}

function Get-WorkshopMissionIssue($cache, $ownerId, $scenario, $expected) {
    $reason = $null
    $bytes = $null
    # A missing scenario catalogue entry is not proof of a missing resource.
    $owner = (Get-Projects @() @((Join-Path $cache 'addons')))[$ownerId]
    if (!$owner) { return }
    $catalog = Get-Content -LiteralPath (Join-Path $owner.directory 'ServerData.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    $path = (Get-Resource $scenario '.conf').path
    $version = $catalog.revision.version
    try {
        $bytes = [GcPackedHeader]::Read((Join-Path $owner.directory 'data.pak'), $path)
    } catch {
        if ($_.Exception.GetBaseException().Message -ne "Invalid or missing packed header: $path") { throw }
        $reason = "has no readable $path in data.pak"
    }
    if ($bytes -and $expected) {
        $text = [Text.Encoding]::UTF8.GetString($bytes).TrimStart([char]0xfeff)
        $body = [GcNativeBlock]::ParseMissionHeader($text, $scenario)
        if ($body.Text('World') -ne $expected.world) {
            $reason = "references a different world for $path than GitHub dev"
        }
    }
    if ($reason) {
        [pscustomobject]@{version=$version; message="Workshop addon $ownerId version $version $reason. Sync Missions Dev, republish with this mission and update the server."}
    }
}

function Assert-WorkshopMissionReady($cache, $metadata) {
    # Never block Reforger from downloading a newer release or filling a cold cache.
    if (!$metadata.githubOwner -or ![IO.Directory]::Exists((Join-Path $cache 'addons'))) { return }
    try {
        $issue = Get-WorkshopMissionIssue $cache $metadata.githubOwner $metadata.scenario $metadata
        if (!$issue) { return }
        $target = if ($entries -and $entries[$metadata.githubOwner].version) {
            $entries[$metadata.githubOwner].version
        } else { (Get-WorkshopRelease $metadata.githubOwner).version }
    } catch {
        Write-Warning "Could not verify the cached Workshop mission. Reforger will check it during startup. $($_.Exception.Message)"
        return
    }
    if ($target -and $target -ceq $issue.version) {
        throw "$($issue.message) Stopped before server handoff."
    }
}

function Get-HeaderFailureHint($profilePath, $nonce, $scenario, $ownerId, $cache) {
    $hint = ''
    try {
        $logs = Get-ChildItem -LiteralPath (Join-Path $profilePath 'logs') -Directory |
            Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 2
        foreach ($folder in $logs) {
            $log = Join-Path $folder.FullName 'console.log'
            if (![IO.File]::Exists($log)) { continue }
            $lines = [IO.File]::ReadAllText($log)
            if (!$lines.Contains("-gcLaunchId $nonce ") -or
                !$lines.Contains("Unable to read the mission header '$scenario'")) { continue }
            $hint = " Reforger could not read $scenario."
            $issue = Get-WorkshopMissionIssue $cache $ownerId $scenario $null
            if ($issue) { return "$hint $($issue.message)" }
            return $hint
        }
    } catch { return $hint }
}

# Called after the live receipt has matched the launch, scenario, world and mounted projects.
function Confirm-InstalledMission($metadata, $owner, $resource, $actual) {
    if ($metadata.githubOwner -and $metadata.ownerId -eq $metadata.githubOwner) {
        foreach ($id in @($metadata.ownerId) + @($metadata.requiredAddonIds)) {
            if ($id -notin $actual -and $id -notin $stock) { throw "Required Workshop addon $id is missing from the server receipt." }
        }
        Write-Host 'Running server confirmed the GitHub mission scenario, world and mounted addons.'
        return
    }
    $published = Read-PackedMission (Get-Item -LiteralPath $owner.directory) $resource
    if (!$published) { throw "Workshop has no readable GC mission header for $($metadata.scenario) in addon $($metadata.ownerId)." }
    foreach ($field in 'scenario','world','ownerId') {
        if ($published.$field -ne $metadata.$field) {
            throw "Published mission $field differs: requested '$($metadata.$field)', installed '$($published.$field)'."
        }
    }
    if (Compare-Object @($metadata.requiredAddonIds) @($published.requiredAddonIds)) {
        throw 'Published Workshop mission requirements differ from the selected header.'
    }
}

function Read-PackedMission($addon, $requested) {
    $catalog = Join-Path $addon.FullName 'ServerData.json'
    if (![IO.File]::Exists($catalog)) { return }
    $data = Get-Content -Raw -Encoding UTF8 -LiteralPath $catalog | ConvertFrom-Json
    $row = $data.revision.scenarios | Where-Object { $_.gameId -eq "{$($requested.id)}$($requested.path)" -and $_.ownerId -eq $data.id } | Select-Object -First 1
    if (!$row) { return }
    $missionProject = Get-Item -LiteralPath (Join-Path $addon.FullName 'addon.gproj')
    if ([GcNativeBlock]::Read($missionProject.FullName,'GameProject').Text('GUID') -ne $data.id) {
        throw "Workshop catalog and addon project disagree in $($addon.FullName)"
    }
    $archive = Join-Path $addon.FullName 'data.pak'
    $bytes = [GcPackedHeader]::Read($archive, $requested.path)
    $source = [Text.Encoding]::UTF8.GetString($bytes).TrimStart([char]0xfeff)
    if ($source -match '^\s*SCR_\w*MissionHeader\b') { return }
    $body = [GcNativeBlock]::ParseMissionHeader($source,$row.gameId)
    $sha = [Security.Cryptography.SHA256]::Create()
    try { $hash = [BitConverter]::ToString($sha.ComputeHash($bytes)).Replace('-','') } finally { $sha.Dispose() }
    Get-HeaderMetadata $body $row.gameId $missionProject $hash
}

# Resolve all three native files from one revision; a branch can move during a launch.
function Get-GitHubMission($requested) {
    $revision = (Invoke-RestMethod -Uri 'https://api.github.com/repos/Global-Conflicts-ArmA/gc-reforger-missions/git/ref/heads/dev' -TimeoutSec 30).object.sha
    if ($revision -notmatch '^[0-9a-f]{40}$') { throw 'Cannot resolve the GC Missions Dev revision.' }
    $base = "https://raw.githubusercontent.com/Global-Conflicts-ArmA/gc-reforger-missions/$revision"
    if (!$requested.id) {
        $tree = Invoke-RestMethod -Uri "https://api.github.com/repos/Global-Conflicts-ArmA/gc-reforger-missions/git/trees/${revision}?recursive=1" -TimeoutSec 30
        if ($tree.truncated) { throw 'GitHub returned an incomplete mission catalogue.' }
        $paths = @(foreach ($item in $tree.tree) {
            if ($item.type -ne 'blob' -or $item.path -notmatch '^(Configs/)?Missions/.*\.conf$') { continue }
            if ($item.path -eq $requested.path -or [IO.Path]::GetFileName($item.path) -eq $requested.path) { $item.path }
        })
        if ($paths.Count -ne 1) { throw "Expected one GC Missions header for '$($requested.path)'. Matches: $($paths -join ', '). Use Missions/Author/Name.conf." }
        $requested.path = $paths[0]
    }
    $path = ($requested.path.Split('/') | ForEach-Object { [Uri]::EscapeDataString($_) }) -join '/'
    $temp = [IO.Directory]::CreateDirectory((Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString()))).FullName
    try {
        $metaFile = Join-Path $temp 'header.meta'
        $headerFile = Join-Path $temp 'header.conf'
        $projectFile = Join-Path $temp 'addon.gproj'
        try {
            Invoke-WebRequest "$base/$path.meta" -UseBasicParsing -OutFile $metaFile -TimeoutSec 30
        } catch {
            if ($_.Exception.Response -and [int]$_.Exception.Response.StatusCode -eq 404) { return }
            throw
        }
        $scenario = [GcNativeBlock]::Read($metaFile,'MetaFileClass').Text('Name')
        $identity = Get-Resource $scenario '.conf'
        if ($identity.path -ne $requested.path -or ($requested.id -and $identity.id -ne $requested.id)) {
            return
        }
        Invoke-WebRequest "$base/$path" -UseBasicParsing -OutFile $headerFile -TimeoutSec 30
        Invoke-WebRequest "$base/addon.gproj" -UseBasicParsing -OutFile $projectFile -TimeoutSec 30
        $ownerId = Get-AddonGuid ([GcNativeBlock]::Read($projectFile,'GameProject').Text('GUID'))
        $data = Get-HeaderMetadata ([GcNativeBlock]::ReadMissionHeader($headerFile)) $scenario (Get-Item -LiteralPath $projectFile) (Get-FileHash -LiteralPath $headerFile).Hash
        $data.PSObject.Properties.Remove('ownerProject')
        Set-Field $data githubOwner $ownerId
        Set-Field $data githubHeaderTextHash (Get-SourceTextHash $headerFile)
        $owner = [GcNativeBlock]::Read($projectFile,'GameProject')
        Set-Field $data githubOwnerDependencies @($owner.ProjectDependencies() | Sort-Object -Unique)
        Write-Host "Using GC Missions Dev header at $revision (Workshop addon $ownerId)."
        return $data
    } catch {
        throw "Cannot prepare GC Missions Dev scenario $($requested.path) from GitHub: $($_.Exception.Message)"
    } finally {
        [IO.Directory]::Delete($temp, $true)
    }
}

$metadata = $null
if ($Local -and $Project -and !(Test-Path -LiteralPath $Mission -PathType Leaf) -and
    !$Mission.StartsWith('{') -and [IO.Path]::GetExtension($Mission) -eq '.conf') {
    $remote = Get-GitHubMission ([pscustomobject]@{id=$null;path=$Mission.Replace('\','/')})
    if (!$remote) { throw "No GC Missions Dev header matches $Mission." }
    $expected = Get-Resource $remote.scenario '.conf'
    $matching = @(foreach ($projectPath in $Project) {
        $file = Get-Item -LiteralPath $projectPath
        if ([GcNativeBlock]::Read($file.FullName,'GameProject').Text('GUID') -ne $remote.ownerId) { continue }
        $localPath = Join-Path $file.DirectoryName $expected.path
        $candidate = Read-MissionHeader $localPath
        if ($candidate.scenario -ne $remote.scenario -or (Get-SourceTextHash $localPath) -ne $remote.githubHeaderTextHash) {
            throw 'The local test project header differs from the selected GitHub revision.'
        }
        $candidate
    })
    if ($matching.Count -ne 1) { throw 'Local testing requires one matching GC Missions Dev source project.' }
    $metadata = $matching[0]
}
if (!$Local -and !$ExportMetadata -and !$AddonDirectory -and !$Mission.StartsWith('{') -and [IO.Path]::GetExtension($Mission) -eq '.conf') {
    $path = $Mission.Replace('\','/')
    $lookup = $null
    if ($path -match '^(Configs/)?Missions/' -or $path -eq [IO.Path]::GetFileName($path)) {
        $lookup = [pscustomobject]@{id=$null; path=$path}
    } elseif (Test-Path -LiteralPath $Mission -PathType Leaf) {
        $header = Get-Item -LiteralPath $Mission
        if ([IO.File]::Exists("$($header.FullName).meta")) {
            $folder = $header.Directory
            while ($folder -and !(Get-ChildItem -LiteralPath $folder.FullName -Filter '*.gproj' -File)) { $folder = $folder.Parent }
            if ($null -eq $folder -or (Read-MissionHeader $header.FullName).ownerId -eq '62D55563549DA97C') {
                $name = [GcNativeBlock]::Read("$($header.FullName).meta",'MetaFileClass').Text('Name')
                $lookup = Get-Resource $name '.conf'
            }
        } else {
            $lookup = [pscustomobject]@{id=$null; path=$header.Name}
        }
    }
    if ($lookup) {
        $metadata = Get-GitHubMission $lookup
        if (!$metadata) { throw "GC Missions could not verify the requested header '$Mission'." }
        if ($header -and [GcNativeBlock]::ReadMissionHeader($header.FullName).Text('World') -ne $metadata.world) {
            throw 'The selected file and GitHub mission refer to different worlds.'
        }
    }
}
if ($Mission.StartsWith('{')) {
    $requested = Get-Resource $Mission '.conf'
    if (!$Local -and !$ExportMetadata -and !$AddonDirectory -and $requested.path -match '^(Configs/)?Missions/') {
        $metadata = Get-GitHubMission $requested
        if (!$metadata) { throw "GC Missions could not verify the requested header '$Mission'. For an installed-only mission, specify -AddonDirectory." }
    }
}
if ($Mission.StartsWith('{') -and !$metadata) {
    $roots = $AddonDirectory
    if (!$roots) { $roots = @((Join-Path $AddonDownloadDirectory 'addons')) }
    if (!$Local -and !$ExportMetadata) {
        $roots = @($roots | Where-Object { Test-Path -LiteralPath $_ -PathType Container })
    }
    $headers = @(
        foreach ($root in $roots) {
            if (!(Test-Path -LiteralPath $root -PathType Container)) {
                throw "Addons folder not found: $root. Set -AddonDirectory to the installed addons folder."
            }
            foreach ($addon in Get-ChildItem -LiteralPath $root -Directory) {
                $header = Join-Path $addon.FullName $requested.path
                if (![IO.File]::Exists($header) -or ![IO.File]::Exists("$header.meta")) { continue }
                $name = [GcNativeBlock]::Read("$header.meta",'MetaFileClass').Text('Name')
                if ($name -and $name.Replace('\','/') -eq "{$($requested.id)}$($requested.path)") { $header }
            }
        }
    ) | Sort-Object -Unique
    if (!$headers) {
        $packed = @(
            foreach ($root in $roots) {
                foreach ($addon in Get-ChildItem -LiteralPath $root -Directory) {
                    Read-PackedMission $addon $requested
                }
            }
        )
        if (!$packed.Count) { throw "No installed GC mission header matches $Mission in $($roots -join ', ')." }
        if ($packed.Count -gt 1) { throw "Multiple packed GC addons provide $Mission. Use -AddonDirectory with a single matching GC mission package." }
        $metadata = $packed[0]
    }
    if (@($headers).Count -gt 1) { throw "Multiple installed headers match $Mission. Select the intended .conf by path: $($headers -join ', ')" }
    if ($headers) { $Mission = [string]$headers }
}

if ([IO.Path]::GetExtension($Mission) -eq '.json') {
    if ($Local -or $ExportMetadata) { throw 'Use the native mission header for export or local addon testing' }
    $metadata = Get-Content -LiteralPath $Mission -Encoding UTF8 -Raw | ConvertFrom-Json
    if ($metadata.format -cne 'gc-mission-launch-v1' -or $metadata.requiredAddonIds -isnot [array] -or !$metadata.requiredAddonIds.Count) {
        throw 'Expected portable GC launch metadata'
    }
} elseif (!$metadata) {
    $metadata = Read-MissionHeader $Mission
}
if ($ExportMetadata) {
    $portable = $metadata | Select-Object -Property * -ExcludeProperty ownerProject
    $destination = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($ExportMetadata)
    if ([IO.Path]::GetExtension($destination) -ne '.json') { throw 'Export path must end in .json' }
    $temp = Join-Path (Split-Path $destination) ([guid]::NewGuid().ToString() + '.tmp')
    try {
        [IO.File]::WriteAllText($temp,($portable | ConvertTo-Json -Depth 5))
        if ([IO.File]::Exists($destination)) {
            $previous = [IO.File]::ReadAllText($destination) | ConvertFrom-Json
            if ($previous.format -cne $portable.format -or $previous.scenario -ne $portable.scenario) {
                throw 'Export destination already belongs to another file or mission'
            }
            [IO.File]::Replace($temp,$destination,[NullString]::Value)
        } else { [IO.File]::Move($temp,$destination) }
    } finally { [IO.File]::Delete($temp) }
    return
}
$scenario = $metadata.scenario
$resource = Get-Resource $scenario '.conf'
$world = $metadata.world
$worldResource = Get-Resource $world '.ent'
$knownWorldFile = $metadata.worldFile
$coverage = $metadata.coverage
if ($coverage -ne 'reviewed mission runtime requirements' -and
    (!$NativeScenario -or $metadata.ownerId -eq '62D55563549DA97C' -or
     $coverage -ne 'native mission owner and declared requirements')) {
    throw 'This mission has no verified runtime addon list. Run the saved-file dependency scanner before launching.'
}
$versionPins = Get-AddonVersionPins $metadata.requiredAddonVersions
$required = @(@($metadata.requiredAddonIds) + @($versionPins.Keys) |
    ForEach-Object { Get-AddonGuid $_ })
if ($WorkerDirectory) {
    $assignment = Get-Content -LiteralPath (Join-Path $WorkerDirectory 'assignment.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    if ($assignment.briefingLaunchId) {
        $briefingLaunchId = [guid]::ParseExact($assignment.briefingLaunchId, 'D').ToString('D')
    }
    if ($scenario -ne $assignment.scenario -or ($assignment.world -and $assignment.world -ne $world)) { throw 'Catalogue scenario or world differs from the selected header.' }
    # GC Missions Dev owns its runtime list. Private profiles for other addons can supply extra roots.
    if ($metadata.ownerId -ne '62D55563549DA97C') {
        foreach ($id in $assignment.requiredAddonIds) { $required += Get-AddonGuid $id }
    }
}
if ($NativeScenario -and (!$knownWorldFile -or !$metadata.ownerProject)) { throw 'Native scenarios require a loose header and an addon-qualified world.' }
if ($NativeScenario) {
    $nativeWorldMarker = @("'$knownWorldFile'", ('@"' + $world + '"')) | ForEach-Object { [regex]::Escape($_) }
    $nativeReadyPattern = '(?s)WORLD +: Entities load (?:' + ($nativeWorldMarker -join '|') +
        ').*?NETWORK +: Starting RPL server, listening on address .*?DEFAULT +: Entered online game state\.'
}
if (!$Config) { $Config = Join-Path $ServerDirectory 'configs\new-modpack.json' }
if (!(Test-Path -LiteralPath $Config -PathType Leaf)) {
    throw "Server config not found: $Config. Supply the server JSON with -Config."
}
$configFile = (Get-Item -LiteralPath $Config).FullName
$template = Get-Content -LiteralPath $configFile -Encoding UTF8 -Raw | ConvertFrom-Json
if ($template.game -isnot [pscustomobject]) { throw 'Server JSON must contain a game object' }
$lobbyFile = Join-Path $ProfileDirectory 'profile\GCLobby.json'
$legacyAdminFile = Join-Path $ProfileDirectory 'profile\GC_ServerAdmins.json'
$lobbySettings = $null
$usingLegacyAdmins = $false
if (!(Test-Path -LiteralPath $lobbyFile) -and (Test-Path -LiteralPath $legacyAdminFile)) {
    $lobbyFile = $legacyAdminFile
    $usingLegacyAdmins = $true
}
if (Test-Path -LiteralPath $lobbyFile) {
    try {
        $contents = Get-Content -LiteralPath $lobbyFile -Encoding UTF8 -Raw -ErrorAction Stop
        if (!$contents -or !$contents.TrimStart().StartsWith('{')) { throw 'Expected a JSON object.' }
        $lobbySettings = ConvertFrom-Json -InputObject $contents -ErrorAction Stop
    } catch {
        throw "Could not read the GC Lobby settings object in $lobbyFile."
    }
    if ($lobbySettings -isnot [pscustomobject]) { throw "Expected a settings object in $lobbyFile." }
}
if ($lobbySettings -and ($usingLegacyAdmins -or $lobbySettings.PSObject.Properties['admins'])) {
    if ($lobbySettings.admins -isnot [pscustomobject]) {
        throw "Expected an admins object mapping Arma identity UIDs to names in $lobbyFile."
    }
    Set-Field $template.game admins $lobbySettings.admins
    $template.PSObject.Properties.Remove('admins')
} elseif ($template.PSObject.Properties['admins']) {
    if ($template.game.PSObject.Properties['admins']) {
        throw 'Both admins and game.admins are set. Keep one admin list in the server config.'
    }
    Set-Field $template.game admins $template.admins
    $template.PSObject.Properties.Remove('admins')
}
if ($template.game.admins -is [pscustomobject]) {
    $adminIds = @(foreach ($admin in $template.game.admins.PSObject.Properties) {
        $uid = [guid]::Empty
        if (![guid]::TryParseExact($admin.Name, 'D', [ref]$uid) -or $uid -eq [guid]::Empty) {
            throw 'Each named game.admins entry must use an Arma identity UID as its key.'
        }
        if ($admin.Value -isnot [string] -or [string]::IsNullOrWhiteSpace($admin.Value)) {
            throw "Missing admin display name for $uid."
        }
        $uid.ToString()
    })
    if ($adminIds.Count -gt 20) { throw 'Reforger supports up to 20 listed admins.' }
    $template.game.admins = $adminIds
}
$entries = [ordered]@{}
$baselinePins = @{}
$selection = if ($WorkerDirectory) { $assignment.modSelection }
# An explicit website selection owns all versions, including an empty (latest) map.
$websiteVersions = $selection.versions
foreach ($entry in $template.game.mods) {
    $id = Get-AddonGuid $entry.modId
    if ($entries.Contains($id) -or $id -in $stock) { throw "Duplicate or vanilla baseline entry $id" }
    if (!$Local -and $null -eq $websiteVersions -and $null -ne $entry.version -and !($entry.version -is [string] -and $entry.version.Length -eq 0)) {
        if ($entry.version -isnot [string]) { throw "Expected a version string for $id" }
        $baselinePins[$id] = (Get-AddonVersionPins @("$id=$($entry.version)"))[$id]
    }
    $entry.PSObject.Properties.Remove('version')
    $entries[$id] = $entry
}
$omitted = @()
$optionalMods = @()
if ($selection) {
    if ($selection.standard -isnot [bool]) { throw 'Invalid server pack selection.' }
    if (!$selection.standard) { $entries.Clear() }
    $protected = @($stock) + @($metadata.ownerId) + @($metadata.githubOwnerDependencies)
    foreach ($id in $selection.protectedIds) { $protected += Get-AddonGuid $id }
    $omitted = @(foreach ($id in $selection.exclude) { Get-AddonGuid $id })
    $optionalMods = @(foreach ($id in $selection.optional) { Get-AddonGuid $id })
    foreach ($id in ($omitted + $optionalMods)) {
        if ($id -in $protected) { throw "Cannot skip mission infrastructure $id." }
        if ($versionPins) { $versionPins.Remove($id) }
    }
    foreach ($id in $omitted) { $entries.Remove($id) }
    $required = @($required | Where-Object { $_ -notin $omitted })
    foreach ($value in $selection.include) {
        $id = Get-AddonGuid $value
        if ($id -in $stock -or $id -in $omitted) { throw "Invalid included addon $id." }
        $required += $id
    }
    if ($null -ne $websiteVersions) {
        if ($websiteVersions -isnot [pscustomobject]) { throw 'Expected Workshop versions by addon ID.' }
        foreach ($property in $websiteVersions.PSObject.Properties) {
            $id = Get-AddonGuid $property.Name
            if ($property.Value -isnot [string] -or $id -in $omitted -or $id -eq '69D0C0E789FF456C') {
                throw "Invalid website version selection for $id."
            }
            if ($id -in $protected -and $id -notin $required) { $required += $id }
            if (!$entries.Contains($id) -and $id -notin $required) { throw "Pinned addon $id is not selected." }
            $baselinePins[$id] = (Get-AddonVersionPins @("$id=$($property.Value)"))[$id]
        }
    }
    if ($metadata.githubOwner) {
        # The exact mounted set is still checked against the native dependency graph.
        $metadata.requiredAddonIds = @($metadata.requiredAddonIds | Where-Object { $_ -notin $omitted -and $_ -notin $optionalMods })
    }
    if ($omitted.Count) { Write-Warning "Excluded launch mods: $($omitted -join ', '). Gear or scripts may be missing." }
}
if ($WorkerDirectory) {
    # Old host configs can still list the retired patch. Never silently drop a mission requirement.
    $retiredPatch = '69D0C0E789FF456C'
    if ($retiredPatch -in $required) { throw 'Remove ACE RHS Compat Dev from the mission or saved pack before launching.' }
    $entries.Remove($retiredPatch)
}
$baseline = @($entries.Keys)
foreach ($id in $required) {
    if (!$entries.Contains($id)) { $entries[$id] = [pscustomobject]@{modId=$id} }
    Set-Field $entries[$id] required $true
}
foreach ($id in $optionalMods) {
    if (!$entries.Contains($id)) { throw "Optional addon $id is not selected." }
    Set-Field $entries[$id] required $false
}
Set-Field $template.game scenarioId $scenario
$policyJson = @'
[
  {
    "name": "Zagoria BMP-2 FIX",
    "modId": "68C322898FDCBBEA",
    "requires": ["6730D59067916E3D"]
  }
]
'@
$compatibility = $policyJson | ConvertFrom-Json
function Get-Projects($paths, $directories) {
    foreach ($dir in $directories) {
        foreach ($child in Get-ChildItem -Directory -LiteralPath $dir) {
            $paths += @(Get-ChildItem -LiteralPath $child.FullName -File -Filter '*.gproj' | ForEach-Object FullName)
        }
    }
    $index = @{}
    foreach ($path in @($paths | Where-Object { $_ } | ForEach-Object { (Get-Item -LiteralPath $_).FullName } | Sort-Object -Unique)) {
        $native = [GcNativeBlock]::Read($path,'GameProject')
        $id = Get-AddonGuid $native.Text('GUID')
        $name = $native.Text('ID')
        if ($index.ContainsKey($id) -or $name -notmatch '^[a-z0-9_.-]{1,128}$' -or $name -in @('.','..')) {
            throw "Invalid or duplicate addon project $name/$id"
        }
        $index[$id] = [pscustomobject]@{name=$name; directory=(Split-Path $path); dependencies=$native.ProjectDependencies()}
    }
    $index
}

function Get-Dependencies($index, $roots) {
    $closure = @{}
    $namesSeen = @{}
    $pending = [Collections.Generic.Stack[string]]::new()
    foreach ($value in $roots) { $pending.Push($value) }
    while ($pending.Count) {
        $id = Get-AddonGuid $pending.Pop()
        if ($id -in $stock -or $closure.ContainsKey($id)) { continue }
        if (!$index.ContainsKey($id)) { throw "Cannot verify dependency $id. Its addon.gproj is missing." }
        $addon = $index[$id]
        if ($coverage -eq 'reviewed mission runtime requirements' -and $id -in @('6156F2F771D5D73E','62D55563549DA97C')) {
            $libraryBaseline = $stock + @('623555110E2B2CA1','6A115D5DFF7ED870')
            $extra = @($addon.dependencies | Where-Object { $_ -notin $libraryBaseline })
            if ($extra.Count) {
                throw "$($addon.name) still declares collection dependencies ($($extra -join ', ')). Install its updated shared-library build."
            }
        }
        if ($namesSeen.ContainsKey($addon.name) -or $addon.name -match '^GlobalConflicts(Workshop|Workbench)(Dev)?$') {
            throw "Ambiguous addon name or authoring collection: $($addon.name)"
        }
        $namesSeen[$addon.name] = $true
        $closure[$id] = $addon
        foreach ($dependency in $addon.dependencies) { $pending.Push($dependency) }
    }
    $closure
}

function Assert-AddonVersion($addon, [string]$id, [string]$version) {
    $path = Join-Path $addon.directory 'ServerData.json'
    if (!(Test-Path -LiteralPath $path)) { throw "Cannot verify required addon version ${id}=$version" }
    $data = Get-Content -LiteralPath $path -Encoding UTF8 -Raw | ConvertFrom-Json
    if ($data.id -ne $id -or $data.revision.version -cne $version) {
        throw "Installed addon version mismatch for ${id}=$version. Found $($data.id)=$($data.revision.version) in $path."
    }
}

function Read-WorkshopDownloads($state, $profilePath, $nonce, $pins, $launchLog) {
    # Tail only this process's console. Cached mods need not produce a download line.
    if (!$state.path) {
        $folders = Get-ChildItem -LiteralPath (Join-Path $profilePath 'logs') -Directory -ErrorAction SilentlyContinue |
            Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 2
        foreach ($folder in $folders) {
            $path = Join-Path $folder.FullName 'console.log'
            $head = Get-Content -LiteralPath $path -TotalCount 64 -ErrorAction SilentlyContinue
            if ($head -match "ENGINE\s+: CLI Params: .*?-gcLaunchId $nonce(?: |$)") {
                $state.path = $path
                break
            }
        }
        if (!$state.path) { return }
    }
    try {
        $file = [IO.File]::Open($state.path,'Open','Read','ReadWrite, Delete')
        try {
            $file.Position = $state.offset
            $reader = [IO.StreamReader]::new($file)
            $chunk = $state.partial + $reader.ReadToEnd()
            $state.offset = $file.Position
        } finally { $file.Dispose() }
    } catch [IO.IOException] { return }
    $end = $chunk.LastIndexOf("`n") + 1
    $state.partial = $chunk.Substring($end)
    foreach ($line in $chunk.Substring(0,$end).Split("`n")) {
        if ($line -notmatch '^\s*\d+:\d+:\d+\.\d+\s+BACKEND\s+: (?:Downloading (?<id>[A-F0-9]{16}) version|Updating (?<id>[A-F0-9]{16}) from [0-9.]+ to) (?<target>[0-9.]+)\s*$') { continue }
        $id = $Matches.id
        $download = $Matches.target
        if (!$pins[$id]) { continue }
        $message = "Workshop download $id requested=$($pins[$id]) downloading=$download"
        [IO.File]::AppendAllText($launchLog, "$message`r`n")
        Write-Host $message
        if ($download -cne $pins[$id]) { throw "Workshop version mismatch. $message. See $($state.path)" }
    }
}

function Confirm-WorkshopPins($entries, $installed, $requiredByDefault) {
    foreach ($id in $entries.Keys) {
        $entry = $entries[$id]
        if (!$entry.version) { continue }
        if (!$installed[$id]) {
            if (Test-RequiredWorkshopRoot $entry $requiredByDefault) { throw "Missing pinned addon $id=$($entry.version)" }
            continue
        }
        try { Assert-AddonVersion $installed[$id] $id $entry.version }
        catch {
            if ($launchLog) { [IO.File]::AppendAllText($launchLog, "$($_.Exception.Message)`r`n") }
            throw
        }
        $message = "Verified Workshop install $id=$($entry.version)"
        if ($launchLog) { [IO.File]::AppendAllText($launchLog, "$message`r`n") }
        Write-Host $message
    }
}

function Read-WorkshopPage($id) {
    $stamp = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds()
    $page = Invoke-WebRequest "https://reforger.armaplatform.com/workshop/${id}?check=$stamp" -UseBasicParsing -TimeoutSec 30
    $data = [regex]::Match($page.Content, '<script id="__NEXT_DATA__"[^>]*>(.*?)</script>', 'Singleline')
    if (!$data.Success) { throw "Cannot verify the Workshop dependency list for $id." }
    $props = ($data.Groups[1].Value | ConvertFrom-Json).props.pageProps
    if ($props.asset.id -ne $id) { throw "Unexpected Workshop page for $id." }
    return $props
}

function Get-WorkshopRelease($id) {
    if ($workshopReleases -and $workshopReleases.ContainsKey($id)) { return $workshopReleases[$id] }
    $pin = $entries[$id].version
    if ($pin -and $cached[$id]) {
        $file = Join-Path $cached[$id].directory 'ServerData.json'
        if ([IO.File]::Exists($file)) {
            $data = [IO.File]::ReadAllText($file) | ConvertFrom-Json
            if ($data.id -eq $id -and $data.revision.version -ceq $pin) {
                $deps = @{}
                foreach ($dep in $cached[$id].dependencies) {
                    if ($dep -notin $stock) { $deps[$dep] = $dep }
                }
                $workshopReleases[$id] = [pscustomobject]@{id=$id;name=$cached[$id].name;version=$pin;deps=$deps}
                return $workshopReleases[$id]
            }
        }
    }
    try { $asset = (Read-WorkshopPage $id).asset }
    catch {
        if (!$pin) { throw }
        $asset = $entries[$id]
    }
    $version = $asset.currentVersionNumber
    # The Workshop page only exposes dependency IDs for the current release.
    # Older versions can also fall outside the visible version history.
    if ($pin -and $pin -cne $version) {
        Write-Warning "Dependencies for $id version $pin are unknown until Reforger installs it. Preview may be incomplete."
        $workshopReleases[$id] = [pscustomobject]@{id=$id;name=$asset.name;version=$pin;deps=@{};deferred=$true}
        return $workshopReleases[$id]
    }
    $release = @($asset.versions | Where-Object { $_.version -ceq $version -and $_.published })
    if ($asset.id -ne $id -or $release.Count -ne 1 -or $asset.dependencies -isnot [array] -or
        $release[0].dependenciesCount -ne $asset.dependencies.Count) { throw "Incomplete Workshop release metadata for $id." }
    $deps = @{}
    foreach ($row in $asset.dependencies) {
        # Ignore only explicit empty slots. A missing asset or ID is incomplete metadata.
        if (($row -is [string] -and $row.Length -eq 0) -or
            ($row.asset.id -is [string] -and $row.asset.id.Length -eq 0)) { continue }
        $dep = Get-AddonGuid $row.asset.id
        if ($deps.ContainsKey($dep) -or !$row.asset.name) { throw "Invalid Workshop dependencies for $id." }
        $deps[$dep] = $row.asset.name
    }
    $releaseInfo = [pscustomobject]@{id=$id; name=$asset.name; version=$version; deps=$deps}
    if ($null -ne $workshopReleases) { $workshopReleases[$id] = $releaseInfo }
    return $releaseInfo
}

function Test-RequiredWorkshopRoot($entry, $requiredByDefault) {
    if ($null -eq $entry.required) { return $requiredByDefault -ne $false }
    return $entry.required -ne $false
}

function Get-WorkshopReview($entries, $requiredByDefault) {
    $libraries = @('62D55563549DA97C','6156F2F771D5D73E')
    $core = @('623555110E2B2CA1','6A115D5DFF7ED870')
    $allowed = @{}
    $wanted = @{}
    $unexpected = @{}
    $releases = @{}
    $coreDeferred = $false
    foreach ($id in @($core + @($entries.Keys) | Sort-Object -Unique)) {
        try { $r = Get-WorkshopRelease $id }
        catch {
            $entry = $entries[$id]
            $optional = $entry -and !(Test-RequiredWorkshopRoot $entry $requiredByDefault)
            if (!$optional -or $id -in ($libraries + $core)) { throw }
            Write-Warning "Optional baseline addon $id could not be reviewed. Reforger will apply its configured optional status."
            $r = [pscustomobject]@{id=$id; name=$entry.name; version=$entry.version; deps=@{}}
        }
        $releases[$id] = $r
        if ($id -in $core) {
            if ($r.deferred) { $coreDeferred = $true }
            $allowed[$id] = $r.name
            foreach ($dep in $r.deps.Keys) { $allowed[$dep] = $r.deps[$dep] }
        }
    }
    foreach ($id in $entries.Keys) {
        $r = $releases[$id]
        $wanted[$id] = $r.name
        foreach ($dep in $r.deps.Keys) {
            if ($dep -in $stock) { continue }
            if ($id -in $libraries -and !$coreDeferred -and !$allowed.ContainsKey($dep)) {
                $unexpected["$id/$dep"] = "$($r.name) requires $($r.deps[$dep]) ($dep)"
            } else { $wanted[$dep] = $r.deps[$dep] }
        }
    }
    [pscustomobject]@{addons=$wanted; unexpected=$unexpected}
}

# Only mandatory roots may activate another required mod. An optional RHS
# baseline entry must never become mandatory through its compatibility patch.
function Add-CompatibilityMods($index, [switch]$VerifyInstalled) {
    if (!$compatibility) { return }
    $pending = [Collections.Generic.Stack[string]]::new()
    $seen = @{}
    foreach ($id in $entries.Keys) {
        if (Test-RequiredWorkshopRoot $entries[$id] $template.game.modsRequiredByDefault) { $pending.Push($id) }
    }
    do {
        while ($pending.Count) {
            $id = Get-AddonGuid $pending.Pop()
            if ($id -in $stock -or $seen.ContainsKey($id)) { continue }
            $seen[$id] = $true
            if ($index.ContainsKey($id) -and ($VerifyInstalled -or !$entries[$id].version)) {
                $deps = $index[$id].dependencies
            } elseif ($Local -or $VerifyInstalled) {
                throw "Cannot verify dependency $id. Its addon.gproj is missing."
            } else {
                $deps = (Get-WorkshopRelease $id).deps.Keys
            }
            foreach ($dep in $deps) { $pending.Push($dep) }
        }
        foreach ($rule in $compatibility) {
            $id = Get-AddonGuid $rule.modId
            if (!$rule.requires.Count) { throw "Empty compatibility condition for $id" }
            if ($entries.Contains($id) -or $seen.ContainsKey($id) -or $id -in $omitted) { continue }
            $missing = @($rule.requires | Where-Object { !$seen.ContainsKey((Get-AddonGuid $_)) })
            if (!$missing.Count) {
                if ($VerifyInstalled) { throw "Installed dependencies require compatibility addon $id. Relaunch with the updated cache." }
                $entries[$id] = [pscustomobject]@{modId=$id;name=$rule.name;required=$true}
                if ($baselinePins[$id]) { Set-Field $entries[$id] version $baselinePins[$id] }
                $pending.Push($id)
            }
        }
    } while ($pending.Count)
}

if ($entries.Contains('6B8E05204D634FA9')) { throw 'GC Workshop is an authoring collection' }
$selected = $null
$workshopReleases = @{}
if ($Local) {
    $paths = @($metadata.ownerProject) + $Project
    $installed = Get-Projects $paths $AddonDirectory
    Add-CompatibilityMods $installed
    $selected = Get-Dependencies $installed $entries.Keys
    foreach ($id in $versionPins.Keys) { Assert-AddonVersion $selected[$id] $id $versionPins[$id] }
} else {
    $cached = @{}
    # Website selections may rebuild the baseline. Only pin roots still selected.
    foreach ($id in $entries.Keys) {
        if ($baselinePins[$id]) { Set-Field $entries[$id] version $baselinePins[$id] }
    }
    $folder = Join-Path $AddonDownloadDirectory 'addons'
    if (Test-Path -LiteralPath $folder -PathType Container) { $cached = Get-Projects @() @($folder) }
    Add-CompatibilityMods $cached
    foreach ($id in $entries.Keys) {
        if ($entries[$id].version) { Write-Host "Workshop pin: $id=$($entries[$id].version)" }
    }
}
Set-Field $template.game mods @($entries.Values)
$plan = [pscustomobject]@{scenario=$scenario; world=$world; worldFile=$knownWorldFile; coverage=$coverage; mods=@($entries.Values); baseline=$baseline; excluded=$omitted; optional=$optionalMods}
if ($Local) { Set-Field $plan localAddonIds @($selected.Keys | Sort-Object) }
if ($PlanOnly -and !$Local -and $coverage -eq 'reviewed mission runtime requirements' -and $metadata.ownerId -eq '62D55563549DA97C') {
    $review = Get-WorkshopReview $entries $template.game.modsRequiredByDefault
    Write-Host "Proposed Workshop set for $scenario ($($review.addons.Count) addons including native dependencies)"
    foreach ($id in @($review.addons.Keys | Sort-Object)) { Write-Host "$id  $($review.addons[$id])" }
    if ($review.unexpected.Count) {
        foreach ($issue in @($review.unexpected.Values | Sort-Object)) { Write-Host $issue }
        throw 'Published shared libraries still require extra addons. Stopped before server startup or Workshop downloads.'
    }

}
if ($PlanOnly) {
    Write-Host "Scenario $scenario ($coverage)"
    if ($Local) {
        foreach ($id in $plan.localAddonIds) { Write-Host "$id  $($selected[$id].name)" }
    } else {
        Write-Host 'Workshop roots (native dependencies are resolved during startup)'
        foreach ($entry in $plan.mods) { Write-Host "$($entry.modId)  $($entry.name)" }
    }
    return $plan
}

function Enter-LaunchProfile([string]$profilePath, [string]$exe, [bool]$handoff) {
    $active = Join-Path $profilePath 'gc-launch.active'
    $lockPath = Join-Path $profilePath 'gc-launch.lock'
    $prior = $null
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while ($true) {
        try { $held = [IO.File]::Open($lockPath,'OpenOrCreate','ReadWrite','None'); break }
        catch [IO.IOException] {
            if (($_.Exception.HResult -band 0xffff) -notin 32,33 -or !$handoff) { throw }
        }
        if ($timer.Elapsed.TotalSeconds -ge 30) { throw "Another launcher still holds $lockPath. Its server may still be running." }
        try { $current = [IO.File]::ReadAllText($active) }
        catch [IO.FileNotFoundException] { Start-Sleep -Milliseconds 200; continue }
        if ($null -eq $prior) {
            if ($current -notmatch '^Launch ([0-9a-f-]{36}), scenario ') { throw "Unrecognized profile marker: $active" }
            $prior = $current
            $stopId = [guid]::Parse($Matches[1]).ToString()
            [IO.File]::WriteAllText((Join-Path $profilePath "gc-launch.stop.$stopId"),'')
        } elseif ($prior -cne $current) { throw "Another launch took ownership of $active." }
        Start-Sleep -Milliseconds 200
    }
    try {
        if ([IO.File]::Exists($active)) {
            $current = [IO.File]::ReadAllText($active)
            if ($null -ne $prior -and $current -cne $prior) { throw "Another launch took ownership of $active." }
            $pattern = '^Launch ([0-9a-f-]{36}), scenario [^\r\n]+, profile ' + [regex]::Escape($profilePath) + '$'
            if ($current -notmatch $pattern) { throw "Unrecognized profile marker: $active" }
            $staleId = [guid]::Parse($Matches[1]).ToString()
            # The launcher lock dies with its process. Its engine child can survive it.
            $names = @('ArmaReforgerServer.exe',[IO.Path]::GetFileName($exe))
            $servers = @(Get-CimInstance Win32_Process -Property Name,ProcessId,CommandLine -ErrorAction Stop | Where-Object {
                $_.Name -in $names -or $_.Name -like 'ArmaReforger*.exe' -or
                ($_.CommandLine -like '*-gcLaunchId*' -and $_.CommandLine -like "*$staleId*")
            })
            if ($servers.Count) {
                throw "Profile marker for launch $staleId remains and Reforger is running (PID $($servers.ProcessId -join ', ')). Leaving $active intact."
            }
            [IO.File]::Delete((Join-Path $profilePath "gc-launch.stop.$staleId"))
            [IO.File]::Delete($active)
            Write-Host "Recovered unused profile from launch $staleId."
        }
        return $held
    } catch { $held.Dispose(); throw }
}

$profilePath = [IO.Directory]::CreateDirectory($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($ProfileDirectory)).FullName
$cache = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($AddonDownloadDirectory)
if (!$Local) { Assert-WorkshopMissionReady $cache $metadata }
$generatedPath = Join-Path $profilePath 'gc-launch.generated.json'
if ($generatedPath -eq $configFile) { throw 'Choose a base config distinct from the generated output' }
$active = Join-Path $profilePath 'gc-launch.active'
if ($WorkerDirectory) {
    if ($DedicatedService) {
        # ServiceName is an exact, private host setting. Validate it before handing off.
        $service = New-Object System.ServiceProcess.ServiceController($DedicatedService)
        $service.Refresh()
        $null = $service.Status
    }
    $workerStop = Join-Path $WorkerDirectory 'stop'
    $planTemp = Join-Path $WorkerDirectory 'plan.tmp'
    [IO.File]::WriteAllText($planTemp, ($plan | ConvertTo-Json -Depth 15))
    [IO.File]::Move($planTemp,(Join-Path $WorkerDirectory 'plan.json'))
    $waiting = [Diagnostics.Stopwatch]::StartNew()
    while (!(Test-Path -LiteralPath (Join-Path $WorkerDirectory 'start'))) {
        if ((Test-Path -LiteralPath $workerStop) -or $waiting.Elapsed.TotalSeconds -gt 120) { throw 'Launch handoff expired' }
        Start-Sleep -Milliseconds 200
    }
    if ($service -and $service.Status -ne 'Stopped') {
        $service.Stop()
        $service.WaitForStatus('Stopped',[TimeSpan]::FromSeconds(45))
    }
}
$lock = Enter-LaunchProfile $profilePath $exe ([bool]$WorkerDirectory)
$child = $null
$stage = $null
$ownsMarker = $false
try {
    if (Test-Path -LiteralPath $active) { throw "Previous launcher exited without cleanup. Check its server and reconcile $active before restarting." }
    # The previous server must release its files before SteamCMD can patch them.
    if (!$Local) {
        if ($WorkerDirectory -and [IO.File]::Exists($workerStop)) { throw 'Launch cancelled before server update.' }
        Write-Host 'Checking for Arma Reforger Server updates with SteamCMD.'
        & $SteamCmd '+@ShutdownOnFailedCommand' 1 '+force_install_dir' $installDir '+login' anonymous '+app_update' 1874900 '+quit' | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "SteamCMD server update failed (exit code $LASTEXITCODE)." }
        if ($WorkerDirectory -and [IO.File]::Exists($workerStop)) { throw 'Launch cancelled during server update.' }
        Write-Host 'Arma Reforger Server is up to date.'
    }
    $nonce = [guid]::NewGuid().ToString()
    $ownerStop = Join-Path $profilePath ("gc-launch.stop." + $nonce)
    $arguments = @('-profile',$profilePath,'-gcLaunchId',$nonce,'-maxFPS','60','-logStats','5000')
    if ($briefingLaunchId) { $arguments += @('-gcBriefingLaunchId',$briefingLaunchId) }
    if ($Local) {
        Write-Warning 'Local addon test uses -server and does not apply server JSON hosting settings.'
        $stage = [IO.Directory]::CreateDirectory((Join-Path $profilePath "local-$nonce")).FullName
        foreach ($addon in $selected.Values) {
            $null = New-Item -ItemType Junction -Path (Join-Path $stage $addon.name) -Target $addon.directory
        }
        if ($LocalBaseProject) { $arguments += @('-gproj',(Get-Item -LiteralPath $LocalBaseProject).FullName) }
        $localIds = foreach ($id in $selected.Keys | Sort-Object) { $selected[$id].name }
        $arguments += @('-addonsDir',$stage,'-addons',($localIds -join ','),'-server',$scenario)
    } else {
        $json = $template | ConvertTo-Json -Depth 100
        $tempConfig = Join-Path $profilePath "$nonce.tmp"
        [IO.File]::WriteAllText($tempConfig,$json)
        if ([IO.File]::Exists($generatedPath)) { [IO.File]::Replace($tempConfig,$generatedPath,[NullString]::Value) }
        else { [IO.File]::Move($tempConfig,$generatedPath) }
        $arguments += @('-config',$generatedPath,'-addonDownloadDir',$cache)
    }
    # Arguments are fixed switches, validated native IDs and Windows paths.
    $quoted = foreach ($arg in $arguments) { '"' + $arg.Replace('"','\"') + '"' }
    [IO.File]::WriteAllText($active,"Launch $nonce, scenario $scenario, profile $profilePath")
    $ownsMarker = $true
    $launchLog = Join-Path $profilePath 'gc-launch.log'
    $downloadState = @{path=$null;offset=0;partial=''}
    $activePins = @{}
    foreach ($id in $entries.Keys) {
        if ($entries[$id].version) { $activePins[$id] = $entries[$id].version }
    }
    $workingDirectory = Split-Path $exe
    [IO.File]::WriteAllLines($launchLog, [string[]]@(
        "Launch: $nonce at $([DateTime]::UtcNow.ToString('o'))",
        "Scenario: $scenario", "Executable: $exe", "Working directory: $workingDirectory",
        "Arguments: $($quoted -join ' ')", "Engine logs: $(Join-Path $profilePath 'logs')"
        "Base config: $configFile"
        foreach ($id in $activePins.Keys) { "Workshop pin: $id=$($activePins[$id])" }
    ))
    Write-Host "Starting Reforger for $scenario. Engine logs: $(Join-Path $profilePath 'logs')"
    try {
        $info = New-Object Diagnostics.ProcessStartInfo
        $info.FileName = $exe
        $info.WorkingDirectory = $workingDirectory
        $info.Arguments = $quoted -join ' '
        $info.UseShellExecute = $false
        # Inherit this console and its output handles so the engine writes live.
        $info.CreateNoWindow = $false
        $child = [Diagnostics.Process]::Start($info)
    } catch {
        [IO.File]::AppendAllText($launchLog, "Process creation failed: $($_.Exception.Message)`r`n")
        throw
    }
    $started = "Started Reforger PID $($child.Id). Launch diagnostics: $launchLog"
    [IO.File]::AppendAllText($launchLog, "$started`r`n")
    Write-Host $started
    $receiptPath = Join-Path $profilePath 'profile\GCLaunchReceipt.json'
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while ($true) {
        if ($activePins.Count) { Read-WorkshopDownloads $downloadState $profilePath $nonce $activePins $launchLog }
        if ($child.HasExited) {
            $child.WaitForExit()
            $failure = "Reforger PID $($child.Id) exited before mission readiness (code $($child.ExitCode))."
            if (!$Local -and $metadata.githubOwner) {
                $failure += Get-HeaderFailureHint $profilePath $nonce $scenario $metadata.githubOwner $cache
            }
            [IO.File]::AppendAllText($launchLog, "$failure`r`n")
            throw "$failure See $launchLog and the engine logs in $(Join-Path $profilePath 'logs')."
        }
        if ($StartupTimeoutSeconds -gt 0 -and $timer.Elapsed.TotalSeconds -ge $StartupTimeoutSeconds) { throw "Timed out waiting for startup receipt. See $profilePath." }
        if ($WorkerDirectory -and [IO.File]::Exists($workerStop)) { throw "The website worker stopped this launch before receiving a verified startup receipt. See $launchLog." }
        if ([IO.File]::Exists($ownerStop)) { return }
        if ($NativeScenario) {
            # A fresh engine log binds world initialization and network startup to this launch.
            $logs = Get-ChildItem -LiteralPath (Join-Path $profilePath 'logs') -Directory -ErrorAction SilentlyContinue | Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 2
            $ready = $false
            foreach ($folder in $logs) {
                $console = Join-Path $folder.FullName 'console.log'
                if (!(Test-Path -LiteralPath $console)) { continue }
                $lines = Get-Content -LiteralPath $console -Raw -ErrorAction SilentlyContinue
                if ($lines -match [regex]::Escape("-gcLaunchId $nonce") -and
                    $lines -match $nativeReadyPattern) { $ready = $true; break }
            }
            if ($ready) {
                if ($activePins.Count) {
                    $installed = Get-Projects @() @((Join-Path $cache 'addons'))
                    Confirm-WorkshopPins $entries $installed $template.game.modsRequiredByDefault
                    Add-CompatibilityMods $installed -VerifyInstalled
                }
                break
            }
            Start-Sleep -Milliseconds 500
            continue
        }
        $receipt = $null
        if ([IO.File]::Exists($receiptPath)) {
            try { $receipt = [IO.File]::ReadAllText($receiptPath) | ConvertFrom-Json } catch { }
        }
        if ($receipt -and $receipt.launchId -ceq $nonce) {
            $actual = @($receipt.addonGuids | Where-Object { $_ -notin $stock } | Sort-Object -Unique)
            $owner = $null
            if (!$Local) {
                # The engine has fetched the declared Workshop mods and their native dependencies.
                $installed = Get-Projects @() @((Join-Path $cache 'addons'))
                $roots = foreach ($id in $entries.Keys) {
                    if ((Test-RequiredWorkshopRoot $entries[$id] $template.game.modsRequiredByDefault) -or $id -in $actual) { $id }
                }
                $selected = Get-Dependencies $installed $roots
                Confirm-WorkshopPins $entries $selected $template.game.modsRequiredByDefault
                if ($activePins.Count) { Add-CompatibilityMods $selected -VerifyInstalled }
                if ($metadata.githubOwner -or ($metadata.ownerId -and $coverage -eq 'reviewed mission runtime requirements')) {
                    $ownerKey = if ($metadata.githubOwner) { $metadata.githubOwner } else { $metadata.ownerId }
                    $owner = $selected[$ownerKey]
                    if (!$owner) { throw 'Workshop did not install the requested mission owner.' }
                    if ($metadata.PSObject.Properties['githubOwnerDependencies'] -and (Compare-Object @($metadata.githubOwnerDependencies) @($owner.dependencies | Sort-Object -Unique))) {
                        throw 'Workshop mission project dependencies differ from GC Missions Dev. Publish the updated shared addon.'
                    }
                }
            }
            Assert-RuntimeReceipt $receipt $nonce $scenario $world $knownWorldFile $selected $actual
            if ($owner) { Confirm-InstalledMission $metadata $owner $resource $actual }
            break
        }
        Start-Sleep -Milliseconds 500
    }
    if (!$NativeScenario) { Write-Host "Verified mounted addons for $scenario" }
    foreach ($id in @($selected.Keys | Sort-Object)) { Write-Host "$id  $($selected[$id].name)" }
    Write-Output "Ready: $scenario ($($selected.Count) addons), PID $($child.Id)"
    if ($WorkerDirectory) {
        $readyTemp = Join-Path $WorkerDirectory 'ready.tmp'
        $skipped = @()
        $forced = @()
        if (!$NativeScenario) {
            $skipped = @($optionalMods | Where-Object { $_ -notin $actual })
            $forced = @($omitted | Where-Object { $_ -in $actual })
        }
        [IO.File]::WriteAllText($readyTemp,(@{processId=$child.Id; scenario=$scenario; skipped=$skipped; forced=$forced} | ConvertTo-Json))
        [IO.File]::Move($readyTemp,(Join-Path $WorkerDirectory 'ready.json'))
    }
    if (!$StopAfterReceipt) {
        while (!$child.WaitForExit(500)) { if ([IO.File]::Exists($ownerStop) -or ($WorkerDirectory -and [IO.File]::Exists($workerStop))) { return } }
        if ($child.ExitCode -ne 0) { throw "Server exited with code $($child.ExitCode)" }
    }
} finally {
    if ($child -and !$child.HasExited) { $child.Kill(); $child.WaitForExit() }
    if ($ownsMarker) { [IO.File]::Delete($ownerStop); [IO.File]::Delete($active) }
    if ($tempConfig -and [IO.File]::Exists($tempConfig)) { [IO.File]::Delete($tempConfig) }
    if ($stage) {
        foreach ($junction in [IO.Directory]::GetDirectories($stage)) { [IO.Directory]::Delete($junction) }
        [IO.Directory]::Delete($stage)
    }
    $lock.Dispose()
}
