modded class GC_LobbyManager
{
	protected ref map<string, GC_MissionObjective> m_mGC_Objectives;
	protected ref GC_AfterActionReport m_GC_Report;

	//------------------------------------------------------------------------------------------------
	//! Index the authored objects, never a second copy of task state. Ambiguous IDs cannot be targeted.
	protected void GC_IndexObjectives()
	{
		if (m_mGC_Objectives || !m_bMissionEventsEnabled || !m_aObjectives || m_aObjectives.IsEmpty())
			return;
		m_mGC_Objectives = new map<string, GC_MissionObjective>();
		foreach (GC_MissionObjective objective : m_aObjectives)
		{
			if (!objective)
				continue;
			if (m_mGC_Objectives.Contains(objective.m_sId) || !objective.IsValid())
			{
				m_mGC_Objectives.Set(objective.m_sId, null);
				if (Replication.IsServer())
					PrintFormat("GC | Invalid or duplicate objective '%1' ignored", objective.m_sId, level: LogLevel.WARNING);
				continue;
			}
			m_mGC_Objectives.Set(objective.m_sId, objective);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Briefing is the initial plan. During Match players use Reforger's live, faction-filtered journal.
	override array<ref GC_Briefing> GetBriefingsForPlayer(int playerId)
	{
		array<ref GC_Briefing> pages = super.GetBriefingsForPlayer(playerId);
		if (GetLobbyPhase() != SCR_EGameModeState.BRIEFING || !m_bMissionEventsEnabled || !m_aObjectives || m_aObjectives.IsEmpty())
			return pages;
		Faction faction = GetPlayerFaction(playerId);
		if (!faction)
			return pages;
		GC_IndexObjectives();
		string content;
		foreach (GC_MissionObjective objective : m_aObjectives)
		{
			if (!objective || m_mGC_Objectives.Get(objective.m_sId) != objective || objective.m_bHidden || objective.m_sFaction != faction.GetFactionKey())
				continue;
			string title = WidgetManager.Translate(objective.m_sTitle);
			if (objective.m_iTarget > 1)
				title += string.Format(" (0/%1)", objective.m_iTarget);
			content += "<h>" + title + "</h>";
			if (!objective.m_sDescription.IsEmpty())
				content += "<p>" + WidgetManager.Translate(objective.m_sDescription) + "</p>";
		}
		if (content.IsEmpty())
			return pages;
		int order;
		foreach (GC_Briefing page : pages)
			order = Math.Max(order, page.GetOrder() + 1);
		GC_Briefing plan = new GC_Briefing();
		plan.Set(order, "#GC-Report_Objectives", content, {faction.GetFactionKey()}, SCR_EGameModeState.BRIEFING);
		pages.Insert(plan);
		return pages;
	}

	//------------------------------------------------------------------------------------------------
	GC_MissionObjective GC_FindObjective(string id)
	{
		if (!AreMissionInteractionsActive() || !m_mGC_Objectives)
			return null;
		return m_mGC_Objectives.Get(id);
	}

	//------------------------------------------------------------------------------------------------
	bool GC_UpdateObjective(GC_ChangeObjective change)
	{
		if (!change || !change.IsValid())
			return false;
		GC_MissionObjective objective = GC_FindObjective(change.m_sId);
		if (!objective)
			return false;
		return objective.Apply(change.m_eChange, change.m_iSteps, change.m_sNewTitle, GetPhaseElapsedSeconds());
	}

	//------------------------------------------------------------------------------------------------
	//! Execute before Match-start events and before the phase clock rolls over at POSTGAME.
	void GC_ObjectivePhase(SCR_EGameModeState state)
	{
		if (!HasMissionRuleAuthority() || state != GetLobbyPhase())
			return;
		if (state == SCR_EGameModeState.GAME)
		{
			GC_IndexObjectives();
			if (m_mGC_Objectives)
			{
				foreach (GC_MissionObjective task : m_aObjectives)
				{
					if (task && m_mGC_Objectives.Get(task.m_sId) == task && !task.m_bHidden && !task.Reveal())
						PrintFormat("GC | Objective '%1' could not be created", task.m_sId, level: LogLevel.WARNING);
				}
			}
			return;
		}
		if (state != SCR_EGameModeState.POSTGAME || m_GC_Report)
			return;

		int seconds = -1;
		if (m_ClockPhase == SCR_EGameModeState.GAME && m_PhaseStartedAt)
		{
			ChimeraWorld world = GetGame().GetWorld();
			seconds = Math.Max(0, Math.Floor(world.GetServerTimestamp().DiffSeconds(m_PhaseStartedAt)));
		}
		GC_CasualtySnapshot casualties;
		if (m_MissionCasualties)
			casualties = m_MissionCasualties.GetSnapshot();
		if (!m_ResultRules)
			m_ResultRules = GC_ResultRules.Defaults();
		m_ResultRules.Validate();
		m_GC_Report = new GC_AfterActionReport();
		m_GC_Report.Seal(this, m_aObjectives, m_ResultRules, casualties, seconds);
		if (m_mGC_Objectives)
		{
			foreach (string key, GC_MissionObjective objective : m_mGC_Objectives)
			{
				if (objective)
					objective.Release();
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	GC_AfterActionReport GC_GetAfterActionReport()
	{
		if (!HasMissionRuleAuthority() || GetLobbyPhase() != SCR_EGameModeState.POSTGAME)
			return null;
		return m_GC_Report;
	}
}
