class GC_NewGuyHighlight
{
	string m_sIdentity;
	int m_iRGB;
}

//! Extends only GC Lobby's own manager. No base-game behavior or player ownership changes.
modded class GC_LobbyManager
{
	protected ref map<int, ref GC_NewGuyHighlight> m_mGC_NewPlayers = new map<int, ref GC_NewGuyHighlight>();

	//------------------------------------------------------------------------------------------------
	//! A negative color means the player has no membership highlight.
	int GetNewGuyColor(int playerId)
	{
		if (GetManager() != this || m_bShutdown || playerId <= 0)
			return -1;
		GC_NewGuyHighlight entry;
		if (m_mGC_NewPlayers.Find(playerId, entry)
			&& GetGame().GetPlayerManager().IsPlayerConnected(playerId)
			&& GetPlayerVoiceIdentity(playerId) == entry.m_sIdentity)
			return entry.m_iRGB;
		return -1;
	}

	//------------------------------------------------------------------------------------------------
	void PublishNewPlayer(int playerId, string identity, bool isNew, int rgb = -1)
	{
		if (!Replication.IsServer() || GetManager() != this || m_bShutdown)
			return;
		if (isNew && (playerId <= 0 || identity.IsEmpty()
			|| !GetGame().GetPlayerManager().IsPlayerConnected(playerId)
			|| SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId) != identity))
			return;
		if (!isNew)
			rgb = -1;
		else if (rgb < 0 || rgb > 0xFFFFFF)
			rgb = GC_LobbyPalette.NEW_GUY_FALLBACK_RGB;
		GC_NewGuyHighlight existing;
		bool present = m_mGC_NewPlayers.Find(playerId, existing);
		if ((!isNew && !present) || (isNew && present && existing.m_sIdentity == identity && existing.m_iRGB == rgb))
			return;
		GC_ApplyNewPlayer(playerId, identity, rgb);
		Rpc(GC_RpcDo_NewPlayer, playerId, identity, rgb);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ApplyNewPlayer(int playerId, string identity, int rgb)
	{
		if (rgb >= 0)
		{
			GC_NewGuyHighlight entry = new GC_NewGuyHighlight();
			entry.m_sIdentity = identity;
			entry.m_iRGB = rgb;
			m_mGC_NewPlayers.Set(playerId, entry);
		}
		else
			m_mGC_NewPlayers.Remove(playerId);
		m_OnPlayerRoleChanged.Invoke(playerId);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void GC_RpcDo_NewPlayer(int playerId, string identity, int rgb)
	{
		if (!Replication.IsServer() && GetManager() == this && !m_bShutdown)
			GC_ApplyNewPlayer(playerId, identity, rgb);
	}

	//------------------------------------------------------------------------------------------------
	override void OnPlayerDisconnected(int playerId, KickCauseCode cause, int timeout)
	{
		PublishNewPlayer(playerId, string.Empty, false);
		super.OnPlayerDisconnected(playerId, cause, timeout);
	}

	//------------------------------------------------------------------------------------------------
	override protected bool RplSave(ScriptBitWriter writer)
	{
		if (!super.RplSave(writer))
			return false;
		writer.WriteInt(m_mGC_NewPlayers.Count());
		foreach (int playerId, GC_NewGuyHighlight entry : m_mGC_NewPlayers)
		{
			writer.WriteInt(playerId);
			writer.WriteString(entry.m_sIdentity);
			writer.WriteInt(entry.m_iRGB);
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override protected bool RplLoad(ScriptBitReader reader)
	{
		if (!super.RplLoad(reader))
			return false;
		int count;
		if (!reader.ReadInt(count) || count < 0 || count > 256)
			return false;
		m_mGC_NewPlayers.Clear();
		for (int index; index < count; index++)
		{
			int playerId;
			string identity;
			int rgb;
			if (!reader.ReadInt(playerId) || !reader.ReadString(identity) || !reader.ReadInt(rgb))
				return false;
			GC_ApplyNewPlayer(playerId, identity, rgb);
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override void OnGameEnd()
	{
		m_mGC_NewPlayers.Clear();
		super.OnGameEnd();
	}
}
