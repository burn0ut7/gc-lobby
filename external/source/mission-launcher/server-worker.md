# Dedicated mission worker

`server_worker.py --settings <private-settings.json>` claims requests through the
website's server-scoped machine API. Python 3.12+, the game installation, the
selected addons and a trusted deployment registry are required. Workbench and
Reforger MCP are not runtime dependencies.

Settings fields:

| Field | Meaning |
| --- | --- |
| `apiUrl` | Website origin; HTTPS, except loopback development |
| `credentialEnvironment` | Name of the environment variable containing this server's Ingest key |
| `stateDirectory` | Private directory for the lock, durable claim, plans and separate launch profiles |
| `executable` | Dedicated server executable |
| `projects` | Explicit paths to installed `.gproj` files |
| `coreAddonIds` | Required baseline addon GUIDs, including GC Core |
| `deployments` | Mission-ID-keyed [deployment records](server-plan.md) |
| `mode` | `local` or `workshop` |
| `serverTemplate` | Standard server JSON settings; applied only in Workshop mode |
| `startupTimeoutSeconds` | Optional acknowledgement deadline, default 180 |
| `pollSeconds` | Optional queue interval, default 3 |
| `localBaseProject` | Optional base-game `.gproj` for a local development installation |
| `lobbyProfileConfig` | Path to the server's private `GCLobby.json` for event-bound launches using fresh profiles. The direct worker copies its website configuration into the private run profile. The `startMission` launcher uses its configured server profile. |

The worker writes a launch plan, starts a child without a shell, and waits for
`<launch profile>/profile/GCLaunchReceipt.json`. GC Lobby's own game mode writes
this only on the dedicated authority after initialization, when explicitly
started with a launch nonce. Verification requires the matching nonce, scenario
GUID, header world GUID, actual addon-qualified world path and exact non-vanilla
addon GUID set. No global game-mode hook or editor automation is installed.
This acknowledges mission initialization; it does not claim that all dynamic
gameplay resources or future player connections have been tested.

## Local development versus Workshop

The tested engine rejects `-config` combined with `-addons`. Local mode therefore
uses `-server <scenario.conf> -addonsDir <isolated directory> -addons <selected
IDs>`. This loads the scenario header, rather than launching its world directly.
It uses native local RPL port **2001**, with the engine's default listening
address. **JSON names, passwords, capacity, visibility and other server settings
are not applied in local mode.** Use an isolated development environment. A
non-default `bindPort` is rejected to avoid implying that it was applied.

Workshop mode uses `-config` with the requested scenario and unpinned
`game.mods`. The deployment-based worker reuses a Workshop download directory
under its state directory. Reforger checks for and applies updates at startup.

## Ownership and recovery

One OS file lock permits one worker per state directory. Persisted claim IDs
make retries return the same assignment. Planning happens before the existing
owned child is stopped, so invalid requests preserve the running server. Failed
new startups are stopped and reported failed. Result delivery retries retain
the outcome rather than launching again. The worker never kills a saved PID;
it uses only its live child-process handle.

Create `stop.txt` in the state directory for a controlled stop, then wait for the
worker to exit. Remove that file before restarting. Plans, logs and profiles are
retained for diagnosis and can contain private server configuration.

After a crash with state `starting` or `serving`, startup refuses automatic
relaunch. An operator must establish what happened to that worker's child,
stop/reconcile it as appropriate, and reconcile the corresponding website claim
before archiving the state. Running claims never expire automatically. Do not
delete state merely because an HTTP response or observation timed out. Automated
crash adoption is not implemented.

Tests: `python -m unittest -v test_server_worker test_server_plan
test_mission_launch`. Coverage includes stale deployments, exact addon closure,
receipt identity mismatches, child success/timeout cleanup, lost HTTP responses,
terminal claim retries and preserving an existing child on planning failure.

## Start-GCMission hosting on Windows

To run the same Start-GCMission launcher used by the standalone batch file, keep the editable launcher scripts together and add `startMission` to the worker's private JSON. The worker still needs `apiUrl`, `credentialEnvironment`, `stateDirectory` and `executable`. In this mode, legacy deployment records, projects and Core policy are unnecessary.

```json
{
  "startMission": {
    "config": "D:/Reforger/configs/server.json",
    "profileDirectory": "D:/Reforger/profile",
    "addonDownloadDirectory": "D:/Reforger/cache",
    "startupTimeoutSeconds": 600,
    "missions": {
      "<special mission catalogue UUID>": {
        "header": "D:/Missions/PropHunt/Missions/PropHunt_Arland.conf",
        "native": true,
        "requiredAddonIds": []
      }
    }
  }
}
```

GC Missions Dev scenarios resolve through the launcher's GitHub and Workshop flow. Other catalogue sources require an entry keyed by catalogue UUID. Register their repository in the website catalogue to obtain that UUID. A profile can specify a trusted header, alternate server JSON and supplemental required addon GUIDs. With `native: true`, supply a loose SCR_MissionHeader with its .meta, owning project and world .meta. Publish the corresponding owner on Workshop for remote hosting. For installed development sources, `startMission.local` enables the existing local mode and `addonDirectory` supplies candidate projects.

Manual and managed GC launches merge every entry in the server template’s `game.mods` with the selected mission header’s requirements. Reforger checks Workshop, downloads updates and missing addons, and mounts the selected addons and their dependencies. Edit the template to change the server-wide set for the next launch. Before the server changes, the worker validates the plan, scenario and supplied world. The normal GC path waits for the launcher's verified receipt. Native scenarios instead require a fresh engine log for the launch nonce, the selected world, a listening replication server and entry into the online game state.

For an existing server started by this version of Start-GCMission, use the same profile directory. The worker requests shutdown from that exact launcher. For a server supervised by Windows Services, set `startMission.dedicatedService` to its exact service name and grant the worker permission to stop it. The worker then owns replacement launches. Older standalone launchers require a one-time handoff. A stale ownership marker fails the request. Launch plans and logs stay in the worker's private state directory.


### GC Lobby website listener

On the interactive Windows game host, run `external/Listen-For-Website-Missions.bat` and leave it open. It reads `GC_MISSION_LAUNCH_KEY` or prompts privately for the key configured on the website. GC Lobby website jobs open a visible command prompt for `C:\ArmAServers\scripts\reforger\Start-GCMission.bat`, use the selected scenario and `C:\steamCMD\steamapps\common\Arma Reforger Server\configs\new-modpack.json`, and report launch milestones back to the website. During startup the same console shows launcher messages and live server output, including Workshop downloads. On failure it displays the error and stays open until a key is pressed. Each request keeps a launcher transcript in its private run directory. The engine writes its own console log under the server profile logs folder. A Windows service session has no interactive desktop for showing its console.
