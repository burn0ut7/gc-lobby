//! Website plans are server-only. The owning controller receives just its native faction's board.
modded class GC_LobbyManager
{
	protected ref map<string, string> m_mGC_EventBoards = new map<string, string>();
	protected ref RestCallback m_GC_EventCallback;
	protected string m_sGC_EventLaunch;
	protected string m_sGC_LoadedEvent;
	// Only the public event name is shared. Identity bindings and boards stay on the server.
	[RplProp(onRplName: "GC_OnEventNameChanged")]
	protected string m_sGC_EventName;
	ref ScriptInvoker m_OnGC_EventNameChanged = new ScriptInvoker();
	protected ref map<int, PlayerController> m_mGC_EventWait = new map<int, PlayerController>();
	protected string m_sGC_EventSelection;
	protected int m_iGC_EventAttempts;
	protected bool m_bGC_ManualEvent;
	protected GC_LobbyPlayerController m_GC_EventRequester;
	protected int m_iGC_EventRequester;
	protected int m_iGC_EventRequest;
	protected UUID m_sGC_EventIdentity;
	protected string m_sGC_EventSummary;
	static const int GC_EVENT_MAX_BYTES = 4194304;

	//------------------------------------------------------------------------------------------------
	string GC_EventName()
	{
		return m_sGC_EventName;
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_OnEventNameChanged()
	{
		m_OnGC_EventNameChanged.Invoke();
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_SetEventName(string name)
	{
		if (m_sGC_EventName == name)
			return;
		m_sGC_EventName = name;
		Replication.BumpMe();
		GC_OnEventNameChanged();
	}

	//------------------------------------------------------------------------------------------------
	void GC_StartEventBriefing(string launchId)
	{
		if (!Replication.IsServer() || GetManager() != this || m_bGC_ManualEvent || m_GC_EventCallback
			|| !GC_MissionServerConnection.IsRequestId(launchId))
			return;
		m_sGC_EventLaunch = launchId;
		GC_FetchEventBriefing();
	}

	//------------------------------------------------------------------------------------------------
	//! Only extract a UUID. The server always uses its own configured website and scenario.
	static bool GC_ParseEventId(string input, out string eventId)
	{
		eventId = "";
		if (input.Length() > 512)
			return false;
		input.TrimInPlace();
		if (input.IsEmpty())
			return true;
		int path = input.IndexOf("/events/");
		if (path >= 0)
		{
			int start = path + 8;
			if (input.Length() < start + 36)
				return false;
			if (input.Length() > start + 36 && !"/?#".Contains(input.Substring(start + 36, 1)))
				return false;
			input = input.Substring(start, 36);
		}
		if (!GC_MissionServerConnection.IsRequestId(input) || !UUID.IsUUID(input))
			return false;
		input.ToLower();
		eventId = input;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	void GC_AdminEvent(GC_LobbyPlayerController controller, bool unload, string input, int requestId)
	{
		if (!Replication.IsServer() || !controller)
			return;

		int id = controller.GetPlayerId();
		string action = "event-load";
		if (unload)
			action = "event-unload";
		string scenario = GC_MissionServerConnection.Scenario();
		string target = "scenario=" + scenario;
		if (!AuthorizeAdminAction(id, action, target))
		{
			controller.GC_EventResult(requestId, WidgetManager.Translate("#GC-Event_SignIn"));
			return;
		}

		string selection;
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		UUID identity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(id);
		string result;
		if (!mode || !mode.GetMapShapes() || identity.IsEmpty() || GetGame().GetPlayerManager().GetPlayerController(id) != controller)
			result = WidgetManager.Translate("#GC-Event_Changed");
		else if (unload)
		{
			m_bGC_ManualEvent = true;
			if (m_iGC_EventRequester > 0)
				GC_FinishEventFetch(WidgetManager.Translate("#GC-Event_Cancelled"));
			else
				GC_ResetEventFetch();
			target += " event=" + m_sGC_LoadedEvent;
			m_sGC_LoadedEvent = "";
			GC_SetEventName("");
			m_mGC_EventBoards.Clear();
			int released = GC_ClearEventSeats();
			mode.GetMapShapes().Changed();
			result = string.Format(WidgetManager.Translate("#GC-Event_Released"), released);
		}
		else if (GetLobbyPhase() == SCR_EGameModeState.POSTGAME || scenario.IsEmpty())
			result = WidgetManager.Translate("#GC-Event_Inactive");
		else if (!GC_ParseEventId(input, selection))
			result = WidgetManager.Translate("#GC-Event_InvalidLink");
		else if (m_iGC_EventRequester > 0)
			result = WidgetManager.Translate("#GC-Event_Busy");
		else
		{
			GC_ResetEventFetch();
			m_bGC_ManualEvent = true;
			m_sGC_EventSelection = selection;
			if (selection.IsEmpty())
				m_sGC_EventSelection = m_sGC_LoadedEvent;
			m_GC_EventRequester = controller;
			m_iGC_EventRequester = id;
			m_sGC_EventIdentity = identity;
			m_iGC_EventRequest = requestId;
			GC_FetchEventBriefing();
			return;
		}
		GC_AdminActionLogger.Log(id, action, target, result);
		controller.GC_EventResult(requestId, result);
	}

	//------------------------------------------------------------------------------------------------
	protected bool GC_EventRequestCurrent()
	{
		if (!Replication.IsServer() || GetManager() != this)
			return false;
		if (m_iGC_EventRequester <= 0)
			return !m_sGC_EventLaunch.IsEmpty();
		return m_GC_EventRequester && GetGame().GetPlayerManager().GetPlayerController(m_iGC_EventRequester) == m_GC_EventRequester
			&& SCR_PlayerIdentityUtils.GetPlayerIdentityId(m_iGC_EventRequester) == m_sGC_EventIdentity;
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ResetEventFetch()
	{
		GetGame().GetCallqueue().Remove(GC_FetchEventBriefing);
		GetGame().GetCallqueue().Remove(GC_EventTimedOut);
		m_GC_EventCallback = null;
		m_GC_EventRequester = null;
		m_iGC_EventRequester = 0;
		m_sGC_EventIdentity = "";
		m_sGC_EventSelection = "";
		m_sGC_EventLaunch = "";
		m_iGC_EventAttempts = 0;
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_FinishEventFetch(string result)
	{
		if (m_iGC_EventRequester > 0)
		{
			string target = "scenario=" + GC_MissionServerConnection.Scenario() + " event=" + m_sGC_EventSelection;
			GC_AdminActionLogger.Log(m_iGC_EventRequester, "event-load", target, result);
			if (GC_EventRequestCurrent())
				m_GC_EventRequester.GC_EventResult(m_iGC_EventRequest, result);
		}
		else if (!result.IsEmpty())
			PrintFormat("GC | Event | %1", result);
		GC_ResetEventFetch();
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_FetchEventBriefing()
	{
		if (!GC_EventRequestCurrent())
			return;
		string status;
		GC_WebsiteRoutes routes = new GC_WebsiteRoutes();
		RestContext context = GC_MissionServerConnection.Open(status, routes);
		if (!context)
		{
			GC_FinishEventFetch(WidgetManager.Translate("#GC-Event_Unavailable"));
			return;
		}
		string path = routes.WithId(routes.m_sBriefing, m_sGC_EventLaunch);
		if (m_iGC_EventRequester > 0)
		{
			path = routes.WithId(routes.m_sEvent, GC_MissionServerConnection.Scenario());
			if (!m_sGC_EventSelection.IsEmpty())
				path += "?eventId=" + m_sGC_EventSelection;
		}
		m_iGC_EventAttempts++;
		m_GC_EventCallback = new RestCallback();
		m_GC_EventCallback.SetOnSuccess(GC_OnEventBriefing);
		m_GC_EventCallback.SetOnError(GC_OnEventBriefing);
		GetGame().GetCallqueue().CallLater(GC_EventTimedOut, (routes.m_iTimeoutSeconds + 2) * 1000);
		context.GET(m_GC_EventCallback, path);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_EventTimedOut()
	{
		if (GetManager() == this && m_GC_EventCallback)
			GC_EventFailed(0);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_EventFailed(int code)
	{
		m_GC_EventCallback = null;
		if (m_iGC_EventRequester <= 0 && m_iGC_EventAttempts < 3 && (code <= 0 || code == 429 || code >= 500))
			GetGame().GetCallqueue().CallLater(GC_FetchEventBriefing, 3000 * m_iGC_EventAttempts);
		else if (code == 404)
			GC_FinishEventFetch(WidgetManager.Translate("#GC-Event_Missing"));
		else if (code == 409)
			GC_FinishEventFetch(WidgetManager.Translate("#GC-Event_Choose"));
		else if (code <= 0)
			GC_FinishEventFetch(WidgetManager.Translate("#GC-Event_Timeout"));
		else
			GC_FinishEventFetch(string.Format(WidgetManager.Translate("#GC-Event_HTTP"), code));
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_OnEventBriefing(RestCallback callback)
	{
		if (!callback || callback != m_GC_EventCallback || GetManager() != this || !Replication.IsServer())
			return;
		GetGame().GetCallqueue().Remove(GC_EventTimedOut);
		if (!GC_EventRequestCurrent())
		{
			GC_FinishEventFetch(WidgetManager.Translate("#GC-Event_Departed"));
			return;
		}
		if (m_iGC_EventRequester > 0 && !AuthorizeAdminAction(m_iGC_EventRequester, "event-load", "event=" + m_sGC_EventSelection))
		{
			m_GC_EventRequester.GC_EventResult(m_iGC_EventRequest, WidgetManager.Translate("#GC-Event_Expired"));
			GC_ResetEventFetch();
			return;
		}
		int code = callback.GetHttpCode();
		if (code == 204 && m_iGC_EventRequester <= 0)
			GC_ResetEventFetch();
		else if (code != 200)
			GC_EventFailed(code);
		else if (GC_ApplyEventBriefing(m_sGC_EventLaunch, callback.GetData(), m_sGC_EventSelection))
		{
			m_sGC_EventSelection = m_sGC_LoadedEvent;
			GC_FinishEventFetch(m_sGC_EventSummary);
		}
		else
			GC_FinishEventFetch(WidgetManager.Translate("#GC-Event_WrongMission"));
	}

	//------------------------------------------------------------------------------------------------
	//! Trusted authority ingestion. Stage every board before replacing the previous snapshot.
	bool GC_ApplyEventBriefing(string expectedLaunchId, string payload, string expectedEventId = "")
	{
		return GC_ApplyEventPlan(GC_MissionServerConnection.Scenario(), expectedLaunchId, expectedEventId, payload);
	}

	//------------------------------------------------------------------------------------------------
	protected bool GC_ApplyEventPlan(string expectedScenario, string expectedLaunchId, string expectedEventId, string payload)
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!Replication.IsServer() || GetManager() != this || !mode || !mode.GetMapShapes() || payload.IsEmpty()
			|| payload.Length() > GC_EVENT_MAX_BYTES || GetLobbyPhase() == SCR_EGameModeState.POSTGAME)
			return false;
		JsonLoadContext json = new JsonLoadContext(false);
		int version;
		string launchId, eventId, missionId;
		array<ref GC_EventMapBoard> factions = {};
		if (!json.LoadFromString(payload) || !json.ReadValue("schemaVersion", version) || version != 1
			|| !json.ReadValue("launchId", launchId) || !GC_MissionServerConnection.IsRequestId(launchId)
			|| !json.ReadValue("eventId", eventId) || eventId.IsEmpty() || !json.ReadValue("missionId", missionId) || missionId.IsEmpty()
			|| !json.ReadValue("factions", factions) || !factions || factions.Count() > 32)
			return false;

		string eventTitle;
		if (json.DoesKeyExist("eventTitle") && (!json.ReadValue("eventTitle", eventTitle)
			|| eventTitle.Length() > 128 || eventTitle.Contains("<") || eventTitle.Contains(">")
			|| eventTitle.Contains("\n") || eventTitle.Contains("\r")))
			return false;
		if (eventTitle.IsEmpty())
			eventTitle = "#GC-Event_Active";

		bool manual = expectedLaunchId.IsEmpty();
		if (manual && (launchId != eventId || (!expectedEventId.IsEmpty() && expectedEventId != eventId)))
			return false;
		if (!manual && launchId != expectedLaunchId)
			return false;

		array<ref GC_EventReservation> seats = {};
		int unlinked;
		bool legacy = !json.DoesKeyExist("scenario");
		if (legacy)
		{
			// Older snapshots were immutable, launch-bound, and marker-only.
			if (manual || json.DoesKeyExist("reservations"))
				return false;
		}
		else
		{
			string scenario;
			if (!json.ReadValue("scenario", scenario) || scenario.IsEmpty() || scenario != expectedScenario
				|| !UUID.IsUUID(eventId) || !UUID.IsUUID(missionId) || !json.ReadValue("reservations", seats)
				|| !seats || seats.Count() > 512 || (json.DoesKeyExist("unlinked") && (!json.ReadValue("unlinked", unlinked) || unlinked < 0 || unlinked > 512)))
				return false;
		}

		map<string, string> staged = new map<string, string>();
		foreach (GC_EventMapBoard board : factions)
		{
			if (!board || staged.Contains(board.faction) || (legacy && !board.pages.IsEmpty()))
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
		if (!GC_EventReservation.Stage(this, seats, staged))
			return false;
		m_sGC_LoadedEvent = eventId;
		GC_SetEventName(eventTitle);
		m_mGC_EventBoards = staged;
		int applied = GC_InstallEventSeats(seats);
		m_sGC_EventSummary = string.Format(WidgetManager.Translate("#GC-Event_Result"), factions.Count(), applied, seats.Count() - applied, unlinked);
		mode.GetMapShapes().Changed();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Check both account keys before the canonical first-join assignment runs.
	GC_Slot GC_FindEventSeat(int playerId, UUID identity)
	{
		if (!Replication.IsServer() || GetManager() != this || m_sGC_LoadedEvent.IsEmpty() || GetLobbyPhase() == SCR_EGameModeState.POSTGAME)
			return null;
		string steam = GC_PlayerPlatformIdentity.SteamId(playerId);
		if (steam.IsEmpty() || identity.IsEmpty())
		{
			PlayerManager players = GetGame().GetPlayerManager();
			PlayerController controller = players.GetPlayerController(playerId);
			PlatformKind kind = players.GetPlatformKind(playerId);
			if (!controller || m_mGC_EventWait.Get(playerId) == controller || (kind != PlatformKind.NONE && kind != PlatformKind.STEAM))
				return null;
			// The native backend can finish after audit. Retry only while a seat is waiting,
			// and never retain a previous connection's player number as authority.
			foreach (GC_Slot pending : GetSlots())
			{
				if (!pending || !pending.IsWaitingForEventPlayer())
					continue;
				m_mGC_EventWait.Set(playerId, controller);
				GetGame().GetCallqueue().CallLater(GC_RetryEventSeat, 1000, false, playerId, controller, 1);
				break;
			}
			return null;
		}
		foreach (GC_Slot slot : GetSlots())
		{
			if (!slot || !slot.MatchesEventPlayer(steam, identity) || slot.GetPlayerId() > 0)
				continue;
			SCR_AIGroup group = ResolveSlotGroup(slot);
			if (!group || !group.GetFaction())
				return null;
			Faction prior = GetPlayerFaction(playerId);
			if (prior && prior != group.GetFaction() && IsPlayerFactionLocked(playerId))
				return null;
			return slot;
		}
		return null;
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_RetryEventSeat(int playerId, PlayerController origin, int attempt)
	{
		if (GetManager() != this || !Replication.IsServer() || m_mGC_EventWait.Get(playerId) != origin)
			return;
		PlayerManager players = GetGame().GetPlayerManager();
		if (!origin || players.GetPlayerController(playerId) != origin || !players.IsPlayerConnected(playerId)
			|| GetSlotByPlayerId(playerId) || GetLobbyPhase() == SCR_EGameModeState.POSTGAME || m_sGC_LoadedEvent.IsEmpty())
		{
			m_mGC_EventWait.Remove(playerId);
			return;
		}
		UUID identity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId);
		if (identity.IsEmpty() || GC_PlayerPlatformIdentity.SteamId(playerId).IsEmpty())
		{
			if (attempt < 20)
			{
				int delay = 1000;
				if (attempt >= 10)
					delay = 10000;
				GetGame().GetCallqueue().CallLater(GC_RetryEventSeat, delay, false, playerId, origin, attempt + 1);
				return;
			}
		}
		else if (GC_FindEventSeat(playerId, identity))
			QueuePlayerCatchUp(playerId);
		m_mGC_EventWait.Remove(playerId);
	}

	//------------------------------------------------------------------------------------------------
	protected int GC_ClearEventSeats()
	{
		GetGame().GetCallqueue().Remove(GC_RetryEventSeat);
		m_mGC_EventWait.Clear();
		int released;
		foreach (GC_Slot slot : GetSlots())
		{
			if (!slot || !slot.IsWaitingForEventPlayer() || slot.GetPlayerId() > 0)
				continue;
			ReleaseSlotClaim(slot);
			released++;
		}
		return released;
	}

	//------------------------------------------------------------------------------------------------
	protected int GC_InstallEventSeats(array<ref GC_EventReservation> seats)
	{
		GC_ClearEventSeats();
		int applied;
		foreach (GC_EventReservation seat : seats)
		{
			if (!seat.target)
				continue;
			seat.target.ReserveIdentity(seat.armaUid, seat.playerName, seat.steamId);
			applied++;
		}
		if (applied == 0)
			return 0;

		array<int> players = {};
		GetGame().GetPlayerManager().GetPlayers(players);
		foreach (int id : players)
		{
			if (GetSlotByPlayerId(id))
				continue;
			UUID identity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(id);
			GC_Slot previous = GetSlotByUUID(identity);
			if ((!previous || previous.IsWaitingForEventPlayer()) && GC_FindEventSeat(id, identity))
				QueuePlayerCatchUp(id);
		}
		return applied;
	}

	//------------------------------------------------------------------------------------------------
	string GC_GetEventBoard(string faction)
	{
		return m_mGC_EventBoards.Get(faction);
	}

	//------------------------------------------------------------------------------------------------
	override array<ref GC_Briefing> GetBriefingsForPlayer(int playerId)
	{
		array<ref GC_Briefing> visible = super.GetBriefingsForPlayer(playerId);
		GC_LobbyPlayerController local = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (local && local.GetPlayerId() == playerId)
		{
			GC_EventMapBoard board = local.GC_GetLocalEventBoard();
			if (board)
				board.ApplyPages(this, visible);
		}
		return visible;
	}

	//------------------------------------------------------------------------------------------------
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
		{
			GetGame().GetCallqueue().Remove(GC_RetryEventSeat);
			GC_ResetEventFetch();
		}
	}
}
