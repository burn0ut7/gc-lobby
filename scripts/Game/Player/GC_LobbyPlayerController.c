enum GC_ELobbyPlayerState
{
	SPECTATOR,
	PLAYING
}

class GC_ReceivedLobbyVoice
{
	int m_iSlot;
	float m_fExpiry;
	bool m_bLowered;
	GC_LobbySpectatorBodyComponent m_Body;
}

class GC_LobbyPlayerControllerClass : SCR_PlayerControllerClass
{
}

//! GC Lobby-only owning controller. The GC Lobby game-mode prefab selects a
//! dedicated player-controller prefab using this class.
class GC_LobbyPlayerController : SCR_PlayerController
{
	protected bool m_bFactionReadinessPending;
	protected string m_sFactionReadinessError;
	ref ScriptInvoker<string> m_OnFactionReadinessResult = new ScriptInvoker<string>();

	ref ScriptInvoker<int, string, string, string> m_OnSlotReservationResult = new ScriptInvoker<int, string, string, string>();
	ref ScriptInvoker<int, string> m_OnAdminGroupLockResult = new ScriptInvoker<int, string>();
	ref ScriptInvoker<int, string> m_OnAdminFactionRulesResult = new ScriptInvoker<int, string>();

	//! The eight-argument RPC ceiling leaves one integer for both sight indexes.
	//! Each index is offset by one so zero represents the no-sight/no-zoom state.
	static const int NETWORK_CAMERA_SIGHT_STATE_SCALE = 65536;
	protected static const ResourceName SPECTATOR_CAMERA_PREFAB = "{0C428AB427BB44F5}Prefabs/Editor/Camera/GC_SpectatorCamera.et";
	protected static const int EDITOR_MANAGER_ATTACH_RETRIES = 20;
	[Attribute("30", desc: "Networked first-person camera snapshots per second (1-60).")]
	protected int m_iNetworkCameraUpdateRate;
	[Attribute("0.2", desc: "Seconds of travel represented by each live projectile segment and final-segment retention.")]
	protected float m_fProjectileTraceDuration;

	protected GC_ELobbyPlayerState m_eLobbyPlayerState;
	protected GC_SpectatorManualCamera m_SpectatorCamera;
	protected bool m_bLastCharacterViewValid;
	protected vector m_vLastCharacterEyePosition;
	protected vector m_vSpectatorBodyPosition;
	protected vector m_vLastCharacterViewDirection;
	protected ref GC_SpectatorCameraContextAction m_ShoulderCameraAction;
	protected ref GC_SpectatorCameraContextAction m_FollowCameraAction;
	protected ref GC_SpectatorCameraContextAction m_MirrorCameraAction;
	protected ref GC_SpectatorCameraContextAction m_NetworkCameraAction;
	protected int m_iServerNetworkCameraTargetPlayerId = -1;
	protected int m_iServerNetworkCameraSpectatorPlayerId = -1;
	protected ref array<int> m_aNetworkCameraSpectators = new array<int>();
	protected bool m_bPublishNetworkCamera;
	protected float m_fNextNetworkCameraSampleTime;
	protected int m_iNetworkCameraSequence;
	protected MenuBase m_SpectatorMenu;
	protected ref GC_SpectatorMarkerOverlay m_SpectatorMarkerOverlay;
	protected SCR_EditorManagerEntity m_EditorManager;
	protected int m_iEditorManagerAttachAttempts;
	protected bool m_bEditorOpen;
	//! Remains true while gameplay expects the local spectator presentation.
	//! Temporary possession suspends the presentation without losing this intent.
	protected bool m_bSpectatorPresentationRequested;
	protected ref GC_SpectatorPreferences m_SpectatorPreferences;
	//! Actual camera state can differ from the preference if the light cannot be created.
	protected bool m_bSpectatorNightModeEnabled;
	protected ref GC_KilledFromSnapshot m_KilledFromSnapshot;
	protected string m_sPendingKilledFromSnapshot;
	protected static const int KILLED_FROM_PART_BYTES = 4096;
	protected static const int KILLED_FROM_MAX_PARTS = GC_KilledFromSnapshot.MAX_NETWORK_BYTES / KILLED_FROM_PART_BYTES;
	protected string m_sOutgoingKilledFromSnapshot;
	protected int m_iKilledFromSendSequence;
	protected int m_iKilledFromReceiveSequence;
	protected int m_iKilledFromNextPart;
	protected int m_iKilledFromPartCount;
	protected ref GC_KilledFromDamageTracker m_KilledFromTracker;
	protected ref array<ref GC_KilledFromDamageTracker> m_aPendingKilledFromTrackers = {};
	protected int m_iKilledFromLife;
	protected PauseMenuUI m_PauseMenu;
	protected SCR_EditorManagerEntity m_PauseEditorManager;
	protected Widget m_wPauseSlottingButton;
	protected Widget m_wPauseBriefingButton;
	protected SCR_ButtonTextComponent m_PauseSlottingButton;
	protected SCR_ButtonTextComponent m_PauseBriefingButton;
	protected InputManager m_LobbyInputManager;
	[RplProp(onRplName: "ApplyLobbyRadio")]
	protected int m_iLobbyChatFrequency = GC_LobbyRadio.INACTIVE_FREQUENCY;
	[RplProp(onRplName: "ApplyLobbyRadio")]
	protected int m_iLobbyFactionFrequency = GC_LobbyRadio.INACTIVE_FREQUENCY;
	[RplProp(onRplName: "ApplyLobbyRadio")]
	protected bool m_bLobbyVoiceDeafened;
	protected SCR_InventoryStorageManagerComponent m_SpectatorInventory;
	protected BaseRadioComponent m_SpectatorRadio;
	protected bool m_bTuningLobbyRadio;
	protected int m_iLobbyVoiceRequest;
	protected int m_iLobbyVoiceSlot = -1;
	protected bool m_bLobbyVoiceHeld;
	protected bool m_bGamepadVoice;
	protected MenuBase m_GamepadVoiceMenu;
	protected int m_iGamepadVoiceCombo;
	protected SCR_VoNComponent m_LobbyObservedVoice;
	protected ref map<int, ref GC_ReceivedLobbyVoice> m_mReceivedVoices = new map<int, ref GC_ReceivedLobbyVoice>();
	protected GC_LobbyManager m_VoiceMixManager;
	// Player, observed Lobby dial (or -1 for ordinary speech), active.
	ref ScriptInvoker<int, int, bool> m_OnVoiceActivity = new ScriptInvoker<int, int, bool>();
	ref ScriptInvoker m_OnLobbyRadioChanged = new ScriptInvoker();
	ref ScriptInvoker<bool, int> m_OnScenarioParameterResult = new ScriptInvoker<bool, int>();
	protected int m_iScenarioParameterRequest;
	protected SCR_VONController m_LobbyCapture;
	protected int m_iServerLobbyVoiceSlot = -1;
	protected int m_iAdminFollowPendingRequest;
	protected int m_iAdminFollowPendingTarget;
	protected UUID m_sAdminFollowPendingIdentity;
	protected int m_iAdminFollowIssuedAt;
	protected bool m_bAdminFollowPending;
	ref ScriptInvoker m_OnAdminReport = new ScriptInvoker();
	protected bool m_bLobbyDisabledNativeVoice;
	//! Server-only, session-local permission to receive new Admin-channel messages.
	protected float m_fAdminChatReceiveUntil;

	//------------------------------------------------------------------------------------------------
	void RenewAdminChatReceiveWindow()
	{
		if (Replication.IsServer() && GC_LobbyManager.GetManager())
			m_fAdminChatReceiveUntil = GetGame().GetWorld().GetWorldTime() + 180000;
	}

	//------------------------------------------------------------------------------------------------
	bool CanReceiveAdminChat()
	{
		if (!Replication.IsServer() || !GC_LobbyManager.GetManager())
			return false;

		return SCR_Global.IsAdmin(GetPlayerId()) || GetGame().GetWorld().GetWorldTime() < m_fAdminChatReceiveUntil;
	}

	void ~GC_LobbyPlayerController()
	{
		ShutdownLobbyPresentation();
	}

	//------------------------------------------------------------------------------------------------
	//! Release owned local state before the world changes, not only on destruction.
	void ShutdownLobbyPresentation()
	{
		GC_LobbyPlayerController.Cast(this).GC_CloseCaptureHud();
		GC_StopPlayerTools();
		GC_StopControlFreeze();
		BindSpectatorInventory(null);
		GC_BindEligibilityLife(null);
		GetGame().GetCallqueue().Remove(GC_RefreshBodyEligibility);
		GC_LobbyPlayerController.Cast(this).GC_CloseWelcome();
		GC_LobbyPlayerController.Cast(this).GC_StopRadioListening();
		m_aAdminMessages.Clear();
		if (GetGame().GetPlayerController() == this)
		{
			GC_AdminMessagePopupComponent.CloseAll();
			GC_AdminToolsComponent.Close();
		}
		StopLobbyVoice(true);
		BindLobbyVoiceActivity(null);
		if (m_LobbyInputManager)
		{
			m_LobbyInputManager.RemoveActionListener("VONDirect", EActionTrigger.DOWN, LobbyChatDown);
			m_LobbyInputManager.RemoveActionListener("VONDirect", EActionTrigger.UP, LobbyChatUp);
			m_LobbyInputManager.RemoveActionListener("VONChannel", EActionTrigger.DOWN, LobbyFactionDown);
			m_LobbyInputManager.RemoveActionListener("VONChannel", EActionTrigger.UP, LobbyFactionUp);
			m_LobbyInputManager.RemoveActionListener("ChatToggle", EActionTrigger.DOWN, CancelGamepadVoice);
			m_LobbyInputManager.RemoveActionListener("VONMenu", EActionTrigger.DOWN, CancelGamepadVoice);
			m_LobbyInputManager.RemoveActionListener("VONLongRangeToggle", EActionTrigger.DOWN, CancelGamepadVoice);
			m_LobbyInputManager.RemoveActionListener("VONTransceiverCycle", EActionTrigger.DOWN, CancelGamepadVoice);
			m_LobbyInputManager.RemoveActionListener("GC_AdminVON", EActionTrigger.DOWN, LobbyAdminDown);
			m_LobbyInputManager.RemoveActionListener("GC_AdminVON", EActionTrigger.UP, LobbyAdminUp);
		}
		StopKilledFromTracking(false);
		GetGame().GetCallqueue().Remove(PublishKilledFromDeath);
		CancelKilledFromSend();
		foreach (GC_KilledFromDamageTracker deathTracker : m_aPendingKilledFromTrackers)
			deathTracker.Destroy();
		m_aPendingKilledFromTrackers.Clear();
		StopServerNetworkCameraStream();
		GetGame().GetCallqueue().Remove(AttachEditorManager);
		GetGame().GetCallqueue().Remove(ReconcileSpectatorPresentation);
		GetGame().GetCallqueue().Remove(GC_RestoreGameView);
		GetGame().GetCallqueue().Remove(OpenSlottingFromPause);
		GetGame().GetCallqueue().Remove(OpenBriefingFromPause);
		PauseMenuUI.m_OnPauseMenuOpened.Remove(OnPauseMenuOpened);
		PauseMenuUI.m_OnPauseMenuClosed.Remove(OnPauseMenuClosed);
		if (m_LobbyInputManager)
			m_LobbyInputManager.RemoveActionListener("GC_OpenLobby", EActionTrigger.DOWN, OpenSlottingFromPause);
		m_LobbyInputManager = null;
		RemovePauseAccessButtons();
		DestroySpectatorCamera();

		if (m_EditorManager)
		{
			m_EditorManager.GetOnOpened().Remove(OnEditorOpened);
			m_EditorManager.GetOnClosed().Remove(OnEditorClosed);
		}
		m_EditorManager = null;
		m_bSpectatorPresentationRequested = false;
		m_bPublishNetworkCamera = false;
	}

	//! The owning client controller is the local UI lifecycle boundary. As soon
	//! as it loads, apply the menu that corresponds to the replicated game state.
	override protected void OnInit(IEntity owner)
	{
		super.OnInit(owner);
		if (!GetGame().InPlayMode() || RplSession.Mode() == RplMode.Dedicated)
			return;

		GC_LobbyGameMode gameMode = GC_LobbyGameMode.GetGameMode();
		if (!gameMode)
		{
			PrintFormat("GC | Phase | controller initialized without GC Lobby game mode: player=%1", GetPlayerId(), level: LogLevel.ERROR);
			return;
		}

		PauseMenuUI.m_OnPauseMenuOpened.Insert(OnPauseMenuOpened);
		PauseMenuUI.m_OnPauseMenuClosed.Insert(OnPauseMenuClosed);
		m_LobbyInputManager = GetGame().GetInputManager();
		if (m_LobbyInputManager)
		{
			m_LobbyInputManager.AddActionListener("GC_OpenLobby", EActionTrigger.DOWN, OpenSlottingFromPause);
			m_LobbyInputManager.AddActionListener("VONDirect", EActionTrigger.DOWN, LobbyChatDown);
			m_LobbyInputManager.AddActionListener("VONDirect", EActionTrigger.UP, LobbyChatUp);
			m_LobbyInputManager.AddActionListener("VONChannel", EActionTrigger.DOWN, LobbyFactionDown);
			m_LobbyInputManager.AddActionListener("VONChannel", EActionTrigger.UP, LobbyFactionUp);
			m_LobbyInputManager.AddActionListener("ChatToggle", EActionTrigger.DOWN, CancelGamepadVoice);
			m_LobbyInputManager.AddActionListener("VONMenu", EActionTrigger.DOWN, CancelGamepadVoice);
			m_LobbyInputManager.AddActionListener("VONLongRangeToggle", EActionTrigger.DOWN, CancelGamepadVoice);
			m_LobbyInputManager.AddActionListener("VONTransceiverCycle", EActionTrigger.DOWN, CancelGamepadVoice);
			m_LobbyInputManager.AddActionListener("GC_AdminVON", EActionTrigger.DOWN, LobbyAdminDown);
			m_LobbyInputManager.AddActionListener("GC_AdminVON", EActionTrigger.UP, LobbyAdminUp);
		}
		if (GetGame().GetPlayerController() == this && GetControlledEntity())
			BindLobbyVoiceActivity(GetControlledEntity());
		ApplyLobbyRadio();
		gameMode.UpdateLocalPhasePresentation(this, "controller-init");
		StartKilledFromTracking(GetControlledEntity());
	}

	//! Apply on channel replication, possession, or native radio registration.
	void SetLobbyRadioChannels(int chatFrequency, int factionFrequency, bool deafened)
	{
		if (!Replication.IsServer())
			return;
		if (m_iLobbyChatFrequency == chatFrequency && m_iLobbyFactionFrequency == factionFrequency && m_bLobbyVoiceDeafened == deafened)
			return;
		m_iLobbyChatFrequency = chatFrequency;
		m_iLobbyFactionFrequency = factionFrequency;
		m_bLobbyVoiceDeafened = deafened;
		Replication.BumpMe();
		ApplyLobbyRadio();
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsLobbyVoiceSlotAvailable(int slot, bool spectator)
	{
		if (slot == GC_LobbyRadio.ADMIN)
			return spectator && GC_AdminSession.HasAccess(this);
		if (!spectator || m_bLobbyVoiceDeafened)
			return false;
		if (slot == GC_LobbyRadio.CHAT)
			return m_iLobbyChatFrequency != GC_LobbyRadio.INACTIVE_FREQUENCY;
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (slot != GC_LobbyRadio.FACTION || !manager || m_iLobbyFactionFrequency == GC_LobbyRadio.INACTIVE_FREQUENCY)
			return false;
		SCR_EGameModeState phase = manager.GetLobbyPhase();
		return phase != SCR_EGameModeState.PREGAME && phase != SCR_EGameModeState.GAME;
	}

	//------------------------------------------------------------------------------------------------
	bool CanUseLobbyFactionVoice()
	{
		return CanUseLobbyTalkSlot(GC_LobbyRadio.FACTION);
	}

	//------------------------------------------------------------------------------------------------
	bool CanUseLobbyTalkSlot(int slot)
	{
		if (slot != GC_LobbyRadio.FACTION && slot != GC_LobbyRadio.CHAT)
			return false;
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		IEntity body = GetControlledEntity();
		if (!manager || !body || !IsLobbyVoiceSlotAvailable(slot, body.FindComponent(GC_LobbySpectatorBodyComponent) != null))
			return false;
		if ((slot == GC_LobbyRadio.FACTION && !manager.GetPlayerFaction(GetPlayerId())) || !manager.CanTransmitLobbyVoice(GetPlayerId(), slot))
			return false;
		BaseRadioComponent radio = GC_LobbyRadio.FindRadio(body);
		return radio && radio.IsPowered();
	}

	//------------------------------------------------------------------------------------------------
	//! Native VON registers one entry per transceiver. The first successful
	//! spectator binding already tuned every receiver on this radio.
	void OnLobbyRadioRegistered(BaseRadioComponent radio)
	{
		if (radio != m_SpectatorRadio)
			ApplyLobbyRadio();
	}

	//------------------------------------------------------------------------------------------------
	void ApplyLobbyRadio()
	{
		if (!GC_LobbyGameMode.GetGameMode())
			return;
		GetGame().GetCallqueue().Remove(ReconcileSpectatorRadio);
		IEntity body = GetControlledEntity();
		bool spectator = body && body.FindComponent(GC_LobbySpectatorBodyComponent);
		SCR_InventoryStorageManagerComponent inventory;
		if (spectator && (Replication.IsServer() || GetGame().GetPlayerController() == this))
			inventory = SCR_InventoryStorageManagerComponent.Cast(body.FindComponent(SCR_InventoryStorageManagerComponent));
		BindSpectatorInventory(inventory);
		ApplyLobbyRadioSettings(body, spectator);
	}

	//------------------------------------------------------------------------------------------------
	//! Possession and inventory replication may arrive in either order.
	protected void BindSpectatorInventory(SCR_InventoryStorageManagerComponent inventory)
	{
		if (inventory && m_SpectatorInventory == inventory)
			return;

		GetGame().GetCallqueue().Remove(ReconcileSpectatorRadio);
		BindSpectatorRadio(null);
		if (m_SpectatorInventory)
		{
			m_SpectatorInventory.m_OnItemAddedInvoker.Remove(OnSpectatorRadioAdded);
			m_SpectatorInventory.m_OnItemRemovedInvoker.Remove(OnSpectatorRadioRemoved);
		}
		m_SpectatorInventory = inventory;
		if (inventory)
		{
			inventory.m_OnItemAddedInvoker.Insert(OnSpectatorRadioAdded);
			inventory.m_OnItemRemovedInvoker.Insert(OnSpectatorRadioRemoved);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSpectatorRadioAdded(IEntity item, BaseInventoryStorageComponent storage)
	{
		if (!item || !item.GetPrefabData() || item.GetPrefabData().GetPrefabName() != GC_LobbyRadio.PREFAB)
			return;
		if (!m_SpectatorRadio || m_SpectatorRadio.GetOwner() != item)
			QueueSpectatorRadioUpdate();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSpectatorRadioRemoved(IEntity item, BaseInventoryStorageComponent storage)
	{
		if (!m_SpectatorRadio || m_SpectatorRadio.GetOwner() != item)
			return;
		BindSpectatorRadio(null);
		QueueSpectatorRadioUpdate();
	}

	//------------------------------------------------------------------------------------------------
	//! Native invokers cannot be re-entered by a setter. Coalesce changes until
	//! the current inventory or radio notification has finished dispatching.
	protected void QueueSpectatorRadioUpdate()
	{
		GetGame().GetCallqueue().Remove(ReconcileSpectatorRadio);
		GetGame().GetCallqueue().Call(ReconcileSpectatorRadio);
	}

	//------------------------------------------------------------------------------------------------
	protected void ReconcileSpectatorRadio()
	{
		if (!GC_LobbyGameMode.GetGameMode() || !m_SpectatorInventory || m_SpectatorInventory.GetOwner() != GetControlledEntity()
			|| (!Replication.IsServer() && GetGame().GetPlayerController() != this))
			return;

		// A tuning change needs no inventory search or capture restart.
		if (m_SpectatorRadio)
			TuneLobbyRadio(m_SpectatorRadio, true);
		else
			ApplyLobbyRadio();
	}

	//------------------------------------------------------------------------------------------------
	protected void BindSpectatorRadio(BaseRadioComponent radio)
	{
		if (m_SpectatorRadio == radio)
			return;
		if (m_SpectatorRadio)
		{
			m_SpectatorRadio.m_OnPowerChanged.Remove(OnSpectatorPowerChanged);
			m_SpectatorRadio.m_OnTansceiverFrequencyChangedInvoker.Remove(OnSpectatorFrequencyChanged);
		}
		m_SpectatorRadio = radio;
		if (radio)
		{
			radio.m_OnPowerChanged.Insert(OnSpectatorPowerChanged);
			radio.m_OnTansceiverFrequencyChangedInvoker.Insert(OnSpectatorFrequencyChanged);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSpectatorPowerChanged(bool powered)
	{
		if (!powered && !m_bTuningLobbyRadio)
			QueueSpectatorRadioUpdate();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSpectatorFrequencyChanged(BaseTransceiver receiver, int oldFrequency, int newFrequency)
	{
		if (!m_bTuningLobbyRadio && receiver && receiver.GetRadio() == m_SpectatorRadio)
			QueueSpectatorRadioUpdate();
	}

	//------------------------------------------------------------------------------------------------
	protected void TuneLobbyRadio(BaseRadioComponent radio, bool spectator)
	{
		m_bTuningLobbyRadio = true;
		if (!radio.IsPowered())
			radio.SetPower(true);

		bool muted = !spectator || m_bLobbyVoiceDeafened;
		TuneLobbyReceiver(radio.GetTransceiver(GC_LobbyRadio.ADMIN), GC_LobbyRadio.ADMIN_FREQUENCY, false);
		TuneLobbyReceiver(radio.GetTransceiver(GC_LobbyRadio.CHAT), m_iLobbyChatFrequency, muted);
		TuneLobbyReceiver(radio.GetTransceiver(GC_LobbyRadio.FACTION), m_iLobbyFactionFrequency, muted);
		m_bTuningLobbyRadio = false;
	}

	//------------------------------------------------------------------------------------------------
	protected void TuneLobbyReceiver(BaseTransceiver receiver, int frequency, bool muted)
	{
		if (receiver.GetFrequency() != frequency)
			receiver.SetFrequency(frequency);
		muted = muted || frequency == GC_LobbyRadio.INACTIVE_FREQUENCY;
		if (receiver.IsMuted() != muted)
			receiver.SetMuteState(muted);
	}

	//------------------------------------------------------------------------------------------------
	protected void ApplyLobbyRadioSettings(IEntity body, bool spectator)
	{
		if (GetGame().GetPlayerController() == this)
		{
			SCR_VONController nativeVoice = SCR_VONController.Cast(FindComponent(SCR_VONController));
			if (nativeVoice)
			{
				if (spectator && !m_bLobbyDisabledNativeVoice)
					m_bLobbyDisabledNativeVoice = nativeVoice.SetVONDisabled(true);
				else if (!spectator && m_bLobbyDisabledNativeVoice)
				{
					nativeVoice.SetVONDisabled(false);
					m_bLobbyDisabledNativeVoice = false;
				}
			}
		}
		BaseRadioComponent radio = m_SpectatorRadio;
		if (!radio)
			radio = GC_LobbyRadio.FindRadio(body);
		// Channel changes retune the same authorized slot. Only cancel a hold if it loses its route.
		bool held = m_bLobbyVoiceHeld && GetGame().GetPlayerController() == this;
		if (held && (!radio || !IsLobbyVoiceSlotAvailable(m_iLobbyVoiceSlot, spectator)))
			StopLobbyVoice();
		if (!radio)
		{
			m_OnLobbyRadioChanged.Invoke();
			return;
		}
		if (m_SpectatorInventory)
			BindSpectatorRadio(radio);
		TuneLobbyRadio(radio, spectator);
		m_OnLobbyRadioChanged.Invoke();
	}

	//! Native capture/receive callbacks describe locally observed speech only.
	protected void BindLobbyVoiceActivity(IEntity body)
	{
		GC_LobbyPlayerController.Cast(this).GC_ClearLanguageMix();
		ResetLobbyVoiceGain();
		if (m_LobbyObservedVoice)
		{
			m_LobbyObservedVoice.m_OnReceivedVON.Remove(OnLobbyVoiceReceived);
			m_LobbyObservedVoice.m_OnCaptureVON.Remove(OnLobbyVoiceCaptured);
		}
		m_LobbyObservedVoice = null;
		if (body)
			m_LobbyObservedVoice = SCR_VoNComponent.Cast(body.FindComponent(SCR_VoNComponent));
		if (m_LobbyObservedVoice)
		{
			m_LobbyObservedVoice.m_OnReceivedVON.Insert(OnLobbyVoiceReceived);
			m_LobbyObservedVoice.m_OnCaptureVON.Insert(OnLobbyVoiceCaptured);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Only an approved, successfully opened Slider channel counts as local PTT.
	int ActiveLobbyVoiceSlot()
	{
		if (m_LobbyCapture && m_bLobbyVoiceHeld)
			return m_iLobbyVoiceSlot;
		return -1;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnLobbyVoiceCaptured(BaseTransceiver transmitter)
	{
		// Spectator PTT has explicit start and stop edges, even during pauses.
		if (m_LobbyCapture || GRAY_SpectatorVoice.Active(GetControlledEntity()) || IsLobbyAdminTransceiver(transmitter))
			return;
		m_OnVoiceActivity.Invoke(GetPlayerId(), -1, true);
	}

	protected void OnLobbyVoiceReceived(int playerId, BaseTransceiver receiver, int frequency, float quality)
	{
		if (receiver && receiver.IsMuted())
			return;
		// Use the receiving dial. The reported frequency can differ from its tuning.
		int slot = -1;
		if (IsLobbyTransceiver(receiver, GC_LobbyRadio.CHAT))
			slot = GC_LobbyRadio.CHAT;
		else if (IsLobbyTransceiver(receiver, GC_LobbyRadio.FACTION))
			slot = GC_LobbyRadio.FACTION;
		else if (IsLobbyAdminTransceiver(receiver) && SCR_Global.IsAdmin(playerId))
			slot = GC_LobbyRadio.ADMIN;
		if (GRAY_SpectatorVoice.Active(GetControlledEntity()))
		{
			// Nearby speech and monitored field radios are not room activity.
			if (!receiver || !m_SpectatorRadio || receiver.GetRadio() != m_SpectatorRadio)
				return;
			UpdateLobbyVoiceGain(playerId, slot);
		}
		else if (!IsLobbyAdminTransceiver(receiver))
			GC_LobbyPlayerController.Cast(this).GC_ReceiveLanguage(playerId);
		m_OnVoiceActivity.Invoke(playerId, slot, true);
	}

	//------------------------------------------------------------------------------------------------
	void ResetLobbyVoiceGain()
	{
		if (m_VoiceMixManager)
			m_VoiceMixManager.m_OnPriorityVoiceChanged.Remove(RefreshLobbyVoiceMix);
		m_VoiceMixManager = null;
		GetGame().GetCallqueue().Remove(ExpireLobbyVoices);
		m_mReceivedVoices.Clear();
	}

	//------------------------------------------------------------------------------------------------
	bool IsLobbyVoiceLowered(int speaker)
	{
		GC_ReceivedLobbyVoice voice = m_mReceivedVoices.Get(speaker);
		return voice && voice.m_bLowered;
	}

	//------------------------------------------------------------------------------------------------
	protected void RefreshLobbyVoiceMix()
	{
		if (!m_VoiceMixManager || !m_VoiceMixManager.AllowsPriorityVoice() || GetGame().GetPlayerController() != this
			|| !GetControlledEntity() || !GetControlledEntity().FindComponent(GC_LobbySpectatorBodyComponent))
		{
			ResetLobbyVoiceGain();
			return;
		}

		foreach (int playerId, GC_ReceivedLobbyVoice voice : m_mReceivedVoices)
			voice.m_bLowered = m_VoiceMixManager.ShouldLowerLobbyVoice(playerId, GetPlayerId(), voice.m_iSlot);
	}

	//------------------------------------------------------------------------------------------------
	protected void ExpireLobbyVoices()
	{
		float now = GetGame().GetWorld().GetWorldTime();
		for (int i = m_mReceivedVoices.Count() - 1; i >= 0; i--)
		{
			GC_ReceivedLobbyVoice voice = m_mReceivedVoices.GetElement(i);
			if (voice.m_fExpiry > now)
				continue;
			m_mReceivedVoices.Remove(m_mReceivedVoices.GetKey(i));
		}
		if (m_mReceivedVoices.IsEmpty())
			ResetLobbyVoiceGain();
		else
			RefreshLobbyVoiceMix();
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateLobbyVoiceGain(int playerId, int slot)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager || GetGame().GetPlayerController() != this)
			return;

		if (!manager.AllowsPriorityVoice())
			return;

		if (m_VoiceMixManager != manager)
		{
			ResetLobbyVoiceGain();
			m_VoiceMixManager = manager;
			manager.m_OnPriorityVoiceChanged.Insert(RefreshLobbyVoiceMix);
			GetGame().GetCallqueue().CallLater(ExpireLobbyVoices, 100, true);
		}

		GC_ReceivedLobbyVoice voice = m_mReceivedVoices.Get(playerId);
		float expiry = GetGame().GetWorld().GetWorldTime() + 500;
		if (voice && voice.m_iSlot == slot)
		{
			voice.m_fExpiry = expiry;
			return;
		}

		if (!voice)
		{
			voice = new GC_ReceivedLobbyVoice();
			m_mReceivedVoices.Set(playerId, voice);
		}
		voice.m_iSlot = slot;
		voice.m_fExpiry = expiry;
		RefreshLobbyVoiceMix();
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsLobbyAdminTransceiver(BaseTransceiver transceiver)
	{
		return IsLobbyTransceiver(transceiver, GC_LobbyRadio.ADMIN);
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsLobbyTransceiver(BaseTransceiver transceiver, int slot)
	{
		if (!transceiver)
			return false;
		BaseRadioComponent radio = transceiver.GetRadio();
		if (!radio || radio.TransceiversCount() <= slot || radio.GetTransceiver(slot) != transceiver)
			return false;
		return radio == m_SpectatorRadio;
	}

	protected void LobbyChatDown() { BeginLobbyVoice(GC_LobbyRadio.CHAT); }
	protected void LobbyFactionDown()
	{
		// Reforger binds held radio PTT to the controller and leaves held direct speech unbound.
		if (m_LobbyInputManager && m_LobbyInputManager.GetLastUsedInputDevice() == EInputDeviceType.GAMEPAD)
		{
			MenuBase menu = GetGame().GetMenuManager().GetTopMenu();
			if (!CanHoldGamepadVoice(menu) || !GC_LobbyManager.GetManager())
				return;

			Widget root = menu.GetRootWidget();
			Widget chat = root.FindAnyWidget("ChatPanel");
			if (chat)
			{
				SCR_ChatPanel panel = SCR_ChatPanel.Cast(chat.FindHandler(SCR_ChatPanel));
				if (panel && panel.IsOpen())
					return;
			}
			int slot = GC_LobbyRadio.CHAT;
			GC_LobbyPhaseMenu phase = GC_LobbyPhaseMenu.Cast(menu);
			if (phase)
				slot = phase.GetLobbyTalkSlot();
			if (CanUseLobbyTalkSlot(slot))
				BeginLobbyVoice(slot, menu);
			return;
		}
		if (CanUseLobbyFactionVoice() && !GetGame().GetMenuManager().FindMenuByPreset(ChimeraMenuPreset.GC_Lobby_PreviewMenu))
			BeginLobbyVoice(GC_LobbyRadio.FACTION);
	}

	//------------------------------------------------------------------------------------------------
	protected bool CanHoldGamepadVoice(MenuBase menu)
	{
		if (!menu || !menu.IsFocused() || GetGame().GetMenuManager().GetTopMenu() != menu || GetGame().GetPlayerController() != this
			|| (!GC_LobbyPhaseMenu.Cast(menu) && !GC_Lobby_SpectatorMenu.Cast(menu))
			|| GetGame().GetMenuManager().IsAnyDialogOpen() || GetGame().GetWorkspace().GetModal())
			return false;
		// A chord can finish before the native 200 ms hold threshold, including when closing chat.
		if (m_iGamepadVoiceCombo && System.GetTickCount(m_iGamepadVoiceCombo) < 250)
			return false;
		return m_LobbyInputManager && m_LobbyInputManager.GetLastUsedInputDevice() == EInputDeviceType.GAMEPAD
			&& m_LobbyInputManager.GetActionTriggered("VONChannel") && !m_LobbyInputManager.GetActionTriggered("ChatToggle");
	}

	//------------------------------------------------------------------------------------------------
	protected void CancelGamepadVoice()
	{
		if (m_LobbyInputManager && m_LobbyInputManager.GetLastUsedInputDevice() == EInputDeviceType.GAMEPAD
			&& GetGame().GetPlayerController() == this && GC_LobbyManager.GetManager())
			m_iGamepadVoiceCombo = System.GetTickCount();
		if (m_bGamepadVoice)
			StopLobbyVoice();
	}

	protected void LobbyAdminDown() { BeginLobbyVoice(GC_LobbyRadio.ADMIN); }
	protected void LobbyChatUp() { ReleaseLobbyVoice(GC_LobbyRadio.CHAT); }
	protected void LobbyFactionUp()
	{
		if (m_bGamepadVoice)
			StopLobbyVoice();
		else
			ReleaseLobbyVoice(GC_LobbyRadio.FACTION);
	}
	protected void LobbyAdminUp() { ReleaseLobbyVoice(GC_LobbyRadio.ADMIN); }

	protected void BeginLobbyVoice(int slot, MenuBase gamepadMenu = null)
	{
		IEntity body = GetControlledEntity();
		if (!GC_LobbyGameMode.GetGameMode() || GetGame().GetPlayerController() != this || !body)
			return;
		if (!body.FindComponent(GC_LobbySpectatorBodyComponent))
			return;
		// Ignore a shared gameplay binding before it can release another held PTT.
		if (slot == GC_LobbyRadio.ADMIN)
		{
			BaseRadioComponent radio = GC_LobbyRadio.FindRadio(body);
			if (!radio || !radio.IsPowered() || !GC_AdminSession.HasAccess(this))
				return;
		}
		// A second PTT key must not retune a held admin announcement.
		if (m_bLobbyVoiceHeld && m_iLobbyVoiceSlot == GC_LobbyRadio.ADMIN)
			return;
		StopLobbyVoice();
		m_iLobbyVoiceSlot = slot;
		m_bLobbyVoiceHeld = true;
		m_bGamepadVoice = gamepadMenu != null;
		m_GamepadVoiceMenu = gamepadMenu;
		Rpc(RpcAsk_LobbyVoice, slot, m_iLobbyVoiceRequest);
	}

	protected void ReleaseLobbyVoice(int slot)
	{
		if (m_iLobbyVoiceSlot == slot)
			StopLobbyVoice();
	}

	protected void StopLobbyVoice(bool releaseNativeVoice = false)
	{
		int endingSlot = m_iLobbyVoiceSlot;
		if (m_bLobbyVoiceHeld && GetGame().GetPlayerController() == this)
			Rpc(RpcAsk_ReleaseLobbyVoice);
		m_iLobbyVoiceRequest++;
		m_bLobbyVoiceHeld = false;
		m_bGamepadVoice = false;
		m_GamepadVoiceMenu = null;
		m_iLobbyVoiceSlot = -1;
		GetGame().GetCallqueue().Remove(CheckLobbyVoiceHold);
		if (m_LobbyCapture)
		{
			m_LobbyCapture.GRAY_EndSpectatorTransmission();
			m_LobbyCapture = null;
			m_OnVoiceActivity.Invoke(GetPlayerId(), endingSlot, false);
		}
		IEntity body = GetControlledEntity();
		if (m_bLobbyDisabledNativeVoice && (releaseNativeVoice || !GC_LobbyGameMode.GetGameMode() || !body || !body.FindComponent(GC_LobbySpectatorBodyComponent)))
		{
			SCR_VONController nativeVoice = SCR_VONController.Cast(FindComponent(SCR_VONController));
			if (nativeVoice)
				nativeVoice.SetVONDisabled(false);
			m_bLobbyDisabledNativeVoice = false;
		}
	}

	protected string LobbyVoiceDecision(int slot)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!Replication.IsServer() || !GC_LobbyGameMode.GetGameMode() || !manager)
			return "rejected-inactive-mode";
		PlayerManager players = GetGame().GetPlayerManager();
		int id = GetPlayerId();
		if (id <= 0 || !players.IsPlayerConnected(id) || players.GetPlayerController(id) != this)
			return "rejected-disconnected";
		if (slot == GC_LobbyRadio.ADMIN && !GC_AdminSession.HasAccess(this))
			return "rejected-not-logged-in";
		IEntity body = GetControlledEntity();
		if (!body || !body.FindComponent(GC_LobbySpectatorBodyComponent))
			return "rejected-not-spectator";
		if (!GC_LobbyRadio.FindRadio(body))
			return "rejected-no-radio";
		if (!IsLobbyVoiceSlotAvailable(slot, true) || !manager.CanTransmitLobbyVoice(id, slot))
			return "rejected-voice-blocked";
		return "authorized";
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_LobbyVoice(int slot, int request)
	{
		string outcome = LobbyVoiceDecision(slot);
		bool allowed = outcome == "authorized";
		if (slot == GC_LobbyRadio.ADMIN)
			GC_AdminActionLogger.Log(GetPlayerId(), "voice-broadcast", "all-players", outcome);
		if (allowed)
			m_iServerLobbyVoiceSlot = slot;
		Rpc(RpcDo_LobbyVoice, slot, request, allowed);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_LobbyVoice(int slot, int request, bool allowed)
	{
		if (!GC_LobbyGameMode.GetGameMode() || GetGame().GetPlayerController() != this)
			return;

		if (!m_bLobbyVoiceHeld || request != m_iLobbyVoiceRequest || slot != m_iLobbyVoiceSlot)
			return;
		if (!allowed || (m_bGamepadVoice && !CanHoldGamepadVoice(m_GamepadVoiceMenu)))
		{
			StopLobbyVoice();
			return;
		}
		SCR_VONController control = SCR_VONController.Cast(FindComponent(SCR_VONController));
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!control || !manager || !manager.CanTransmitLobbyVoice(GetPlayerId(), slot) || !IsLobbyVoiceSlotAvailable(slot, true)
			|| !control.GC_BeginLobbyTransmission(slot, m_bLobbyDisabledNativeVoice))
		{
			StopLobbyVoice();
			return;
		}
		m_LobbyCapture = control;
		m_OnVoiceActivity.Invoke(GetPlayerId(), slot, true);
		GetGame().GetCallqueue().CallLater(CheckLobbyVoiceHold, 50, true);
	}

	protected void CheckLobbyVoiceHold()
	{
		string action = "GC_AdminVON";
		if (m_bGamepadVoice)
		{
			if (!CanHoldGamepadVoice(m_GamepadVoiceMenu))
			{
				StopLobbyVoice();
				return;
			}
			action = "VONChannel";
		}
		else if (m_iLobbyVoiceSlot == GC_LobbyRadio.CHAT)
			action = "VONDirect";
		else if (m_iLobbyVoiceSlot == GC_LobbyRadio.FACTION)
			action = "VONChannel";
		if (!GC_LobbyGameMode.GetGameMode() || !m_LobbyInputManager || m_LobbyInputManager.GetActionValue(action) <= 0 || (m_iLobbyVoiceSlot == GC_LobbyRadio.ADMIN && !GC_AdminSession.HasAccess(this)))
			StopLobbyVoice();
		else
		{
			GC_LobbyManager manager = GC_LobbyManager.GetManager();
			if (!manager || !manager.CanTransmitLobbyVoice(GetPlayerId(), m_iLobbyVoiceSlot) || !m_LobbyCapture
				|| !m_LobbyCapture.GC_HoldingLobbyTransmission(m_iLobbyVoiceSlot))
				StopLobbyVoice();
		}
	}

	//------------------------------------------------------------------------------------------------
	int GetServerLobbyVoiceSlot()
	{
		return m_iServerLobbyVoiceSlot;
	}

	//------------------------------------------------------------------------------------------------
	bool HasAuthorizedLobbyCapture()
	{
		IEntity body = GetControlledEntity();
		if (!Replication.IsServer() || !GC_LobbyManager.GetManager() || m_iServerLobbyVoiceSlot < 0 || !body)
			return false;
		// Normal character/gameplay VON never participates in lobby moderation.
		if (!body.FindComponent(GC_LobbySpectatorBodyComponent))
			return false;
		if (m_iServerLobbyVoiceSlot == GC_LobbyRadio.ADMIN)
			return GC_AdminSession.HasAccess(this) && GC_LobbyRadio.FindRadio(body) != null;
		return !m_bLobbyVoiceDeafened;
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_ReleaseLobbyVoice()
	{
		m_iServerLobbyVoiceSlot = -1;
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager)
			manager.ReleaseLobbyVoiceTransmission(GetPlayerId());
	}

	//------------------------------------------------------------------------------------------------
	void RequestStartSlotLottery(string factionKey, RplId groupId, int slotId, int durationSeconds)
	{
		if (GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this)
			Rpc(RpcAsk_StartSlotLottery, factionKey, groupId, slotId, durationSeconds);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_StartSlotLottery(string factionKey, RplId groupId, int slotId, int durationSeconds)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager)
			Rpc(RpcDo_SlotLotteryResult, manager.StartSlotLottery(GetPlayerId(), factionKey, groupId, slotId, durationSeconds));
		else
			GC_AdminActionLogger.Log(GetPlayerId(), "lottery-start", "", "rejected-inactive-mode");
	}

	//------------------------------------------------------------------------------------------------
	void RequestEnterSlotLottery(int lotteryId = 0, bool enter = true)
	{
		if (GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this)
			Rpc(RpcAsk_EnterSlotLottery, lotteryId, enter);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_EnterSlotLottery(int lotteryId, bool enter)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager)
			Rpc(RpcDo_SlotLotteryResult, manager.EnterSlotLottery(GetPlayerId(), lotteryId, enter));
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_SlotLotteryResult(string result)
	{
		if (GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this && result != "started")
			SCR_ChatPanelManager.GetInstance().GC_ShowLotteryMessage(result);
	}

	//------------------------------------------------------------------------------------------------
	void RequestSlotReservation(string action, int slotId, UUID expectedClaim, string identity, string playerName, string input, int requestId)
	{
		if (GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this)
			Rpc(RpcAsk_SlotReservation, action, slotId, expectedClaim, identity, playerName, input, requestId);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_SlotReservation(string action, int slotId, string expectedClaim, string identity, string playerName, string input, int requestId)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager && (action == "event-load" || action == "event-unload"))
		{
			manager.GC_AdminEvent(this, action == "event-unload", input, requestId);
			return;
		}
		string output;
		string outcome = "GC Lobby is no longer active.";
		if (manager)
			outcome = manager.ExecuteSlotReservation(GetPlayerId(), action, slotId, expectedClaim, identity, playerName, input, output);
		else
			GC_AdminActionLogger.Log(GetPlayerId(), "slot-reservation", action, "rejected-inactive-mode");
		string currentClaim;
		if (manager)
		{
			GC_Slot slot = manager.GetSlot(slotId);
			if (slot)
				currentClaim = slot.GetUUID();
		}
		Rpc(RpcDo_SlotReservation, requestId, outcome, output, currentClaim);
	}

	//------------------------------------------------------------------------------------------------
	void GC_EventResult(int requestId, string result)
	{
		if (Replication.IsServer() && GC_LobbyManager.GetManager() && GetGame().GetPlayerManager().GetPlayerController(GetPlayerId()) == this)
			Rpc(RpcDo_SlotReservation, requestId, result, "", "");
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_SlotReservation(int requestId, string outcome, string output, string currentClaim)
	{
		if (GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this)
			m_OnSlotReservationResult.Invoke(requestId, outcome, output, currentClaim);
	}

	//------------------------------------------------------------------------------------------------
	void RequestAdminCommander(string key, int slotId, UUID claim, int playerId, UUID identity)
	{
		if (!GC_LobbyManager.GetManager() || GetGame().GetPlayerController() != this)
			return;

		m_iAdminActionRequestId++;
		Rpc(RpcAsk_AdminCommander, key, slotId, claim, playerId, identity, m_iAdminActionRequestId);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AdminCommander(string key, int slotId, string claim, int playerId, string identity, int requestId)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager)
			Rpc(RpcDo_AdminActionResult, manager.ExecuteAdminCommander(GetPlayerId(), key, slotId, claim, playerId, identity), requestId);
		else
			GC_AdminActionLogger.Log(GetPlayerId(), "make-co", string.Format("faction=%1 slot=%2 player=%3", key, slotId, playerId), "rejected-inactive-mode");
	}

	//------------------------------------------------------------------------------------------------
	void RequestAdminAssignSlot(int playerId, UUID expectedIdentity, int slotId, UUID expectedClaim)
	{
		if (GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this)
		{
			m_iAdminActionRequestId++;
			Rpc(RpcAsk_AdminAssignSlot, playerId, expectedIdentity, slotId, expectedClaim, m_iAdminActionRequestId);
		}
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AdminAssignSlot(int playerId, string expectedIdentity, int slotId, string expectedClaim, int requestId)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager)
			Rpc(RpcDo_AdminActionResult, manager.ExecuteAdminAssignSlot(GetPlayerId(), playerId, expectedIdentity, slotId, expectedClaim), requestId);
		else
			GC_AdminActionLogger.Log(GetPlayerId(), "slot-assign", slotId.ToString(), "rejected-inactive-mode");
	}

	//------------------------------------------------------------------------------------------------
	void RequestAdminRemoveFactionLock(int playerId, UUID expectedIdentity)
	{
		if (GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this)
		{
			m_iAdminActionRequestId++;
			Rpc(RpcAsk_AdminRemoveFactionLock, playerId, expectedIdentity, m_iAdminActionRequestId);
		}
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AdminRemoveFactionLock(int playerId, string expectedIdentity, int requestId)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager)
			Rpc(RpcDo_AdminActionResult, manager.ExecuteAdminRemoveFactionLock(GetPlayerId(), playerId, expectedIdentity), requestId);
		else
			GC_AdminActionLogger.Log(GetPlayerId(), "faction-unlock", playerId.ToString(), "rejected-inactive-mode");
	}

	//------------------------------------------------------------------------------------------------
	void RequestAdminFactionRules(int expectedRevision, int lockOverride, bool enforceBalance, int requestId = -1)
	{
		if (GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this)
		{
			if (requestId < 0)
				requestId = ReserveAdminPlayerToolRequest();
			Rpc(RpcAsk_AdminFactionRules, expectedRevision, lockOverride, enforceBalance, requestId);
		}
	}

	//------------------------------------------------------------------------------------------------
	void RequestAdminFreeze(int expectedRevision, string action, int seconds, array<int> selectedPlayers = null, array<string> selectedIdentities = null)
	{
		if (GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this)
		{
			m_iAdminActionRequestId++;
			Rpc(RpcAsk_AdminFreeze, expectedRevision, action, seconds, m_iAdminActionRequestId, selectedPlayers, selectedIdentities, selectedPlayers != null);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Authority chooses the destination; native teleport must run on the owner
	//! of the controlled character. Client requests cannot choose corrections.
	void ApplyFreezeBoundary(vector position)
	{
		GC_LobbyFreezeComponent freeze = GC_LobbyFreezeComponent.GetInstance();
		IEntity character = GetControlledEntity();
		if (!Replication.IsServer() || !freeze || !freeze.AffectsPlayer(GetPlayerId()) || !character)
			return;
		RplId characterId = Replication.FindItemId(character);
		if (characterId == RplId.Invalid())
			return;
		Rpc(RpcDo_FreezeBoundary, characterId, position, freeze.GetRevision());
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_FreezeBoundary(RplId characterId, vector position, int freezeRevision)
	{
		GC_LobbyFreezeComponent freeze = GC_LobbyFreezeComponent.GetInstance();
		IEntity character = GetControlledEntity();
		if (GetGame().GetPlayerController() != this || !freeze || !freeze.AffectsPlayer(GetPlayerId()) || !character || Replication.FindItemId(character) != characterId)
			return;
		if (freeze.GetRevision() != freezeRevision)
			return;
		SCR_Global.TeleportPlayer(GetPlayerId(), position);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AdminFreeze(int expectedRevision, string action, int seconds, int requestId, array<int> selectedPlayers, array<string> selectedIdentities, bool selectedOnly)
	{
		if (!selectedOnly)
		{
			selectedPlayers = null;
			selectedIdentities = null;
		}
		GC_LobbyFreezeComponent freeze = GC_LobbyFreezeComponent.GetInstance();
		if (freeze)
			SendAdminActionResult(freeze.ExecuteAdminAction(GetPlayerId(), expectedRevision, action, seconds, selectedPlayers, selectedIdentities), requestId);
		else
			GC_AdminActionLogger.Log(GetPlayerId(), "mission-freeze", action, "rejected-inactive-mode");
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AdminFactionRules(int expectedRevision, int lockOverride, bool enforceBalance, int requestId)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		string outcome = "rejected-inactive-mode";
		if (manager)
			outcome = manager.ExecuteAdminFactionRules(GetPlayerId(), expectedRevision, lockOverride, enforceBalance);
		else
			GC_AdminActionLogger.Log(GetPlayerId(), "faction-rules", "", "rejected-inactive-mode");
		// A permission rejection must also resolve the requesting UI's pending state.
		Rpc(RpcDo_AdminFactionRulesResult, requestId, outcome);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_AdminFactionRulesResult(int requestId, string outcome)
	{
		if (!GC_LobbyManager.GetManager() || GetGame().GetPlayerController() != this)
			return;
		m_OnAdminFactionRulesResult.Invoke(requestId, outcome);
		m_OnAdminActionResult.Invoke(outcome);
	}

	//------------------------------------------------------------------------------------------------
	void RequestAdminSessionReport(string search)
	{
		if (GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this)
			Rpc(RpcAsk_AdminSessionReport, search);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AdminSessionReport(string search)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager)
			return;
		string report = manager.GetAdminSessionReport(GetPlayerId(), search);
		if (SCR_Global.IsAdmin(GetPlayerId()))
			Rpc(RpcDo_AdminSessionReport, report);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_AdminSessionReport(string report)
	{
		if (GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this && SCR_Global.IsAdmin(GetPlayerId()))
			m_OnAdminReport.Invoke(report);
	}

	//------------------------------------------------------------------------------------------------
	//! Attribute edits have no lobby-menu request ID. Report to their owner directly.
	void SendEditorPlayableResult(string outcome)
	{
		if (Replication.IsServer() && GC_LobbyManager.GetManager())
			Rpc(RpcDo_EditorPlayableResult, outcome);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_EditorPlayableResult(string outcome)
	{
		if (!GC_LobbyManager.GetManager() || GetGame().GetPlayerController() != this)
			return;
		ShowLocalSlotActionResult("Playable slots", outcome);
	}

	//------------------------------------------------------------------------------------------------
	protected void ShowLocalSlotActionResult(string title, string outcome)
	{
		GC_EAdminMessageAudience audience = GC_EAdminMessageAudience.ADMINS;
		if (outcome == "rejected-not-logged-in")
			audience = GC_EAdminMessageAudience.SELECTED_PLAYERS;
		ShowLocalFrameworkMessage(title, GC_AdminActionResultText.Get(outcome), outcome != "applied", audience);
	}

	//------------------------------------------------------------------------------------------------
	bool CanUseAdminFollowCamera()
	{
		return GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this && m_SpectatorCamera && GetLobbyPlayerState() == GC_ELobbyPlayerState.SPECTATOR;
	}

	//------------------------------------------------------------------------------------------------
	void RequestAdminFollowPlayer(int targetId, UUID expectedIdentity)
	{
		if (GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this)
		{
			m_iAdminActionRequestId++;
			Rpc(RpcAsk_AdminFollowPlayer, targetId, expectedIdentity, m_iAdminActionRequestId);
		}
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AdminFollowPlayer(int targetId, UUID expectedIdentity, int requestId)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager)
		{
			GC_AdminActionLogger.Log(GetPlayerId(), "spectator-follow", targetId.ToString(), "rejected-inactive-mode");
			return;
		}
		RplId entityId;
		string outcome = manager.ValidateAdminFollowPlayer(GetPlayerId(), targetId, expectedIdentity, entityId);
		if (outcome != "authorized")
		{
			SendAdminActionResult(outcome, requestId);
			return;
		}
		m_iAdminFollowPendingRequest = requestId;
		m_iAdminFollowPendingTarget = targetId;
		m_sAdminFollowPendingIdentity = expectedIdentity;
		m_iAdminFollowIssuedAt = System.GetTickCount();
		m_bAdminFollowPending = true;
		Rpc(RpcDo_AdminFollowPlayer, targetId, expectedIdentity, entityId, requestId);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_AdminFollowPlayer(int targetId, UUID expectedIdentity, RplId entityId, int requestId)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager || GetGame().GetPlayerController() != this || !SCR_Global.IsAdmin(GetPlayerId()) || requestId != m_iAdminActionRequestId)
			return;
		RplComponent replication = RplComponent.Cast(Replication.FindItem(entityId));
		IEntity entity;
		if (replication)
			entity = replication.GetEntity();
		string outcome = "unavailable-follow-camera";
		if (CanUseAdminFollowCamera() && entity && manager.GetPlayerVoiceIdentity(targetId) == expectedIdentity && GetGame().GetPlayerManager().GetPlayerControlledEntity(targetId) == entity)
		{
			if (m_SpectatorCamera.TryFollowPlayer(entity))
				outcome = "applied";
		}
		m_OnAdminActionResult.Invoke(outcome);
		// Camera state is client-local; this evidence must not be represented as server observation.
		GC_AdminActionLogger.Log(GetPlayerId(), "spectator-follow-local", string.Format("player=%1 identity=%2", targetId, expectedIdentity), outcome);
		Rpc(RpcAsk_AdminFollowReceipt, requestId, outcome);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AdminFollowReceipt(int requestId, string outcome)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!Replication.IsServer() || !manager)
			return;
		if (!m_bAdminFollowPending || requestId != m_iAdminFollowPendingRequest)
			return;
		m_bAdminFollowPending = false;
		string target = string.Format("request=%1 player=%2 identity=%3", requestId, m_iAdminFollowPendingTarget, m_sAdminFollowPendingIdentity);
		if (!manager.AuthorizeAdminAction(GetPlayerId(), "spectator-follow-receipt", target))
			return;
		if (System.GetTickCount() - m_iAdminFollowIssuedAt > 10000)
		{
			GC_AdminActionLogger.Log(GetPlayerId(), "spectator-follow-receipt", target, "rejected-expired-receipt");
			return;
		}
		if (outcome != "applied" && outcome != "unavailable-follow-camera")
		{
			GC_AdminActionLogger.Log(GetPlayerId(), "spectator-follow-receipt", target, "rejected-invalid-outcome");
			return;
		}
		// The server records provenance without claiming to observe local camera state.
		GC_AdminActionLogger.Log(GetPlayerId(), "spectator-follow-receipt", target, "client-reported-" + outcome);
	}

	//------------------------------------------------------------------------------------------------
	void RequestAdminMakePlayable(RplId entityId, RplId expectedGroup)
	{
		if (GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this)
		{
			m_iAdminActionRequestId++;
			Rpc(RpcAsk_AdminMakePlayable, entityId, expectedGroup, m_iAdminActionRequestId);
		}
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AdminMakePlayable(RplId entityId, RplId expectedGroup, int requestId)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager)
			SendAdminActionResult(manager.ExecuteAdminMakePlayable(GetPlayerId(), entityId, expectedGroup), requestId);
		else
			GC_AdminActionLogger.Log(GetPlayerId(), "slot-make-playable", entityId.ToString(), "rejected-inactive-mode");
	}

	//------------------------------------------------------------------------------------------------
	void RequestAdminDuplicateGroup(int templateSlotId)
	{
		if (GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this)
		{
			m_iAdminActionRequestId++;
			Rpc(RpcAsk_AdminDuplicateGroup, templateSlotId, m_iAdminActionRequestId);
		}
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AdminDuplicateGroup(int templateSlotId, int requestId)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager)
			Rpc(RpcDo_AdminActionResult, manager.ExecuteAdminDuplicateGroup(GetPlayerId(), templateSlotId), requestId);
		else
			GC_AdminActionLogger.Log(GetPlayerId(), "group-duplicate", templateSlotId.ToString(), "rejected-inactive-mode");
	}

	//------------------------------------------------------------------------------------------------
	void RequestAdminCreateSlot(int templateSlotId, RplId expectedGroup, vector position)
	{
		if (GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this)
		{
			m_iAdminActionRequestId++;
			Rpc(RpcAsk_AdminCreateSlot, templateSlotId, expectedGroup, position, m_iAdminActionRequestId);
		}
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AdminCreateSlot(int templateSlotId, RplId expectedGroup, vector position, int requestId)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager)
			Rpc(RpcDo_AdminActionResult, manager.ExecuteAdminCreateSlot(GetPlayerId(), templateSlotId, expectedGroup, position), requestId);
		else
			GC_AdminActionLogger.Log(GetPlayerId(), "slot-create", templateSlotId.ToString(), "rejected-inactive-mode");
	}

	//------------------------------------------------------------------------------------------------
	void RequestAdminSlot(int slotId, UUID expectedClaim, GC_EAdminSlotAction action)
	{
		if (GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this)
		{
			m_iAdminActionRequestId++;
			Rpc(RpcAsk_AdminSlot, slotId, expectedClaim, action, m_iAdminActionRequestId);
		}
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AdminSlot(int slotId, string expectedClaim, GC_EAdminSlotAction action, int requestId)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager)
		{
			GC_Slot slot = manager.GetSlot(slotId);
			bool healing = action == GC_EAdminSlotAction.HEAL_OR_RESPAWN && slot && !slot.IsKIA();
			string outcome = manager.ExecuteAdminSlotAction(GetPlayerId(), slotId, expectedClaim, action);
			Rpc(RpcDo_AdminActionResult, outcome, requestId);
			if (healing && outcome == "applied")
				SendAdminHealFeedback("Character healed.");
		}
		else
			GC_AdminActionLogger.Log(GetPlayerId(), "slot-action", slotId.ToString(), "rejected-inactive-mode");
	}

	//------------------------------------------------------------------------------------------------
	void RequestAdminGroupLock(RplId groupId, bool locked, int requestId = -1)
	{
		GC_ESlotLockScope scope = GC_ESlotLockScope.GROUP;
		if (groupId == RplId.Invalid())
			scope = GC_ESlotLockScope.ALL;
		RequestAdminScopedSlotLock(scope, groupId, string.Empty, locked, requestId);
	}

	//------------------------------------------------------------------------------------------------
	void RequestAdminScopedSlotLock(GC_ESlotLockScope scope, RplId groupId, FactionKey factionKey, bool locked, int requestId = -1, bool purge = false)
	{
		if (GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this)
		{
			if (requestId < 0)
				requestId = ReserveAdminPlayerToolRequest();
			Rpc(RpcAsk_AdminScopedSlotLock, scope, groupId, factionKey, locked, requestId, purge);
		}
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AdminScopedSlotLock(GC_ESlotLockScope scope, RplId groupId, string factionKey, bool locked, int requestId, bool purge)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		string outcome = "rejected-inactive-mode";
		if (manager)
			outcome = manager.ExecuteAdminSlotLocks(GetPlayerId(), scope, groupId, factionKey, locked, purge);
		else
		{
			string action = "slot-scope-lock";
			if (purge)
				action = "slot-scope-purge";
			GC_AdminActionLogger.Log(GetPlayerId(), action, string.Format("scope=%1 group=%2 faction=%3", scope, groupId, factionKey), outcome);
		}
		Rpc(RpcDo_AdminGroupLockResult, requestId, outcome);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_AdminGroupLockResult(int requestId, string outcome)
	{
		if (!GC_LobbyManager.GetManager() || GetGame().GetPlayerController() != this)
			return;
		if (outcome != "applied")
			ShowLocalSlotActionResult("Slot actions", outcome);
		m_OnAdminGroupLockResult.Invoke(requestId, outcome);
		m_OnAdminActionResult.Invoke(outcome);
	}

	//------------------------------------------------------------------------------------------------
	ref ScriptInvoker m_OnAdminVoiceChannelResult = new ScriptInvoker();

	//------------------------------------------------------------------------------------------------
	int ReserveAdminVoiceChannelRequestId()
	{
		m_iAdminActionRequestId++;
		return m_iAdminActionRequestId;
	}

	//------------------------------------------------------------------------------------------------
	void RequestPlayerVoicePull(int targetId, UUID expectedIdentity)
	{
		if (GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this)
			Rpc(RpcAsk_PlayerVoicePull, targetId, expectedIdentity);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_PlayerVoicePull(int targetId, string expectedIdentity)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager && !manager.PullPlayerVoice(GetPlayerId(), targetId, expectedIdentity))
			Rpc(RpcDo_FactionVoicePullRejected);
	}

	//------------------------------------------------------------------------------------------------
	void RequestFactionVoicePull(FactionKey factionKey, GC_VoiceChannelType channelType, RplId groupId, UUID personalOwner, bool leadersOnly)
	{
		if (GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this)
			Rpc(RpcAsk_FactionVoicePull, factionKey, channelType, groupId, personalOwner, leadersOnly);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_FactionVoicePull(string factionKey, GC_VoiceChannelType channelType, RplId groupId, string personalOwner, bool leadersOnly)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager && !manager.PullFactionVoice(GetPlayerId(), factionKey, channelType, groupId, personalOwner, leadersOnly))
			Rpc(RpcDo_FactionVoicePullRejected);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_FactionVoicePullRejected()
	{
		if (GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this)
			ShowLocalFrameworkMessage("#GC-Voice_Command", "#GC-Voice_PullUnavailable", true);
	}

	//------------------------------------------------------------------------------------------------
	int RequestAdminVoiceChannel(int targetId, UUID expectedIdentity, GC_VoiceChannelType channelType,
		string factionKey, RplId groupRplId, UUID personalOwnerIdentity, int requestId = -1)
	{
		if (!GC_LobbyManager.GetManager() || GetGame().GetPlayerController() != this)
			return -1;
		if (requestId < 0)
			requestId = ReserveAdminVoiceChannelRequestId();
		Rpc(RpcAsk_AdminVoiceChannel, targetId, expectedIdentity, channelType, factionKey,
			groupRplId, personalOwnerIdentity, requestId);
		return requestId;
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AdminVoiceChannel(int targetId, string expectedIdentity, GC_VoiceChannelType channelType,
		string factionKey, RplId groupRplId, string personalOwnerIdentity, int requestId)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		string outcome = "rejected-inactive-mode";
		if (manager)
			outcome = manager.ExecuteAdminVoiceChannel(GetPlayerId(), targetId, expectedIdentity,
				channelType, factionKey, groupRplId, personalOwnerIdentity);
		else
			GC_AdminActionLogger.Log(GetPlayerId(), "voice-channel", targetId.ToString(), outcome);
		Rpc(RpcDo_AdminVoiceChannelResult, outcome, requestId);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_AdminVoiceChannelResult(string outcome, int requestId)
	{
		m_OnAdminVoiceChannelResult.Invoke(requestId, outcome);
	}

	//------------------------------------------------------------------------------------------------
	void RequestAdminVoice(int targetId, UUID expectedIdentity, bool priorityControl, bool enabled)
	{
		if (GC_LobbyManager.GetManager() && GetGame().GetPlayerController() == this)
		{
			m_iAdminActionRequestId++;
			Rpc(RpcAsk_AdminVoice, targetId, expectedIdentity, priorityControl, enabled, m_iAdminActionRequestId);
		}
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AdminVoice(int targetId, string expectedIdentity, bool priorityControl, bool enabled, int requestId)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager)
			{
			string outcome = "rejected-voice";
			if (manager.TrySetAdminVoice(GetPlayerId(), targetId, expectedIdentity, priorityControl, enabled))
				outcome = "applied";
			Rpc(RpcDo_AdminActionResult, outcome, requestId);
		}
		else
			GC_AdminActionLogger.Log(GetPlayerId(), "voice-moderation", targetId.ToString(), "rejected-inactive-mode");
	}

	void RevokeLobbyAdminVoice()
	{
		Rpc(RpcDo_RevokeLobbyAdminVoice);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_RevokeLobbyAdminVoice()
	{
		GC_AdminMessagePopupComponent.CloseAdminOnly();
		for (int i = m_aAdminMessages.Count() - 1; i >= 0; i--)
		{
			if (m_aAdminMessages[i].m_eAudience == GC_EAdminMessageAudience.ADMINS)
				m_aAdminMessages.RemoveOrdered(i);
		}
		m_OnAdminMessagesChanged.Invoke();
		if (m_iLobbyVoiceSlot == GC_LobbyRadio.ADMIN)
			StopLobbyVoice();
	}

	//! Adds GC Lobby-owned access points to the active pause menu without
	//! modifying the shared pause-menu class or layout for unrelated modes.
	protected void OnPauseMenuOpened()
	{
		StopLobbyVoice();
		RemovePauseAccessButtons();

		GC_LobbyManager lobbyManager = GC_LobbyManager.GetManager();
		if (!lobbyManager)
			return;

		MenuManager menuManager = GetGame().GetMenuManager();
		if (!menuManager)
			return;

		m_PauseMenu = PauseMenuUI.Cast(menuManager.GetTopMenu());
		if (!m_PauseMenu)
			return;

		Widget root = m_PauseMenu.GetRootWidget();
		Widget buttonParent = root.FindAnyWidget("ButtonRow");
		if (!buttonParent)
			return;

		// Reserve gaps between stock rows for the GC Lobby navigation entries.
		Widget row = buttonParent.GetChildren();
		array<Widget> rows = {};
		while (row)
		{
			rows.Insert(row);
			row = row.GetSibling();
		}
		foreach (int order, Widget stockRow : rows)
			stockRow.SetZOrder(order * 10);

		// The shared pause listener can run before this Lobby-specific ordering pass.
		Widget adminRow = root.FindAnyWidget("PauseAdminTools");
		if (adminRow)
			adminRow.SetZOrder(root.FindAnyWidget("EditorUnlimitedClose").GetZOrder() + 1);

		foreach (string name : {"EditorUnlimitedOpen", "EditorUnlimitedClose"})
		{
			SCR_ButtonTextComponent button = SCR_ButtonTextComponent.GetButtonText(name, root);
			button.m_OnClicked.Clear();
			button.m_OnClicked.Insert(OnPauseGameMasterClicked);
		}
		lobbyManager.m_OnPlayerRoleChanged.Insert(OnPauseRoleChanged);
		m_PauseEditorManager = SCR_EditorManagerEntity.GetInstance();
		if (m_PauseEditorManager)
		{
			m_PauseEditorManager.GetOnModeAdd().Insert(OnPauseEditorModeChanged);
			m_PauseEditorManager.GetOnModeRemove().Insert(OnPauseEditorModeChanged);
		}
		RefreshPauseRows();

		if (!GC_LobbyPhase.IsAtOrAfter(lobbyManager.GetLobbyPhase(), SCR_EGameModeState.SLOTTING))
			return;

		int navigationOrder = root.FindAnyWidget("Continue").GetZOrder();
		m_wPauseSlottingButton = GC_AdminPauseAccess.CreatePauseRow(buttonParent, "PauseSlotting", "Slotting", "players", navigationOrder + 1);
		m_PauseSlottingButton = SCR_ButtonTextComponent.Cast(m_wPauseSlottingButton.FindHandler(SCR_ButtonTextComponent));
		m_PauseSlottingButton.m_OnClicked.Insert(RequestOpenSlottingFromPause);
		GC_LobbyPlayerController.Cast(this).GC_UpdateJipPauseRow();
		GC_LobbyPlayerController.Cast(this).GC_AddDrivePauseRow(buttonParent, navigationOrder + 4);

		Faction playerFaction = lobbyManager.GetPlayerFaction(GetPlayerId());
		if (!playerFaction || !GC_LobbyPhase.IsAtOrAfter(lobbyManager.GetLobbyPhase(), SCR_EGameModeState.BRIEFING))
			return;

		m_wPauseBriefingButton = GC_AdminPauseAccess.CreatePauseRow(buttonParent, "PauseBriefing", "Briefing", "field-manual", navigationOrder + 2);
		m_PauseBriefingButton = SCR_ButtonTextComponent.Cast(m_wPauseBriefingButton.FindHandler(SCR_ButtonTextComponent));
		m_PauseBriefingButton.m_OnClicked.Insert(RequestOpenBriefingFromPause);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnPauseRoleChanged(int playerId)
	{
		if (playerId == GetPlayerId())
			RefreshPauseRows();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnPauseEditorModeChanged(SCR_EditorModeEntity mode)
	{
		RefreshPauseRows();
	}

	//------------------------------------------------------------------------------------------------
	protected void RefreshPauseRows()
	{
		if (!m_PauseMenu || !GC_LobbyManager.GetManager())
			return;
		Widget root = m_PauseMenu.GetRootWidget();
		foreach (string name : {"LeaveFaction", "EditorPhotoOpen", "EditorPhotoClose", "GroupMenu", "Feedback", "Camera"})
		{
			Widget row = root.FindAnyWidget(name);
			if (row)
				row.SetVisible(false);
		}

		bool admin = SCR_Global.IsAdmin(GetPlayerId());
		bool unlimited = m_PauseEditorManager && !m_PauseEditorManager.IsLimited();
		bool opened = unlimited && m_PauseEditorManager.IsOpened() && !m_PauseEditorManager.GetCurrentModeEntity().IsLimited();
		SCR_ButtonTextComponent open = SCR_ButtonTextComponent.GetButtonText("EditorUnlimitedOpen", root);
		SCR_ButtonTextComponent close = SCR_ButtonTextComponent.GetButtonText("EditorUnlimitedClose", root);
		open.SetVisible(admin && !opened);
		open.SetEnabled(admin && unlimited);
		close.SetVisible(admin && opened);
		close.SetEnabled(admin && opened && m_PauseEditorManager.CanClose());
		root.FindAnyWidget("Separator0").SetVisible(true);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnPauseGameMasterClicked()
	{
		if (!m_PauseMenu || !GC_LobbyManager.GetManager())
			return;
		if (!SCR_Global.IsAdmin(GetPlayerId()))
		{
			GC_AdminActionLogger.Log(GetPlayerId(), "game-master", "pause-menu", "rejected-not-logged-in");
			RefreshPauseRows();
			return;
		}
		SCR_EditorManagerEntity editor = SCR_EditorManagerEntity.GetInstance();
		if (!editor || editor.IsLimited())
			return;
		if (!editor.IsOpened() || editor.GetCurrentModeEntity().IsLimited())
		{
			editor.SetCurrentMode(false);
			editor.Open();
		}
		else if (editor.CanClose())
			editor.Close();
		GC_AdminActionLogger.Log(GetPlayerId(), "game-master", "pause-menu", "dispatched");
		if (m_PauseMenu)
			m_PauseMenu.Close();
	}

	protected void OnPauseMenuClosed()
	{
		RemovePauseAccessButtons();
		m_PauseMenu = null;
	}

	protected void RemovePauseAccessButtons()
	{
		GC_LobbyPlayerController.Cast(this).GC_RemoveJipPauseRow();
		GC_LobbyPlayerController.Cast(this).GC_RemoveDrivePauseRow();
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager)
			manager.m_OnPlayerRoleChanged.Remove(OnPauseRoleChanged);
		if (m_PauseEditorManager)
		{
			m_PauseEditorManager.GetOnModeAdd().Remove(OnPauseEditorModeChanged);
			m_PauseEditorManager.GetOnModeRemove().Remove(OnPauseEditorModeChanged);
		}
		m_PauseEditorManager = null;
		if (m_PauseSlottingButton)
			m_PauseSlottingButton.m_OnClicked.Remove(RequestOpenSlottingFromPause);
		if (m_PauseBriefingButton)
			m_PauseBriefingButton.m_OnClicked.Remove(RequestOpenBriefingFromPause);
		if (m_wPauseSlottingButton)
			m_wPauseSlottingButton.RemoveFromHierarchy();
		if (m_wPauseBriefingButton)
			m_wPauseBriefingButton.RemoveFromHierarchy();

		m_PauseSlottingButton = null;
		m_PauseBriefingButton = null;
		m_wPauseSlottingButton = null;
		m_wPauseBriefingButton = null;
	}

	protected void RequestOpenSlottingFromPause()
	{
		if (m_PauseMenu)
			m_PauseMenu.Close();
		GetGame().GetCallqueue().CallLater(OpenSlottingFromPause, 0);
	}

	protected void RequestOpenBriefingFromPause()
	{
		if (m_PauseMenu)
			m_PauseMenu.Close();
		GetGame().GetCallqueue().CallLater(OpenBriefingFromPause, 0);
	}

	protected void OpenSlottingFromPause()
	{
		GC_LobbyManager lobbyManager = GC_LobbyManager.GetManager();
		if (!lobbyManager || !GC_LobbyPhase.IsAtOrAfter(lobbyManager.GetLobbyPhase(), SCR_EGameModeState.SLOTTING))
			return;
		if (lobbyManager.GetLobbyPhase() == SCR_EGameModeState.POSTGAME)
		{
			GC_LobbyPlayerController.Cast(this).GC_BeginPostgamePresentation();
			return;
		}

		GetGame().GetMenuManager().CloseMenuByPreset(ChimeraMenuPreset.GC_Lobby_PreviewMenu);
		GetGame().GetMenuManager().CloseMenuByPreset(ChimeraMenuPreset.GC_Lobby_BriefingMenu);
		// Becoming a spectator can cover an existing slotting menu. Close queues
		// its removal, so do not reuse that buried instance when opening above it.
		if (GC_Lobby_SlottingMenu.Cast(GetGame().GetMenuManager().GetTopMenu()))
			return;
		GetGame().GetMenuManager().CloseMenuByPreset(ChimeraMenuPreset.GC_Lobby_SlottingMenu);
		GetGame().GetMenuManager().OpenMenu(ChimeraMenuPreset.GC_Lobby_SlottingMenu, 0, false);
	}

	protected void OpenBriefingFromPause()
	{
		GC_LobbyManager lobbyManager = GC_LobbyManager.GetManager();
		if (!lobbyManager || !GC_LobbyPhase.IsAtOrAfter(lobbyManager.GetLobbyPhase(), SCR_EGameModeState.BRIEFING) || !lobbyManager.GetPlayerFaction(GetPlayerId()))
			return;

		GetGame().GetMenuManager().CloseMenuByPreset(ChimeraMenuPreset.GC_Lobby_PreviewMenu);
		GetGame().GetMenuManager().CloseMenuByPreset(ChimeraMenuPreset.GC_Lobby_SlottingMenu);
		GetGame().GetMenuManager().OpenMenu(ChimeraMenuPreset.GC_Lobby_BriefingMenu, 0, true);
	}

	//------------------------------------------------------------------------------------------------
	bool IsFactionReadinessPending()
	{
		return m_bFactionReadinessPending;
	}

	//------------------------------------------------------------------------------------------------
	string GetFactionReadinessError()
	{
		return m_sFactionReadinessError;
	}

	//------------------------------------------------------------------------------------------------
	void RequestFactionReadiness(string factionKey, int slotId, int revision, bool ready,
		SCR_EGameModeState phase = SCR_EGameModeState.BRIEFING)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager || GetGame().GetPlayerController() != this || m_bFactionReadinessPending)
			return;
		int clickedAtMs = Math.Round(manager.GetPhaseElapsedTime() * 1000);
		m_bFactionReadinessPending = true;
		m_sFactionReadinessError = string.Empty;
		m_OnFactionReadinessResult.Invoke(string.Empty);
		Rpc(RpcAsk_FactionReadiness, factionKey, slotId, revision, ready, phase, clickedAtMs);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_FactionReadiness(string factionKey, int slotId, int revision, bool ready,
		SCR_EGameModeState phase, int clickedAtMs)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		string error = "Readiness is unavailable.";
		if (manager)
			error = manager.SetFactionReady(GetPlayerId(), factionKey, slotId, revision, ready, phase, clickedAtMs);
		Rpc(RpcDo_FactionReadinessResult, error);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_FactionReadinessResult(string error)
	{
		if (!GC_LobbyManager.GetManager() || GetGame().GetPlayerController() != this)
			return;
		m_bFactionReadinessPending = false;
		m_sFactionReadinessError = error;
		m_OnFactionReadinessResult.Invoke(error);
	}

	void RequestLobbySlot(int slotId)
	{
		if (slotId < 0)
			return;

		Rpc(RpcAsk_RequestLobbySlot, slotId);
	}

	void RequestVoiceChannel(GC_VoiceChannelType channelType, string factionKey = "", RplId groupRplId = RplId.Invalid(), UUID personalOwnerIdentity = "")
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager || GetGame().GetPlayerController() != this)
			return;

		if (SCR_Global.IsAdmin(GetPlayerId()))
		{
			// The normal header supplies presentation metadata for personal rooms;
			// the admin request requires only the destination's canonical identity.
			if (channelType == GC_VoiceChannelType.PERSONAL || channelType == GC_VoiceChannelType.GLOBAL)
				factionKey = string.Empty;
			else if (channelType == GC_VoiceChannelType.GROUP)
			{
				SCR_AIGroup group = manager.GetRegisteredGroupByRplId(groupRplId);
				if (group && group.GetFaction())
					factionKey = group.GetFaction().GetFactionKey();
			}

			// Use the authenticated, audited request even if login changes in transit.
			RequestAdminVoiceChannel(GetPlayerId(), manager.GetPlayerVoiceIdentity(GetPlayerId()),
				channelType, factionKey, groupRplId, personalOwnerIdentity);
			return;
		}

		Rpc(RpcAsk_RequestVoiceChannel, channelType, factionKey, groupRplId, personalOwnerIdentity);
	}

	void RequestVoiceDeafened(bool deafened)
	{
		Rpc(RpcAsk_RequestVoiceDeafened, deafened);
	}

	void RequestLobbyPhaseAdvance(SCR_EGameModeState requestedPhase)
	{
		PrintFormat("GC | Phase RPC | request queued: player=%1 target=%2 value=%3", GetPlayerId(), GC_LobbyManager.GetPhaseName(requestedPhase), requestedPhase);
		Rpc(RpcAsk_RequestLobbyPhaseAdvance, requestedPhase);
	}

	int GetNetworkCameraUpdateRate()
	{
		if (m_iNetworkCameraUpdateRate < 1)
			return 1;
		if (m_iNetworkCameraUpdateRate > 60)
			return 60;

		return m_iNetworkCameraUpdateRate;
	}

	void RequestNetworkCameraStream(int targetPlayerId)
	{
		if (targetPlayerId <= 0)
			return;

		Rpc(RpcAsk_SetNetworkCameraTarget, targetPlayerId);
	}

	void StopNetworkCameraStream()
	{
		Rpc(RpcAsk_SetNetworkCameraTarget, -1);
	}

	//! Sends only changed parameter values. The server derives the player
	//! identity from this owning controller and never trusts a client id.
	void RequestApplyScenarioParameters(int baseRevision, array<ref GC_LobbyParameterValue> values)
	{
		if (!values)
			return;

		m_iScenarioParameterRequest++;
		Rpc(RpcAsk_RequestScenarioParameters, m_iScenarioParameterRequest, baseRevision, values);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestLobbySlot(int slotId)
	{
		GC_LobbyManager lobbyManager = GC_LobbyManager.GetManager();
		if (lobbyManager)
			lobbyManager.TryAssignPlayerToSlot(GetPlayerId(), slotId);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestVoiceChannel(GC_VoiceChannelType channelType, string factionKey, RplId groupRplId, string personalOwnerIdentity)
	{
		GC_LobbyManager lobbyManager = GC_LobbyManager.GetManager();
		if (lobbyManager)
			lobbyManager.TrySetPlayerVoiceChannel(GetPlayerId(), channelType, factionKey, groupRplId, personalOwnerIdentity);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestVoiceDeafened(bool deafened)
	{
		GC_LobbyManager lobbyManager = GC_LobbyManager.GetManager();
		if (lobbyManager)
			lobbyManager.TrySetPlayerVoiceDeafened(GetPlayerId(), deafened);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestLobbyPhaseAdvance(SCR_EGameModeState requestedPhase)
	{
		GC_LobbyManager lobbyManager = GC_LobbyManager.GetManager();
		if (lobbyManager)
			lobbyManager.TryAdvanceLobbyPhase(GetPlayerId(), requestedPhase);
	}

	void RequestParameterView()
	{
		if (!Replication.IsServer() && GetGame().GetPlayerController() == this)
			Rpc(RpcAsk_ParameterView);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_ParameterView()
	{
		SendParameterView();
	}

	//------------------------------------------------------------------------------------------------
	void SendParameterView()
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		int playerId = GetPlayerId();
		if (!Replication.IsServer() || !manager || playerId <= 0 || !GetGame().GetPlayerManager().IsPlayerConnected(playerId)
			|| GetGame().GetPlayerManager().GetPlayerController(playerId) != this
			|| !manager.HasScenarioParameters() || GetGame().GetPlayerController() == this)
			return;

		GC_LobbyParameterCatalog catalog = manager.GetScenarioParameterCatalog();
		Rpc(RpcDo_ParameterView, catalog.GetRevision(), catalog.ValuesForViewer(manager.GetPlayerFaction(playerId), SCR_Global.IsAdmin(playerId)));
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_ParameterView(int revision, array<ref GC_LobbyParameterValue> values)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager && GetGame().GetPlayerController() == this)
			manager.ReceiveParameterView(revision, values);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestScenarioParameters(int requestId, int baseRevision, array<ref GC_LobbyParameterValue> values)
	{
		GC_LobbyManager lobbyManager = GC_LobbyManager.GetManager();
		bool accepted;
		int revision = -1;
		int playerId = GetPlayerId();
		if (!lobbyManager || playerId <= 0 || GetGame().GetPlayerManager().GetPlayerController(playerId) != this)
			GC_AdminActionLogger.Log(playerId, "apply-parameters", "scenario-parameters", "rejected-unresolved-owner");
		else
		{
			accepted = lobbyManager.TryApplyScenarioParameters(playerId, baseRevision, values);
			revision = lobbyManager.GetScenarioParameterRevision();
		}
		Rpc(RpcDo_ScenarioParameterResult, requestId, accepted, revision);
	}

	//------------------------------------------------------------------------------------------------
	//! Acknowledgement is separate from the authoritative owner snapshot.
	//! Ignore responses superseded by a newer request from this controller.
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_ScenarioParameterResult(int requestId, bool accepted, int revision)
	{
		if (GetGame().GetPlayerController() != this || requestId != m_iScenarioParameterRequest)
			return;

		m_OnScenarioParameterResult.Invoke(accepted, revision);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_SetNetworkCameraTarget(int targetPlayerId)
	{
		if (!GC_LobbyGameMode.GetGameMode())
			return;

		if (targetPlayerId == m_iServerNetworkCameraTargetPlayerId)
			return;

		StopServerNetworkCameraStream();
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (targetPlayerId <= 0 || m_eLobbyPlayerState != GC_ELobbyPlayerState.SPECTATOR
			|| !manager || !manager.CanSpectatePlayer(GetPlayerId(), targetPlayerId))
			return;

		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (!playerManager)
			return;

		IEntity targetEntity = playerManager.GetPlayerControlledEntity(targetPlayerId);
		GC_LobbyPlayerController targetController = GC_LobbyPlayerController.Cast(playerManager.GetPlayerController(targetPlayerId));
		if (!SCR_ChimeraCharacter.Cast(targetEntity) || targetEntity.FindComponent(GC_LobbySpectatorBodyComponent) || !targetController || targetController.GetLobbyPlayerState() != GC_ELobbyPlayerState.PLAYING)
			return;

		m_iServerNetworkCameraTargetPlayerId = targetPlayerId;
		m_iServerNetworkCameraSpectatorPlayerId = GetPlayerId();
		targetController.ServerSetNetworkCameraSpectator(m_iServerNetworkCameraSpectatorPlayerId, true);
		PrintFormat("GC | Spectator Camera RPC | stream subscribed: spectator=%1 target=%2 rate=%3", m_iServerNetworkCameraSpectatorPlayerId, targetPlayerId, targetController.GetNetworkCameraUpdateRate());
	}

	protected void StopServerNetworkCameraStream()
	{
		if (m_iServerNetworkCameraTargetPlayerId <= 0)
			return;

		int targetPlayerId = m_iServerNetworkCameraTargetPlayerId;
		int spectatorPlayerId = m_iServerNetworkCameraSpectatorPlayerId;
		m_iServerNetworkCameraTargetPlayerId = -1;
		m_iServerNetworkCameraSpectatorPlayerId = -1;
		PlayerManager playerManager = GetGame().GetPlayerManager();
		GC_LobbyPlayerController targetController;
		if (playerManager)
			targetController = GC_LobbyPlayerController.Cast(playerManager.GetPlayerController(targetPlayerId));
		if (targetController)
			targetController.ServerSetNetworkCameraSpectator(spectatorPlayerId, false);

		PrintFormat("GC | Spectator Camera RPC | stream unsubscribed: spectator=%1 target=%2", spectatorPlayerId, targetPlayerId);
	}

	protected void ServerSetNetworkCameraSpectator(int spectatorPlayerId, bool enabled)
	{
		bool wasPublishing = !m_aNetworkCameraSpectators.IsEmpty();
		int spectatorIndex = m_aNetworkCameraSpectators.Find(spectatorPlayerId);
		if (enabled && spectatorIndex == -1)
			m_aNetworkCameraSpectators.Insert(spectatorPlayerId);
		else if (!enabled && spectatorIndex != -1)
			m_aNetworkCameraSpectators.Remove(spectatorIndex);

		bool publishing = !m_aNetworkCameraSpectators.IsEmpty();
		if (publishing != wasPublishing)
			Rpc(RpcDo_SetNetworkCameraPublishing, publishing);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_SetNetworkCameraPublishing(bool enabled)
	{
		if (GetGame().GetPlayerController() != this)
			return;
		if (!GC_LobbyGameMode.GetGameMode())
			enabled = false;

		m_bPublishNetworkCamera = enabled;
		m_fNextNetworkCameraSampleTime = 0;
	}

	//------------------------------------------------------------------------------------------------
	//! Sample the completed native camera update in model space. Reading its world
	//! position later loses eye-to-lens precision and can mix camera/bone frames.
	void GC_PublishNetworkCameraTransform(IEntity cameraOwner, vector cameraModelTransform[4], vector cameraTransform[4])
	{
		if (!GC_LobbyGameMode.GetGameMode()
			|| GetGame().GetPlayerController() != this || cameraOwner != GetControlledEntity())
			return;

		// Retain the last living eye view, before death/ragdoll cameras can move it.
		// This local handoff must also work when nobody subscribes to network video.
		ChimeraCharacter character = ChimeraCharacter.Cast(cameraOwner);
		if (character && !character.FindComponent(GC_LobbySpectatorBodyComponent)
			&& character.GetCharacterController() && character.GetCharacterController().GetLifeState() != ECharacterLifeState.DEAD)
		{
			m_vLastCharacterEyePosition = character.EyePosition();
			m_vLastCharacterViewDirection = cameraTransform[2];
			m_bLastCharacterViewValid = true;
		}

		if (!m_bPublishNetworkCamera)
			return;

		float sampleTime = GetGame().GetWorld().GetWorldTime();
		if (sampleTime < m_fNextNetworkCameraSampleTime)
			return;
		m_fNextNetworkCameraSampleTime = sampleTime + 1000.0 / GetNetworkCameraUpdateRate();

		CameraManager cameraManager = GetGame().GetCameraManager();
		CameraBase currentCamera;
		if (cameraManager)
			currentCamera = cameraManager.CurrentCamera();
		if (!currentCamera)
			return;

		IEntity controlledEntity = GetControlledEntity();
		if (!controlledEntity)
			return;

		GC_SpectatorSample sample = new GC_SpectatorSample();
		if (!sample.CaptureCharacter(ChimeraCharacter.Cast(controlledEntity)))
			return;
		RplComponent characterReplication = RplComponent.Cast(controlledEntity.FindComponent(RplComponent));
		if (!characterReplication)
			return;

		vector characterTransform[4];
		controlledEntity.GetWorldTransform(characterTransform);
		vector modelPosition = cameraModelTransform[3];
		vector snapshotPosition = characterTransform[0] * modelPosition[0]
			+ characterTransform[1] * modelPosition[1]
			+ characterTransform[2] * modelPosition[2];
		vector snapshotForward = cameraTransform[2];
		vector snapshotUp = cameraTransform[1];
		// X is main-camera FOV, Y is optional PiP FOV and Z is the selected
		// sight's actual FOV. ADS position is relative to the animated sight;
		// orientation always uses the owner's world-aligned view directions.
		vector lensState = Vector(currentCamera.GetVerticalFOV(), -1, -1);
		bool isADS;
		int sightState;
		BaseWeaponManagerComponent weaponManager = BaseWeaponManagerComponent.Cast(controlledEntity.FindComponent(BaseWeaponManagerComponent));
		BaseWeaponComponent weapon;
		if (weaponManager)
			weapon = weaponManager.GetCurrentWeapon();

		if (weapon && weapon.IsSightADSActive())
		{
			isADS = true;
			int sightsIndex = weaponManager.GetCurrentSightsIndex();
			int zoomIndex = -1;
			BaseSightsComponent sights = weapon.GetSightsAt(sightsIndex);
			if (sights)
			{
				SightsFOVInfo fovInfo = sights.GetFOVInfo();
				if (fovInfo)
					lensState[2] = fovInfo.GetFOV();

				SCR_BaseVariableSightsFOVInfo variableFOV = SCR_BaseVariableSightsFOVInfo.Cast(fovInfo);
				if (variableFOV)
					zoomIndex = variableFOV.GetCurrentIndex();

				SCR_2DPIPSightsComponent pipSights = SCR_2DPIPSightsComponent.Cast(sights);
				CameraBase overlayCamera = cameraManager.GetOverlayCamera();
				if (pipSights && overlayCamera && overlayCamera == pipSights.GetPIPCamera())
				{
					lensState[1] = overlayCamera.GetVerticalFOV();
					pipSights.GC_GetSpectatorOpticScales(sample.m_fOpticReticleScale, sample.m_fOpticEdgeScale);
				}
			}

			sightState = (sightsIndex + 1) * NETWORK_CAMERA_SIGHT_STATE_SCALE + zoomIndex + 1;

			// Preserve eye-to-sight position without inheriting proxy weapon rotation.
			// The stock ADS view removes that rotation independently of eye position.
			vector sightTransform[4], relativeCamera[4];
			float sightFOV;
			if (!weaponManager.GetCurrentSightsCameraTransform(sightTransform, sightFOV))
				return;
			Math3D.MatrixInvMultiply4(sightTransform, cameraModelTransform, relativeCamera);
			snapshotPosition = relativeCamera[3];
		}
		m_iNetworkCameraSequence++;
		sample.m_iSequence = m_iNetworkCameraSequence;
		sample.m_vCameraOffset = snapshotPosition;
		sample.m_vCameraForward = snapshotForward;
		sample.m_vCameraUp = snapshotUp;
		sample.m_vLensState = lensState;
		sample.m_iSightState = sightState;
		if (isADS)
			sample.m_iFlags |= GC_SpectatorSample.FLAG_ADS;
		Rpc(RpcAsk_PublishNetworkCameraTransform, characterReplication.Id(), sample);
	}

	[RplRpc(RplChannel.Unreliable, RplRcver.Server)]
	protected void RpcAsk_PublishNetworkCameraTransform(RplId characterId, GC_SpectatorSample sample)
	{
		if (!GC_LobbyGameMode.GetGameMode() || m_eLobbyPlayerState != GC_ELobbyPlayerState.PLAYING || !sample || !sample.IsValid())
			return;
		RplComponent characterReplication = RplComponent.Cast(Replication.FindItem(characterId));
		if (!characterReplication || characterReplication.GetEntity() != GetControlledEntity())
			return;

		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (!playerManager)
			return;

		// The authority owns subscriptions. Upload one owner sample, then publish
		// only to controllers that still observe this player as spectators.
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager)
			return;
		foreach (int spectatorPlayerId : m_aNetworkCameraSpectators)
		{
			GC_LobbyPlayerController spectatorController = GC_LobbyPlayerController.Cast(playerManager.GetPlayerController(spectatorPlayerId));
			if (!spectatorController || spectatorController.m_iServerNetworkCameraTargetPlayerId != GetPlayerId() || spectatorController.GetLobbyPlayerState() != GC_ELobbyPlayerState.SPECTATOR)
				continue;

			if (manager.CanSpectatePlayer(spectatorPlayerId, GetPlayerId()))
				spectatorController.ServerSendNetworkCameraTransform(GetPlayerId(), characterId, sample);
		}
	}

	protected void ServerSendNetworkCameraTransform(int targetPlayerId, RplId characterId, GC_SpectatorSample sample)
	{
		Rpc(RpcDo_ReceiveNetworkCameraTransform, targetPlayerId, characterId, sample);
	}

	[RplRpc(RplChannel.Unreliable, RplRcver.Owner)]
	protected void RpcDo_ReceiveNetworkCameraTransform(int targetPlayerId, RplId characterId, GC_SpectatorSample sample)
	{
		if (!GC_LobbyGameMode.GetGameMode() || GetGame().GetPlayerController() != this || !m_SpectatorCamera)
			return;

		m_SpectatorCamera.ReceiveNetworkCameraTransform(targetPlayerId, characterId, sample);
	}

	bool SetLobbySpectator(IEntity entity, bool activateCamera)
	{
		if (!SetLobbyControlledEntity(entity, true))
			return false;

		if (activateCamera)
			Rpc(RpcDo_EnterLobbySpectatorMode);
		else
			Rpc(RpcDo_LeaveLobbySpectatorMode, true);

		return true;
	}

	//! Assigns a GC Lobby-owned main entity through the base controller lifecycle.
	//! This is authority-only and intentionally avoids temporary possession when
	//! the player has no pre-existing main entity.
	bool SetLobbyControlledEntity(IEntity entity, bool spectator)
	{
		if (!entity || !Replication.IsServer() || !GC_LobbyManager.GetManager())
			return false;

		if (spectator)
		{
			SCR_VoNComponent mic = SCR_VoNComponent.Cast(entity.FindComponent(SCR_VoNComponent));
			if (!entity.FindComponent(GC_LobbySpectatorBodyComponent))
				return false;

			// Radio failure must not block camera possession or strand a spawned body.
			if (!mic || !mic.GRAY_EnableSpectator(entity) || !GC_LobbyRadio.FindRadio(entity))
				PrintFormat("GC | Voice | spectator radio unavailable player=%1", GetPlayerId(), level: LogLevel.WARNING);
		}

		IEntity previous = GetControlledEntity();
		if (previous != entity)
			SetInitialMainEntity(entity);
		if (GetControlledEntity() != entity)
		{
			PrintFormat("GC | Lifecycle | controller assignment failed: player=%1 entity=%2", GetPlayerId(), entity, level: LogLevel.WARNING);
			return false;
		}

		// SetInitialMainEntity gives the new body to the player but leaves the old
		// one owned by that connection. Return a vacated character to authority
		// so its stored items stream to the next player who takes the slot.
		if (previous && previous != entity && ChimeraCharacter.Cast(previous) && !previous.IsDeleted()
			&& !previous.FindComponent(GC_LobbySpectatorBodyComponent)
			&& GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(previous) <= 0)
		{
			RplComponent rpl = RplComponent.Cast(previous.FindComponent(RplComponent));
			if (rpl && !rpl.IsOwner() && Replication.FindOwner(rpl.Id()) == GetRplIdentity())
				rpl.Give(RplIdentity.Local());
		}

		if (spectator)
			SetLobbyPlayerState(GC_ELobbyPlayerState.SPECTATOR);
		else
		{
			SetLobbyPlayerState(GC_ELobbyPlayerState.PLAYING);
			Rpc(RpcDo_LeaveLobbySpectatorMode, false);
		}

		return true;
	}

	GC_ELobbyPlayerState GetLobbyPlayerState()
	{
		return m_eLobbyPlayerState;
	}

	//------------------------------------------------------------------------------------------------
	//! Player triggers follow current possession. A role claim can outlive a playable body.
	SCR_ChimeraCharacter GetPlayingCharacter()
	{
		if (GetLobbyPlayerState() != GC_ELobbyPlayerState.PLAYING || GetPlayerId() <= 0)
			return null;

		PlayerManager players = GetGame().GetPlayerManager();
		if (!players || !players.IsPlayerConnected(GetPlayerId()))
			return null;

		SCR_ChimeraCharacter character = SCR_ChimeraCharacter.Cast(GetControlledEntity());
		if (!character || character.FindComponent(GC_LobbySpectatorBodyComponent))
			return null;

		CharacterControllerComponent controller = character.GetCharacterController();
		if (!controller || controller.IsDead())
			return null;

		return character;
	}

	//------------------------------------------------------------------------------------------------
	static SCR_ChimeraCharacter ResolvePlayingCharacter(PlayerManager players, int playerId)
	{
		if (!players || playerId <= 0)
			return null;

		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(players.GetPlayerController(playerId));
		if (!controller)
			return null;

		return controller.GetPlayingCharacter();
	}

	//------------------------------------------------------------------------------------------------
	//! Named objectives may include AI, props and corpses. Exclude spectator bodies even between owners.
	static bool IsSpectatorEntity(IEntity entity)
	{
		if (!entity)
			return false;
		if (entity.FindComponent(GC_LobbySpectatorBodyComponent))
			return true;
		if (!ChimeraCharacter.Cast(entity))
			return false;

		PlayerManager players = GetGame().GetPlayerManager();
		int playerId = players.GetPlayerIdFromControlledEntity(entity);
		if (playerId <= 0)
			return false;

		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(players.GetPlayerController(playerId));
		return !controller || controller.GetLobbyPlayerState() != GC_ELobbyPlayerState.PLAYING;
	}

	void SetLobbySpectatorState(bool activateCamera)
	{
		SetLobbyPlayerState(GC_ELobbyPlayerState.SPECTATOR);
		if (activateCamera)
			Rpc(RpcDo_EnterLobbySpectatorMode);
		else
			Rpc(RpcDo_LeaveLobbySpectatorMode, true);
	}

	void SetLobbyPlayingState()
	{
		SetLobbyPlayerState(GC_ELobbyPlayerState.PLAYING);
		Rpc(RpcDo_LeaveLobbySpectatorMode, false);
	}

	//------------------------------------------------------------------------------------------------
	//! Called by the accepted authority-side Respawn handler before ForceDeath.
	void MarkKilledFromRespawn(IEntity victim)
	{
		if (Replication.IsServer() && GC_LobbyGameMode.GetGameMode() && m_KilledFromTracker)
			m_KilledFromTracker.MarkRespawn(victim);
	}

	//------------------------------------------------------------------------------------------------
	//! Wait until the current native damage event has notified its subscribers.
	//! The terminal capture covers deletion without a preceding damage event.
	void SendKilledFromDeath(IEntity victim, IEntity killer)
	{
		if (!Replication.IsServer() || !GC_LobbyGameMode.GetGameMode())
			return;
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager || manager.SpectatesTeammatesOnly())
			return;

		// A retained impact already outranks the fallback. The pending tracker
		// can still replace it when the fatal damage notification arrives.
		GC_KilledFromSnapshot terminal = m_KilledFromSnapshot;
		if (!terminal && m_KilledFromTracker)
			terminal = m_KilledFromTracker.GetSnapshot();
		if (!terminal)
		{
			terminal = new GC_KilledFromSnapshot();
			terminal.CaptureDeathFallback(victim, killer);
		}
		// Spectator possession stops the controller's current tracker before the
		// native fatal hit has finished notifying damage subscribers. Transfer it
		// to this publication so the muzzle and impact are captured before teardown.
		GC_KilledFromDamageTracker deathTracker = m_KilledFromTracker;
		m_KilledFromTracker = null;
		if (deathTracker)
			m_aPendingKilledFromTrackers.Insert(deathTracker);
		GetGame().GetCallqueue().CallLater(PublishKilledFromDeath, 0, false, terminal, deathTracker, m_iKilledFromLife);
	}

	//------------------------------------------------------------------------------------------------
	protected void PublishKilledFromDeath(GC_KilledFromSnapshot terminal, GC_KilledFromDamageTracker deathTracker, int life)
	{
		GC_KilledFromSnapshot impact;
		if (deathTracker)
		{
			impact = deathTracker.GetSnapshot();
			deathTracker.Destroy();
			m_aPendingKilledFromTrackers.RemoveItem(deathTracker);
		}
		// Release the old life's subscription even if the player has respawned
		// or the mode changed while this publication was queued.
		if (!Replication.IsServer() || !GC_LobbyGameMode.GetGameMode() || life != m_iKilledFromLife)
			return;
		if (!impact)
			impact = m_KilledFromSnapshot;
		if (!impact)
			impact = terminal;
		m_KilledFromSnapshot = impact;
		SendKilledFromSnapshot(impact);
	}

	//------------------------------------------------------------------------------------------------
	//! Authority-to-owner publication of one complete captured event.
	void SendKilledFromSnapshot(GC_KilledFromSnapshot snapshot)
	{
		if (!Replication.IsServer() || !GC_LobbyGameMode.GetGameMode() || !snapshot)
		{
			PrintFormat("GC | Killed From | event=snapshot-send result=rejected server=%1 player=%2 snapshot=%3", Replication.IsServer(), GetPlayerId(), snapshot, level: LogLevel.WARNING);
			return;
		}

		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager || manager.SpectatesTeammatesOnly())
			return;
		CancelKilledFromSend();
		string data = GC_KilledFromSnapshot.Serialize(snapshot);
		if (data.IsEmpty())
		{
			PrintFormat("GC | Killed From | event=snapshot-send result=invalid-size player=%1 bytes=%2", GetPlayerId(), data.Length(), level: LogLevel.WARNING);
			return;
		}
		m_iKilledFromSendSequence++;
		m_sOutgoingKilledFromSnapshot = data;
		SendKilledFromPart(m_iKilledFromSendSequence, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void CancelKilledFromSend()
	{
		GetGame().GetCallqueue().Remove(SendKilledFromPart);
		m_sOutgoingKilledFromSnapshot = string.Empty;
	}

	//------------------------------------------------------------------------------------------------
	//! Keep a large loadout from occupying the reliable channel in one simulation step.
	protected void SendKilledFromPart(int sequence, int part)
	{
		if (sequence != m_iKilledFromSendSequence || m_sOutgoingKilledFromSnapshot.IsEmpty())
			return;
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		PlayerManager players = GetGame().GetPlayerManager();
		if (!Replication.IsServer() || !GC_LobbyGameMode.GetGameMode() || !manager || manager.SpectatesTeammatesOnly()
			|| !players.IsPlayerConnected(GetPlayerId()) || players.GetPlayerController(GetPlayerId()) != this)
		{
			CancelKilledFromSend();
			return;
		}
		int bytes = m_sOutgoingKilledFromSnapshot.Length();
		int partCount = (bytes + KILLED_FROM_PART_BYTES - 1) / KILLED_FROM_PART_BYTES;
		int offset = part * KILLED_FROM_PART_BYTES;
		Rpc(RpcDo_SetKilledFromSnapshotPart, sequence, part, partCount, m_sOutgoingKilledFromSnapshot.Substring(offset, Math.Min(KILLED_FROM_PART_BYTES, bytes - offset)));
		if (part + 1 < partCount)
		{
			GetGame().GetCallqueue().CallLater(SendKilledFromPart, 25, false, sequence, part + 1);
			return;
		}
		m_sOutgoingKilledFromSnapshot = string.Empty;
		PrintFormat("GC | Killed From | event=snapshot-send player=%1 sequence=%2 bytes=%3 parts=%4", GetPlayerId(), sequence, bytes, partCount);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_SetKilledFromSnapshotPart(int sequence, int part, int partCount, string data)
	{
		if (!GC_LobbyGameMode.GetGameMode() || GetGame().GetPlayerController() != this)
			return;
		if (sequence < m_iKilledFromReceiveSequence || partCount < 1 || partCount > KILLED_FROM_MAX_PARTS || data.Length() > KILLED_FROM_PART_BYTES)
			return;
		if (part == 0 && sequence > m_iKilledFromReceiveSequence)
		{
			m_sPendingKilledFromSnapshot = string.Empty;
			m_iKilledFromReceiveSequence = sequence;
			m_iKilledFromNextPart = 0;
			m_iKilledFromPartCount = partCount;
		}
		if (sequence != m_iKilledFromReceiveSequence || part != m_iKilledFromNextPart || partCount != m_iKilledFromPartCount || part >= partCount)
			return;
		m_sPendingKilledFromSnapshot += data;
		m_iKilledFromNextPart++;
		if (m_iKilledFromNextPart != partCount)
			return;

		GC_KilledFromSnapshot authoritativeSnapshot = GC_KilledFromSnapshot.Deserialize(m_sPendingKilledFromSnapshot);
		m_sPendingKilledFromSnapshot = string.Empty;
		if (!authoritativeSnapshot)
		{
			Print("GC | Killed From | event=snapshot-receive result=invalid", LogLevel.ERROR);
			return;
		}
		m_KilledFromSnapshot = authoritativeSnapshot;
		PrintFormat("GC | Killed From | event=snapshot-receive player=%1 sequence=%2 snapshot={%3}", GetPlayerId(), sequence, m_KilledFromSnapshot.GetDebugReport());
		if (m_SpectatorMarkerOverlay)
			m_SpectatorMarkerOverlay.SetKilledFromSnapshot(m_KilledFromSnapshot);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_EnterLobbySpectatorMode()
	{
		if (!GC_LobbyGameMode.GetGameMode() || GetGame().GetPlayerController() != this)
			return;

		SetLobbyPlayerState(GC_ELobbyPlayerState.SPECTATOR);
		m_bSpectatorPresentationRequested = true;
		ApplyLobbyRadio();
		m_iEditorManagerAttachAttempts = 0;
		AttachEditorManager();
		ReconcileSpectatorPresentation();
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_LeaveLobbySpectatorMode(bool remainsSpectator)
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!mode || GetGame().GetPlayerController() != this)
			return;

		m_bSpectatorPresentationRequested = false;

		if (remainsSpectator)
		{
			// The reliable possession RPC may arrive before the replicated POSTGAME state.
			GC_LobbyPlayerController.Cast(this).GC_RememberSpectatorView();
			SetLobbyPlayerState(GC_ELobbyPlayerState.SPECTATOR);
		}
		else
		{
			SetLobbyPlayerState(GC_ELobbyPlayerState.PLAYING);
			m_KilledFromSnapshot = null;
			m_sPendingKilledFromSnapshot = string.Empty;
			m_iKilledFromNextPart = -1;
		}

		DestroySpectatorCamera();

		// Possession has succeeded on authority. Return the owner to gameplay
		// only in the active match; lobby and briefing remain browsable.
		if (!remainsSpectator)
			CloseRosterAfterPossession(mode);
	}

	//------------------------------------------------------------------------------------------------
	protected void CloseRosterAfterPossession(GC_LobbyGameMode mode)
	{
		if (!mode || mode.GetState() != SCR_EGameModeState.GAME || GetGame().GetPlayerController() != this)
			return;

		MenuManager menus = GetGame().GetMenuManager();
		if (!menus)
			return;
		GC_Lobby_SlottingMenu roster = GC_Lobby_SlottingMenu.Cast(menus.FindMenuByPreset(ChimeraMenuPreset.GC_Lobby_SlottingMenu));
		if (roster && !roster.IsJoinSelection())
			roster.Close();
	}

	protected SCR_CharacterControllerComponent m_GC_EligibilityLife;

	protected void GC_BindEligibilityLife(IEntity body)
	{
		if (m_GC_EligibilityLife)
			m_GC_EligibilityLife.m_OnLifeStateChanged.Remove(GC_EligibilityLifeChanged);
		m_GC_EligibilityLife = null;
		if (body)
			m_GC_EligibilityLife = SCR_CharacterControllerComponent.Cast(body.FindComponent(SCR_CharacterControllerComponent));
		if (m_GC_EligibilityLife)
			m_GC_EligibilityLife.m_OnLifeStateChanged.Insert(GC_EligibilityLifeChanged);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_EligibilityLifeChanged(ECharacterLifeState previousState, ECharacterLifeState newState, bool isJIP, SCR_CharacterControllerComponent controller)
	{
		if (controller != m_GC_EligibilityLife)
			return;
		GC_MissionStatsComponent stats = GC_MissionStatsComponent.GetInstance();
		if (stats)
			stats.RefreshMovement(GetPlayerId());
		GC_QueueBodyEligibility();
	}

	//------------------------------------------------------------------------------------------------
	void GC_QueueBodyEligibility()
	{
		GetGame().GetCallqueue().Remove(GC_RefreshBodyEligibility);
		GetGame().GetCallqueue().CallLater(GC_RefreshBodyEligibility, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_RefreshBodyEligibility()
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!mode || !Replication.IsServer() || GetGame().GetPlayerManager().GetPlayerController(GetPlayerId()) != this)
			return;
		if (mode.GetJip())
			mode.GetJip().Refresh(GetPlayerId());
	}

	//------------------------------------------------------------------------------------------------
	override void OnControlledEntityChanged(IEntity from, IEntity to)
	{
		GC_LobbyPlayerController.Cast(this).GC_RememberDebriefSeat(from, to);
		// A new character starts a new life; null and spectator transfers retain
		// the previous view until spectator activation succeeds, in either RPC order.
		if (to && !to.FindComponent(GC_LobbySpectatorBodyComponent))
		{
			m_bLastCharacterViewValid = false;
			m_vSpectatorBodyPosition = vector.Zero;
		}
		else if (from && !from.FindComponent(GC_LobbySpectatorBodyComponent) && ChimeraCharacter.Cast(from))
			m_vSpectatorBodyPosition = from.GetOrigin() + "0 1 0";

		GC_LobbyPlayerController.Cast(this).GC_StopRadioListening();
		StopLobbyVoice();
		BindSpectatorInventory(null);
		if (Replication.IsServer() && from && from != to && from.FindComponent(GC_LobbySpectatorBodyComponent))
		{
			SCR_VoNComponent mic = SCR_VoNComponent.Cast(from.FindComponent(SCR_VoNComponent));
			if (mic)
				mic.GRAY_DisableSpectator();
		}
		StopKilledFromTracking(true);
		super.OnControlledEntityChanged(from, to);
		if (Replication.IsServer() && GC_LobbyGameMode.GetGameMode())
		{
			GC_BindEligibilityLife(to);
			GC_QueueBodyEligibility();
		}
		GC_MissionStatsComponent stats = GC_MissionStatsComponent.GetInstance();
		if (stats && Replication.IsServer())
			stats.OnPlayerCharacterChanged(GetPlayerId(), to);
		GC_LobbyManager radioManager = GC_LobbyManager.GetManager();
		if (Replication.IsServer() && radioManager)
		{
			radioManager.RefreshPlayerRadio(GetPlayerId());
			radioManager.GC_EnrollRoleGear(GC_LobbyPlayerController.Cast(this));
		}
		ApplyLobbyRadio();
		StartKilledFromTracking(to);

		// Camera and menu presentation exists only on the owning client. The same
		// controller class also exists on dedicated servers and remote proxies.
		if (GetGame().GetPlayerController() != this)
			return;

		if (!GC_LobbyGameMode.GetGameMode())
		{
			m_bLastCharacterViewValid = false;
			ShutdownLobbyPresentation();
			return;
		}

		BindLobbyVoiceActivity(to);
		GC_LobbyPlayerController.Cast(this).GC_ReconcileDebriefView();
		if (to && !to.FindComponent(GC_LobbySpectatorBodyComponent))
			CloseRosterAfterPossession(GC_LobbyGameMode.GetGameMode());

		AttachEditorManager();
		ReconcileSpectatorPresentation();
	}

	protected void StartKilledFromTracking(IEntity entity)
	{
		if (!GC_LobbyGameMode.GetGameMode() || GetPlayerId() <= 0)
			return;

		if (m_KilledFromTracker)
		{
			PrintFormat("GC | Killed From | event=tracker-request result=ignored reason=already-tracking player=%1 entity=%2", GetPlayerId(), entity);
			return;
		}
		if (!Replication.IsServer())
			return;
		if (!entity)
		{
			PrintFormat("GC | Killed From | event=tracker-request result=ignored reason=no-controlled-entity player=%1", GetPlayerId());
			return;
		}
		if (entity.FindComponent(GC_LobbySpectatorBodyComponent))
		{
			PrintFormat("GC | Killed From | event=tracker-request result=ignored reason=spectator-body player=%1 entity=%2 retainedSnapshot=%3", GetPlayerId(), entity, m_KilledFromSnapshot != null);
			return;
		}

		m_KilledFromSnapshot = null;
		m_sPendingKilledFromSnapshot = string.Empty;
		m_iKilledFromNextPart = -1;
		CancelKilledFromSend();
		m_iKilledFromLife++;
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager && manager.SpectatesTeammatesOnly())
			return;
		m_KilledFromTracker = new GC_KilledFromDamageTracker();
		if (!m_KilledFromTracker.Start(entity))
		{
			m_KilledFromTracker = null;
			PrintFormat("GC | Killed From | event=tracker-request result=failed player=%1 entity=%2", GetPlayerId(), entity, level: LogLevel.WARNING);
		}
	}

	protected void StopKilledFromTracking(bool retainSnapshot)
	{
		if (!m_KilledFromTracker)
			return;

		if (retainSnapshot)
			m_KilledFromSnapshot = m_KilledFromTracker.GetSnapshot();

		m_KilledFromTracker.Destroy();
		m_KilledFromTracker = null;
	}

	protected void AttachEditorManager()
	{
		if (!GC_LobbyGameMode.GetGameMode() || m_EditorManager || GetGame().GetPlayerController() != this)
			return;

		m_EditorManager = SCR_EditorManagerEntity.GetInstance();
		if (m_EditorManager)
		{
			GetGame().GetCallqueue().Remove(AttachEditorManager);
			m_EditorManager.GetOnOpened().Insert(OnEditorOpened);
			m_EditorManager.GetOnClosed().Insert(OnEditorClosed);
			if (m_EditorManager.IsOpened())
				OnEditorOpened();
			return;
		}

		m_iEditorManagerAttachAttempts++;
		if (m_iEditorManagerAttachAttempts < EDITOR_MANAGER_ATTACH_RETRIES)
		{
			GetGame().GetCallqueue().Remove(AttachEditorManager);
			GetGame().GetCallqueue().CallLater(AttachEditorManager, 250);
		}
	}

	protected void OnEditorOpened()
	{
		m_bEditorOpen = true;
		GetGame().GetCallqueue().Remove(ReconcileSpectatorPresentation);
		if (m_SpectatorCamera || m_SpectatorMenu || m_SpectatorMarkerOverlay)
		{
			DestroySpectatorCamera();
			PrintFormat("GC | Spectator | presentation suspended while Game Master is open: player=%1", GetPlayerId());
		}
	}

	protected void OnEditorClosed()
	{
		m_bEditorOpen = false;
		// The editor camera and temporary possession can settle at the end of the
		// close callback. Reconcile on the following frame against the controller's
		// authoritative current entity and the retained spectator presentation intent.
		GetGame().GetCallqueue().Remove(ReconcileSpectatorPresentation);
		GetGame().GetCallqueue().CallLater(ReconcileSpectatorPresentation, 0, false, vector.Zero, vector.Zero, vector.Zero);
	}

	//------------------------------------------------------------------------------------------------
	//! Native menu handling may release character controls when its pause state changes.
	override protected void UpdateControls()
	{
		bool wasPaused = m_bIsPaused;
		super.UpdateControls();
		IEntity body = GetControlledEntity();
		if (wasPaused == m_bIsPaused || !body)
			return;
		GC_LobbySpectatorBodyComponent spectator = GC_LobbySpectatorBodyComponent.Cast(body.FindComponent(GC_LobbySpectatorBodyComponent));
		if (spectator)
			spectator.DisableCharacterControls();
	}

	//------------------------------------------------------------------------------------------------
	//! Menu teardown can restore the possessed body's camera. Reconcile afterward.
	void GC_ReturnToGameView()
	{
		GetGame().GetCallqueue().Remove(GC_RestoreGameView);
		GetGame().GetCallqueue().CallLater(GC_RestoreGameView, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_RestoreGameView()
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!mode || GetGame().GetPlayerController() != this
			|| !GC_LobbyPhase.IsAtOrAfter(mode.GetState(), SCR_EGameModeState.GAME))
			return;

		IEntity body = GetControlledEntity();
		if (!body || !body.FindComponent(GC_LobbySpectatorBodyComponent)
			|| GetLobbyPlayerState() != GC_ELobbyPlayerState.SPECTATOR)
			return;

		GC_LobbyPlayerController.Cast(this).GC_CloseDebriefView();
		// POSTGAME ends automatic spectator presentation; explicit Game navigation
		// may resume it without changing possession or the authoritative phase.
		m_bSpectatorPresentationRequested = true;
		ReconcileSpectatorPresentation();
	}

	//------------------------------------------------------------------------------------------------
	protected void ReconcileSpectatorPresentation(vector position = vector.Zero, vector forward = vector.Zero, vector up = vector.Zero)
	{
		if (!GC_LobbyGameMode.GetGameMode() || !m_bSpectatorPresentationRequested)
		{
			DestroySpectatorCamera();
			return;
		}

		if (m_bEditorOpen || (m_EditorManager && m_EditorManager.IsOpened()))
		{
			DestroySpectatorCamera();
			return;
		}

		IEntity controlledEntity = GetControlledEntity();
		if (controlledEntity && controlledEntity.FindComponent(GC_LobbySpectatorBodyComponent))
		{
			CreateSpectatorCamera(position, forward, up);
			return;
		}

		if (m_SpectatorCamera || m_SpectatorMenu || m_SpectatorMarkerOverlay)
		{
			DestroySpectatorCamera();
			PrintFormat("GC | Spectator | presentation suspended after control transfer: player=%1", GetPlayerId());
		}
	}

	//! Keep the last casualty position when a body streams out or is cleaned up.
	protected vector GetSpectatorBodyPosition(GC_LobbyManager manager)
	{
		GC_Slot slot = manager.GetSlotByPlayerId(GetPlayerId());
		if (slot && slot.IsKIA() && slot.GetEntity())
			m_vSpectatorBodyPosition = slot.GetEntity().GetOrigin() + "0 1 0";
		if (m_vSpectatorBodyPosition != vector.Zero)
			return m_vSpectatorBodyPosition;
		if (m_bLastCharacterViewValid)
			return m_vLastCharacterEyePosition;
		return manager.GetSpectatorMapCenter(1);
	}

	protected void CreateSpectatorCamera(vector position = vector.Zero, vector forward = vector.Zero, vector up = vector.Zero)
	{
		if (m_bEditorOpen || (m_EditorManager && m_EditorManager.IsOpened()))
			return;

		if (GetGame().GetPlayerController() != this)
			return;
		if (!m_SpectatorPreferences)
		{
			m_SpectatorPreferences = new GC_SpectatorPreferences();
			m_SpectatorPreferences.Load();
		}

		CameraManager cameraManager = GetGame().GetCameraManager();
		if (m_SpectatorCamera)
		{
			if (cameraManager)
				cameraManager.SetCamera(m_SpectatorCamera);
			SetBaseHUDVisible(m_SpectatorPreferences.m_bInterface);
			CreateSpectatorMenu();
			CreateSpectatorMarkerOverlay();
			return;
		}

		Resource cameraResource = Resource.Load(SPECTATOR_CAMERA_PREFAB);
		if (!cameraResource)
		{
			PrintFormat("GC | Spectator | manual camera prefab unavailable: %1", SPECTATOR_CAMERA_PREFAB, level: LogLevel.ERROR);
			return;
		}

		EntitySpawnParams spawnParams = new EntitySpawnParams();
		spawnParams.TransformMode = ETransformMode.WORLD;
		IEntity controlledEntity = GetControlledEntity();
		if (controlledEntity)
			controlledEntity.GetWorldTransform(spawnParams.Transform);
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager.SpectatesTeammatesOnly())
		{
			// Start at the casualty, including when the previous network camera was deleted.
			vector facing = "0 -25 0";
			if (m_bLastCharacterViewValid)
			{
				vector lastAngles = m_vLastCharacterViewDirection.VectorToAngles();
				facing[0] = lastAngles[0];
			}
			Math3D.AnglesToMatrix(facing, spawnParams.Transform);
			spawnParams.Transform[3] = GetSpectatorBodyPosition(manager);
		}
		else if (forward.LengthSq() > 0.5 && up.LengthSq() > 0.5)
		{
			// Initialize native movement/inertia components at the recovered view;
			// relocating a newly activated camera can otherwise impart velocity.
			Math3D.DirectionAndUpMatrix(forward, up, spawnParams.Transform);
			spawnParams.Transform[3] = position;
		}
		else if (m_bLastCharacterViewValid)
		{
			// Rebuild yaw/pitch from direction: never inherit lean or camera roll.
			vector angles = m_vLastCharacterViewDirection.VectorToAngles();
			angles[2] = 0;
			Math3D.AnglesToMatrix(angles, spawnParams.Transform);
			spawnParams.Transform[3] = m_vLastCharacterEyePosition;
		}
		else
		{
			Math3D.AnglesToMatrix("0 -45 0", spawnParams.Transform);
			spawnParams.Transform[3] = manager.GetSpectatorMapCenter();
		}

		IEntity cameraEntity = GetGame().SpawnEntityPrefabLocal(cameraResource, GetWorld(), spawnParams);
		m_SpectatorCamera = GC_SpectatorManualCamera.Cast(cameraEntity);
		if (!m_SpectatorCamera)
		{
			PrintFormat("GC | Spectator | manual camera spawn failed: player=%1", GetPlayerId(), level: LogLevel.ERROR);
			if (cameraEntity)
				delete cameraEntity;
			return;
		}

		if (!cameraManager)
			cameraManager = GetGame().GetCameraManager();
		if (!cameraManager)
		{
			PrintFormat("GC | Spectator | camera manager unavailable: player=%1", GetPlayerId(), level: LogLevel.ERROR);
			DestroySpectatorCamera();
			return;
		}

		if (manager.SpectatesTeammatesOnly())
			m_SpectatorCamera.SetBodyView(spawnParams.Transform);
		cameraManager.SetCamera(m_SpectatorCamera);
		if (cameraManager.CurrentCamera() != m_SpectatorCamera)
		{
			PrintFormat("GC | Spectator | manual camera activation failed: player=%1", GetPlayerId(), level: LogLevel.ERROR);
			DestroySpectatorCamera();
			return;
		}

		m_bSpectatorNightModeEnabled = m_SpectatorPreferences.m_bNightMode && m_SpectatorCamera.SetSpectatorNightModeEnabled(true);

		bool newView = forward.LengthSq() <= 0.5 || up.LengthSq() <= 0.5;
		m_bLastCharacterViewValid = false;
		SetBaseHUDVisible(m_SpectatorPreferences.m_bInterface);
		CreateSpectatorMenu();
		CreateSpectatorMarkerOverlay();
		RegisterSpectatorCameraActions();
		GC_LobbyPlayerController.Cast(this).GC_StartSpectatorBodyFollow();
		if (newView || manager.SpectatesTeammatesOnly())
			GC_LobbyPlayerController.Cast(this).GC_RequestSpectatorPlayerPosition(0);
		PrintFormat("GC | Spectator | manual camera entered: player=%1", GetPlayerId());
	}

	protected void DestroySpectatorCamera()
	{
		GC_LobbyPlayerController.Cast(this).GC_StopSpectatorBodyFollow();
		GetGame().GetCallqueue().Remove(GC_RestoreSpectatorCameraAfterTargetLoss);
		UnregisterSpectatorCameraActions();
		DestroySpectatorMarkerOverlay();
		DestroySpectatorMenu();
		SetBaseHUDVisible(true);
		if (!m_SpectatorCamera)
			return;

		GC_SpectatorManualCamera camera = m_SpectatorCamera;
		m_SpectatorCamera = null;
		camera.SetFreeMode();
		camera.Terminate();
		delete camera;
		PrintFormat("GC | Spectator | manual camera left: player=%1", GetPlayerId());
	}

	//------------------------------------------------------------------------------------------------
	//! A native observed-character deletion also removes its local camera child.
	//! Reuse the normal presentation lifecycle after that deletion has completed.
	void GC_OnSpectatorCameraDeleted(GC_SpectatorManualCamera camera, vector position, vector forward, vector up)
	{
		if (!GC_LobbyGameMode.GetGameMode() || GetGame().GetPlayerController() != this
			|| !m_bSpectatorPresentationRequested || (m_SpectatorCamera && m_SpectatorCamera != camera))
			return;
		m_SpectatorCamera = null;
		UnregisterSpectatorCameraActions();
		GetGame().GetCallqueue().Remove(GC_RestoreSpectatorCameraAfterTargetLoss);
		GetGame().GetCallqueue().CallLater(GC_RestoreSpectatorCameraAfterTargetLoss, 0, false, position, forward, up);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_RestoreSpectatorCameraAfterTargetLoss(vector position, vector forward, vector up)
	{
		if (GetGame().GetPlayerController() != this || m_SpectatorCamera)
			return;
		ReconcileSpectatorPresentation(position, forward, up);
	}

	protected void RegisterSpectatorCameraActions()
	{
		if (!m_SpectatorCamera)
			return;

		if (!m_ShoulderCameraAction)
		{
			m_ShoulderCameraAction = new GC_SpectatorCameraContextAction(m_SpectatorCamera, GC_ESpectatorCameraMode.SHOULDER, "SHOULDER CAMERA");
			GC_ContextMenuActionRegistry.Register(m_ShoulderCameraAction);
		}

		if (!m_FollowCameraAction)
		{
			string label = "FOLLOW CAMERA";
			if (GC_LobbyManager.GetManager().SpectatesTeammatesOnly())
				label = "THIRD PERSON";
			m_FollowCameraAction = new GC_SpectatorCameraContextAction(m_SpectatorCamera, GC_ESpectatorCameraMode.FOLLOW, label);
			GC_ContextMenuActionRegistry.Register(m_FollowCameraAction);
		}

		if (!m_MirrorCameraAction)
		{
			m_MirrorCameraAction = new GC_SpectatorCameraContextAction(m_SpectatorCamera, GC_ESpectatorCameraMode.MIRROR, "FIRST PERSON");
			GC_ContextMenuActionRegistry.Register(m_MirrorCameraAction);
		}

		if (!m_NetworkCameraAction)
		{
			m_NetworkCameraAction = new GC_SpectatorCameraContextAction(m_SpectatorCamera, GC_ESpectatorCameraMode.NETWORK, "NETWORK FIRST PERSON");
			GC_ContextMenuActionRegistry.Register(m_NetworkCameraAction);
		}
	}

	protected void UnregisterSpectatorCameraActions()
	{
		if (m_ShoulderCameraAction)
		{
			GC_ContextMenuActionRegistry.Unregister(m_ShoulderCameraAction);
			m_ShoulderCameraAction = null;
		}

		if (m_FollowCameraAction)
		{
			GC_ContextMenuActionRegistry.Unregister(m_FollowCameraAction);
			m_FollowCameraAction = null;
		}

		if (m_MirrorCameraAction)
		{
			GC_ContextMenuActionRegistry.Unregister(m_MirrorCameraAction);
			m_MirrorCameraAction = null;
		}

		if (m_NetworkCameraAction)
		{
			GC_ContextMenuActionRegistry.Unregister(m_NetworkCameraAction);
			m_NetworkCameraAction = null;
		}
	}

	protected void CreateSpectatorMarkerOverlay()
	{
		if (!m_SpectatorCamera || GC_LobbyManager.GetManager().SpectatesTeammatesOnly())
			return;

		if (!m_SpectatorMarkerOverlay)
			m_SpectatorMarkerOverlay = new GC_SpectatorMarkerOverlay();

		if (!m_SpectatorMarkerOverlay.Start(m_fProjectileTraceDuration, m_SpectatorPreferences.m_bTracers, m_KilledFromSnapshot, m_SpectatorPreferences.m_bKilledFrom))
		{
			PrintFormat("GC | Spectator | marker overlay creation failed: player=%1", GetPlayerId(), level: LogLevel.WARNING);
			m_SpectatorMarkerOverlay = null;
		}
		else
		{
			m_SpectatorMarkerOverlay.SetInterfaceVisible(m_SpectatorPreferences.m_bInterface);
			ConnectSpectatorOverlay();
			if (m_KilledFromSnapshot)
				PrintFormat("GC | Killed From | event=overlay-create result=ready player=%1 enabled=%2 snapshot={%3}", GetPlayerId(), m_SpectatorPreferences.m_bKilledFrom, m_KilledFromSnapshot.GetDebugReport());
			else
				PrintFormat("GC | Killed From | event=overlay-create result=ready player=%1 enabled=%2 snapshot=none", GetPlayerId(), m_SpectatorPreferences.m_bKilledFrom);
		}
	}

	protected void CreateSpectatorMenu()
	{
		if (m_SpectatorMenu)
			return;

		MenuManager menuManager = GetGame().GetMenuManager();
		if (!menuManager)
			return;

		// Game navigation restores the spectator HUD once the roster is closed.
		GC_Lobby_SlottingMenu roster = GC_Lobby_SlottingMenu.Cast(menuManager.FindMenuByPreset(ChimeraMenuPreset.GC_Lobby_SlottingMenu));
		if (roster && roster.IsJoinSelection())
			return;

		m_SpectatorMenu = menuManager.OpenMenu(ChimeraMenuPreset.GC_Lobby_SpectatorMenu, 0, true);
		if (!m_SpectatorMenu)
			PrintFormat("GC | Spectator | spectator HUD creation failed: player=%1", GetPlayerId(), level: LogLevel.WARNING);
		else
		{
			GC_Lobby_SpectatorMenu spectatorMenu = GC_Lobby_SpectatorMenu.Cast(m_SpectatorMenu);
			if (spectatorMenu)
			{
				spectatorMenu.SetInterfaceVisible(m_SpectatorPreferences.m_bInterface);
				spectatorMenu.SetNightModeEnabled(m_bSpectatorNightModeEnabled);
				spectatorMenu.SetProjectileTracersEnabled(m_SpectatorPreferences.m_bTracers);
				spectatorMenu.SetKilledFromEnabled(m_SpectatorPreferences.m_bKilledFrom);
				ConnectSpectatorOverlay();
			}
		}
	}

	protected void ConnectSpectatorOverlay()
	{
		if (!m_SpectatorMarkerOverlay)
			return;

		GC_Lobby_SpectatorMenu spectatorMenu = GC_Lobby_SpectatorMenu.Cast(m_SpectatorMenu);
		if (spectatorMenu)
		{
			spectatorMenu.SetMarkerOverlay(m_SpectatorMarkerOverlay);
			spectatorMenu.SetMapProjectileTracer(m_SpectatorMarkerOverlay.GetProjectileTracer());
		}
	}

	GC_SpectatorPreferences GetSpectatorPreferences()
	{
		return m_SpectatorPreferences;
	}

	bool IsSpectatorInterfaceVisible()
	{
		return !m_SpectatorPreferences || m_SpectatorPreferences.m_bInterface;
	}

	void ToggleSpectatorInterface()
	{
		SetSpectatorInterfaceVisible(!IsSpectatorInterfaceVisible());
	}

	void SetSpectatorInterfaceVisible(bool visible)
	{
		if (!m_SpectatorPreferences)
			return;
		m_SpectatorPreferences.m_bInterface = visible;
		m_SpectatorPreferences.Save();
		SetBaseHUDVisible(visible);
		GC_Lobby_SpectatorMenu spectatorMenu = GC_Lobby_SpectatorMenu.Cast(m_SpectatorMenu);
		if (spectatorMenu)
			spectatorMenu.SetInterfaceVisible(visible);
		if (m_SpectatorMarkerOverlay)
			m_SpectatorMarkerOverlay.SetInterfaceVisible(visible);
		if (!visible)
			GC_ContextMenuComponent.Close();
	}

	//! The marker, tracer, and killed-from overlay is authored outside the menu
	//! hierarchy, so menu focus must suspend it explicitly.
	void SetSpectatorMenuFocused(bool focused)
	{
		if (m_SpectatorMarkerOverlay)
			m_SpectatorMarkerOverlay.SetInterfaceVisible(focused && m_SpectatorPreferences.m_bInterface);
	}

	bool IsSpectatorNightModeEnabled()
	{
		return m_bSpectatorNightModeEnabled;
	}

	void ToggleSpectatorNightMode()
	{
		SetSpectatorNightModeEnabled(!m_bSpectatorNightModeEnabled);
	}

	void SetSpectatorNightModeEnabled(bool enabled)
	{
		if (!m_SpectatorPreferences)
			return;
		bool changed = m_bSpectatorNightModeEnabled != enabled;
		if (m_SpectatorCamera && !m_SpectatorCamera.SetSpectatorNightModeEnabled(enabled))
			enabled = false;

		changed = changed && m_bSpectatorNightModeEnabled != enabled;
		m_bSpectatorNightModeEnabled = enabled;
		if (changed)
		{
			m_SpectatorPreferences.m_bNightMode = enabled;
			m_SpectatorPreferences.Save();
			SCR_UISoundEntity.SoundEvent("SOUND_E_TOGGLE_FLASHLIGHT");
		}

		GC_Lobby_SpectatorMenu spectatorMenu = GC_Lobby_SpectatorMenu.Cast(m_SpectatorMenu);
		if (spectatorMenu)
			spectatorMenu.SetNightModeEnabled(enabled);
	}

	bool AreSpectatorProjectileTracersEnabled()
	{
		return m_SpectatorPreferences && m_SpectatorPreferences.m_bTracers;
	}

	void ToggleSpectatorProjectileTracers()
	{
		SetSpectatorProjectileTracersEnabled(!AreSpectatorProjectileTracersEnabled());
	}

	void SetSpectatorProjectileTracersEnabled(bool enabled)
	{
		if (!m_SpectatorPreferences)
			return;
		m_SpectatorPreferences.m_bTracers = enabled;
		m_SpectatorPreferences.Save();
		GC_Lobby_SpectatorMenu spectatorMenu = GC_Lobby_SpectatorMenu.Cast(m_SpectatorMenu);
		if (spectatorMenu)
			spectatorMenu.SetProjectileTracersEnabled(enabled);
		if (m_SpectatorMarkerOverlay)
			m_SpectatorMarkerOverlay.SetProjectileTracersEnabled(enabled);
	}

	bool IsSpectatorKilledFromEnabled()
	{
		return m_SpectatorPreferences && m_SpectatorPreferences.m_bKilledFrom;
	}

	void ToggleSpectatorKilledFrom()
	{
		SetSpectatorKilledFromEnabled(!IsSpectatorKilledFromEnabled());
	}

	void SetSpectatorKilledFromEnabled(bool enabled)
	{
		if (!m_SpectatorPreferences)
			return;
		m_SpectatorPreferences.m_bKilledFrom = enabled;
		m_SpectatorPreferences.Save();
		PrintFormat("GC | Killed From | event=toggle player=%1 enabled=%2 snapshot=%3 menuReady=%4 overlayReady=%5", GetPlayerId(), enabled, m_KilledFromSnapshot != null, m_SpectatorMenu != null, m_SpectatorMarkerOverlay != null);
		GC_Lobby_SpectatorMenu spectatorMenu = GC_Lobby_SpectatorMenu.Cast(m_SpectatorMenu);
		if (spectatorMenu)
			spectatorMenu.SetKilledFromEnabled(enabled);
		if (m_SpectatorMarkerOverlay)
			m_SpectatorMarkerOverlay.SetKilledFromEnabled(enabled);
	}

	protected void SetBaseHUDVisible(bool visible)
	{
		SCR_HUDManagerComponent hudManager = SCR_HUDManagerComponent.GetHUDManager();
		if (hudManager)
			hudManager.SetVisible(visible);
	}

	protected void DestroySpectatorMenu()
	{
		if (!m_SpectatorMenu)
			return;

		MenuManager menuManager = GetGame().GetMenuManager();
		if (menuManager)
			menuManager.CloseMenu(m_SpectatorMenu);

		m_SpectatorMenu = null;
	}

	protected void DestroySpectatorMarkerOverlay()
	{
		if (!m_SpectatorMarkerOverlay)
			return;

		GC_Lobby_SpectatorMenu spectatorMenu = GC_Lobby_SpectatorMenu.Cast(m_SpectatorMenu);
		if (spectatorMenu)
		{
			spectatorMenu.SetMarkerOverlay(null);
			spectatorMenu.SetMapProjectileTracer(null);
		}
		PrintFormat("GC | Killed From | event=overlay-destroy player=%1 enabled=%2 snapshotRetained=%3", GetPlayerId(), m_SpectatorPreferences.m_bKilledFrom, m_KilledFromSnapshot != null);
		m_SpectatorMarkerOverlay.Destroy();
		m_SpectatorMarkerOverlay = null;
	}

	protected void SetLobbyPlayerState(GC_ELobbyPlayerState state)
	{
		if (m_eLobbyPlayerState == state)
			return;

		m_eLobbyPlayerState = state;
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (Replication.IsServer() && mode && mode.GetBoundaries())
			mode.GetBoundaries().Observe(GetPlayerId());
	}
}
