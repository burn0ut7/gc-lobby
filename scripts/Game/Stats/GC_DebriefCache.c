//! One record supplies both a sortable roster row and the individual's full report.
class GC_DebriefPlayerRow
{
	static const int HEADER_FIELDS = 6;
	string m_sId;
	string m_sName;
	string m_sSort;
	string m_sFaction;
	string m_sHighlight;
	bool m_bTruncated;
	int m_iLogSize;
	ref array<string> m_aValues = {};
	ref array<int> m_aHistory = {};

	void GC_DebriefPlayerRow(array<string> fields)
	{
		m_sId = fields[1];
		m_sName = fields[2];
		m_sSort = m_sName;
		m_sSort.ToLower();
		m_sFaction = fields[3];
		m_bTruncated = fields[4] == "1";
		m_iLogSize = fields[5].ToInt();
		for (int i = HEADER_FIELDS; i < HEADER_FIELDS + GC_ECardStat.COUNT; i++)
			m_aValues.Insert(fields[i]);
		int start = HEADER_FIELDS + GC_ECardStat.COUNT;
		if (fields.Count() == start + 3)
			m_sHighlight = GC_DebriefHighlight.Present(string.Join("\n", {fields[start], fields[start + 1], fields[start + 2]}, false));
	}
}

//! One dictionary for participants (including event-time faction) and repeated weapon/cause labels.
class GC_DebriefLabel
{
	GC_DebriefPlayerRow m_Player;
	string m_sText;
	string m_sFaction;
}

//! Owned by the active mode, so changing menus, filters or subjects cannot evict a report.
class GC_DebriefCache
{
	ref ScriptInvoker m_OnChanged = new ScriptInvoker();
	ref GC_DebriefMission m_Mission = new GC_DebriefMission();
	ref array<ref GC_DebriefPlayerRow> m_aPlayers = {};
	ref array<string> m_aIncidents = {};
	string m_sPlayerStatus = "#GC-Report_Loading";
	string m_sIncidentStatus = "#GC-Report_Loading";
	bool m_bReady;

	protected ref map<int, GC_DebriefPlayerRow> m_mPlayers = new map<int, GC_DebriefPlayerRow>();
	protected ref array<ref GC_DebriefLabel> m_aLabels = {};
	protected ref array<int> m_aEvents = {};
	protected ref map<int, ref GC_DebriefPacket> m_mPending = new map<int, ref GC_DebriefPacket>();
	protected int m_iNext;
	protected int m_iMissionCount;
	protected int m_iTotal;
	protected string m_sLogStatus;

	//------------------------------------------------------------------------------------------------
	void MarkUnavailable()
	{
		m_sLogStatus = "#GC-Report_Unavailable";
		m_sPlayerStatus = m_sLogStatus;
		m_sIncidentStatus = m_sLogStatus;
		m_Mission.m_sStatus = m_sLogStatus;
		m_Mission.m_bReady = true;
		m_bReady = true;
	}

	bool HasStatistics()
	{
		return m_bReady && m_sPlayerStatus != "#GC-Report_NoStats" && m_sPlayerStatus != "#GC-Report_Unavailable";
	}

	int NextPacket()
	{
		return m_iNext;
	}

	GC_DebriefPlayerRow Player(int ordinal)
	{
		return m_mPlayers.Get(ordinal);
	}

	//------------------------------------------------------------------------------------------------
	//! Normally decode straight from the RPC. Only a joining client may receive the live tail
	//! before the replayed prefix, on two different reliable entities.
	void Receive(int index, array<string> rows, array<int> events)
	{
		if (index < m_iNext || m_mPending.Contains(index))
			return;
		if (index > m_iNext)
		{
			GC_DebriefPacket packet = new GC_DebriefPacket();
			packet.m_aRows.Copy(rows);
			packet.m_aEvents.Copy(events);
			m_mPending.Set(index, packet);
			return;
		}
		Consume(rows, events);
		DrainPending();
	}

	//------------------------------------------------------------------------------------------------
	protected void DrainPending()
	{
		for (int i; i < 2; i++)
		{
			GC_DebriefPacket next = m_mPending.Get(m_iNext);
			if (!next)
				break;
			Consume(next.m_aRows, next.m_aEvents);
			m_mPending.Remove(m_iNext - 1);
		}
		if (m_mPending.Contains(m_iNext))
			GetGame().GetCallqueue().CallLater(ContinuePending, 0);
		m_OnChanged.Invoke();
	}

	protected void ContinuePending()
	{
		GC_MissionStatsComponent stats = GC_MissionStatsComponent.GetReportSource();
		if (stats && stats.ClientReport() == this)
			DrainPending();
	}

	void Stop()
	{
		if (GetGame())
			GetGame().GetCallqueue().Remove(ContinuePending);
	}

	//------------------------------------------------------------------------------------------------
	protected void Consume(array<string> rows, array<int> events)
	{
		m_iNext++;
		foreach (string row : rows)
		{
			array<string> fields = {};
			row.Split("\n", fields, false);
			if (fields.IsEmpty())
				continue;
			switch (fields[0])
			{
				case "R":
					if (fields.Count() < GC_DebriefPlayerRow.HEADER_FIELDS + GC_ECardStat.COUNT)
						break;
					GC_DebriefPlayerRow player = new GC_DebriefPlayerRow(fields);
					m_aPlayers.Insert(player);
					m_mPlayers.Set(player.m_sId.ToInt(), player);
					break;
				case "I":
					if (fields.Count() == 9)
					{
						for (int n = 1; n < 9; n++)
							m_aIncidents.Insert(fields[n]);
					}
					break;
				case "C":
					if (fields.Count() != 6)
						break;
					m_sPlayerStatus = fields[1];
					m_sIncidentStatus = fields[2];
					m_sLogStatus = fields[3];
					m_iMissionCount = fields[4].ToInt();
					m_iTotal = fields[5].ToInt();
					m_bReady = true;
					break;
				case "N":
				case "W":
					GC_DebriefLabel label = new GC_DebriefLabel();
					if (fields[0] == "N")
					{
						label.m_Player = Player(fields[1].ToInt());
						label.m_sText = fields[2];
						label.m_sFaction = fields[3];
					}
					else
						label.m_sText = fields[1];
					m_aLabels.Insert(label);
					break;
				default:
					m_Mission.Decode(fields);
					break;
			}
		}

		int start = m_aEvents.Count();
		m_aEvents.InsertAll(events);
		for (int offset = start; offset < m_aEvents.Count(); offset += GC_DebriefPacket.EVENT_FIELDS)
		{
			GC_DebriefPlayerRow actor = m_aLabels[m_aEvents[offset + 2]].m_Player;
			GC_DebriefPlayerRow target = m_aLabels[m_aEvents[offset + 3]].m_Player;
			if (actor && actor.m_aHistory.Count() < actor.m_iLogSize)
				actor.m_aHistory.Insert(offset);
			if (target && target != actor && target.m_aHistory.Count() < target.m_iLogSize)
				target.m_aHistory.Insert(offset);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Resolve a page using local indices. Do not materialize the entire mission as UI strings.
	bool ReadCombat(bool mission, int ordinal, int cursor, int filter, array<string> rows, out int next, out string status)
	{
		rows.Clear();
		next = -1;
		status = "#GC-Report_Loading";
		if (!m_bReady || (!mission && ordinal == -2 && HasStatistics()))
			return false;
		if (!HasStatistics() || m_sLogStatus == "#GC-Report_LogMissing")
		{
			status = m_sLogStatus;
			return true;
		}
		GC_DebriefPlayerRow player;
		int received = m_aEvents.Count() / GC_DebriefPacket.EVENT_FIELDS;
		int count = Math.Min(received, m_iMissionCount);
		bool complete = received >= m_iMissionCount;
		string notice = m_sLogStatus;
		if (!mission)
		{
			player = Player(ordinal);
			if (!player)
			{
				status = "#GC-Report_NoStats";
				return true;
			}
			count = player.m_aHistory.Count();
			complete = received >= m_iTotal || count == player.m_iLogSize;
			notice = "";
			if (player.m_bTruncated)
				notice = "#GC-Report_RecentPlayer";
		}

		for (int i = cursor; i < count; i++)
		{
			int offset = i * GC_DebriefPacket.EVENT_FIELDS;
			if (player)
				offset = player.m_aHistory[i];
			GC_EDebriefEvent type = m_aEvents[offset + 1];
			GC_DebriefLabel actor = m_aLabels[m_aEvents[offset + 2]];
			GC_DebriefLabel target = m_aLabels[m_aEvents[offset + 3]];
			bool incoming = player && target.m_Player == player;
			bool damage = type == GC_EDebriefEvent.DAMAGE;
			if (mission)
			{
				if (filter == 1 && type != GC_EDebriefEvent.KILL && type != GC_EDebriefEvent.AI_KILL)
					continue;
				if (filter == 2 && type != GC_EDebriefEvent.TEAM_KILL)
					continue;
				if (filter == 3 && !damage)
					continue;
				if (filter == 4 && type != GC_EDebriefEvent.DEATH)
					continue;
			}
			else
			{
				bool outgoing = actor.m_Player == player;
				if (filter == 1 && (damage || !outgoing || incoming))
					continue;
				if (filter == 2 && (damage || !incoming))
					continue;
				if (filter == 3 && (!damage || !incoming))
					continue;
				if (filter == 4 && (!damage || !outgoing))
					continue;
			}
			if (rows.Count() == 60 * 8)
			{
				next = i;
				complete = true;
				break;
			}

			string label = "#GC-Report_Kill";
			if (type == GC_EDebriefEvent.AI_KILL)
				label = "#GC-Report_AIKill";
			if (incoming || type == GC_EDebriefEvent.DEATH)
				label = "#GC-Report_Death";
			if (damage)
				label = "#GC-Report_Damage";
			if (type == GC_EDebriefEvent.TEAM_KILL)
				label = "#GC-Report_TeamKill";
			string amount = "—";
			if (damage)
				amount = (m_aEvents[offset + 6] * 0.1).ToString();
			string detail = m_aLabels[m_aEvents[offset + 4]].m_sText;
			if (m_aEvents[offset + 5] >= 0)
				detail += string.Format(" · %1 m", m_aEvents[offset + 5]);

			rows.Insert(GC_SessionLogComponent.FormatEventTime(m_aEvents[offset], false));
			rows.Insert(label);
			rows.Insert(actor.m_sText);
			rows.Insert(target.m_sText);
			rows.Insert(amount);
			rows.Insert(detail);
			rows.Insert(actor.m_sFaction);
			rows.Insert(target.m_sFaction);
		}
		if (!complete)
			return false;
		status = notice;
		if (status.IsEmpty() && rows.IsEmpty())
			status = "#GC-Report_NoEvents";
		return true;
	}
}
