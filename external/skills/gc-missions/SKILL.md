---
name: gc-missions
description: Design, author, test, review and submit Global Conflicts Arma Reforger missions. Route Reforger work in GC Website 2, Lobby, Tools, Units, Core and Workshop, including mod sync, to the correct project and branch. Use $reforger for generic modding.
---

# GC Missions

## Mission routing

Start with the current request. Read the relevant heading only. Follow links only to answer a current question. Topic guides never advance the workflow on their own. Reuse context until the task or evidence changes. Run helpers without loading their source unless debugging them.

| Request | Start here |
| --- | --- |
| Find a Reforger project or change ownership | [Project directory](references/projects.md#gc-project-directory). Use GC Website 2 for Reforger site work. Follow the owner's workflow and skip unrelated mission steps. |
| Quick pitches | [Player decisions](references/design.md#find-the-decision). For multiple pitches [vary the core decisions](references/design.md#keep-concepts-distinct). Stop at ideas. Skip map inputs, examples and build checks unless requested. |
| Plan a selected idea or new mission | [Design](references/design.md), relevant [balance and pacing](references/balance.md), then [PNG map and short plan](references/concept.md). Resume from the existing note when available. |
| Show the maker what a mission holds | [Planning maps](references/planning-map.md) of saved AI, patrols, vehicles, spawns, objectives and timings. Make them after the first complete placement and after placement changes, without being asked. For the maker only. |
| Build, port or revise | [Applicable standards](references/standards.md) for builds and gameplay changes. For routine edits go directly to the affected topic. Use [migration notes](references/sources.md) for ports. |
| Tune forces, assets, optics or pacing | [Balance](references/balance.md), relevant mode and shared checks only. |
| World, setup, AO, environment or radios | [World](references/lobby.md#world-setup), [AO](references/lobby.md#setup-and-ao), [time and weather](references/lobby.md#time-and-weather) or [radio presets](references/lobby.md#group-radio-presets). |
| Briefing or markers | For prose use [fog of war](assets/briefings/template.md#start-with-the-problem), the [outline](assets/briefings/template.md#copy-this-outline) and at most one example. For implementation use [fields](references/lobby.md#standard-gc-briefings), [audience](references/lobby.md#audience-and-verification) or [links](references/lobby.md#marker-links-and-live-checks). |
| ORBAT, gear, loadouts or GC Units | [Choose roles and equipment](references/content.md#roles-and-equipment). Before saving choose [shared or World](references/content.md#customize-only-where-needed). |
| Factions, slots, vehicles or AI | Choose [visually distinct teams (PID)](references/content.md#positive-identification). For setup use [faction manager](references/lobby.md#faction-manager) or [roster and placement](references/content.md). For population changes check the [active AI budget](references/balance.md#active-ai-budget). Show allocated vehicles on [squad headers](references/content.md#squad-vehicle-previews). |
| Replayability or AI reactions | [Player choices](references/dynamic.md#give-players-a-reason-to-adapt) or [scripted events](references/dynamic.md#scripted-events) when designing variation. |
| Objectives, events, timers, endings or parameters | [Mission logic](references/logic.md) or [commander and admin choices](references/logic.md#briefing-parameters). Keep events silent by default, including [admin and player notifications](references/logic.md#in-game-messages). |
| Sync, addons or downloads | [Branch sync](references/mods.md#sync-active-branches), [addon approval](references/mods.md#addon-approval) or [download comparison](references/mods.md#measure-what-players-would-add). |
| Test or export | [When to test](#when-to-test). A [header export](references/verification.md#save-and-register) ends at verified data. |
| Review a mission or PR | [Review](references/review.md). Read-only. Inspect existing evidence, report gaps locally. No sync, edits, launches, posts or submission unless requested. |
| Finish, push or submit | [Finalize](#when-to-test). Before upload [review the exact candidate](references/review.md#independent-pass), resolve blockers and [submit](references/submission.md#route-and-submit) only as authorized. |
| Propose a shared change | [Make the case](references/submission.md#decide-whether-a-shared-change-is-warranted). |

## When to test

This decides **when** to verify missions. Topic guides and $reforger describe **how**. Their Play, export and capture steps apply only when selected here. Completing a request, saving or reviewing a diff does not finalize a mission.

- **Iterate by default.** Inspect changed data and references. Batch edits. Use a targeted saved-file check for uncertain wiring or one compile check per coherent script change. Skip automatic exports, broad scans, editor launches and gameplay tests.
- **Focus when needed.** For a requested test, meaningful behavior change or unresolved runtime risk, identify the question and the observation that settles it. Use the cheapest adequate check, reuse a running session and stop when answered. Expand only for linked risks or broad integration changes. Capture only necessary views and relevant log lines.
- **Finalize** for a requested finished playable build, push or submission. Verify [mission data](references/verification.md#save-and-register) and cover the [dedicated pass](references/verification.md#dedicated-server-tool-pass) once across all applicable checks.

**Reuse by impact.** Compare the tested inputs with the candidate. Keep evidence for unchanged behavior, including across commits. Refresh generated data only if its inputs changed or are uncertain. Retest affected paths and dependents. At finalization repeat the full pass only for missing or unreliable baseline evidence or broad impact. Honor explicit test requests. Record what was reused, newly checked or still unknown. Never claim a rerun that did not happen.

## Reforger mission workflow

Before editing verify origin, branch, existing work, instructions and README. Preserve user edits. Use GC Missions Dev and [creator folders](references/standards.md#creator-folders) for new resources. [Sync](references/mods.md#sync-active-branches) before substantive build milestones or on request. Skip routine edits and read-only work.

Use $reforger for source research, scripts and live checks. Use Reforger MCP directly. Never use Computer Use or desktop-control substitutes. Follow [Workbench and cleanup](references/verification.md#workbench-and-cleanup) when using the editor or temporary test files.

**Local files.** Keep all non-Reforger mission work (notes, documents, references, drafts, scratch scripts, screenshots, logs and reports) under one local folder, `gc-reforger-missions/external/`. Use per-mission subfolders as useful. Before writing, ensure the Missions root `.gitignore` contains `/external/`, verify with `git check-ignore` and create the folder if absent. Never use Lobby's tracked `external/` for these files. Keep required game assets, metadata and catalogues in their native locations.

## Mission checks

Follow the maker's design intent. Honor explicit overrides of mission choices or checks for that mission and record tradeoffs. Mark skipped checks untested. An exception does not establish isolation, satisfy missing submission evidence, override repository requirements or authorize publishing, merging or deployment.

Choose assets for gameplay, using download size to break ties. Get [chat approval](references/mods.md#addon-approval) for unlisted addons. Check [scope](references/scope.md#mission-isolation) for assets and scripts. No shared patches, existing prefab overrides or optional compile-time dependencies. Prefer existing GC settings and events. For unsupported rules use an explicitly selected [GC_MissionScript subclass](references/logic.md#extension-boundary).

### Custom scripts

Apply this rule to custom runtime code, including scripted events and helpers. Built-in mission timers, delays and framework checks remain available.

> You are forbidden from doing unnecessary work. You should not be doing frame based or repeat timing work unless absolutely necessary. You need to use an event-driven system.
