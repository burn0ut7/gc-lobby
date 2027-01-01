modded class GC_LobbyPlayerController
{
	ref ScriptInvoker m_GC_OnVoteChanged = new ScriptInvoker();
	ref array<string> m_aGC_VoteCards = {};
	ref array<int> m_aGC_VoteCounts = {};
	string m_sGC_VoteRound;
	string m_sGC_VoteStatus = "#GC-Vote_Loading";
	protected WorldTimestamp m_GC_VoteDeadline;
	protected int m_iGC_VoteRevision = -1;
	protected int m_iGC_MenuAttempts;
	int m_iGC_VoteSelected = -1;
	int m_iGC_VoteWinner = -1;
	bool m_bGC_VoteClosed;
	protected float m_fGC_LastVoteRequest = -1;
	protected float m_fGC_LastVoteChange = -1;

	bool GC_HasVoteChoices()
	{
		foreach (string card : m_aGC_VoteCards)
		{
			if (!card.IsEmpty())
				return true;
		}
		return false;
	}

	override protected void OnOwnershipChanged(bool changing, bool becameOwner)
	{
		super.OnOwnershipChanged(changing, becameOwner);
		if (changing)
			return;
		GetGame().GetCallqueue().Remove(GC_VoteOwnerReady);
		if (becameOwner)
			GetGame().GetCallqueue().CallLater(GC_VoteOwnerReady, 0);
		else
		{
			GetGame().GetCallqueue().Remove(GC_TryOpenPostgameMenu);
			GC_LobbyPlayerController.Cast(this).GC_CloseDebriefView();
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_VoteOwnerReady()
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (mode && mode.GetState() == SCR_EGameModeState.POSTGAME && GetGame().GetPlayerController() == this)
			GC_BeginPostgamePresentation();
	}

	//------------------------------------------------------------------------------------------------
	void GC_BeginPostgamePresentation()
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!mode || mode.GetState() != SCR_EGameModeState.POSTGAME || GetGame().GetPlayerController() != this)
			return;
		GC_LobbyPlayerController.Cast(this).GC_BeginReport();
		GC_LobbyPlayerController.Cast(this).GC_OpenDebriefView();
		m_iGC_MenuAttempts = 0;
		GC_TryOpenPostgameMenu();
		if (m_sGC_VoteRound.IsEmpty())
			GC_RequestVoteState();
	}

	//------------------------------------------------------------------------------------------------
	int GC_VoteSeconds()
	{
		if (!m_GC_VoteDeadline || m_bGC_VoteClosed)
			return 0;
		ChimeraWorld world = GetGame().GetWorld();
		return Math.Max(0, Math.Ceil(m_GC_VoteDeadline.DiffSeconds(world.GetServerTimestamp())));
	}

	//------------------------------------------------------------------------------------------------
	void GC_ReceiveVoteCounts(string round, int revision, array<int> counts)
	{
		if (m_bGC_VoteClosed || round != m_sGC_VoteRound || revision <= m_iGC_VoteRevision)
			return;
		m_iGC_VoteRevision = revision;
		m_aGC_VoteCounts.Copy(counts);
		m_GC_OnVoteChanged.Invoke();
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_TryOpenPostgameMenu()
	{
		GetGame().GetCallqueue().Remove(GC_TryOpenPostgameMenu);
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!mode || mode.GetState() != SCR_EGameModeState.POSTGAME || GetGame().GetPlayerController() != this)
			return;

		// Ballot delivery only updates the header. Opening the ballot is always a player choice.
		MenuManager menus = GetGame().GetMenuManager();
		if (menus && (menus.FindMenuByPreset(ChimeraMenuPreset.GC_Lobby_DebriefMenu)
			|| menus.FindMenuByPreset(ChimeraMenuPreset.GC_Lobby_VotingMenu)
			|| menus.OpenMenu(ChimeraMenuPreset.GC_Lobby_DebriefMenu, 0, true)))
			return;
		// Native menu teardown can overlap the phase change.
		if (++m_iGC_MenuAttempts <= 5)
			GetGame().GetCallqueue().CallLater(GC_TryOpenPostgameMenu, 100);
	}

	//------------------------------------------------------------------------------------------------
	void GC_RequestVoteState()
	{
		if (GetGame().GetPlayerController() != this)
			return;
		string knownRound;
		if (!m_aGC_VoteCounts.IsEmpty() && m_aGC_VoteCards.Count() == m_aGC_VoteCounts.Count() - 2)
			knownRound = m_sGC_VoteRound;
		if (Replication.IsServer())
			GC_RpcAsk_Vote(knownRound, -1);
		else
			Rpc(GC_RpcAsk_Vote, knownRound, -1);
	}

	//------------------------------------------------------------------------------------------------
	void GC_VoteForMission(int choice)
	{
		if (GetGame().GetPlayerController() != this || GC_VoteSeconds() <= 0)
			return;
		if (Replication.IsServer())
			GC_RpcAsk_Vote(m_sGC_VoteRound, choice);
		else
			Rpc(GC_RpcAsk_Vote, m_sGC_VoteRound, choice);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcAsk_Vote(string round, int choice)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!Replication.IsServer() || !manager || manager.GetLobbyPhase() != SCR_EGameModeState.POSTGAME
			|| !manager.GC_GetMissionVote() || round.Length() > 36 || choice < -1 || choice > GC_MissionVote.MAX_MISSIONS + 1
			|| GetGame().GetPlayerManager().GetPlayerController(GetPlayerId()) != this)
			return;
		float now = GetGame().GetWorld().GetWorldTime() * 0.001;
		if (choice >= 0)
		{
			if (now - m_fGC_LastVoteChange < 0.2)
				return;
			m_fGC_LastVoteChange = now;
			manager.GC_GetMissionVote().CastVote(this, round, choice);
		}
		else
		{
			if (now - m_fGC_LastVoteRequest < 0.5)
				return;
			m_fGC_LastVoteRequest = now;
		}
		manager.GC_GetMissionVote().Deliver(this, round);
	}

	//------------------------------------------------------------------------------------------------
	void GC_SendVoteCard(string round, int index, string row)
	{
		if (!Replication.IsServer())
			return;
		if (GetGame().GetPlayerController() == this)
			GC_RpcDo_VoteCard(round, index, row);
		else
			Rpc(GC_RpcDo_VoteCard, round, index, row);
	}

	//------------------------------------------------------------------------------------------------
	void GC_SendVoteState(string round, string status, WorldTimestamp deadline, array<int> counts, int selected, int winner, bool closed, int revision)
	{
		if (!Replication.IsServer())
			return;
		if (GetGame().GetPlayerController() == this)
			GC_RpcDo_VoteState(round, status, deadline, counts, selected, winner, closed, revision);
		else
			Rpc(GC_RpcDo_VoteState, round, status, deadline, counts, selected, winner, closed, revision);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDo_VoteCard(string round, int index, string row)
	{
		if (GetGame().GetPlayerController() != this || !GC_LobbyGameMode.GetGameMode()
			|| round != m_sGC_VoteRound || index < 0 || index >= GC_MissionVote.MAX_MISSIONS)
			return;
		while (m_aGC_VoteCards.Count() <= index)
			m_aGC_VoteCards.Insert("");
		m_aGC_VoteCards[index] = row;
		m_GC_OnVoteChanged.Invoke();
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDo_VoteState(string round, string status, WorldTimestamp deadline, array<int> counts, int selected, int winner, bool closed, int revision)
	{
		if (GetGame().GetPlayerController() != this || !GC_LobbyGameMode.GetGameMode())
			return;
		if (round != m_sGC_VoteRound)
		{
			m_aGC_VoteCards.Clear();
			m_iGC_VoteRevision = -1;
		}
		m_sGC_VoteRound = round;
		m_sGC_VoteStatus = status;
		m_GC_VoteDeadline = deadline;
		if (revision >= m_iGC_VoteRevision)
		{
			m_iGC_VoteRevision = revision;
			m_aGC_VoteCounts.Copy(counts);
		}
		m_iGC_VoteSelected = selected;
		m_iGC_VoteWinner = winner;
		m_bGC_VoteClosed = closed;
		m_GC_OnVoteChanged.Invoke();
	}

	//------------------------------------------------------------------------------------------------
	override void ShutdownLobbyPresentation()
	{
		if (GetGame())
		{
			GetGame().GetCallqueue().Remove(GC_VoteOwnerReady);
			GetGame().GetCallqueue().Remove(GC_TryOpenPostgameMenu);
		}
		m_aGC_VoteCards.Clear();
		m_aGC_VoteCounts.Clear();
		m_GC_VoteDeadline = null;
		m_sGC_VoteRound = string.Empty;
		super.ShutdownLobbyPresentation();
	}
}
