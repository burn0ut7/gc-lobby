//! GC Lobby-owned controller transport; clients cannot choose the requesting player.
modded class GC_LobbyPlayerController
{
	ref ScriptInvoker m_GC_OnBoundaryResult = new ScriptInvoker();
	protected bool m_bGC_BoundaryMap;
	protected ref GC_CountdownAudio m_GC_AnnouncementAudio = new GC_CountdownAudio();
	protected Widget m_GC_AnnouncementHud;
	protected float m_fGC_AnnouncementDeadline;
	protected string m_sGC_AnnouncementTitle;
	protected string m_sGC_DisplayedTitle;
	protected int m_iGC_SoundedEnding = -1;
	protected bool m_bGC_AnnouncementSent;
	protected float m_fGC_AnnouncementSentDeadline;
	protected string m_sGC_AnnouncementSentTitle;
	protected int m_iGC_AnnouncementDisplayed = -1;

	//------------------------------------------------------------------------------------------------
	void GC_RequestMissionEnding(int revision, int result, string faction, string message, int seconds, int requestId)
	{
		if (GetGame().GetPlayerController() != this || !GC_LobbyGameMode.GetGameMode())
			return;
		if (Replication.IsServer())
			GC_RpcAskMissionEnding(revision, result, faction, message, seconds, requestId);
		else
			Rpc(GC_RpcAskMissionEnding, revision, result, faction, message, seconds, requestId);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcAskMissionEnding(int revision, int result, string faction, string message, int seconds, int requestId)
	{
		if (!Replication.IsServer())
			return;
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		string outcome, snapshot;
		if (mode && mode.GetBoundaryAdmin())
		{
			outcome = mode.GetBoundaryAdmin().ExecuteEnding(GetPlayerId(), revision, result, faction, message, seconds);
			snapshot = mode.GetBoundaryAdmin().Snapshot(GetPlayerId());
		}
		else
		{
			outcome = "Mission controls unavailable in this mode.";
			GC_AdminActionLogger.Log(GetPlayerId(), "mission-ending", "", "rejected-inactive-mode");
		}
		if (GetGame().GetPlayerController() == this)
			GC_RpcDoBoundaryResult(requestId, outcome, snapshot);
		else
			Rpc(GC_RpcDoBoundaryResult, requestId, outcome, snapshot);
	}

	//------------------------------------------------------------------------------------------------
	void GC_RequestBoundary(string action, string key, string title, int seconds, array<string> factions, int requestId)
	{
		if (GetGame().GetPlayerController() != this || !GC_LobbyGameMode.GetGameMode())
			return;
		if (Replication.IsServer())
			GC_RpcAskBoundary(action, key, title, seconds, factions, requestId);
		else
			Rpc(GC_RpcAskBoundary, action, key, title, seconds, factions, requestId);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcAskBoundary(string action, string key, string title, int seconds, array<string> factions, int requestId)
	{
		if (!Replication.IsServer())
			return;
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		string result, snapshot;
		if (mode && mode.GetBoundaryAdmin())
		{
			result = mode.GetBoundaryAdmin().Execute(GetPlayerId(), action, key, title, seconds, factions);
			snapshot = mode.GetBoundaryAdmin().Snapshot(GetPlayerId());
		}
		else
		{
			result = "Boundary controls unavailable in this mode.";
			GC_AdminActionLogger.Log(GetPlayerId(), "boundary-" + action, key, "rejected-inactive-mode");
		}
		if (GetGame().GetPlayerController() == this)
			GC_RpcDoBoundaryResult(requestId, result, snapshot);
		else
			Rpc(GC_RpcDoBoundaryResult, requestId, result, snapshot);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDoBoundaryResult(int requestId, string result, string snapshot)
	{
		if (GetGame().GetPlayerController() == this && GC_LobbyGameMode.GetGameMode())
			m_GC_OnBoundaryResult.Invoke(requestId, result, snapshot);
	}

	//------------------------------------------------------------------------------------------------
	void GC_SetBoundaryMap(bool visible)
	{
		if (Replication.IsServer())
			m_bGC_BoundaryMap = visible && SCR_Global.IsAdmin(GetPlayerId());
	}

	//------------------------------------------------------------------------------------------------
	bool GC_ShowBoundaryMap()
	{
		return m_bGC_BoundaryMap && SCR_Global.IsAdmin(GetPlayerId());
	}

	//------------------------------------------------------------------------------------------------
	void GC_SendAnnouncement(string title, float seconds)
	{
		if (!Replication.IsServer())
			return;
		float deadline;
		if (seconds > 0)
			deadline = GetGame().GetWorld().GetWorldTime() * 0.001 + seconds;
		if (m_bGC_AnnouncementSent && Math.AbsFloat(deadline - m_fGC_AnnouncementSentDeadline) < 0.05 && title == m_sGC_AnnouncementSentTitle)
			return;
		m_bGC_AnnouncementSent = true;
		m_fGC_AnnouncementSentDeadline = deadline;
		m_sGC_AnnouncementSentTitle = title;
		ChimeraWorld world = GetGame().GetWorld();
		if (GetGame().GetPlayerController() == this)
			GC_RpcDoAnnouncement(title, seconds, world.GetServerTimestamp());
		else
			Rpc(GC_RpcDoAnnouncement, title, seconds, world.GetServerTimestamp());
	}

	//------------------------------------------------------------------------------------------------
	bool GC_AnnouncementActive()
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		float now = GetGame().GetWorld().GetWorldTime();
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		return mode && mode.GetState() == SCR_EGameModeState.GAME
			&& (now < m_fGC_AnnouncementDeadline || (manager && manager.GetEndingRemaining() > 0));
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDoAnnouncement(string title, float seconds, WorldTimestamp sentAt)
	{
		if (GetGame().GetPlayerController() != this || !GC_LobbyGameMode.GetGameMode())
			return;
		ChimeraWorld world = GetGame().GetWorld();
		seconds = Math.Max(0, seconds - Math.Max(0, world.GetServerTimestamp().DiffSeconds(sentAt)));
		m_sGC_AnnouncementTitle = title;
		m_fGC_AnnouncementDeadline = world.GetWorldTime() + seconds * 1000;
		GC_RefreshAnnouncement();
	}

	void GC_EnsureEndingHud(GC_LobbyManager manager)
	{
		if (!m_GC_AnnouncementHud && manager && manager.GetEndingRemaining() > 0)
			GC_RefreshAnnouncement();
	}

	protected void GC_RefreshAnnouncement()
	{
		if (GetGame().GetPlayerController() != this || !GC_AnnouncementActive())
		{
			GC_CloseAnnouncement();
			return;
		}
		if (!m_GC_AnnouncementHud)
		{
			m_GC_AnnouncementHud = GetGame().GetWorkspace().CreateWidgets("{79C8E2442DF142AB}UI/layouts/Mission/Lobby_StagingCountdown.layout");
			if (!m_GC_AnnouncementHud)
				return;
			m_GC_AnnouncementHud.SetName("LobbyAnnouncementCountdown");
			GC_LobbyManager activeManager = GC_LobbyManager.GetManager();
			if (!activeManager || activeManager.GetEndingRemaining() <= 0)
				GC_AdminMessagePopupComponent.PlayNotificationSound();
			GetGame().GetCallqueue().CallLater(GC_RefreshAnnouncement, 100, true);
		}
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		float ending;
		if (manager)
			ending = manager.GetEndingRemaining();
		string title = m_sGC_AnnouncementTitle;
		float secondsLeft = (m_fGC_AnnouncementDeadline - GetGame().GetWorld().GetWorldTime()) * 0.001;
		if (ending > 0)
		{
			title = manager.GetEndingTitle();
			secondsLeft = ending;
			if (m_iGC_SoundedEnding != manager.GetEndingGeneration())
			{
				m_GC_AnnouncementAudio.Reset();
				m_iGC_SoundedEnding = manager.GetEndingGeneration();
				GC_AdminMessagePopupComponent.PlayNotificationSound("{5414605BC8633ADA}Sounds/UI/Samples/Campaign/UI_Campaign_Deposit_Intel.wav", 0.30);
			}
		}
		if (m_sGC_DisplayedTitle != title)
		{
			TextWidget heading = TextWidget.Cast(m_GC_AnnouncementHud.FindAnyWidget("StagingCountdownTitle"));
			heading.SetText(title);
			m_sGC_DisplayedTitle = title;
		}
		m_GC_AnnouncementAudio.Update(m_GC_AnnouncementHud, secondsLeft);
		int remaining = Math.Ceil(secondsLeft);
		if (remaining != m_iGC_AnnouncementDisplayed)
		{
			m_iGC_AnnouncementDisplayed = remaining;
			GC_UpdateAnnouncementText(remaining);
		}
		float top = 28;
		GC_LobbyFreezeComponent freeze = GC_LobbyFreezeComponent.GetInstance();
		if (GC_LobbyPlayerController.Cast(this).GC_SetupActive() || (freeze && freeze.GetPresentedSeconds(GetPlayerId()) > 0))
			top += 38;
		FrameSlot.SetPos(m_GC_AnnouncementHud.FindAnyWidget("StagingCountdownCard"), 0, top);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_UpdateAnnouncementText(int remaining)
	{
		string seconds = (remaining % 60).ToString();
		if (remaining % 60 < 10)
			seconds = "0" + seconds;
		TextWidget timer = TextWidget.Cast(m_GC_AnnouncementHud.FindAnyWidget("StagingCountdownTime"));
		timer.SetText((remaining / 60).ToString() + ":" + seconds);
		GC_CountdownHud.Fit(m_GC_AnnouncementHud, timer);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_CloseAnnouncement()
	{
		m_GC_AnnouncementAudio.Close(m_GC_AnnouncementHud);
		GetGame().GetCallqueue().Remove(GC_RefreshAnnouncement);
		if (m_GC_AnnouncementHud)
			m_GC_AnnouncementHud.RemoveFromHierarchy();
		m_GC_AnnouncementHud = null;
		m_iGC_AnnouncementDisplayed = -1;
		m_sGC_DisplayedTitle = string.Empty;
	}

	//------------------------------------------------------------------------------------------------
	override void ShutdownLobbyPresentation()
	{
		GC_CloseAnnouncement();
		m_iGC_SoundedEnding = -1;
		m_bGC_BoundaryMap = false;
		m_fGC_AnnouncementDeadline = 0;
		super.ShutdownLobbyPresentation();
	}
}
