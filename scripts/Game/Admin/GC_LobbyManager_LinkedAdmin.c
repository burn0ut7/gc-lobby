modded class GC_LobbyManager
{
	protected ref map<int, ref GC_LinkedAdminSession> m_GC_LinkedAdmins = new map<int, ref GC_LinkedAdminSession>();
	protected RestContext m_GC_LinkedAdminContext;
	protected ref GC_WebsiteRoutes m_GC_AdminRoutes = new GC_WebsiteRoutes();
	protected bool m_bGC_LinkedAdminConfigured;

	//------------------------------------------------------------------------------------------------
	void GC_CheckLinkedAdmin(int playerId)
	{
		if (!Replication.IsServer() || GetManager() != this || playerId <= 0 || m_GC_LinkedAdmins.Contains(playerId))
			return;
		if (!m_bGC_LinkedAdminConfigured)
		{
			m_bGC_LinkedAdminConfigured = true;
			string status;
			m_GC_LinkedAdminContext = GC_MissionServerConnection.Open(status, m_GC_AdminRoutes);
		}
		if (m_GC_LinkedAdminContext)
			m_GC_LinkedAdmins.Insert(playerId, new GC_LinkedAdminSession(this, m_GC_LinkedAdminContext, playerId, m_GC_AdminRoutes));
	}

	//------------------------------------------------------------------------------------------------
	void GC_StopLinkedAdmin(int playerId)
	{
		GC_LinkedAdminSession session;
		if (m_GC_LinkedAdmins.Find(playerId, session))
		{
			session.Stop();
			m_GC_LinkedAdmins.Remove(playerId);
		}
	}

	//------------------------------------------------------------------------------------------------
	void GC_StopLinkedAdmins()
	{
		foreach (GC_LinkedAdminSession session : m_GC_LinkedAdmins)
			session.Stop();
		m_GC_LinkedAdmins.Clear();
	}
}
