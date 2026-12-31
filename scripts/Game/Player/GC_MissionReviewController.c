//! Only the owning controller sees its review. The client never supplies a mission or account.
modded class GC_LobbyPlayerController
{
	ref ScriptInvoker m_GC_OnMissionReview = new ScriptInvoker();
	protected ref RestCallback m_GC_ReviewCallback;
	protected string m_sGC_ReviewSteam;
	protected string m_sGC_ReviewScenario;
	protected int m_iGC_ReviewStarted;
	protected int m_iGC_ReviewChecked;
	protected int m_iGC_ReviewSequence;
	protected int m_iGC_ServerReviewSequence;

	//------------------------------------------------------------------------------------------------
	protected bool GC_ReviewPhase()
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		return mode && mode.GetState() == SCR_EGameModeState.POSTGAME;
	}

	//------------------------------------------------------------------------------------------------
	void GC_RequestMissionReview(string vote, string comment = "")
	{
		if (!GC_ReviewPhase() || GetGame().GetPlayerController() != this)
			return;
		m_iGC_ReviewSequence++;
		Rpc(GC_RpcAsk_MissionReview, m_iGC_ReviewSequence, vote, comment);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcAsk_MissionReview(int sequence, string vote, string comment)
	{
		if (!Replication.IsServer() || !GC_ReviewPhase())
			return;
		int playerId = GetPlayerId();
		PlayerManager players = GetGame().GetPlayerManager();
		if (!players || !players.IsPlayerConnected(playerId) || players.GetPlayerController(playerId) != this)
			return;
		if (vote != "status" && vote != "up" && vote != "down" && vote != "comment")
			return;
		if (comment.Length() > 1200 || (vote == "status" && !comment.IsEmpty()))
			return;

		int previous = m_iGC_ReviewStarted;
		if (vote == "status")
			previous = m_iGC_ReviewChecked;
		if (m_GC_ReviewCallback || (previous != 0 && System.GetTickCount(previous) < 400))
		{
			Rpc(GC_RpcDo_MissionReview, sequence, "busy", 0, 0, "", false);
			return;
		}
		if (vote == "status")
			m_iGC_ReviewChecked = System.GetTickCount();
		else
			m_iGC_ReviewStarted = System.GetTickCount();
		m_iGC_ServerReviewSequence = sequence;
		m_sGC_ReviewSteam = GC_PlayerPlatformIdentity.SteamId(playerId);
		m_sGC_ReviewScenario = GC_MissionServerConnection.Scenario();
		if (m_sGC_ReviewSteam.IsEmpty())
		{
			GC_SendMissionReview("link");
			return;
		}
		if (m_sGC_ReviewScenario.IsEmpty())
		{
			GC_SendMissionReview("unlisted");
			return;
		}

		string status;
		GC_WebsiteRoutes routes = new GC_WebsiteRoutes();
		RestContext context = GC_MissionServerConnection.Open(status, routes);
		if (!context)
		{
			GC_SendMissionReview("offline");
			return;
		}

		JsonSaveContext body = new JsonSaveContext();
		body.WriteValue("scenario", m_sGC_ReviewScenario);
		body.WriteValue("steamId", m_sGC_ReviewSteam);
		body.WriteValue("vote", vote);
		if (!comment.IsEmpty())
			body.WriteValue("comment", comment);
		m_GC_ReviewCallback = new RestCallback();
		m_GC_ReviewCallback.SetOnSuccess(GC_ReceiveMissionReview);
		m_GC_ReviewCallback.SetOnError(GC_ReceiveMissionReview);
		GetGame().GetCallqueue().CallLater(GC_ReviewExpired, (routes.m_iTimeoutSeconds + 2) * 1000, false, m_iGC_ServerReviewSequence);
		context.POST(m_GC_ReviewCallback, routes.m_sReviews, body.SaveToString());
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ReviewExpired(int sequence)
	{
		if (m_GC_ReviewCallback && sequence == m_iGC_ServerReviewSequence)
			GC_SendMissionReview("offline");
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ReceiveMissionReview(RestCallback callback)
	{
		if (!callback || callback != m_GC_ReviewCallback)
			return;

		int code = callback.GetHttpCode();
		if (code != 200 || callback.GetData().Length() > 4096)
		{
			if (code == 400)
				GC_SendMissionReview("invalid");
			else
				GC_SendMissionReview("offline");
			return;
		}

		JsonLoadContext json = new JsonLoadContext(false);
		string state, mine;
		int up, down;
		bool canComment;
		if (!json.LoadFromString(callback.GetData()) || !json.ReadValue("state", state)
			|| !json.ReadValue("up", up) || !json.ReadValue("down", down) || up < 0 || down < 0)
		{
			GC_SendMissionReview("offline");
			return;
		}

		if (state == "reviewed")
			json.ReadValue("mine", mine);
		json.ReadValue("canComment", canComment);
		GC_SendMissionReview(state, up, down, mine, canComment);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_SendMissionReview(string state, int up = 0, int down = 0, string mine = "", bool canComment = false)
	{
		GetGame().GetCallqueue().Remove(GC_ReviewExpired);
		m_GC_ReviewCallback = null;
		if (!Replication.IsServer() || !GC_ReviewPhase())
			return;
		PlayerManager players = GetGame().GetPlayerManager();
		int playerId = GetPlayerId();
		if (!players || !players.IsPlayerConnected(playerId) || players.GetPlayerController(playerId) != this
			|| GC_PlayerPlatformIdentity.SteamId(playerId) != m_sGC_ReviewSteam || GC_MissionServerConnection.Scenario() != m_sGC_ReviewScenario)
			return;
		Rpc(GC_RpcDo_MissionReview, m_iGC_ServerReviewSequence, state, up, down, mine, canComment);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDo_MissionReview(int sequence, string state, int up, int down, string mine, bool canComment)
	{
		if (sequence == m_iGC_ReviewSequence && GC_ReviewPhase() && GetGame().GetPlayerController() == this)
			m_GC_OnMissionReview.Invoke(state, up, down, mine, canComment);
	}
}
