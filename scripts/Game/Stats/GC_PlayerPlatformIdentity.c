//! Server-observed platform identity. Never accept a Steam ID supplied through a player RPC.
class GC_PlayerPlatformIdentity
{
	//------------------------------------------------------------------------------------------------
	//! Platform family only. No console account identifier or client-reported OS.
	static string Platform(int playerId)
	{
		if (!Replication.IsServer() || playerId <= 0)
			return string.Empty;

		PlayerManager players = GetGame().GetPlayerManager();
		if (!players || !players.IsPlayerConnected(playerId))
			return string.Empty;

		switch (players.GetPlatformKind(playerId))
		{
			case PlatformKind.STEAM:
				return "steam";
			case PlatformKind.XBOX:
				return "xbox";
			case PlatformKind.PSN:
				return "psn";
		}

		return string.Empty;
	}

	//------------------------------------------------------------------------------------------------
	static string SteamId(int playerId)
	{
		if (!Replication.IsServer() || playerId <= 0)
			return string.Empty;
		PlayerManager players = GetGame().GetPlayerManager();
		if (!players || !players.IsPlayerConnected(playerId) || players.GetPlatformKind(playerId) != PlatformKind.STEAM)
			return string.Empty;
		// The installed API is obsolete with no replacement platform-ID accessor.
		// A missing/malformed result stays unavailable; the website validates SteamID64 bits.
		BackendApi backend = GetGame().GetBackendApi();
		if (!backend)
			return string.Empty;
		string steamId = backend.GetPlayerPlatformId(playerId);
		if (IsSteamId(steamId))
			return steamId;
		return string.Empty;
	}

	//------------------------------------------------------------------------------------------------
	static bool IsSteamId(string steamId)
	{
		if (steamId.Length() != 17)
			return false;
		for (int i; i < steamId.Length(); i++)
		{
			if (!"0123456789".Contains(steamId.Substring(i, 1)))
				return false;
		}
		return true;
	}
}
