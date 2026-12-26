//! Lobby bypasses the deploy menu that normally clears the death filter.
class GC_LobbyNoiseFilterEffect : SCR_NoiseFilterEffect
{
	protected int m_iHearingTicks;
	protected bool m_bCameraSubmerged;
	protected float m_fLastSea;
	protected float m_fLastFreshWater;
	protected float m_fLastAudioState;

	protected static const ResourceName AUDIO_VARIABLES = "{A60F08955792B575}Sounds/_SharedData/Variables/GlobalVariables.conf";

	//------------------------------------------------------------------------------------------------
	override protected void DisplayControlledEntityChanged(IEntity from, IEntity to)
	{
		// Let vanilla release the previous damage listener and bind the new one first.
		super.DisplayControlledEntityChanged(from, to);
		GetGame().GetCallqueue().Remove(ObserveHearing);
		if (!GC_LobbyGameMode.GetGameMode())
			return;

		ECharacterLifeState state = ECharacterLifeState.ALIVE;
		bool spectator = to && to.FindComponent(GC_LobbySpectatorBodyComponent);
		if (!m_bDisplaySuspended && m_pCharacterEntity && !spectator)
		{
			CharacterControllerComponent controller = m_pCharacterEntity.GetCharacterController();
			if (controller)
				state = controller.GetLifeState();
		}

		RplId previous = RplId.Invalid();
		RplId current = RplId.Invalid();
		if (from)
			previous = Replication.FindItemId(from);
		if (to)
			current = Replication.FindItemId(to);

		SetHearingState(state, string.Format("control-change fromRpl=%1 toRpl=%2 spectator=%3 suspended=%4",
			previous, current, spectator, m_bDisplaySuspended));
		if (to)
		{
			ScheduleHearingChecks(to);
			m_iHearingTicks = 0;
			GetGame().GetCallqueue().CallLater(ObserveHearing, 250, true, GC_LobbyGameMode.GetGameMode(), to);
		}
	}

	//------------------------------------------------------------------------------------------------
	override protected void DisplayConsciousnessChanged(bool conscious, bool init = false)
	{
		float before = HearingBeforeCallback();
		super.DisplayConsciousnessChanged(conscious, init);
		LogCallback(string.Format("consciousness conscious=%1 init=%2", conscious, init), before);
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnDamageStateChanged()
	{
		float before = HearingBeforeCallback();
		super.OnDamageStateChanged();
		LogCallback("damage-state", before);
	}

	//------------------------------------------------------------------------------------------------
	override protected void DisplayOnSuspended()
	{
		float before = HearingBeforeCallback();
		super.DisplayOnSuspended();
		LogCallback("suspended", before);
	}

	//------------------------------------------------------------------------------------------------
	override protected void DisplayOnResumed()
	{
		float before = HearingBeforeCallback();
		super.DisplayOnResumed();
		LogCallback("resumed", before);
	}

	//------------------------------------------------------------------------------------------------
	protected float HearingBeforeCallback()
	{
		if (!GC_LobbyGameMode.GetGameMode())
			return -1;

		return AudioSystem.GetVariableValue("CharacterLifeState", AUDIO_VARIABLES);
	}

	//------------------------------------------------------------------------------------------------
	protected void LogCallback(string context, float before)
	{
		if (!GC_LobbyGameMode.GetGameMode())
			return;

		LogSample(string.Format("%1 suspended=%2 before=%3", context, m_bDisplaySuspended, before));
	}

	//------------------------------------------------------------------------------------------------
	//! The camera is active now, including when re-entering spectator without changing bodies.
	static void OnSpectatorMenuOpened()
	{
		IEntity body = SCR_PlayerController.GetLocalControlledEntity();
		if (!GC_LobbyGameMode.GetGameMode() || !body || !body.FindComponent(GC_LobbySpectatorBodyComponent))
			return;

		SetHearingState(ECharacterLifeState.ALIVE, "spectator-menu-open");
		ScheduleHearingChecks(body);
	}

	//------------------------------------------------------------------------------------------------
	protected static void ScheduleHearingChecks(IEntity body)
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		GetGame().GetCallqueue().Remove(CheckHearing);
		GetGame().GetCallqueue().CallLater(CheckHearing, 250, false, mode, body, 250);
		GetGame().GetCallqueue().CallLater(CheckHearing, 2000, false, mode, body, 2000);
	}

	//------------------------------------------------------------------------------------------------
	//! Only clear stale muffling. Vanilla owns the sound of real incapacitation and death.
	protected static bool CanRestoreHearing(GC_LobbyGameMode mode, IEntity body)
	{
		if (!mode || mode != GC_LobbyGameMode.GetGameMode() || !body || body != SCR_PlayerController.GetLocalControlledEntity())
			return false;

		if (body.FindComponent(GC_LobbySpectatorBodyComponent))
			return true;

		ChimeraCharacter character = ChimeraCharacter.Cast(body);
		return character && character.GetCharacterController() && character.GetCharacterController().GetLifeState() == ECharacterLifeState.ALIVE;
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckHearing(GC_LobbyGameMode mode, IEntity body, int delayMs)
	{
		if (!CanRestoreHearing(mode, body))
			return;

		string context = string.Format("recheck delayMs=%1", delayMs);
		if (AudioSystem.GetVariableValue("CharacterLifeState", AUDIO_VARIABLES) != ECharacterLifeState.ALIVE)
			SetHearingState(ECharacterLifeState.ALIVE, context);
		else
			LogSample(context);
	}

	//------------------------------------------------------------------------------------------------
	//! Only the listener can tell when the mixer still sounds muffled despite an ALIVE readback.
	static bool RefreshLocalHearing()
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		IEntity body = SCR_PlayerController.GetLocalControlledEntity();
		if (!CanRestoreHearing(mode, body))
			return false;

		vector camera[4];
		body.GetWorld().GetCurrentCamera(camera);
		if (ChimeraWorldUtils.TryGetWaterSurfaceSimple(body.GetWorld(), camera[3]))
			return false;

		if (AudioSystem.GetVariableValue("CharacterLifeState", AUDIO_VARIABLES) == ECharacterLifeState.ALIVE)
		{
			// Change only the audio input for a short interval, never the character or water state.
			SetHearingState(ECharacterLifeState.INCAPACITATED, "manual-refresh");
			GetGame().GetCallqueue().CallLater(CheckHearing, 50, false, mode, body, 50);
		}
		else
			SetHearingState(ECharacterLifeState.ALIVE, "manual-correction");

		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected static void SetHearingState(ECharacterLifeState state, string context)
	{
		float before = AudioSystem.GetVariableValue("CharacterLifeState", AUDIO_VARIABLES);
		bool written = AudioSystem.SetVariableByName("CharacterLifeState", state, AUDIO_VARIABLES);
		float after = AudioSystem.GetVariableValue("CharacterLifeState", AUDIO_VARIABLES);

		LogLevel severity = LogLevel.NORMAL;
		if (!written || after != state)
			severity = LogLevel.WARNING;

		PrintFormat("GC | Hearing | player=%1 event=%2 CharacterLifeState before=%3 requested=%4 after=%5 written=%6",
			SCR_PlayerController.GetLocalPlayerId(), context, before, state, after, written, level: severity);

		LogSample("reset");
	}

	//------------------------------------------------------------------------------------------------
	//! Compare physical camera immersion with the mixer inputs, including while the HUD is suspended.
	protected void ObserveHearing(GC_LobbyGameMode mode, IEntity body)
	{
		if (!mode || mode != GC_LobbyGameMode.GetGameMode() || !body || body != SCR_PlayerController.GetLocalControlledEntity())
		{
			GetGame().GetCallqueue().Remove(ObserveHearing);
			return;
		}

		vector camera[4];
		body.GetWorld().GetCurrentCamera(camera);
		bool submerged = ChimeraWorldUtils.TryGetWaterSurfaceSimple(body.GetWorld(), camera[3]);
		float sea = AudioSystem.GetVariableValue("GAboveSea", AUDIO_VARIABLES);
		float freshWater = AudioSystem.GetVariableValue("GAboveFreshWater", AUDIO_VARIABLES);
		float audioState = AudioSystem.GetVariableValue("CharacterLifeState", AUDIO_VARIABLES);
		if (m_iHearingTicks > 0 && (submerged != m_bCameraSubmerged || audioState != m_fLastAudioState ||
			(sea < 0) != (m_fLastSea < 0) || (freshWater < 0) != (m_fLastFreshWater < 0)))
		{
			LogSample(string.Format("input-change wasSubmerged=%1 submerged=%2 previousSea=%3 previousFreshWater=%4 previousLife=%5",
				m_bCameraSubmerged, submerged, m_fLastSea, m_fLastFreshWater, m_fLastAudioState));
			m_iHearingTicks = 1;
		}
		else
		{
			m_iHearingTicks++;
			if (m_iHearingTicks == 1 || m_iHearingTicks == 8 || m_iHearingTicks == 40)
				LogSample(string.Format("follow-up tick=%1 submerged=%2", m_iHearingTicks, submerged));
		}

		m_bCameraSubmerged = submerged;
		m_fLastSea = sea;
		m_fLastFreshWater = freshWater;
		m_fLastAudioState = audioState;
	}

	//------------------------------------------------------------------------------------------------
	protected static void LogSample(string context)
	{
		IEntity body = SCR_PlayerController.GetLocalControlledEntity();
		if (!body)
			return;

		int lifeState = -1;
		ChimeraCharacter character = ChimeraCharacter.Cast(body);
		if (character && character.GetCharacterController())
			lifeState = character.GetCharacterController().GetLifeState();

		vector camera[4];
		body.GetWorld().GetCurrentCamera(camera);
		string listener = string.Format("bodyRpl=%1 spectator=%2 lifeState=%3 body=%4 camera=%5",
			Replication.FindItemId(body), body.FindComponent(GC_LobbySpectatorBodyComponent) != null, lifeState, body.GetOrigin(), camera[3]);
		string filter = string.Format("CharacterLifeState=%1 GAboveSea=%2 GAboveFreshWater=%3 Tinnitus=%4",
			AudioSystem.GetVariableValue("CharacterLifeState", AUDIO_VARIABLES), AudioSystem.GetVariableValue("GAboveSea", AUDIO_VARIABLES),
			AudioSystem.GetVariableValue("GAboveFreshWater", AUDIO_VARIABLES), AudioSystem.GetVariableValue("Tinnitus", AUDIO_VARIABLES));
		PrintFormat("GC | Hearing | player=%1 event=%2 %3 %4 GInterior=%5 GRoomSize=%6 SFX=%7 Dialog=%8",
			SCR_PlayerController.GetLocalPlayerId(), context, listener, filter, AudioSystem.GetVariableValue("GInterior", AUDIO_VARIABLES),
			AudioSystem.GetVariableValue("GRoomSize", AUDIO_VARIABLES), AudioSystem.GetMasterVolume(AudioSystem.SFX), AudioSystem.GetMasterVolume(AudioSystem.Dialog));
	}

	//------------------------------------------------------------------------------------------------
	void ~GC_LobbyNoiseFilterEffect()
	{
		if (GetGame())
			GetGame().GetCallqueue().Remove(ObserveHearing);
	}
}
