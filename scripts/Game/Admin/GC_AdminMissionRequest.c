//! One bounded server request per controller; callbacks recheck login and mode ownership.
class GC_AdminMissionRequest
{
	protected GC_LobbyPlayerController m_Controller;
	protected GC_LobbyManager m_Manager;
	protected RestContext m_Context;
	protected ref GC_WebsiteRoutes m_Routes = new GC_WebsiteRoutes();
	protected ref RestCallback m_Callback;
	protected bool m_bBusy;
	protected int m_iRequest;
	protected string m_sAction;
	protected string m_sMission;
	protected string m_sLaunchId;
	protected string m_sLastAuditedLaunchId;
	protected string m_sIdentity;
	protected int m_iPlayer;
	protected int m_iWaits;

	//------------------------------------------------------------------------------------------------
	bool HasAccess()
	{
		return Replication.IsServer() && m_Manager && GC_LobbyManager.GetManager() == m_Manager && m_Controller
			&& GetGame().GetPlayerManager().IsPlayerConnected(m_iPlayer)
			&& GetGame().GetPlayerManager().GetPlayerController(m_iPlayer) == m_Controller
			&& SCR_Global.IsAdmin(m_iPlayer);
	}

	//------------------------------------------------------------------------------------------------
	void Request(GC_LobbyPlayerController controller, string action, string query, int offset, string mission, string launchId, int requestId)
	{
		int player = controller.GetPlayerId();
		if (m_bBusy)
		{
			GC_AdminActionLogger.Log(player, "mission-" + action, mission, "rejected-request-pending");
			controller.GC_SendMissionPart(requestId, "", "Another mission request is pending.", true);
			return;
		}
		m_Controller = controller;
		m_Manager = GC_LobbyManager.GetManager();
		m_iPlayer = player;
		m_iRequest = requestId;
		m_sAction = action;
		m_sMission = mission;
		m_sLaunchId = launchId;
		if (!HasAccess())
		{
			Fail("Rejected: administrator access required.");
			return;
		}
		if (query.Length() > 200 || offset < 0 || offset > 100000
			|| (action != "query" && action != "detail" && action != "launch")
			|| (action != "query" && !GC_MissionServerConnection.IsRequestId(mission))
			|| (action == "launch" && !GC_MissionServerConnection.IsRequestId(launchId)))
		{
			Fail("Invalid mission request.");
			return;
		}
		m_bBusy = true;
		m_iWaits = 0;
		if (action == "launch")
			RequestWebsite(query, offset);
		else
			ReadCatalog(query, offset);
	}

	protected void ReadCatalog(string query, int offset)
	{
		if (!HasAccess())
		{
			Fail("Result withheld: administrator access ended.");
			return;
		}
		GC_MissionCatalog catalog = m_Manager.GC_GetMissionCatalog();
		if (catalog && catalog.IsLoading())
		{
			if (m_iWaits >= 40)
			{
				Fail("Mission catalog is still loading. Please refresh shortly.");
				return;
			}
			m_iWaits++;
			GetGame().GetCallqueue().CallLater(ReadCatalog, 250, false, query, offset);
			return;
		}
		if (catalog && catalog.IsReady())
		{
			string payload;
			if (m_sAction == "query")
				payload = catalog.Query(query, offset);
			else
				payload = catalog.Detail(m_sMission);
			SendCached(payload);
			return;
		}
		if (!catalog || !catalog.AllowLegacyRead())
		{
			Fail("Mission catalog busy. Please try again shortly.");
			return;
		}
		RequestWebsite(query, offset);
	}

	protected void SendCached(string payload)
	{
		int length = payload.Length();
		if (length == 0 || length > 524288)
		{
			Fail("Mission unavailable or too large.");
			return;
		}
		int start;
		while (start < length)
		{
			int end = Math.Min(start + 3600, length);
			while (end < length && (payload.ToAscii(end) & 0xc0) == 0x80)
				end--;
			if (end <= start)
			{
				Fail("Invalid mission response.");
				return;
			}
			m_Controller.GC_SendMissionPart(m_iRequest, payload.Substring(start, end - start), "", false);
			start = end;
		}
		m_bBusy = false;
		GC_AdminActionLogger.Log(m_iPlayer, "mission-" + m_sAction, m_sMission, "served-from-catalog");
		m_Controller.GC_SendMissionPart(m_iRequest, "", "", true);
	}

	protected void RequestWebsite(string query, int offset)
	{
		string status;
		m_Context = GC_MissionServerConnection.Open(status, m_Routes);
		if (!m_Context)
		{
			Fail(status);
			return;
		}
		m_sIdentity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(m_iPlayer);
		if (m_sAction == "launch" && m_sIdentity.IsEmpty())
		{
			Fail("Player identity unavailable.");
			return;
		}
		m_Callback = new RestCallback();
		m_Callback.SetOnSuccess(OnSuccess);
		m_Callback.SetOnError(OnError);
		JsonSaveContext json = new JsonSaveContext();
		if (m_sAction == "query")
		{
			json.WriteValue("search", query);
			json.WriteValue("offset", offset);
			m_Context.POST(m_Callback, m_Routes.m_sQuery, json.SaveToString());
		}
		else if (m_sAction == "detail")
			m_Context.GET(m_Callback, m_Routes.WithId(m_Routes.m_sDetail, m_sMission));
		else
		{
			json.WriteValue("requestId", m_sLaunchId);
			json.WriteValue("missionId", m_sMission);
			json.WriteValue("requesterIdentity", m_sIdentity);
			GC_AdminActionLogger.Log(m_iPlayer, "mission-launch", m_sMission, "submitted-to-website");
			m_Context.POST(m_Callback, m_Routes.m_sLaunch, json.SaveToString());
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void Fail(string reason, string diagnostic = "")
	{
		m_bBusy = false;
		if (diagnostic.IsEmpty())
			diagnostic = reason;
		GC_AdminActionLogger.Log(m_iPlayer, "mission-" + m_sAction, m_sMission, diagnostic);
		if (m_Controller && GC_LobbyManager.GetManager() == m_Manager)
			m_Controller.GC_SendMissionPart(m_iRequest, "", reason, true);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnError(RestCallback callback)
	{
		if (!HasAccess())
		{
			Fail("Result withheld: administrator access ended.");
			return;
		}
		string status = GC_MissionServerConnection.GetFailureStatus(callback);
		string diagnostic = GC_MissionServerConnection.DescribeFailure(callback, status);
		int code = callback.GetHttpCode();
		if (m_sAction == "launch" && status == "#GC-Vote_Unavailable")
		{
			if (code < 400 || code >= 500)
				status = "Launch outcome unknown. Retry Load mission without changing the selection.";
			else
				status = "#GC-Vote_LoadFailed";
		}
		Fail(status, diagnostic);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSuccess(RestCallback callback)
	{
		if (!HasAccess())
		{
			Fail("Result withheld: administrator access ended.");
			return;
		}
		JsonLoadContext json = new JsonLoadContext(false);
		array<string> chunks = {};
		int version;
		if (callback.GetData().Length() > 524288 || !json.LoadFromString(callback.GetData())
			|| !json.ReadValue("version", version) || version != 1 || !json.ReadValue("chunks", chunks) || chunks.Count() > 512)
		{
			Fail("Invalid mission response.");
			return;
		}
		foreach (string part : chunks)
		{
			if (part.Length() > 3600)
			{
				Fail("Mission response exceeds transport limit.");
				return;
			}
		}
		foreach (string chunk : chunks)
			m_Controller.GC_SendMissionPart(m_iRequest, chunk, "", false);
		m_bBusy = false;
		GC_AdminActionLogger.Log(m_iPlayer, "mission-" + m_sAction, m_sMission, "website-response-received");
		if (m_sAction == "launch")
			AuditAcceptedLaunch(chunks);
		m_Controller.GC_SendMissionPart(m_iRequest, "", "", true);
	}

	//------------------------------------------------------------------------------------------------
	protected void AuditAcceptedLaunch(array<string> chunks)
	{
		if (chunks.Count() != 1)
			return;
		JsonLoadContext reply = new JsonLoadContext(false);
		string state, requestId;
		if (!reply.LoadFromString(chunks[0]) || !reply.ReadValue("requestId", requestId)
			|| !reply.ReadValue("status", state))
			return;
		string expected = m_sLaunchId;
		expected.ToLower();
		if (requestId != expected || requestId == m_sLastAuditedLaunchId
			|| (state != "queued" && state != "running" && state != "completed"))
			return;
		m_sLastAuditedLaunchId = requestId;
		GC_AdminActionLogger.Log(m_iPlayer, "mission-launch", m_sMission + " request=" + requestId, "website-launch-accepted");
	}
}
