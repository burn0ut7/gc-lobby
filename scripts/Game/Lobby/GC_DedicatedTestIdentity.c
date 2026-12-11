#ifdef ENABLE_DIAG
//! The stock helper synthesizes Peer Tool IDs but raises Debug.Error on an
//! offline dedicated server. Both Lobby and the engine's editable-entity code
//! call this static API directly, with no identity-provider event to subscribe to.
modded class SCR_PlayerIdentityUtils
{
	//------------------------------------------------------------------------------------------------
	static override UUID GetPlayerIdentityId(int playerId)
	{
		if (playerId <= 0 || !Replication.IsServer() || RplSession.Mode() != RplMode.Dedicated || !GC_LobbyGameMode.GetGameMode())
			return super.GetPlayerIdentityId(playerId);

		// Workbench launches the saved world directly. Configured servers keep
		// the stock authentication path even in diagnostic builds.
		string world, config;
		if (!System.GetCLIParam("server", world) || !world.EndsWith(".ent") || System.GetCLIParam("config", config))
			return super.GetPlayerIdentityId(playerId);

		BackendApi backend = GetGame().GetBackendApi();
		if (backend)
		{
			string identity = backend.GetPlayerIdentityId(playerId);
			if (!identity.IsEmpty() && identity != "00000000-0000-0000-0000-000000000000")
				return identity;
		}

		// Session only. Never derive a claim from the client's display name.
		return "00bbbddd-4743-4000-8000-00" + playerId.ToString(10, true);
	}
}
#endif
