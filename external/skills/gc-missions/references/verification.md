# Mission data and verification

## Save and register

Follow [when to test](../SKILL.md#when-to-test). For finalization run the [branch check](mods.md#sync-active-branches) first. An export request ends with verified saved data unless gameplay testing is also needed.

Before final export, check the submission list, diff and untracked files for large assets, duplicates, backups, test layers and temporary settings. Remove only confirmed leftovers from this work. Check references by GUID and path, inheritance, scripted choices and shared users first. Preserve required sources, imports, metadata and catalogues. Recheck the file list after export.

**Require a successful GC export for finalization.** Reuse it when the values the exporter reads are unchanged. An unrelated prose edit in the same world need not regenerate metadata. Otherwise run Create Mission Data. Use the script below with the correct mods and saved, registered Missions Dev child subscene active in World Editor edit mode. Check for pending unrelated edits first. The exporter saves the world. Look for an existing registered header referencing that world under both `Missions/` and `Configs/Missions/`.

- **New** — Use the readable title, credited author folder spelling and a short spoiler-free overview. An optional imported 1920 × 1080 EDDS sets both loading and preview images.
- **Existing** — Review and correct authored fields in place first, including scripted addon requirements. Use **Refresh metadata only** with the existing header. The dialog preloads the saved header for the active world. Refresh preserves authored data and resource identities. Never create another header to correct one.
- **Confirm** — Require native success, then reopen the saved files. Match the exact world path and GUID in `World`, `.ent.meta` and generated `m_sWorld`. Verify `.conf.meta`, every authored choice, `m_iMinPlayers`, `m_iPlayerCount`, generated slots against the roster and verified runtime roots. Include the adjacent `.conf.catalog` for `m_bExternalCatalog 1`. Preserve compatibility fields. Account for [both saved-file checks](#two-separate-saved-file-checks) below.
- **Failure** — Inspect partial saves first. Registration or addon verification can fail after the world or header was written. For “Runtime addons could not be verified”, check where Lobby is mounted from. The Workshop copy lacks `external/workbench/GC-MissionRuntime.exe`, which the exporter starts, so mount the GitHub checkout. Fix the cause and refresh the registered result. If still blocked, report the error and withhold delivery and submission. Never substitute copied metadata, fabricated receipts, scripted text generation or a standalone scanner.

### Parameterized export

From the Workbench `addons/gc-reforger-missions` root, list the exact submission labels. Use the full strings, including punctuation, e.g. `"TVT - Team versus team"`. The helper reads Lobby's `GC_MissionCatalogChoices`.

```powershell
$job = '../gc-lobby/external/skills/gc-missions/scripts/mission_data.py'
python -B $job choices
```

| Field | Evidence to use |
| --- | --- |
| Players / minimum | Simultaneously playable roles across sides at full attendance and the smallest viable lineup. Account for mutually exclusive variants, required crews and balance. Exclude AI-only roles and spectators. |
| Era | Decade of the scenario date in the briefing. Use Other only for a setting outside the listed decades. |
| Type | CO-OP for players against AI, TVT for opposing player teams, COTVT when both forms of play are central. Incidental AI alone doesn't make TVT hybrid. Reserve Training and LOL for deliberate drills and non-serious missions. |
| Objectives | Match briefing tasks to win conditions. Use Attack & Defend for opposing sides contesting a defended objective, Assault for taking a position, Defense for holding it. Include distinct tasks such as rescuing hostages only when actually assigned. |
| Assets | Classify player forces across all sides. Use Motorized for cars/trucks, Mechanized for APCs/IFVs, Armored for tanks, Airborne for parachute or crewed air operations and Artillery for mortars or guns. Exclude scenery, enemy AI equipment and inaccessible vehicles. |

Resolve uncertain choices with the mission author. Preview **one** request using repository-relative paths. Repeat `--objective` and `--asset` for multiple selections. Add `--image "{GUID}path.edds"` only for a registered preview.

```powershell
python -B $job create $world --name $title --author $author --description $overview --players $capacity --minimum $minimum --era $era --type $type --objective $objective --asset $asset --dry-run
# OR, for the existing registered header
python -B $job refresh $header --dry-run
```

Compare the JSON world, target and fields with the mission. For creation, search existing headers for the world GUID even if the title differs. Switch to refresh if a header already references it. Correct any missing legacy fields in the registered header before refresh. The preview checks local inputs only. Once satisfied, rerun the same command **without `--dry-run`** to stage it.

Staging writes the request under ignored `external/mission-data/` and a temporary Workbench profile script. Verify the active project and world first. Within five minutes call Reforger MCP `workbench_reload_scripts` once and poll to completion. Reload stops Play. The script runs the same `GC_CreateMissionHeaderPlugin.SaveMissionData` as the form, guarded by exact resource identity. Run `python -B $job finish` after its native result arrives. This verifies saved fields and removes the temporary script. If the result is missing or still running, inspect Workbench, logs and files before retrying. Only use `cancel` to clean up an abandoned job after resolving its state.

## Two separate saved-file checks

For finalization or a requested data check, account for both results once. For a focused issue use only the relevant check.

1. **Header.** Successful `mission_data.py finish` already runs [check_mission.py](../scripts/check_mission.py). Keep its findings, including REVIEW warnings. Run the standalone checker only if that result is missing or its inputs changed.
2. **Dependencies.** Reuse the scoped scanner report for the same candidate, resources and providers. Scan only when missing, stale or uncertain. Keep the reported path for the preview.

From the Workbench addons directory, run only the missing checks. Replace the example header with the target's exact repository-relative path, using forward slashes.

```powershell
$mission = 'Missions/anteante101/BlackestNight.conf'
# Only for a missing or stale header check
python -B "gc-lobby/external/skills/gc-missions/scripts/check_mission.py" "gc-reforger-missions/$mission"

# Only for a missing or stale dependency report
python -B gc-lobby/external/source/mission-launcher/bulk_mission_metadata.py --check --mission $mission --cache-dir "gc-reforger-missions/external/metadata"
```

- The skill check examines saved identities, layers, catalogue and roster. Exit 1 indicates an error. Use the listed slot factions to plan client views. Resolve missing sides, variants and attendance caps against live slotting. The checker cannot resolve inheritance or prove gameplay.
- Require the GC scanner report to show **current** for the requested header. A skipped broken mission is not a pass. Inspect `dependencyEvidence` and `unmatchedFactionKeys`. Resolve missing or ambiguous resources and registrations at source. Follow nested content including optional groups, identities, vehicles, scripted selections and terrain props. A marker filter alone does not imply an addon. Use `--repo`, `--assets`, `--stock` and `--workshop` if necessary for the actual checkouts and caches.
- `m_aRuntimeAddonIds` contains verified roots, not the whole authoring pack. Declare providers used dynamically with `m_GC_Catalog.m_aRequiredAddonIds`. The launcher also includes the header owner, server baseline and transitive dependencies. Verify that Units and equipment providers are selected when needed. Never edit the global baseline to mask a missing requirement.
- Keep scans read-only and scoped to one mission. Fix the inputs and rerun Create Mission Data when data is stale.

Pass that `report.json` to the [extra-mod preview](mods.md#measure-what-players-would-add). Reconcile the comparison with the mounted set before submission. A comparison-only change needs a new preview.

## Mission isolation

Start with the [script and prefab inventory](review.md#script-and-prefab-review). Trace writes from timers, inventory callbacks and RPCs as well as class overrides. Check for dependencies on another mission's injected fields or hooks. For radio-related changes verify authored nets, manual retuning, transmission, reception and routing across spawn, late join, spectator transitions and mission exit. Test unaffected players and equipment. Hold shared policy changes for the owning addon even if the target mission works.

1. Review the complete candidate diff for effects outside the scenario. Check shared paths, duplicate GUIDs or class names, `modded class` hooks, config overlays, static initialization, global registrations and writes to shared or persistent state. An author folder, a terrain check or an active GC Lobby game mode alone cannot establish scenario ownership.
2. Identify what starts and stops every effect. Require the active mission's owning instance on server and clients. Recheck it in delayed callbacks and RPCs. Cancel timers, unregister listeners and remove mission-owned UI, input contexts and spawned objects on teardown. Release only state the mission owns. Preserve changes made by others.
3. For changes that could affect shared behavior, use Reforger MCP to compare the unchanged baseline and candidate with the same addons. Load an unrelated mission before starting the target, exercise the feature in the target, then leave and load another scenario in the same process where supported. Include an unrelated game mode and the same terrain or shared prefab when relevant. Verify affected controls, UI, AI, equipment and mod behavior remain unchanged outside the target. Check for lingering callbacks, duplicate registrations and new log errors. Include clients and late joiners for networked effects.
4. Record the revision, controls, transitions, observations and coverage gaps. A fresh process alone cannot prove cleanup. Hold affected changes if isolation remains unverified. For batch reviews repeat the relevant checks on the combined candidate. Also run the [dependency isolation checks](mods.md#dependency-isolation) where applicable.

## Dedicated Server Tool pass

Use one local pass to cover outstanding final checks. A focused test uses only the relevant steps below. Share it across the [submission checklist](submission.md#mission-pr-body). Use more clients for distinct viewpoints or interacting roles, more runs for specific risks. Keep GC Tools submission separate.

**Before launch.** For each side, trace orders → spawn → route → objective → result. Can players understand the task and win with the minimum roster, available transport and time left after setup? Check alternatives if a specialist or vehicle is lost. Trace success, defeat, timeout and ties in the saved rules. Look for premature endings and unwinnable matches that never end.

**Final launch.** After registration and [both checks](#two-separate-saved-file-checks), verify the header, world, build and required addons. Check changed placement, lighting and spawn clearance. Use isolated profiles and unpublished files (`-Local` where supported). Keep off production servers. In your own Workbench, `workbench_multiplayer(processId, tool="dedicated", action="start")` opens the stock dialog. Match clients to the intended server via `workbench_status` and server logs. Embedded Play calls cannot drive dedicated clients.

Slots start locked by default (`m_bSlotsStartLocked`). If locked, have an authenticated admin use the Lobby padlock on the local test server. If nobody can log in, configure admin access on the test server before retrying.

| Stage | What to observe |
| --- | --- |
| Slots and briefing | Check unassigned first. Reconcile saved sides with live playable roles. Use a real role per team where possible. Inspect each team's rendered [briefing and map](lobby.md#marker-links-and-live-checks) on its client. Read the orders, try links and compare markers with the actual task. Check readable blocks, own start, objective precision, marker overlap and faction leaks. Try to locate a hidden target from the brief and map alone. Flag accidental giveaways. When visual evidence is needed, use `capture_windows` to match each client to its `windowId`, then inspect `capture_screenshot(windowId, maxDimension=3840)`. Record which side each view proves. |
| [Squad vehicle previews](content.md#squad-vehicle-previews) | Compare the transport plan and actual vehicles with each squad header in slotting. Check for missing or extra icons, verify quantities and hover to confirm the exact variants. After a reassignment, check both the old and new headers. Exclude shared pools. |
| Deployment and AO | Advance normally. Match the dedicated log's `state=GAME role=authority` to client control at the intended spawn. Check equipment, vehicles and setup release. For new or changed sides, kits or visibility, assess [positive identification](content.md#positive-identification) from each affected side during normal play. Record any unverified views. Compare first-open map framing and shading with enforcement. Follow a plausible route and test one risky edge, including grace, return or re-entry as configured. Check objectives and exits remain usable. |
| Objective and finish | Try one invalid or premature trigger, then the intended interaction. Check server effect, timing and what each side learns. Follow a representative ending through the configured countdown to `POSTGAME` and AAR. Verify the winner and a single result. Compare each side’s [debrief objectives](logic.md#assign-objectives-for-the-debrief) with its orders and actual progress. Check for missing or duplicate rows, incorrect status and unintended scoring. For intentional notices check audience and repetition. Live-test competing paths when rules changed or the outcome is doubtful. |

**Evidence.** Check fresh server and client logs for errors and `GC | Mission Framework` diagnostics. Record revision, build, header/world, addons, role, a timestamp or log excerpt, side observations, result and gaps. Distinguish observed, reviewed in files, simulated and untested. Redact credentials. Stop owned test processes and follow the Reforger skill for editor reuse.

**Submission.** Require at least one connected player to deploy normally through Lobby and Briefing into playable dedicated `GAME` with evidence applicable to the final candidate. Confirm control through an observed player action. A phase log or connection alone cannot prove it. Hold for missing proof or a major playability problem. Report missing views and branches separately. After fixes apply [reuse by impact](../SKILL.md#when-to-test).

## Prove the actual mission

Extend the pass only for relevant risks. Use Play for focused diagnosis and separate test addons for forced branches or shortened timers. Keep the final run on production settings.

- **Custom behavior.** For each custom script or costly event, including reused code, check who runs it, how often and how work grows with players, AI and spawned objects. Observe idle → trigger → repeat or reject → teardown. Watch for hitches, repeated scans, RPC or log floods, duplicate effects and lingering callbacks. If suspect, compare with the feature inactive under similar load. Follow [isolation checks](#mission-isolation) for shared effects.
- **Multiplayer.** Exercise affected permissions, simultaneous claims, communications, respawns or reconnects. For JIP distinguish connection from teleport. Check faction, eligibility, cutoff, destination and current client state. For failed joins compare versions, providers and initial replication. Isolate suspect areas or layers in a disposable copy.
- **Scale and outcomes.** Target the tightest route, busiest activation, critical random branch or threshold most likely to fail. For population changes compare [peak active AI](balance.md#active-ai-budget) with the planned overlap. Separate observed counts from estimates. Test near the boundary and at representative attendance when the result depends on it. Label any scale limits.

## Workbench and cleanup

Keep Workbench and World Editor at full native resolution throughout launch, Play, Reload and capture. Preserve the monitor, maximized state, window bounds, dock layout and UI scale. For MCP screenshots use `maxDimension=3840` and verify that output dimensions match the source. If the source exceeds the capture limit, report it and leave the editor unchanged. Only change resolution when Gray explicitly requests it.

**Test cleanup.** Track the exact paths of temporary files and test addons you create for the current change. When testing ends or pauses without a concrete follow-up, remove only those items. Keep useful regression tests and intentional history. Check contents, references and active use first. Preserve anything pre-existing, shared, in use, changed by others or of uncertain ownership. Never sweep the Workbench addons folder.
