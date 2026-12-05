modded class GC_LobbyManager
{
	protected ref set<int> m_GC_ObservedAdminLogins = new set<int>();

	//------------------------------------------------------------------------------------------------
	//! The native role is authoritative. Multiple notifications for one grant share a single audit record.
	void GC_ObserveAdminLogin(int playerId, string source = "native-role")
	{
		if (!Replication.IsServer() || GetManager() != this || playerId <= 0)
			return;
		PlayerManager players = GetGame().GetPlayerManager();
		if (!players.IsPlayerConnected(playerId) || !SCR_Global.IsAdmin(playerId))
		{
			GC_ForgetAdminLogin(playerId);
			return;
		}
		if (m_GC_ObservedAdminLogins.Contains(playerId))
			return;
		m_GC_ObservedAdminLogins.Insert(playerId);
		string context = string.Format("source=%1 roles=%2", source, players.GetPlayerRoles(playerId));
		GC_AdminActionLogger.Log(playerId, "admin-login", context, "applied", playerId);
	}

	//------------------------------------------------------------------------------------------------
	void GC_ForgetAdminLogin(int playerId)
	{
		m_GC_ObservedAdminLogins.RemoveItem(playerId);
	}
}
