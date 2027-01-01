//! Only presentation text and match-local indices cross the network. Never send the backend batch.
enum GC_EDebriefEvent
{
	KILL,
	AI_KILL,
	TEAM_KILL,
	DEATH,
	DAMAGE
}

class GC_DebriefPacket
{
	static const int LIMIT = 3800;
	static const int EVENT_FIELDS = 7;
	ref array<string> m_aRows = {};
	ref array<int> m_aEvents = {};
	int m_iBytes = 96;
}

//! Authority builds one ordered, replayable stream. Only the combat tail is encoded lazily.
class GC_DebriefStream
{
	protected ref array<ref GC_DebriefPacket> m_aPackets = {};
	protected ref map<string, int> m_mDictionary = new map<string, int>();
	protected ref array<ref GC_SessionEvent> m_aPending = {};
	protected int m_iPending;
	protected float m_fStarted;
	protected float m_fMatchStart;
	protected GC_MissionStatsComponent m_Stats;

	void GC_DebriefStream(GC_MissionStatsComponent stats)
	{
		m_Stats = stats;
	}

	//------------------------------------------------------------------------------------------------
	protected GC_DebriefPacket Reserve(int bytes)
	{
		GC_DebriefPacket packet;
		if (!m_aPackets.IsEmpty())
			packet = m_aPackets[m_aPackets.Count() - 1];
		if (!packet || packet.m_iBytes + bytes > GC_DebriefPacket.LIMIT)
		{
			packet = new GC_DebriefPacket();
			m_aPackets.Insert(packet);
		}
		packet.m_iBytes += bytes;
		return packet;
	}

	//------------------------------------------------------------------------------------------------
	//! Each row has fixed field counts and individually bounded display strings.
	void Add(string row)
	{
		Reserve(row.Length() + 8).m_aRows.Insert(row);
	}

	//------------------------------------------------------------------------------------------------
	void SetLog(array<ref GC_SessionEvent> events, float started, float matchStart)
	{
		m_aPending = events;
		m_fStarted = started;
		m_fMatchStart = matchStart;
	}

	//------------------------------------------------------------------------------------------------
	bool HasPacket(int index)
	{
		return index < m_aPackets.Count() || m_iPending < m_aPending.Count();
	}

	//------------------------------------------------------------------------------------------------
	//! Finish only the packet being sent. A late join reuses these exact bytes.
	GC_DebriefPacket Packet(int index)
	{
		while (m_iPending < m_aPending.Count() && index >= m_aPackets.Count() - 1)
		{
			AddEvent(m_aPending[m_iPending++]);
			if (m_iPending == m_aPending.Count())
			{
				m_mDictionary.Clear();
				m_aPending.Clear();
				m_iPending = 0;
			}
		}
		return m_aPackets[index];
	}

	//------------------------------------------------------------------------------------------------
	protected int Intern(string row)
	{
		int index;
		if (!m_mDictionary.Find(row, index))
		{
			index = m_mDictionary.Count();
			m_mDictionary.Set(row, index);
			Add(row);
		}
		return index;
	}

	//------------------------------------------------------------------------------------------------
	protected int ParticipantIndex(string kind, string identity, string display, string faction)
	{
		int ordinal = -1;
		if (kind == "player")
			ordinal = m_Stats.ReportOrdinal(identity);
		return Intern(string.Join("\n", {"N", ordinal.ToString(), display, GC_DebriefText.Short(faction)}, false));
	}

	//------------------------------------------------------------------------------------------------
	protected void AddEvent(GC_SessionEvent entry)
	{
		GC_EDebriefEvent type = GC_EDebriefEvent.KILL;
		switch (entry.m_sType)
		{
			case "damage": type = GC_EDebriefEvent.DAMAGE; break;
			case "death": type = GC_EDebriefEvent.DEATH; break;
			case "teamKill": type = GC_EDebriefEvent.TEAM_KILL; break;
			case "aiKill": type = GC_EDebriefEvent.AI_KILL; break;
		}

		// Show the last hit when available, but associate the event with the credited players.
		GC_SessionEvent source = GC_DebriefText.CombatSource(entry);
		string actorFaction = source.m_sActorFaction;
		string targetFaction = entry.m_sTargetFaction;
		if (actorFaction.IsEmpty())
			actorFaction = m_Stats.GetReportFactionAt(source.m_sActor, m_fStarted + source.m_fSeconds);
		if (targetFaction.IsEmpty())
			targetFaction = m_Stats.GetReportFactionAt(entry.m_sTarget, m_fStarted + entry.m_fSeconds);
		int actor = ParticipantIndex(entry.m_sActorKind, entry.m_sActor, GC_DebriefText.Actor(source.m_sActorName, source.m_sActorKind, source.m_sActorPrefab), actorFaction);
		int target = ParticipantIndex(entry.m_sTargetKind, entry.m_sTarget, GC_DebriefText.Actor(entry.m_sTargetName, entry.m_sTargetKind, entry.m_sTargetPrefab), targetFaction);
		int detail = Intern("W\n" + GC_DebriefText.CombatDetail(entry));
		int distance = -1;
		if (source.m_fDistance >= 0)
			distance = Math.Round(source.m_fDistance);
		array<int> fields = Reserve(GC_DebriefPacket.EVENT_FIELDS * 4).m_aEvents;
		fields.Insert(Math.Floor(Math.Max(0, entry.m_fSeconds - m_fMatchStart)));
		fields.Insert(type);
		fields.Insert(actor);
		fields.Insert(target);
		fields.Insert(detail);
		fields.Insert(distance);
		fields.Insert(Math.Round(entry.m_fDamage * 10));
	}
}
