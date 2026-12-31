//! Authority publishes permitted shape changes; the local owner keeps presentation state.
modded class GC_LobbyPlayerController
{
	protected ref GC_MapShapeOverlay m_GC_MapShapes;
	protected ref GC_BriefingMarkerLayer m_GC_MapMarkers;
	protected int m_iGC_MapRevision = -1;
	protected string m_sGC_MapFaction;
	protected bool m_bGC_MapAdmin;
	protected GC_MapShapeSystem m_GC_MapSubscription;
	protected float m_fGC_MapSubscribeAt;
	protected string m_sGC_SentEventBoard;
	protected string m_sGC_EventParts;
	protected ref GC_EventMapBoard m_GC_LocalEventBoard;

	//------------------------------------------------------------------------------------------------
	override protected void OnInit(IEntity owner)
	{
		super.OnInit(owner);
		// Remote owners subscribe after ownership is established, when owner RPCs are ready.
		if (GetGame().InPlayMode() && Replication.IsServer() && RplSession.Mode() != RplMode.Dedicated)
			GetGame().GetCallqueue().CallLater(GC_InitMapShapes, 0);
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnOwnershipChanged(bool changing, bool becameOwner)
	{
		super.OnOwnershipChanged(changing, becameOwner);
		if (changing)
			return;
		if (becameOwner)
			GetGame().GetCallqueue().CallLater(GC_InitMapShapes, 0);
		else if (m_GC_MapShapes)
		{
			m_sGC_EventParts = "";
			m_GC_LocalEventBoard = null;
			GC_MapClosed(null);
			if (m_GC_MapMarkers)
				m_GC_MapMarkers.Stop();
			m_GC_MapMarkers = null;
			SCR_MapEntity.GetOnMapInit().Remove(GC_OpenMapBriefing);
			SCR_MapEntity.GetOnMapOpen().Remove(GC_MapOpened);
			SCR_MapEntity.GetOnMapClose().Remove(GC_MapClosed);
			m_GC_MapShapes = null;
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_InitMapShapes()
	{
		if (m_GC_MapShapes || GetGame().GetPlayerController() != this || !GC_LobbyGameMode.GetGameMode())
			return;
		m_GC_MapShapes = new GC_MapShapeOverlay();
		m_GC_MapMarkers = new GC_BriefingMarkerLayer();
		m_GC_MapMarkers.Start();
		// The drawer needs only the menu root. Map framing must wait for native centering.
		SCR_MapEntity.GetOnMapInit().Insert(GC_OpenMapBriefing);
		SCR_MapEntity.GetOnMapOpen().Insert(GC_MapOpened);
		SCR_MapEntity.GetOnMapClose().Insert(GC_MapClosed);
		GC_RequestMapShapes(0);
		SCR_MapEntity mapEntity = SCR_MapEntity.GetMapInstance();
		if (mapEntity && mapEntity.IsOpen())
			GC_MapOpened(mapEntity.GetMapConfig());
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_MapOpened(MapConfiguration config)
	{
		// Catch a late ownership subscription or a map that skipped the init event.
		if (!m_wGC_MapBriefing)
			GC_OpenMapBriefing(config);

		// Some map overrides omit OpenComplete. Defer the standard Open event
		// so native modules finish their initial centering before our framing.
		GetGame().GetCallqueue().Remove(GC_FinishMapOpen);
		GetGame().GetCallqueue().CallLater(GC_FinishMapOpen, 0, false, config);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_FinishMapOpen(MapConfiguration config)
	{
		if (!m_GC_MapShapes || GetGame().GetPlayerController() != this || !GC_LobbyGameMode.GetGameMode())
			return;
		SCR_MapEntity mapEntity = SCR_MapEntity.GetMapInstance();
		if (!mapEntity || !mapEntity.IsOpen())
			return;
		GetGame().GetCallqueue().Remove(GC_UpdateMapShapes);
		GetGame().GetCallqueue().CallLater(GC_UpdateMapShapes, 16, true);
		GC_UpdateMapShapes();
		m_GC_MapShapes.OnMapReady(config);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_MapClosed(MapConfiguration config)
	{
		GetGame().GetCallqueue().Remove(GC_FinishMapOpen);
		GC_CloseMapBriefing();
		GetGame().GetCallqueue().Remove(GC_UpdateMapShapes);
		if (m_GC_MapShapes)
			m_GC_MapShapes.Close();
	}

	//------------------------------------------------------------------------------------------------
	override void ShutdownLobbyPresentation()
	{
		GetGame().GetCallqueue().Remove(GC_InitMapShapes);
		GetGame().GetCallqueue().Remove(GC_FinishMapOpen);
		GetGame().GetCallqueue().Remove(GC_UpdateMapShapes);
		if (m_GC_MapSubscription)
			m_GC_MapSubscription.m_OnChanged.Remove(GC_PublishMapChanges);
		SCR_MapEntity.GetOnMapInit().Remove(GC_OpenMapBriefing);
		SCR_MapEntity.GetOnMapOpen().Remove(GC_MapOpened);
		SCR_MapEntity.GetOnMapClose().Remove(GC_MapClosed);
		if (m_GC_MapShapes)
			m_GC_MapShapes.Close();
		m_GC_MapShapes = null;
		if (m_GC_MapMarkers)
			m_GC_MapMarkers.Stop();
		m_GC_MapMarkers = null;
		m_GC_MapSubscription = null;
		m_sGC_SentEventBoard = "";
		m_sGC_EventParts = "";
		m_GC_LocalEventBoard = null;
		super.ShutdownLobbyPresentation();
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_UpdateMapShapes()
	{
		// The overlay checks the active mode and closes stale presentation.
		if (m_GC_MapShapes && GetGame().GetPlayerController() == this)
			m_GC_MapShapes.Update(this);
	}

	//------------------------------------------------------------------------------------------------
	//! Initial owner subscription, not a recurring geometry request.
	void GC_RequestMapShapes(int generation)
	{
		if (GetGame().GetPlayerController() != this || !GC_LobbyGameMode.GetGameMode())
			return;
		if (Replication.IsServer())
			GC_RpcAsk_MapShapes(generation);
		else
			Rpc(GC_RpcAsk_MapShapes, generation);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcAsk_MapShapes(int generation)
	{
		if (!Replication.IsServer() || !GC_LobbyGameMode.GetGameMode())
			return;
		float now = GetGame().GetWorld().GetWorldTime();
		if (now < m_fGC_MapSubscribeAt)
			return;
		m_fGC_MapSubscribeAt = now + 250;
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!mode.GetMapShapes())
			return;
		if (m_GC_MapSubscription != mode.GetMapShapes())
		{
			if (m_GC_MapSubscription)
				m_GC_MapSubscription.m_OnChanged.Remove(GC_PublishMapChanges);
			m_GC_MapSubscription = mode.GetMapShapes();
			m_GC_MapSubscription.m_OnChanged.Insert(GC_PublishMapChanges);
			m_bGC_AnnouncementSent = false;
		}
		if (mode.GetBoundaryAdmin())
			mode.GetBoundaryAdmin().RefreshAudience(GetPlayerId());
		m_iGC_MapRevision = -1;
		GC_PublishMapChanges();
	}

	//------------------------------------------------------------------------------------------------
	//! Recheck live faction/admin visibility cheaply; serialize only on a change.
	void GC_PublishMapChanges()
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!Replication.IsServer() || !mode || !manager || !m_GC_MapSubscription || mode.GetMapShapes() != m_GC_MapSubscription
			|| GetGame().GetPlayerManager().GetPlayerController(GetPlayerId()) != this)
			return;
		Faction faction = manager.GetPlayerFaction(GetPlayerId());
		string factionKey;
		if (faction)
			factionKey = faction.GetFactionKey();
		bool showAdmin = GC_ShowBoundaryMap();
		int revision = mode.GetMapShapes().GetRevision();
		if (revision == m_iGC_MapRevision && factionKey == m_sGC_MapFaction && showAdmin == m_bGC_MapAdmin)
			return;
		bool initial = m_iGC_MapRevision == -1;
		m_iGC_MapRevision = revision;
		m_sGC_MapFaction = factionKey;
		m_bGC_MapAdmin = showAdmin;
		string eventBoard = manager.GC_GetEventBoard(factionKey);
		if (eventBoard != m_sGC_SentEventBoard || (initial && !eventBoard.IsEmpty()))
		{
			m_sGC_SentEventBoard = eventBoard;
			GC_SendEventBoard(mode, eventBoard);
		}
		array<int> counts = {}, colors = {}, fills = {};
		array<bool> inverted = {};
		array<float> widths = {};
		array<vector> points = {};
		array<string> names = {};
		array<vector> frameBounds = {};
	array<int> openLines = {}, worldWidthLines = {};
	mode.GetMapShapes().GetSnapshot(GetPlayerId(), counts, colors, fills, inverted, widths, points, names, frameBounds, openLines, worldWidthLines);
		JsonSaveContext metadata = new JsonSaveContext();
		metadata.WriteValue("names", names);
		metadata.WriteValue("frameBounds", frameBounds);
	metadata.WriteValue("openLines", openLines);
	metadata.WriteValue("worldWidthLines", worldWidthLines);
		string presentation = metadata.SaveToString();
		if (GetGame().GetPlayerController() == this)
			GC_RpcDo_MapShapes(revision, counts, colors, fills, inverted, widths, points, presentation);
		else
			Rpc(GC_RpcDo_MapShapes, revision, counts, colors, fills, inverted, widths, points, presentation);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDo_MapShapes(int generation, array<int> counts, array<int> colors, array<int> fills, array<bool> inverted, array<float> widths, array<vector> points, string presentation)
	{
		if (GetGame().GetPlayerController() != this || !GC_LobbyGameMode.GetGameMode() || !m_GC_MapShapes)
			return;
		array<string> names = {};
		array<vector> frameBounds = {};
		JsonLoadContext metadata = new JsonLoadContext(false);
		if (!metadata.LoadFromString(presentation) || !metadata.ReadValue("names", names) || !metadata.ReadValue("frameBounds", frameBounds))
			return;
	array<int> openLines = {}, worldWidthLines = {};
	metadata.ReadValue("openLines", openLines);
	metadata.ReadValue("worldWidthLines", worldWidthLines);
		m_GC_MapShapes.Receive(generation, counts, colors, fills, inverted, widths, points, names, frameBounds, openLines, worldWidthLines);
	}

	GC_EventMapBoard GC_GetLocalEventBoard()
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!m_GC_LocalEventBoard || !manager || GetGame().GetPlayerController() != this)
			return null;
		Faction faction = manager.GetPlayerFaction(GetPlayerId());
		if (faction && faction.GetFactionKey() == m_GC_LocalEventBoard.faction)
			return m_GC_LocalEventBoard;
		return null;
	}

	protected void GC_SendEventBoard(GC_LobbyGameMode mode, string data)
	{
		RplId modeId = Replication.FindItemId(mode);
		int start;
		int length = data.Length();
		while (true)
		{
			int end = Math.Min(start + 8192, length);
			// A chunk is an RPC string and must end on a UTF-8 character boundary.
			while (end < length && (data.ToAscii(end) & 0xc0) == 0x80)
				end--;
			string part;
			if (end > start)
				part = data.Substring(start, end - start);
			if (GetGame().GetPlayerController() == this)
				GC_RpcDo_EventBoard(modeId, start == 0, end == length, part);
			else
				Rpc(GC_RpcDo_EventBoard, modeId, start == 0, end == length, part);
			if (end == length)
				break;
			start = end;
		}
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDo_EventBoard(RplId modeId, bool first, bool last, string part)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager || GetGame().GetPlayerController() != this || Replication.FindItemId(manager.GetOwner()) != modeId)
			return;
		if (first)
		{
			m_sGC_EventParts = "";
			if (m_GC_LocalEventBoard && !last)
			{
				m_GC_LocalEventBoard = null;
				manager.m_OnBriefingsChanged.Invoke(0);
				manager.m_OnBriefingMarkersChanged.Invoke(0);
			}
			m_GC_LocalEventBoard = null;
		}
		m_sGC_EventParts += part;
		if (!last)
			return;
		if (!m_sGC_EventParts.IsEmpty())
		{
			JsonLoadContext json = new JsonLoadContext(false);
			GC_EventMapBoard board;
			if (json.LoadFromString(m_sGC_EventParts) && json.ReadValue("board", board))
				m_GC_LocalEventBoard = board;
		}
		m_sGC_EventParts = "";
		manager.m_OnBriefingsChanged.Invoke(0);
		manager.m_OnBriefingMarkersChanged.Invoke(0);
	}
}
