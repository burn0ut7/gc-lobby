modded class SCR_VoNComponent : VoNComponent
{
	protected bool m_bGC_LobbyCaptureActive;

	//------------------------------------------------------------------------------------------------
	//! Explicit Lobby VON boundary; never changes normal game capture or social mute.
	bool GC_SetLobbyCapture(bool requested, int playerId)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager)
			return false;
		bool allowed = requested;
		PlayerController controller = GetGame().GetPlayerManager().GetPlayerController(playerId);
		IEntity body;
		if (controller)
			body = controller.GetControlledEntity();
		if (!body)
			return false;
		VoNComponent capture = VoNComponent.Cast(body.FindComponent(VoNComponent));
		if (body.FindComponent(GC_LobbySpectatorBodyComponent))
			capture = VoNComponent.Cast(body.FindComponent(GC_SpectatorTransmitVoNComponent));
		if (capture != this)
			return false;
		if (body.FindComponent(GC_LobbySpectatorBodyComponent))
			allowed = requested && manager.CanTransmitLobbyVoice(playerId);
		if (allowed == m_bGC_LobbyCaptureActive)
			return m_bGC_LobbyCaptureActive;
		if (allowed)
			m_bGC_LobbyCaptureActive = SetCapture(true);
		else
			GC_EndLobbyCapture();
		return m_bGC_LobbyCaptureActive;
	}

	//------------------------------------------------------------------------------------------------
	//! Release only capture explicitly acquired through the Lobby VON entry point.
	void GC_EndLobbyCapture()
	{
		if (m_bGC_LobbyCaptureActive)
			SetCapture(false);
		m_bGC_LobbyCaptureActive = false;
	}

	//------------------------------------------------------------------------------------------------
	override protected event void OnVoNUsed(int senderId)
	{
		super.OnVoNUsed(senderId);
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager)
			manager.ObserveLobbyVoiceTransmission(senderId);
	}
}
