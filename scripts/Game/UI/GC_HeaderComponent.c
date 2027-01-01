//! Keep the wrapped text below the bar, outside the clipped title frame.
class GC_HeaderTextComponent : SCR_ScriptedWidgetComponent
{
	protected Widget m_wTip;

	override bool OnMouseEnter(Widget w, int x, int y)
	{
		TextWidget line = TextWidget.Cast(w);
		float width, height, textWidth, textHeight;
		line.GetScreenSize(width, height);
		line.GetTextSize(textWidth, textHeight);
		if (textWidth > GetGame().GetWorkspace().DPIUnscale(width) + 1)
		{
			Widget container = w.GetParent();
			if (container.GetName() == "TitleRow")
				container = container.GetParent();
			m_wTip = container.GetParent().FindAnyWidget("MissionTooltip");
			TextWidget.Cast(m_wTip.FindAnyWidget("Message")).SetText(line.GetText());
			m_wTip.SetVisible(true);
		}
		return super.OnMouseEnter(w, x, y);
	}

	override bool OnMouseLeave(Widget w, Widget enterW, int x, int y)
	{
		if (m_wTip)
		{
			m_wTip.SetVisible(false);
			m_wTip = null;
		}
		return super.OnMouseLeave(w, enterW, x, y);
	}
}

class GC_HeaderComponent : SCR_ScriptedWidgetComponent
{
    ref ScriptInvoker<GC_HeaderComponent> m_OnStateChanged = new ScriptInvoker<GC_HeaderComponent>();

    protected const int VIEW_PREVIEW = 0;
    protected const int VIEW_LOBBY = 1;
    protected const int VIEW_BRIEFING = 2;
    protected const int VIEW_GAME = 3;
    protected const int VIEW_DEBRIEF = 4;

    protected ref array<GC_HeaderButtonComponent> m_aButtons = {};
    protected GC_LobbyManager m_LobbyManager;
    protected int m_iActiveState = -1;
    protected bool m_bInitialized;
	protected bool m_bVotingClock;
    protected int m_iManagerCheckAttempts;
	protected SCR_ConfigurableDialogUi m_PhaseDialog;
	protected GC_LobbyPlayerController m_PhaseRequester;
	protected SCR_EGameModeState m_RequestedPhase;

    override void HandlerAttached(Widget w)
    {
        super.HandlerAttached(w);

        if (SCR_Global.IsEditMode())
            return;

        GetGame().GetCallqueue().CallLater(InitializeHeader, 0);
    }

    override void HandlerDeattached(Widget w)
    {
		DismissPhaseDialog();
        GetGame().GetCallqueue().Remove(InitializeHeader);
        GetGame().GetCallqueue().Remove(AttachLobbyManager);
		GetGame().GetCallqueue().Remove(RefreshPhaseClock);

        if (m_LobbyManager)
        {
            m_LobbyManager.m_OnLobbyPhaseChanged.Remove(OnLobbyPhaseChanged);
			m_LobbyManager.m_OnPlayerRoleChanged.Remove(OnPlayerRoleChanged);
			m_LobbyManager.m_OnConnectionCountChanged.Remove(RefreshPlayerCount);
		}

        foreach (GC_HeaderButtonComponent button : m_aButtons)
        {
            if (button)
                button.m_OnClicked.Remove(OnButtonClicked);
        }

        m_aButtons.Clear();
        m_LobbyManager = null;
        m_bInitialized = false;
		m_bVotingClock = false;
        super.HandlerDeattached(w);
    }

    protected void InitializeHeader()
    {
        if (m_bInitialized)
            return;

        m_bInitialized = true;
		SCR_MissionHeader mission = SCR_MissionHeader.Cast(GetGame().GetMissionHeader());
#ifdef WORKBENCH
		if (!mission || mission.m_sName.IsEmpty())
		{
			SCR_MissionHeader saved = GC_MissionMetadataConfig.ReadEditorHeader();
			if (saved)
				mission = saved;
		}
#endif
		UpdateMissionHeader(mission);

        RegisterButton("Mission Preview Button");
        RegisterButton("Lobby Button");
        RegisterButton("Briefing Button");
        RegisterButton("Game Button");
        RegisterButton("Debrief Button");

        AttachLobbyManager();
        RefreshButtonStates();
    }

    protected void AttachLobbyManager()
    {
        if (m_LobbyManager)
            return;

        m_LobbyManager = GC_LobbyManager.GetManager();
        if (!m_LobbyManager)
        {
            if (m_iManagerCheckAttempts++ < 20)
                GetGame().GetCallqueue().CallLater(AttachLobbyManager, 250);

            RefreshButtonStates();
            return;
        }

        m_iManagerCheckAttempts = 0;
        m_LobbyManager.m_OnLobbyPhaseChanged.Insert(OnLobbyPhaseChanged);
		m_LobbyManager.m_OnPlayerRoleChanged.Insert(OnPlayerRoleChanged);
		m_LobbyManager.m_OnConnectionCountChanged.Insert(RefreshPlayerCount);
		RefreshPlayerCount();
		UpdatePhaseClockSchedule();

        if (m_iActiveState < 0)
            m_iActiveState = GetPhaseView(m_LobbyManager.GetLobbyPhase());

        RefreshButtonStates();
    }

	//------------------------------------------------------------------------------------------------
	//! Bind authored information only; editor Play can have no mission header.
	protected void UpdateMissionHeader(SCR_MissionHeader mission)
	{
		TextWidget title = TextWidget.Cast(m_wRoot.FindAnyWidget("TitleText"));
		TextWidget description = TextWidget.Cast(m_wRoot.FindAnyWidget("Description"));
		string missionName;
		string missionDescription;
		string author;
		if (mission)
		{
			missionName = mission.m_sName;
			missionName.TrimInPlace();
			author = mission.m_sAuthor;
			author.TrimInPlace();
			if (!mission.m_sDescription.IsEmpty())
				missionDescription = WidgetManager.Translate(mission.m_sDescription);
		}

		if (title)
		{
			if (missionName.IsEmpty())
				title.SetText("Mission information unavailable");
			else
				title.SetText(missionName);

			UpdateAuthorCredit(title, author);
		}
		if (description)
		{
			description.SetText(missionDescription);
			description.SetVisible(!missionDescription.IsEmpty());
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateAuthorCredit(TextWidget title, string author)
	{
		TextWidget credit = TextWidget.Cast(m_wRoot.FindAnyWidget("MissionAuthor"));
		credit.SetVisible(!author.IsEmpty());
		if (author.IsEmpty())
		{
			LayoutSlot.SetSizeMode(title, LayoutSizeMode.Fill);
			return;
		}

		credit.SetText(" by " + author);
		LayoutSlot.SetSizeMode(title, LayoutSizeMode.Auto);
		LayoutSlot.SetSizeMode(credit, LayoutSizeMode.Auto);
		m_wRoot.Update();
		float width, height, titleWidth, authorWidth;
		title.GetParent().GetScreenSize(width, height);
		title.GetScreenSize(titleWidth, height);
		credit.GetScreenSize(authorWidth, height);
		if (width <= 0 || titleWidth + authorWidth <= width)
			return;

		// Only constrain overflowing rows. Keep short titles at their natural width.
		float reserved = Math.Min(authorWidth, width * 0.4);
		LayoutSlot.SetSizeMode(credit, LayoutSizeMode.Fill);
		if (titleWidth <= width - reserved)
			return;

		LayoutSlot.SetSizeMode(title, LayoutSizeMode.Fill);
		LayoutSlot.SetFillWeight(title, width - reserved);
		LayoutSlot.SetFillWeight(credit, reserved);
	}

	//------------------------------------------------------------------------------------------------
	void UseVotingClock()
	{
		m_bVotingClock = true;
		GetGame().GetCallqueue().Remove(RefreshPhaseClock);
		Widget clock = m_wRoot.FindAnyWidget("PhaseElapsed");
		FrameSlot.SetAnchorMin(clock, 0.5, 0);
		FrameSlot.SetOffsets(clock, 464, 0, 142, -70);
		clock.SetVisible(true);
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdatePhaseClockSchedule()
	{
		GetGame().GetCallqueue().Remove(RefreshPhaseClock);
		if (m_bVotingClock)
			return;
		RefreshPhaseClock();
		if (m_LobbyManager)
			GetGame().GetCallqueue().CallLater(RefreshPhaseClock, 1000, true);
	}

	//------------------------------------------------------------------------------------------------
	protected void RefreshPhaseClock()
	{
		TextWidget clock = TextWidget.Cast(m_wRoot.FindAnyWidget("PhaseElapsed"));
		if (!clock)
			return;
		int elapsed = -1;
		if (m_LobbyManager)
			elapsed = m_LobbyManager.GetPhaseElapsedSeconds();
		clock.SetVisible(elapsed >= 0);
		if (elapsed < 0)
			return;

		int minutes = elapsed / 60;
		int seconds = elapsed % 60;
		clock.SetTextFormat("%1:%2", minutes.ToString(2), seconds.ToString(2));
	}

	//------------------------------------------------------------------------------------------------
	protected void RefreshPlayerCount()
	{
		TextWidget count = TextWidget.Cast(m_wRoot.FindAnyWidget("PlayerCountText"));
		if (count && m_LobbyManager)
			count.SetTextFormat("%1", m_LobbyManager.GetConnectionCount());
	}

    protected void OnPlayerRoleChanged(int playerId)
    {
        PlayerController playerController = GetGame().GetPlayerController();
        int localPlayerId = -1;
        if (playerController)
            localPlayerId = playerController.GetPlayerId();

        if (!playerController || localPlayerId != playerId)
            return;

		if (!IsLocalAdmin())
			DismissPhaseDialog();
        RefreshButtonStates();
    }

    protected void RegisterButton(string buttonName)
    {
        Widget buttonRoot = m_wRoot.FindAnyWidget(buttonName);
        if (!buttonRoot)
        {
            PrintFormat("GC | Header button not found: %1", buttonName);
            return;
        }

        GC_HeaderButtonComponent button = GC_HeaderButtonComponent.Cast(buttonRoot.FindHandler(GC_HeaderButtonComponent));
        if (!button)
        {
            PrintFormat("GC | Header component missing on button: %1", buttonName);
            return;
        }

        m_aButtons.Insert(button);
        button.m_OnClicked.Insert(OnButtonClicked);
    }

    void SetActiveState(int state)
    {
		if (state != m_iActiveState)
			DismissPhaseDialog();
        m_iActiveState = state;
        RefreshButtonStates();
    }

    int GetActiveState()
    {
        return m_iActiveState;
    }

    protected void RefreshButtonStates()
    {
		int phaseView = -1;
		if (m_LobbyManager)
			phaseView = GetPhaseView(m_LobbyManager.GetLobbyPhase());

        foreach (GC_HeaderButtonComponent button : m_aButtons)
        {
            if (!button)
                continue;

			int view = button.GetHeaderState();
			bool selected = view == m_iActiveState;
			bool interactive = IsButtonInteractive(view, selected);
			button.SetHeaderSelection(selected, view == phaseView);
            button.SetHeaderLocked(selected);
            button.SetHeaderEnabled(interactive);

            if (!interactive)
                button.SetHeaderHovered(false);
        }
    }

    protected bool IsButtonInteractive(int view, bool selected)
    {
        if (selected || !m_LobbyManager)
            return false;

        SCR_EGameModeState phase = m_LobbyManager.GetLobbyPhase();
        if (CanNavigateToView(view, phase))
            return true;

        return IsLocalAdmin() && IsNextPhaseView(view, phase);
    }

    protected bool IsLocalAdmin()
    {
		return GC_AdminSession.HasAccess(GetGame().GetPlayerController());
    }

    protected bool CanNavigateToView(int view, SCR_EGameModeState phase)
    {
		if (view == VIEW_DEBRIEF)
			return phase == SCR_EGameModeState.POSTGAME;
		if (view == VIEW_PREVIEW)
			return phase == SCR_EGameModeState.PREGAME;
		if (view == VIEW_LOBBY)
			return GC_LobbyPhase.IsAtOrAfter(phase, SCR_EGameModeState.SLOTTING);
		if (view == VIEW_BRIEFING)
			return GC_LobbyPhase.IsAtOrAfter(phase, SCR_EGameModeState.BRIEFING) && HasLocalPlayerFaction();
		if (view == VIEW_GAME)
			return GC_LobbyPhase.IsAtOrAfter(phase, SCR_EGameModeState.GAME);

		return false;
    }

	protected bool HasLocalPlayerFaction()
	{
		PlayerController playerController = GetGame().GetPlayerController();
		return playerController && m_LobbyManager && m_LobbyManager.GetPlayerFaction(playerController.GetPlayerId());
	}

    protected bool IsNextPhaseView(int view, SCR_EGameModeState phase)
    {
		SCR_EGameModeState next = GC_LobbyPhase.GetNext(phase);
		return GC_LobbyPhase.IsValid(next) && GetPhaseView(next) == view;
    }

    protected int GetPhaseView(SCR_EGameModeState phase)
    {
        switch (phase)
        {
			case SCR_EGameModeState.SLOTTING: return VIEW_LOBBY;
            case SCR_EGameModeState.BRIEFING: return VIEW_BRIEFING;
            case SCR_EGameModeState.GAME: return VIEW_GAME;
            case SCR_EGameModeState.POSTGAME: return VIEW_DEBRIEF;
        }

        return VIEW_PREVIEW;
    }

    protected void OnButtonClicked(SCR_ButtonBaseComponent baseButton)
    {
        GC_HeaderButtonComponent button = GC_HeaderButtonComponent.Cast(baseButton);
        if (!button || !m_LobbyManager || m_LobbyManager != GC_LobbyManager.GetManager() || m_PhaseDialog)
            return;

        int view = button.GetHeaderState();
        bool selected = view == m_iActiveState;
        bool interactive = IsButtonInteractive(view, selected);
        if (!interactive)
            return;

        SCR_EGameModeState phase = m_LobbyManager.GetLobbyPhase();
        if (CanNavigateToView(view, phase))
        {
			PrintFormat("GC | Phase UI | navigation selected: phase=%1 fromView=%2 toView=%3", GC_LobbyManager.GetPhaseName(phase), m_iActiveState, view);
            NavigateToView(view);
            return;
        }

		// Only an admin advancing the session reaches this branch. Navigation above stays immediate.
		GC_LobbyPlayerController requester = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (!requester || SCR_ConfigurableDialogUi.GetCurrentDialog())
			return;

		SCR_EGameModeState target = GC_LobbyPhase.GetNext(phase);
#ifdef WORKBENCH
		AdvancePhase(requester, target);
#else
		m_PhaseDialog = SCR_ConfigurableDialogUi.CreateFromPreset("{82BA6A09514A4119}Configs/UI/GC_PhaseDialogs.conf", GC_LobbyPhase.GetName(target));
		if (!m_PhaseDialog)
			return;

		m_PhaseRequester = requester;
		m_RequestedPhase = target;
		m_PhaseDialog.m_OnConfirm.Insert(ConfirmPhase);
		m_PhaseDialog.m_OnCloseStart.Insert(ClearPhaseDialog);
#endif
    }

	//------------------------------------------------------------------------------------------------
	protected void ConfirmPhase(SCR_ConfigurableDialogUi dialog)
	{
		if (!dialog || dialog != m_PhaseDialog)
			return;

		// Let the native dialog release focus before opening another menu.
		dialog.m_OnCloseStart.Remove(ClearPhaseDialog);
		dialog.m_OnClose.Insert(OnPhaseConfirmed);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnPhaseConfirmed(SCR_ConfigurableDialogUi dialog)
	{
		if (!dialog || dialog != m_PhaseDialog)
			return;

		GC_LobbyPlayerController requester = m_PhaseRequester;
		SCR_EGameModeState target = m_RequestedPhase;
		ClearPhaseDialog(dialog);
		AdvancePhase(requester, target);
	}

	//------------------------------------------------------------------------------------------------
	protected void AdvancePhase(GC_LobbyPlayerController requester, SCR_EGameModeState target)
	{
		if (!requester || requester != GetGame().GetPlayerController() || !IsLocalAdmin())
			return;
		if (!m_LobbyManager || m_LobbyManager != GC_LobbyManager.GetManager() || GC_LobbyPhase.GetNext(m_LobbyManager.GetLobbyPhase()) != target)
			return;

		if (target == SCR_EGameModeState.POSTGAME)
		{
			GC_AdminToolsComponent.OpenEnding();
			return;
		}

		requester.RequestLobbyPhaseAdvance(target);
	}

	//------------------------------------------------------------------------------------------------
	protected void ClearPhaseDialog(SCR_ConfigurableDialogUi dialog)
	{
		if (!dialog || dialog != m_PhaseDialog)
			return;
		dialog.m_OnConfirm.Remove(ConfirmPhase);
		dialog.m_OnCloseStart.Remove(ClearPhaseDialog);
		dialog.m_OnClose.Remove(OnPhaseConfirmed);
		m_PhaseDialog = null;
		m_PhaseRequester = null;
	}

	//------------------------------------------------------------------------------------------------
	protected void DismissPhaseDialog()
	{
		SCR_ConfigurableDialogUi dialog = m_PhaseDialog;
		if (!dialog)
			return;
		ClearPhaseDialog(dialog);
		dialog.Close();
	}

    protected void NavigateToView(int view)
    {
        SetActiveState(view);
        m_OnStateChanged.Invoke(this);

        if (view == VIEW_LOBBY)
            SwitchToLobbyMenu();
        else if (view == VIEW_PREVIEW)
            SwitchToPreviewMenu();
        else if (view == VIEW_BRIEFING)
            SwitchToBriefingMenu();
		else if (view == VIEW_GAME)
		{
			CloseCurrentMenu();
			GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
			if (controller)
				controller.GC_ReturnToGameView();
		}
		else if (view == VIEW_DEBRIEF)
		{
			CloseCurrentMenu();
			GC_LobbyPlayerController local = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
			if (local)
				local.GC_BeginPostgamePresentation();
		}
    }

    protected void OnLobbyPhaseChanged(SCR_EGameModeState phase)
    {
		DismissPhaseDialog();
		UpdatePhaseClockSchedule();
		PrintFormat("GC | Phase UI | replicated phase update: phase=%1 activeView=%2", GC_LobbyManager.GetPhaseName(phase), m_iActiveState);
		// The game mode can keep the roster open during briefing. Each menu
		// sets its own active view when it opens.
		RefreshButtonStates();
    }

    protected void SwitchToPreviewMenu()
    {
        CloseCurrentMenu();
        GetGame().GetCallqueue().CallLater(OpenPreviewMenu, 0);
    }

    protected void SwitchToLobbyMenu()
    {
        CloseCurrentMenu();
        GetGame().GetCallqueue().CallLater(OpenLobbyMenu, 0);
    }

    protected void SwitchToBriefingMenu()
    {
        CloseCurrentMenu();
        GetGame().GetCallqueue().CallLater(OpenBriefingMenu, 0);
    }

    protected void CloseCurrentMenu()
    {
        MenuManager menuManager = GetGame().GetMenuManager();
        if (!menuManager)
            return;

        MenuBase currentMenu = menuManager.GetTopMenu();
        if (currentMenu)
            currentMenu.Close();
    }

    protected void OpenPreviewMenu()
    {
        GC_LobbyManager lobbyManager = GC_LobbyManager.GetManager();
        if (!lobbyManager)
            return;

        SCR_EGameModeState phase = lobbyManager.GetLobbyPhase();
        if (phase != SCR_EGameModeState.PREGAME)
            return;

        GetGame().GetMenuManager().OpenMenu(ChimeraMenuPreset.GC_Lobby_PreviewMenu, 0, true);
    }

    protected void OpenBriefingMenu()
    {
        GC_LobbyManager lobbyManager = GC_LobbyManager.GetManager();
        if (!lobbyManager || !GC_LobbyPhase.IsAtOrAfter(lobbyManager.GetLobbyPhase(), SCR_EGameModeState.BRIEFING))
            return;
		PlayerController playerController = GetGame().GetPlayerController();
		if (!playerController || !lobbyManager.GetPlayerFaction(playerController.GetPlayerId()))
			return;

        GetGame().GetMenuManager().OpenMenu(ChimeraMenuPreset.GC_Lobby_BriefingMenu, 0, true);
    }

    protected void OpenLobbyMenu()
    {
        GC_LobbyManager lobbyManager = GC_LobbyManager.GetManager();
        if (!lobbyManager)
            return;

		SCR_EGameModeState phase = lobbyManager.GetLobbyPhase();
		if (!GC_LobbyPhase.IsAtOrAfter(phase, SCR_EGameModeState.SLOTTING))
            return;

        GetGame().GetMenuManager().OpenMenu(ChimeraMenuPreset.GC_Lobby_SlottingMenu, 0, true);
    }
}
