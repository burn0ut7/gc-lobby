# GC mission standards

## Required design baseline

Apply relevant defaults. Explain narrow departures for the brief or a deliberate gameplay goal. Preserve meaningful choices for each side.

- **Gameplay.** Connect [setting and objectives](design.md#set-the-scene) to player decisions. Use [balance and pacing](balance.md) as guides. Explain what each side can influence even in a deliberate last stand.
- **Roster.** Match [organization and kit](content.md#roles-and-equipment) to the era, task and intended gameplay. Reuse GC Units and keep mission-specific changes local.
- **Assets.** Keep distinctive content that improves play. Compare [mission footprint and player downloads](mods.md#measure-what-players-would-add) for equally good alternatives.
- **Map and setup.** Anchor each group at a [recognizable start](design.md#recognizable-starts). Create a black, auto-framed AO and timed setup zones. Choose duration and restrictions to fit each side. Verify that spawn footprints, intended routes and objectives work within those limits. See [setup and AO](lobby.md#setup-and-ao).
- **Briefing.** Follow the [standard GC briefing](lobby.md#standard-gc-briefings). Give unassigned players a short mission description under Summary. Give each side scannable orders, a reason to act and credible intelligence. Apply the same fog of war to prose, links and map markers. Preserve reconnaissance and command decisions. Verify the remaining claims against the mission.
- **AI.** Check the [active AI budget](balance.md#active-ai-budget). Give each group a purpose. Use [static sentries](content.md#static-ai-sentries) for specific posts and Defend for an area. Check relevant behavior during the [appropriate pass](../SKILL.md#when-to-test).
- **Replayability.** Preserve the premise while making a [second plan](design.md#play-it-again) worthwhile. For variable missions [check extreme combinations](dynamic.md#review-the-extremes).
- **Debrief.** Give each side [trackable Lobby objectives](logic.md#assign-objectives-for-the-debrief) for its actual orders wherever possible. Preserve the intended win rules and fog of war.
- **Endings.** Give players a concrete objective beyond kill counts, a mission deadline and appropriate casualty limits. Define the result for each path and which wins if they coincide. Use Lobby's End Mission action with its standard two-minute countdown. See [endings](logic.md#ending-the-mission).

## Creator folders

Put new GC Missions content under the creator's name. Use their existing spelling and capitalization as the first folder after the required resource or script module root, before the mission name. Confirm the creator if unclear.

- Use `worlds/<Author>/<Name>/<Name>.ent`, `Missions/<Author>/<Name>.conf` and `Scripts/Game/<Author>/<Name>/*.c`. Keep `<Name>_Layers/` beside the world.
- Keep one-off prefabs under `worlds/<Author>/<Name>/Prefabs/`. Use **Save to → World** for mission-only loadouts and their gear. Keep generated companions with their resources.
- Apply the creator rule to configs, previews and other mission assets. Shared GC Units content follows its faction and unit folders. Preserve existing paths and identities unless a migration is requested.

## Project and review

Workbench checkouts normally live under `~/Documents/My Games/ArmaReforgerWorkbench/addons`. Check active mounts, manifests, branches and existing edits. Keep Dev and release identities separate.

Check [project ownership and branch targets](projects.md#gc-project-directory). Keep the full Workshop collection out of the server baseline.

| Checkout | Dev GUID | Mod |
| --- | --- | --- |
| `gc-reforger-workshop` | `6B8E05204D634FA9` | GC Workshop |
| `gc-reforger-missions` | `62D55563549DA97C` | GC Missions |
| `gc-reforger-units` | `6156F2F771D5D73E` | GC Units |
| `gc-reforger-core` | `623555110E2B2CA1` | GC Core |
| `gc-lobby` | `6A115D5DFF7ED870` | GC Lobby |

- Preserve author credit and valid resource identities. Check agreement before redesigning someone else's work. Use PascalCase filenames without type or count.
- Use a concise title within the wiki's 50-character budget. Fill structured type and min/max fields. Keep compatible legacy names. Use `TVT (24-48) Last Bastion` style in submissions.
- Keep global overrides, generated navmesh dumps and test tooling out of missions. Use current GC equivalents for legacy PS and TilW features. Consult [wiki sources and migration notes](sources.md) when porting or checking historical guidance.
- Reuse art where possible. For previews use a licensed, compressed 1920 × 1080 JPG, To sRGB, with the subject in the central 1152 × 360. Reuse one EDDS for voting and loading when suitable. Check both crops, clarity and file sizes. Retain required imports and sources. Keep oversized masters outside the release. Check [Workshop terms](https://reforger.armaplatform.com/workshop-terms), rights and attribution. Avoid prohibited symbols, explicit extremist or atrocity depictions and direct recreations of ongoing conflicts.
