//! Lobby bypasses the deploy menu that normally clears the death filter.
class GC_LobbyNoiseFilterEffect : SCR_NoiseFilterEffect
{
	protected static const ResourceName AUDIO_VARIABLES = "{A60F08955792B575}Sounds/_SharedData/Variables/GlobalVariables.conf";

	//------------------------------------------------------------------------------------------------
	override protected void DisplayControlledEntityChanged(IEntity from, IEntity to)
	{
		// Let vanilla release the previous damage listener and bind the new one first.
		super.DisplayControlledEntityChanged(from, to);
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

		SetHearingState(state);
		if (to)
			ScheduleHearingChecks(to);
	}

	//------------------------------------------------------------------------------------------------
	//! The camera is active now, including when re-entering spectator without changing bodies.
	static void OnSpectatorMenuOpened()
	{
		IEntity body = SCR_PlayerController.GetLocalControlledEntity();
		if (!GC_LobbyGameMode.GetGameMode() || !body || !body.FindComponent(GC_LobbySpectatorBodyComponent))
			return;

		float before = AudioSystem.GetVariableValue("CharacterLifeState", AUDIO_VARIABLES);
		bool written = SetHearingState(ECharacterLifeState.ALIVE);
		float after = AudioSystem.GetVariableValue("CharacterLifeState", AUDIO_VARIABLES);
		LogLevel severity = LogLevel.NORMAL;
		if (!written || after != ECharacterLifeState.ALIVE)
			severity = LogLevel.WARNING;

		PrintFormat("GC | Hearing | player=%1 event=spectator-menu-open CharacterLifeState before=%2 after=%3 written=%4",
			SCR_PlayerController.GetLocalPlayerId(), before, after, written, level: severity);
		ScheduleHearingChecks(body);
	}

	//------------------------------------------------------------------------------------------------
	protected static void ScheduleHearingChecks(IEntity body)
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		GetGame().GetCallqueue().Remove(CheckHearing);
		GetGame().GetCallqueue().CallLater(CheckHearing, 250, false, mode, body);
		GetGame().GetCallqueue().CallLater(CheckHearing, 2000, false, mode, body);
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
	protected static void CheckHearing(GC_LobbyGameMode mode, IEntity body)
	{
		if (!CanRestoreHearing(mode, body))
			return;

		if (AudioSystem.GetVariableValue("CharacterLifeState", AUDIO_VARIABLES) != ECharacterLifeState.ALIVE)
			SetHearingState(ECharacterLifeState.ALIVE);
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
			SetHearingState(ECharacterLifeState.INCAPACITATED);
			GetGame().GetCallqueue().CallLater(CheckHearing, 50, false, mode, body);
		}
		else
			SetHearingState(ECharacterLifeState.ALIVE);

		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected static bool SetHearingState(ECharacterLifeState state)
	{
		return AudioSystem.SetVariableByName("CharacterLifeState", state, AUDIO_VARIABLES);
	}
}
