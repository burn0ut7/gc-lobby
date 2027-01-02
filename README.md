# GC Lobby

Lobby and role selection, briefing, match and after-action reporting for Arma Reforger.
This build requires Arma Reforger and Voice Volume Slider Dev (`647C19ACB69E7915`).
Load only the Dev build. Omit the original Workshop Slider and the legacy
bridge. Lobby controls room permissions, push-to-talk, spectator bodies and
cameras. Slider supplies the spectator radio and voice routing.

GC Lobby's mission framework is independent of TilW Mission Framework.

TilW is a research reference, not a runtime dependency or behavior specification.
GC Lobby uses its own mission logic and the base game's APIs; reference designs
must be evaluated against GC Lobby's requirements rather than reproduced by default.

Branding, editor categories and messages use **GC Lobby**. The Dev project
ID/mount is `GlobalConflictsLobbyDev`; its addon GUID remains `6A115D5DFF7ED870`.
Existing resource GUIDs, profile paths, database schema, `Lobby2` tool argument
keys and the `LOBBY2` compatibility define retain their existing contracts.

## Playing with a controller

GC Lobby uses Reforger's menu actions. With the default Xbox layout, use the
D-pad or left stick to move, **A** to select and **B** to go back. Follow the
in-game prompts if you have changed your bindings.

- **First visit** — Select **Start tutorial** or press Back to skip. Starting
  during Preview leaves you waiting for the lobby to open. For help, press
  **LB + Y** to open Admin chat, then **Y** to type. On a keyboard, press
  `/` to start typing. You can still chat or skip while you wait.
- **Roles** — Select a faction, move to a role to preview its kit, then tap
  **A** to request it. Moving focus alone never claims a slot.
- **Right-click actions** — Hold **A** for three quarters of a second on a
  role, squad, faction, voice channel or player to see available actions.
  Tap **A** to choose one or **B** to go back to the same row.
- **Lotteries** — Tap **A** on an eligible **Lottery open** role. Choose
  **Enter lottery** to join. The same menu offers **Leave lottery** after
  entry. Backing out leaves your entry and current role unchanged.
- **Briefing** — Select a section and use the right stick to scroll. Use
  **Hide briefing** to control the map and **Show briefing** to return.
- **Voice** — Select a channel name with **A** to join it. Hold **LB** to
  talk. When faction radio is available, **LB + B** cycles between Channel
  and Faction using Reforger's radio controls. This changes who hears you
  without moving you to another room. Opening chat interrupts transmission.
- **Spectating** — The edge prompts open the player list and options. Back
  closes the open drawer or map and returns control to the camera.
- **Debrief** — Select a faction for objective results, starting losses and
  projectiles. **Players** opens the roster and each player's stats and
  activity. **Your stats** opens your own report directly. **Shame** lists
  team kills, friendly damage and unattended bleed-outs between players.
- **Voting** — Open **Mission vote** in the report header. Its countdown runs
  while you read. Select a mission to vote or **Details** to read about it.
  **Debrief** returns to the report.

## Objectives and the after-action report

Missions can include a faction-specific **Objectives** page in the briefing.
During the match, use Reforger's task list (hold **J** on default keyboard
bindings) to follow progress. Some tasks appear only when an event reveals them.

The report opens when the match ends. The clock at the top right shows time
from game start to debrief, beside the starting player count. Select a side
to see its objectives and projectile types beside combat and field support
figures. The report and ballot mute background effects while keeping voice
chat available. **Mission review** is separate from the next-mission vote.

See [authoring objectives and results](scripts/Game/MissionFramework/README.md#objectives-and-results)
and [what the report counts](external/source/docs/debrief.md).

## Voice Slider Babel

Babel defaults to off. To opt in, set `"Babel": true` in the host's
`$profile:VoiceSliderServer.json` and restart the mission. Use **Voice Slider - Babel**
on each faction in the Faction Manager. Leave the character's
`GRAY_BabelComponent` language list empty to inherit the faction.

For a translator, check **Add to faction languages** and enter only the extra
languages on the character prefab. Leave it unchecked to replace the faction
list with a complete list. The first language is spoken by default. Hold T
and tap Left Shift to cycle. All known languages are understood at once.

Only match participants outside spectator mode use Babel. Lobby, briefing,
spectator listening and speaking, and debrief stay clear. Characters in play
inherit the Voice Slider audio graph. The older GC Babel prototype uses a
separate graph and its language fields do not configure Voice Slider.

### Spectator voice

The GC spectator body gives new radio voice streams 210 ms to queue before
playback. This includes listened-in radios. The extra time helps absorb uneven
delivery and adds a short delay to the first syllable. A monitored call plays
only through the selected receiver. Its proximity copy can no longer bypass
the radio filter, ear selection or mute. Nearby speakers heard on direct and
players in the field keep their usual routing and timing.

Slider owns the audio graph. The engine reads the start delay from a fixed
sound resource, so the spectator prefab uses a generated variant. After a
Slider audio update, run `python external/source/spectator_audio.py` to check
it and add `--write` to regenerate. Use `--slider PATH` if the Dev checkout
is outside the sibling `Voice-Volume-Slider` directory.

## AI drivers

AI driving is off by default. Each supported ground vehicle or helicopter has
its own setting and one AI driver life.

- **Workbench** — Add `GC_AIDriverComponent` under **GC Lobby → Mission** to the
  vehicle root and save the mission. Adding it to a prefab enables every instance
  of that prefab.
- **Game Master** — Log in as an admin, right-click the vehicle, open **Edit
  Properties → Lobby**, change **AI Driver** and confirm. This overrides the
  authored setting for that vehicle until the session ends. Disabling it releases
  control and removes a healthy AI immediately. Land or park first.

During the match, enter a non-driver seat with the pilot or driver seat empty.
Press **F8** to seat the AI and take control. Press **F8** again to release it.
The same actions are available in Pause as **Control AI driver** and
**Release AI driver** when the seat and vehicle support them.
In ground turrets, WASD drives and Q/E turn the turret left/right instead of
shifting gears. Arrow keys also rotate the turret where supported. The mouse
aims. In helicopters, Shift/Ctrl control collective, W/S pitch,
A/D roll and Q/E yaw. If the AI dies or loses consciousness, control ends.
Removing the casualty or toggling the setting cannot restore that vehicle's AI life.

## Website events

Launch an event from the website to load its saved lineup, orders and map
automatically. In **Pause → Admin Tools → Reservations**, use **Load event**
to refresh the loaded event or find the current one for this mission. Paste an
event URL or ID to choose it explicitly. A failed refresh keeps the prior plan.

A clock and muted name mark a reserved player who hasn't arrived. The server
checks the linked Steam account before placing them in the role and bringing
them to the current phase. The player receives only their faction's event
orders and drawings. Slots without a verified account link stay available.
Use the slot's admin menu to reserve an open role or clear a pending claim.
**Unload event** removes pending event claims and restores the mission
briefing and map. Occupied roles and independent admin reservations remain.

## Mission feedback and platforms

Choose **Mission review** on the debrief screen, select a thumb and confirm.
The website, Discord and game share one review per linked account and mission.
Choose **Post anonymously** in the game or on the website to hide your name
from readers and moderators. Comments are public and limited to 300 characters.
**Edit review** changes the thumb, comment or attribution. **Delete review**
permanently removes the vote and comment without opening another review slot.
Logged-in game admins with website admin access can use **Moderate reviews**
to remove a review without seeing the author's account or editing the text.
If either account is missing, choose **Open in browser**
to link Steam and Discord in [Connected accounts](https://new.globalconflicts.net/account.html#connections).
Return to the report and choose **Check again**.

Player statistics use Reforger's server-reported platform when available.
Steam identifies PC players. Xbox and PlayStation are recorded separately.
An unknown platform stays unspecified. No console account identifier or PC
operating system is collected by this metric.

## Join in progress

Set **Join in progress** on the GC Lobby game mode. **Manual** is the default.
Only players who connect during the match can receive JIP. By default, JIP
opens two minutes into the match. Taking a role during those first two
minutes counts as initial deployment and ends eligibility for that connection.
An earlier mission opening time shortens this initial deployment period.
Zero opens immediately for late arrivals.
A later opening time delays offers for players joining after two minutes.

Every eligible player sees **Join squad** with the bound key and a 60-second
countdown. Use **Pause → Join squad** on a controller or double-tap **J**
by default on a keyboard (rebind under **Global Conflicts**).
**Automatic** tries once as soon as eligible. **Off** disables teleporting
without blocking joins. The mission's faction list and cutoff still apply.

Manual and automatic JIP send only the offer number to the server. The
joining client can request JIP even when no squadmates are in replication
range. The server checks the squad leader first, then the other members in squad order.
It skips anyone within 30 meters, dead or unconscious, and anyone without
a safe landing spot or an accessible vehicle seat. A failed attempt gives
the player a reason and a fresh 60 seconds to retry manually. A move whose
outcome cannot be verified is closed to prevent duplicate teleports.

On foot, the server sends a landing position and stance. For vehicle JIP,
the server reserves a seat and requests streaming for the vehicle and seat
owner. The client waits up to eight seconds to resolve the seat on that
vehicle. The server then rechecks the squadmate, vehicle and reservation
before authorizing entry. The owning client performs the move in both
cases, and the server verifies arrival.

The server limits JIP to the first role and original character on each late
connection. Releasing a role, switching roles or respawning cancels any
unused offer, even before the window opens. Returning to the same role
does not restore it. A new connection starts a new eligibility check.
Session logs record JIP under slot events with the slot ID, mode and outcome.

## Mission headers

For Codex, Claude and other agents, follow the [GC Missions export workflow](external/skills/gc-missions/references/verification.md#save-and-register)
as the last authoring step before a mission PR. The helper lists valid choices, previews the
request and stages **GC → Create Mission Data** for Workbench. Submission uses the saved result.

## Mission images

Use a **1920 × 1080 (16:9)** landscape image. In World Editor, open **GC → Create Mission Data**
and select the imported `.edds` under **Mission Image**. This sets both the loading screen and
the voting preview. For an existing header, edit `m_sPreviewImage` in Resource Manager to
change only the voting image.

Voting cards stay **16:9** on every display. The full 1920 × 1080 image fills the card.
Other image shapes are center-cropped to fill it without stretching or adding black bars.
Keep the main subject in the central **1152 × 360** pixels to leave room above for the mission
name and votes and below for tags and play history. Avoid baking labels into the image.

Open [Voting image preview](external/source/docs/voting-preview.html) locally in a browser.
Choose your PNG, JPEG or WebP before importing it into Workbench. Check the sample labels
and turn off **Guides** to see just the card. The file stays on your computer.

## Player-aware capture

With collection enabled, a dedicated server writes mission lifecycle history and the observed connected-player count. A new player count or phase produces a history snapshot. An empty mission skips periodic performance and statistics snapshots. Player statistics start with a connected player and retain cumulative counters across disconnects. The final departure and the actual mission end are saved.

Playback also requires gameplay and a connected player. A disconnect leaves the current segment open for two minutes. After that, the recorder seals it, records the pause in the session events and starts a fresh segment if a player returns. Automatic segments share the mission replay quota. Session time continues across the gap. The closing header carries `captureStopReason=server_empty` alongside the existing protocol value `stopReason=disabled`.

Detailed collection stops on the first server tick at or after three hours of wall time in GAME. Lobby and briefing time do not count. Empty periods count, and reconnects and recorder toggles do not reset the deadline or the default 2 GiB replay budget. The budget applies to replay batches only and is checked after publication.

At the deadline the server seals active playback with `captureStopReason=duration_limit`, records a session event and freezes partial stats. Performance sampling and periodic snapshots stop. Combat remains visible live without adding new combat events to disk. Admin audit, player count changes, actual mission results and the final debrief remain available. History records the detail window separately from mission duration. The website worker owns replay retention.

### Statistics after replay expiry

Leave **Collect GC Lobby statistics, session history and playback** enabled to retain player and match records. The separate **Record playback telemetry** checkbox controls reconstruction. Turning off playback or reaching its byte quota leaves statistics, session events and mission history active within the detail window. The website worker's 60-day replay policy covers recordings only. No Lobby cleanup or replay download endpoint is involved.

The durable inputs for a future player profile are the latest schema 3 statistics snapshot per server and mission, the mission history and the ordered session events. Keep the assignment intervals, roles and ammunition details. Match events by server, mission and sequence. Session time and statistics time have different origins when collection starts before a player joins. Never sum cumulative revisions or count a death from both streams. Keep the existing completeness flags, event drops and capture windows visible.

Each player assignment has a sparse `service` object. Version 3 extends versions 1 and 2. An omitted counter is zero only if that version measured it. Missing service data and fields introduced after the recorded version mean unknown. The current website preserves the assignment JSON separately from the counters it displays.

| Fields | Meaning during GAME |
| --- | --- |
| `aliveSeconds`, `unconsciousSeconds`, `incapacitations`, `recoveries` | Connected, controlled playing bodies only. Alive includes unconscious time. Binding a body or joining mid-episode does not count as a transition. |
| `endState` | Observed state of a controlled playing body at match end. Values are `conscious`, `unconscious` or `dead`. Absent for unobserved outcomes, including spectators. Require a complete final record before inferring survival. |
| **Combat** · `matchShots`, `matchDeaths` | Version 2 counts projectile shots by controlled playing bodies and recorded player deaths during the match. Legacy session totals can include other phases. |
| **Combat** · `enemyPlayerKills`, `enemyAIKills`, `friendlyAIKills`, `deathsToFriendlyPlayers` | Classified credits only. Legacy `kills` includes player team kills and `aiKills` includes friendly AI. Unknown relationships never award an enemy kill. |
| **Combat** · `friendlyPlayerKills`, `deathsToEnemyPlayers`, `deathsToEnemyAI`, `deathsToFriendlyAI` | Added in version 2. Unclassified deaths, suicides and environmental deaths can leave a gap between the breakdown and total deaths. |
| **Combat and explosives** · `fragThrows`, `smokeThrows`, `otherThrows`, `grenadeLauncherShots`, `rocketLauncherShots` | Unknown throws stay in other. Version 2 also checks the active underbarrel muzzle. Launcher shots are already included in `matchShots`. Throws are separate. |
| **Combat and explosives** · `minesPlaced`, `chargesPlaced` | Version 2 counts completed stock placements, including attached charges. These counts say nothing about detonation or damage. |
| `selfBandages`, `selfTourniquets`, `selfSaline`, `selfMorphine` and the corresponding `friendly` fields | Completed stock treatments on self or friendly players. `unconsciousTreatments` counts included friendly treatments with the patient unconscious at completion. Multiple actions can involve one patient. No recovery is attributed to a medic. |
| `patients`, `patientsIncomplete` | Version 2 records up to 64 friendly recipients per assignment with identity, treatments and unconscious treatments. Count distinct identities across assignments. A missing ID or a full list flags a lower bound. Treatment totals keep increasing. Keep recipient IDs out of public displays. |
| `driverSeconds`, `pilotSeconds`, `gunnerSeconds`, `passengerSeconds`, `passengerMetres` | Estimates across matching consecutive vehicle and seat category samples. Pilot time includes ground time. Cargo passengers exclude gunners. |
| `transportedPlayerMetres` | Driver or pilot credit per moving cargo passenger with the same primary pilot at both observations. Divide by 1,000 for passenger-kilometres. |
| `vehiclesRepaired`, `vehiclesRefueled`, `casualtiesLoaded`, `supportIncomplete` | Version 2 credits the first successful stock station action per helper, task and target body or vehicle in a match. Repair includes fire suppression. A load means another controlled player was moved into a patient seat. Deduplication spans role changes and reconnects. Above 128 distinct targets per helper, new targets set the incomplete flag. |

Positive kinetic session damage events can include `hitRegion` (head, upperTorso, lowerTorso, leftArm, rightArm, leftLeg or rightLeg). A damage callback is not a unique shot. A death's `damageEventSequence` can identify an earlier wound, especially for delayed attribution. Do not treat every linked head wound as an instantaneous headshot kill.

Session schema 1 retains each shot and throw with its sequence, time, shooter, weapon, magazine and projectile. Fire events omit unused optional impact and death fields. The server queues up to 8,192 events in ordered batches of at most 256. It can group shots, throws and damage for three seconds. A full batch, an admin or other prompt event, or the end of the match interrupts this wait. Live spectator and admin feeds update independently. A storage failure retries the same frozen revision. Consumers must wait for the `.ready` marker after verification. The final revision drains synchronously during shutdown.

Normal player checkpoints run every 30 seconds while populated. The server encodes, writes, reopens and verifies each checkpoint across separate frames. An abrupt process stop can lose buffered events and skip closing callbacks. Check each stream's final or closed flag independently.

Replay still targets 5 Hz with a cooperative 2 ms budget per tick. A batch becomes due at 768 records, 112 KiB of record data or five seconds. The hard limits are 1,024 records and 128 KiB before the header and framing. A full buffer can roll over while the previous file is being verified. These limits do not change the replay format or its retention policy.

The recorder interleaves new characters with due updates. AI visual loadouts share a separate turn in the same budget so motion, equipment and seats can advance during a wave. Player loadouts are checked on the first sample. Role labels and callsigns are reused only while writing the initial roster. If a recording or AI life ends before a queued first appearance, the server increments `skippedAppearances`. Check this and `observationGaps` alongside the record drop count. Characters still awaiting discovery may have no records.

### Combat records in service version 3

Use the latest cumulative snapshot and keep the service version on each assignment. These counters run during GAME even when playback is disabled. New fields on older missions are unknown. Sum ordinary counters across assignments, take the **maximum** for distances and streaks, and use **any** for first-kill and incomplete flags.

| Fields | Meaning |
| --- | --- |
| `longestPlayerKillMetres`, `longestAIKillMetres` | Greatest attacker-to-victim distance at a linked enemy impact. A delayed death uses the credited wound. The attacker may have moved since firing. Explosives count here. |
| `longestPlayerShotMetres`, `longestAIShotMetres` and corresponding `longestPlayerShotWeapon`, `longestAIShotWeapon` | Straight-line distance from the observed projectile at firing to a valid kinetic impact near the target. Requires the same projectile in the existing 4,096-entry weapon history. Keep the weapon from the winning assignment. Omitted when no shot was measured. |
| `longRangeKills`, `closeQuartersKills` | Enemy kills above 300 m or below 10 m by impact separation. |
| `firstKill`, `firstPlayerKill`, `longestKillStreak` | First player to kill an enemy of either kind, first to kill an enemy player, and most enemy kills credited during one life. Role changes preserve the streak. Death and a new body reset it. |
| `headshotKills`, `explosiveKills`, `meleeKills` | A headshot requires a matching kinetic head hit, a destroyed head zone and direct death in the same simulation frame. Delayed death never counts as a headshot. Blast and fragmentation damage count toward explosive kills. |
| `weaponKills`, `weaponKillsIncomplete` | Per known weapon prefab, separate `players` and `ai` enemy kills. Up to 32 weapons per assignment. Unknown weapon sources are omitted. |
| `damageDealt`, `damageReceived`, `friendlyDamageDealt`, `friendlyDamageReceived` | Positive character damage reported by the engine, including overkill and multiple hit zones. Friendly values are subsets. Self damage counts only as received. Excludes healing, regeneration, bleeding ticks, forced TRUE damage and callbacks after a recorded death. These units can exceed actual health lost. |
| `enemyIncapacitations`, `enemyAIIncapacitations` | Enemy player and AI transitions from conscious to unconscious paired with an enemy hit in the same frame. Recovery and treatment remain separate. |
| `killAssists`, `aiKillAssists`, `vehicleAssists` | Other players who contributed positive enemy damage in the 60 seconds before a player destroyed that enemy. One credit per contributor and target life, assigned to the most recent contributing assignment. The killer is excluded. Tracks at most eight recent contributors per target and 1,024 active engagements. Overflow of live credits marks the mission incomplete. |
| `vehicleKills`, `friendlyVehiclesDestroyed` | Player-attributed destruction of enemy and friendly vehicles. Uses current vehicle faction with native default as fallback. Unknown and neutral affiliations receive neither credit. |
| `sprintMetres`, `adsSeconds` | Distance between consecutive on-foot sprint samples within movement speed limits. Aiming time follows native ADS changes reconciled by the existing one-second sample. Both are estimates. |

Damage links can be absent, particularly for disconnected attackers and indirect effects. Treat distance, weapon and cause breakdowns as evidence-backed subsets of the overall kill count. Use the ordered session events for individual encounters. Never add the shot records to the kill totals.

## Admin Tools across game modes

Load GC Lobby on the server and clients, then open **Pause → Admin Tools**.
Players without a native admin role see the password dialog. After signing in,
open **Admin Tools** again. Native Game Master controls keep the permissions
of the running mode. Game Master access alone does not authorize GC admin actions.

In other modes the menu opens on **Kick / Ban**. It also offers healing,
teleportation, control freeze, player messages, logs and server performance.
Persistent bans and unbans use Reforger's dedicated server ban service.
**Kick / Ban** includes server bans for offline players. Select a name from
the dropdown or click a row to see UTC times. Choose **Unban player** or
use the row's context menu to remove a ban. The reason is an admin record.
Reforger shows a predefined message on disconnect. Full administrators and
admins with an active GC website grant can issue and remove bans. A vote
alone allows kicks and viewing bans, but cannot authorize bans or removals.

The server saves observed Steam IDs by Arma UID in `$profile:GCAdminSteam`.
Keep this directory private and retain it across restarts. For older bans,
configured servers can recover missing IDs from verified website history
through the `moderationSteam` route. Only authenticated admins receive the
lookup results. Discord ban posts show the Arma UID and omit the Steam ID.

Lobby-specific pages and targets, including setup timers, markers, reservations,
gear and slot-based faction lists, appear only in GC Lobby.

The admin session follows the active `SCR_BaseGameMode` and uses the owning
`SCR_PlayerController` for private requests and replies. The pause entry uses
the standard `PauseMenuUI` events. Modes that replace these interfaces need
equivalent integration. Controllers derived from `DefaultPlayerController.et`
inherit the native chat component with its stock multiplayer component ID.
When the world has no chat entity, a command-only channel supports native
sign-in and refuses ordinary messages.

Outside Lobby the server keeps recent admin activity, connections and deaths
in memory for this session. Loading the addon does not enable Lobby gameplay,
session uploads or replay capture in another mode.

## Admin Tools layout

The log opens on **Admin actions**. Choose **Full admin audit** in the event
filter to review every recent admin record, including requests, denials, and
read-only activity. Selecting a row shows the original detail. The server
archive retains the full event stream when Lobby collection is enabled.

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
Each briefing page accepts an optional **Icon** texture (`.edds`) or image set
(`.imageset`). For an image set, enter the symbol's **Icon Name**. To use a
symbol from the default set, leave **Icon** blank and enter a name such as
`settings`. Leave both fields blank to keep the standard icon.

Groups have an optional **GC Lobby > GC Description** field (`m_sGC_Description`)
for labels such as "Weapons team". Slotting cards show it below the callsign in
smaller text; blank descriptions are hidden. It does not replace the callsign.

For squad vehicles, select a playable group in World Editor and add one vehicle
`.et` per entry under **GC Lobby > GC Vehicle Previews** (`m_aGC_VehiclePreviews`).
Pick the prefab directly. You don't need to place or name a vehicle for the
preview. Repeating the same prefab adds to its count. An empty list falls back
to the group's existing **Group Vehicles** assignments, if any.

Hover or focus a vehicle icon beside the player count to see the model and
its name. Moving away restores the previous loadout view. These previews
don't spawn vehicles in the mission, reserve seats or restrict access.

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
| adminChanges | POST | `api/v1/players/game-admin/changes` | |
| firstVisit | POST | `api/v1/players/{id}/first-visit` | Reforger identity UUID |
| briefing | GET | `api/game/launch/{id}/briefing` | Launch |
| event | GET | `api/game/events/{id}/briefing` | Scenario GUID |
| reviews | POST | `api/v1/catalog/reviews` | |

Paths are relative to the base URL. Use letters, digits, slash, dot,
underscore, tilde and hyphen. Keep exactly one `{id}` where shown. Leading
slashes, empty interior segments, traversal, query strings and full URLs
are invalid. Lobby adds pagination parameters. The request timeout defaults
to 15 seconds and accepts 1–120 seconds. These settings cover game-server
requests only. Bearer authentication, JSON schemas, retry policies and the
external launch worker's own API remain unchanged.

## Tutorial playtime

The game server checks each authenticated connection with the website using
the existing game-control key. It sends a fresh `visitId` UUID and the capture
`missionId` when available. One transient retry reuses the same visit ID.
Only HTTP 200 with `firstVisit: true` and the matching `visitId` triggers an
empty notification to that player's client. Clients never make this request
or receive the key, URL, visit record or response.

The website's `045_tutorial_playtime.sql` release uses `firstVisit` to mean
the player has less than 15 minutes of recorded playtime on the configured
`Ingest:ServerId`. It counts retained mission stats for that Reforger identity,
including the latest available stats from the current mission. Deleted sessions
are excluded. Upload delays can cause an extra prompt. Skipping or leaving
doesn't prevent the welcome from appearing again on the next connection.
At 900 seconds or more the welcome stops. The website needs a completed,
fully captured mission with players as a baseline. Missing configuration,
unknown history or an unavailable website leaves slot selection unchanged.

The same verified visit sends a yellow, circled-exclamation chat notice to
logged-in admins only. The server sends “Name has joined the server.” directly
to each admin, bypassing temporary Admin chat access and the Discord relay.
Like the tutorial, this notice stops at 900 seconds of recorded playtime.

The welcome explains one-life play and Admin chat. Its Discord button opens
the public invite from GC Core's pause menu only when the player selects it.
The welcome waits for Preview, role selection or briefing to have focus.
It opens with **Start tutorial** selected. Use **Skip tutorial** or Back
to dismiss it. A delayed welcome never interrupts gameplay or spectating.
In Preview, the normal pointer replaces the map crosshair while the welcome is open.
Starting in Preview shows a waiting note until the lobby opens and the faction
and role tips begin. Those tips have a **Skip tutorial** button.
Moving the pointer or clicking elsewhere does not cancel the guide.
The welcome, waiting note and role tips show Reforger's current chat shortcut.
Opening chat during the tutorial selects Admin. The welcome steps aside until
chat closes. Players can switch channels as usual. After skipping or completing
the guide, menu chat opens on Global when available.

The guide opens a faction with a joinable role,
scrolls to the suggestion once and outlines the row. It prefers a rifleman
within that faction. Leadership roles are a last resort across all eligible
factions, with the faction commander last. Clicking any faction, including
the highlighted one, keeps that choice. If another faction has a better
opening, the guide points to its counter. Only a player action claims a slot.
The spotlight stays on while reading or using chat. Players can go straight to
a role. Once the server confirms a lobby role, the guide highlights it and
shows **Role confirmed** until **Done** or leaving the lobby. Releasing the
role resumes role selection. Late joins still enter briefing or play immediately.
Skipping has no effect on JIP eligibility.

## Private messages in Admin chat

Logged-in admins can select **Admin** chat and type `/pm Player message`.
Press Tab to complete the player name. Names with spaces use quotes, as in
`/pm "First Last" Ready to join?`.

Only the sender and recipient see the message. It appears in the top left
with the admin's name, even when the recipient has chat closed. Private
messages stay out of Discord and do not open the Admin chat reply window.

## Discord Admin chat

Dedicated servers use the same authenticated website connection as Global
chat. In **Admin Pen → #admin-game-chat**, Developers, Admins and Arma GMs
can respond to players. A normal post goes to logged-in game admins and
everyone who used Admin chat in the last three minutes. Use **Reply** on
a relayed player post to send that player an in-game popup and a private
chat message. Other logged-in game admins see who replied, the recipient
and the message in Admin chat. Temporary Admin chat access does not
include copies of replies to other players. The reply remains visible to
Discord staff. Discord identifies the original post by its message ID,
so the player does not need a linked Discord account.

To send a popup without replying, start a new post with a Discord user
mention followed by the message. The bot checks the user's linked Steam
account against connected players. To address an in-game name instead,
type `@Player Please join the briefing.` without selecting a Discord
suggestion. Use quotes for names with spaces, as in
`@"First Last" Please join the briefing.` Name matching ignores case.

Only the matched player gets the popup. The Discord post is still visible
to staff. If the account is unlinked, nobody matches or the target is
ambiguous, the bot tries to DM the sender and sends nothing to game chat.
Allow server DMs to receive this feedback.

The first message from a player mentions Arma GM. Consecutive messages
from that player stay quiet until another player or a staff post intervenes.
Reply targets expire when the player disconnects, the game session changes,
the website restarts or the post leaves the last 512 player messages.
An expired reply never goes to the whole channel in game.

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
admin eligibility use live requests when needed.

After the engine authenticates a Steam connection, Lobby requests the linked
role and name color once (`?watch=1`). It processes one lookup at a time and
backs off across the server on transport errors, 429 and 5xx responses.
The website returns an opaque watch ID. A single asynchronous POST for the
whole server waits up to 35 seconds for changes, using a separate 50-second
transport timeout. Proxies must allow chunked JSON requests and held responses.
Idle waits renew without rechecking players. A new join during a wait is
included on the next wait, and changes in the meantime stay pending.

A Discord role or Steam link change invalidates the affected watch. A website
restart or Discord reconnect can invalidate all watches. Only a fresh lookup
can grant or withdraw a linked role. Verified roles and colors have no timer.
During an outage, a previously granted admin can retain access until the server
receives the change, they log out, disconnect, or the mode ends. Native logout
prevents automatic re-grant until reconnect. Older endpoints without watch IDs
support join-time decisions only. Update the website first for live changes.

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

In Workbench's **Dedicated Server Tool**, run the open GC Lobby world with
**Run Peers** enabled and **Admin Password** blank. Each enabled **Auto Join**
peer signs in once through the game's `#login` command. Use `#logout` to test
ordinary player permissions until the next join. Set an admin password to
test manual sign-in or to use separately launched clients.

Workbench generates a fresh password for that run. The tool can listen on
all network interfaces, so keep launch logs private until the server stops.
The server and its peers use a matching test-only script define. A custom
peer `-client` destination, a server password argument or a JSON server
config disables this shortcut. Normal dedicated servers keep their usual
authentication rules, even with a blank password.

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
is no longer read. Move any entries into `game.admins`. Configured server admins
and eligible linked Arma GMs receive native admin roles across game modes when
the addon is loaded. Linked checks require the configured GC website connection.
Actions require a current native admin login. Logging out is respected until
the next join, with no periodic re-promotion.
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
Before uploading Missions Dev, [check the publishing checkout](external/source/mission-launcher/README.md#before-publishing-missions-dev)
against GitHub and the Workbench resource database.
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
### Local Workshop retries

Use Python 3.10+ from this checkout and a Steam-linked Workbench profile with
publishing rights. Close local Workbench windows first. Inspect the current
public version, then replace VERSION and the notes below before publishing.

```powershell
python -B external/source/workshop_retry.py
python -B external/source/workshop_retry.py --pack-only --warp
python -B external/source/workshop_retry.py --publish --from-version VERSION --notes "Describe the changes"
```

Lobby uses committed HEAD and the release checks above. For another existing
Workshop item, add `--project "D:\Release\MyMod\addon.gproj"` to both commands.
Provide a clean, ready-to-pack source folder for other mods. Workbench packs
that folder directly. Use `--pack-only` to test without publishing. The script looks for
`Arma Reforger/addons` beside Arma Reforger Tools. Set `--game-addons` if
the game lives in a different Steam library. Use `--warp` for software rendering, or override
`--workbench`, `--addons` and `--logs` for custom installations.

The script packs once in a printed temporary directory and reuses that build.
It retries until Ctrl+C, confirmed publication, another release, or a blocking
error. Defaults are `--timeout 30` idle minutes and `--delay 60` seconds
between failures. A pending Workshop response can extend the wait. Each run
adds a public Local identifier to the notes to verify its own release.
Check Workshop before restarting an interrupted run. Remove its temporary
directory when finished.

The website runs independently. Check server occupancy and coordinate the
source revision yourself. This script cannot enforce website approvals or
prevent simultaneous submissions. A changed public version stops retries.

### Workshop release checks

Use Python 3.10+ and commit the intended changes first. Stage a fresh release
outside the development checkout and outside auto-mounted addon directories.

```powershell
python external/source/workshop_release.py --stage D:\GCRelease\Lobby
```

The command exports only the game inputs from Git HEAD. It excludes external
tools, Workbench plugins, local profiles and untracked files. It rejects an
existing destination. Open the staged addon in an isolated Workbench setup
with no other copy of its GUID loaded. Build from that directory. Publishing
directly from the development checkout bypasses staging.

Check the resulting Lobby archive before distribution. A nonzero exit blocks
release. The checker reads PAC1 v3 and fails on unsupported formats.

```powershell
python external/source/workshop_release.py --check D:\GCRelease\packed\data.pak
```

### Website boundary

Only a dedicated server may read website credentials from its private profile
and contact the site over HTTPS. Keep profile files outside addon roots.
Clients, including logged-in admins, use game RPCs. New website features must
use the shared server connection, check permissions at execution and return
only typed UI fields. Never put credentials in display text, URLs, logs,
replicated fields or RPCs. Treat all display content as public. The package
scan catches common mistakes and cannot recognize every possible secret.
Legacy briefing links display their labels without opening a browser.

## Development content ownership

Use `main` for GC Lobby development and pull requests. The addon ID remains `GlobalConflictsLobbyDev`. GC Tools targets `dev` for GC Core, GC Units, GC Missions and GC Workshop. Missing Dev mods are selected by default on Update mods.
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
