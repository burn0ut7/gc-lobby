//! The same immutable session events feed backend history, telemetry, spectator and debrief.
modded class GC_SessionLogComponent
{
	protected int m_iFirstMatchSequence;
	protected float m_fMatchStart;

	//------------------------------------------------------------------------------------------------
	//! Keep the original event times intact for attribution. Display only the GAME interval.
	void BeginDebriefWindow()
	{
		m_iFirstMatchSequence = m_iSequence;
		m_fMatchStart = GetSessionMilliseconds() * 0.001;
	}

	//------------------------------------------------------------------------------------------------
	//! A bounded pass over this player's existing combat log at seal time. Each window stays in one life.
	void FindDebriefRun(string identity, GC_DebriefHighlight highlight)
	{
		GC_SpectatorEventBuffer events = m_mPersonalEvents.Get(identity);
		if (!events || !Replication.IsServer() || GetInstance() != this || IsDetailExpired())
			return;
		array<float> times = {};
		int first;
		for (int i; i < events.Count(); i++)
		{
			GC_SessionEvent entry = events.GetNewest(i);
			if (entry.m_iSequence <= m_iFirstMatchSequence)
				break;
			if (entry.m_sType == "damage")
				continue;
			if (entry.m_sTarget == identity)
			{
				first = times.Count();
				continue;
			}
			if (entry.m_sActor != identity || (entry.m_sType != "kill" && entry.m_sType != "aiKill")
				|| !(entry.m_iRelation & SCR_ECharacterDeathStatusRelations.KILLED_BY_ENEMY_PLAYER))
				continue;
			times.Insert(entry.m_fSeconds);
			while (times[first] - entry.m_fSeconds > 10)
				first++;
			int count = times.Count() - first;
			if (count >= 2)
				highlight.Consider("#GC-Report_RapidMoment", count, Math.Max(1, Math.Ceil(times[first] - entry.m_fSeconds)), 4);
		}
	}

	//------------------------------------------------------------------------------------------------
	void ReadDebriefCombat(string identity, int before, int filter, out array<string> rows, out int next, out string status, bool mission = false)
	{
		rows = {};
		next = -1;
		status = "#GC-Report_NoEvents";
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!Replication.IsServer() || GetInstance() != this || !mode || mode.GetState() != SCR_EGameModeState.POSTGAME || (mission && !identity.IsEmpty()) || (!mission && identity.IsEmpty()) || before < 0 || filter < 0 || filter > 4)
		{
			status = "#GC-Report_Unavailable";
			return;
		}
		GC_SpectatorEventBuffer buffer = m_SpectatorEvents;
		if (!mission)
			buffer = m_mPersonalEvents.Get(identity);
		if (!buffer)
			return;
		int last;
		for (int i; i < buffer.Count(); i++)
		{
			GC_SessionEvent entry = buffer.GetNewest(i);
			if (entry.m_iSequence <= m_iFirstMatchSequence)
				break;
			if (before > 0 && entry.m_iSequence >= before)
				continue;
			bool damage = entry.m_sType == "damage";
			bool incoming = !mission && entry.m_sTarget == identity;
			if (mission)
			{
				if (filter == 1 && entry.m_sType != "kill" && entry.m_sType != "aiKill")
					continue;
				if (filter == 2 && entry.m_sType != "teamKill")
					continue;
				if (filter == 3 && !damage)
					continue;
				if (filter == 4 && entry.m_sType != "death")
					continue;
			}
			else
			{
				bool outgoing = entry.m_sActor == identity;
				if (filter == 1 && (damage || !outgoing || incoming))
					continue;
				if (filter == 2 && (damage || !incoming))
					continue;
				if (filter == 3 && (!damage || !incoming))
					continue;
				if (filter == 4 && (!damage || !outgoing))
					continue;
			}
			if (rows.Count() == 48)
			{
				next = last;
				break;
			}
			last = entry.m_iSequence;
			rows.Insert(FormatEventTime(Math.Max(0, entry.m_fSeconds - m_fMatchStart), false));
			string label = "#GC-Report_Kill";
			if (entry.m_sType == "aiKill")
				label = "#GC-Report_AIKill";
			if (incoming || entry.m_sType == "death")
				label = "#GC-Report_Death";
			if (damage)
				label = "#GC-Report_Damage";
			if (entry.m_sType == "teamKill")
				label = "#GC-Report_TeamKill";
			rows.Insert(label);
			GC_SessionEvent source = GC_DebriefText.CombatSource(entry);
			rows.Insert(GC_DebriefText.Actor(source.m_sActorName, source.m_sActorKind, source.m_sActorPrefab));
			rows.Insert(GC_DebriefText.Actor(entry.m_sTargetName, entry.m_sTargetKind, entry.m_sTargetPrefab));
			string amount = "—";
			if (damage)
				amount = (Math.Round(entry.m_fDamage * 10) * 0.1).ToString();
			rows.Insert(amount);
			rows.Insert(GC_DebriefText.CombatDetail(entry));
			GC_MissionStatsComponent stats = GC_MissionStatsComponent.GetInstance();
			string actorFaction = source.m_sActorFaction;
			string targetFaction = entry.m_sTargetFaction;
			if (stats)
			{
				if (actorFaction.IsEmpty())
					actorFaction = stats.GetReportFactionAt(source.m_sActor, m_fStarted + source.m_fSeconds);
				if (targetFaction.IsEmpty())
					targetFaction = stats.GetReportFactionAt(entry.m_sTarget, m_fStarted + entry.m_fSeconds);
			}
			rows.Insert(actorFaction);
			rows.Insert(targetFaction);
		}
		if (!rows.IsEmpty())
			status = string.Empty;
		if (buffer.WasTruncated())
		{
			status = "#GC-Report_RecentPlayer";
			if (mission)
				status = "#GC-Report_RecentMission";
		}
	}
}
