//! Presentation derived from native end data; faction and commander ownership stays native.
class GC_MissionResult
{
	//! Stable English result names for the admin picker, countdown and mission history.
	static string Label(GC_EOutcome result, GC_EOutcomeModifier grade)
	{
		if (result == GC_EOutcome.DRAW)
			return "Draw";
		if (result != GC_EOutcome.VICTORY && result != GC_EOutcome.DEFEAT)
			return "";
		bool win = result == GC_EOutcome.VICTORY;
		if (grade == GC_EOutcomeModifier.MAJOR)
		{
			if (win)
				return "Decisive victory";
			return "Decisive defeat";
		}
		if (grade == GC_EOutcomeModifier.PYRRHIC)
		{
			if (win)
				return "Pyrrhic victory";
			return "Pyrrhic defeat";
		}
		if (win)
			return "Victory";
		return "Defeat";
	}

	//! Shared native result construction for authored actions and authenticated admin controls.
	static SCR_GameModeEndData Build(int result, array<string> winners)
	{
		if (result < 0 || result > 4 || (winners && winners.Count() > 16))
			return null;
		EGameOverTypes reason = EGameOverTypes.EDITOR_NEUTRAL;
		array<int> factions = {};
		FactionManager manager = GetGame().GetFactionManager();
		if (result > 0 && result < 4)
		{
			if (!manager)
				return null;
			if (result == 1)
				reason = EGameOverTypes.EDITOR_FACTION_VICTORY;
			else if (result == 2)
				reason = EGameOverTypes.EDITOR_FACTION_DEFEAT;
			else
				reason = EGameOverTypes.EDITOR_FACTION_DRAW;
			if (!winners || winners.IsEmpty())
			{
				array<Faction> registered = {};
				manager.GetFactionsList(registered);
				foreach (Faction faction : registered)
					factions.Insert(manager.GetFactionIndex(faction));
				if (factions.IsEmpty())
					return null;
			}
		}
		else if (result == 4)
			reason = EGameOverTypes.LOOSE;
		if (result > 0 && result < 4 && winners)
		{
			foreach (string key : winners)
			{
				Faction winner = manager.GetFactionByKey(key);
				if (!winner)
					return null;
				int index = manager.GetFactionIndex(winner);
				if (!factions.Contains(index))
					factions.Insert(index);
			}
		}
		return SCR_GameModeEndData.Create(reason, null, factions);
	}

	//------------------------------------------------------------------------------------------------
	static GC_EOutcome Outcome(int reason)
	{
		switch (reason)
		{
			case EGameOverTypes.EDITOR_FACTION_VICTORY:
			case EGameOverTypes.FACTION_VICTORY_SCORE:
			case EGameOverTypes.FACTION_VICTORY_TIME:
				return GC_EOutcome.VICTORY;
			case EGameOverTypes.EDITOR_FACTION_DEFEAT:
			case EGameOverTypes.FACTION_DEFEAT_SCORE:
			case EGameOverTypes.FACTION_DEFEAT_TIME:
				return GC_EOutcome.DEFEAT;
			case EGameOverTypes.ENDREASON_DRAW:
			case EGameOverTypes.FACTION_DRAW:
			case EGameOverTypes.EDITOR_FACTION_DRAW:
			case EGameOverTypes.COMBATPATROL_DRAW:
			case EGameOverTypes.DEATHMATCH_DRAW:
				return GC_EOutcome.DRAW;
		}
		return GC_EOutcome.UNDECIDED;
	}

	//------------------------------------------------------------------------------------------------
	static string Reason(int reason)
	{
		switch (Outcome(reason))
		{
			case GC_EOutcome.VICTORY: return "Victory";
			case GC_EOutcome.DEFEAT: return "Defeat";
			case GC_EOutcome.DRAW: return "Draw";
		}
		if (reason == EGameOverTypes.LOOSE)
			return "Mission failed";
		if (reason == EGameOverTypes.EDITOR_NEUTRAL)
			return "Mission complete";
		if (reason == EGameOverTypes.SERVER_RESTART)
			return "Server restart";
		return "Mission ended";
	}

	//------------------------------------------------------------------------------------------------
	static string Title(SCR_GameModeEndData data)
	{
		if (!data)
			return "Mission ended";
		string title = Reason(data.GetEndReason());
		Faction faction = GetGame().GetFactionManager().GetFactionByIndex(data.GetWinnerFactionId());
		if (faction)
			return GC_DebriefText.Short(WidgetManager.Translate(faction.GetFactionName())) + " — " + title;
		return title;
	}
}
