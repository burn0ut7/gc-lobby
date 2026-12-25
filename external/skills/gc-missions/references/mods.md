# Select, load and preview mission mods

Explore off-pack content freely. Compare the gameplay benefit with the additional download for the whole dependency chain, including custom loadouts. Keep distinctive assets that make the mission fun. Avoid pulling in a large provider for an incidental item with an equivalent already loaded. No fixed size cap applies. Shared pack changes remain a separate decision.

## Dependency isolation

1. Inspect the exact candidate diff, including every script module, shared configuration and startup path. Trace external symbols to base game or the declared GC Missions dependency chain. Check inheritance, modded classes, signatures, fields, casts, component lookups, constants and methods added by optional mods. For example, a direct reference to `GMS_FreeFallComponent` in a mission-only callback breaks compilation everywhere without its provider. Check for eager resource loads too.
2. Keep optional resources in the scenario and its runtime metadata. Prefer supported baseline APIs. Verify any dynamic lookup and calls with the provider present and absent. Avoid assumptions about addon order or manual defines. If direct types are unavoidable, redesign the interaction within the mission first. Do not routinely propose per-mission compatibility addons. Only consider one for a specific modpack or an exceptional mission under the [Mod scope](../SKILL.md#mod-scope) approval process. Never expand the shared pack to hide a compile failure.
3. For each candidate affecting scripts, manifests or shared startup, use Reforger MCP to verify the mounted GUIDs on a baseline with GC Missions and its declared dependency chain, excluding mission extras. Compile the candidate and load an unrelated baseline scenario. Inspect fresh script and resource diagnostics against the unchanged baseline. A metadata scan, clean Git merge or successful full-pack test alone cannot establish isolation.
4. Separately load the affected mission with its declared extras and exercise the integration. Record the revision, loaded sets, control scenario, diagnostics and mission result in the review or submission. Recheck affected results after changes. For batch merges verify the combined candidate too. Hold any candidate with missing evidence, unresolved symbols or new baseline failures and continue independent reviews.

## Load the correct content

1. Identify the intended player pack, actual server baseline and target game build. Record the exact Workshop GUID, provider version and dependency chain for each candidate. Check availability for the intended clients and dedicated server. Distinguish a published pack from a local Dev proposal. Compare by GUID, since titles can collide.
2. Follow `$reforger` to check Workbench identity. Use `workbench_project_context` with `scope=available` to find installed providers and `scope=loaded` to confirm the mounted ones. Page the results. Check project roots, source vs Workshop copies, conflicting release/Dev IDs, duplicate resource overrides and version drift. An installed or indexed resource may be inactive.
3. Start from the appropriate GC authoring project. If additional providers are needed, ensure they're installed in configured addon directories. Use `workbench_open_project` with the absolute project path and `addons` containing the needed extra IDs/GUIDs. This is a startup operation. If Workbench is running, preserve the project, worlds, authored work, settings and other required addons through the normal Reforger restart workflow. Verify actual mounted sources and clean compilation before placement. Restore the original context afterward. Do not add optional content to shared `addon.gproj` files just to make it available.
4. Author and save real references. For example, after placing an addon aircraft, inspect the saved layer, inherited prefab and required resources. Run Create Mission Data or Refresh metadata only. Verify the scanner traces that placement to its provider and dependencies. A provider can already be covered indirectly. Loading an addon for exploration alone does not make it a mission requirement.
5. Check runtime-only selections, optional variants and scripted spawns. Declare missing dynamic requirements under `m_GC_Catalog.m_aRequiredAddonIds`, refresh and verify again. Remove unused declarations when replacing an asset. Do not hand-copy the loaded editor mod list into `m_aRuntimeAddonIds`. Follow [verification](verification.md) for header and runtime checks.

## Measure what players would add

Use the current player-facing collection GUID and version agreed for the session, including its transitive dependencies. A cached Workshop manifest represents its installed revision only. Confirm currency before presenting a definitive comparison. A local Dev pack may already include proposed mods. A separate pack installed by some users does not make its mods part of the main pack.

Compute **extra mods = full mission requirements minus the player pack's complete addon set**. Deduplicate by GUID. Include extras inherited through another mod even if they never appear directly in the layer. Keep baseline-only server requirements separate. If an off-pack mission provider is also in the server baseline, disclose it and explain that overlap. Compare with the previous mission revision for additions and removals, but list all still-required extras.

From the Workbench addons directory, run a fresh scoped scanner check and use its printed report path with [preview_mods.py](../scripts/preview_mods.py). This example uses the locally installed GC Workshop collection. Replace it with the intended comparison pack as needed.

```powershell
$mission = 'Missions/Perfk/RaceDayRuha.conf'
$cache = Join-Path 'gc-reforger-missions/external' ('gc-preview-' + [guid]::NewGuid())
python -B gc-lobby/external/source/mission-launcher/bulk_mission_metadata.py --check --mission $mission --cache-dir $cache
if ($LASTEXITCODE -ne 0) { throw 'Resolve the scanner findings first' }
$report = (Get-Item "$cache/*/report.json").FullName
$pack = "$HOME/Documents/My Games/ArmaReforger/addons/GlobalConflictsWorkshop_6B8E05204D634FA9/addon.gproj"
python -B "gc-lobby/external/skills/gc-missions/scripts/preview_mods.py" "gc-reforger-missions/$mission" --report $report --pack $pack
```

Use the same `--workshop` directory for both commands if customized. The preview reads GC's `dependencyEvidence` and follows pack manifests through the installed Workshop cache. It uses `ServerData.json` and the matching version's local `meta` package size. Exit 1 means invalid inputs or stale evidence. Exit 2 flags incomplete comparison or unknown sizes. Resolve missing manifests and ambiguous IDs before asserting there are no extras. Confirm source-only dependencies and changed versions separately. Re-scan after changes, including new loadouts or merged submission content. A timestamp alone cannot prove freshness.

Report each package's size and the unique additional total for someone who has the comparison pack. Label unknowns and any partial sum. Distinguish full package size, measured transfer and cached updates. Surface large or uncertain costs early and explain what players gain.

## Server checks and PR preview

- Test the actual candidate header with the intended server baseline and mission dependencies only. Inspect the launch receipt, verified mounted GUIDs, missing resources, script errors, startup and performance versus a known working setup. Exercise the extra assets, including their delayed or conditional uses, on dedicated authority and remote clients. Check join, JIP, replication near the asset and end-of-mission behavior. Where possible test a client missing the extras in an isolated profile without deleting the user's cache.
- If a mod causes crashes, join failures, broken gameplay, repeated errors or unacceptable performance, isolate the provider, replace or remove it and repeat the scan and tests. A successful metadata scan says nothing about server stability. Disclose incomplete testing and never claim a safe launch without evidence.
- **Before submission** show the user the Markdown comparison plus tested versions, what each extra enables, download impact, actual server/client results and the distribution recommendation. This is a preview, not a new mandatory confirmation step. Redact local paths and sensitive data. Include the same information under **Extra mission mods** in the [mission PR description](submission.md). Include verified Workshop links when available. If none are extra, say so and identify the baseline. If comparison is incomplete, state the gaps explicitly. Verify the posted body after submission or update.
- Recommend **main pack** for broadly reusable content, **separate Workshop pack** for themed or occasional sets, or **Seeder mission** for pre-session downloads. Name any existing pack that already covers the extras. Ensure the proposed collection includes the necessary dependencies for Workshop updates, or verify the Seeder actually requests them and a new client can obtain them. A mission PR does not itself publish a collection or schedule a Seeder. Do not change shared packs or deploy anything solely to create the preview.
