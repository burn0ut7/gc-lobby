#ifdef WORKBENCH
//! The engine rejects duplicate peers before creating a lobby player controller.
//! Mirror the stock launchers' enabled-profile numbering for this launch only.
class GC_PeerNames
{
	protected ref map<PeerConfig, string> m_Original = new map<PeerConfig, string>();
	protected ref map<PeerConfig, string> m_Launch = new map<PeerConfig, string>();

	//------------------------------------------------------------------------------------------------
	static GC_PeerNames Prepare(array<ref PeerConfig> peers, int delay)
	{
		if (!peers || peers.Count() < 2 || !GetGame() || !GC_LobbyGameMode.Cast(GetGame().GetGameMode()))
			return null;

		GC_PeerNames names = new GC_PeerNames();
		names.Apply(peers);
		if (names.m_Original.IsEmpty())
			return null;

		thread RestoreAfterLaunch(names, delay);
		return names;
	}

	//------------------------------------------------------------------------------------------------
	protected string BaseName()
	{
		string name;
		PlayerController controller = GetGame().GetPlayerController();
		if (controller && GetGame().GetPlayerManager())
			name = GetGame().GetPlayerManager().GetPlayerName(controller.GetPlayerId());
		if (name.IsEmpty())
			name = SteamName();

		name.TrimInPlace();
		if (name.IsEmpty() || name.Contains("\"") || name.Contains("\\") || name.Contains("\r") || name.Contains("\n"))
			return "Player";

		return name;
	}

	//------------------------------------------------------------------------------------------------
	//! Edit mode has no player. Steam's local display name avoids using a Windows
	//! login or an online cache that may still contain a previous test alias.
	protected string SteamName()
	{
		string helper, profile;
		if (!Workbench.GetAbsolutePath("$GlobalConflictsLobbyDev:external/workbench/PeerName.js", helper) || !FileIO.FileExists(helper))
			return string.Empty;
		if (!Workbench.GetAbsolutePath("$profile:", profile))
			return string.Empty;

		string file = string.Format("GC_PeerName_%1_%2.txt", System.GetUnixTime(), Math.RandomInt(0, 1000000));
		ProcessHandle process = Workbench.RunProcess("wscript.exe //B //nologo //E:JScript \"" + helper + "\" \"" + profile + "/" + file + "\"");
		if (!process)
			return string.Empty;

		Workbench.WaitProcess(process, 1500);
		if (Workbench.IsRunningProcess(process))
			Workbench.KillProcess(process);
		else
			Workbench.FinishProcess(process);
		string path = "$profile:" + file;
		string name;
		if (!FileIO.FileExists(path))
			return string.Empty;

		FileHandle input = FileIO.OpenFile(path, FileMode.READ);
		if (input)
		{
			input.ReadLine(name);
			input.Close();
			FileIO.DeleteFile(path);
		}
		return name;
	}

	//------------------------------------------------------------------------------------------------
	protected void Apply(array<ref PeerConfig> peers)
	{
		int index;
		string name;
		foreach (PeerConfig peer : peers)
		{
			if (!peer.Enabled)
				continue;

			index++;
			if (index == 1 || !peer.RplAutoJoin)
				continue;

			string args = peer.Params;
			args.ToLower();
			if (args.Contains("-username"))
				continue;

			if (name.IsEmpty())
				name = BaseName();

			m_Original.Set(peer, peer.Params);
			peer.Params += string.Format(" -userName \"%1 (%2)\"", name, index);
			m_Launch.Set(peer, peer.Params);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected static void RestoreAfterLaunch(GC_PeerNames names, int delay)
	{
		ref GC_PeerNames keepAlive = names;
		Sleep(delay);
		keepAlive.Restore();
	}

	//------------------------------------------------------------------------------------------------
	void Restore()
	{
		foreach (PeerConfig peer, string args : m_Original)
		{
			if (peer && peer.Params == m_Launch.Get(peer))
				peer.Params = args;
		}
		m_Original.Clear();
		m_Launch.Clear();
	}
}

//! The stock tool constructs the CLI immediately before launching its clients.
//! Registering a second launcher duplicates menu items and splits saved settings.
[BaseContainerProps()]
modded class DedicatedServerPluginCLI_Server
{
	//------------------------------------------------------------------------------------------------
	override bool GetCLI(out string outParam, WorldEditorAPI api)
	{
		if (!super.GetCLI(outParam, api))
			return false;

		string current;
		api.GetWorldPath(current);
		if (m_World && current != m_World && !current.EndsWith(":" + m_World.GetPath()))
			return true;

		WorldEditor editor = Workbench.GetModule(WorldEditor);
		if (!editor || !GetGame() || !GC_LobbyGameMode.Cast(GetGame().GetGameMode()))
			return true;

		SCR_DedicatedServerPlugin plugin = SCR_DedicatedServerPlugin.Cast(editor.GetPlugin(SCR_DedicatedServerPlugin));
		if (!plugin)
			return true;

		// The stock plugin has no getter for its protected peer list. Read it only
		// for its own active local-server configuration and fail closed on API changes.
		typename type = plugin.Type();
		bool runPeers;
		DedicatedServerPluginCLI config;
		array<ref PeerConfig> peers;
		for (int i, count = type.GetVariableCount(); i < count; i++)
		{
			string field = type.GetVariableName(i);
			if (field == "m_Config")
				type.GetVariableValue(plugin, i, config);
			else if (field == "m_bRunPeers")
				type.GetVariableValue(plugin, i, runPeers);
			else if (field == "m_aPeersConfig")
				type.GetVariableValue(plugin, i, peers);
		}

		if (config == this && runPeers)
			GC_PeerNames.Prepare(peers, 1);
		return true;
	}
}

[WorkbenchPluginAttribute(name: "GC Peer Names", wbModules: { "WorldEditor" })]
class GC_PeerNameEvents : WorldEditorPlugin
{
	protected ref GC_PeerNames m_Pending;

	//------------------------------------------------------------------------------------------------
	override void OnGameModeStarted(string worldName, string gameMode, bool playFromCameraPos, vector cameraPosition, vector cameraAngles)
	{
		if (gameMode != "Server localhost + PeerTool")
			return;

		WorldEditor editor = Workbench.GetModule(WorldEditor);
		if (!editor)
			return;

		PeerPlugin plugin = PeerPlugin.Cast(editor.GetPlugin(PeerPlugin));
		if (plugin)
			m_Pending = GC_PeerNames.Prepare(plugin.PeersWindows, plugin.launchDelay * 1000 + 100);
	}

	//------------------------------------------------------------------------------------------------
	override void OnGameModeEnded()
	{
		if (m_Pending)
			m_Pending.Restore();
		m_Pending = null;
	}
}
#endif
