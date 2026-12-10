modded class GC_LobbyPlayerController
{
	ref ScriptInvoker m_GC_OnVoteChanged = new ScriptInvoker();
	ref array<string> m_aGC_VoteCards = {};
	ref array<int> m_aGC_VoteCounts = {};
	string m_sGC_VoteRound;
	string m_sGC_VoteStatus = "#GC-Vote_Loading";
	int m_iGC_VoteSeconds;
	int m_iGC_VoteSelected = -1;
	int m_iGC_VoteWinner = -1;
	bool m_bGC_VoteClosed;
	protected float m_fGC_LastVoteRequest = -1;
	protected float m_fGC_LastVoteChange = -1;
	protected bool m_bGC_WaitingForBallot;
	protected string m_sGC_PresentedVoteRound;

	bool GC_HasVoteChoices()
	{
		foreach (string card : m_aGC_VoteCards)
		{
			if (!card.IsEmpty())
				return true;
		}
		return false;
	}

	void GC_BeginPostgamePresentation()
	{
		if (m_bGC_WaitingForBallot)
			return;
		m_bGC_WaitingForBallot = true;
		GetGame().GetCallqueue().CallLater(GC_PollInitialBallot, 1000, true);
		GC_PollInitialBallot();
	}

	protected void GC_PollInitialBallot()
	{
		GC_TryOpenPostgameMenu();
		if (m_bGC_WaitingForBallot)
			GC_RequestVoteState();
	}

	protected void GC_TryOpenPostgameMenu()
	{
		if (!m_bGC_WaitingForBallot)
			return;
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		MenuManager menus = GetGame().GetMenuManager();
		if (mode && mode.GetState() == SCR_EGameModeState.POSTGAME && !GetGame().GetPlayerController())
			return;
		if (mode && mode.GetState() == SCR_EGameModeState.POSTGAME && GetGame().GetPlayerController() == this)
		{
			if (!menus || m_sGC_VoteRound.IsEmpty())
				return;

			// The server sends counts only for a populated ballot. Its cards can render as they arrive.
			ChimeraMenuPreset preset = ChimeraMenuPreset.GC_Lobby_DebriefMenu;
			if (!m_bGC_VoteClosed && !m_aGC_VoteCounts.IsEmpty() && m_sGC_PresentedVoteRound != m_sGC_VoteRound)
				preset = ChimeraMenuPreset.GC_Lobby_VotingMenu;
			else if (menus.FindMenuByPreset(ChimeraMenuPreset.GC_Lobby_VotingMenu))
				preset = ChimeraMenuPreset.GC_Lobby_VotingMenu;

			if (!menus.FindMenuByPreset(preset) && !menus.OpenMenu(preset, 0, true))
				return;
			if (preset == ChimeraMenuPreset.GC_Lobby_VotingMenu)
				m_sGC_PresentedVoteRound = m_sGC_VoteRound;
		}
		m_bGC_WaitingForBallot = false;
		GetGame().GetCallqueue().Remove(GC_PollInitialBallot);
	}

	//------------------------------------------------------------------------------------------------
	void GC_RequestVoteState()
	{
		if (GetGame().GetPlayerController() != this)
			return;
		string knownRound;
		if (!m_aGC_VoteCounts.IsEmpty() && m_aGC_VoteCards.Count() == m_aGC_VoteCounts.Count())
			knownRound = m_sGC_VoteRound;
		Rpc(GC_RpcAsk_Vote, knownRound, -1);
	}

	//------------------------------------------------------------------------------------------------
	void GC_VoteForMission(int choice)
	{
		if (GetGame().GetPlayerController() == this)
			Rpc(GC_RpcAsk_Vote, m_sGC_VoteRound, choice);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcAsk_Vote(string round, int choice)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!Replication.IsServer() || !manager || manager.GetLobbyPhase() != SCR_EGameModeState.POSTGAME
			|| !manager.GC_GetMissionVote() || round.Length() > 36 || choice < -1 || choice > 5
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
		if (Replication.IsServer())
			Rpc(GC_RpcDo_VoteCard, round, index, row);
	}

	//------------------------------------------------------------------------------------------------
	void GC_SendVoteState(string round, string status, int seconds, array<int> counts, int selected, int winner, bool closed)
	{
		if (Replication.IsServer())
			Rpc(GC_RpcDo_VoteState, round, status, seconds, counts, selected, winner, closed);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDo_VoteCard(string round, int index, string row)
	{
		if (GetGame().GetPlayerController() != this || !GC_LobbyGameMode.GetGameMode()
			|| round != m_sGC_VoteRound || index < 0 || index >= 6)
			return;
		while (m_aGC_VoteCards.Count() <= index)
			m_aGC_VoteCards.Insert("");
		m_aGC_VoteCards[index] = row;
		m_GC_OnVoteChanged.Invoke();
		GC_TryOpenPostgameMenu();
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDo_VoteState(string round, string status, int seconds, array<int> counts, int selected, int winner, bool closed)
	{
		if (GetGame().GetPlayerController() != this || !GC_LobbyGameMode.GetGameMode())
			return;
		if (round != m_sGC_VoteRound)
			m_aGC_VoteCards.Clear();
		m_sGC_VoteRound = round;
		m_sGC_VoteStatus = status;
		m_iGC_VoteSeconds = seconds;
		m_aGC_VoteCounts.Copy(counts);
		m_iGC_VoteSelected = selected;
		m_iGC_VoteWinner = winner;
		m_bGC_VoteClosed = closed;
		m_GC_OnVoteChanged.Invoke();
		GC_TryOpenPostgameMenu();
	}

	//------------------------------------------------------------------------------------------------
	override void ShutdownLobbyPresentation()
	{
		m_bGC_WaitingForBallot = false;
		if (GetGame())
			GetGame().GetCallqueue().Remove(GC_PollInitialBallot);
		m_aGC_VoteCards.Clear();
		m_aGC_VoteCounts.Clear();
		m_sGC_VoteRound = string.Empty;
		m_sGC_PresentedVoteRound = string.Empty;
		super.ShutdownLobbyPresentation();
	}
}
