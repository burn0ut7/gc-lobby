# GC mission logic

Use the current `gc-lobby/scripts/Game/MissionFramework/README.md` and authored classes under `Events`, `Conditions`, `Actions`, `Areas`, `Flags` and `Interactions`. Inspect `scripts/Game/GC_LobbyManager.c` for registration and `Runtime/GC_MissionRuleEngine.c` for actual dispatch. The runtime's compiled objects are internal. Check logs for `GC | Mission Framework` diagnostics even after successful compilation.

## Assign objectives for the debrief

When building, porting or revising mission tasks, read each faction’s orders alongside its triggers and endings. For every meaningful goal the server can verify, add or reuse a **GC Lobby Manager → Objectives** entry. Include secondary tasks even if they never end the match. Briefing text, markers, header tags, triggers and a named winner alone create no objective rows.

Ask what players should be able to answer after the match. “Did we get the convoy across?” deserves a row. A checkpoint that only spawns an ambush, a setup timer or a routine casualty cutoff usually does not. Group repeated targets under one goal when players care about the total.

| Order | Evidence to use |
| --- | --- |
| Reach the rally point or extract the convoy | Use `GC_AreaCondition` on the named trigger area. Require the intended faction, number of survivors or actual vehicles. One scout entering proves only that scout arrived. |
| Seize the depot or hold the pass | Use the [area rules](#area-control) for actual control or the promised hold duration. For “hold until relief”, check ownership at relief. |
| Destroy two radios or disable a truck | Use `GC_EntityDamageCondition` on each uniquely named, damageable entity. Check Destroyed on the main area for destruction or the specified component for disablement. Count each radio once. |
| Eliminate the commander or protect a VIP | For a named character, check Destroyed on the main damage area for death. Unconsciousness does not count. Check survival at the agreed endpoint. Death alone cannot prove who killed the target. |
| Recover intel, rescue hostages or deliver supplies | Use the accepted interaction or flag and require the actual people or cargo at the destination when delivery matters. |

1. Give each `GC_MissionObjective` a globally unique stable `m_sId`, owning `m_sFaction`, short player-facing `m_sTitle` matching the orders and `m_iTarget` (default 1). Give opponents their own tasks when assigned, such as **Destroy the radar** and **Protect the radar**.
2. For reporting alone set `m_iWeight = 0` and `m_bRequiredForVictory = 0`. The default weight is 1. Preserve existing scoring, endings and countdowns. Only make a task required or worth points when the design calls for it.
3. Reuse the event that proves the outcome. Put `GC_ObjectiveAction` with the matching `m_sObjective` before `GC_EndMissionAction`. Complete or Fail each affected task according to its own criteria. For multiple targets Add progress once per distinct success. For reversible control Set progress to the current count, including losses. Avoid duplicate triggers or polling just for the report.
4. Trace alternative endings, timeout and the countdown. Resolve tasks when decided, Cancel withdrawn orders and keep genuinely unfinished progress. Guard settled results against late events. The report freezes at Debrief. A faction defeat alone does not mean every task failed.
5. Visible tasks also appear in that faction’s briefing and journal. Omit `m_sMapAnchor` for unknown locations. Use `m_bHidden` for undisclosed orders and reveal only when justified. The first action reveals a task and unrevealed tasks stay out of the report. Keep routine updates silent. If reliable tracking would spoil intelligence or misrepresent success, explain the gap and keep the order in prose.

Check the saved IDs and action paths for each side. In a Play check, inspect the actual debrief for the correct faction, title, state, progress and totals. Confirm the intended winner is unchanged.

## In-game messages

**Default to silence.** Omit player and admin popups, broadcasts and scripted hints. Let players discover events through play and communicate what they learn. Never narrate cinematics, flag changes, timers, spawns, patrol movements or routine objective progress. Follow explicit maker requests for exceptions.

Before adding a message, ask who needs to change a decision now, what they could reasonably know and why ordinary play or the briefing cannot tell them. If any answer is missing, omit it. A confirmed capture might change a team's task from escort to rescue. Tell that team once if needed, without exposing the captors' location or plans.

- For an essential `GC_MessageAction` use the narrowest audience and one short line. With Players delivery, empty `m_aFactions` reaches everyone including spectators. Reserve that for information everyone needs. Prevent repeat triggers.
- Use Admins only when an admin needs to intervene. For necessary diagnostics prefer Server log. Keep routine events quiet there too.

## Model the rules

For spawns, reinforcements or reactivations, check the [active AI budget](balance.md#active-ai-budget) across overlapping triggers.

For each outcome identify phase, conditions, persistent state, result, priority and a negative test. Use unique, stable names for world entities, events, flags and timers. Check inherited lists for duplicates.

- On `GC_LobbyManager` use `m_aMissionEvents` for `GC_Event` or `GC_RandomEventGroup` and `m_aMissionFlags` for `GC_MissionFlag`. A regular event has `m_sName`, `m_aConditions` and a nonempty `m_aActions` in execution order. No top-level conditions means Match start. Listed conditions are AND. Use `GC_ConditionGroup` for All, Any, None or Not all. Specify `GC_GameModeStateCondition` when a particular phase matters.
- For data-driven animations with the local TimelineKit, install its shared scripts and Prefabs/Logic/TimelineAnchor.et once in the owning mission addon. Select the exported .conf on RST_MissionTimelineComponent per anchor. The reusable kit is in C:/Users/Gray/Documents/ChatGPT/Script Tools/TimelineKit. Do not add a new script per scene. Confirm the saved resource database contains the clip and anchor before multiplayer tests. Check actual client playback and use Players for human entry triggers. Spectators may watch.
- For TimelineKit orchestration see `C:/Users/Gray/Documents/ChatGPT/Script Tools/TimelineKit/SceneSignals.md`. Put declared Mission Flags on the named anchor's Start Flag, Cue Flags or Finish Flag for server event timing. Use Mission Flag Condition to run GC actions. Timeline Condition tests Started, Playing, Finished, Cue reached or Waiting in delay on the latest run at the framework sample interval. Use flags for short beats. Configure repeatability on flags and events separately. Keep actors and vehicles requiring real interaction under game authority. Recorded transforms and local effects are presentation only.
- For a player-triggered visual sequence, check that the installed Lobby includes `GC_PlayTimelineAction`. Use an Area Condition with Players on a named area and set the action's m_sTimeline to a separate named, replicated anchor with a concrete mission subclass of `GC_MissionTimelineComponent`. Follow the framework README's timeline contract. Keep player, clip, dust and sound choices in the mission. Verify real entry, silent catch-up and teardown. Client effects must never authorize gameplay.
- Default events are enabled, one-shot, immediate and certain. `m_Advanced` (`GC_EventOptions`) can delay **and recheck** conditions. Repeatable reacts to later matching notifications. A scheduled action is different. Positive `m_fActionDelay` values schedule automatically. Zero runs immediately unless an existing mission explicitly requested next-update deferral or a spawn uses staging scheduling. Crewed vehicles fill incrementally across server updates. Assign their routes on the crew groups so orders wait for boarding. Normal pending actions expire with Match. Check spawn-specific staging options separately.
- A random group chooses up to `m_iPickCount` distinct eligible children when the group triggers. Child conditions filter choices. They cannot trigger the parent. Child chance and delay still apply. Check the no-choice case and trace risky branches. Avoid making completion depend on an optional random action.
- Use `GC_MissionEventCondition` for a previous event result. A one-shot remembers success, a repeatable result resets after its check cycle. For durable memory, define a flag and call it with `GC_FlagAction`. Default flags start false and accept one successful call. `GC_MissionFlagCondition` tests a positive count or its inverse. Direct count changes bypass call requirements. Resetting a flag does not reset events. Inspect `m_aAreaFlagObservers` and `m_aDerivedMissionFlags` for more complex state. Avoid feedback loops.
- `GC_TimerCondition` starts once at its selected phase (default Match) or waits for `GC_TimerAction`. Other conditions do not start it. Give action-controlled timers globally unique names even inside nested groups and flags. Explicitly restart a recurring timer. For a deadline after setup, account for setup in Match time or start a named timer on release. Verify the clock the briefing promises.

## Pick the right condition

| Need | Wiring and edge cases |
| --- | --- |
| Presence, extraction, a named vehicle or cargo | Place a named `RadiusArea.et` (3D) or closed `PolygonArea.et` (XZ) from `Prefabs/Logic/Mission/`. Use `GC_AreaCondition.m_sArea` and `m_Targets` with `GC_CharacterAreaTargets` or `GC_NamedAreaTargets`. Set count or proportion under `m_Requirement`. Default is at least one. Outside alone does not mean everyone. Check empty populations, missing names and brief crossings between samples. |
| Contested control | `GC_AreaControlCondition` uses `m_sArea`, `m_aCaptureFactions`, optional `m_aContestOnlyFactions` and `m_fCaptureSeconds`. Each capturing faction has a separate timer. The condition passes if any one controls the area. Default is living players and 30 seconds. Enable `m_bIncludeAI` to count living AI too. |
| Losses | `GC_CasualtiesCondition` uses a 0–1 fraction of living characters at Match start by starting faction and player/AI category. Empty cohort never passes. Later spawns do not enlarge it, respawn does not erase a death and disconnect is not death. Use `GC_LivingCharactersCondition` for current survivors anywhere, `GC_TotalDeathsCondition` for cumulative deaths and Area Condition for location. Confirm how later reinforcements should affect victory. |
| Player interaction | Place `Interaction.et` or give the same entity a `GC_MissionInteractionComponent` and `GC_MissionInteractionAction` on its Actions Manager. Match keys for multiple actions. Configure eligibility and single use. `GC_InteractionCondition` is a pulse during the check. Use `m_sCallFlag` to retain completion, and ensure the flag can accept the call. A rejected call does not undo use. |
| Spawns and waypoints | Use `GC_SpawnAction.m_Spawn` with a prefab, AI group, crewed vehicle or staging playable group as appropriate. `m_sLocation` names an existing transform. Verify ground clearance, facing and space. Supply actual crew and named waypoint orders. Staging playable groups must execute before Match. Use `GC_AssignWaypointsAction` for later changes. Confirm actual spawn, movement and failure paths on the server. |
| Respawn | Decide tickets, eligibility, location and timing independently. `GC_RespawnTicketsAction`, `GC_SetRespawnLocationAction` and `GC_WaveRespawnAction` cover separate responsibilities. One wave serves connected claimed KIA slots, normally costing one ticket per successful respawn. Check zero tickets and late joiners. |

### Area control

Leave Capture Factions empty to let every registered faction compete except those listed in Contest Only Factions. An empty Contest Only Factions list means no defenders. With both lists empty, every faction competes separately. At least one faction must be able to capture. When you specify Capture Factions, factions outside both lists have no influence.

For attack and defend, select Standard, put US in Capture Factions and USSR in Contest Only Factions. The bar shows US capture progress. Defenders count together and can roll it back to zero without earning control. Unlisted factions have no influence. Enable Lock After Capture for a permanent first capture. Define a separate mission deadline if holding out earns a defensive victory.

For a three-way race, list US, USSR and FIA under Capture Factions in one condition. Each must outnumber all other participants combined. Without a strict majority, including an empty area, progress freezes. Standard lets one faction advance while another loses progress. Tug of War clears the previous side’s progress first. Keep the same roles, mode, population and lock settings across checks for the same objective. Blank, duplicate or overlapping role entries are invalid.

Show Progress defaults to Participating factions anywhere on the map. Selected factions uses the complete `m_aProgressFactions` list, including any observers and participants who should see it. Inside capture area, Everyone and No one are also available. Visibility never changes who counts toward control. Leave **Messages** unset by default. [Capture notices](#in-game-messages) have independent recipients.

### A continuous hold differs from majority control

For a full uninterrupted minute with only the selected side present, use `GC_AreaCondition` with `GC_CharacterAreaTargets` (players and the capturing faction), `GC_LocalFactionShare` (local, At least, `m_fRequiredShare = 1`) and `GC_AreaCaptureOptions` under `m_Capture`. Set `m_fSeconds = 60`, interruption to Reset and `m_bSkipDiscovery = 1`. Otherwise the first valid observation can establish control immediately. Check initial occupancy, an empty or contested area at 59 seconds, re-entry, then completion. The rule observes samples, so test timing at the configured interval. If ties should pause and an advantage should suffice, use Area Control instead.

## Ending the mission

If points decide the outcome, use the mission’s scoring and tie rules. Check that the debrief records the correct result for a close win and a tied score.

Use `GC_EndMissionAction` for each terminal path. Choose the result and affected faction keys. Keep the normal countdown and AAR. Leave the optional `m_sMessage` blank by default to avoid an extra notification. Leave **Announce Only** and **Finish Immediately** off (`m_bAnnounceOnly 0`, `m_bFinishImmediately 0`). The first accepted ending starts Lobby's built-in countdown, 120 seconds unless `m_iCountdownSeconds` changes it. Match and statistics continue until AAR. Another end request while pending has no effect. Avoid a second 120-second event delay. Check `Actions/GC_FrameworkActions.c` and `scripts/Game/Admin/GC_BoundaryAdmin.c`.

## Worked example — retrieve records and extract

This illustrates authoring choices, not literal serialized syntax. Replace the example faction, thresholds and names with the design.

1. Define false flag `RecordsTaken`. Place the named `ArchiveDesk` interaction for the intended faction, single use, Call Flag `RecordsTaken`. Mark `ExitZone` with a closed area and a separate map marker. The marker name goes in the briefing link and the area name goes in the condition.
2. For `ReturnRecords`, require Match, flag true and Area Condition on `ExitZone` with that faction's player targets and the chosen threshold. Specify whether any survivor, the original carrier or a proportion must arrive. A faction flag plus any survivor models team credit only. For physical cargo use a named entity requirement too.
3. For `Deadline`, use a Match timer and require that success has not already been awarded. Make competing branches mutually exclusive using explicit state or predicates. Decide what happens if the last qualifying arrival and timeout coincide. Test the actual ordering, including any delayed actions. Add a loss path if the team can no longer finish.
4. Assign **Recover the records** and **Extract with the records** to the team. Complete the first on accepted pickup and the second on verified return. If time expires after pickup, retain the first success and fail extraction before ending. Route each outcome to its intended ending and check both rows in the debrief.
5. Test early exit, wrong faction, duplicate use, success, timeout, no survivors, simultaneous results, reconnect and an empty zone. Verify the actual state change.

## Briefing parameters

Give each choice a useful default if nobody touches it. Use a short selection with plain consequences. Keep ordinary tactical orders on the map or radio. Add a control when the game must do something different.

- **Commander.** Use a faction-owned `GC_LobbySelectionParameterDefinition` before the lock. Hide sensitive choices from opponents. Match its stable option key with `GC_ParameterCondition`. Check that the actual insertion, private markers and orders agree.
- **Admin.** Use a pre-match admin-only setting for shared conditions or rules. Give it a globally unique key, no faction and effect NONE. Read it on the server with `GC_ReadAdminParameter` via a [mission script](#extension-boundary) when needed. The faction condition cannot read admin settings. Tell affected players the selected rules before planning.

Resolve the final choice once, including unchanged defaults. Avoid spawning assets on each edit. Keep private rolls out of public messages and markers. Brief the possible range if the outcome is still unknown.

## Extension boundary

Follow the [custom scripting rule](../SKILL.md#custom-scripts). First check built-in conditions, actions, flags and mission-local prefabs. Use a `GC_MissionScript` subclass for the part of a scenario rule they cannot express. For example, keep reinforcement timing and respawn in Lobby's event and wave actions. A custom action can then coordinate a mission-specific airborne insertion.

Create a uniquely named class such as `Author_Mission_StartInsertion : GC_MissionScript` with `[BaseContainerProps()]` under `Scripts/Game/<Author>/<Mission>/` in GC Missions. Select it explicitly in the mission's saved configuration. Override `IsValid()` if settings need validation and leave world state unchanged there. Lobby calls `override bool Run(GC_LobbyManager manager)` synchronously on the authoritative server.

| Select the subclass in | Contract |
| --- | --- |
| `GC_CustomScriptCondition` | Return the truth value. Keep the check quick and read-only. Lobby samples it once per second during Match and reuses the result between samples. |
| `GC_CustomScriptAction` | Perform the effect once per execution. Return true for success or false for rejection. Use event settings for delay and repetition. |
| A parameter's **On Change Script** | React to a committed change. The return value cannot veto the edit. |

**Review the effects.** Overriding these callbacks on a new, explicitly selected subclass is supported. A `modded class` patch to Lobby or the engine remains out of scope. Trace the saved binding through any helpers, timers and RPCs. Recheck the active mission owner on delayed work and release only mission-owned state on exit. Do not poll the whole world, introduce new ownership systems or replace shared behavior. Route framework changes to GC Lobby for separate review.

At the [appropriate pass](../SKILL.md#when-to-test) check invalid settings, rejection, repeated execution and cleanup. Every mounted script compiles before scenario selection. Apply [mission isolation](verification.md#mission-isolation), [dependency isolation](mods.md#dependency-isolation) and [script disclosure](review.md#script-and-prefab-review) even when only one mission selects the subclass.
