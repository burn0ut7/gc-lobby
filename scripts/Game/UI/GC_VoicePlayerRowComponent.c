//! Populates one reusable player row from authoritative player and GC Lobby slot data.
class GC_VoicePlayerRowComponent : SCR_ScriptedWidgetComponent
{
    protected int m_iPlayerId = -1;
    protected bool m_bSpeaking;
	protected bool m_bShowLifeState;
    protected GC_LobbyPlayerController m_VoiceController;
	protected GC_LobbyManager m_SelectionManager;

    override void HandlerDeattached(Widget w)
    {
        if (m_VoiceController)
        {
            m_VoiceController.m_OnVoiceActivity.Remove(OnVoiceActivity);
            m_VoiceController.m_OnGC_SpectatorFocus.Remove(Refresh);
        }
        m_VoiceController = null;
        GetGame().GetCallqueue().Remove(EndVoiceActivity);
        if (m_SelectionManager)
			m_SelectionManager.m_OnAdminSelectionChanged.Remove(Refresh);
		m_SelectionManager = null;
        super.HandlerDeattached(w);
    }

    protected void OnVoiceActivity(int playerId)
    {
        if (playerId != m_iPlayerId)
            return;
        m_bSpeaking = true;
        UpdateVoiceVisuals();
        GetGame().GetCallqueue().Remove(EndVoiceActivity);
        GetGame().GetCallqueue().CallLater(EndVoiceActivity, 500);
    }

    protected void EndVoiceActivity()
    {
        m_bSpeaking = false;
        UpdateVoiceVisuals();
    }
    protected GC_Slot m_Slot;
    protected SCR_AIGroup m_Group;
    protected ResourceName m_RoleInfoPrefab;
    protected ref SCR_UIInfo m_RoleInfo;

	//------------------------------------------------------------------------------------------------
	void SetShowLifeState(bool show)
	{
		m_bShowLifeState = show;
		Refresh();
	}

    void SetPlayer(int playerId, GC_Slot slot = null)
    {
        if (m_iPlayerId != playerId)
        {
            GetGame().GetCallqueue().Remove(EndVoiceActivity);
            m_bSpeaking = false;
        }
        if (m_VoiceController)
        {
            m_VoiceController.m_OnVoiceActivity.Remove(OnVoiceActivity);
            m_VoiceController.m_OnGC_SpectatorFocus.Remove(Refresh);
        }
        m_VoiceController = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
        if (m_VoiceController)
        {
            m_VoiceController.m_OnVoiceActivity.Insert(OnVoiceActivity);
            m_VoiceController.m_OnGC_SpectatorFocus.Insert(Refresh);
        }
		if (m_SelectionManager)
			m_SelectionManager.m_OnAdminSelectionChanged.Remove(Refresh);
		m_SelectionManager = GC_LobbyManager.GetManager();
		if (m_SelectionManager)
			m_SelectionManager.m_OnAdminSelectionChanged.Insert(Refresh);
        m_iPlayerId = playerId;
        m_Slot = slot;
        m_Group = null;
        if (m_Slot)
            m_Group = m_Slot.GetGroup();

        Refresh();
    }

	override bool OnClick(Widget w, int x, int y, int button)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		PlayerController local = GetGame().GetPlayerController();
		if (button == 0)
		{
			GC_LobbyPlayerController spectator = GC_LobbyPlayerController.Cast(local);
			if (spectator && spectator.GC_CanJumpSpectatorCamera())
			{
				spectator.GC_SelectSpectatorPlayer(m_iPlayerId);
				spectator.GC_RequestSpectatorPlayerPosition(m_iPlayerId);
				return true;
			}
		}
		if ((button == 0 || button == 1) && manager && local && SCR_Global.IsAdmin(local.GetPlayerId()))
			manager.SelectAdminPlayer(m_iPlayerId);
		if (button == 0)
			return manager && local && SCR_Global.IsAdmin(local.GetPlayerId());
		if (button != 1 || m_iPlayerId < 0)
			return false;

		IEntity controlledEntity;
		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (playerManager)
			controlledEntity = playerManager.GetPlayerControlledEntity(m_iPlayerId);

		GC_ContextMenuComponent.Open(GC_ContextMenuContext.ForPlayer(m_iPlayerId, controlledEntity), m_wRoot);
		return true;
	}

    protected void Refresh()
    {
        if (!m_wRoot || m_iPlayerId < 0)
            return;

        TextWidget playerName = TextWidget.Cast(m_wRoot.FindAnyWidget("PlayerName"));
        if (playerName)
        {
            string name = GetGame().GetPlayerManager().GetPlayerName(m_iPlayerId);
            if (name.IsEmpty() && m_Slot)
                name = m_Slot.GetCachedPlayerName();

            playerName.SetText(name);
			GC_PlayerNamePresentation.Apply(playerName, m_iPlayerId);
        }

        TextWidget groupCallsign = TextWidget.Cast(m_wRoot.FindAnyWidget("GroupCallsign"));
        if (groupCallsign)
        {
            if (m_bShowLifeState && m_Slot && m_Slot.GetState() == GC_SlotState.KIA)
                groupCallsign.SetText("Dead");
            else if (m_Group)
                groupCallsign.SetText(GC_GroupCallsignHelper.GetDisplayName(m_Group));
            else
                groupCallsign.SetText(string.Empty);
        }

        UpdateSelectionVisuals();
        UpdateRoleVisuals();
        UpdateVoiceVisuals();
    }

	void RefreshAdminNamePresentation()
	{
		if (!m_wRoot)
			return;

		GC_PlayerNamePresentation.Apply(m_wRoot.FindAnyWidget("PlayerName"), m_iPlayerId);
	}


	//------------------------------------------------------------------------------------------------
	//! Speech uses native local capture/receive activity; deafen remains replicated.
	protected void UpdateVoiceVisuals()
	{
		GC_LobbyManager lobbyManager = GC_LobbyManager.GetManager();
		GC_VoiceChannelAssignment assignment;
		if (lobbyManager)
			assignment = lobbyManager.GetPlayerVoiceAssignment(m_iPlayerId);
		Widget idleIcon = m_wRoot.FindAnyWidget("VoiceIcon");
		Widget speakingIcon = m_wRoot.FindAnyWidget("VoiceSpeakingIcon");
		Widget disabledIcon = m_wRoot.FindAnyWidget("VoiceDisabledIcon");
		Widget priorityIcon = m_wRoot.FindAnyWidget("VoicePriorityIcon");
		if (!idleIcon || !speakingIcon || !disabledIcon || !priorityIcon)
			return;

		Widget visibleIcon = idleIcon;
		if (assignment && assignment.IsAdminMuted())
			visibleIcon = disabledIcon;
		else if (assignment && assignment.IsPrioritySpeaker())
		{
			visibleIcon = priorityIcon;
			if (m_bSpeaking)
				priorityIcon.SetColor(Color.White);
			else
				priorityIcon.SetColor(GC_LobbyPalette.Muted());
		}
		else if (m_bSpeaking)
			visibleIcon = speakingIcon;
		else if (lobbyManager && lobbyManager.IsPlayerVoiceDeafened(m_iPlayerId))
			visibleIcon = disabledIcon;

		idleIcon.SetVisible(visibleIcon == idleIcon);
		speakingIcon.SetVisible(visibleIcon == speakingIcon);
		disabledIcon.SetVisible(visibleIcon == disabledIcon);
		priorityIcon.SetVisible(visibleIcon == priorityIcon);
	}


    //! Selection uses the row surface and edge; player identity colors affect only names.
    protected void UpdateSelectionVisuals()
    {
		bool selected = m_VoiceController && m_VoiceController.GC_CanJumpSpectatorCamera()
			&& m_VoiceController.GC_GetFocusedPlayer() == m_iPlayerId;
		selected = selected || (m_SelectionManager && m_SelectionManager.GetAdminSelectedPlayer() == m_iPlayerId);
		Widget background = m_wRoot.FindAnyWidget("Background");
		if (background)
		{
			if (selected)
				background.SetColor(GC_LobbyPalette.Selection());
			else
				background.SetColor(GC_LobbyPalette.Surface(158));
		}

        ImageWidget accent = ImageWidget.Cast(m_wRoot.FindAnyWidget("FactionAccent"));
        if (!accent)
            return;
		if (selected)
		{
			accent.SetColor(GC_LobbyPalette.Selection(255));
			accent.SetOpacity(1);
			return;
		}

        Faction playerFaction = ResolvePlayerFaction();
        if (playerFaction)
        {
            accent.SetColor(playerFaction.GetFactionColor());
            accent.SetOpacity(1);
        }
        else
        {
            accent.SetOpacity(0);
        }
    }

    //! Resolve the player's current faction instead of using the voice
    //! channel's faction as presentation state. This keeps Global rows
    //! correct too.
    protected Faction ResolvePlayerFaction()
    {
        if (m_iPlayerId >= 0)
        {
            SCR_GroupsManagerComponent groupsManager = SCR_GroupsManagerComponent.GetInstance();
            if (groupsManager)
            {
                SCR_AIGroup playerGroup = groupsManager.GetPlayerGroup(m_iPlayerId);
                if (playerGroup && playerGroup.GetFaction())
                    return playerGroup.GetFaction();
            }
        }

        if (m_Slot && m_Slot.GetGroup() && m_Slot.GetGroup().GetFaction())
            return m_Slot.GetGroup().GetFaction();

        if (m_Group && m_Group.GetFaction())
            return m_Group.GetFaction();

        return null;
    }

    protected void UpdateRoleVisuals()
    {
        ImageWidget roleIcon = ImageWidget.Cast(m_wRoot.FindAnyWidget("RoleIcon"));
        if (!roleIcon)
            return;

        SCR_UIInfo roleInfo = GetRoleInfo();
        if (!roleInfo || !roleInfo.SetIconTo(roleIcon))
        {
            roleIcon.SetOpacity(0);
            return;
        }

        roleIcon.SetOpacity(1);
    }

    //! Role presentation is derived from the authored slot prefab, never from
    //! the live gameplay entity. Unslotted players simply have no role icon.
    protected SCR_UIInfo GetRoleInfo()
    {
        if (!m_Slot)
            return null;

        ResourceName prefab = m_Slot.GetAuthoredPrefab();
        if (prefab == m_RoleInfoPrefab)
            return m_RoleInfo;

        m_RoleInfoPrefab = prefab;
        m_RoleInfo = null;

        Resource prefabResource = Resource.Load(prefab);
        if (!prefabResource || !prefabResource.IsValid())
            return null;

        IEntityComponentSource editableCharacterSource = SCR_EditableEntityComponentClass.GetEditableEntitySource(prefabResource);
        if (!editableCharacterSource)
            return null;

        BaseContainer uiInfoContainer = editableCharacterSource.GetObject("m_UIInfo");
        if (uiInfoContainer)
            m_RoleInfo = SCR_UIInfo.Cast(BaseContainerTools.CreateInstanceFromContainer(uiInfoContainer));

        return m_RoleInfo;
    }
}
