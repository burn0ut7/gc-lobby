//! Current authoring catalog: related operations share one action. Older action types require migration.
[BaseContainerProps(), BaseContainerCustomStringTitleField("Flag Action")]
class GC_FlagAction : GC_ActionBase
{
	[Attribute("", UIWidgets.Auto, "Exact name in Mission Flags.")]
	GC_MissionFlagName m_sFlagName;
	[Attribute("0", UIWidgets.ComboBox, "Call checks the flag's conditions and repeatability. All other operations edit its remembered count directly. Zero means false; a positive count means true. Reset does not reset mission events.", enums: {ParamEnum("Call", "0"), ParamEnum("Set count", "1"), ParamEnum("Add", "2"), ParamEnum("Subtract", "3"), ParamEnum("Reset to zero", "4"), ParamEnum("Restore starting count", "5")})]
	int m_iOperation;
	[Attribute("1", UIWidgets.SpinBox, "Amount for Set count, Add or Subtract only. Call always adds one when accepted. Subtract stops at zero. Reset and Restore use no amount.", "0 1000000 1")]
	int m_iAmount;

	//------------------------------------------------------------------------------------------------
	override GC_RuleAction BuildAction()
	{
		GC_RuleAction action = new GC_RuleAction();
		action.m_eDo = GC_ERuleAction.FLAG_CONTROL;
		action.m_sTextOrName = m_sFlagName;
		action.m_iOperation = m_iOperation;
		action.m_iAmount = m_iAmount;
		return action;
	}
}

[BaseContainerProps(), BaseContainerCustomStringTitleField("Flag Sampling Action")]
class GC_FlagSamplingAction : GC_ActionBase
{
	[Attribute("", UIWidgets.Auto, "Unique flag names in the draw pool.")]
	ref array<string> m_aFlags;
	[Attribute("1", UIWidgets.SpinBox, "Number of draws.", "1 256 1")]
	int m_iDrawCount;
	[Attribute("0", UIWidgets.CheckBox, "Allow repeated draws of the same flag. A repeated draw still enables the flag once.")]
	bool m_bWithReplacement;

	override GC_RuleAction BuildAction()
	{
		GC_RuleAction action = new GC_RuleAction();
		action.m_eDo = GC_ERuleAction.SELECT_FLAGS;
		action.m_aFlagNames = {};
		if (m_aFlags)
			action.m_aFlagNames.Copy(m_aFlags);
		action.m_iSelectionCount = m_iDrawCount;
		action.m_bSelectWithReplacement = m_bWithReplacement;
		return action;
	}
}

[BaseContainerProps(), BaseContainerCustomStringTitleField("Event Action")]
class GC_EventControlAction : GC_ActionBase
{
	[Attribute("", UIWidgets.Auto, "Name of the mission event or random event group to control. All event operations use this same name. A child event must still be selected by its group; Check now cannot run a child directly.")]
	GC_MissionEventName m_sEventName;
	[Attribute("0", UIWidgets.ComboBox, "Enable permits future checks. Disable and Reset cancel a pending event delay. Check now uses normal conditions. Rearm enables a regular event and checks its conditions. Run directly skips conditions and chance. Run again also permits a previous run or disable. The latter three operations apply in Match to top-level regular events with individual action delays.", enums: {ParamEnum("Enable", "0"), ParamEnum("Disable", "1"), ParamEnum("Reset", "2"), ParamEnum("Check now", "3"), ParamEnum("Rearm and check", "4"), ParamEnum("Run directly", "5"), ParamEnum("Run again", "6")})]
	int m_iOperation;

	//------------------------------------------------------------------------------------------------
	override GC_RuleAction BuildAction()
	{
		GC_RuleAction action = new GC_RuleAction();
		action.m_eDo = GC_ERuleAction.EVENT_CONTROL;
		action.m_sTextOrName = m_sEventName;
		action.m_iOperation = m_iOperation;
		return action;
	}
}

[BaseContainerProps(), BaseContainerCustomStringTitleField("Message Action")]
class GC_MessageAction : GC_ActionBase
{
	[Attribute("0", UIWidgets.ComboBox, "Players: notify everyone or the selected factions. Admins only: notify currently logged-in admins, regardless of faction. Server log: write the message to the server/Workbench log without a popup; Title, Factions and Warning are unused.", enums: {ParamEnum("Players", "0"), ParamEnum("Admins only", "1"), ParamEnum("Server log", "2")})]
	int m_iDelivery;
	[Attribute("", UIWidgets.EditBox, "Popup heading, up to 80 characters. Empty uses Mission or Admin according to delivery, with Warning added when checked. Unused for Server log.")]
	string m_sTitle;
	[Attribute("", UIWidgets.EditBox, "Text to deliver. Popups allow up to 512 characters and wait their turn in the shared notification stack. Joining or logging in later does not replay messages. Server log writes text without a popup.")]
	string m_sMessage;
	[Attribute("", UIWidgets.Auto, "For Players delivery only: faction keys receiving the message. Empty means everyone, including spectators. Multiple matching factions never send a player duplicate messages.")]
	ref array<FactionKey> m_aFactions;
	[Attribute("0", UIWidgets.CheckBox, "Use the warning icon, color and sound for Players or Admins only. Your Title stays the same; an empty title becomes Mission Warning or Admin Warning. Unused for Server log.")]
	bool m_bWarning;

	//------------------------------------------------------------------------------------------------
	override GC_RuleAction BuildAction()
	{
		GC_RuleAction action = new GC_RuleAction();
		action.m_eDo = GC_ERuleAction.MISSION_MESSAGE;
		action.m_iOperation = m_iDelivery;
		action.m_sMessageTitle = m_sTitle;
		action.m_sMessageTitle.Replace("\r", " ");
		action.m_sMessageTitle.Replace("\n", " ");
		action.m_sMessageTitle.Replace("\t", " ");
		action.m_sMessageTitle.TrimInPlace();
		action.m_sTextOrName = m_sMessage;
		action.m_sTextOrName.TrimInPlace();
		if (m_iDelivery == 2)
		{
			action.m_eDo = GC_ERuleAction.WRITE_LOG;
			return action;
		}
		action.m_bFlagAnswer = m_bWarning;
		action.m_aFlagNames = {};
		if (m_iDelivery == 0 && m_aFactions)
			action.m_aFlagNames.Copy(GC_FactionKeys.ToStrings(m_aFactions));
		return action;
	}
}

[BaseContainerProps(), BaseContainerCustomStringTitleField("Reset Random Chance Action")]
class GC_ResetRandomChanceAction : GC_ActionBase
{
	[Attribute("", UIWidgets.Auto, "Unique Reset Name on a Random Chance Condition. Clears its answer to false and waits its full Check Interval before rolling again. Also allows Roll Once to roll again. Does not reset flags, events or random groups.")]
	GC_RandomResetName m_sResetName;

	//------------------------------------------------------------------------------------------------
	override GC_RuleAction BuildAction()
	{
		GC_RuleAction action = new GC_RuleAction();
		action.m_eDo = GC_ERuleAction.RESET_RANDOM;
		action.m_sTextOrName = m_sResetName;
		return action;
	}
}

[BaseContainerProps(), BaseContainerCustomStringTitleField("End Mission Action")]
class GC_EndMissionAction : GC_ActionBase
{
	[Attribute("0", UIWidgets.ComboBox, "Starts the mission-ending countdown. Admins can adjust, cancel or force it. The match and statistics stay active until the countdown finishes. Has no effect before Match, while another ending is pending, or after the mission has ended.", enums: {ParamEnum("Mission complete", "0"), ParamEnum("Faction victory", "1"), ParamEnum("Faction defeat", "2"), ParamEnum("Faction draw", "3"), ParamEnum("Mission failed", "4")})]
	int m_iResult;
	[Attribute("", UIWidgets.Auto, "Select the winning faction for Faction victory or the affected factions for Faction defeat or Faction draw. A result announcement requires one faction. Mission endings with no entries apply to all registered factions. Mission complete and Mission failed ignore this field when ending the match.")]
	ref array<FactionKey> m_aWinningFactions;
	[Attribute("", UIWidgets.EditBox, "Optional countdown heading, up to 80 characters. Leave blank to show the standard result. Does not change the recorded result.")]
	string m_sCountdownTitle;
	[Attribute("", UIWidgets.EditBox, "Optional ending description, up to 512 characters. Shown beneath the result heading in a notification and retained in the debrief and mission history. Blank means no notification.")]
	string m_sMessage;

	[Attribute("0", UIWidgets.CheckBox, "Announce the faction result to all players and leave Match active.")]
	bool m_bAnnounceOnly;
	[Attribute("0", UIWidgets.CheckBox, "Finish the match without a countdown. Disable Announce Only when using this option.")]
	bool m_bFinishImmediately;
	[Attribute("120", UIWidgets.EditBox, "Seconds between this ending and the debrief. Ignored by Announce Only and Finish Immediately.", params: "1 3600 1")]
	int m_iCountdownSeconds;

	//------------------------------------------------------------------------------------------------
	override GC_RuleAction BuildAction()
	{
		GC_RuleAction action = new GC_RuleAction();
		action.m_eDo = GC_ERuleAction.END_MISSION;
		action.m_iOperation = m_iResult;
		action.m_bAnnounceResultOnly = m_bAnnounceOnly;
		action.m_bFinishImmediately = m_bFinishImmediately;
		action.m_iAmount = m_iCountdownSeconds;
		action.m_sMessageTitle = m_sCountdownTitle;
		action.m_sMessageTitle.TrimInPlace();
		action.m_sEndMessage = m_sMessage;
		action.m_sEndMessage.TrimInPlace();
		action.m_aFlagNames = {};
		if (m_aWinningFactions)
			action.m_aFlagNames.Copy(GC_FactionKeys.ToStrings(m_aWinningFactions));
		return action;
	}
}

[BaseContainerProps(), BaseContainerCustomStringTitleField("Respawn Tickets Action")]
class GC_RespawnTicketsAction : GC_ActionBase
{
	[Attribute("", UIWidgets.Auto, "Faction key whose remaining respawn tickets will change.")]
	FactionKey m_sFaction;
	[Attribute("0", UIWidgets.ComboBox, "Set replaces the remaining tickets. Add increases them. Subtract removes tickets, stopping at zero.", enums: {ParamEnum("Set", "0"), ParamEnum("Add", "1"), ParamEnum("Subtract", "2")})]
	int m_iOperation;
	[Attribute("1", UIWidgets.SpinBox, "Number of tickets to set, add or subtract.", "0 1000000 1")]
	int m_iAmount;
	[Attribute("0", UIWidgets.CheckBox, "Retry claimed casualties from all factions using their authored policies and available tickets.")]
	bool m_bRetryCasualties;

	//------------------------------------------------------------------------------------------------
	override GC_RuleAction BuildAction()
	{
		GC_RuleAction action = new GC_RuleAction();
		action.m_eDo = GC_ERuleAction.RESPAWN_TICKETS;
		action.m_sTextOrName = m_sFaction;
		action.m_iOperation = m_iOperation;
		action.m_iAmount = m_iAmount;
		action.m_bRetryCasualties = m_bRetryCasualties;
		return action;
	}
}
