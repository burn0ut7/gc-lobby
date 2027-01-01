//! Local display choices only. Mission restrictions and temporary UI state never change this file.
class GC_SpectatorPreferences
{
	protected static const string PATH = "$profile:GCLobbySpectator.json";

	bool m_bInterface = true;
	bool m_bNightMode;
	bool m_bTracers;
	bool m_bKilledFrom;
	bool m_bOutlines;
	bool m_bEventLog;
	bool m_bWorldHealth;

	void Load()
	{
		if (!FileIO.FileExists(PATH))
			return;

		JsonLoadContext json = new JsonLoadContext(false);
		if (!json.LoadFromFile(PATH))
		{
			Print("GC | Spectator | Unable to load local preferences", LogLevel.WARNING);
			return;
		}
		json.ReadValue("interfaceVisible", m_bInterface);
		json.ReadValue("nightMode", m_bNightMode);
		json.ReadValue("projectileTracers", m_bTracers);
		json.ReadValue("killedFrom", m_bKilledFrom);
		json.ReadValue("outlines", m_bOutlines);
		json.ReadValue("eventLog", m_bEventLog);
		json.ReadValue("worldHealth", m_bWorldHealth);
	}

	void Save()
	{
		JsonSaveContext json = new JsonSaveContext();
		json.WriteValue("interfaceVisible", m_bInterface);
		json.WriteValue("nightMode", m_bNightMode);
		json.WriteValue("projectileTracers", m_bTracers);
		json.WriteValue("killedFrom", m_bKilledFrom);
		json.WriteValue("outlines", m_bOutlines);
		json.WriteValue("eventLog", m_bEventLog);
		json.WriteValue("worldHealth", m_bWorldHealth);
		if (!json.SaveToFile(PATH))
			Print("GC | Spectator | Unable to save local preferences", LogLevel.WARNING);
	}
}
