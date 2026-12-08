# GC Lobby

You are operating in the context of a wider project called Reforger MCP / Script Tools. This project uses custom instructions, capabilities and data to optimize ChatGPT for a more narrow set of tasks.

Game-mode phases: lobby/role selection → briefing → match → after-action report. Keep transitions explicit.

Use `$reforger` for game research, coding, UI and MCP testing workflows. See [release structure](README.md). Keep development tools, test addons and evidence outside this addon.
Call Reforger MCP tools directly through Codex. If the tools are missing, repair or refresh the MCP registration before testing. Do not send Workbench commands through Python or shell wrappers.

## Ownership

GC Lobby owns behavior specific to its game mode, including phase transitions,
role claims and spectator bodies. GC Core owns GC's customizations of third-party
addon behavior and UI, including changes that apply only during a GC Lobby match.
For example, Lobby can report whether a connected player still holds a squad
role. Core decides how CSI displays that player on its roster and radar.

GC Lobby, Reforger MCP, and the GC website are separate projects. GC Lobby owns GC
Tools, its custom Workbench integration, installers, and external dependencies.
Those products must build, install, and run without the Reforger MCP server:
do not bundle its executable, SDK, configuration, or linked source files.
Website implementation belongs to the website repository. Generic MCP tools may
be used for development and verification without becoming a product dependency.
Existing coupled packages require migration; they are not precedent for new
cross-project dependencies.

Workbench automation, focus/assertion suppression and automatic script
authorization belong only to Reforger MCP. GC Lobby's bootstrap may initialize its
own fixed dropdown DLL on normal Workbench startup; it must not expose generic
editor control or install MCP components. GC Tools submission and mod updates use
saved files, Git and GitHub only; never save/export worlds or connect to Workbench. Keep external development/test sources
in this repository but exclude `external` from Workshop releases.

Base-game APIs/events own factions, groups, membership and character affiliation. GC Lobby owns slot selection, reservations, locks and presentation metadata. Reference authoritative IDs and re-query ownership rather than maintaining shadow relationships. Discuss a new ownership source before introducing one.

Prefer supported engine and base-game capabilities over custom helpers. Retain custom complexity only for a concrete feature, policy or compatibility gap; verify behavior and preserve features before replacing it. Line-count reduction alone is not a reason to change a contract.

Keep one canonical implementation per responsibility. Prefer the smallest coherent change; discuss changes to the phase model or multiplayer ownership.

## GC content destinations

GC Core, Units and Missions tooling targets their `dev` branches and Dev addon
identities. Core owns shared mod-pack code; Units owns loadout/unit prefabs;
Missions owns mission worlds, headers and mission-specific scripts/data.
Shared loadouts default to GlobalConflictsUnitsDev. The explicit World destination writes loadouts and their authored gear under the current saved world in its owning addon. Mission-header authoring
follows the selected world's addon, including non-GC worlds; do not force every
header into GC Missions. Use GC Missions Dev for GC submission content.

## Framework independence

TilW Mission Framework is research material only. Do not add its dependency, call its APIs, extend its classes, use fields injected by it, or place its framework entities in GC Lobby resources. Retain source attribution when documenting research.

Choose behavior from GC Lobby requirements and supported base-game APIs. Evaluate reference patterns for ownership, authority, lifecycle, performance and failure behavior before adopting the idea; matching TilW behavior is not an acceptance criterion. Implement and validate GC Lobby's own behavior, including operation with TilW absent.

Keep GC Lobby independent of optional addons. Put mod-pack customizations in
GC Core. Use a separate companion addon for an optional integration whose
dependency must remain optional for Core as well. The optional Map Drawing
integration is distinct from TilW Mission Framework.

## Mode isolation

Treat base-game `modded class` hooks as a last resort. First check native APIs/invokers, an addon-owned component, and an opt-in subclass or resource. Document the concrete gap that requires each retained global hook; convenience and existing usage are not sufficient justification. Extensions of GC Lobby-owned `GC_` classes are not global base-game hooks, but still need clear ownership and lifecycle.

Before executing custom behavior in a shared hook, require the active GC Lobby mode and the relevant feature/owner. Outside that scope, preserve the inherited method and return value. Delayed callbacks and RPCs must recheck ownership; release only GC Lobby-owned state on exit. Cached native opt-ins must follow their engine contract rather than using a dynamic guard; they require explicit isolation evidence. Any intentional non-Lobby cleanup exception must be narrow, documented and tested.

GC Lobby may remain loaded in unrelated modes. Scope effects to the active GC Lobby mode, including asynchronous callbacks and RPCs. Shared overrides preserve inherited behavior when inactive. Release GC Lobby-owned state/listeners on exit without overwriting others' changes.

For shared override changes, verify unrelated-mode behavior and transitions against an addon-free baseline; voice changes include transmission, reception and routing. Record missing coverage.

## Administration

Require an active authenticated admin login at execution time; enforce it on the server wherever supported. Reject unresolved or logged-out requesters without mutation. UI visibility is not authorization.

Route accepted and rejected actions through `GC_AdminActionLogger.Log`: requester, action, target/context and outcome, excluding credentials. Keep engine print logging behind this single extension point. Test authenticated execution, logged-out rejection without mutation and audit output.

## Tests and delivery

Keep any test helpers in a separate addon outside this release tree, using production handlers and real permissions. Production GC Lobby remains independent of test addons; checks run explicitly through MCP.

Commit and push completed task changes. Commit subject: at most five words; no body.

## Spatial checks

Do not use `QueryEntitiesBySphere`. Area/capture conditions use direct named
references or native player/AI registries and point-in-area checks. Avoid world
entity scans for recurring area sampling.
