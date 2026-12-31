class GC_SlotButtonComponent : GC_ContextButtonComponent
{
	ref ScriptInvoker<GC_Slot> m_OnSlotHovered = new ScriptInvoker<GC_Slot>();
	ref ScriptInvoker<GC_Slot> m_OnSlotHoverEnded = new ScriptInvoker<GC_Slot>();

	protected GC_Slot m_Slot;
	protected bool m_bSlotInteractable = true;
	protected bool m_bPreviewed;
	protected ResourceName m_RoleInfoPrefab;
	protected ref SCR_UIInfo m_RoleInfo;

	override void HandlerAttached(Widget w)
	{
		super.HandlerAttached(w);

		if (SCR_Global.IsEditMode())
			return;

		// Sound playback is kept behind the slot interaction check.
		SetHoverSound(string.Empty);
		SetClickedSound(string.Empty);
		SetToggleable(false);
		m_bUseColorization = false;
		UpdateSlotVisuals();
	}

	override void HandlerDeattached(Widget w)
	{
		if (m_Slot)
			m_OnSlotHoverEnded.Invoke(m_Slot);

		if (m_Slot)
			m_Slot.m_OnChanged.Remove(OnSlotChanged);

		m_Slot = null;
		super.HandlerDeattached(w);
	}

	//------------------------------------------------------------------------------------------------
	override GC_ContextMenuContext GetActionContext()
	{
		return GC_ContextMenuContext.ForSlot(m_Slot);
	}

	//------------------------------------------------------------------------------------------------
	bool CanOpenLottery()
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		return m_Slot && manager && GC_SlotLotteryAction.CanParticipate(manager,
			manager.GetLotteryForSlot(m_Slot.GetID()), SCR_PlayerController.GetLocalPlayerId());
	}

	//------------------------------------------------------------------------------------------------
	override bool OnClick(Widget w, int x, int y, int button)
	{
		if (button == 1)
			return super.OnClick(w, x, y, button);

		if (button != 0)
			return true;

		if (!CanInteract())
		{
			// Direct claims are blocked during a draw. Select only opens the choice, never enters it.
			if (GetGame().GetInputManager().GetLastUsedInputDevice() == EInputDeviceType.GAMEPAD && CanOpenLottery())
				OpenContextMenu();
			return true;
		}

		GC_LobbyPlayerController playerController = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (!playerController || !m_Slot)
			return true;

		PlaySound(SCR_SoundEvent.CLICK);
		GC_Lobby_SlottingMenu roster = GC_Lobby_SlottingMenu.Cast(GetGame().GetMenuManager().GetTopMenu());
		if (roster)
			roster.SelectRole(m_Slot);
		else
			playerController.RequestLobbySlot(m_Slot.GetID());

		// The slot owns its click behavior. Consuming the event here avoids the
		// base button's temporary clicked-color transition while the server
		// processes the slot request.
		return true;
	}

	override bool OnMouseEnter(Widget w, int x, int y)
	{
		if (m_Slot)
			m_OnSlotHovered.Invoke(m_Slot);

		if (!CanInteract())
			return true;

		PlaySound(SCR_SoundEvent.SOUND_FE_BUTTON_HOVER);
		return true;
	}

	override bool OnMouseLeave(Widget w, Widget enterW, int x, int y)
	{
		if (m_Slot)
			m_OnSlotHoverEnded.Invoke(m_Slot);

		return true;
	}

	//------------------------------------------------------------------------------------------------
	void SetPreviewed(bool previewed)
	{
		if (m_bPreviewed == previewed)
			return;

		m_bPreviewed = previewed;
		UpdateSlotVisuals();
	}

	//! Binds the authoritative lobby slot used for interaction checks.
	void SetSlot(GC_Slot slot)
	{
		if (m_Slot)
			m_Slot.m_OnChanged.Remove(OnSlotChanged);

		m_Slot = slot;
		if (m_Slot)
			m_Slot.m_OnChanged.Insert(OnSlotChanged);

		UpdateSlotVisuals();
	}

	GC_Slot GetSlot()
	{
		return m_Slot;
	}

	//! Enables or disables local interaction without changing authoritative slot state.
	void SetSlotInteractable(bool interactable)
	{
		m_bSlotInteractable = interactable;

		UpdateSlotVisuals();
	}

	bool IsSlotInteractable()
	{
		return CanInteract();
	}

	protected bool CanInteract()
	{
		if (!m_bSlotInteractable)
			return false;

		GC_LobbyManager lobbyManager = GC_LobbyManager.GetManager();
		PlayerController playerController = GetGame().GetPlayerController();
		return lobbyManager && playerController && lobbyManager.CanPlayerRequestSlot(playerController.GetPlayerId(), m_Slot);
	}

	//! Re-evaluate shared eligibility without replacing this button or its focus.
	void RefreshInteractionPresentation()
	{
		UpdateSlotVisuals();
	}

	//------------------------------------------------------------------------------------------------
	//! A dead claim, admin rights or a pending spectator transfer alone never reveal casualties.
	static bool CanSeeSlotDeaths()
	{
		GC_LobbyPlayerController viewer = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (!viewer || !viewer.GC_CanJumpSpectatorCamera())
			return false;
		IEntity body = viewer.GetControlledEntity();
		return body && body.FindComponent(GC_LobbySpectatorBodyComponent);
	}

	// Keep the public roster tied to claims and connections through death and respawn.
	static GC_SlotState DisplayState(GC_Slot slot)
	{
		if (!slot)
			return GC_SlotState.FREE;
		if (!slot.IsKIA() || CanSeeSlotDeaths())
			return slot.GetState();
		if (slot.GetPlayerId() > 0)
			return GC_SlotState.LOCKED;
		if (slot.HasClaim())
			return GC_SlotState.DISCONNECTED;
		return GC_SlotState.FREE;
	}

	protected void UpdateSlotVisuals()
	{
		if (!m_wRoot)
			return;

		UpdateRoleVisuals();

		ImageWidget background = ImageWidget.Cast(m_wRoot.FindAnyWidget("Background"));
		if (background)
		{
			if (m_bPreviewed)
				background.SetColor(GC_LobbyPalette.Selection());
			else if (!CanInteract())
				background.SetColor(GC_LobbyPalette.Surface(100));
			else
				background.SetColor(GC_LobbyPalette.Surface(140));
		}

		string statusImage;
		string playerName;
		GC_SlotState state = DisplayState(m_Slot);
		if (state == GC_SlotState.KIA)
			m_wRoot.SetOpacity(0.55);
		else
			m_wRoot.SetOpacity(1);
		if (m_Slot)
		{
			if (state == GC_SlotState.KIA)
				statusImage = "death";
			else if (m_Slot.GetPlayerId() >= 0)
				statusImage = "player";
			else if (m_Slot.IsAwaitingInitialJoin())
				statusImage = "time";
			else if (state == GC_SlotState.DISCONNECTED)
				statusImage = "disconnection";
			else if (state == GC_SlotState.RESERVED)
				statusImage = "admin";
			else if (m_Slot.CanAdminLock() && m_Slot.IsAdminLocked())
				statusImage = "server-locked";

			if (!statusImage.IsEmpty())
				playerName = m_Slot.GetCachedPlayerName();
			if (m_Slot.IsAwaitingInitialJoin() && playerName.IsEmpty())
				playerName = "#GC-Event_Reserved";
		}

		GC_LobbyManager lotteryManager = GC_LobbyManager.GetManager();
		GC_SlotLottery lottery;
		if (m_Slot && !m_Slot.HasClaim() && lotteryManager)
			lottery = lotteryManager.GetLotteryForSlot(m_Slot.GetID());
		if (lottery)
		{
			statusImage = "gameMechanics";
			playerName = "#GC-Lottery_Available";
			if (lottery.m_aEntrants.Contains(lotteryManager.GetPlayerVoiceIdentity(SCR_PlayerController.GetLocalPlayerId())))
				playerName = "#GC-Lottery_Entered";
		}

		RefreshTeamAccent();

		ImageWidget statusIcon = ImageWidget.Cast(m_wRoot.FindAnyWidget("StatusIcon"));
		if (statusIcon)
		{
			statusIcon.SetVisible(!statusImage.IsEmpty());
			if (!statusImage.IsEmpty())
				statusIcon.LoadImageFromSet(0, "{2EFEA2AF1F38E7F0}UI/Textures/Icons/icons_wrapperUI-64.imageset", statusImage);
		}

		TextWidget statusText = TextWidget.Cast(m_wRoot.FindAnyWidget("StatusText"));
		if (statusText)
		{
			statusText.SetText(playerName);
			statusText.SetVisible(!playerName.IsEmpty());
			RefreshAdminNamePresentation();
		}
	}

	//------------------------------------------------------------------------------------------------
	void RefreshTeamAccent()
	{
		ImageWidget accent = ImageWidget.Cast(m_wRoot.FindAnyWidget("SelectionAccent"));
		if (accent && !GC_SlotTeams.ShowAccent(accent, m_Slot))
			accent.SetOpacity(0);
	}

	//------------------------------------------------------------------------------------------------
	void RefreshAdminNamePresentation()
	{
		if (!m_wRoot)
			return;

		TextWidget statusText = TextWidget.Cast(m_wRoot.FindAnyWidget("StatusText"));
		if (!statusText)
			return;

		int playerId = -1;
		if (m_Slot)
			playerId = m_Slot.GetPlayerId();
		GC_SlotState state = DisplayState(m_Slot);
		bool absent = m_Slot && (state == GC_SlotState.KIA || m_Slot.IsAwaitingInitialJoin()
			|| state == GC_SlotState.DISCONNECTED || (state == GC_SlotState.RESERVED && playerId <= 0));
		// Presence takes priority over admin highlighting, including role refreshes.
		if (absent)
		{
			statusText.SetColor(GC_LobbyPalette.Muted());
			GC_PlayerNamePresentation.ApplyGameMasterIcon(statusText, -1);
		}
		else
			GC_PlayerNamePresentation.Apply(statusText, playerId);
	}

	protected void UpdateRoleVisuals()
	{
		TextWidget roleName = TextWidget.Cast(m_wRoot.FindAnyWidget("RoleName"));
		ImageWidget roleIcon = ImageWidget.Cast(m_wRoot.FindAnyWidget("RoleIcon"));
		if (!roleName && !roleIcon)
			return;

		SCR_UIInfo roleInfo = GetRoleInfo();
		if (roleName)
		{
			string label;
			if (roleInfo)
				label = WidgetManager.Translate(roleInfo.GetName());
			roleName.SetText(label);
		}

		if (!roleIcon)
			return;

		ApplyRoleIcon(roleIcon, m_Slot, roleInfo);
	}

	//------------------------------------------------------------------------------------------------
	//! Slot and voice rows share the authored commander's star and faction tint.
	static void ApplyRoleIcon(ImageWidget roleIcon, GC_Slot slot, SCR_UIInfo roleInfo)
	{
		roleIcon.SetColor(Color.White);
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		SCR_AIGroup group;
		if (slot)
			group = slot.GetGroup();
		if (manager && manager.ShowCommanderStar() && group && group.GetFaction() && manager.GetFactionCommanderSlot(group.GetFaction().GetFactionKey()) == slot)
		{
			roleIcon.LoadImageFromSet(0, "{EE0B4CDEA86FC24A}UI/Textures/DeployMenu/LoadoutIcons/LoadoutIcons.imageset", "EditableEntity_Character_SquadLeaderALT");
			roleIcon.SetColor(group.GetFaction().GetFactionColor());
			roleIcon.SetOpacity(1);
		}
		else if (roleInfo && roleInfo.SetIconTo(roleIcon))
			roleIcon.SetOpacity(1);
		else
			roleIcon.SetOpacity(0);
	}

	protected SCR_UIInfo GetRoleInfo()
	{
		if (!m_Slot)
			return null;

		ResourceName prefab = m_Slot.GetAuthoredPrefab();
		if (prefab == m_RoleInfoPrefab)
			return m_RoleInfo;

		m_RoleInfoPrefab = prefab;
		m_RoleInfo = null;

		m_RoleInfo = GC_Slot.GetPrefabRoleInfo(prefab);
		return m_RoleInfo;
	}


	protected void OnSlotChanged(GC_Slot slot)
	{
		if (slot == m_Slot)
			UpdateSlotVisuals();
	}
}
