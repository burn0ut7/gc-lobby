# GC Lobby

Lobby and role selection, briefing, match and after-action reporting for Arma Reforger.
Requires Arma Reforger. GC Lobby's mission framework is independent of TilW Mission Framework.

TilW is a research reference, not a runtime dependency or behavior specification.
GC Lobby uses its own mission logic and the base game's APIs; reference designs
must be evaluated against GC Lobby's requirements rather than reproduced by default.

Branding, editor categories and messages use **GC Lobby**. The Dev project
ID/mount is `GlobalConflictsLobbyDev`; its addon GUID remains `6A115D5DFF7ED870`.
Existing resource GUIDs, profile paths, database schema, `Lobby2` tool argument
keys and the `LOBBY2` compatibility define retain their existing contracts.

## Player-aware capture

With collection enabled, a dedicated server writes mission lifecycle history and the observed connected-player count. A new player count or phase produces a history snapshot. An empty mission skips periodic performance and statistics snapshots. Player statistics start with a connected player and retain cumulative counters across disconnects. The final departure and the actual mission end are saved.

Playback also requires gameplay and a connected player. A disconnect leaves the current segment open for two minutes. After that, the recorder seals it, records the pause in the session events and starts a fresh segment if a player returns. Automatic segments share the mission replay quota. Session time continues across the gap. The closing header carries `captureStopReason=server_empty` alongside the existing protocol value `stopReason=disabled`.

## Admin Tools layout

The log opens on **Admin actions**. Choose **Full admin audit** in the event
filter to review every recent admin record, including requests, denials, and
read-only activity. Selecting a row shows the original detail. The server
archive retains the full event stream.

New `type: "admin"` session events carry a boolean `adminVisible`. Visible
events also carry an `adminSummary` label. The existing `detail` stays in
`action | context | outcome` format. Earlier batches may use `0` or `1`
for `adminVisible` or omit both fields. When both fields are absent, use
the action, context and outcome rules in
[GC_AdminAuditPresentation.c](scripts/Game/Admin/GC_AdminAuditPresentation.c).
The manual mission launch response used to record only
`website-response-received`. New events record `website-launch-accepted`
after the website returns a matching accepted request ID.
Native admin role acquisition records `admin-login | source=… roles=… | applied`
once per login. New automatic grant bookkeeping uses `native-role-granted`
for `auto-admin` and `linked-auto-admin`. The public event is `admin-login`.
Game Master entry records `gm-enter | mode=EDIT | applied` after the editor opens.
Game Master context actions use `applied` for confirmed effects and provide a
readable `targetName` alongside the detailed context. `gm-move` is a confirmed
entity move and `gm-teleport` is the native self-teleport action.
The `admin-tools` and `session-log` events with `view opened` appear in both
in-game audit views. Discord delivery can skip these read-only events.

All pages in the Admin Tools menu share the title, Close button and divider in
`UI/layouts/Admin/Lobby_AdminTools.layout`. Use these normalized frame anchors
when adding a page or positioning controls at runtime.

| Element | Horizontal start | Vertical position |
| --- | --- | --- |
| Page title | 0.24 | 0.018 to 0.073 |
| Header divider | 0.24 | 0.082 |
| First control row or full-page panel | 0.24 | 0.10 |
| Filters or tabs | 0.24 | 0.10 to 0.15 |
| Fields below filters or tabs | 0.24 | 0.17 |

A full-width panel ends at 0.98 on the right. Pages with a second filter row
use the same 0.07 vertical step. Use field labels, selection values, action
buttons, confirmation details and result messages. Omit explanatory subtitles
and headings that repeat the controls beneath them.

## Workbench authorization

Gray grants standing permission to use Reforger MCP and Arma Reforger Workbench for project development and verification. Proceed without asking again to launch or restart Workbench, open projects and worlds, reload scripts, start or stop Play, authorize development scripts, interact with the UI, capture screenshots, and run multiplayer checks. Preserve unsaved authored work before switching worlds or restarting.

### Headless test cleanup

After each development or verification run, including one that fails or times
out, stop every `ArmaReforgerServer.exe` and other headless Reforger process
launched for that run. Track their process IDs and verify they have exited before
handing the machine back. If one is still running, use **Task Manager → Details**
to match the executable and PID, then select **End task** for that process.
Leave the interactive Workbench session open unless the task requires closing it.

## Addon contents

- `scripts/Game`, `scripts/GameCode`: gameplay and integrations with the game.
- `scripts/WorkbenchGame`: native mission-authoring menus and tools.
- `Configs`, `Prefabs`, `UI`, `Language`, `Sounds`: game resources; preserve GUIDs and metadata.
- `worlds/examples`: authoring examples, including the Arland scenario.
- `addon.gproj`: addon identity, dependencies and localization.

The [mission framework source guide](scripts/Game/MissionFramework/README.md)
maps events, conditions, actions, flags, areas, interactions and runtime execution.

`Prefabs/MP/Modes/GameMode_Lobby.et` is the single canonical game mode.
Save mission-specific settings and compositions as inherited prefabs under
`Prefabs/Templates` (or in the mission's own addon), rather than adding another
game mode. `GC_MissionSettings_US_USSR.et` supplies faction-specific parameters;
`GC_LobbyGameMode.et` supplies the supporting mission managers. Both
inherit the same game mode. Their resource GUIDs are preserved.

The game-mode entity exposes **GC Lobby Gameplay > Keep Weapon When Unconscious**
(`m_bKeepWeaponWhenUnconscious`), enabled by default. Set it on the mission's
game-mode instance before starting the world. It extends vanilla AI's weapon
stowing to non-AI characters while unconscious; live grenades or grenades being thrown still
drop. Disabling it preserves inherited handling. Other game modes are unaffected.
The separate Maeh-NoWeapDropUnCon addon is no longer required; loading it
independently can still impose its own behavior when this option is disabled.

Shared script hooks must preserve inherited behavior unless the active mode is
`GC_LobbyGameMode`. The formation source is a separate GC Lobby prefab, not an
override of the game's AI world. The bullet-base override adds only a telemetry
callback; recording requires the active GC Lobby session on the server.
Outside GC Lobby, the recovery observer only invalidates an existing GC Lobby
last-mission record so an intervening mission cannot restore an old map plan.

Open `addon.gproj` to work on the production addon. Create a mission in its own
addon, open a terrain or inherited mission, and use **Plugins > GC > Spawn GC Lobby Game Mode**.
Configure playable groups, briefing, mission events and a mission header before publishing.
Groups have an optional **GC Lobby > GC Description** field (`m_sGC_Description`)
for labels such as "Weapons team". Slotting cards show it below the callsign in
smaller text; blank descriptions are hidden. It does not replace the callsign.
Use **Plugins > GC > Open Wiki** to open the
[GC mission-making wiki](https://github.com/Global-Conflicts-ArmA/gc-reforger-missions/wiki)
in your default browser.

## Community settings

To save shared loadouts in your own addon, load its writable project in
Workbench and add `-gcLoadoutAddon MyCommunityUnits` to the Workbench launch
arguments. Use the exact project ID from its `addon.gproj`, without a dollar
sign or colon. Restart Workbench to switch. Without the option, shared
authoring uses `GlobalConflictsUnitsDev`. An unavailable override blocks
shared saves. **World** still uses the saved world's own addon.

This setting controls the shared library, new prefabs, associated gear and
dependency exports. It doesn't move existing files or change GC Tools.

For a compatible website, supply your own HTTPS base URL and private key
under `website` in the server settings below. Omit `website` to run offline.
Only include the paths you want to change. For example, these settings
send linked-admin requests to `https://community.example/lobby/members/{id}/admin`.

```json
{
  "website": {
    "url": "https://community.example/lobby/",
    "apiKey": "<replace-with-your-private-key-of-at-least-32-characters>",
    "timeoutSeconds": 15,
    "routes": {
      "admin": "members/{id}/admin",
      "query": "missions/search",
      "detail": "missions/{id}"
    }
  }
}
```

| Route key | Method | Default relative path | ID |
| --- | --- | --- | --- |
| query | POST | `api/v1/catalog/selection/query` | |
| detail | GET | `api/v1/catalog/selection/{id}` | Mission |
| launch | POST | `api/v1/catalog/selection/launch` | |
| snapshot | GET | `api/v1/catalog/selection/snapshot` | |
| voting | GET | `api/v1/catalog/voting` | |
| voteLaunch | POST | `api/v1/catalog/voting/launch` | |
| voteStatus | GET | `api/v1/catalog/voting/launch/{id}` | Voting round |
| admin | GET | `api/v1/players/steam/{id}/game-admin` | Steam account |
| briefing | GET | `api/game/launch/{id}/briefing` | Launch |

Paths are relative to the base URL. Use letters, digits, slash, dot,
underscore, tilde and hyphen. Keep exactly one `{id}` where shown. Leading
slashes, empty interior segments, traversal, query strings and full URLs
are invalid. Lobby adds pagination parameters. The request timeout defaults
to 15 seconds and accepts 1–120 seconds. These settings cover game-server
requests only. Bearer authentication, JSON schemas, retry policies and the
external launch worker's own API remain unchanged.

## Server settings

Save the GC Lobby settings in the active Reforger profile at
`<launcher profile directory>/profile/GCLobby.json`. The default location is
`C:\Users\Administrator\Documents\My Games\ArmaReforger\profile\GCLobby.json`.

```json
{
  "admins": {
    "00000000-0000-0000-0000-000000000001": "Gray"
  },
  "website": {
    "url": "https://new.globalconflicts.net/",
    "apiKey": "<private game-control key>"
  }
}
```

The launcher uses `admins` in place of the base server's admin list. An empty
`admins` object clears the list. Omitting it uses the base server config.
The generated Reforger config receives only the native admin UID array.

The dedicated game server reads `website` for voting, mission requests, and
linked admin checks. Set the same key as `GameControl__ApiKey` in the website's
private deployment settings. The website grants eligibility through its configured
Discord role. Omit the section to disable the connection. Restrict
`GCLobby.json` to the account running the server and launcher. The website
keeps its matching key in private deployment settings. Restart after editing.

At world startup the authority loads one mission catalog from
`api/v1/catalog/selection/snapshot`. It downloads one page at a time, pins
the revision after the first page and makes the catalog available only after
the final page validates. Admin searches, detail views and the postgame
ballot then use that world's data. Refresh repeats the local search. New
website edits appear on the next world load. Launches, launch status and
admin eligibility still use live checks.

The server retries transient failures twice across the download and starts
over if the revision expires. An older website, invalid page or exceeded
limit (90 seconds, 512 pages or 32 MiB) falls back to the original endpoints. Legacy
admin reads are limited to four per second across the server. The server
log reports the mission and ballot counts or the failed offset and reason.

The authenticated Steam `game-admin` lookup also supplies lobby name colors.
The website sets `newGuy` for unlinked players and players without Discord
Member. When true, the lobby uses `newGuyColor` (24-bit RGB) or gold
(`#B29900`) if the color is missing or invalid. The New Guy role supplies
only the color. A false or unknown result and non-Steam connections keep
their normal name colors. Only `allowed` controls linked admin eligibility.

To migrate, copy the `admins` object from `GC_ServerAdmins.json` and put the
contents of `Lobby2Voting.json` under `website`. Both legacy files are used
only while `GCLobby.json` is absent. Switch once the running addon and launcher
support the new file.

### Automatic admin login

With `Start-GCMission.bat`, you can label Arma identity UIDs in the base server
config. For example, inside `game`:

```json
"admins": {
  "00000000-0000-0000-0000-000000000001": "Gray"
}
```

Replace the example UID with the player's Arma identity UID. Names are labels
for the operator. The launcher writes only the UIDs to the generated server config.

When starting the server executable directly, add player identity UIDs to the native `game.admins` array in the main server
configuration (merge this fragment into its `game` object):

```json
"admins": ["00000000-0000-0000-0000-000000000001"]
```

Replace the example with real UIDs and restart the server after config changes.
GC Lobby checks the engine's `BackendApi.IsListedServerAdmin` after a successful
player identity audit and grants the native administrator role. The engine owns
list parsing and membership; its limit of 20 unique IDs applies. See
[Bohemia's server config documentation](https://community.bistudio.com/wiki/Arma_Reforger:Server_Config#admins).

No separate file or Server Admin Tools dependency is needed. `Lobby2Admins.json`
is no longer read; move any entries into `game.admins`. Other game modes do not
run this bootstrap. Admin actions still require the current native admin role;
logging out is respected until the next join, with no periodic re-promotion.
Promotion outcomes use the admin audit log.

## External components

`external/workbench/Preview UI.js` opens the shared GC tool-window design preview.
Its sample dependency, update and submission forms do not perform operations.
The UI is bundled with the existing Windows runtime; no separate installation is needed.

**Plugins > GC > GC Tools** combines **Submit mission**, **Update mods**, and
**Install external dependencies** in one window. **Open Wiki** remains separate.

For a source checkout, use **GC Tools > Install external dependencies**, or
open `external/workbench/Install.js` to view GC Tools. Lobby's `external` folder
contains the complete tool package and .NET runtime. Opening it does not require
GC Core, Units, Missions, Git, the dropdown DLL, or Reforger MCP. Each checkout
opens its own verified package; installed copies are not required for startup.
Do not start Workbench with `-noThrow`: it blocks protected script file/process
operations, including the GC Tools button. Remove that option and restart Workbench.
Save work and stop Play before installing the dropdown DLL.
Setup installs the dropdown DLL, profile Git helpers and Git for Windows.
Save and restart Workbench after installing; subsequent launches load it automatically.
Workbench NET API must be enabled in its saved preferences. Git installation needs internet access.
The archive includes its own .NET runtime; no developer tools are required.
Packed Workshop addons cannot launch these external Windows files.

`external/workbench/GCWorkbench.zip` is the packaged DLL and installer, with
a SHA-256 sidecar checked before extraction. Setup extracts to a unique Windows
temporary folder and installs under `%LOCALAPPDATA%/GCWorkbench`; it does not
overwrite a loaded DLL. To uninstall, extract the archive and run `Uninstall.bat`.
The package is generated from GC Lobby-owned sources in `external/source` using
`external/source/scripts/package-workbench-integration.ps1`. Reforger MCP is not
a build, install or runtime dependency.
Keep external Windows packages out of the published Workshop package.

Companion sources live in `external/development/lobby2` in this repository.
[Start-GCMission.bat](external/Start-GCMission.bat) starts a shared GC Missions
scenario with the server baseline and that world's addon requirements. See the
[launcher and authoring commands](external/source/mission-launcher/README.md)
for Race Day and the saved-resource dependency scan.
The separate GC Workshop collection lives under
[its own repository](https://github.com/burn0ut7/gc-reforger-workshop) on `dev`,
installed beside Lobby as `gc-reforger-workshop` by GC Tools. It has
its own addon identity and contains only dependency metadata.
The standalone Workbench DLL installer and tools live in `external/source`:

- `tools`: Windows Git updates, mission branches and submission. The installer
  places these in the active Workbench profile under `GCWorkbench/tools`.
  Git operations require source checkouts; they cannot update packed Workshop addons.
- `integrations/StatsIngest` and `integrations/Contracts`: separately deployed
  statistics/history service and shared data contracts. Follow the service README
  for PostgreSQL setup, migrations and profile access; the mod does not host it.
- `integrations/MapDrawing`: load **GC Lobby Map Drawing Plans** alongside GC Lobby
  and Till W's **Map Drawing** (`656AC01634459D8D`) for briefing map plan capture and recovery.
  Preview supports panning and zooming. On the briefing map, hold Left Shift, left-click
  at least two points, then release Shift to finish the line.
- `authoring`: detailed mission-authoring references.

Test projects, captures and historical development notes are not release inputs.
`resourceDatabase.rdb` is Workbench-generated local state, not authored content.
Publish through Workbench and inspect the produced package before release;
source-tree cleanup alone does not validate a Workshop package.

## Development content ownership

GC Tools targets `dev` for GC Core, GC Units and GC Missions. Missing Dev mods are selected by default on Update mods.
**Update** clones the selected repositories beside the GC Lobby checkout; existing
checkouts use the normal conflict-aware update flow. Incomplete existing folders
are preserved for review.

Use the local Dev addon checkouts (GlobalConflictsCoreDev, GlobalConflictsUnitsDev and
GlobalConflictsMissionsDev); release addons have different identities.

- GC Core Dev owns shared mod-pack functionality and changes.
- GC Units Dev is the default destination for shared loadouts. Load it in Workbench
  when authoring shared prefabs. For mission-local gear, select **World** under
  **Save to**. A saved local world such as `worlds/Patrol.ent` stores its gear
  under `worlds/Patrol/Loadouts/<branch>/<name>.et` in the same addon.
  GC Units loadouts follow `Prefabs/Characters/Factions/<side>/<faction>/<team>/<name>.et`.
  In the save dialog, Save to selects `side/faction` or World, Branch selects or creates the
  relative team folder (including existing nested folders), and Name selects the
  prefab filename. `(Root)` selects the faction folder itself. Folder categories
  preserve the source character's native faction affiliation.
  Character variants stay beside their parent. Customized weapons go into the
  team's `Weapons` subfolder, named `<loadout>_<gun>_<number>.et` (for example,
  `RU_Rifleman_M16A2_03.et`). Numbers start at `01`; existing matching versions
  are reused and changed versions get the next available number. Other customized
  gear goes into `Equipment`, using the same loadout/item/number convention. Existing `Prefabs/Loadouts` content remains
  accessible through `Loadouts/<faction>` and is not moved or assigned new GUIDs.
  The browser resolves one selected faction/team at a time; search narrows its
  loadouts while retaining inheritance context. Base templates and deprecated
  prefabs appear only when needed as ancestors or explicitly selected.
  New prefab GUIDs require stopping and restarting Workbench Play before loading
  them into the character. Saving retains current gear and never restarts Play.
- GC Missions Dev owns GC mission worlds, headers and mission-specific scripts
  and data. Save GC mission worlds there. Create Mission Data intentionally follows
  the selected world's owning addon, so other addons' worlds keep their own headers.

Core Dev owns system integrations and selects ACE through All in One Dev. Units Dev owns equipment
overrides and the shared gameplay baseline; Missions Dev owns mission/terrain data.
Units Dev depends on Core and Lobby Dev; Missions Dev depends on all three. The
GC Lobby framework stays separate. Its example worlds remain development examples,
not automatically moved into GC Missions. Submission updates contributors' forks
and requests approval into dev; it does not push directly to shared branches.
