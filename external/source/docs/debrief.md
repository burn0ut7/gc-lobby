# Debrief data and design

The overview answers three questions for each participating faction. What was
the result? How many goals did they finish? What happened in combat? Select
the faction for its tasks and combat breakdown, **Players** for an individual, or
**Activity log** for the sequence of engagements. Reviewing a mission and
voting for the next one remain separate actions.

## What counts

| Readout | Source and interpretation |
| --- | --- |
| Time and player count | The server freezes the Game interval before the phase clock resets. The globe counts starting human lives, including connected claims awaiting possession. It excludes AI, spectators and late arrivals. The vote uses its own deadline. |
| Result | Native end data, then authored requirements or objective scores, then eligible starting loss rates. See [mission settings and worked example](../../../scripts/Game/MissionFramework/README.md#objectives-and-results). |
| Objectives | Completed / revealed, excluding cancellations. A task worth three points still occupies one slot. The faction page shows individual outcomes, partial steps and resolution times. |
| Kills and deaths | Kills are confirmed enemy player and AI credits. Deaths count confirmed losses of playing characters and AI, including later lives. Team kills, accidents and deaths without a known opponent can make these totals differ. |
| Participants | Each human who deployed counts once per faction, even after rejoining or changing roles. AI count by deployed character, including reinforcements. A mixed force shows its split on the faction page. Factions with players come first. **AI only** requires at least one recorded AI and no human deployment. |
| Projectiles | All recorded match launches, grouped across weapons and magazines by projectile prefab. This includes thrown grenades, launcher rounds, rockets and occupied turrets. The muzzle and character callbacks share one launch per entity. Each type gets its own line, most used first. A pair of factions expands down together and the entire overview scrolls. |
| Assists, grenades and treatments | Player service records for the side. Assists include player and AI targets. Grenades count identified frag and smoke throws. Treatments count completed teammate bandages, tourniquets, saline and morphine. Multiple treatments can help one person. AI-only forces omit these fields. |
| Personal highlight | The selected player’s page can feature one contribution. Examples include a run of enemy kills within ten seconds in a single life, three teammate treatments, two repairs, three assists or a kill at 100 metres or more. These observations never affect the result. |

A **faction** opens with the result, starting losses, kills, deaths and
participants. The left column pairs objective outcomes with the full
projectile breakdown. The right column separates kills by target type,
splits mixed forces' deaths by player and AI, and shows combat and field
support records. Teammate treatments, assists, headshots, throws, records
for range and streak, and support figures come from players' assignments
on that side. AI-only sides show the enemy kill split and omit player
service figures. Each view has one scroll area for the whole breakdown.

The **Players** directory supports search by name or faction and sorting by
name, player kills, AI kills, assists or deaths. Selecting someone loads the
same view as **Your stats**. The top line gives time alive, enemy kills
(split by player and AI when both are present) and projectiles. Combat adds
assists, headshots, longest kill, best streak and grenades. Field support
covers teammate treatments, treatment of unconscious players, loaded
casualties, repairs and placed explosives. Survival and movement cover
deaths, incapacitations, time unconscious, sprint distance and time in vehicles.

Alive time includes time unconscious. Longest kill measures separation at
a credited hit and can include explosives. A missing distance is shown as a
dash. Sprint distance and vehicle time come from samples. A new assignment
adds to totals, while longest distance and streak retain the maximum.
[Service records](../../../README.md#combat-records-in-service-version-3)
also retain weapon-specific kills, vehicle credits, damage, aiming time and
other detail for history. The lobby needs no website lookup for this report.

## Activity and scope

- **Activity log** reads the server's existing combat buffers in reverse
  order. The mission view filters kills, team kills, damage and other
  deaths. The individual view separates damage dealt and received alongside
  kills and deaths. Event rows show game time, source, target, damage when
  applicable and the recorded cause. Affiliation follows the event or the
  assignment at that time.
- The buffers retain up to 4,096 mission events and 256 per person. The
  interface groups up to 60 events per page and indicates truncation.
- **Shame** groups incidents by player and victim. Both must be human players.
  A separate count for civilian players killed appears only when needed.
  Select a row to open the player's report. The [medical criteria](../../../scripts/Game/MissionFramework/README.md#shame)
  use the existing one-second movement sample, squad membership, line of sight,
  bandages, treatment state and the confirmed cause of death. These observations
  stay in the match and never change the result.
- Session history also has firing, phase and administrative data. Individual
  launches are summarized by projectile type. Administrative traffic, account
  identifiers, patient lists and replay data stay out of this display.
- A sealed mission result and starting-loss snapshot remain available with
  statistics collection disabled. The report uses the existing paced,
  owner-directed channel. It requests details by final roster index.
  The gameplay phase and task system never depend on opening a menu.

## Design references

| Reference | Application in GC Lobby |
| --- | --- |
| [GC Lobby proposal #25](https://github.com/burn0ut7/gc-lobby/pull/25) | The prototype linked outcomes to objectives and personnel. The report now opens directly and handles more than two factions. |
| [Squad 8.1 after-action report](https://www.joinsquad.com/updates/squad-8-1-release-notes) | Start at team scale and make individual contributions accessible on demand. |
| [World of Tanks battle results, pp. 38–40](https://worldoftanks.com/dcont/fb/wot_guide/world_of_tanks_game_manual_en_com_web_8_8.pdf#page=38) | Give the team, individual performance and the detailed record separate views. |
| [Battlefield 2042 scoreboard update](https://www.ea.com/en-gb/games/battlefield/battlefield-2042/news/battlefield-2042-update-notes-4-2-0) | Keep objective progress in a consistent position for easy comparison. |
| [Arma 3 debriefing](https://community.bistudio.com/wiki/Arma_3_Debriefing) | Use a concise mission ending and preserve the view of the operation. |
| [Reforger task system](https://community.bistudio.com/wiki/Arma_Reforger%3ATask_System_Usage) | Use native faction visibility, journal, map and progress. GC mission events supply the conditions and orders. |
| [Cambridge Dictionary on Pyrrhic victory](https://dictionary.cambridge.org/dictionary/english/pyrrhic-victory) | The winner's own losses make the victory costly. GC uses a configurable threshold and calls the corresponding opposing result Pyrrhic defeat. |
