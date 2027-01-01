//! Separate from the authored ending codes 0-4. The existing RPC carries only the choice and faction.
enum GC_EManualResult
{
	DECISIVE_VICTORY = 10,
	VICTORY,
	PYRRHIC_VICTORY,
	DRAW,
	DECISIVE_DEFEAT,
	DEFEAT,
	PYRRHIC_DEFEAT
}

class GC_ManualResult
{
	static const string BASIS = "Manual result";
	string m_sFaction;
	GC_EOutcome m_eOutcome;
	GC_EOutcomeModifier m_eModifier;

	static bool IsManual(int code)
	{
		return code >= GC_EManualResult.DECISIVE_VICTORY && code <= GC_EManualResult.PYRRHIC_DEFEAT;
	}

	void GC_ManualResult(int code, string faction)
	{
		if (!IsManual(code))
			return;
		if (code == GC_EManualResult.DRAW)
		{
			m_eOutcome = GC_EOutcome.DRAW;
			return;
		}
		m_sFaction = faction;
		m_eOutcome = GC_EOutcome.VICTORY;
		if (code > GC_EManualResult.DRAW)
			m_eOutcome = GC_EOutcome.DEFEAT;
		if (code == GC_EManualResult.DECISIVE_VICTORY || code == GC_EManualResult.DECISIVE_DEFEAT)
			m_eModifier = GC_EOutcomeModifier.MAJOR;
		else if (code == GC_EManualResult.PYRRHIC_VICTORY || code == GC_EManualResult.PYRRHIC_DEFEAT)
			m_eModifier = GC_EOutcomeModifier.PYRRHIC;
	}

	GC_EOutcome ForFaction(string key)
	{
		if (m_eOutcome == GC_EOutcome.DRAW || key == m_sFaction)
			return m_eOutcome;
		if (m_eOutcome == GC_EOutcome.VICTORY)
			return GC_EOutcome.DEFEAT;
		return GC_EOutcome.VICTORY;
	}

	string Title()
	{
		string label = GC_MissionResult.Label(m_eOutcome, m_eModifier);
		if (m_sFaction.IsEmpty())
			return label;
		return m_sFaction + " — " + label;
	}

	//! Native winner IDs always identify winners, including the inverse of a selected defeat.
	SCR_GameModeEndData Build(GC_LobbyManager manager)
	{
		if (!manager || m_eOutcome == GC_EOutcome.UNDECIDED)
			return null;
		if (m_eOutcome == GC_EOutcome.DRAW)
			return SCR_GameModeEndData.Create(EGameOverTypes.ENDREASON_DRAW);
		Faction selected = manager.GetRegisteredFaction(m_sFaction);
		if (!selected || m_sFaction.IsEmpty())
			return null;
		FactionManager factions = GetGame().GetFactionManager();
		array<int> winners = {};
		foreach (Faction faction : manager.GetRegisteredFactions())
		{
			if (ForFaction(faction.GetFactionKey()) == GC_EOutcome.VICTORY)
				winners.Insert(factions.GetFactionIndex(faction));
		}
		if (!winners.IsEmpty())
			return SCR_GameModeEndData.Create(EGameOverTypes.EDITOR_FACTION_VICTORY, null, winners);
		array<int> losers = {factions.GetFactionIndex(selected)};
		return SCR_GameModeEndData.Create(EGameOverTypes.EDITOR_FACTION_DEFEAT, null, losers);
	}
}
