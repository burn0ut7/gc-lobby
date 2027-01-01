//! History and the debrief use the same final grades. Keep native end details separately.
class GC_FactionVerdicts
{
	ref map<string, string> m_mLabels = new map<string, string>();
	ref array<string> m_aWinners = {};
	string m_sOutcome;
	string m_sLabel;

	void Add(GC_FactionResult side)
	{
		string label = GC_MissionResult.Label(side.m_eOutcome, side.m_eModifier);
		if (label.IsEmpty())
			return;
		m_mLabels.Set(side.m_sFaction, label);
		if (side.m_eOutcome == GC_EOutcome.VICTORY)
		{
			if (m_aWinners.IsEmpty())
				m_sLabel = label;
			else if (m_sLabel != label)
				m_sLabel = "Victory";
			m_aWinners.Insert(side.m_sFaction);
			m_sOutcome = "victory";
		}
		else if (m_aWinners.IsEmpty() && side.m_eOutcome == GC_EOutcome.DRAW)
		{
			m_sOutcome = "draw";
			m_sLabel = label;
		}
		else if (m_aWinners.IsEmpty() && m_sOutcome != "draw")
		{
			m_sOutcome = "defeat";
			if (m_sLabel.IsEmpty() || m_sLabel == label)
				m_sLabel = label;
			else
				m_sLabel = "Defeat";
		}
	}

	void Write(JsonSaveContext context)
	{
		context.WriteValue("outcome", m_sOutcome);
		context.WriteValue("outcomeLabel", m_sLabel);
		context.WriteValue("winningFactions", m_aWinners);
		context.StartObject("factionResults");
		foreach (string key, string label : m_mLabels)
			context.WriteValue(key, label);
		context.EndObject();
	}
}

//! Final rows share the paced debrief queue. No account IDs, task references or live entity scans.
class GC_AfterActionReport
{
	ref GC_FactionVerdicts m_Verdicts = new GC_FactionVerdicts();
	protected ref array<string> m_aRows = {};
	protected ref map<string, ref GC_FactionResult> m_mSides = new map<string, ref GC_FactionResult>();

	//------------------------------------------------------------------------------------------------
	protected GC_FactionResult Include(string key)
	{
		GC_FactionResult side = m_mSides.Get(key);
		if (!side)
		{
			side = new GC_FactionResult();
			side.m_sFaction = key;
			m_mSides.Set(key, side);
		}
		return side;
	}

	//------------------------------------------------------------------------------------------------
	//! Never infer a single adversary from membership order, allies or a many-sided conflict.
	protected GC_FactionResult OnlyEnemy(GC_FactionResult side)
	{
		FactionManager factions = GetGame().GetFactionManager();
		Faction faction = factions.GetFactionByKey(side.m_sFaction);
		if (!faction)
			return null;
		GC_FactionResult opponent;
		foreach (string key, GC_FactionResult other : m_mSides)
		{
			if (side == other || !other.m_bInvolved)
				continue;
			Faction target = factions.GetFactionByKey(key);
			if (!target || !faction.IsFactionEnemy(target))
				continue;
			if (opponent)
				return null;
			opponent = other;
		}
		return opponent;
	}

	//------------------------------------------------------------------------------------------------
	protected GC_EOutcome Declared(int reason, array<string> named, GC_FactionResult side, GC_FactionResult opponent)
	{
		if (reason == EGameOverTypes.LOOSE)
			return GC_EOutcome.DEFEAT;
		GC_EOutcome result = GC_MissionResult.Outcome(reason);
		if (named.Contains(side.m_sFaction) || (named.IsEmpty() && result == GC_EOutcome.DRAW))
			return result;
		// A named winner can defeat several hostile factions. Never invent winners from a list of losers.
		if (result == GC_EOutcome.VICTORY && side.m_bInvolved)
		{
			FactionManager factions = GetGame().GetFactionManager();
			Faction current = factions.GetFactionByKey(side.m_sFaction);
			foreach (string winner : named)
			{
				Faction faction = factions.GetFactionByKey(winner);
				if (current && faction && current.IsFactionEnemy(faction))
					return GC_EOutcome.DEFEAT;
			}
		}
		if (opponent && named.Contains(opponent.m_sFaction))
		{
			if (result == GC_EOutcome.DEFEAT)
				return GC_EOutcome.VICTORY;
			if (result == GC_EOutcome.DRAW)
				return GC_EOutcome.DRAW;
		}
		return GC_EOutcome.UNDECIDED;
	}

	//------------------------------------------------------------------------------------------------
	protected string ObjectiveRow(GC_MissionObjective objective)
	{
		SCR_ETaskState state = objective.GetTask().GetTaskState();
		int steps = objective.Progress();
		Include(objective.m_sFaction).CountObjective(objective, state, steps);
		string status = "#GC-Report_Incomplete";
		if (state == SCR_ETaskState.COMPLETED)
			status = "#GC-Report_Completed";
		else if (state == SCR_ETaskState.FAILED)
			status = "#GC-Report_Failed";
		else if (state == SCR_ETaskState.CANCELLED)
			status = "#GC-Report_Cancelled";
		int required;
		if (objective.m_bRequiredForVictory && state != SCR_ETaskState.CANCELLED)
			required = 1;
		array<string> fields = {"O", GC_DebriefText.Short(objective.m_sFaction), GC_DebriefText.Short(objective.Title(), 128), status,
			steps.ToString(), objective.m_iTarget.ToString(), objective.ResolvedAt().ToString(), required.ToString()};
		return string.Join("\n", fields, false);
	}

	//------------------------------------------------------------------------------------------------
	protected string FactionRow(GC_FactionResult side)
	{
		array<string> fields = {"F", GC_DebriefText.Short(side.m_sFaction), side.m_eOutcome.ToString(), side.m_eModifier.ToString(), side.m_sBasis,
			side.m_iCompleted.ToString(), side.m_iObjectives.ToString(),
			side.m_iLost.ToString(), side.m_iStarting.ToString(), side.m_eBasis.ToString(),
			side.m_iPlayerDeaths.ToString(), side.m_iAIDeaths.ToString(), side.m_iPlayers.ToString(), side.m_iAI.ToString()};
		return string.Join("\n", fields, false);
	}

	//------------------------------------------------------------------------------------------------
	void Seal(GC_LobbyManager manager, array<ref GC_MissionObjective> objectives, GC_ResultRules rules, GC_CasualtySnapshot casualties, int seconds)
	{
		SCR_GameModeEndData data = GC_LobbyGameMode.GetGameMode().GetEndGameData();
		GC_ManualResult manual = manager.GetManualResult();
		int reason = EGameOverTypes.ENDREASON_UNDEFINED;
		array<int> ids = {};
		array<string> named = {};
		if (data)
		{
			reason = data.GetEndReason();
			data.GetFactionWinnerIds(ids);
		}
		foreach (Faction faction : manager.GetRegisteredFactions())
			Include(faction.GetFactionKey());

		FactionManager factions = GetGame().GetFactionManager();
		foreach (int id : ids)
		{
			Faction affected = factions.GetFactionByIndex(id);
			if (affected)
				named.Insert(affected.GetFactionKey());
		}

		int players;
		if (casualties)
		{
			foreach (GC_CasualtyTotals group : casualties.m_aTotals)
			{
				if (!group.m_sFaction.IsEmpty() && factions.GetFactionByKey(group.m_sFaction))
					Include(group.m_sFaction);
				if (group.m_bPlayers)
					players += group.m_iStarting;
			}
		}
		array<string> tasks = {};
		if (objectives)
		{
			foreach (GC_MissionObjective objective : objectives)
			{
				if (objective && objective.GetTask())
					tasks.Insert(ObjectiveRow(objective));
			}
		}
		// Endings with an empty faction selection can contain every configured editor faction.
		if (named.Count() == 1)
			Include(named[0]);
		foreach (string key, GC_FactionResult side : m_mSides)
		{
			side.CountForces(casualties, rules.m_eLossBasis);
			side.m_bInvolved = side.m_bInvolved || side.m_iObjectives > 0 || named.Contains(key);
		}

		foreach (string lookup, GC_FactionResult participant : m_mSides)
		{
			if (!manual && participant.m_bInvolved)
				participant.m_Enemy = OnlyEnemy(participant);
		}

		bool neutral = reason == EGameOverTypes.EDITOR_NEUTRAL || reason == EGameOverTypes.ENDREASON_UNDEFINED;
		foreach (string sideKey, GC_FactionResult current : m_mSides)
		{
			if (manual)
			{
				// Match the native winner list. World-only bystanders are not contestants.
				if (manager.GetRegisteredFaction(sideKey))
				{
					current.m_eOutcome = manual.ForFaction(sideKey);
					current.m_eModifier = manual.m_eModifier;
					current.m_sBasis = GC_ManualResult.BASIS;
				}
				continue;
			}
			GC_FactionResult enemy = current.m_Enemy;
			if (enemy && enemy.m_Enemy != current)
				enemy = null;
			rules.Decide(current, enemy, Declared(reason, named, current, enemy), neutral);
		}

		if (!casualties)
			players = -1;
		string title = GC_MissionResult.Title(data);
		if (manual)
			title = manual.Title();
		array<string> header = {"M", GC_DebriefText.Short(title, 180), seconds.ToString(), players.ToString()};
		m_aRows.Insert(string.Join("\n", header, false));
		foreach (string team, GC_FactionResult result : m_mSides)
		{
			GC_FactionResult opponent = result.m_Enemy;
			if (opponent && opponent.m_Enemy != result)
				opponent = null;
			if (!manual)
				rules.Qualify(result, opponent);
			m_Verdicts.Add(result);
			if (result.m_iPlayers > 0)
				m_aRows.Insert(FactionRow(result));
		}
		// After player sides, show AI with a mission result or objective before bystanders.
		array<string> bystanders = {};
		foreach (string otherKey, GC_FactionResult other : m_mSides)
		{
			if (other.m_iPlayers > 0)
				continue;
			if (other.m_iObjectives > 0 || other.m_eOutcome != GC_EOutcome.UNDECIDED)
				m_aRows.Insert(FactionRow(other));
			else
				bystanders.Insert(FactionRow(other));
		}
		m_aRows.InsertAll(bystanders);
		m_aRows.InsertAll(tasks);
		m_mSides.Clear();
	}

	//------------------------------------------------------------------------------------------------
	void AppendTo(GC_DebriefStream stream)
	{
		foreach (string row : m_aRows)
			stream.Add(row);
	}
}
