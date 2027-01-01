//! One POSTGAME publication for the entire session. The controller carries only the private
//! roster index and, for a late join, the missing prefix of the same immutable packets.
modded class GC_MissionStatsComponent
{
	protected ref GC_DebriefStream m_ReportStream;
	protected ref GC_DebriefCache m_ClientReport;
	protected ref array<GC_LobbyPlayerController> m_aReportOwners = {};
	protected ref array<GC_LobbyPlayerController> m_aCatchUp = {};
	protected int m_iPublished;
	protected bool m_bReportPump;

	//------------------------------------------------------------------------------------------------
	//! Results and the match clock are available even when collection is disabled.
	static GC_MissionStatsComponent GetReportSource()
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!mode || mode.GetState() != SCR_EGameModeState.POSTGAME)
			return null;
		return GC_MissionStatsComponent.Cast(mode.FindComponent(GC_MissionStatsComponent));
	}

	//------------------------------------------------------------------------------------------------
	GC_DebriefCache ClientReport()
	{
		if (!m_ClientReport)
			m_ClientReport = new GC_DebriefCache();
		return m_ClientReport;
	}

	//------------------------------------------------------------------------------------------------
	int ReportOrdinal(string identity)
	{
		int ordinal;
		if (!identity.IsEmpty() && m_mReportOrdinals.Find(identity, ordinal))
			return ordinal;
		return -1;
	}

	//------------------------------------------------------------------------------------------------
	void PublishDebrief()
	{
		if (!Replication.IsServer() || GetReportSource() != this || m_ReportStream)
			return;
		m_ReportStream = new GC_DebriefStream(this);
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		string summary;
		bool collected = GetInstance() == this && m_AllReport;
		if (manager && manager.GC_GetAfterActionReport())
		{
			manager.GC_GetAfterActionReport().AppendTo(m_ReportStream);
			foreach (string row : m_aDebriefNotes)
				m_ReportStream.Add(row);
			m_aDebriefNotes.Clear();
			if (collected && (!IsHistoryComplete() || m_AIStats.IsPartial()))
				summary = "#GC-Report_Partial";
		}
		else
			summary = "#GC-Report_Unavailable";
		m_ReportStream.Add("S\n" + summary);

		string directory = "#GC-Report_NoStats";
		string incidents = directory;
		string combat = directory;
		int missionCount, total;
		if (collected)
		{
			GC_SessionLogComponent log = GC_SessionLogComponent.GetInstance();
			foreach (int index, GC_StatsPlayer player : m_Batch.m_aPlayers)
			{
				GC_StatsDebrief card = m_mPersonalReports.Get(player.m_sIdentity);
				if (!card)
					continue;
				bool partial;
				int history;
				if (log)
					history = log.PersonalLogSize(player.m_sIdentity, partial);
				string truncated = "0";
				if (partial)
					truncated = "1";
				m_ReportStream.Add(string.Join("\n", {"R", index.ToString(), card.GetPlayerName(), card.GetFactions(),
					truncated, history.ToString(), card.GetDetails(), card.GetHighlight().Encode()}, false));
			}
			directory = "";
			if (!IsHistoryComplete())
				directory = "#GC-Report_Partial";
			GC_IncidentReportComponent report = GC_IncidentReportComponent.GetInstance();
			if (report)
				incidents = report.AppendIncidents(m_ReportStream, this);
			combat = "#GC-Report_LogMissing";
			if (log)
				combat = log.CollectDebriefCombat(m_ReportStream, this, missionCount, total);
		}
		m_ReportStream.Add(string.Join("\n", {"C", directory, incidents, combat, missionCount.ToString(), total.ToString()}, false));

		foreach (GC_LobbyPlayerController owner : m_aReportOwners)
			IdentifyOwner(owner);
		m_aReportOwners.Clear();
		PumpReports();
	}

	//------------------------------------------------------------------------------------------------
	void RegisterReportOwner(GC_LobbyPlayerController controller)
	{
		if (!Replication.IsServer() || GetReportSource() != this || !controller)
			return;
		if (m_ReportStream)
			IdentifyOwner(controller);
		else
			m_aReportOwners.Insert(controller);
	}

	//------------------------------------------------------------------------------------------------
	protected void IdentifyOwner(GC_LobbyPlayerController controller)
	{
		if (!controller || GetGame().GetPlayerManager().GetPlayerController(controller.GetPlayerId()) != controller)
			return;
		string identity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(controller.GetPlayerId());
		controller.GC_SendReportIndex(ReportOrdinal(identity), m_iPublished);
	}

	//------------------------------------------------------------------------------------------------
	void QueueCatchUp(GC_LobbyPlayerController controller)
	{
		if (!Replication.IsServer() || GetReportSource() != this || !m_ReportStream || !controller)
			return;
		m_aCatchUp.Insert(controller);
		if (!m_bReportPump)
			ScheduleReports();
	}

	//------------------------------------------------------------------------------------------------
	protected void ScheduleReports()
	{
		m_bReportPump = true;
		GetGame().GetCallqueue().CallLater(PumpReports, 50);
	}

	//------------------------------------------------------------------------------------------------
	//! Two bounded packets per tick across all recipients. Reserve a slot for late joins,
	//! rotating between them without multiplying the common broadcast by the player count.
	protected void PumpReports()
	{
		m_bReportPump = false;
		if (!Replication.IsServer() || GetReportSource() != this || !m_ReportStream)
			return;
		for (int slot; slot < 2; slot++)
		{
			if (m_ReportStream.HasPacket(m_iPublished) && (slot == 0 || m_aCatchUp.IsEmpty()))
			{
				BroadcastReport(m_iPublished, m_ReportStream.Packet(m_iPublished));
				m_iPublished++;
			}
			else if (!m_aCatchUp.IsEmpty())
			{
				GC_LobbyPlayerController controller = m_aCatchUp[0];
				m_aCatchUp.RemoveOrdered(0);
				if (controller && GetGame().GetPlayerManager().GetPlayerController(controller.GetPlayerId()) == controller
					&& controller.GC_SendCatchUp(m_ReportStream))
					m_aCatchUp.Insert(controller);
			}
			else
				break;
		}
		if (m_ReportStream.HasPacket(m_iPublished) || !m_aCatchUp.IsEmpty())
			ScheduleReports();
	}

	//------------------------------------------------------------------------------------------------
	protected void BroadcastReport(int index, GC_DebriefPacket packet)
	{
		Rpc(RpcDo_Report, index, packet.m_aRows, packet.m_aEvents);
		if (RplSession.Mode() != RplMode.Dedicated)
			ClientReport().Receive(index, packet.m_aRows, packet.m_aEvents);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_Report(int index, array<string> rows, array<int> events)
	{
		// The reliable mode stream can beat the local POSTGAME callback. No UI reads it before POSTGAME.
		if (!Replication.IsServer() && GC_LobbyGameMode.GetGameMode() == GetOwner())
			ClientReport().Receive(index, rows, events);
	}

	//------------------------------------------------------------------------------------------------
	void StopDebrief()
	{
		if (GetGame())
		{
			GetGame().GetCallqueue().Remove(PublishDebrief);
			GetGame().GetCallqueue().Remove(PumpReports);
		}
		m_aReportOwners.Clear();
		m_aCatchUp.Clear();
		m_ReportStream = null;
		if (m_ClientReport)
			m_ClientReport.Stop();
		m_ClientReport = null;
		m_bReportPump = false;
		m_iPublished = 0;
	}

	//------------------------------------------------------------------------------------------------
	//! Resolve event-time affiliation from the backend's existing membership intervals.
	string GetReportFactionAt(string identity, float worldSeconds)
	{
		GC_StatsPlayer player = m_mPlayers.Get(identity);
		if (!player)
			return string.Empty;
		float seconds = worldSeconds - m_fStarted;
		for (int i = player.m_aAssignments.Count() - 1; i >= 0; i--)
		{
			GC_StatsAssignment assignment = player.m_aAssignments[i];
			if (seconds >= assignment.m_fFrom && seconds <= assignment.m_fUntil)
				return GC_DebriefText.Short(assignment.m_sFaction);
		}
		return string.Empty;
	}

	//------------------------------------------------------------------------------------------------
	void ~GC_MissionStatsComponent()
	{
		StopDebrief();
	}
}

//! Presentation limits apply before RPC serialization; backend records remain untouched.
class GC_DebriefText
{
	protected static ref map<string, string> s_mRoles = new map<string, string>();

	static int Ordinal(string value)
	{
		if (value.IsEmpty() || value.Length() > 6)
			return -1;
		for (int i; i < value.Length(); i++)
		{
			if ("0123456789".IndexOf(value.Substring(i, 1)) < 0)
				return -1;
		}
		return value.ToInt();
	}

	static string Short(string value, int limit = 80)
	{
		value.Replace("\n", " ");
		value.Replace("\r", " ");
		value.Replace("\t", " ");
		if (value.Length() > limit)
			return value.Substring(0, limit - 3) + "...";
		return value;
	}

	static string Weapon(GC_SessionEvent entry)
	{
		string resource = entry.m_sWeapon;
		if (resource.IsEmpty())
			resource = entry.m_sProjectile;
		string label = FilePath.StripExtension(FilePath.StripPath(resource));
		label.Replace("_", " ");
		return Short(label, 64);
	}

	//! Display the last external hit without changing the event's authoritative kill credit.
	static GC_SessionEvent CombatSource(GC_SessionEvent entry)
	{
		if (entry.m_sType != "damage" && entry.m_LastDamage)
			return entry.m_LastDamage;
		return entry;
	}

	static string CombatDetail(GC_SessionEvent entry)
	{
		GC_SessionEvent source = CombatSource(entry);
		string detail = Weapon(source);
		if (detail.IsEmpty())
			detail = "Unknown source";
		string cause;
		if (entry.m_sDeathCause == "bleeding")
			cause = "Bled to death";
		else if (entry.m_sDeathCause == "respawn")
			cause = "Respawned";
		else if (entry.m_sDeathCause == "suicide")
			cause = "Suicide";
		if (!cause.IsEmpty())
			detail = cause + " · " + detail;
		return Short(detail, 240);
	}

	static string Actor(string name, string kind, string prefab)
	{
		if (kind == "ai")
		{
			string cached;
			if (s_mRoles.Find(prefab, cached))
				return cached;
			string role = FilePath.StripExtension(FilePath.StripPath(prefab));
			role.Replace("Character_", "");
			role.Replace("_", " ");
			if (!prefab.IsEmpty())
			{
				SCR_UIInfo info = GC_Slot.GetPrefabRoleInfo(prefab);
				if (info && !info.GetName().IsEmpty())
					role = WidgetManager.Translate(info.GetName());
			}
			if (!role.IsEmpty())
			{
				cached = Short(role);
				if (s_mRoles.Count() < 256)
					s_mRoles.Set(prefab, cached);
				return Short(cached);
			}
			return "AI";
		}
		if (name.IsEmpty())
			return "Environment / unknown";
		return Short(name);
	}
}
