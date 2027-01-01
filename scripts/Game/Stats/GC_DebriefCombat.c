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
	//! An empty or short personal log can become usable before the rest of the match arrives.
	int PersonalLogSize(string identity, out bool truncated)
	{
		GC_SpectatorEventBuffer personal = m_mPersonalEvents.Get(identity);
		truncated = personal && personal.WasTruncated();
		if (!personal)
			return 0;
		int size = personal.Count();
		if (size > 0 && personal.GetNewest(size - 1).m_iSequence <= m_iFirstMatchSequence)
		{
			size = 0;
			while (size < personal.Count() && personal.GetNewest(size).m_iSequence > m_iFirstMatchSequence)
				size++;
		}
		return size;
	}

	//------------------------------------------------------------------------------------------------
	//! Newest first. Preserve personal history older than the mission ring without sending a
	//! second copy of an event shared by its attacker, victim or the mission log.
	string CollectDebriefCombat(GC_DebriefStream stream, GC_MissionStatsComponent stats, out int missionCount, out int total)
	{
		missionCount = 0;
		total = 0;
		if (!Replication.IsServer() || GetInstance() != this || GC_MissionStatsComponent.GetReportSource() != stats)
			return "#GC-Report_LogMissing";
		array<ref GC_SessionEvent> events = {};
		for (int i; i < m_SpectatorEvents.Count(); i++)
		{
			GC_SessionEvent entry = m_SpectatorEvents.GetNewest(i);
			if (entry.m_iSequence <= m_iFirstMatchSequence)
				break;
			events.Insert(entry);
		}
		missionCount = events.Count();
		if (missionCount && m_SpectatorEvents.WasTruncated())
		{
			int oldest = events[missionCount - 1].m_iSequence;
			map<int, GC_SessionEvent> older = new map<int, GC_SessionEvent>();
			array<int> sequences = {};
			foreach (string identity, GC_SpectatorEventBuffer personal : m_mPersonalEvents)
			{
				if (stats.ReportOrdinal(identity) < 0)
					continue;
				for (int offset = personal.Count() - 1; offset >= 0; offset--)
				{
					GC_SessionEvent previous = personal.GetNewest(offset);
					int sequence = previous.m_iSequence;
					if (sequence >= oldest)
						break;
					if (sequence <= m_iFirstMatchSequence || older.Contains(sequence))
						continue;
					older.Set(sequence, previous);
					sequences.Insert(sequence);
				}
			}
			sequences.Sort();
			for (int j = sequences.Count() - 1; j >= 0; j--)
				events.Insert(older.Get(sequences[j]));
		}
		total = events.Count();
		stream.SetLog(events, m_fStarted, m_fMatchStart);
		if (m_SpectatorEvents.WasTruncated())
			return "#GC-Report_RecentMission";
		return string.Empty;
	}
}
