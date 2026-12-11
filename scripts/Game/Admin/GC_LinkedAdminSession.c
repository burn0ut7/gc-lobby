//! The website returns independent membership and session-admin decisions for the same Steam connection.
class GC_LinkedAdminSession
{
	protected GC_LobbyManager m_Manager;
	protected RestContext m_Context;
	protected ref GC_WebsiteRoutes m_Routes;
	protected PlayerController m_Controller;
	protected ref RestCallback m_Callback;
	protected string m_sSteamId;
	protected string m_sLastOutcome;
	protected int m_iPlayerId;
	protected int m_iConnectionChecks;
	protected float m_fNextCheck;
	protected float m_fExpires;
	protected bool m_bGranted;
	protected bool m_bAdminCheckEnded;
	protected float m_fTagExpires;
	protected bool m_bStopped;

	//------------------------------------------------------------------------------------------------
	void GC_LinkedAdminSession(GC_LobbyManager manager, RestContext context, int playerId, GC_WebsiteRoutes routes)
	{
		m_Manager = manager;
		m_Context = context;
		m_Routes = routes;
		m_iPlayerId = playerId;
		m_bAdminCheckEnded = SCR_Global.IsAdmin(playerId);
		GetGame().GetCallqueue().CallLater(Tick, Math.RandomInt(1000, 6000));
	}

	//------------------------------------------------------------------------------------------------
	protected bool OwnsConnection()
	{
		PlayerManager players = GetGame().GetPlayerManager();
		return m_Controller && players.IsPlayerConnected(m_iPlayerId)
			&& players.GetPlayerController(m_iPlayerId) == m_Controller;
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsCurrent()
	{
		return !m_bStopped && Replication.IsServer() && GC_LobbyManager.GetManager() == m_Manager && OwnsConnection();
	}

	//------------------------------------------------------------------------------------------------
	protected void Tick()
	{
		if (m_bStopped || GC_LobbyManager.GetManager() != m_Manager)
			return;
		PlayerManager players = GetGame().GetPlayerManager();
		if (!m_Controller)
			m_Controller = players.GetPlayerController(m_iPlayerId);
		PlatformKind platform = players.GetPlatformKind(m_iPlayerId);
		if (platform != PlatformKind.STEAM && m_fTagExpires > 0 && IsCurrent())
			SetNewGuy(false);
		if (!IsCurrent() || platform == PlatformKind.NONE)
		{
			m_iConnectionChecks++;
			if (m_iConnectionChecks < 10)
				GetGame().GetCallqueue().CallLater(Tick, 1000);
			return;
		}
		if (platform != PlatformKind.STEAM)
			return;
		CheckNativeLogout(players);
		float now = GetGame().GetWorld().GetWorldTime() * 0.001;
		if (m_fTagExpires > 0 && now >= m_fTagExpires)
			SetNewGuy(false);
		if (m_bGranted && now >= m_fExpires)
			Revoke("expired");
		GetGame().GetCallqueue().CallLater(Tick, 5000);
		if (m_Callback || now < m_fNextCheck)
			return;
		string steamId = GC_PlayerPlatformIdentity.SteamId(m_iPlayerId);
		if (steamId.IsEmpty())
		{
			SetNewGuy(false);
			Audit("rejected-unresolved-steam");
			return;
		}
		if (!m_sSteamId.IsEmpty() && m_sSteamId != steamId)
		{
			Audit("rejected-identity-changed");
			Stop();
			return;
		}
		m_sSteamId = steamId;
		m_fNextCheck = now + Math.RandomInt(35, 46);
		m_Callback = new RestCallback();
		m_Callback.SetOnSuccess(OnResponse);
		m_Callback.SetOnError(OnError);
		m_Context.GET(m_Callback, m_Routes.WithId(m_Routes.m_sAdmin, steamId));
	}

	//------------------------------------------------------------------------------------------------
	protected void OnResponse(RestCallback callback)
	{
		if (!IsCurrent())
			return;
		m_Callback = null;
		if (GC_PlayerPlatformIdentity.SteamId(m_iPlayerId) != m_sSteamId)
		{
			Audit("rejected-identity-changed");
			Stop();
			return;
		}
		JsonLoadContext json = new JsonLoadContext(false);
		int version;
		bool allowed;
		if (callback.GetData().Length() > 256 || !json.LoadFromString(callback.GetData())
			|| !json.ReadValue("version", version) || version != 1 || !json.ReadValue("allowed", allowed))
		{
			SetNewGuy(false);
			Audit("rejected-invalid-response");
			return;
		}
		bool newGuy;
		int rgb;
		if (json.ReadValue("newGuy", newGuy) && newGuy)
		{
			if (!json.ReadValue("newGuyColor", rgb))
				rgb = -1;
			SetNewGuy(true, rgb);
		}
		else
			SetNewGuy(false);
		PlayerManager players = GetGame().GetPlayerManager();
		CheckNativeLogout(players);
		if (m_bAdminCheckEnded)
			return;
		if (!allowed)
		{
			if (m_bGranted)
				Revoke("revoked-by-website");
			else
				Audit("rejected-ineligible");
			return;
		}

		if (!m_bGranted)
		{
			if (SCR_Global.IsAdmin(m_iPlayerId))
				return;
			m_bGranted = players.GivePlayerRole(m_iPlayerId, EPlayerRole.SESSION_ADMINISTRATOR);
			if (!m_bGranted)
			{
				Audit("rejected-native-role");
				return;
			}
			Audit("native-role-granted");
			m_Manager.GC_ObserveAdminLogin(m_iPlayerId, "linked-account");
		}
		m_fExpires = GetGame().GetWorld().GetWorldTime() * 0.001 + 90;
	}

	//------------------------------------------------------------------------------------------------
	//! Native logout ends automatic access for the connection. Membership can still change.
	protected void CheckNativeLogout(PlayerManager players)
	{
		if (!m_bGranted || players.HasPlayerRole(m_iPlayerId, EPlayerRole.SESSION_ADMINISTRATOR))
			return;
		m_bGranted = false;
		m_bAdminCheckEnded = true;
		Audit("native-role-ended");
	}

	//------------------------------------------------------------------------------------------------
	protected void SetNewGuy(bool newGuy, int rgb = -1)
	{
		m_fTagExpires = 0;
		if (newGuy)
			m_fTagExpires = GetGame().GetWorld().GetWorldTime() * 0.001 + 90;
		m_Manager.PublishNewPlayer(m_iPlayerId, SCR_PlayerIdentityUtils.GetPlayerIdentityId(m_iPlayerId), newGuy, rgb);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnError(RestCallback callback)
	{
		if (!IsCurrent())
			return;
		m_Callback = null;
		SetNewGuy(false);
		if (callback.GetHttpCode() == 429)
			m_fNextCheck = GetGame().GetWorld().GetWorldTime() * 0.001 + Math.RandomInt(5, 16);
		Audit("website-unavailable");
	}

	//------------------------------------------------------------------------------------------------
	protected void Revoke(string reason)
	{
		if (!m_bGranted || !OwnsConnection())
			return;
		PlayerManager players = GetGame().GetPlayerManager();
		if (players.HasPlayerRole(m_iPlayerId, EPlayerRole.SESSION_ADMINISTRATOR)
			&& !players.ClearPlayerRole(m_iPlayerId, EPlayerRole.SESSION_ADMINISTRATOR))
		{
			Audit("revoke-failed");
			return;
		}
		m_bGranted = false;
		Audit(reason);
	}

	//------------------------------------------------------------------------------------------------
	protected void Audit(string outcome)
	{
		if (outcome == m_sLastOutcome)
			return;
		m_sLastOutcome = outcome;
		GC_AdminActionLogger.Log(m_iPlayerId, "linked-auto-admin", "website Arma GM", outcome);
	}

	//------------------------------------------------------------------------------------------------
	void Stop()
	{
		if (IsCurrent())
			SetNewGuy(false);
		m_bStopped = true;
		GetGame().GetCallqueue().Remove(Tick);
		Revoke("session-ended");
	}
}
