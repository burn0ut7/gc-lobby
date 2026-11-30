//! Add-on-owned game-mode root used only by GameMode_Lobby.et. Other game modes
//! continue to instantiate their original game-mode classes.
class GC_LobbyGameModeClass : SCR_BaseGameModeClass
{
}

class GC_LobbyGameMode : SCR_BaseGameMode
{
	[Attribute("1", UIWidgets.CheckBox, "Stow the held weapon when becoming unconscious. Live grenades still drop. Set before starting the world.", category: "GC Lobby Gameplay")]
	protected bool m_bKeepWeaponWhenUnconscious = true;

	[Attribute("1", UIWidgets.CheckBox, "Collect GC Lobby statistics, session history and playback. Disable for a full collection-off performance run. Set before starting the world.", category: "GC Lobby Collection")]
	protected bool m_bCollectionEnabled = true;

	[Attribute("0", UIWidgets.CheckBox, "Only group leaders may place custom markers during briefing.", category: "GC Lobby Gameplay")]
	protected bool m_bBriefingLeaderMarkers;

	[Attribute("1", UIWidgets.CheckBox, "Record playback telemetry, including turret direction. Requires Collection Enabled. Disable to compare playback cost while retaining statistics. Set before starting the world.", category: "GC Lobby Collection")]
	protected bool m_bPlaybackTelemetryEnabled = true;

	protected SCR_EGameModeState m_eLastPresentedPhase = -1;
	protected bool m_bOwnsLobbySfxMute;
	protected bool m_bPhaseAudioStopped;
	protected float m_fPreviousSfxVolume;
	protected ref GC_MapPlans m_MapPlans;
	protected ref GC_AOLimitSystem m_AOLimits;
	protected ref GC_BoundaryRuntime m_Boundaries;

	protected ref GC_MapShapeSystem m_MapShapes;
	protected ref GC_BoundaryAdmin m_BoundaryAdmin;
	//! Derived metadata belongs to this world, not an individual inventory menu.
	protected ref GC_ItemCatalogue m_GearCatalogue;

	//------------------------------------------------------------------------------------------------
	GC_ItemCatalogue GetGearCatalogue()
	{
		if (GetGameMode() != this || RplSession.Mode() == RplMode.Dedicated)
			return null;
		if (!m_GearCatalogue || m_GearCatalogue.HasAuthoredChanges())
		{
			m_GearCatalogue = new GC_ItemCatalogue();
			m_GearCatalogue.Start();
		}
		return m_GearCatalogue;
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		super.EOnFrame(owner, timeSlice);
		if (GetGameMode() != this || RplSession.Mode() == RplMode.Dedicated)
			return;
		// Loading and spawn can finish after Preview opens and restore the SFX mix.
		if (GetState() == SCR_EGameModeState.PREGAME && AudioSystem.GetMasterVolume(AudioSystem.SFX) > 0)
			UpdateLocalPhaseAudio();

		PlayerController controller = GetGame().GetPlayerController();
		if (!controller)
			return;
		if (GetState() == SCR_EGameModeState.GAME)
		{
			GC_LobbyPlayerController lobbyController = GC_LobbyPlayerController.Cast(controller);
			if (lobbyController)
				lobbyController.GC_EnsureEndingHud(GC_LobbyManager.GetManager());
		}
		// Prewarm only for local administrators. Explicit Workbench browser use
		// can also acquire this cache; ordinary clients do not scan the mod pack.
		if (!SCR_Global.IsAdmin(controller.GetPlayerId()) && !GC_GearSession.IsWorkbench(controller.GetControlledEntity()))
			return;
		GetGearCatalogue().TickFrame(timeSlice);
	}

	//------------------------------------------------------------------------------------------------
	bool IsCollectionEnabled()
	{
		return m_bCollectionEnabled;
	}

	//------------------------------------------------------------------------------------------------
	bool HasBriefingLeaderMarkers()
	{
		return m_bBriefingLeaderMarkers;
	}

	//------------------------------------------------------------------------------------------------
	bool IsKeepWeaponWhenUnconsciousEnabled()
	{
		return m_bKeepWeaponWhenUnconscious;
	}

	//------------------------------------------------------------------------------------------------
	bool IsPlaybackTelemetryEnabled()
	{
		return m_bCollectionEnabled && m_bPlaybackTelemetryEnabled;
	}

	//------------------------------------------------------------------------------------------------
	GC_BoundaryRuntime GetBoundaries()
	{
		return m_Boundaries;
	}

	//------------------------------------------------------------------------------------------------
	GC_BoundaryAdmin GetBoundaryAdmin()
	{
		return m_BoundaryAdmin;
	}

	//------------------------------------------------------------------------------------------------
	GC_MapShapeSystem GetMapShapes()
	{
		return m_MapShapes;
	}

	//------------------------------------------------------------------------------------------------
	GC_AOLimitSystem GetAOLimits()
	{
		return m_AOLimits;
	}

	//------------------------------------------------------------------------------------------------
	GC_MapPlans GetMapPlans()
	{
		return m_MapPlans;
	}

	//! Returns the active GC Lobby game mode, or null while another mode or the
	//! editor is active.
	static GC_LobbyGameMode GetGameMode()
	{
		if (SCR_Global.IsEditMode())
			return null;

		return GC_LobbyGameMode.Cast(GetGame().GetGameMode());
	}

	override void EOnInit(IEntity owner)
	{
		super.EOnInit(owner);
		if (SCR_Global.IsEditMode())
			return;

		UpdateDayAdvancement();
		if (RplSession.Mode() != RplMode.Dedicated)
		{
			ArmaReforgerLoadingAnim.m_onExitLoadingScreen.Insert(UpdateLocalPhaseAudio);
			UpdateLocalPhaseAudio();
		}
		if (Replication.IsServer())
		{
			m_BoundaryAdmin = new GC_BoundaryAdmin();
			m_BoundaryAdmin.Start(this);
			m_MapShapes = new GC_MapShapeSystem();
			m_MapPlans = new GC_MapPlans();
			m_MapPlans.Start(this);
			m_Boundaries = new GC_BoundaryRuntime(this);
			m_AOLimits = new GC_AOLimitSystem();
			m_AOLimits.Start(this);
		}

		PrintFormat("GC | Phase UI Trace | game mode initialized: this=%1 state=%2 server=%3 rplMode=%4 playerController=%5 menuManager=%6", this, GC_LobbyManager.GetPhaseName(GetState()), Replication.IsServer(), RplSession.Mode(), GetGame().GetPlayerController(), GetGame().GetMenuManager());
		string launchId;
		if (RplSession.Mode() == RplMode.Dedicated && System.GetCLIParam("gcLaunchId", launchId))
		{
			PrintFormat("GC | Launch | awaiting acknowledgement id=%1", launchId);
			GetGame().GetCallqueue().CallLater(GC_WriteLaunchReceipt, 5000, false);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_WriteLaunchReceipt()
	{
		if (GetGameMode() == this && RplSession.Mode() == RplMode.Dedicated && Replication.IsServer())
			GC_ServerLaunchReceipt.Write();
	}

	//------------------------------------------------------------------------------------------------
	//! Phase changes must never enable the dedicated radio/listener body's controls.
	override protected void SetLocalControls(bool enabled)
	{
		PlayerController player = GetGame().GetPlayerController();
		IEntity body;
		if (player)
			body = player.GetControlledEntity();
		if (body && body.FindComponent(GC_LobbySpectatorBodyComponent))
			enabled = false;
		super.SetLocalControls(enabled);
	}

	//! Live transitions and JIP both use the replicated base game-mode state.
	override protected void OnGameStateChanged()
	{
		super.OnGameStateChanged();
		UpdateDayAdvancement();
		UpdateLocalPhaseAudio();
		if (m_Boundaries)
			m_Boundaries.Changed();
		GC_SessionLogComponent logs = GC_SessionLogComponent.GetInstance();
		if (logs)
			logs.RecordPhase();
		GC_LobbyFreezeComponent freeze = GC_LobbyFreezeComponent.Cast(FindComponent(GC_LobbyFreezeComponent));
		if (freeze)
			freeze.OnPhaseChanged();

		PrintFormat("GC | Phase UI Trace | game state callback: state=%1 server=%2 playerController=%3 menuManager=%4", GC_LobbyManager.GetPhaseName(GetState()), Replication.IsServer(), GetGame().GetPlayerController(), GetGame().GetMenuManager());
		UpdateLocalPhasePresentation(null, "game-state-changed");
		// A countdown RPC can arrive before the phase replication that permits its HUD.
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (controller)
			controller.GC_UpdateBoundaryDetection();
		if (GetState() == SCR_EGameModeState.GAME && controller)
			controller.GC_RequestBoundaryPresentation();
	}

	//------------------------------------------------------------------------------------------------
	//! Read the replicated phase locally, including initial/JIP state. Loading
	//! owns the mix while open and resets it before its exit notification.
	protected void UpdateLocalPhaseAudio()
	{
		if (m_bPhaseAudioStopped || SCR_Global.IsEditMode() || RplSession.Mode() == RplMode.Dedicated
			|| GC_LobbyGameMode.GetGameMode() != this || ArmaReforgerLoadingAnim.IsOpen())
			return;

		SCR_EGameModeState phase = GetState();
		bool mute = phase == SCR_EGameModeState.PREGAME || phase == SCR_EGameModeState.SLOTTING
			|| phase == SCR_EGameModeState.BRIEFING;
		if (!mute)
		{
			RestoreLocalSfxVolume();
			return;
		}

		if (!m_bOwnsLobbySfxMute)
			m_fPreviousSfxVolume = AudioSystem.GetMasterVolume(AudioSystem.SFX);
		if (AudioSystem.SetMasterVolume(AudioSystem.SFX, 0))
			m_bOwnsLobbySfxMute = true;
		else
			Print("GC | Audio | Failed to mute lobby SFX", LogLevel.ERROR);
	}

	//------------------------------------------------------------------------------------------------
	protected void RestoreLocalSfxVolume()
	{
		if (!m_bOwnsLobbySfxMute)
			return;

		// Do not overwrite a loading screen or a later owner's volume change.
		if (!ArmaReforgerLoadingAnim.IsOpen() && AudioSystem.GetMasterVolume(AudioSystem.SFX) == 0)
			AudioSystem.SetMasterVolume(AudioSystem.SFX, m_fPreviousSfxVolume);
		m_bOwnsLobbySfxMute = false;
	}

	//------------------------------------------------------------------------------------------------
	//! Called at world shutdown as well as destruction; idempotent for teardown.
	void StopLocalPhaseAudio()
	{
		m_bPhaseAudioStopped = true;
		ArmaReforgerLoadingAnim.m_onExitLoadingScreen.Remove(UpdateLocalPhaseAudio);
		RestoreLocalSfxVolume();
	}

	//------------------------------------------------------------------------------------------------
	//! The native weather manager owns time progression and its replication.
	protected void UpdateDayAdvancement()
	{
		if (SCR_Global.IsEditMode() || !Replication.IsServer())
			return;

		SCR_EGameModeState phase = GetState();
		if (phase != SCR_EGameModeState.PREGAME && phase != SCR_EGameModeState.SLOTTING
			&& phase != SCR_EGameModeState.BRIEFING && phase != SCR_EGameModeState.GAME)
			return;

		ChimeraWorld world = ChimeraWorld.CastFrom(GetWorld());
		TimeAndWeatherManagerEntity weather;
		if (world)
			weather = world.GetTimeAndWeatherManager();
		if (!weather)
		{
			Print("GC | Time | No time and weather manager; cannot apply phase clock policy", LogLevel.WARNING);
			return;
		}

		bool advancing = phase == SCR_EGameModeState.GAME;
		if (!weather.SetIsDayAutoAdvanced(advancing))
			Print("GC | Time | Failed to set automatic day advancement", LogLevel.ERROR);
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnPlayerRoleChange(int playerId, EPlayerRole roleFlags)
	{
		// Native editor-mode listeners may change GAME_MASTER during an admin
		// notification. Dispatch outside that native stack to avoid recursive
		// invocation of the base game mode's role event. Authority remains native.
		GetGame().GetCallqueue().CallLater(DispatchPlayerRoleChange, 0, false, playerId, roleFlags);
	}

	//------------------------------------------------------------------------------------------------
	protected void DispatchPlayerRoleChange(int playerId, EPlayerRole roleFlags)
	{
		if (GetGame().GetGameMode() != this)
			return;

		super.OnPlayerRoleChange(playerId, roleFlags);

		if (!Replication.IsServer())
			return;

		GC_LobbyManager lobbyManager = GC_LobbyManager.Cast(FindComponent(GC_LobbyManager));
		if (lobbyManager)
			lobbyManager.PublishPlayerRoleChanged(playerId, roleFlags);
	}

	//! The local player controller calls this from OnInit. State changes call the
	//! same function so initial and subsequent presentation cannot diverge.
	void UpdateLocalPhasePresentation(PlayerController localController = null, string source = "unspecified")
	{
		UpdateLocalPhaseAudio();
		// A headed listen server owns local UI just like a connected client. Only
		// a dedicated server has no local presentation.
		if (RplSession.Mode() == RplMode.Dedicated)
		{
			PrintFormat("GC | Phase UI Trace | presentation stopped: source=%1 reason=dedicated-server state=%2", source, GC_LobbyManager.GetPhaseName(GetState()));
			return;
		}

		PlayerController publishedController = GetGame().GetPlayerController();
		MenuManager menuManager = GetGame().GetMenuManager();
		MenuBase topMenu;
		if (menuManager)
			topMenu = menuManager.GetTopMenu();
		PrintFormat("GC | Phase UI Trace | presentation requested: source=%1 state=%2 suppliedController=%3 publishedController=%4 menuManager=%5 top=%6", source, GC_LobbyManager.GetPhaseName(GetState()), localController, publishedController, menuManager, topMenu);

		if (!localController)
			localController = publishedController;
		if (!localController)
		{
			PrintFormat("GC | Phase UI Trace | presentation stopped: source=%1 reason=no-player-controller state=%2", source, GC_LobbyManager.GetPhaseName(GetState()));
			return;
		}

		if (!menuManager)
		{
			PrintFormat("GC | Phase UI Trace | presentation stopped: source=%1 reason=no-menu-manager state=%2", source, GC_LobbyManager.GetPhaseName(GetState()), level: LogLevel.ERROR);
			return;
		}

		SCR_EGameModeState phase = GetState();
		if (m_eLastPresentedPhase == -1)
			PrintFormat("GC | Phase | local presentation ready: state=%1", GC_LobbyManager.GetPhaseName(phase));
		else if ((m_eLastPresentedPhase == SCR_EGameModeState.PREGAME && phase == SCR_EGameModeState.SLOTTING)
			|| (m_eLastPresentedPhase == SCR_EGameModeState.SLOTTING && phase == SCR_EGameModeState.BRIEFING))
		{
			if (!m_bPhaseAudioStopped && GetGameMode() == this && !ArmaReforgerLoadingAnim.IsOpen())
				GC_AdminMessagePopupComponent.PlayNotificationSound("{B25F0C02B15CC994}Sounds/UI/Samples/Menu/UI_Map_Open.wav");
		}
		m_eLastPresentedPhase = phase;

		// Remove any stale local lobby view without disturbing spectator, pause,
		// Game Master, or another game mode's menus.
		if (phase != SCR_EGameModeState.PREGAME)
			menuManager.CloseMenuByPreset(ChimeraMenuPreset.GC_Lobby_PreviewMenu);
		if (phase != SCR_EGameModeState.SLOTTING)
			menuManager.CloseMenuByPreset(ChimeraMenuPreset.GC_Lobby_SlottingMenu);
		if (phase != SCR_EGameModeState.BRIEFING)
			menuManager.CloseMenuByPreset(ChimeraMenuPreset.GC_Lobby_BriefingMenu);
		if (phase != SCR_EGameModeState.POSTGAME)
		{
			menuManager.CloseMenuByPreset(ChimeraMenuPreset.GC_Lobby_DebriefMenu);
			menuManager.CloseMenuByPreset(ChimeraMenuPreset.GC_Lobby_VotingMenu);
			GC_LobbyPlayerController statsController = GC_LobbyPlayerController.Cast(localController);
			if (statsController)
				statsController.GC_ClearDebriefCache();
		}

		PrintFormat("GC | Phase UI Trace | applying authoritative presentation: source=%1 phase=%2 controller=%3 topBefore=%4", source, GC_LobbyManager.GetPhaseName(phase), localController, menuManager.GetTopMenu());
		MenuBase openedMenu;
		if (phase == SCR_EGameModeState.PREGAME)
			openedMenu = menuManager.OpenMenu(ChimeraMenuPreset.GC_Lobby_PreviewMenu, 0, true);
		else if (phase == SCR_EGameModeState.SLOTTING)
			openedMenu = menuManager.OpenMenu(ChimeraMenuPreset.GC_Lobby_SlottingMenu, 0, true);
		else if (phase == SCR_EGameModeState.POSTGAME)
		{
			GC_LobbyPlayerController voteController = GC_LobbyPlayerController.Cast(localController);
			if (voteController)
				voteController.GC_BeginPostgamePresentation();
			else
				openedMenu = menuManager.OpenMenu(ChimeraMenuPreset.GC_Lobby_DebriefMenu, 0, true);
		}
		else if (phase == SCR_EGameModeState.BRIEFING)
		{
			GC_LobbyManager lobbyManager = GC_LobbyManager.Cast(FindComponent(GC_LobbyManager));
			if (lobbyManager && lobbyManager.GetPlayerFaction(localController.GetPlayerId()))
				openedMenu = menuManager.OpenMenu(ChimeraMenuPreset.GC_Lobby_BriefingMenu, 0, true);
		}

		PrintFormat("GC | Phase UI Trace | menu open result: source=%1 phase=%2 menu=%3 top=%4", source, GC_LobbyManager.GetPhaseName(phase), openedMenu, menuManager.GetTopMenu());
	}

	override protected bool CanStartGameMode()
	{
		if (GetState() == SCR_EGameModeState.GAME)
			return super.CanStartGameMode();

		return false;
	}
	//------------------------------------------------------------------------------------------------
	void ~GC_LobbyGameMode()
	{
		StopLocalPhaseAudio();
		if (m_Boundaries && GetGame())
			m_Boundaries.Stop();
		if (m_BoundaryAdmin && GetGame())
			m_BoundaryAdmin.Stop();
		if (m_MapShapes)
			m_MapShapes.Stop();
		if (m_AOLimits && GetGame())
			m_AOLimits.Stop();
		if (m_MapPlans && GetGame())
			m_MapPlans.Stop();
		if (GetGame())
		{
			GetGame().GetCallqueue().Remove(DispatchPlayerRoleChange);
			GetGame().GetCallqueue().Remove(GC_WriteLaunchReceipt);
		}
	}

}
