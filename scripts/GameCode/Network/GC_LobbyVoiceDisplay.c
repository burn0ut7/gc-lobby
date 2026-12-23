// The native display has no per-radio opt-out. Filter before it allocates a
// receiver row or activates the outgoing badge. VON events still reach Lobby.
modded class SCR_VonDisplay
{
	protected bool GC_IsLobbyVoiceRadio(BaseTransceiver dial)
	{
		if (!dial || !m_PlayerController || !GC_LobbyManager.GetManager())
			return false;

		BaseRadioComponent radio = dial.GetRadio();
		return radio && radio == GC_LobbyRadio.FindRadio(m_PlayerController.GetControlledEntity());
	}

	override void OnCapture(BaseTransceiver transmitter)
	{
		if (!GC_IsLobbyVoiceRadio(transmitter))
			super.OnCapture(transmitter);
	}

	override void OnReceive(int playerId, bool isSenderEditor, BaseTransceiver receiver, int frequency, float quality)
	{
		if (isSenderEditor || !GC_IsLobbyVoiceRadio(receiver))
			super.OnReceive(playerId, isSenderEditor, receiver, frequency, quality);
	}
}
