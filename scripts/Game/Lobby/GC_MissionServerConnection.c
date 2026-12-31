//! Relative paths only. Dynamic values and pagination stay under caller control.
class GC_WebsiteRoutes
{
	string m_sQuery = "api/v1/catalog/selection/query";
	string m_sDetail = "api/v1/catalog/selection/{id}";
	string m_sLaunch = "api/v1/catalog/selection/launch";
	string m_sSnapshot = "api/v1/catalog/selection/snapshot";
	string m_sReviews = "api/v1/catalog/reviews";
	string m_sVoting = "api/v1/catalog/voting";
	string m_sVoteLaunch = "api/v1/catalog/voting/launch";
	string m_sVoteStatus = "api/v1/catalog/voting/launch/{id}";
	string m_sAdmin = "api/v1/players/steam/{id}/game-admin";
	string m_sAdminChanges = "api/v1/players/game-admin/changes";
	string m_sModerationSteam = "api/v1/players/moderation/steam";
	string m_sFirstVisit = "api/v1/players/{id}/first-visit";
	int m_iTimeoutSeconds;
	string m_sEvent = "api/game/events/{id}/briefing";
	string m_sBriefing = "api/game/launch/{id}/briefing";

	//------------------------------------------------------------------------------------------------
	string WithId(string path, string id)
	{
		path.Replace("{id}", id);
		return path;
	}

	//------------------------------------------------------------------------------------------------
	protected bool ReadPath(JsonLoadContext json, string key, inout string path, bool needsId = false)
	{
		string value;
		if (!json.DoesKeyExist(key))
			return true;
		if (!json.ReadValue(key, value))
			return false;
		string check = value;
		int ids = check.Replace("{id}", "x");
		if (ids > 1 || (ids == 1) != needsId || check.IsEmpty() || check.StartsWith("/") || check.Contains("//"))
			return false;
		for (int i; i < check.Length(); i++)
		{
			if (!"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/_-.~".Contains(check.Substring(i, 1)))
				return false;
		}
		array<string> segments = {};
		check.Split("/", segments, true);
		if (segments.Contains(".") || segments.Contains(".."))
			return false;
		path = value;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	bool Load(JsonLoadContext json)
	{
		if (!json.DoesKeyExist("routes"))
			return true;
		if (!json.StartObject("routes"))
			return false;
		return ReadPath(json, "query", m_sQuery) && ReadPath(json, "detail", m_sDetail, true)
			&& ReadPath(json, "launch", m_sLaunch) && ReadPath(json, "snapshot", m_sSnapshot)
			&& ReadPath(json, "reviews", m_sReviews)
			&& ReadPath(json, "voting", m_sVoting) && ReadPath(json, "voteLaunch", m_sVoteLaunch)
			&& ReadPath(json, "voteStatus", m_sVoteStatus, true) && ReadPath(json, "admin", m_sAdmin, true)
			&& ReadPath(json, "adminChanges", m_sAdminChanges)
			&& ReadPath(json, "moderationSteam", m_sModerationSteam)
			&& ReadPath(json, "firstVisit", m_sFirstVisit, true)
			&& ReadPath(json, "briefing", m_sBriefing, true) && ReadPath(json, "event", m_sEvent, true);
	}
}

//! Private machine credentials shared by voting and authenticated admin catalogue requests.
class GC_MissionServerConnection
{
	static string Scenario()
	{
		MissionHeader header = GetGame().GetMissionHeader();
		if (!header)
			return string.Empty;

		string resource = header.GetHeaderResourceName();
		if (resource.Length() < 18 || resource.Substring(0, 1) != "{" || resource.Substring(17, 1) != "}")
			return string.Empty;
		string guid = resource.Substring(1, 16);
		guid.ToUpper();
		for (int i; i < 16; i++)
		{
			if (!"0123456789ABCDEF".Contains(guid.Substring(i, 1)))
				return string.Empty;
		}
		return guid;
	}

	//------------------------------------------------------------------------------------------------
	static bool IsRequestId(string value)
	{
		if (value.Length() != 36)
			return false;
		for (int i; i < value.Length(); i++)
		{
			if (!"0123456789abcdefABCDEF-".Contains(value.Substring(i, 1)))
				return false;
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	static RestContext Open(out string status, GC_WebsiteRoutes routes, bool changeStream = false)
	{
		status = "#GC-Vote_NotConfigured";
		if (!Replication.IsServer() || RplSession.Mode() != RplMode.Dedicated)
			return null;
		const string profile = "$profile:GCLobby.json";
		const string legacy = "$profile:Lobby2Voting.json";
		bool unified = FileIO.FileExists(profile);
		string path = profile;
		if (!unified)
			path = legacy;
		if (!FileIO.FileExists(path))
			return null;

		JsonLoadContext json = new JsonLoadContext(false);
		if (!json.LoadFromFile(path))
		{
			status = "#GC-Vote_InvalidConfig";
			return null;
		}
		if (unified && !json.StartObject("website"))
			return null;

		string url, key;
		if (!json.ReadValue("url", url) || !json.ReadValue("apiKey", key)
			|| key.Length() < 32 || key.Contains(",") || key.Contains("\n") || key.Contains("\r")
			|| url.Contains("@") || url.Contains("?") || url.Contains("#") || url.Contains("\n") || url.Contains("\r")
			|| url.Contains("\\"))
		{
			status = "#GC-Vote_InvalidConfig";
			return null;
		}
		if (!url.StartsWith("https://") || url.Length() <= 8)
		{
			status = "#GC-Vote_InvalidConfig";
			return null;
		}
		int timeout = 15;
		if ((json.DoesKeyExist("timeoutSeconds") && (!json.ReadValue("timeoutSeconds", timeout) || timeout < 1 || timeout > 120))
			|| !routes.Load(json))
		{
			status = "#GC-Vote_InvalidConfig";
			return null;
		}
		if (!url.EndsWith("/"))
			url += "/";
		// Give the held request its own context. Never change ordinary request timeouts.
		if (changeStream)
		{
			url += routes.m_sAdminChanges + "/";
			timeout = 50;
		}
		routes.m_iTimeoutSeconds = timeout;
		RestContext context = GetGame().GetRestApi().GetContext(url);
		if (!context)
			return null;
		context.SetHeaders("Authorization,Bearer " + key + ",Content-Type,application/json");
		context.SetTimeout(timeout);
		return context;
	}

	//------------------------------------------------------------------------------------------------
	static string GetFailureStatus(RestCallback callback)
	{
		int code = callback.GetHttpCode();
		if (code == 401 || code == 403)
			return "#GC-MissionSite_AccessDenied";

		if (code == 503)
		{
			string body = callback.GetData();
			JsonLoadContext json = new JsonLoadContext(false);
			string reason;
			if (body.StartsWith("{") && body.Length() <= 512 && json.LoadFromString(body) && json.ReadValue("error", reason))
			{
				if (reason == "game_control_not_configured" || reason == "intake_not_configured")
					return "#GC-MissionSite_NotConfigured";
				if (reason == "mission_launch_not_configured")
					return "#GC-MissionSite_LaunchNotConfigured";
			}
		}

		return "#GC-Vote_Unavailable";
	}

	//------------------------------------------------------------------------------------------------
	static string DescribeFailure(RestCallback callback, string status)
	{
		return string.Format("%1 http=%2 rest=%3", status, callback.GetHttpCode(), callback.GetRestResult());
	}
}
