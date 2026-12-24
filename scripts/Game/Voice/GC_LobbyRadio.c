//! GC Lobby transport helpers. Room selection remains owned by GC_LobbyManager.
class GC_LobbyRadio
{
	static const ResourceName PREFAB = GRAY_SpectatorVoice.RADIO;
	static const int ADMIN = 0;
	static const int CHAT = 1;
	static const int FACTION = 2;
	static const int GLOBAL_FREQUENCY = 1;
	// Slider starts at 1. Reserve both upper endpoints outside room allocation.
	static const int ADMIN_FREQUENCY = 999999998;
	static const int INACTIVE_FREQUENCY = 999999999;

	static BaseRadioComponent FindRadio(IEntity body)
	{
		if (!body || !body.FindComponent(GC_LobbySpectatorBodyComponent))
			return null;

		SCR_VoNComponent voice = SCR_VoNComponent.Cast(body.FindComponent(SCR_VoNComponent));
		if (!voice)
			return null;

		// A field radio override can leave only dial zero. Never authorize
		// broadcasts on a device that cannot be tuned to all three rooms.
		BaseRadioComponent radio = voice.GRAY_SpectatorRadio();
		if (!radio || radio.TransceiversCount() <= FACTION)
			return null;
		return radio;
	}
}
