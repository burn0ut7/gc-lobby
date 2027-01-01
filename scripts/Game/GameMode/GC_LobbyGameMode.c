//! Add-on-owned game-mode root used only by GameMode_Lobby.et. Other game modes
//! continue to instantiate their original game-mode classes.
class GC_LobbyGameModeClass : SCR_BaseGameModeClass
{
}

class GC_LobbyGameMode : SCR_BaseGameMode
{
	//------------------------------------------------------------------------------------------------
	//! Spectator bodies may exist before their issued radio has replicated.
	override bool GRAY_AllowsBabel(IEntity body)
	{
		GC_LobbyManager manager = GetLobbyManagerComponent();
		return manager && manager.GetLobbyPhase() == SCR_EGameModeState.GAME
			&& body && !body.FindComponent(GC_LobbySpectatorBodyComponent) && super.GRAY_AllowsBabel(body);
	}

	//------------------------------------------------------------------------------------------------
	//! Apply Lobby priority through Slider's per-speaker gain. The original
	//! 0.3 power multiplier corresponds to sqrt(0.3) on the volume control.
	override int GRAY_PlayerLevel(int id)
	{
		int level = super.GRAY_PlayerLevel(id);
		GC_LobbyPlayerController listener = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (listener && listener.IsLobbyVoiceLowered(id) && GetGameMode() == this && GRAY_SpectatorVoice.Active(listener.GetControlledEntity()))
			return Math.Round(level * Math.Sqrt(0.3));

		return level;
	}

	[Attribute("1", UIWidgets.CheckBox, "Stow the held weapon when becoming unconscious. Live grenades still drop. Set before starting the world.", category: "GC Lobby Gameplay")]
	protected bool m_bKeepWeaponWhenUnconscious = true;

	// The attributes own these defaults. Field initializers overwrite explicit world overrides.
	[Attribute("1", UIWidgets.CheckBox, "Collect GC Lobby statistics, session history and playback. Disable for a full collection-off performance run. Set before starting the world.", category: "GC Lobby Collection")]
	protected bool m_bCollectionEnabled;

	[Attribute("0", UIWidgets.CheckBox, "Only group leaders may place custom markers during briefing.", category: "GC Lobby Gameplay")]
	protected bool m_bBriefingLeaderMarkers;

	[Attribute("1", UIWidgets.CheckBox, "Record playback telemetry, including turret direction. Requires Collection Enabled. Disable to compare playback cost while retaining statistics. Set before starting the world.", category: "GC Lobby Collection")]
	protected bool m_bPlaybackTelemetryEnabled;

	protected SCR_EGameModeState m_eLastPresentedPhase = -1;
	protected bool m_bOwnsLobbySfxMute;
	protected bool m_bPhaseAudioStopped;
	protected float m_fPreviousSfxVolume;
	protected ref GC_MapPlans m_MapPlans;
	protected ref GC_AOLimitSystem m_AOLimits;
	protected ref GC_BoundaryRuntime m_Boundaries;

	protected ref GC_MapShapeSystem m_MapShapes;
	protected GC_LobbyManager m_LobbyManagerComponent;
	protected ref GC_BoundaryAdmin m_BoundaryAdmin;
	//! Derived metadata belongs to this world, not an individual inventory menu.
	protected ref GC_ItemCatalogue m_GearCatalogue;

	//------------------------------------------------------------------------------------------------
	GC_LobbyManager GetLobbyManagerComponent()
	{
		if (!m_LobbyManagerComponent)
			m_LobbyManagerComponent = GC_LobbyManager.Cast(FindComponent(GC_LobbyManager));
		return m_LobbyManagerComponent;
	}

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
		// A late spawn or loading screen can restore the SFX mix after preview or debrief opens.
		SCR_EGameModeState phase = GetState();
		if ((phase == SCR_EGameModeState.PREGAME || phase == SCR_EGameModeState.POSTGAME) && AudioSystem.GetMasterVolume(AudioSystem.SFX) > 0)
			UpdateLocalPhaseAudio();

		if (phase == SCR_EGameModeState.GAME)
		{
			GC_LobbyPlayerController lobbyController = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
			if (lobbyController)
				lobbyController.GC_EnsureEndingHud(GC_LobbyManager.GetManager());
		}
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
		{
			GC_ServerLaunchReceipt.Write();
			string briefingLaunchId;
			GC_LobbyManager manager = GC_LobbyManager.GetManager();
			if (manager && System.GetCLIParam("gcBriefingLaunchId", briefingLaunchId))
				manager.GC_StartEventBriefing(briefingLaunchId);
		}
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
		if (m_BoundaryAdmin)
			m_BoundaryAdmin.OnPhaseChanged();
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
			|| phase == SCR_EGameModeState.BRIEFING || phase == SCR_EGameModeState.POSTGAME;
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
			return;

		if (!localController)
			localController = GetGame().GetPlayerController();
		if (!localController)
			return;

		MenuManager menuManager = GetGame().GetMenuManager();
		if (!menuManager)
		{
			PrintFormat("GC | Phase | presentation unavailable: source=%1 phase=%2 reason=no-menu-manager", source, GC_LobbyManager.GetPhaseName(GetState()), level: LogLevel.ERROR);
			return;
		}

		SCR_EGameModeState phase = GetState();
		bool joining = m_eLastPresentedPhase == -1;
		if (joining)
			PrintFormat("GC | Phase | local presentation ready: state=%1", GC_LobbyManager.GetPhaseName(phase));
		else if (m_eLastPresentedPhase == phase)
			return;
		else if ((m_eLastPresentedPhase == SCR_EGameModeState.PREGAME && phase == SCR_EGameModeState.SLOTTING)
			|| (m_eLastPresentedPhase == SCR_EGameModeState.SLOTTING && phase == SCR_EGameModeState.BRIEFING))
		{
			if (!m_bPhaseAudioStopped && GetGameMode() == this && !ArmaReforgerLoadingAnim.IsOpen())
				GC_AdminMessagePopupComponent.PlayNotificationSound("{B25F0C02B15CC994}Sounds/UI/Samples/Menu/UI_Map_Open.wav");
		}
		m_eLastPresentedPhase = phase;

		bool joinRoster = joining && (phase == SCR_EGameModeState.BRIEFING || phase == SCR_EGameModeState.GAME);
		bool showSlotting = phase == SCR_EGameModeState.SLOTTING || joinRoster;
		if (phase == SCR_EGameModeState.BRIEFING && !joining)
		{
			GC_LobbyManager lobbyManager = GC_LobbyManager.Cast(FindComponent(GC_LobbyManager));
			showSlotting = !lobbyManager || !lobbyManager.GetBriefingSlot(localController.GetPlayerId());
		}

		// Remove any stale local lobby view without disturbing spectator, pause,
		// Game Master, or another game mode's menus.
		if (phase != SCR_EGameModeState.PREGAME)
			menuManager.CloseMenuByPreset(ChimeraMenuPreset.GC_Lobby_PreviewMenu);
		if (!showSlotting)
			menuManager.CloseMenuByPreset(ChimeraMenuPreset.GC_Lobby_SlottingMenu);
		if (phase != SCR_EGameModeState.BRIEFING || showSlotting)
			menuManager.CloseMenuByPreset(ChimeraMenuPreset.GC_Lobby_BriefingMenu);
		if (phase != SCR_EGameModeState.POSTGAME)
		{
			menuManager.CloseMenuByPreset(ChimeraMenuPreset.GC_Lobby_DebriefMenu);
			menuManager.CloseMenuByPreset(ChimeraMenuPreset.GC_Lobby_VotingMenu);
			GC_LobbyPlayerController statsController = GC_LobbyPlayerController.Cast(localController);
			if (statsController)
				statsController.GC_ClearDebriefCache();
		}

		if (phase == SCR_EGameModeState.PREGAME)
			menuManager.OpenMenu(ChimeraMenuPreset.GC_Lobby_PreviewMenu, 0, true);
		else if (showSlotting)
		{
			MenuBase roster = menuManager.FindMenuByPreset(ChimeraMenuPreset.GC_Lobby_SlottingMenu);
			if (!roster)
				roster = menuManager.OpenMenu(ChimeraMenuPreset.GC_Lobby_SlottingMenu, 0, true);
			GC_Lobby_SlottingMenu slotting = GC_Lobby_SlottingMenu.Cast(roster);
			if (slotting && joinRoster)
				slotting.BeginJoinSelection();
		}
		else if (phase == SCR_EGameModeState.POSTGAME)
		{
			GC_LobbyPlayerController voteController = GC_LobbyPlayerController.Cast(localController);
			if (voteController)
				voteController.GC_BeginPostgamePresentation();
			else
				menuManager.OpenMenu(ChimeraMenuPreset.GC_Lobby_DebriefMenu, 0, true);
		}
		else if (phase == SCR_EGameModeState.BRIEFING)
			menuManager.OpenMenu(ChimeraMenuPreset.GC_Lobby_BriefingMenu, 0, true);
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
