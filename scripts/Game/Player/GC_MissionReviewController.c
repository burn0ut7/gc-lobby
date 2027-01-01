//! Only the owning controller sees its review. The client never supplies a mission or account.
modded class GC_LobbyPlayerController
{
	// GenericEntity.Rpc supports eight payload arguments.
	protected static const int GC_REVIEW_COMMENT = 1;
	protected static const int GC_REVIEW_ANONYMOUS = 2;
	ref ScriptInvoker m_GC_OnMissionReview = new ScriptInvoker();
	ref ScriptInvoker m_GC_OnReviewModeration = new ScriptInvoker();
	protected string m_sGC_ReviewAdminAction;
	protected string m_sGC_ReviewAdminTarget;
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
	void GC_RequestMissionReview(string vote, string comment = "", bool anonymous = false, string revision = "", int offset = 0)
	{
		if (!GC_ReviewPhase() || GetGame().GetPlayerController() != this)
			return;
		m_iGC_ReviewSequence++;
		Rpc(GC_RpcAsk_MissionReview, m_iGC_ReviewSequence, vote, comment, anonymous, revision, offset);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcAsk_MissionReview(int sequence, string vote, string comment, bool anonymous, string revision, int offset)
	{
		if (!Replication.IsServer())
			return;
		int playerId = GetPlayerId();
		bool admin = vote == "moderate" || vote == "remove";
		if (admin && (!GC_ReviewPhase() || !GC_AdminSession.HasAccess(this)))
		{
			GC_AdminActionLogger.Log(playerId, "review-" + vote, "current mission", "rejected-not-authenticated");
			return;
		}
		PlayerManager players = GetGame().GetPlayerManager();
		if (!GC_ReviewPhase() || !players || !players.IsPlayerConnected(playerId) || players.GetPlayerController(playerId) != this)
			return;
		bool editing = vote == "edit-up" || vote == "edit-down";
		bool needsId = editing || vote == "delete" || vote == "remove";
		if (!admin && !editing && vote != "status" && vote != "up" && vote != "down" && vote != "delete")
			return;
		if ((needsId && !GC_MissionServerConnection.IsRequestId(revision)) || (!needsId && !revision.IsEmpty())
			|| offset < 0 || offset > 100000 || (!admin && offset != 0) || comment.Length() > 1200
			|| ((admin || vote == "status" || vote == "delete") && (!comment.IsEmpty() || anonymous)))
		{
			if (admin)
				GC_AdminActionLogger.Log(playerId, "review-" + vote, "current mission", "rejected-invalid");
			return;
		}

		int previous = m_iGC_ReviewStarted;
		bool reading = vote == "status" || vote == "moderate";
		if (reading)
			previous = m_iGC_ReviewChecked;
		if (m_GC_ReviewCallback || (previous != 0 && System.GetTickCount(previous) < 400))
		{
			if (admin)
			{
				GC_AdminActionLogger.Log(playerId, "review-" + vote, "current mission", "rejected-busy");
				Rpc(GC_RpcDo_ReviewModeration, sequence, "busy", "", "", false);
			}
			else
				Rpc(GC_RpcDo_MissionReview, sequence, "busy", 0, 0, "", 0, "", "");
			return;
		}
		if (reading)
			m_iGC_ReviewChecked = System.GetTickCount();
		else
			m_iGC_ReviewStarted = System.GetTickCount();
		m_iGC_ServerReviewSequence = sequence;
		m_sGC_ReviewSteam = GC_PlayerPlatformIdentity.SteamId(playerId);
		m_sGC_ReviewScenario = GC_MissionServerConnection.Scenario();
		if (admin)
		{
			m_sGC_ReviewAdminAction = "review-" + vote;
			m_sGC_ReviewAdminTarget = "mission=" + m_sGC_ReviewScenario + " offset=" + offset.ToString();
		}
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
		if (admin)
		{
			body.WriteValue("offset", offset);
			if (vote == "remove")
				body.WriteValue("target", revision);
			GC_AdminActionLogger.Log(playerId, m_sGC_ReviewAdminAction, m_sGC_ReviewAdminTarget, "submitted");
		}
		else
		{
			if (vote != "status" && vote != "delete")
				body.WriteValue("anonymous", anonymous);
			if (needsId)
				body.WriteValue("revision", revision);
		}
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
		string state, mine, comment, revision;
		int up, down;
		bool canComment, anonymous, deleted, conflict;
		if (!json.LoadFromString(callback.GetData()) || !json.ReadValue("state", state))
		{
			GC_SendMissionReview("offline");
			return;
		}
		if (!m_sGC_ReviewAdminAction.IsEmpty())
		{
			bool more;
			if (state == "moderate")
			{
				json.ReadValue("target", revision);
				if (!json.ReadValue("body", comment) || comment.Length() > 1200 || !json.ReadValue("more", more)
					|| (!revision.IsEmpty() && !GC_MissionServerConnection.IsRequestId(revision)))
				{
					GC_SendMissionReview("offline");
					return;
				}
			}
			else if (state != "empty" && state != "removed" && state != "stale" && state != "denied" && state != "unlisted")
				state = "offline";
			GC_SendMissionReview(state, canComment: more, comment: comment, revision: revision);
			return;
		}
		if (!json.ReadValue("up", up) || !json.ReadValue("down", down) || up < 0 || down < 0)
		{
			GC_SendMissionReview("offline");
			return;
		}
		if (state == "reviewed")
		{
			json.ReadValue("mine", mine);
			json.ReadValue("deleted", deleted);
			json.ReadValue("conflict", conflict);
			if (deleted)
				state = "deleted";
			else if (conflict)
				state = "conflict";
			else if (json.ReadValue("revision", revision))
			{
				json.ReadValue("canEditComment", canComment);
				json.ReadValue("myComment", comment);
				if (!GC_MissionServerConnection.IsRequestId(revision) || !json.ReadValue("anonymous", anonymous)
					|| comment.Length() > 1200 || (mine != "up" && mine != "down"))
				{
					GC_SendMissionReview("offline");
					return;
				}
			}
		}
		else if (state == "ready")
			json.ReadValue("canComment", canComment);
		GC_SendMissionReview(state, up, down, mine, canComment, comment, anonymous, revision);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_SendMissionReview(string state, int up = 0, int down = 0, string mine = "", bool canComment = false,
		string comment = "", bool anonymous = false, string revision = "")
	{
		GetGame().GetCallqueue().Remove(GC_ReviewExpired);
		m_GC_ReviewCallback = null;
		string action = m_sGC_ReviewAdminAction;
		m_sGC_ReviewAdminAction = "";
		if (!Replication.IsServer() || !GC_ReviewPhase())
			return;
		if (!action.IsEmpty())
		{
			if (!GC_AdminSession.HasAccess(this))
				return;
			GC_AdminActionLogger.Log(GetPlayerId(), action, m_sGC_ReviewAdminTarget, state);
		}
		PlayerManager players = GetGame().GetPlayerManager();
		int playerId = GetPlayerId();
		if (!players || !players.IsPlayerConnected(playerId) || players.GetPlayerController(playerId) != this
			|| GC_PlayerPlatformIdentity.SteamId(playerId) != m_sGC_ReviewSteam || GC_MissionServerConnection.Scenario() != m_sGC_ReviewScenario)
			return;
		if (!action.IsEmpty())
		{
			Rpc(GC_RpcDo_ReviewModeration, m_iGC_ServerReviewSequence, state, comment, revision, canComment);
			return;
		}
		int flags;
		if (canComment)
			flags |= GC_REVIEW_COMMENT;
		if (anonymous)
			flags |= GC_REVIEW_ANONYMOUS;
		Rpc(GC_RpcDo_MissionReview, m_iGC_ServerReviewSequence, state, up, down, mine, flags, comment, revision);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDo_MissionReview(int sequence, string state, int up, int down, string mine, int flags,
		string comment, string revision)
	{
		if (sequence == m_iGC_ReviewSequence && GC_ReviewPhase() && GetGame().GetPlayerController() == this)
			m_GC_OnMissionReview.Invoke(state, up, down, mine, (flags & GC_REVIEW_COMMENT) != 0,
				comment, (flags & GC_REVIEW_ANONYMOUS) != 0, revision);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDo_ReviewModeration(int sequence, string state, string comment, string target, bool more)
	{
		if (sequence == m_iGC_ReviewSequence && GC_ReviewPhase() && GC_AdminSession.HasAccess(this)
			&& GetGame().GetPlayerController() == this)
			m_GC_OnReviewModeration.Invoke(state, comment, target, more);
	}
}
