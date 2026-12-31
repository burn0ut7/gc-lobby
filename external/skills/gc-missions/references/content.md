# Units, loadouts and world content

## Build a playable roster

For new or changed roles start with [roles and equipment](#roles-and-equipment). List each side's groups, actual player roles, crews, transport seats and optional slots. For changes to combat power, [compare equipment and assets](balance.md#equipment-and-assets) at both attendance limits. Preserve distinctive assets when a smaller adjustment works.

1. Inspect `gc-reforger-units/Prefabs/Groups/<side>/` and follow each parent and effective `m_aUnitPrefabSlots` into `Prefabs/Characters/Factions/`, local overrides and provider resources. Verify the native key and [faction manager setup](lobby.md#faction-manager) for changed affiliations.
2. Set `SCR_AIGroup.m_bPlayable` on the placed group. It controls the group members. Keep AI-only groups non-playable. Legacy `_P` groups may already be playable. A standalone `_P` character creates no slot. Avoid parallel AI/player prefab families for new units. For a small inherited roster example inspect `Prefabs/Groups/CIV/Generic/P/Group_CIV_Generic_P.et`. It supplies three member references and explicit zero indices.
3. Under **GC Lobby**, set `m_sGC_Description` for the group's function. `m_sGC_ManualCallsign` changes the label. The string fields `m_iGC_CallsignCompany`, `m_iGC_CallsignPlatoon` and `m_iGC_CallsignSquad` influence ordering. Blank allows assignment, zero is a real index. Check native faction tables and live ordering. See Lobby `scripts/Game/modded/Entities/SCR_AIGroup_M.c`. Drop `PS_GroupCallsignAssigner` and old playable wrappers.
4. Give characters meaningful native editable-character UI names and role descriptions. Prefer existing localization keys where they resolve. Check inherited role, appearance, inventory, medical supplies, communications and required mission items on the spawned character. A medic must be usable without GM fixes. Items that do not fit are left out without an error, so compare the spawned inventory with the authored list after adding or moving gear. Units README flags broken legacy US desert parent chains. Treat deprecated and low-rated variants as leads to verify, not ready defaults.
5. Use the [wiki's unit usage table](https://github.com/Global-Conflicts-ArmA/gc-reforger-missions/wiki/Unit-Usage) for era and style. For example, compare UK 1983 and 1989 or Canadian 1987 and 1993 families before selecting a group. Check actual availability and dependencies. Planned reworks in the table may never have shipped.

## Squad vehicle previews

When building, updating or reviewing a roster, match each playable squad or section to the vehicles allocated to it in the orders or transport plan. Every allocated vehicle should appear on that group's **squad header in Lobby slotting**. Leave shared pools, scenery and AI-only assets out. Proximity alone does not establish an assignment.

- Select the exact `.et` variant once per allocated vehicle. For two identical trucks and a jeep, add the truck twice and the jeep once. Slotting shows one truck icon with ×2 and one jeep icon.
- On the placed `SCR_AIGroup`, check **GC Lobby → GC Vehicle Previews** (`m_aGC_VehiclePreviews`). When empty, Lobby resolves named vehicles from **Group Vehicles** (`m_aStaticVehicles`). If those already match the allocation, leave the preview list empty.
- Otherwise, enter the complete allocation in **GC Vehicle Previews**, including any vehicles that already appeared through **Group Vehicles**. An explicit list replaces the entire fallback. No vehicle names, parenting or AI assignments are needed for explicit previews.
- Place or spawn the actual vehicles separately. Previews only inform players. They do not create, reserve or crew vehicles. Keep the list in sync when the allocation changes.

## Positive identification

Choose opposing forces that players can tell apart in the field, including enemy AI in COOP. Compare actual uniforms, headgear and silhouettes at likely contact distances from the front and rear. Look for consistent differences that survive the planned light, weather and optics. Faction names, HUD tags, tiny patches or color alone are poor substitutes.

Check lookalikes among crews, specialists, randomized kits, civilians and vehicles where relevant. Prefer a distinct existing unit or kit. Keep any [one-off changes local](#customize-only-where-needed). Brief useful recognition cues each side could know without revealing positions. If mistaken identity is part of the premise, give players a credible way to confirm identity before committing.

## Roles and equipment

Start with the maker's intent and the closest GC Units formation for the faction, year, branch and job. Use a plausible order of battle (ORBAT) as a guide. Check [positive identification](#positive-identification) across teams. Compare the actual roster and inherited kit against a relevant period source when accuracy matters. Adapt for attendance, available assets and enjoyable play. Explain material substitutions and their effect. Avoid claiming historical accuracy for a gameplay choice.

- **Build the formation first.** Identify leaders, maneuver elements, attached support and vehicle crews. Preserve useful relationships when scaling down, such as a gunner with someone carrying compatible ammunition. At minimum turnout, who can still communicate, treat casualties and perform the objective? Avoid a required tool stranded in an optional slot.
- **Give gear a job.** Start from common clothing and basic issue, then specialize by role. Check weapon, sights, magazines, medical supplies, radio nets, navigation and night equipment against the actual task. Balance load, storage and mobility. Decide what belongs on a person, with the team or in transport. Consider loss of that vehicle. Check [combat power](balance.md#equipment-and-assets) after substitutions.
- **Defence does not automatically mean sandbags.** With preparation time and exposed ground, a limited supply can let defenders choose which position to improve. In a hasty retreat or a town with ample cover, leave them out. Check deployment, time, available counters and whether the whole allocation could seal every approach.
- **Separate issued kit from optional setup choices.** For optional gear use the character's `GC_RoleGearComponent` where appropriate. A whitelist offers items. It does not issue them. Each item limit is per player and includes starting items. Check the total across eligible slots and variants. One per rifleman can equip an entire platoon. For a genuinely shared finite supply use a suitable cache instead. Check [addon approval](mods.md#addon-approval) for extra providers.

## Customize only where needed

Check the destination before saving. GC Units supplies standards shared by many missions. Never edit an existing shared group, character, parent or gear prefab to suit one scenario.

- **Reuse unchanged.** Search GC Units' `Configs/Factions/`, groups and inherited roles. If only the lineup changes, compose existing roles in the mission. Avoid copying a family or making duplicate kits.
- **Choose the owner.** Can another maker describe the missing role by faction, era and function without this mission's story or balance rules? For a genuine library gap, extend the closest family with a new reusable variant. Keep objective items, special shortages and one-off equipment choices in the world. If a local variant later proves reusable, separate the common role from the scenario extras.
- **Protect existing consumers.** A shared correction needs its own Units rationale. Search by GUID and path through inherited children, group slots, gear and mission references. Compare affected roles and representative existing users before and after. Keep shared assets independent of mission resources. If consumers need different behavior, add a distinct variant with its own identity. Review the Units and Missions diffs separately.
- **Shared GC Units content.** For a new reusable faction, [register it in Units](lobby.md#faction-manager) and build complete, placeable groups from common bases and role-specific children. Offer a crewless variant where AI vehicles are separate. Verify shared units work without the originating mission and existing consumers remain unaffected. See [submission](submission.md).
- **Shared loadouts** default to `GlobalConflictsUnitsDev` under `Prefabs/Characters/Factions/<side>/<faction>/<team>/<name>.et`. Keep shared variants beside the parent. Let the tool reuse or version gear in its team subfolders. Preserve existing GUIDs and legacy `Prefabs/Loadouts` paths.
- **One-off variants.** Inherit locally with a new GUID and change only what the scenario needs. Verify the world references the child and the shared source is unchanged. For example, share the squad in Units and keep the variant carrying mission intel in the world. **Save to → World** writes loadouts and gear under `<world path without .ent>/Loadouts/<branch>/` in the saved world's owning addon. Follow the tool's resolved path.
- When testing a new prefab GUID live, restart Play before loading it. Recheck the spawned character, roster and required providers. Check the [faction manager](lobby.md#faction-manager) when introducing a new key.
- For damage rules unique to one character, subclass `SCR_CharacterDamageManagerComponent` in the mission and replace the inherited component on that character’s prefab using its existing ID. See `WADE_HC_DoctorDamageComponent` and `HC_Doctor.et` in House Call. Test vehicle destruction and Respawn separately, then check that an ordinary character still takes normal damage.
- For comms inspect Units `Prefabs/Items/Equipment/Radios/` and `scripts/Game/Components/Gadgets/GC_SCR_RadioComponent_M.c`. Check `m_bTuneToSquadFrequency` on the actual inherited radio. Verify squad and command communication, affiliation and channel separation on peers. Do not infer auto-tuning or channel count from advertised range. Match Comsig to what players actually receive.

## Static AI sentries

Use `GC_StaticSentryComponent` when a guard must stay at a specific window, inside a guard shack or on a tower platform. Use **Defend** when the group can move around the area.

1. Place an individual `SCR_ChimeraCharacter` on the intended floor and set its initial facing. Check that the character can see through the opening and has room to turn.
2. On that character instance, enable **Enable AI** on `ChimeraAIControlComponent` (`EnableAI 1`). Add `GC_StaticSentryComponent` from **GC Lobby → Mission** to the same character. Repeat for each fixed post. Leave the shared prefab and group unchanged.
3. Keep the standard AI behavior tree. No waypoint is required. In GC Lobby the server locks movement while AI controls the character. Native AI still detects threats, turns and fires. The lock releases when AI is disabled or a player takes control.
4. For live placement checks, inspect the guard's position before and during contact. Confirm it can turn and return fire through the opening, then reacquire a target after losing sight of it. If the sill or railing blocks the view, adjust the placement and retest.

For trenches, bunkers and sandbags, add **Settings** on the component. Each option is off by default: fire from the post without the usual run to cover, duck, walk back when moved away, watch a sector, and let go while the group has a waypoint.

For characters spawned by a script, call `GC_StaticSentryPost.Hold(character, settings)` on the server once the character stands at its post. Keep the result while the post is needed and call `Stop()` at mission end. Do not write a mission-local sentry.

For a saved example, search for `GC_StaticSentryComponent` in `gc-reforger-missions/worlds/Til/OwlsPrey/OwlsPrey_Layers/ai.layer`.

## Placement and optional features

- **Formation.** Inspect `AIFormationComponent.DefaultFormation` and terrain clearance from the first member outward. Arland uses File. Check valid keys on the active provider. Inspect the entire footprint for clipping, collisions, setup enrollment, AO and vehicle seats after deployment.
- **AI groups.** Check the [active AI budget](balance.md#active-ai-budget) when changing populations. Use Patrol with Cycle for a moving group, Defend for an area guard, or Wait followed by Move for a timed change. For a fixed post, use a [static AI sentry](#static-ai-sentries). Inspect actual waypoint completion, radius and priority. For event-driven changes, `GC_AssignWaypointsAction` requires the exact group name and ordered waypoint entity names. A missing waypoint can leave orders unchanged. Watch the group complete its route and react in live play. Check navigation, crew, delayed activations and server load. Check [relations](lobby.md#faction-manager) for added sides or civilians.
- **Vehicle labels.** Use only supported variants. Edit the existing `RHS_GroupMaterialController` texture indices and randomization for deterministic numbers. Avoid duplicate controllers. Where appropriate align labels with the faction's callsign convention and check them on a remote client. Ignore the wiki's PS index instructions.
- **Storage.** For finite items inspect a plain editable storage prefab's inventory, actions, replication and sound. Use `SCR_UniversalInventoryStorageComponent` multi-slots with `InventoryStorageSlot`, item prefab and quantity. Inspect existing vehicle storage first. Use a configured arsenal only for deliberate category access with the intended supply policy. Verify capacity, limits and replicated removal.
- **Support.** Inspect available support-station prefabs, service components, range and supply costs. Verify each promised service with the actual vehicles on a client. Extra provider components need explicit dependency coverage. Treat wiki recipes for optional mods as version-specific.
- **Terrain cleanup.** Prefer avoiding conflicts through placement. For required removal, inspect current Lobby actions and the selected provider's actual radius and exclusions. Props around a removed building, such as crates and flower boxes, can be separate objects without a prefab name and stay floating in the air. Check bounding boxes, nested objects, protected landmarks, connected clients and navigation after removal. The historical zone deleter has reported vehicle-parenting failures. Keep vehicles out of its child hierarchy.
