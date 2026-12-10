//! Shared presentation policy for new events and for consumers classifying legacy detail.
//! Empty summary means full audit only. The original action, context and outcome remain in detail.
class GC_AdminAuditPresentation
{
	static const string FOCUSED_FILTER = "admin-visible";

	//------------------------------------------------------------------------------------------------
	static string Summary(string action, string context, string outcome)
	{
		string label = ActionLabel(action, context);
		if (label.IsEmpty())
			return "";

		string result = outcome;
		result.ToLower();
		if (action == "admin-tools" || action == "session-log")
		{
			if (result == "view opened")
				return label;
			return "";
		}
		if (result == "rejected-not-logged-in" || result == "rejected-admin-session" || result == "rejected-not-authenticated"
			|| result == "an active admin login is required." || result == "admin login required."
			|| result == "rejected: not authenticated" || result == "rejected: administrator access required.")
			return "Blocked admin action (" + action + ")";

		switch (action)
		{
			case "gear-spawn-batch":
				if (result == "completed")
					return label;
				break;
			case "gm-take-control":
				if (result == "applied")
					return "Game Master took control";
				break;
			case "player-kick":
				if (result == "dispatched-player-kick")
					return "Player kick requested";
				break;
			case "player-warn":
				if (result == "warning dispatched.")
					return "Player warning sent";
				break;
			case "gear-spawn":
				if (result.StartsWith("completed: "))
					return "Gear spawned";
				break;
			case "gear-create-crate":
				if (result == "completed")
					return "Gear crate created";
				break;
			case "vehicle-spawn":
				if (result == "#gc-vehicle_spawned")
					return "Vehicle spawned";
				break;
			case "teleport-result":
				if (!context.StartsWith("scope=") && result == "player teleported to the destination.")
					return "Player teleported";
				break;
			case "unstuck-result":
				if (result == "player moved to nearby clear ground.")
					return "Player moved to clear ground";
				break;
			case "teleport-group-result":
				if (PositiveCount(result, "teleported "))
					return "Group teleported";
				break;
			case "heal":
				if (PositiveCount(result, "healed ") || PositiveCount(result, "respawned ") || PositiveCount(result, "repaired "))
					return "Health restored";
				break;
			case "control-freeze":
			case "control-unfreeze":
			case "clothing-lock":
			case "clothing-allow":
				if (PositiveCount(result, " for "))
					return label;
				break;
			case "mission-ending":
				if (result.StartsWith("mission ending scheduled: "))
					return "Mission ending scheduled";
				break;
			case "mission-launch":
				if (result == "website-launch-accepted")
					return "Mission launch accepted";
				break;
			case "telemetry":
				if (result == "accepted")
				{
					if (context == "0" || context == "false")
						return "Telemetry recording disabled";
					if (context == "1" || context == "true")
						return "Telemetry recording enabled";
					return label;
				}
				break;
			case "slot-scope-purge":
				if (result.StartsWith("applied "))
					return "Slots purged";
				if (result.StartsWith("failed-purge "))
					return "Slot purge incomplete";
				break;
			case "slot-reservation":
				if (result == "reservation cleared." || result.StartsWith("slot reserved.") || PositiveCount(result, "cleared ")
					|| PositiveCount(result, "reserved "))
					return label;
				break;
			case "lottery-start":
				if (result == "started")
					return "Slot lottery started";
				break;
			case "map-plan":
				if (result.StartsWith("plan loaded.") || result.StartsWith("shared map cleared."))
					return label;
				break;
			default:
				if (action.StartsWith("boundary-"))
				{
					if (result.EndsWith(" applied.") || result.Contains(": added ") || result.StartsWith("stopped all boundaries:")
						|| result.StartsWith("mission ending cancelled.") || result == "mission ended." || result == "mission ending timer updated."
						|| result.StartsWith("announcement started for ") || result == "announcement timer stopped.")
						return label;
				}
				else if (result == "applied" || result.StartsWith("applied ") || result == "succeeded")
					return label;
		}
		return "";
	}

	//------------------------------------------------------------------------------------------------
	protected static string ActionLabel(string action, string context)
	{
		switch (action)
		{
			case "admin-login": return "Admin logged in";
			case "admin-tools": return "Admin tools opened";
			case "session-log": return "Admin log opened";
			case "gm-enter": return "Game Master opened";
			case "gm-teleport": return "Game Master teleported";
			case "gm-move": return "Game Master moved an entity";
			case "gm-spawn": return "Game Master spawned an entity";
			case "gm-heal": return "Game Master healed or repaired";
			case "gm-resupply": return "Game Master resupplied";
			case "gm-delete": return "Game Master deleted an entity";
			case "gm-take-control": return "Game Master control";
			case "player-kick": return "Player kick";
			case "player-ban": return "Player banned";
			case "player-unban": return "Player unbanned";
			case "player-warn": return "Player warning";
			case "gear-spawn": return "Gear spawn";
			case "gear-spawn-batch": return "Gear spawned";
			case "gear-create-crate": return "Gear crate creation";
			case "vehicle-spawn": return "Vehicle spawn";
			case "teleport":
			case "teleport-result": return "Player teleport";
			case "unstuck":
			case "unstuck-result": return "Unstuck player";
			case "teleport-group":
			case "teleport-group-result": return "Group teleport";
			case "heal": return "Heal or respawn";
			case "control-freeze": return "Player controls frozen";
			case "control-unfreeze": return "Player controls restored";
			case "clothing-lock": return "Clothing locked";
			case "clothing-allow": return "Clothing unlocked";
			case "voice-mute": return "Player voice mute changed";
			case "voice-priority": return "Voice priority changed";
			case "faction-unlock": return "Faction unlocked for player";
			case "faction-rules": return "Faction rules changed";
			case "advance-phase": return "Mission phase advanced";
			case "apply-parameters": return "Scenario parameters changed";
			case "mission-ending": return "Mission ending";
			case "mission-launch": return "Mission launch";
			case "telemetry": return "Telemetry recording changed";
			case "mission-freeze":
				if (!context.StartsWith("configure ") && context != "configure")
					return "Mission freeze changed";
				break;
			case "editor-playable": return "Editor playability changed";
			case "slot-make-playable": return "Unit made playable";
			case "slot-create": return "Slot created";
			case "slot-assign": return "Player assigned to slot";
			case "slot-lock": return "Slot locked";
			case "slot-group-lock":
			case "slot-faction-lock": return "Slot locks changed";
			case "slot-unlock":
				return "Slot unlocked";
			case "slot-scope-purge": return "Slot purge";
			case "slot-free": return "Slot vacated";
			case "slot-remove": return "Slot removed";
			case "slot-respawn-original":
			case "slot-respawn-current": return "Slot respawned";
			case "slot-force-entry": return "Slot entry forced";
			case "slot-heal-respawn": return "Slot healed or respawned";
			case "slot-reservation":
				if (!context.EndsWith(" operation=export"))
					return "Slot reservation changed";
				break;
			case "lottery-start": return "Slot lottery";
			case "boundary-enable":
			case "boundary-disable":
			case "boundary-end":
			case "boundary-extend":
			case "boundary-panic": return "Mission boundaries changed";
			case "boundary-ending-set":
			case "boundary-ending-extend":
			case "boundary-ending-cancel":
			case "boundary-ending-force": return "Mission ending changed";
			case "boundary-announce-start":
			case "boundary-announce-stop": return "Announcement timer changed";
			case "map-plan":
				if (context == "load")
					return "Shared map plan loaded";
				if (context == "clear")
					return "Shared map cleared";
				break;
		}
		return "";
	}

	//------------------------------------------------------------------------------------------------
	protected static bool PositiveCount(string text, string marker)
	{
		int start = text.IndexOf(marker);
		if (start < 0)
			return false;
		string tail = text.Substring(start + marker.Length(), text.Length() - start - marker.Length());
		int end = tail.IndexOf(" ");
		if (end <= 0)
			return false;
		return tail.Substring(0, end).ToInt() > 0;
	}
}
