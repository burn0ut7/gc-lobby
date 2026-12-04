//! Server-owned recovery and admin operations for the shared mission map.
class GC_MapPlans
{
	protected GC_LobbyGameMode m_Mode;
	protected ref map<int, UUID> m_mMarkerCreators = new map<int, UUID>();
	protected ref GC_MapPlanDrawings m_Drawings = new GC_MapPlanDrawings();
	protected bool m_bReady;
	protected bool m_bReplacing;
	protected bool m_bRecoveryBlocked;
	protected int m_iGeneration;
	protected int m_iContentRevision;
	protected string m_sRecoveryStatus = "Recovery has not started.";
	protected static bool s_bSameLastMission;
	static const string LAST_MISSION_FILE = "$profile:Lobby2LastMission.txt";
	static const string INACTIVE_MISSION = "<inactive>";
	static const string RECOVERY_FILE = "$profile:Lobby2MapRecovery";
	static const int RECOVERY_SECONDS = 7200;
	static const string MAP_UNAVAILABLE = "The mission map is unavailable.";

	//------------------------------------------------------------------------------------------------
	//! Only eligibility is global: unrelated missions invalidate GC Lobby recovery
	//! without changing their gameplay or overwriting a recoverable map snapshot.
	static void NoteMission()
	{
		string previous;
		bool hasPrevious = GC_MapPlanData.ReadFile(LAST_MISSION_FILE, previous);
		s_bSameLastMission = false;
		if (!GC_LobbyGameMode.GetGameMode())
		{
			// Only release our prior recovery eligibility. Unrelated missions do
			// not create a GC Lobby profile file or have their world recorded here.
			if (hasPrevious && previous != INACTIVE_MISSION && !GC_MapPlanData.WriteFile(LAST_MISSION_FILE, INACTIVE_MISSION))
				Print("GC | Map recovery | Could not invalidate prior mission recovery.", LogLevel.ERROR);
			return;
		}
		string world = GetGame().GetWorldFile();
		s_bSameLastMission = hasPrevious && previous == world;
		if (!GC_MapPlanData.WriteFile(LAST_MISSION_FILE, world))
		{
			s_bSameLastMission = false;
			Print("GC | Map recovery | Could not record last mission; automatic recovery disabled.", LogLevel.ERROR);
		}
	}

	//------------------------------------------------------------------------------------------------
	static GC_MapPlans GetInstance()
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!mode || !Replication.IsServer())
			return null;
		return mode.GetMapPlans();
	}

	//------------------------------------------------------------------------------------------------
	void Start(GC_LobbyGameMode mode)
	{
		m_Mode = mode;
		GetGame().GetCallqueue().CallLater(Initialize, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsActive()
	{
		return Replication.IsServer() && m_Mode && m_Mode == GC_LobbyGameMode.GetGameMode();
	}

	//------------------------------------------------------------------------------------------------
	void MarkerAdded(SCR_MapMarkerBase marker)
	{
		int ownerId = marker.GetMarkerOwnerID();
		if (ownerId > 0)
			m_mMarkerCreators.Set(marker.GetMarkerID(), SCR_PlayerIdentityUtils.GetPlayerIdentityId(ownerId));
	}

	//------------------------------------------------------------------------------------------------
	void MarkerRemoved(int markerId)
	{
		m_mMarkerCreators.Remove(markerId);
	}

	//------------------------------------------------------------------------------------------------
	void UpdatePlayerMarkerOwnership(int playerId, bool connected)
	{
		SCR_MapMarkerManagerComponent manager = SCR_MapMarkerManagerComponent.GetInstance();
		if (!IsActive() || !manager || manager.GetOwner() != m_Mode || playerId <= 0)
			return;

		PlayerController controller = GetGame().GetPlayerManager().GetPlayerController(playerId);
		SCR_MapMarkerSyncComponent sync;
		if (controller)
			sync = SCR_MapMarkerSyncComponent.Cast(controller.FindComponent(SCR_MapMarkerSyncComponent));
		UUID identity;
		if (connected)
		{
			identity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId);
			if (identity.IsEmpty() || !sync)
				return;
		}

		array<SCR_MapMarkerBase> markers = manager.GetStaticMarkers();
		markers.InsertAll(manager.GetDisabledMarkers());
		foreach (SCR_MapMarkerBase marker : markers)
		{
			int id = marker.GetMarkerID();
			if (connected)
			{
				if (m_mMarkerCreators.Get(id) != identity)
					continue;

				sync.GC_RestoreOwnedMarker(id);
				if (marker.GetMarkerOwnerID() != playerId)
					manager.GC_SetSharedMarkerOwner(marker, playerId);
			}
			else if (marker.GetMarkerOwnerID() == playerId)
			{
				if (sync)
					sync.RemovePlayerMarker(id);
				// Zero belongs to no player. -1 is reserved for mission markers.
				manager.GC_SetSharedMarkerOwner(marker, 0);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void Initialize()
	{
		if (!IsActive())
			return;
		if (!m_Drawings.IsAvailable())
		{
			m_bReady = true;
			m_bRecoveryBlocked = true;
			m_sRecoveryStatus = "Map recovery disabled: load the GC Lobby Map Drawing Plans addon.";
			Print("GC | Map recovery | " + m_sRecoveryStatus);
			return;
		}

		GC_MapPlanData saved;
		// Alternating complete snapshots preserve the last committed save when a
		// process stops during a write. Both slots belong to one recovery journal.
		for (int slot; slot < 2; slot++)
		{
			string input;
			GC_MapPlanData candidate = new GC_MapPlanData();
			if (!GC_MapPlanData.ReadFile(RECOVERY_FILE + slot.ToString() + ".json", input) || !candidate.Decode(input))
				continue;
			if (!saved || candidate.m_iGeneration > saved.m_iGeneration)
				saved = candidate;
		}
		if (saved)
			m_iGeneration = saved.m_iGeneration;
		int now = System.GetUnixTime();
		if (saved && s_bSameLastMission
			&& saved.m_sWorld == GetGame().GetWorldFile()
			&& now >= saved.m_iLastActive && now - saved.m_iLastActive <= RECOVERY_SECONDS)
		{
			string error = Validate(saved);
			if (error.IsEmpty() && !GC_LobbyPhase.ArePlayerMapMarkersLocked())
				Replace(saved);
			else
			{
				m_bRecoveryBlocked = true;
				m_sRecoveryStatus = "Recovery paused; saved plan preserved. " + error;
				Print("GC | Map recovery | " + m_sRecoveryStatus, LogLevel.WARNING);
			}
		}
		m_bReady = true;
		SaveRecovery();
		// Keep last-active time fresh even when nobody changes the map.
		GetGame().GetCallqueue().CallLater(SaveRecovery, 30000, true);
	}

	//------------------------------------------------------------------------------------------------
	void Changed()
	{
		m_iContentRevision++;
		if (!IsActive() || !m_bReady || m_bReplacing || m_bRecoveryBlocked)
			return;
		GetGame().GetCallqueue().Remove(SaveChanged);
		GetGame().GetCallqueue().CallLater(SaveChanged, 0);
	}

	//! Changes include replacement operations, even while recovery saves are suppressed.
	int GetContentRevision()
	{
		return m_iContentRevision;
	}

	//------------------------------------------------------------------------------------------------
	protected void SaveChanged()
	{
		SaveRecovery();
	}

	//------------------------------------------------------------------------------------------------
	protected GC_MapPlanData Capture()
	{
		SCR_MapMarkerManagerComponent manager = SCR_MapMarkerManagerComponent.GetInstance();
		if (!manager || !manager.GetMarkerConfig())
			return null;

		GC_MapPlanData data = new GC_MapPlanData();
		data.m_sWorld = GetGame().GetWorldFile();
		data.m_iLastActive = System.GetUnixTime();
		FactionManager factions = GetGame().GetFactionManager();
		for (int index; factions && index < factions.GetFactionsCount(); index++)
			data.m_aFactions.Insert(factions.GetFactionByIndex(index).GetFactionKey());
		array<SCR_MapMarkerBase> markers = manager.GetStaticMarkers();
		markers.InsertAll(manager.GetDisabledMarkers());
		foreach (SCR_MapMarkerBase marker : markers)
		{
			if (marker.GetMarkerID() < 0 || (marker.GetType() != SCR_EMapMarkerType.PLACED_CUSTOM
				&& marker.GetType() != SCR_EMapMarkerType.PLACED_MILITARY))
				continue;
			int position[2];
			marker.GetWorldPos(position);
			array<int> row = {marker.GetType(), position[0], position[1], marker.GetMarkerConfigID(),
				marker.GetMarkerFactionFlags(), marker.GetColorEntry(), marker.GetIconEntry(),
				marker.GetRotation(), marker.GetFlags()};
			data.m_aMarkers.Insert(row);
			data.m_aTexts.Insert(marker.GetCustomText());
		}
		m_Drawings.Capture(data.m_aDrawings);
		return data;
	}

	//------------------------------------------------------------------------------------------------
	protected string Validate(GC_MapPlanData data)
	{
		if (!data)
			return MAP_UNAVAILABLE;
		if (!m_Drawings.IsAvailable())
			return "Load the GC Lobby Map Drawing Plans addon to save or load drawings.";
		if (data.m_sWorld != GetGame().GetWorldFile())
			return "This plan belongs to a different mission.";
		if (!data.m_aMarkers || !data.m_aTexts || !data.m_aFactions || !data.m_aDrawings
			|| data.m_aMarkers.Count() != data.m_aTexts.Count() || data.m_aMarkers.Count() > 512)
			return "The plan contains invalid marker data.";
		FactionManager factions = GetGame().GetFactionManager();
		if (!factions || data.m_aFactions.Count() != factions.GetFactionsCount())
			return "The mission factions do not match this plan.";
		for (int index; index < data.m_aFactions.Count(); index++)
		{
			if (data.m_aFactions[index] != factions.GetFactionByIndex(index).GetFactionKey())
				return "The mission faction order does not match this plan.";
		}
		SCR_MapMarkerManagerComponent manager = SCR_MapMarkerManagerComponent.GetInstance();
		if (!manager || !manager.GetMarkerConfig())
			return MAP_UNAVAILABLE;
		SCR_MapMarkerConfig config = manager.GetMarkerConfig();
		foreach (int index, array<int> row : data.m_aMarkers)
		{
			if (!row || row.Count() != 9 || data.m_aTexts[index].Length() > 256
				|| row[1] < -1000000 || row[1] > 1000000 || row[2] < -1000000 || row[2] > 1000000)
				return "The plan contains invalid marker data.";
			if (row[0] == SCR_EMapMarkerType.PLACED_CUSTOM)
			{
				SCR_MapMarkerEntryPlaced custom = SCR_MapMarkerEntryPlaced.Cast(config.GetMarkerEntryConfigByType(row[0]));
				if (!custom || !custom.GetColorEntries().IsIndexValid(row[5]) || !custom.GetIconEntries().IsIndexValid(row[6]))
					return "A saved marker style is unavailable.";
			}
			else if (row[0] == SCR_EMapMarkerType.PLACED_MILITARY)
			{
				SCR_MapMarkerEntryMilitary military = SCR_MapMarkerEntryMilitary.Cast(config.GetMarkerEntryConfigByType(row[0]));
				if (!military || row[3] < 0 || !military.GetFactionEntry(row[3] % 100)
					|| !military.GetDimensionEntry(row[3] / 100))
					return "A saved military marker style is unavailable.";
			}
			else
				return "This plan contains an unsupported marker type.";
		}
		if (!m_Drawings.Validate(data.m_aDrawings))
			return "Drawing data is invalid or MapDrawing support is unavailable.";
		return string.Empty;
	}

	//------------------------------------------------------------------------------------------------
	protected void Replace(GC_MapPlanData data)
	{
		m_bReplacing = true;
		SCR_MapMarkerManagerComponent manager = SCR_MapMarkerManagerComponent.GetInstance();
		array<SCR_MapMarkerBase> markers = manager.GetStaticMarkers();
		markers.InsertAll(manager.GetDisabledMarkers());
		foreach (SCR_MapMarkerBase marker : markers)
		{
			if (marker.GetMarkerID() < 0 || (marker.GetType() != SCR_EMapMarkerType.PLACED_CUSTOM
				&& marker.GetType() != SCR_EMapMarkerType.PLACED_MILITARY))
				continue;
			PlayerController owner = GetGame().GetPlayerManager().GetPlayerController(marker.GetMarkerOwnerID());
			if (owner)
			{
				SCR_MapMarkerSyncComponent sync = SCR_MapMarkerSyncComponent.Cast(owner.FindComponent(SCR_MapMarkerSyncComponent));
				if (sync)
					sync.RemovePlayerMarker(marker.GetMarkerID());
			}
			manager.OnRemoveSynchedMarker(marker.GetMarkerID());
			manager.OnAskRemoveStaticMarker(marker.GetMarkerID());
		}
		foreach (int index, array<int> row : data.m_aMarkers)
		{
			SCR_MapMarkerBase marker = new SCR_MapMarkerBase();
			marker.SetType(row[0]);
			marker.SetWorldPos(row[1], row[2]);
			marker.SetMarkerConfigID(row[3]);
			marker.SetMarkerFactionFlags(row[4]);
			marker.SetColorEntry(row[5]);
			marker.SetIconEntry(row[6]);
			marker.SetRotation(row[7]);
			marker.SetFlags(row[8]);
			marker.SetCustomText(data.m_aTexts[index]);
			manager.InsertStaticMarker(marker, false, true);
		}
		m_Drawings.Replace(data.m_aDrawings);
		m_bReplacing = false;
	}

	//------------------------------------------------------------------------------------------------
	protected void SaveRecovery()
	{
		if (!IsActive() || !m_bReady || m_bReplacing || m_bRecoveryBlocked)
			return;
		GC_MapPlanData data = Capture();
		string error = Validate(data);
		if (!error.IsEmpty())
		{
			if (m_sRecoveryStatus != error)
				Print("GC | Map recovery | " + error, LogLevel.ERROR);
			m_sRecoveryStatus = error;
			return;
		}
		data.m_iGeneration = m_iGeneration + 1;
		int slot = data.m_iGeneration % 2;
		if (GC_MapPlanData.WriteFile(RECOVERY_FILE + slot.ToString() + ".json", data.Encode()))
		{
			m_iGeneration = data.m_iGeneration;
			m_sRecoveryStatus = "Recovery saved.";
		}
		else
		{
			string failure = "Recovery could not be saved. Check server storage and plan size.";
			if (m_sRecoveryStatus != failure)
				Print("GC | Map recovery | " + failure, LogLevel.ERROR);
			m_sRecoveryStatus = failure;
		}
	}

	//------------------------------------------------------------------------------------------------
	string Execute(int playerId, string action, string input, out string output)
	{
		string result;
		if (!IsActive() || !GetGame().GetPlayerManager().IsPlayerConnected(playerId) || !SCR_Global.IsAdmin(playerId))
			result = "An active admin login is required.";
		else if (!m_bReady)
			result = "Map recovery is still initializing.";
		else if (action == "status")
			result = m_sRecoveryStatus;
		else if (action == "save")
		{
			GC_MapPlanData captured = Capture();
			result = Validate(captured);
			if (result.IsEmpty())
			{
				output = captured.Encode();
				if (output.Length() > 131072)
				{
					output = string.Empty;
					result = "The plan exceeds the 128 KiB transfer limit.";
				}
				else
					result = "Plan exported.";
			}
		}
		else if (action != "load" && action != "clear")
			result = "Unknown map plan action.";
		else if (GC_LobbyPhase.ArePlayerMapMarkersLocked())
			result = "Load and Clear are available before gameplay only.";
		else if (!m_Drawings.IsAvailable())
			result = "Load the GC Lobby Map Drawing Plans addon to manage drawings.";
		else
		{
			GC_MapPlanData data = new GC_MapPlanData();
			if (action == "load")
			{
				if (!data.Decode(input))
					result = "The plan file is invalid or too large.";
				else
					result = Validate(data);
			}
			else
			{
				SCR_MapMarkerManagerComponent manager = SCR_MapMarkerManagerComponent.GetInstance();
				if (!manager || !manager.GetMarkerConfig())
					result = MAP_UNAVAILABLE;
			}
			if (result.IsEmpty())
			{
				Replace(data);
				m_bRecoveryBlocked = false;
				SaveRecovery();
				if (action == "load")
					result = "Plan loaded. " + m_sRecoveryStatus;
				else
					result = "Shared map cleared. " + m_sRecoveryStatus;
			}
		}
		GC_AdminActionLogger.Log(playerId, "map-plan", action, result);
		return result;
	}

	//------------------------------------------------------------------------------------------------
	void Stop()
	{
		GetGame().GetCallqueue().Remove(Initialize);
		GetGame().GetCallqueue().Remove(SaveChanged);
		GetGame().GetCallqueue().Remove(SaveRecovery);
		m_bReady = false;
		m_Mode = null;
	}
}
