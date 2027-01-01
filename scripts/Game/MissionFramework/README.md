# Mission framework source

Start with the authored definitions, then follow their compiled forms into the runtime.

## Player triggers

Choose **Players** for human entry triggers. GC Lobby checks the connected controller's Playing state and live character on every sample. Spectators can watch an event but cannot start it by moving their camera or body. They contribute to neither side of an area, capture or faction share. Unconscious living players still count for presence. Interactions additionally require consciousness.

AI and mixed populations remain explicit options. Named targets can include vehicles, cargo and other objects. Spectator bodies are excluded even when named. Empty populations retain their ordinary comparison rules, so use **Inside, greater than 0** for an entry event. Custom player checks can reuse `GC_LobbyPlayerController.ResolvePlayingCharacter(players, playerId)`.

| Folder | Responsibility |
| --- | --- |
| `Events` | Mission events, random event groups and event options. |
| `Conditions` | Authored checks and their settings, including area targets and capture requirements. |
| `Actions` | Authored operations and their settings, including waypoint orders and respawn destinations. |
| `Flags` | Remembered mission flags and their options. Flag checks belong in `Conditions`; flag actions belong in `Actions`. |
| `Areas` | Passive polygon and radius entities placed in the world. Their authored checks live in `Conditions`. |
| `Interactions` | World interaction component and its native player use action. This is distinct from a mission event action. |
| `Runtime` | Compiled rules, evaluation, shared observations/trackers and execution support. These are not authoring choices. |

`GC_MissionScript.c` is the shared extension contract used by both custom script conditions and actions.

## Porting a teleport interaction

Replace TilW Mission Framework's `TILW_TeleportInteraction.et` with
`Prefabs/Logic/Mission/TeleportInteraction.et` at the interaction point.
Copy these values from the old user action to the new teleport component.

| TilW action field | GC teleport component field |
| --- | --- |
| Action Name | Action Name |
| Location Name | Destination Name (the existing world entity name) |
| Faction Keys | Factions (empty allows every faction) |
| Condition Flag | Required Flag (define the corresponding flag on the GC Lobby Manager) |

During Match, eligible players see the action if their faction is allowed.
A required flag disables the action until set. An empty Required Flag allows
use even when mission events are disabled. The prefab defaults to a two-metre
action context and a one-second hold. Copy mission-specific radius and duration
overrides in the Actions Manager. The server resolves the destination's current
origin on each use. The base-game teleport also moves an occupied vehicle if
the player activates the action from inside it.

## Play a timeline when a player enters an area

1. Put a named Radius Area or polygon on the approach. Allow for the one-second area check and the radius area's vertical distance.
2. Place a separate, uniquely named, always relevant anchor at the scene origin. Give it an RplComponent and a concrete mission subclass of `GC_MissionTimelineComponent`. Give the subclass a matching component class derived from `GC_MissionTimelineComponentClass`.
3. In the manager's mission events, add an Area Condition with Players selected and a Play Timeline Action. Set Timeline to the anchor name. Leave the default one-shot setting unless a new start should replace an earlier playback. The server accepts starts only during an active Match.
4. Implement `protected bool StartLocal(int elapsedMs)` and `protected void StopLocal()` on the mission component. Own a separate player per anchor. Bind to the anchor's origin. At zero start normally, including time-zero cues. For a positive offset, seek silently to the lesser of elapsed and duration, then resume only if time remains. Hold the final pose for a late arrival. Release props, sounds, emitters and callbacks on stop or failed start.
5. Test outside, inside, re-entry, late arrival and Match exit. The server replicates a revision and server timestamp. Each client renders locally. Early cues can be skipped in transit, so leave a lead-in before an important one-shot. Keep collision, gameplay consequences and subsequent rules on the server. The action reports acceptance of a start, independent of local rendering success.

## Objectives and results

On the mission's **GC Lobby Manager** component, enable mission events and
add an entry under **Objectives** for each faction task. A task is a goal,
and an event controls when that goal changes. Use **End Mission Action** to
end the match.

### Example — secure three crossings

1. Create an objective with ID `crossings`, faction `US`, title **Secure the
   crossings** and target **3**. Use an ID unique across all factions.
   Set **Required For Victory** if the crossings decide the mission.
2. For each bridge, put an **Objective Action** after the capture succeeds.
   Enter `crossings` and choose **Add progress** with one step. Make each
   capture count once. For recapturable bridges, **Set progress** to the
   current number held, including decreases.
3. To change orders after two captures, use **Objective Condition** with
   **At least this many steps** set to **2**. Choose **Rename** with
   **Secure the final bridge**. The journal adds **(2/3)** automatically.
4. At three steps the task completes. A second event can check **Completed**
   and reveal an extraction objective or run **End Mission Action**. Choose
   **Neutral** to let the objectives decide. Choose a specific faction result
   when the ending itself determines the winner.

A visible goal appears in its faction's briefing and in Reforger's task
list during the match. **Map Anchor** can name a world entity to mark its
position when revealed. A blank or missing anchor leaves a journal entry.
**Hidden** keeps a goal out of the plan and scoring until its first action.
An action can also supply a new title without changing the ID.

| Action | Effect |
| --- | --- |
| Reveal or Rename | Show a goal or change its title without changing progress. |
| Add progress | Apply a signed step count to an open goal. Steps stay between zero and the target. |
| Set progress | Set an absolute count. This can reverse a completion or reopen a failed task. |
| Complete or Fail | Resolve immediately. A failed goal earns no credit. |
| Cancel | Show a cancelled goal in the side's report and exclude it from scoring and totals. |
| Reopen | Reset any resolved goal to zero steps. |

**Objective Condition** checks completion, failure, cancellation or minimum
progress once per second. Use a stable ID of at most 64 characters, a title
of at most 128 characters and a target of 1–1,000 steps. Invalid and
duplicate IDs are ignored. Tasks from other systems are left alone.

### Deciding the result

The server freezes results at the transition from Game to Debrief. The report
does not end the game or overwrite the mission's native ending.

1. A manual admin result sets the exact grade for every registered faction
   as described below. For authored endings, a named victor defeats its
   hostile participants. A named loser implies a winner only in a clear duel.
2. On a neutral ending, each faction must complete **all** its revealed,
   uncancelled required goals to win. When both opposing sides have required
   goals, they draw if both succeed or both fall short. When only one side
   has requirements, the opponent receives the inverse result.
3. Otherwise, compare the percentage of each side's available objective
   points earned. **Weight** defaults to 1. Zero excludes a goal from points
   while preserving any requirement. **Partial Credit** awards unfinished
   steps proportionally. A completed two-point goal and a half-finished
   one-point goal with partial credit earn 2.5 of 3 points.
4. If neither side has points to play for, **Estimate From Losses** can
   compare the fraction of each starting force lost. This requires a mutual
   pair of opponents, two known starting strengths and at least one confirmed
   starting loss. Otherwise the result is **Inconclusive**.

A pair exists only when each side has exactly one participating enemy
according to native faction relations. With several enemies, the report
assesses each side's own required goals or compares its points to 50%.
The same 50% reference applies when only one side in a duel has points.
The unscored opponent then receives the inverse result.

### Tuning Result Rules

Leave **Result Rules** empty for these defaults. Adjust the settings per
mission when the scenario calls for different stakes.

| Setting | Default | Effect |
| --- | --- | --- |
| Draw Margin | 10 points | A gap of 10 percentage points or less is a draw for automatic comparisons. |
| Major Margin | 50 points | A decisive lead can earn Decisive victory and Decisive defeat. Must exceed Draw Margin. |
| Major Max Loss | 25% | A winner that lost more than this share of its starting force cannot earn a decisive victory. |
| Pyrrhic Loss | 70% | At or above this loss rate the winner gets Pyrrhic victory. Its paired opponent gets Pyrrhic defeat. All draws display as Draw, regardless of losses. Set to zero to disable these cost modifiers. |
| Loss Basis | Combined | Count starting players and AI together. Alternatives are players only, AI only, or players when present and AI otherwise. |
| Estimate From Losses | On | Allow the last-resort comparison for a neutral ending without scored goals. |

### Example — a match without objectives

For a neutral ending, the side that lost the smaller share of its starting
force has the lead. Each starting life counts once. Reinforcements and
repeat deaths appear under **Deaths** without inflating that share.
These examples use the defaults with 60 attackers and 20 defenders.

| Attackers lost | Defenders lost | Attacker result | Defender result |
| --- | --- | --- | --- |
| 12 of 60 (20%) | 4 of 20 (20%) | Draw | Draw |
| 18 of 60 (30%) | 12 of 20 (60%) | Victory | Defeat |
| 6 of 60 (10%) | 14 of 20 (70%) | Decisive victory | Decisive defeat |
| 42 of 60 (70%) | 18 of 20 (90%) | Pyrrhic victory | Pyrrhic defeat |

**Pyrrhic defeat** means the losing side made victory costly for its opponent.

An explicit mission decision still picks the winner. For example, if the
attackers lose 42 of 60 and win by extracting a convoy, they get a Pyrrhic
victory even if the defenders lose nobody. Turning off **Estimate From Losses**
disables the automatic comparison for neutral endings. Declared wins still
use the loss rates to set their grade. If there is no comparable opponent,
a declared winner uses the share of its starting force that survived.
A winner with unknown starting strength gets a plain victory. A single
force’s survival cannot decide an otherwise neutral mission.

## Ending options

**End Mission Action > Countdown Seconds** sets the time between an ending and the debrief. The default is 120. Admins can still adjust, cancel or force the ending.

During a match, open **Admin > End match > Manual result**. Select the
result for one registered faction, then start or replace the countdown.
The server applies the matching grade to every other registered faction.

| Selection | All other factions |
| --- | --- |
| Decisive victory | Decisive defeat |
| Victory | Defeat |
| Pyrrhic victory | Pyrrhic defeat |
| Draw (no faction needed) | Draw |
| Decisive defeat | Decisive victory |
| Defeat | Victory |
| Pyrrhic defeat | Pyrrhic victory |

Manual results bypass objective and loss grading. Cancelling the countdown
discards the ruling. Toggle **Manual result** off to use the usual mission
endings. With collection enabled, mission history includes the final
`winningFactions`, `outcomeLabel` and a `factionResults` object keyed by
faction, so the website can display the same results as the debrief.

### Shame

The Lobby game mode includes `GC_IncidentReportComponent`. Leave **Title**
empty for **Shame**. Only incidents between human players appear here. AI
remain in the combat log and faction statistics. **Civilian Faction**
defaults to `CIV`. Clear it to omit the separate count of civilian players
killed. The page shows an unavailable state when match statistics are off.

**Team damage** totals recorded friendly hits in engine damage units.
**Team kills** counts kills of players in your own or an allied faction,
including delayed deaths attributed to your hit. Killing a player in the
configured civilian faction from another faction counts only under
**Civilians killed**, even if the factions are friendly.
**Left untreated** records squadmates within 8 m when a player goes
unconscious. They must be conscious, on foot, not bleeding and carrying a
bandage. At least 15 seconds later, the casualty must bleed out or select
Respawn while still unconscious and bleeding. Only the original helpers
who are still eligible in the same squad and more than 12 m away at death
can be listed. Recovery, recorded care or a new hit cancels the case.
The server checks positions only at those two events. It cannot tell
whether someone saw the casualty, how long they stayed or why they left.

## Finding the execution path

### Area Control and the capture HUD

Add an **Area Control Condition** for each faction that can capture a named
area. A condition passes once its faction completes capture and stays true
until that faction loses control. Living players count by default. A faction
needs more people inside than all other counted factions combined. A tie
or empty area holds progress. Set **Who** and **Ignored Factions** under
Advanced to change the population.

In both modes, neutralization removes five seconds of capture progress per
second, including partial captures. Checks run once per second.

- **A. Independent** is the existing default. Each condition keeps its timer.
  When an opponent advances, one side can gain progress while the other loses
  it. One HUD card shows both fills.
- **B. Tug of War** applies to the whole area when enabled on any of its Area
  Control conditions. Only one faction can have progress. A challenger first
  pushes the current side to neutral, then starts capturing from the center.
  With 30 seconds per side, a full takeover takes 6 seconds to neutralize
  and 30 seconds to capture. Zero is instant.
  A majority must belong to a configured side to move the bar. Otherwise
  progress holds. All participating conditions must use the same population
  filters and one duration per faction. Incompatible settings log an error
  and those conditions cannot pass.

One faction uses ordinary timing and a full-width empty-to-full bar. Two
factions keep fixed ends. With more teams, the HUD follows the current push
and the side being displaced. Each area occupies one card. Up to three cards
appear at once and additional areas rotate every five seconds. The arrow
shows movement and **CONTESTED** marks a pause. The HUD shows no player counts.

Set **Show Progress** under Area Control > Advanced or Area Condition > Capture.
**Inside capture area** is the default and uses the live player's position
even for AI or object objectives. **Everyone** includes spectators. **No one**
hides that check. Use the same setting on both sides for a shared audience.
These settings affect only the HUD. **Messages > Factions** filters text
notices independently. **Messages > Location** supplies a display name.
Leave Messages unset for no text notices.

Area-reference fields use the string-compatible `GC_AreaName` type with a normal
`UIWidgets.Auto` attribute. The Workbench DLL registers that type once with
`GC_AreaChoices`; components do not configure their own dropdowns or provider
markers. Scalar fields receive identity-based selection, including unnamed areas.
The provider enumerates editor entities on opening/focus and uses the runtime's
shared shape predicate: radius areas and closed polygon subclasses, including
setup zones and AO limits. Browsing never renames areas; selecting an unnamed
area assigns its name and the reference in one undoable editor action.

- `Events/GC_Event.c` describes events and random groups.
- `Conditions/GC_ConditionBase.c` and `Actions/GC_ActionBase.c` define authored contracts.
- `Runtime/GC_CompiledMissionRule.c` and `Runtime/GC_RuleCondition.c` hold compiled representations.
- `Runtime/GC_MissionRuleEngine.c` evaluates and dispatches them.
- `Runtime/GC_FrameworkModeActions.c` implements manager-owned execution.

Some files contain several related types: `Actions/GC_FrameworkActions.c` holds flag, event-control, message, random-reset, end-mission and respawn-ticket actions; `Conditions/GC_NumberConditions.c` holds count comparisons. Search by class name when following a serialized type.

Place new code with its responsibility. Keep authored settings beside their condition/action and shared execution state in `Runtime`; avoid a generic helpers folder. Folder changes do not rename serialized classes, fields or callback contracts. Keep tests and development evidence outside this release addon.

## Spectator respawn countdown

Lobby shows the next known respawn only to eligible casualties on the spectator screen. It sends the selected owner a server deadline and the faction balance when those values change. Clients count down locally. Living players, spectators without a claimed dead slot and casualties outside the available tickets or wave cap see neither value.

Ticketed waves use the server's death order, oldest first, across the selected factions. Each faction has its own ticket pool. Only successful wave spawns spend tickets. Individual and aligned faction policies reserve their ticket at admission, so their counter shows the unreserved balance and may read zero on the final admitted life. Unticketed waves omit the balance. A capped random unticketed draw has no guaranteed recipients in advance.

Scheduled Respawn Wave actions and delayed faction policies supply their own deadlines. For a custom server clock call `manager.GC_AnnounceRespawnWave(faction, secondsUntilWave, maximumPlayers, useTickets)` when setting or replacing the next deadline. The defaults are unlimited players and ticket use. Pass zero seconds to cancel. Use the same cap and ticket policy when calling `GC_QueueRespawnWave` at the deadline. An announcement only updates the display. It never schedules gameplay, grants a ticket or changes the mission clock.

## Briefing parameters

Add definitions to the game mode's **Parameters** list. The US/USSR template
includes `budget`, `interval`, `callsign`, `orders` and `roe` for each side.
Keys are optional for display and unique within a faction when supplied.
Players can inspect both sides by default. **Hide From Other Factions** limits
a setting to its owner, authenticated admins and any explicitly listed viewers.
Existing visibility lists take effect only when hiding is enabled. Authored
labels, defaults and option data ship with the mission. Keep secrets out of
those fields. Private choices use owner RPCs and the shared join snapshot
contains their authored defaults.

The current CO can edit their faction before the briefing deadline (120 seconds
by default). Match start locks earlier. Admins can override either side until
postgame. Apply submits all changed rows together, including other tabs.
The server rejects stale, duplicate, invalid and unauthorized changes atomically.

### Mission-wide admin settings

Enable **Admin Only** (`m_bAdminOnly`, off by default) for a mission-wide rule.
Give it a nonempty **Parameter Key** unique across the entire catalog, leave
**Owner Faction Key** and **Visible Faction Keys** empty and use effect **NONE**.
Faction keys for ordinary parameters remain scoped to their owner. A collision
with an admin key or a faction respawn binding on an admin rule invalidates the catalog.

An authenticated admin can open **Preview → Parameters → Mission** without
taking a slot and can adjust the same rules in Briefing until Match starts.
Apply or revert a draft before switching between Mission and a faction. The
server rejects mixed submissions. Faction permissions and deadlines still
apply, including admin overrides during Match.

On the server, read a detached value with `manager.GC_ReadAdminParameter("night")`.
Check for null and the expected type before using it. Faction reads never resolve
mission-wide keys. The usual change scripts and events run after a successful
commit. Non-admin snapshots carry the authored defaults for these settings.

### Role gear during setup

During setup, eligible players see a personal gear list when they open
**Inventory**. Select a row to take one item or drag it to a compatible slot.
Click carried gear, press F7 over it or drag it back to the list to return it.
The number on the right shows how many are available. Returning gear keeps
the actual item, including contents. Occupied equipment slots must be freed
before issuing a replacement. Forced clothing rules still apply.

The selection window runs during Match. Ground drops and transfers to other
players or containers stay locked even with Inventory closed. At expiry,
players keep the gear they are carrying and normal inventory resumes.

1. Add **GC_RoleGearComponent** to a playable character prefab. In its
   Attributes, expand **Whitelist → Items**. Each entry takes a portable
   item prefab and a limit of 1 to 100. The same prefab can serve any
   number of slots. A child character can override the inherited whitelist.
2. In offline Workbench, open the Gear catalogue on your own character
   and press **F6** for **Save / Load**. Ordinary inventory and the timed
   role gear list do not offer file access. Equip at least one item before
   saving the current kit. Choose **Current gear**
   for the character you are wearing or select a saved character. Select
   **Role gear** beside the role icon. The inventory catalogue's **Role
   gear** button also opens this editor. The selected character stays in
   view between two gear panes. Search **All gear** on the left
   for an item marked **+**. Select it and set a limit. The item appears
   under **Role gear** on the right. Each pane has its own search, mod
   filter, category buttons and pages. Select an item on either side to
   change the limit. Zero removes the choice. **Back** restores the
   character list and keeps the draft. **Reset** twice restores the saved
   list.

   - **Save loadout** saves the character and any edited list together.
     Choose the name, destination and branch on the character screen
     before opening **Role gear** or after returning with **Back**.
     When editing another saved character's list, its starting kit is
     preserved. **Current gear** uses the items you are wearing.
   - **Save list** twice updates only the original character's whitelist.
     Keep its name and destination unchanged for this action.
   - Right-click a character or use **Actions …** for **Role gear**,
     **Inherent**, **Duplicate** and **Add variant**. The available
     actions follow the selection. Save or reset a draft before selecting
     another character. A child follows its parent's whitelist until you
     override that list. An empty override clears inherited choices.
3. To enable or disable the role, put an admin-only Boolean parameter's
   key in **Parameter Key** on the component. Use required value `1`
   (enabled) or `0` (disabled). A blank key is unconditional. A missing key
   fails closed. Enable **Faction Parameter** for a setting controlled by
   the player's own side. Selections use option keys. Other types use
   the normalized parameter value.
4. To offer optional groups on that same character, add entries to
   **Options**. Each has its own parameter test and items. The top-level
   switch applies to the entire component. The visual editor changes the
   primary whitelist and preserves these additional groups and switches.
5. Leave the Lobby manager's **Role Gear Seconds** at zero to follow each
   player's active GC Setup Zone. A positive number up to 3600 gives all
   eligible players a common deadline measured from Match start. Late
   joiners get the remaining time. Characters without the component keep
   normal inventory.
6. Save the character and world, then refresh **GC Create Mission Data**.
   Mission scanning follows the character's registered item references,
   including items gated by a switch that defaults off. Verify the mission's
   mod preview before distribution. No separate list files are required.

For example, add M67 grenades to a Security character's whitelist.
Set the M67 limit in Security to 5. A player starting with two sees **X3**.
Returning one changes that to **X4**. The next withdrawal retrieves the
returned grenade. Starting gear outside the lists can be returned and
retrieved, with no extra copies. Existing quantities above a configured
limit are preserved. Failed placements cost nothing. Reopening does not
reset stock. Matching rules combine, with the lowest applicable limit per
prefab. A different variant is a separate prefab. The server checks the
live slot, body, faction, parameter revision and timer for each request.

### Choose an input

| Definition | Player control | Author settings |
| --- | --- | --- |
| Boolean | On/off toggle | Default state |
| Integer | Numeric entry, stepper or slider | Minimum, maximum and step |
| Float | Numeric entry, stepper or slider | Range, step and decimal places |
| String | Single-line text | Default and maximum length up to 256 |
| Selection | Dropdown or previous/next buttons | Stable option keys, labels and default key |

Use **Cycle Options** for short lists with compact labels. Keep the dropdown
for longer choices. Choose enough decimal places to distinguish adjacent
steps. The template uses a stepper for individual tickets and a slider for
the 0–60 minute wave interval. Changing the presentation keeps the same
typed value, validation and script key.

### Use a parameter in an event

1. Add **Parameter Condition** to an event. For example, choose faction `US`,
   key `budget`, comparison **At least**, and numeric value `1`.
2. Choose the event's normal phase and trigger. To also check it immediately
   after an edit, set **On Change Event** on the parameter to that top-level
   event name. Multiple edits targeting it in one batch request one check.
   The normal event conditions, chance, delays and limits still apply.
3. Add the desired actions to the event. Use a match-start event for initial
   defaults or for choices committed before match-only rules become active.

Use Numeric Value for integers and floats. Value matches exact text, lowercase
`true` or `false`, or a selection's key. A missing key or an ordered comparison
on text makes the condition unavailable, including inside a None group.

### Use a parameter in compiled scripts

Assign a `GC_MissionScript` subclass to **On Change Script** for a per-input
callback. A custom script condition can read the same values. For example,
this read-only check uses the template's selection key.

```c
[BaseContainerProps()]
class Example_AsBriefed : GC_MissionScript
{
	override bool Run(GC_LobbyManager manager)
	{
		GC_LobbyParameterValue choice = manager.GC_ReadParameter("US", "roe");
		return choice && choice.GetType() == GC_ELobbyParameterType.SELECTION
			&& choice.GetSelectionKey() == "briefing";
	}
}
```

Reads return detached server values. The other getters are `GetBoolValue()`,
`GetIntValue()`, `GetFloatValue()` and `GetStringValue()`. Treat player text
as data. A change script runs after commit while the framework is active.
Its return value cannot veto the edit. Scripts run before named event checks.
For old and new values, subscribe to the manager's server-only
`m_OnParameterCommitted(definition, previous, current, playerId)` invoker
and remove the listener on teardown. Defaults and client snapshots do not
fire change callbacks.
