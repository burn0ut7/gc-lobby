# Show the maker what you built

Labelled maps of the saved mission, plus one sheet with objectives, endings and timings. The maker sees what you placed and why, then asks for changes by label: "move G2 to the road bend". The [concept map](concept.md) shows an idea before the build. This one shows what the files hold.

**For the maker only.** The maps show enemy positions, routes and triggers. Never put them in the addon, a PR, a briefing or a player channel. If the maker will also play on a side, ask before showing the other side.

## When to make it

- After the first complete placement of a mission, without being asked.
- After a change to placements, routes, objectives, events or spawns, once per batch of edits.
- When the maker asks where something is or wants to review an existing mission.

Skip it for text, loadout or header edits. It reads saved files only, so save first. It needs no Workbench and is no proof that anything works in play.

## Make it

Requires Python with Pillow and numpy. Run [mission_map.py](../scripts/mission_map.py):

```text
python -B mission_map.py <mission>.ent --addons <Missions> <Units> <game addons> <Workshop addons> --out <Missions>/external/<mission>/map
```

`--addons` takes addon folders or folders that hold addons. Include the GC Missions checkout, GC Units, the game's own `addons` folder and the downloaded Workshop addons with the terrain and factions. List checkouts before packed copies. Use the [local folder](../SKILL.md#reforger-mission-workflow) for output.

It writes an overview, closer maps of crowded places, `<mission>_plan.png`, `<mission>_plan.md` and `plan.json`.

| Label | Shows |
| --- | --- |
| S | Player squads at their start |
| O | Objective areas. A yellow outline marks a unit or vehicle that decides the result |
| G, P, C | AI holding a position, AI with a route, single AI |
| R | AI and vehicles that arrive during the mission, with their trigger |
| V, W | Vehicles and emplaced weapons |
| T, I | Trigger areas and interactions |
| M | Map markers that players can see |

## Finish it by hand

Read the output and look at every image. Then edit `plan.json` and run again. Labels stay the same between runs, and a removed label is not reused.

- `extra`: sentences for behavior the files do not explain, such as custom scripts, timings and your reasons. Read the script before you describe it. Every entity listed as "not understood" needs a sentence here. Then add its name to `hide`.
- `names`: plain names by the key in square brackets in `<mission>_plan.md`. Example: `{"QRF_1": "Reaction force 1"}`.
- `notes`: a short remark by label. Example: `{"G2": "Moves to V5 after contact"}`.
- `views`: your own closer maps. Example: `[{"title": "The base", "bounds": [west, south, east, north], "notes": []}]`.
- `title`, `places` (`[x, z, "text"]`), `lines` (`{"points": [[x, z], ...], "color": [r, g, b]}`), `sides` (color by faction key) and `hide` (entity names to leave out).

Resolve each "Check these" line or tell the maker about it. A missing prefab usually means a missing addon folder, and then counts and sides can be wrong.

## Send it

Show the images in the chat with the plan sheet. Add a few sentences: how the mission should play, the choices you are least sure of and what you have not tested. Ask for changes by label. After changes, name the labels that moved and send only the maps that changed.

## Limits

- Routes are straight lines between waypoints. AI picks its own path.
- Rules in custom scripts are not read. Default values from a mission's parent prefabs are.
- Some terrains hold no readable roads and buildings, or are not installed. The map then shows relief or only a grid and says so. Never draw missing ground from memory.
- Heights, doors, sightlines and spawn safety still need a look in the editor.
