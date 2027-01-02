# From idea to playable mission

Use this for a selected concept or a new build. Keep quick pitches short. Show the north-up PNG image inline. Keep the concise working note separately in the [local folder](../SKILL.md#reforger-mission-workflow). Keep both out of the addon, PR and player briefing. The maker can see secrets. Players only get their own [authorized view](lobby.md#marker-links-and-live-checks).

## Map the decision

1. Identify the actual world and revision. Use a verified local terrain export or a matching overhead map with known bounds. Show roads, buildings, terrain barriers, scale and north. Preserve aspect and coordinate orientation. Cross-check two recognizable features. Never invent geometry or assume a map label is a usable spawn.
2. Keep the image map-first. Use a small key, [recognizable starts](design.md#recognizable-starts), objectives and only essential geographic labels. Frame the [maneuver space](design.md#leave-room-to-maneuver). The crop is never an AO limit. Mark a choice or bottleneck when helpful. Keep routes optional. Distinguish estimates from measured distances. Terrain data alone cannot prove doors, traversability, night visibility or sightlines. List those gaps. If the source is missing, use a clearly labelled schematic until verified terrain is available.
3. In the accompanying text give the terrain source, proposed AO edges and estimated spawn travel by mode. Record the setting, force split, assets, decisions, outcomes and [real session budget](balance.md#pacing). Explain any deliberate disadvantage. Compare one consequential alternative when useful. Identify the first assumption to check and what would make you change the plan.

## PNG map helper

Use [concept_map.py](../scripts/concept_map.py) with a local metre-based X/Z detail JSON and an [editable example](../assets/concept/arland.json). Requires PyMuPDF to rasterize the drawing directly in memory. Never generate a PDF or send a document as the image. One possible source is an existing GC map export. If available, match the active terrain revision in `data/maps/active.json` to `<id>/<revision>/maps/<id>-detail.json`. No website, server or particular checkout is required. Use only permitted local data.

```text
python -B concept_map.py terrain-detail.json plan.json concept.png
```

Detail input uses `bounds` and `features` with flat alternating X,Z `points`. Roads, buildings, walls and water are polygons. Contours are lines with elevation in `kind`. Enable `island` only where closed zero contours trace the shore. For other coastlines supply water polygons or use another verified map.

Set `view` to west, south, east, north in metres. Set `grid` in metres. Each mark is [X, Z, radius, blue/red/objective, short label]. Letters follow array order. Optional place labels are [X, Z, text]. Use short key names. Keep coordinates, timings and prose in the note. Open the PNG to inspect clipping, clutter and placement. Use a fresh filename on revision.

## Carry it forward

For ongoing work reuse one short note. Keep agreed intent, decisions, assumptions, progress, blockers and the next step. Record verification against its revision or inputs, with gaps. On resume compare the note to the actual saved state. Refresh only material changes at milestones. Skip routine rewrites and duplicate checklists. Connect each mark to the planned entity or area, each result to its rule and priority, and each unknown to a focused check. Stop at the concept for a planning request. For an authorized build, continue without adding an approval gate. Once it is placed and saved, show the [planning maps](planning-map.md). Follow [when to test](../SKILL.md#when-to-test).
