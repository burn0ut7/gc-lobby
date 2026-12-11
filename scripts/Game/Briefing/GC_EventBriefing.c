//! The dedicated launch owns the immutable website snapshot. Only the selected
//! native faction's serialized board is sent to each map subscriber.
modded class GC_LobbyManager
{
	protected ref map<string, string> m_mGC_EventBoards = new map<string, string>();
	protected ref RestCallback m_GC_EventCallback;
	protected string m_sGC_EventLaunch;
	protected int m_iGC_EventAttempts;
	static const int GC_EVENT_MAX_BYTES = 4194304;

	void GC_StartEventBriefing(string launchId)
	{
		if (!Replication.IsServer() || GetManager() != this || !GC_MissionServerConnection.IsRequestId(launchId))
			return;
		m_sGC_EventLaunch = launchId;
		GC_FetchEventBriefing();
	}

	protected void GC_FetchEventBriefing()
	{
		if (!Replication.IsServer() || GetManager() != this || m_sGC_EventLaunch.IsEmpty())
			return;
		string status;
		GC_WebsiteRoutes routes = new GC_WebsiteRoutes();
		RestContext context = GC_MissionServerConnection.Open(status, routes);
		if (!context)
		{
			PrintFormat("GC | Event briefing | website connection unavailable (%1)", status, level: LogLevel.WARNING);
			return;
		}
		m_iGC_EventAttempts++;
		m_GC_EventCallback = new RestCallback();
		m_GC_EventCallback.SetOnSuccess(GC_OnEventBriefing);
		m_GC_EventCallback.SetOnError(GC_OnEventError);
		context.GET(m_GC_EventCallback, routes.WithId(routes.m_sBriefing, m_sGC_EventLaunch));
	}

	protected void GC_OnEventError(RestCallback callback)
	{
		if (GetManager() != this || !Replication.IsServer() || callback != m_GC_EventCallback)
			return;
		int code = callback.GetHttpCode();
		if (m_iGC_EventAttempts < 3 && (code <= 0 || code == 429 || code >= 500))
			GetGame().GetCallqueue().CallLater(GC_FetchEventBriefing, 3000 * m_iGC_EventAttempts);
		else
			PrintFormat("GC | Event briefing | fetch failed http=%1", code, level: LogLevel.WARNING);
	}

	protected void GC_OnEventBriefing(RestCallback callback)
	{
		if (GetManager() != this || !Replication.IsServer() || callback != m_GC_EventCallback || callback.GetHttpCode() == 204)
			return;
		if (callback.GetHttpCode() != 200 || !GC_ApplyEventBriefing(m_sGC_EventLaunch, callback.GetData()))
			Print("GC | Event briefing | invalid launch snapshot", LogLevel.WARNING);
	}

	//! Trusted authority ingestion. Stage every board before replacing the previous snapshot.
	bool GC_ApplyEventBriefing(string expectedLaunchId, string payload)
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!Replication.IsServer() || GetManager() != this || !mode || !mode.GetMapShapes() || payload.Length() > GC_EVENT_MAX_BYTES)
			return false;
		JsonLoadContext json = new JsonLoadContext(false);
		int version;
		string launchId, eventId, missionId;
		array<ref GC_EventMapBoard> factions = {};
		if (!json.LoadFromString(payload) || !json.ReadValue("schemaVersion", version) || version != 1
			|| !json.ReadValue("launchId", launchId) || launchId != expectedLaunchId || !GC_MissionServerConnection.IsRequestId(launchId)
			|| !json.ReadValue("eventId", eventId) || eventId.IsEmpty() || !json.ReadValue("missionId", missionId) || missionId.IsEmpty()
			|| !json.ReadValue("factions", factions) || !factions || factions.Count() > 32)
			return false;

		map<string, string> staged = new map<string, string>();
		foreach (GC_EventMapBoard board : factions)
		{
			if (!board || staged.Contains(board.faction))
				return false;
			JsonSaveContext wire = new JsonSaveContext();
			wire.SetMaxDecimalPlaces(6);
			if (!wire.WriteValue("board", board))
				return false;
			string data = wire.SaveToString();
			if (data.IsEmpty() || data.Length() > GC_EVENT_MAX_BYTES)
				return false;
			staged.Set(board.faction, data);
		}
		m_mGC_EventBoards = staged;
		mode.GetMapShapes().Changed();
		return true;
	}

	string GC_GetEventBoard(string faction)
	{
		return m_mGC_EventBoards.Get(faction);
	}

	override array<ref GC_BriefingMarker> GetBriefingMarkersForPlayer(int playerId)
	{
		array<ref GC_BriefingMarker> visible = super.GetBriefingMarkersForPlayer(playerId);
		GC_LobbyPlayerController local = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (local && local.GetPlayerId() == playerId)
		{
			GC_EventMapBoard board = local.GC_GetLocalEventBoard();
			if (board)
				board.ApplyMarkers(visible);
		}
		return visible;
	}

	void ~GC_LobbyManager()
	{
		if (GetGame())
			GetGame().GetCallqueue().Remove(GC_FetchEventBriefing);
	}
}
