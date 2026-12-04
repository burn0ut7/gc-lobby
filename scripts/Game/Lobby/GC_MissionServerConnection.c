//! Private machine credentials shared by voting and authenticated admin catalogue requests.
class GC_MissionServerConnection
{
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
	protected static bool IsLocalTestAddress(string url)
	{
		const string prefix = "http://127.0.0.1:";
		if (!url.StartsWith(prefix))
			return false;
		if (url.EndsWith("/"))
			url = url.Substring(0, url.Length() - 1);
		int length = url.Length() - prefix.Length();
		if (length < 1 || length > 5)
			return false;
		string port = url.Substring(prefix.Length(), length);
		for (int i; i < length; i++)
		{
			if (!"0123456789".Contains(port.Substring(i, 1)))
				return false;
		}
		return port.ToInt() > 0 && port.ToInt() <= 65535;
	}

	//------------------------------------------------------------------------------------------------
	static RestContext Open(out string status)
	{
		status = "#GC-Vote_NotConfigured";
		if (!Replication.IsServer())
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
		bool allowLocalTest;
		json.ReadValue("allowLocalTest", allowLocalTest);
		bool dedicatedWebsite = RplSession.Mode() == RplMode.Dedicated && !allowLocalTest && url.StartsWith("https://");
		if (!dedicatedWebsite && !(allowLocalTest && IsLocalTestAddress(url)))
		{
			status = "#GC-Vote_InvalidConfig";
			return null;
		}
		if (!url.EndsWith("/"))
			url += "/";
		RestContext context = GetGame().GetRestApi().GetContext(url);
		if (!context)
			return null;
		context.SetHeaders("Authorization,Bearer " + key + ",Content-Type,application/json");
		context.SetTimeout(15);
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
