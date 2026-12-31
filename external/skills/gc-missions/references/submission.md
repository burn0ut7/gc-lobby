# Shared changes and submission

## Decide whether a shared change is warranted

For existing Workshop content use [mod selection](mods.md). Before changing a shared mod or collection, check the owning project's branches, issues and PRs. Reuse existing fixes. Keep speculative ideas as notes. Document the case in the dependency PR.

1. **Need and impact.** State the concrete mission requirement or violated contract, affected players and scenarios, observed severity and why it matters now. Separate a regression from a new capability. A wiki mismatch is insufficient.
2. **Evidence.** Identify exact builds and providers. For a defect, give a minimal reproduction, expected vs observed behavior, log or live evidence, relevant code path and a control using a working example where possible. For a missing feature, demonstrate the failing use case and the boundary in the actual APIs or resources. Avoid inventing a failed test.
3. **Alternatives.** Show which existing prefab settings, events, conditions, flags, mission-local child assets and supported script hooks were evaluated. Explain each material shortcoming. If a local solution meets the need cleanly, use it.
4. **Ownership and scope.** Identify the correct repository, why a shared change is justified, users beyond this mission or the severity of a narrow defect, the smallest compatible fix, defaults and rollback. Account for multiplayer ownership, JIP, performance, old missions, unrelated modes and optional dependencies. Coordinate architectural or ownership changes with the project before implementation.
5. **Proof.** Add a focused regression check, compare before and after, test the mission and an unaffected control, and disclose outstanding risks. For shared behavior follow the [modpack compatibility check](#modpack-compatibility). Keep fixtures out of production addons. Attach the case and evidence to the dependency PR. If evidence is weak, defer the shared change and proceed with viable mission work.

For example, a delayed action firing immediately warrants checking the authored delay and active phase first. An objective needing persistent interaction credit can use a mission flag. Neither alone justifies changing Lobby. For normal shared Units contributions, explain why the variant belongs in the library, what existing options lack, and verify other consumers.

## Modpack compatibility

For shared Core or third-party behavior changes, verify the affected feature and an unrelated control on a dedicated server with the full intended GC modpack loaded. Record mounted versions, observations and gaps. Keep this separate from baseline isolation and ordinary mission testing with required dependencies only.

## Route and submit

Run or reuse the [independent review](review.md) for the exact final local candidate before GC Tools submission, push, PR creation or update. Apply the same gate to approval and merge on the remote revision. Prepare the [PR body](#mission-pr-body) locally and resolve omissions before uploading.

Read Missions `.github/pull_request_template.md`, Lobby `external/source/tools/Submission.md` and applicable AGENTS.md. Stay within the user's submission authorization. Reuse the [final branch check](mods.md#sync-active-branches) for up to an hour unless the branch or upstream changed.

Reuse [verified mission data](verification.md#save-and-register). Report header, player range, captured slots and verified addon count.

Require [dedicated gameplay evidence](verification.md#dedicated-server-tool-pass) for submission and merge. Apply [reuse by impact](../SKILL.md#when-to-test) across review, upload and merge. The upstream checkbox also allows Peer Tool, so verify the actual run. Hold if proof is missing or a major problem remains.

**Local-only boundary.** In Missions, `git ls-files -- external` must be empty. Check the staged diff and submission file list for stray working files. Never force-add, attach or upload local artifacts. Summarize relevant findings in the PR. Git ignores do not control Workshop packaging. Keep `external/` out of resource references and release staging, and verify its absence before publishing.

1. Verify the [upstream and target branch](projects.md#gc-project-directory). Always work and push directly on **main** for GC Lobby. Do not create Lobby branches or worktrees. For Missions, Units, Core and Workshop, use scoped branches and contributor forks targeting **dev** unless Gray requests a direct push. Never force push.
2. Review one mission world per PR, with its metadata, catalogue, assets and scripts. GC Tools includes **all saved, unignored changes** and can combine them with a pending submission. It cannot save or export the world. Inspect Units and Missions first. Use an isolated Git/GitHub workflow if necessary to exclude unrelated changes or target the correct base.
3. Fetch reviewer changes. Update only the matching open request. Resolve ambiguous requests before writing. After mission closure or merge start a fresh mission branch and PR. Check remote state before retrying a failed operation.
4. Submit required dependencies first. Verify each head, target, status and merge order. Resolve conflicting, changed or closed-unmerged dependencies and verify affected integrations against the merged candidate. Units submission can succeed independently of Missions.
5. Reuse the scanner report to show the [extra-mod preview](mods.md#server-checks-and-pr-preview) for the exact candidate before submission. Refresh if its inputs changed. Put it in the PR description along with **every related PR's full URL**, including merged work. GC Tools may add Units automatically. Use reviewer comments if there is no Dependencies field. Resolve missing required links before upload. Keep review URLs out of player-facing data.
6. Include the completed AI review in the PR body on creation or update. If GC Tools generates the body, reconcile it immediately after upload. Refresh the existing review section in place, preserving human edits. Verify the remote diff matches the reviewed candidate before binding the review to its head SHA. If it differs, mark the review stale and rerun before claiming readiness.
7. Read back the PR. Verify base, head, scope, [briefing tabs](#briefing-tabs), [review checklist and AI verdict](review.md#review-record), dedicated gameplay evidence, checks, links, script and prefab review, addon approvals and mod preview. Correct omissions while preserving reviewer edits. Return URLs, test gaps and remaining review or packaging steps. A PR does not publish the mission.

## Briefing tabs

Include the actual player text after Overview on every mission PR and refresh it on update. GC Tools generates this from the reviewed tree. For a manual PR run `python external/source/mission-launcher/mission_briefings.py "<candidate header.conf>"` from GC Lobby using the exact saved candidate. Replace only the marked block. Keep human notes outside it.

Check tab order, title, readers, phase limits, reveal conditions and marker targets against the [authored briefing](lobby.md#audience-and-verification). Include unassigned and hidden pages. Separately explain script-only text or visibility changes the saved preview misses. Flag gaps and verify affected views in play.

## Mission PR body

Use the current upstream template first. Preserve its exact checklist and add details like the following. Only check a box when the stated test actually passed. Explain partial, blocked and inapplicable tests.

```markdown
# Overview
<type> (<min>-<max>) <title> by <author> on <terrain>
<What changed, the experience, objectives and audience. Include the header path.>

<Insert the generated Briefing tabs block here.>

## Testing
- [ ] Briefing, map, slotting screen
- [ ] Setup timers / AO Limits
- [ ] Custom prefabs
- [ ] Key framework events and interactions (QRFs, etc)
- [ ] End conditions
- [ ] Playable in Dedicated Server Tool / Peer Tool

<Dedicated Server Tool run with tested revision, any intervening changes and why evidence still applies, world/header, build, runtime addons, player role, server GAME log excerpt or timestamp and observed client spawn and control.>
<Briefing and map observations per team, setup and AO, objective, result and AAR. Summarize custom behavior under load, fixes, retests, agreed exceptions and gaps.>

## Comments for the reviewer
<Reproduction steps, choices worth checking, exceptions and known limitations.>

<Insert the completed Mission review block from review.md here.>

### Script review
| File and status | Why needed | Function, trigger, authority and cleanup | Overrides or mods? Yes/No, targets and effects |
| --- | --- | --- | --- |

### Prefab review
| Path, GUID and status | Source or parent | Purpose and behavior changes | Overrides or mods? Yes/No and target |
| --- | --- | --- | --- |

<Isolation checks, outcomes and gaps. Replace each empty table with None.>

## Dependencies
<One full PR URL per related change, repository, reason, status and order, or None.>

### Extra mission mods
<Official GC Workshop version checked, unlisted GUIDs approved in chat for this mission and player download implications, or None.>
<Comparison pack, GUID and version. List every extra with title, Workshop GUID/link, tested version, direct or transitive reason and size. State None only after a complete comparison.>
<Combined additional size and unknowns. Dedicated test, client join and performance evidence.>
<Recommend main pack, separate pack or Seeder mission, with reason and any related PR URLs.>
```

If submission is outside the requested scope, keep the result local. For submission-ready work include the proposed PR body, actual known dependency URLs and precise remaining blockers.
