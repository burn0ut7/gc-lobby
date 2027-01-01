//! Navigation never requests data. Ownership at POSTGAME identifies the local roster entry once.
modded class GC_LobbyPlayerController
{
	protected bool m_bGC_ReportStarted;
	protected bool m_bGC_ReportRegistered;
	protected int m_iGC_SentAtJoin;
	protected int m_iGC_CatchUp = -1;
	protected int m_iGC_LocalIndex = -2;

	//------------------------------------------------------------------------------------------------
	int GC_LocalReportIndex()
	{
		return m_iGC_LocalIndex;
	}

	//------------------------------------------------------------------------------------------------
	void GC_BeginReport()
	{
		if (m_bGC_ReportStarted || GetGame().GetPlayerController() != this || !GC_MissionStatsComponent.GetReportSource())
			return;
		m_bGC_ReportStarted = true;
		if (Replication.IsServer())
			GC_RpcAsk_BeginReport();
		else
			Rpc(GC_RpcAsk_BeginReport);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcAsk_BeginReport()
	{
		GC_MissionStatsComponent stats = GC_MissionStatsComponent.GetReportSource();
		if (!Replication.IsServer() || !stats || m_bGC_ReportRegistered || GetGame().GetPlayerManager().GetPlayerController(GetPlayerId()) != this)
			return;
		m_bGC_ReportRegistered = true;
		stats.RegisterReportOwner(this);
	}

	//------------------------------------------------------------------------------------------------
	void GC_SendReportIndex(int ordinal, int sent)
	{
		m_iGC_SentAtJoin = sent;
		if (GetGame().GetPlayerController() == this)
			GC_RpcDo_ReportIndex(ordinal, sent);
		else
			Rpc(GC_RpcDo_ReportIndex, ordinal, sent);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDo_ReportIndex(int ordinal, int sent)
	{
		GC_MissionStatsComponent stats = GC_MissionStatsComponent.GetReportSource();
		if (!stats || GetGame().GetPlayerController() != this)
			return;
		m_iGC_LocalIndex = ordinal;
		GC_DebriefCache cache = stats.ClientReport();
		cache.m_OnChanged.Invoke();
		// Allow packets already in flight on the mode entity to arrive before requesting a gap.
		if (cache.NextPacket() < sent && !Replication.IsServer())
			GetGame().GetCallqueue().CallLater(GC_CheckReportPrefix, 100, false, sent);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_CheckReportPrefix(int sent)
	{
		GC_MissionStatsComponent stats = GC_MissionStatsComponent.GetReportSource();
		if (!stats || GetGame().GetPlayerController() != this)
			return;
		int next = stats.ClientReport().NextPacket();
		if (next < sent)
			Rpc(GC_RpcAsk_ReportPrefix, next);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcAsk_ReportPrefix(int next)
	{
		GC_MissionStatsComponent stats = GC_MissionStatsComponent.GetReportSource();
		if (!Replication.IsServer() || !stats || !m_bGC_ReportRegistered || m_iGC_CatchUp >= 0
			|| next < 0 || next >= m_iGC_SentAtJoin || GetGame().GetPlayerManager().GetPlayerController(GetPlayerId()) != this)
			return;
		// At most one replay per controller, bounded by the server's own publication watermark.
		m_iGC_CatchUp = next;
		stats.QueueCatchUp(this);
	}

	//------------------------------------------------------------------------------------------------
	bool GC_SendCatchUp(GC_DebriefStream stream)
	{
		if (!Replication.IsServer() || m_iGC_CatchUp < 0 || m_iGC_CatchUp >= m_iGC_SentAtJoin)
			return false;
		GC_DebriefPacket packet = stream.Packet(m_iGC_CatchUp);
		Rpc(GC_RpcDo_ReportPrefix, m_iGC_CatchUp, packet.m_aRows, packet.m_aEvents);
		m_iGC_CatchUp++;
		return m_iGC_CatchUp < m_iGC_SentAtJoin;
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDo_ReportPrefix(int index, array<string> rows, array<int> events)
	{
		GC_MissionStatsComponent stats = GC_MissionStatsComponent.GetReportSource();
		if (stats && GetGame().GetPlayerController() == this)
			stats.ClientReport().Receive(index, rows, events);
	}

	//------------------------------------------------------------------------------------------------
	void GC_ResetReportOwner()
	{
		GetGame().GetCallqueue().Remove(GC_CheckReportPrefix);
		m_bGC_ReportStarted = false;
		m_bGC_ReportRegistered = false;
		m_iGC_CatchUp = -1;
		m_iGC_SentAtJoin = 0;
		m_iGC_LocalIndex = -2;
	}
}
