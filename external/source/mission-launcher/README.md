# Launch a GC mission on Windows

See [in-process scenario switching tests](scenario-switching.md) for the cases where a running server could reuse its mounted addons. The launcher still starts a fresh process for each mission.

Manual and website mission launches require `C:\steamCMD\steamcmd.exe` (override with `-SteamCmd`). The launcher checks paths first, validates the mission, then waits for the previous server to stop before running anonymous SteamCMD `app_update 1874900` in the selected server executable's directory. SteamCMD installs available updates automatically. A failed check or update blocks startup. Plans, metadata exports and `-Local` diagnostics skip SteamCMD.

Run [Start-GCMission.bat](../../Start-GCMission.bat) with a unique GC mission filename, a repository path such as `Missions/Perfk/RaceDayKunar.conf`, or the GUID-qualified mission header ID. Duplicate filenames require a repository path. The batch file includes the launcher and native reader and uses Windows PowerShell 5.1.

```cmd
Start-GCMission.bat RaceDayKunar.conf -Config "C:\Reforger\server.json"
```

For a Workshop launch with a GC `Missions/...` ID, the launcher fetches the native header, its resource metadata and the owning project file from one commit of the public `Global-Conflicts-ArmA/gc-reforger-missions` repository on `dev`. It verifies the scenario GUID and prints the commit. This works before any addons are installed. Reforger downloads the selected Workshop content on launch. For GC mission headers resolved from GitHub, readiness uses the running game's launch receipt to verify the scenario, world and exact mounted addon set. This also works when Workshop omits the mission from its scenario index. A newly pushed mission needs a published Workshop build containing its playable content.

For GitHub missions, the launcher checks the cached Workshop archive before
manual or website server handoff. If the cached version matches the requested
release and lacks the header or points to another world, the running server stays up.
A different or empty cache allows a download. If the version cannot be verified,
the launcher warns and lets Reforger try. Install the rebuilt
`external/Start-GCMission.bat` on the server to use this check.

## Pinning Workshop versions

In the server's `configs\new-modpack.json` or the file passed to `-Config`,
edit the existing entry in `game.mods`. For example, this requests a specific
GC Missions Dev release.

```json
{ "modId": "62D55563549DA97C", "name": "Global Conflicts Missions Dev", "version": "1.0.19" }
```

Any mod can have its own version string. Omit it or use an empty string to
follow Workshop updates. Website launches with a versions map use only the
website selection. A blank field requests latest even if the server JSON has
a version. Manual launches and older jobs without a versions map apply config pins by GUID to
selected mods, including mods reselected by a custom pack. Excluded mods stay
excluded. Adding a new entry also adds that mod to the standard baseline.
Each dependency follows its own version settings. Keep the base file as the
source of truth because the launcher replaces `gc-launch.generated.json`.

Check the `Workshop pin` lines with `-PlanOnly`. A plan cannot guarantee an
older release is downloadable or compatible with the current server and
mission header. When the exact release is uncached and the Workshop only
lists current dependencies, the preview is partial. The launcher checks
installed versions and compatibility rules before reporting readiness.
If a newly downloaded dependency needs a compatibility addon, relaunch with
the populated cache. Optional mods can still be skipped.

For a suspected version mismatch, check `gc-launch.log` in the active server
profile. It records the base config path, generated config argument, download
directory, launch ID and selected pins. A line such as
`Workshop download 62D55563549DA97C requested=1.0.19 downloading=1.0.19`
reports the backend's download for this launch. A different download version
stops startup. A cache hit may have no download line. The final
`Verified Workshop install` check uses the addon's `ServerData.json`.
The standard website worker runs `C:\ArmAServers\scripts\reforger\Start-GCMission.bat`.
Replace that copy when updating the launcher. Keep server JSON private.

## Conditional compatibility addons

GC requires Zagoria BMP-2 FIX whenever Zagoria 89 BMP2 is required,
including through another mod. This rule lives in the launcher and leaves
mission headers and Workshop projects unchanged. After publishing a new
batch, update the website worker's LobbyLauncherInstall revision and both
file hashes so managed launches receive the same policy.

Add a row to `compatibility.json` with the patch name, Workshop `modId` and
all prerequisite GUIDs in `requires`. Rebuild with `Build-Launcher.ps1` and
deploy the resulting batch file. The dedicated Python planner reads the same
file alongside `server_plan.py`.

Both planners expand mandatory roots through native dependencies before
selecting patches. New patches can satisfy further rules.
An optional baseline entry alone cannot trigger a required patch. Explicit
patch selections and exclusions in the Windows launcher take precedence.

The Windows launcher uses installed projects and queries Workshop for missing
projects on remote launches. Check the plan after updating the server cache.
Manual game presets and standalone Workbench launches bypass the launcher.

For stock equipment, Create Mission Data and submission inspect the saved
resource graph before launch. The BTR-70 base, standard and FIA vehicle
prefabs select Gs Mountable BTR-70. The M252 and 2B14 weapon prefabs select
Adult Mortars. Authored variants inherit the rule when the scan reaches
their parent. Ammunition, decals and vehicle parts alone do not trigger it.
Install both patches when authoring affected missions. The resulting runtime
IDs travel in the header, so the website and manual launcher use the same
selection. Script-only spawns still need explicit requirements.

## Before publishing Missions Dev

On the publishing machine, run this from the GC Lobby checkout with Python 3
and Git available. Save local work first.

```powershell
python external/source/mission-launcher/check_mission_publish.py --sync
```

This fast-forwards a clean sibling `gc-reforger-missions` checkout on `dev`.
Omit `--sync` for a read-only check. Use `--repo PATH` for another checkout.
The check compares HEAD with GitHub and verifies tracked headers in both
`Missions` and `Configs/Missions`, their worlds, resource identities, native
index entries and required catalogue sidecars. The shared base template is skipped.

If resources are unindexed, open the updated Missions Dev project in Workbench,
allow it to register the files, then close it to flush the database and rerun
the check. Resolve any reported mismatches before uploading from that same
checkout. The command exits nonzero on failure. Workbench's manual Publish
button operates independently. A successful check does not upload anything.

## Runtime requirements

GC Missions supplies the shared world and header. The `m_aRuntimeAddonIds`
field selects the providers used by that scenario. The launcher adds the server
baseline, header owner, catalogue requirements. Reforger then
mounts the native dependencies of those roots. GC Workshop holds the optional
providers for authoring. Keep it and optional equipment out of the server
baseline. GC Core currently includes the ACE Dev suite and CSI. Set any further
always-on systems, including suppression or mortars, in `game.mods`.

For reviewed GC Missions headers, `-PlanOnly` previews the published Workshop
dependency lists and flags extra dependencies declared by the shared libraries.
On a live launch, Reforger checks for updates, downloads and mounts the addons
from the generated server config. Before reporting readiness, the launcher
checks the installed shared-library dependencies and the mounted addon IDs.
GitHub supplies the mission selection and verified runtime requirements.
The playable build comes from Workshop. Launches stop when a GC Missions
header has no verified runtime list.

**Automatic authoring.** Create Mission Data and Refresh metadata only resolve
runtime providers from saved files. Submit repeats the scan against the merged
Git tree before review. Both header locations, `Missions/` and `Configs/Missions/`,
are supported. Authors need the installed game and their addons. Python is
bundled. After changing the scanner or its imports, maintainers rebuild
`external/workbench/GC-MissionRuntime.exe` with `Build-Runtime.ps1` and commit it
with the source. GC Tools submission changes also require updating GCWorkbench.zip.

**Bulk authoring.** On the authoring machine, run the following from the GC Lobby
checkout after saving changes or updating the addon cache. Keep the Missions,
Units and Core Dev checkouts and the retail Workshop cache current. This checks
every mission in one local run and leaves the addons untouched.

```powershell
python external/source/mission-launcher/bulk_mission_metadata.py --check
```

Refresh runtime requirements and slotting metadata for every mission in one batch:

```powershell
python external/source/mission-launcher/bulk_mission_metadata.py --all-metadata --write
```

It reads the saved mission layers, inherited group and character prefabs, faction
callsign tables, mission overrides and English string tables from the installed
addons. It updates native roster snapshots in place, including companion catalogs.
The original slot order and slot identifiers are preserved. A blank authored
index remains available for the game to assign at runtime. Use `--check` in place of `--write` to
check for drift. The cache directory contains `roster-coverage.json` with the
result for each group.
If the captured slot identities no longer match the saved world, the batch
identifies the affected roster and stops before changing any catalog.

The JSON report lists each mission's current coverage and runtime addon GUIDs.
`dependencyEvidence` gives each addon's saved resource reference or the addon
that requires it. A terrain addon can supply individual props on another map.
For stale lists, compare `missingAfterDependencies` and `extraAfterDependencies`
in the coverage row. These compare both sets after expanding native dependencies
using the installed projects. Empty lists mean the direct declarations changed
but the same providers mount. If the old set cannot resolve, the row includes
`savedDependencyError`. Server baseline extras are outside this comparison.

Create Mission Data, bulk refresh and submission all verify the saved inputs
through the same scanner. Only verified roots belong in `m_aRuntimeAddonIds`.
Embedded and external catalogue addon records supply display labels. Refresh
discards stale editor references and labels outside the verified list. A root
without a title still loads by GUID. The launcher and website use the runtime
list together with explicit requirements and version pins.

For faction dependencies, placed characters and the members of placed groups
select the identity providers. The scanner applies prefab inheritance and
placement overrides, including replaced, appended and empty unit-slot arrays.
Enabled roster variants and configured GC spawn actions, including vehicle crew,
also contribute their character prefabs.
It looks up the resulting affiliations in shared and world-local manager
registrations, then follows the selected definitions and identity configs. This
covers head and body variants, faction flags, callsigns and other linked assets.
Map-marker visibility and briefing filters alone do not require a faction addon.
A spawn catalogue entry contributes its loadout when the mission references it.

An unknown character affiliation or an ambiguous active registration
makes the scan unresolved. The report's optional `unmatchedFactionKeys` field
lists other unmatched keys with their source field and path for author review.
Runtime-created factions and script-selected loadouts still need an explicit
requirement and a test with the intended mounted addon set.

The report includes the first unresolved reference when a scan fails.
`--check` returns a nonzero exit code when a launchable mission has a stale,
unreviewed or unresolved runtime list.

The first pass shares the native resource databases across the catalogue. Later
passes hash the saved inputs, including nested prefabs and the membership of
each world's layer folders. Editing a shared loadout invalidates its consumers.
Changing resource databases, project declarations, source scripts or the scanner
invalidates the catalogue cache. The generated report and cache live under
`%LOCALAPPDATA%\GC\mission-metadata`. Alternate paths are listed in `--help`.

Run the same command with `--write` in place of `--check` to apply the resolved
lists in bulk. Review the resulting header diff and rerun `--check` before
pushing. A successful scan writes `m_aRuntimeAddonIds`. An unresolved scan
clears the launch list, and its reason stays in the report. Use a repeatable `--mission` to check or refresh a subset.
Dedicated-server readiness and scripted or optional behavior still need runtime
verification.

Add `--compact` to a reviewed `--write` run to move the website roster,
factions, start time, asset counts and mod labels into `<header>.conf.catalog`.
Commit the catalogue file alongside the header. The server fetches the header
and scenario identity independently of the catalogue. GC Website 2 reads the
catalogue from the same Git revision. Workbench refreshes that file for migrated
headers. Rerun the bulk updater when the world's requirements change. To inspect
resource provenance, use the single-mission `--runtime-roots` report.

Each `GC_MissionMetadataSlot` in `m_aPlayerSlots` may include `m_sCallsign`
(the group's authored manual callsign) and `m_sRoleDescription` (the loadout's
editable-character UI description, which may be a localization key). Treat absent
and empty strings alike. Automatic faction callsigns are assigned during play.
To publish new roster fields for an existing mission, refresh metadata in
Workbench with the updated GC Lobby loaded and submit the regenerated catalog.
**Single-mission authoring.** From the GC Lobby checkout, refresh the selected GC header after
saving its world or changing a referenced loadout. Pass the installed retail
Workshop cache and stock server data. This writes the launch field into the
existing header and prints the resource path behind each root.

```powershell
python external/source/mission-launcher/build_mission_package.py `
  ../gc-reforger-missions/Missions/Perfk/RaceDayRuha.conf `
  --assets ../gc-reforger-units `
  --stock 'C:/Program Files (x86)/Steam/steamapps/common/Arma Reforger Server/addons' `
  --workshop "$env:USERPROFILE/Documents/My Games/ArmaReforger/addons" `
  --save-runtime-roots
```

Use `--runtime-roots` for a read-only preview. Review the diff and test the
world with the selected set. Dynamic script spawns, intended stock overrides,
and classes supplied by third parties can need extra providers. Record those
in the catalogue's `m_aRequiredAddonIds` so refreshes preserve them. A scan
that cannot identify an asset stops before updating the header. Publish updated builds of the
existing GC Lobby, Units and Missions Dev addons together and refresh GC
Workshop for authors. A Git push updates launch metadata independently of
Workshop publication.

Both Race Day headers were exercised through the batch file with an empty
`game.mods` baseline and the shared Dev projects. The Kunar receipt contained
32 non-stock addons and the Ruha receipt contained 34. Both included Missions,
Units, Core, Lobby and Motorbike. Only Ruha mounted the WCS helicopter stack.
In a disposable Ruha world, adding the Big Chungus AK47 prefab, refreshing
the same header and relaunching added exactly `62A711001B8FDEEA` to the receipt.
Last Bastion used its stock FIA and USSR groups and mounted 28 non-stock
addons. GC Units and both Race Day terrains were absent from its receipt.
These are startup checks. Shared faction and editor catalogues still log
missing optional resources when their providers are absent.

Use `-AddonDirectory "D:\Reforger\addons"` to choose installed headers explicitly, including offline operation. Normal launches by filename, repository path or GUID-qualified Missions path require GitHub verification on each invocation. A stale file in the working directory or download cache cannot replace a missing GitHub match. Local tests and exports can use installed headers. The default installed lookup folder is `C:\Users\Administrator\Documents\My Games\ArmaReforger\addons`. Loose headers and Workshop packages containing GC headers are supported. A full header path also works.

The default server directory is `C:\steamCMD\steamapps\common\Arma Reforger Server`. The launcher uses `ArmaReforgerServer.exe` from that directory and `configs\new-modpack.json` beneath it. Use `-ServerDirectory "D:\Reforger Server"` to select another installation with the same layout, or `-Config "D:\configs\event.json"` to override the server JSON. Add `-PlanOnly` to preview the scenario and mod list.

Keep the header's adjacent `.conf.meta` and owning `addon.gproj` in their original layout. Use the header from the published build available to the server. For deployments that use portable metadata, `-ExportMetadata "Operation.launch.json"` can export a header and the launcher also accepts that export as input. A mission with script-selected content can declare extra Workshop GUIDs
in its catalogue's `m_aRequiredAddonIds`. Legacy `m_aRequiredAddonVersions` entries still require each named addon by GUID. The server config controls Workshop versions. Local diagnostic runs can verify explicitly pinned local packages. Use a self-contained header with verified runtime requirements.

**Live server output.** Run the batch file in Command Prompt. The dedicated server inherits that window and writes its full console output there, including Workshop downloads and mission loading. The launcher prints the verified readiness result in the same window. For troubleshooting, use the current run's engine `console.log` in the profile's `logs` folder.

**What happens on launch.** The script reads the base config afresh. It keeps
baseline mod entries and their version pins, then adds the mission owner,
author-declared requirements and the selected runtime roots by GUID. An optional
baseline entry becomes required for that launch if the mission names it.
Unpinned versions follow Workshop resolution. Reforger receives `-config` with
one replaceable runtime config in the existing server profile root, `C:\Users\Administrator\Documents\My Games\ArmaReforger`. Workshop uses the existing server cache at `C:\Users\Administrator\Documents\My Games\ArmaReforger\addons`. For a different cache, pass its **parent** to `-AddonDownloadDirectory`. Reforger can download missing required packages and updates there. To share startup diagnostics, send the latest engine console log and the launcher's `gc-launch.log`.
`-ServerExe`, `-ProfileDirectory` and `-AddonDownloadDirectory` override these
locations. Use a profile writable only by the server account because its runtime
config includes the server's private settings.

Workshop downloads the native dependencies. After startup the launcher checks
the nonce-bound GC receipt against the scenario, world and exact addon closure
read from the cache's downloaded projects.
When the world's loose metadata is available in the mission addon, it also
checks that exact world owner. Otherwise it checks the world GUID and resource
path and requires a loaded world owner. Startup waits indefinitely by default, including while Workshop downloads run.
Set `-StartupTimeoutSeconds` to a positive number to opt into a deadline. Keep the launcher running with
the server. Shut the server down normally before selecting the next mission.
After an interrupted launcher, check the server process before clearing an
orphaned `gc-launch.active` marker. Startup failures stop the child created by
this invocation.

This direct path runs independently of the website and Python. The existing
[website queue worker](server-worker.md) has its own deployment and configuration
contract. For an unpublished development fixture, use `-Local` with installed
`-Project` paths or `-AddonDirectory` roots. That mode uses `-server` and
`-addons` and applies only the base config's mod selection.

[Dedicated experiment and regression checks](../../development/rhs-load-only/README.md#direct-powershell-launch)

## Earlier source-scanning prototype

This is a **source-scanning experiment, not a production mission restart worker**.
It implements a recursive saved-resource graph, a mission metadata sidecar, a
guarded server-config generator, and an isolated Windows test launcher. It has
no MCP, Workbench process, GitHub, or website runtime dependency. Python 3.12 or
newer is required; no third-party Python packages are needed.

The target is the whole mission: parent world/terrain, every saved world layer,
prefab inheritance, nested objects, inventory, weapons, attachments, configured
random variants and recursively referenced resources. The prototype follows
GUID-qualified references in saved text assets; it does not just count placed
units or reuse the loaded-addon list. It includes the owning addons and their
native `.gproj` dependency closure, including resource references in project
configuration. Every selected mod has reasons and every
resource edge records its origin.

## Current coverage and limits

**Real GC missions are not ready to launch through this prototype.** The Arland
experiment was rejected, correctly, because base-game resources are packed and
GC Lobby has runtime scripts. No server was restarted or advertised during that
experiment. Successful automated launcher tests use a mocked executable; they
are not evidence of game startup or multiplayer compatibility.

- Source `.meta` files establish resource GUID ownership. GUIDs are preserved
  across moves; stale path hints are reported as warnings. Ambiguous definitions
  are blocked rather than assigning an arbitrary override winner.
- All `.layer` files under each visited world's `<world>_Layers` directory are
  traversed, including layers of a referenced parent world. All serialized
  variants are followed, not just whichever variant spawned in one test.
- Runtime script presence, custom script modules, packed addons, missing
  references, path-only references, and unsupported/binary resources make the
  report **incomplete**. There is no force-launch switch. Native implicit
  resource relationships, script defaults, class ownership and dynamic strings
  still need an engine-backed analysis/validation stage.
- `static-complete` means the supported saved-text traversal completed. It is
  **not** a guarantee that arbitrary scripted behavior or an engine-specific
  implicit reference has been discovered. The config/launch commands are only
  for controlled prototype fixtures with known coverage, not general missions.
- The scan is conservative, not a mathematical minimum: authored variants and
  native addon dependencies can include content unused during a particular run.
- Existing generated catalogue metadata is not dependency authority and is
  excluded from traversal. Existing author-declared `m_aRequiredAddonIds` adds
  requirements; it cannot subtract discovered or native dependencies.
- `.gproj` is dependency authority. Installed `ServerData.json` contributes the
  installed version only. Local evidence showed empty `revision.dependencies`
  even when the same addon's `.gproj` required other mods.
- The sidecar currently includes local source paths and SHA-256 checks. It is an
  authoring-machine experiment, not yet a portable published manifest. A server
  deployment needs a versioned build artifact with equivalent integrity checks
  against the published packages. It must not depend on the author's disk paths.

## Commands

System mods are an explicit baseline, independent of placed content. Repeat
`--core-mod GUID` on `scan` for each selected core system, and supply its project
with `--project` like other addons. For example, Adult Mortars is
`6318DCB19B389CC8` and GC Suppression is `684CE8AA3B1D6573`. The sidecar records
`coreAddonIds` and a `GC core system policy` reason; their native dependencies
are included even when no mission resource mentions them. Core selection does
not bypass missing-resource, script-coverage or stale-source checks.

The launch list is **explicit core systems + discovered mission content + the
native dependency closure of both**. See the [core-mod audit](core-mod-audit.md)
for the current collection's classification. Classification is an audit, not
an automatically enabled dependency list. `scan` has no implicit core defaults;
operators must pass the intended baseline explicitly in this prototype.

Run in PowerShell from this directory. Supply each relevant source project
explicitly, including terrain/equipment projects; duplicate addon identities
are rejected. Use a new output filename for each experiment. Files are never
silently replaced.

```powershell
python .\mission_launch.py scan `
  --project 'C:\Mods\Mission\addon.gproj' `
  --project 'C:\Mods\Terrain\addon.gproj' `
  --project 'C:\Mods\Equipment\addon.gproj' `
  --mission 'C:\Mods\Mission\Missions\Operation.conf' `
  --output 'C:\Mods\Mission\Missions\Operation.conf.launch.json'
```

The `.conf.launch.json` sidecar belongs beside its mission header and should
travel with the mission's source. It records scenario/world identity, candidate
mods and versions, resource edges, content hashes, file-set snapshots, warnings
and unresolved checks. Exit 0 means `static-complete`; 2 means the report was
written but is incomplete; 1 means an input/output error. The original header,
world, prefabs and project dependencies are never changed.

For a controlled, statically complete fixture with installed version metadata:

```powershell
python .\mission_launch.py config `
  --metadata 'C:\Mods\Mission\Missions\Operation.conf.launch.json' `
  --template 'C:\Server\base.json' --output 'C:\Server\experiment.json'
```

The template's server settings are retained. `game.scenarioId` and `game.mods`
are replaced, not appended; every selected mod is required and follows the latest Workshop release.
Incomplete scans, changed files, changed metadata sets, newly
added scripts and newly added/deleted world layers block config creation.
New packed archives also invalidate the saved scan.
Keep the template/output private if they contain server passwords.

The `launch` command takes those same arguments plus `--executable` and
`--profile`. It generates the config and starts that executable with separate
arguments, without a shell, using a **new** isolated profile. It waits for exit;
Ctrl+C terminates only its own child. Use a private server template and unused
ports for an experiment. The process is hidden on Windows and output goes to
`<profile>/launcher.log`; inspect the engine's own profile logs for actual
scenario readiness. Process creation alone is not success. This command does
not stop/restart an existing server, poll the website queue, or alter voting.

## GC Workshop

The standalone metadata-only collection is at
[gc-reforger-workshop](https://github.com/burn0ut7/gc-reforger-workshop) on `dev`, named **GC Workshop**. It retains
the prototype GUID `6B8E05204D634FA9`, uses GC Dev dependencies and is unpublished.
It is not a GC Lobby dependency. The scanner rejects both the old
GlobalConflictsWorkbench and new GlobalConflictsWorkshop identities as server
requirements, because a full authoring collection is not a minimal mission list.

The 2026-11-16 ownership migration moved equipment changes to Units and mission
content to Missions, leaving system integrations in Core. Core now selects ACE All in One Dev and
CSI instead of individual ACE entries. See
`../../development/dependency-migration` for preserved file hashes and validation,
and the collection README for native download/update behavior and release limits.

The experimental `collection` command can still generate a snapshot into a new
file from explicitly supplied projects; it does not modify the checked-in collection
or automatically choose which optional addons GC wants.

## Tests and experiment results

```powershell
python -m unittest -v test_mission_launch
```

Tests cover terrain and implicit layers, nested inventory/weapon/attachment
chains, inherited prefabs and random alternatives, unrelated addon exclusion,
transitive native requirements despite empty ServerData dependencies, cycles,
missing terrain/attachments, opaque and unqualified resources, overrides,
collection rejection, stale files/new layers/new scripts, template preservation,
and launcher argument/profile isolation.

On 2026-11-15, scanning GC Lobby's saved Arland scenario resolved 13 local
resources and produced 15 blocking checks: 13 references into packed base-game
data, one unsupported string-table format and one runtime-script coverage check.
Its candidate addon list contained
GC Lobby alone, but was **not certified complete**. No launch config was made.
The earlier generated Workbench collection contained 101 direct addon requirements (including the base game),
including the four GC Dev projects. The obsolete Server Admin Tools, Scenario
Reload Menu, Bacon Loadout Editor and Everything Arsenal dependencies have been
removed from Core Dev and the collection. Units/Missions declarations were unchanged at that time.
That historical GC Missions Dev native dependency closure contained 136 non-vanilla
addons, with all declarations found in local source/installed projects. That
confirms why launcher selection alone cannot yet shrink the current package.

Native research used the installed 1.9.0.37 Workbench declarations:
`ResourceDatabase.c`, `GameProject.c`, `BaseContainerTools.c`, and
`WorkbenchGameCommon/ResourceInfo.c`. Public ResourceDatabase search enumerates
resources; it does not expose a complete dependency-graph call. Container
introspection is a promising next experiment for packed prefabs, but worlds,
implicit resources, global script hooks and dynamic spawns must also be covered
before enabling unattended mission launches.
