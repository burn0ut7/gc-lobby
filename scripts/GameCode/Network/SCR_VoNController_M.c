modded class SCR_VONController
{
	//------------------------------------------------------------------------------------------------
	protected bool GC_IsLobbySpectator()
	{
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetOwner());
		if (!controller || !GC_LobbyManager.GetManager())
			return false;

		IEntity body = controller.GetControlledEntity();
		return body && body.FindComponent(GC_LobbySpectatorBodyComponent);
	}

	//------------------------------------------------------------------------------------------------
	//! Only a successful Lobby permission reply may enter Slider's channel
	//! activation. Native hotkeys and menu cycling use the same overload.
	protected BaseTransceiver m_GCApprovedDial;

	//------------------------------------------------------------------------------------------------
	bool GC_BeginLobbyTransmission(int slot, bool ownsDisable)
	{
		if (!GC_IsLobbySpectator() || !m_VONComp || GetGame().GetPlayerController() != GetOwner())
			return false;
		BaseRadioComponent radio = m_VONComp.GRAY_SpectatorRadio();
		if (!radio || slot < 0 || slot >= radio.TransceiversCount() || !radio.IsPowered())
			return false;

		// Lobby disables the native input context while it owns the PTT keys.
		// Restore only that disable, and only during the synchronous Slider call.
		if (ownsDisable)
			SetVONDisabled(false);
		m_GCApprovedDial = radio.GetTransceiver(slot);
		bool started = GRAY_BeginSpectatorTransmission(slot);
		m_GCApprovedDial = null;
		if (ownsDisable)
			SetVONDisabled(true);

		return started;
	}

	//------------------------------------------------------------------------------------------------
	bool GC_HoldingLobbyTransmission(int slot)
	{
		if (!m_bIsActive || !m_VONComp || !GC_IsLobbySpectator())
			return false;
		BaseRadioComponent radio = m_VONComp.GRAY_SpectatorRadio();
		return radio && radio.IsPowered() && slot >= 0 && slot < radio.TransceiversCount()
			&& m_VONComp.GetTransmitRadio() == radio.GetTransceiver(slot);
	}

	//------------------------------------------------------------------------------------------------
	override protected bool ActivateVON(notnull SCR_VONEntry entry, EVONTransmitType transmitType = EVONTransmitType.NONE)
	{
		if (GC_IsLobbySpectator())
		{
			SCR_VONEntryRadio selected = SCR_VONEntryRadio.Cast(entry);
			if (!m_GCApprovedDial || !selected || selected.GetTransceiver() != m_GCApprovedDial || transmitType != EVONTransmitType.CHANNEL)
				return false;
		}

		return super.ActivateVON(entry, transmitType);
	}

	//------------------------------------------------------------------------------------------------
	override void AddEntry(SCR_VONEntry entry)
	{
		// Slider looks up the issued dial in the native entry list.
		super.AddEntry(entry);
		if (!GC_IsLobbySpectator())
			return;

		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetOwner());
		BaseRadioComponent radio = GC_LobbyRadio.FindRadio(controller.GetControlledEntity());
		SCR_VONEntryRadio selected = SCR_VONEntryRadio.Cast(entry);
		if (radio && selected && selected.GetTransceiver() && selected.GetTransceiver().GetRadio() == radio)
			controller.OnLobbyRadioRegistered(radio);
	}
}
