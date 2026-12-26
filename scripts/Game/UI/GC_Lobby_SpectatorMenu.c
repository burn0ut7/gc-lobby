class GC_SpectatorOptionButtonComponent : SCR_ButtonBaseComponent
{
	[Attribute("")]
	string m_sDescription;
}

//! The base manual camera intentionally accepts input only while no menu is
//! open or while the top menu is an EditorMenuUI. Using the camera-compatible
//! base here keeps GC Lobby scoped and avoids a global SCR_ManualCamera override.
class GC_Lobby_SpectatorMenu : EditorMenuUI
{
	protected static const float OPTION_TOOLTIP_GAP = 16;
	protected static const int OPTION_TOOLTIP_DELAY_MS = 450;
	protected InputManager m_InputManager;
	protected SCR_MapEntity m_MapEntity;
	protected Widget m_wMapFrame;
	protected ref GC_SpectatorMapOverlay m_SpectatorMapOverlay;
	protected GC_SpectatorMarkerOverlay m_SpectatorMarkerOverlay;
	protected bool m_bSpectatorMapOpen;
	protected bool m_bInterfaceVisible = true;
	protected Widget m_wRespawn;
	protected int m_iRespawnSecond;
	protected int m_iRespawnTickets;
	protected float m_fRespawnRefresh;
	protected bool m_bTeamView;
	protected bool m_bOutlinesEnabled;
	protected ref array<GC_SpectatorOptionButtonComponent> m_aOptions = {};
	protected Widget m_wOptionTooltipLayer;
	protected Widget m_wOptionTooltip;
	protected TextWidget m_wOptionTooltipText;
	protected Widget m_wHoveredOptionSource;
	protected string m_sHoveredOptionDescription;
	protected bool m_bEventLogEnabled;
	protected GC_SpectatorEventLogComponent m_EventLog;
	protected Widget m_wEventPanel;
	protected GC_SlideOutComponent m_OptionsDrawer;
	protected GC_SlideOutComponent m_PlayerDrawer;
	protected GC_PlayerListTabsComponent m_PlayerTabs;
	protected GC_LobbyPlayerController m_HealthController;

	//------------------------------------------------------------------------------------------------
	bool IsPointerOverScrollPanel(int mouseX, int mouseY)
	{
		if (m_OptionsDrawer && m_OptionsDrawer.ContainsPointer(mouseX, mouseY))
			return true;
		if (m_PlayerDrawer && m_PlayerDrawer.ContainsPointer(mouseX, mouseY))
			return true;
		if (!m_wEventPanel || !m_wEventPanel.IsVisibleInHierarchy())
			return false;

		float x, y, width, height;
		m_wEventPanel.GetScreenPos(x, y);
		m_wEventPanel.GetScreenSize(width, height);
		return mouseX >= x && mouseX <= x + width && mouseY >= y && mouseY <= y + height;
	}

	override void OnMenuOpen()
	{
		super.OnMenuOpen();
		GC_LobbyNoiseFilterEffect.OnSpectatorMenuOpened();
		WidgetManager.SetCursor(0);

		m_InputManager = GetGame().GetInputManager();
		if (m_InputManager)
		{
			m_InputManager.AddActionListener("GC_ToggleSpectatorInterface", EActionTrigger.DOWN, OnToggleSpectatorInterface);
			m_InputManager.AddActionListener("GC_ToggleSpectatorProjectileTracers", EActionTrigger.DOWN, OnToggleProjectileTracers);
			m_InputManager.AddActionListener("GC_ToggleSpectatorOutlines", EActionTrigger.DOWN, OnToggleOutlines);
			m_InputManager.AddActionListener("GC_ToggleSpectatorKilledFrom", EActionTrigger.DOWN, OnToggleKilledFrom);
			m_InputManager.AddActionListener("GC_ToggleSpectatorMap", EActionTrigger.DOWN, OnToggleSpectatorMap);
			m_InputManager.AddActionListener("MapSelect", EActionTrigger.DOWN, OnSpectatorMapSelect);
			m_InputManager.AddActionListener("GC_SpectatorWorldClick", EActionTrigger.DOWN, OnWorldClick);
			m_InputManager.AddActionListener("GC_SpectatorContextClick", EActionTrigger.UP, OpenMarkerContext);
			m_InputManager.AddActionListener("ManualCameraLight", EActionTrigger.DOWN, OnToggleNightMode);
			m_InputManager.AddActionListener("GC_SpectatorTeleport", EActionTrigger.DOWN, OnTeleportToCursor);
		}

		Widget root = GetRootWidget();
		m_wRespawn = root.FindAnyWidget("SpectatorRespawnCountdown");
		m_HealthController = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (m_HealthController)
			m_HealthController.m_OnGC_SpectatorHealth.Insert(RefreshHealthOptions);
		m_bTeamView = GC_LobbyManager.GetManager().SpectatesTeammatesOnly();
		Widget rows = root.FindAnyWidget("SpectatorOptionsRows");
		for (Widget row = rows.GetChildren(); row; row = row.GetSibling())
		{
			GC_SpectatorOptionButtonComponent option = GC_SpectatorOptionButtonComponent.Cast(row.FindHandler(GC_SpectatorOptionButtonComponent));
			if (!option)
				continue;
			if (m_bTeamView && row.GetName() != "SpectatorInterfaceOptionButton" && row.GetName() != "SpectatorNightModeOptionButton")
			{
				row.SetVisible(false);
				continue;
			}
			option.m_OnClicked.Insert(OnOptionClicked);
			m_aOptions.Insert(option);
		}
		if (m_bTeamView)
			FrameSlot.SetSizeY(root.FindAnyWidget("SpectatorOptionsSlideOut"), 144);
		if (m_InputManager)
			m_InputManager.AddActionListener("GC_ToggleSpectatorWorldHealth", EActionTrigger.DOWN, OnToggleWorldHealth);
		RefreshHealthOptions();
		UpdateBooleanOption("Outlines", m_bOutlinesEnabled);
		Widget eventPanel = root.FindAnyWidget("SpectatorEventLog");
		m_wEventPanel = eventPanel;
		m_OptionsDrawer = InitializeDrawer(root.FindAnyWidget("SpectatorOptionsSlideOut"));
		m_PlayerDrawer = InitializeDrawer(root.FindAnyWidget("SpectatorPlayerSlideOut"));
		m_PlayerTabs = GC_PlayerListTabsComponent.Cast(root.FindAnyWidget("SpectatorPlayerListPanel").FindHandler(GC_PlayerListTabsComponent));
		if (eventPanel)
			m_EventLog = GC_SpectatorEventLogComponent.Cast(eventPanel.FindHandler(GC_SpectatorEventLogComponent));
		if (m_EventLog)
			m_EventLog.m_OnClose.Insert(OnToggleEventLog);
		if (m_InputManager)
			m_InputManager.AddActionListener("GC_ToggleSpectatorEventLog", EActionTrigger.DOWN, OnToggleEventLog);
		if (!m_bTeamView)
		{
			m_wMapFrame = root.FindAnyWidget("SpectatorMapFrame");
			CanvasWidget mapCanvas = CanvasWidget.Cast(root.FindAnyWidget("LobbySpectatorMapCharacters"));
			Widget mapTooltip = root.FindAnyWidget("LobbySpectatorMapTooltip");
			TextWidget mapTooltipText = TextWidget.Cast(root.FindAnyWidget("LobbySpectatorMapTooltipText"));
			m_MapEntity = SCR_MapEntity.GetMapInstance();
			m_SpectatorMapOverlay = new GC_SpectatorMapOverlay();
			if (!m_SpectatorMapOverlay.Start(mapCanvas, mapTooltip, mapTooltipText))
			{
				Print("GC | Spectator Map | overlay initialization failed", LogLevel.WARNING);
				m_SpectatorMapOverlay = null;
			}
		}
		m_wOptionTooltipLayer = root.FindAnyWidget("SpectatorOptionTooltipLayer");
		m_wOptionTooltip = root.FindAnyWidget("SpectatorOptionTooltip");
		m_wOptionTooltipText = TextWidget.Cast(root.FindAnyWidget("SpectatorOptionTooltipText"));
		HideOptionTooltip();

		GC_LobbyPlayerController playerController = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		SetInterfaceVisible(!playerController || playerController.IsSpectatorInterfaceVisible());
		SetNightModeEnabled(playerController && playerController.IsSpectatorNightModeEnabled());
		SetProjectileTracersEnabled(playerController && playerController.AreSpectatorProjectileTracersEnabled());
		SetKilledFromEnabled(playerController && playerController.IsSpectatorKilledFromEnabled());
	}

	protected GC_SlideOutComponent InitializeDrawer(Widget root)
	{
		if (!root)
			return null;
		GC_SlideOutComponent drawer = GC_SlideOutComponent.Cast(root.FindHandler(GC_SlideOutComponent));
		if (drawer)
		{
			// Keep the edge discoverable while closed, then stay out of the world view.
			drawer.ConfigureHandle(0.6, 0.3, 0.25, ">", m_wEventPanel);
			drawer.CollapseOnOpen();
		}
		return drawer;
	}

	override void OnMenuFocusGained()
	{
		super.OnMenuFocusGained();
		GetGame().GetInputManager().AddActionListener(UIConstants.MENU_ACTION_BACK, EActionTrigger.DOWN, OnPauseMenuRequested);
		GC_LobbyPlayerController playerController = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		SetInterfaceVisible(!playerController || playerController.IsSpectatorInterfaceVisible());
		if (playerController)
			playerController.SetSpectatorMenuFocused(true);
		SetNightModeEnabled(playerController && playerController.IsSpectatorNightModeEnabled());
		SetProjectileTracersEnabled(playerController && playerController.AreSpectatorProjectileTracersEnabled());
		SetKilledFromEnabled(playerController && playerController.IsSpectatorKilledFromEnabled());
	}

	override void OnMenuFocusLost()
	{
		if (m_PlayerTabs)
			m_PlayerTabs.UpdateSpectatorHeaderHover(null);
		if (m_EventLog)
			m_EventLog.SetActive(false);
		GetGame().GetCallqueue().Remove(OpenNativeChat);
		GetGame().GetInputManager().RemoveActionListener(UIConstants.MENU_ACTION_BACK, EActionTrigger.DOWN, OnPauseMenuRequested);
		GetGame().GetCallqueue().Remove(OpenPauseMenu);
		super.OnMenuFocusLost();
		if (m_ChatPanel && m_ChatPanel.IsOpen())
			SCR_ChatPanelManager.GetInstance().CloseChatPanel(m_ChatPanel);
		CloseSpectatorMap();
		HideOptionTooltip();
		GC_LobbyPlayerController playerController = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (playerController)
			playerController.SetSpectatorMenuFocused(false);
		Widget root = GetRootWidget();
		if (root)
			root.SetVisible(false);
	}

	override void OnMenuClose()
	{
		if (m_HealthController)
			m_HealthController.m_OnGC_SpectatorHealth.Remove(RefreshHealthOptions);
		foreach (GC_SpectatorOptionButtonComponent option : m_aOptions)
		{
			option.m_OnClicked.Remove(OnOptionClicked);
		}
		m_aOptions.Clear();
		if (m_InputManager)
		{
			m_InputManager.RemoveActionListener("GC_ToggleSpectatorWorldHealth", EActionTrigger.DOWN, OnToggleWorldHealth);
			m_InputManager.RemoveActionListener("GC_ToggleSpectatorEventLog", EActionTrigger.DOWN, OnToggleEventLog);
		}
		if (m_EventLog)
		{
			m_EventLog.m_OnClose.Remove(OnToggleEventLog);
			m_EventLog.SetActive(false);
		}
		GetGame().GetCallqueue().Remove(OpenNativeChat);
		if (m_ChatPanel && m_ChatPanel.IsOpen())
			SCR_ChatPanelManager.GetInstance().CloseChatPanel(m_ChatPanel);
		CloseSpectatorMap();
		GC_LobbyPlayerController playerController = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (playerController)
			playerController.SetSpectatorMenuFocused(false);
		if (m_SpectatorMapOverlay)
			m_SpectatorMapOverlay.Destroy();

		GetGame().GetCallqueue().Remove(OpenPauseMenu);
		if (m_InputManager)
		{
			m_InputManager.RemoveActionListener("GC_ToggleSpectatorInterface", EActionTrigger.DOWN, OnToggleSpectatorInterface);
			m_InputManager.RemoveActionListener("GC_ToggleSpectatorProjectileTracers", EActionTrigger.DOWN, OnToggleProjectileTracers);
			m_InputManager.RemoveActionListener("GC_ToggleSpectatorOutlines", EActionTrigger.DOWN, OnToggleOutlines);
			m_InputManager.RemoveActionListener("GC_ToggleSpectatorKilledFrom", EActionTrigger.DOWN, OnToggleKilledFrom);
			m_InputManager.RemoveActionListener("GC_ToggleSpectatorMap", EActionTrigger.DOWN, OnToggleSpectatorMap);
			m_InputManager.RemoveActionListener("MapSelect", EActionTrigger.DOWN, OnSpectatorMapSelect);
			m_InputManager.RemoveActionListener("GC_SpectatorWorldClick", EActionTrigger.DOWN, OnWorldClick);
			m_InputManager.RemoveActionListener("GC_SpectatorContextClick", EActionTrigger.UP, OpenMarkerContext);
			m_InputManager.RemoveActionListener("ManualCameraLight", EActionTrigger.DOWN, OnToggleNightMode);
			m_InputManager.RemoveActionListener("GC_SpectatorTeleport", EActionTrigger.DOWN, OnTeleportToCursor);
		}

		HideOptionTooltip();
		m_wOptionTooltipText = null;
		m_wOptionTooltip = null;
		m_wOptionTooltipLayer = null;
		m_wHoveredOptionSource = null;
		m_PlayerTabs = null;
		m_SpectatorMarkerOverlay = null;
		m_SpectatorMapOverlay = null;
		m_wMapFrame = null;
		m_MapEntity = null;
		m_InputManager = null;
		super.OnMenuClose();
	}

	override void OnMenuUpdate(float tDelta)
	{
		super.OnMenuUpdate(tDelta);
		if (!m_bInterfaceVisible)
			return;

		m_fRespawnRefresh -= tDelta;
		if (m_fRespawnRefresh <= 0)
		{
			m_fRespawnRefresh = 0.1;
			UpdateRespawnCountdown();
		}

		if (IsFocused())
		{
			if (m_EventLog)
				m_EventLog.UpdateHeaderDrag();
			UpdateSpectatorHover();
		}
		if (m_SpectatorMarkerOverlay)
			m_SpectatorMarkerOverlay.Update(m_bOutlinesEnabled && !m_bTeamView && !m_bSpectatorMapOpen && IsFocused());
		if (!m_bSpectatorMapOpen || !IsFocused())
			return;

		WidgetManager.SetCursor(0);
		if (m_InputManager)
			m_InputManager.ActivateContext("GC_SpectatorMap");
		if (m_SpectatorMapOverlay)
			m_SpectatorMapOverlay.Update(tDelta);
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateRespawnCountdown()
	{
		if (!m_wRespawn || !m_HealthController)
			return;
		int tickets;
		int remaining = m_HealthController.GC_RespawnSeconds(tickets);
		if (remaining <= 0)
		{
			if (m_iRespawnSecond > 0)
				m_wRespawn.SetVisible(false);
			m_iRespawnSecond = 0;
			return;
		}

		Widget card = m_wRespawn.FindAnyWidget("StagingCountdownCard");
		float top = 28;
		if (m_HealthController.GC_AnnouncementActive())
			top += 38;
		if (m_HealthController.GC_SetupActive())
			top += 38;
		if (top > 28)
			top = Math.Max(top, GC_AdminMessagePopupComponent.GetNextMessageTop());
		FrameSlot.SetPos(card, 0, top);
		if (remaining == m_iRespawnSecond && tickets == m_iRespawnTickets)
			return;

		m_iRespawnSecond = remaining;
		m_iRespawnTickets = tickets;
		TextWidget title = TextWidget.Cast(card.FindAnyWidget("StagingCountdownTitle"));
		TextWidget timer = TextWidget.Cast(card.FindAnyWidget("StagingCountdownTime"));
		string label = WidgetManager.Translate("#GC-Respawn_Title");
		if (tickets >= 0)
		{
			string key = "#GC-Respawn_Tickets";
			if (tickets == 1)
				key = "#GC-Respawn_Ticket";
			label = string.Format(WidgetManager.Translate(key), tickets);
		}
		title.SetText(label);
		timer.SetText(string.Format("%1:%2", remaining / 60, (remaining % 60).ToString(2)));
		if (remaining <= 5)
			timer.SetColor(Color.FromInt(0xFFFFD34E));
		else
			timer.SetColor(Color.White);
		m_wRespawn.SetVisible(true);
		GC_CountdownHud.Fit(m_wRespawn, timer);
	}

	//------------------------------------------------------------------------------------------------
	void SetMarkerOverlay(GC_SpectatorMarkerOverlay markerOverlay)
	{
		m_SpectatorMarkerOverlay = markerOverlay;
	}

	void SetInterfaceVisible(bool visible)
	{
		m_bInterfaceVisible = visible;
		if (visible)
			UpdateRespawnCountdown();
		if (m_EventLog)
			m_EventLog.SetActive(visible && m_bEventLogEnabled);
		if (!visible)
		{
			if (m_PlayerTabs)
				m_PlayerTabs.UpdateSpectatorHeaderHover(null);
			GetGame().GetCallqueue().Remove(OpenNativeChat);
			if (m_ChatPanel && m_ChatPanel.IsOpen())
				SCR_ChatPanelManager.GetInstance().CloseChatPanel(m_ChatPanel);
			CloseSpectatorMap();
			HideOptionTooltip();
		}

		if (visible)
			WidgetManager.SetCursor(0);
		else
			WidgetManager.SetCursor(-1);

		UpdateBooleanOption("Interface", visible);

		Widget root = GetRootWidget();
		if (root)
			root.SetVisible(visible);
	}

	//------------------------------------------------------------------------------------------------
	override void ChatToggle()
	{
		// Native gameplay HUD also handles this action. Select our visible panel
		// after its callback, as the other lobby menus do.
		GetGame().GetCallqueue().Remove(OpenNativeChat);
		GetGame().GetCallqueue().CallLater(OpenNativeChat, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void OpenNativeChat()
	{
		if (!IsFocused() || !m_bInterfaceVisible || !GC_LobbyManager.GetManager())
			return;
		ShowChat();
		super.ChatToggle();
	}

	protected void OnToggleSpectatorInterface()
	{
		GC_LobbyPlayerController playerController = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (playerController)
			playerController.ToggleSpectatorInterface();
	}

	protected void OnToggleSpectatorMap()
	{
		if (m_bTeamView || !m_bInterfaceVisible || !IsFocused())
			return;

		if (m_bSpectatorMapOpen)
			CloseSpectatorMap();
		else
			OpenSpectatorMap();
	}

	protected void OpenSpectatorMap()
	{
		if (!m_wMapFrame || !m_MapEntity)
			return;
		if (m_MapEntity.IsOpen())
		{
			Print("GC | Spectator Map | another map owns the active view", LogLevel.WARNING);
			return;
		}
		if (!m_wMapFrame.FindAnyWidget("MapWidget"))
		{
			Print("GC | Spectator Map | map layout has no MapWidget", LogLevel.ERROR);
			return;
		}
		GC_LobbyGameMode gameMode = GC_LobbyGameMode.GetGameMode();
		if (!gameMode)
		{
			Print("GC | Spectator Map | active game mode is unavailable", LogLevel.ERROR);
			return;
		}

		ResourceName mapConfigPath = "{6A75000000000003}Configs/Map/MapSpectator.conf";
		MapConfiguration mapConfig = m_MapEntity.SetupMapConfig(EMapEntityMode.GC_SPECTATOR, mapConfigPath, m_wMapFrame);
		if (!mapConfig)
		{
			PrintFormat("GC | Spectator Map | map configuration failed config=%1", mapConfigPath, level: LogLevel.ERROR);
			return;
		}

		m_wMapFrame.SetVisible(true);
		m_MapEntity.OpenMap(mapConfig);
		m_bSpectatorMapOpen = true;
		if (m_EventLog)
			m_EventLog.SetMapOpen(true);
		SCR_ManualCamera camera = SCR_ManualCamera.Cast(GetGame().GetCameraManager().CurrentCamera());
		if (camera)
			camera.SetInputEnabled(false);
		if (m_SpectatorMapOverlay)
			m_SpectatorMapOverlay.Update(0.0, true);
		PrintFormat("GC | Spectator Map | opened config=%1 markers=%2 drawings=%3", mapConfigPath, m_MapEntity.GetMapUIComponent(SCR_MapMarkersUI) != null, m_MapEntity.GetMapUIComponent(SCR_MapDrawingUI) != null);
	}

	protected void CloseSpectatorMap()
	{
		if (!m_bSpectatorMapOpen)
			return;

		m_bSpectatorMapOpen = false;
		if (m_EventLog)
			m_EventLog.SetMapOpen(false);
		if (m_SpectatorMapOverlay)
			m_SpectatorMapOverlay.Clear();
		if (m_MapEntity && m_MapEntity.IsOpen() && m_MapEntity.GetMapConfig().RootWidgetRef == m_wMapFrame)
			m_MapEntity.CloseMap();
		if (m_wMapFrame)
			m_wMapFrame.SetVisible(false);

		SCR_ManualCamera camera = SCR_ManualCamera.Cast(GetGame().GetCameraManager().CurrentCamera());
		if (camera)
			camera.SetInputEnabled(true);
		Print("GC | Spectator Map | closed");
	}

	protected void OnSpectatorMapSelect(float value, EActionTrigger reason)
	{
		if (!m_bSpectatorMapOpen || !m_SpectatorMapOverlay)
			return;

		// Refresh the hit test during the input callback so a fast mouse move and
		// click cannot select the marker hovered on the preceding frame.
		m_SpectatorMapOverlay.Update(0.0);
		IEntity target = m_SpectatorMapOverlay.GetHoveredEntity();
		if (!target)
			return;

		CameraManager cameraManager = GetGame().GetCameraManager();
		if (!cameraManager)
			return;

		GC_SpectatorManualCamera spectatorCamera = GC_SpectatorManualCamera.Cast(cameraManager.CurrentCamera());
		if (!spectatorCamera || !spectatorCamera.TeleportToEntityEye(target))
			return;

		CloseSpectatorMap();
		if (m_HealthController)
			m_HealthController.GC_CancelSpectatorPlayerJump();
		int playerId = GC_LobbyPlayerController.GC_GetSpectatorEntityPlayer(target);
		if (m_HealthController && playerId > 0)
			m_HealthController.GC_SelectSpectatorPlayer(playerId);
		PrintFormat("GC | Spectator Map | eye teleport selected entity=%1", target);
	}

	//! Native marker buttons consume mouse-down; resolve their hit on right release.
	protected void OpenMarkerContext()
	{
		if (m_bTeamView || m_bSpectatorMapOpen || GetGame().GetMenuManager().GetTopMenu() != this || !GC_LobbyManager.GetManager())
			return;
		Widget hit = WidgetManager.GetWidgetUnderCursor();
		while (hit)
		{
			GC_SpectatorCharacterEditableEntityUIComponent character = GC_SpectatorCharacterEditableEntityUIComponent.Cast(hit.FindHandler(GC_SpectatorCharacterEditableEntityUIComponent));
			if (character && character.GetEntity())
			{
				bool opened = GC_ContextMenuComponent.Open(GC_ContextMenuContext.ForEntity(character.GetEntity().GetOwner()), hit);
				PrintFormat("GC | Spectator context | marker=%1 opened=%2", hit.GetName(), opened);
				return;
			}
			GC_SpectatorGroupEditableEntityUIComponent group = GC_SpectatorGroupEditableEntityUIComponent.Cast(hit.FindHandler(GC_SpectatorGroupEditableEntityUIComponent));
			if (group)
			{
				group.GC_OpenContextMenu();
				return;
			}
			hit = hit.GetParent();
		}
		Print("GC | Spectator context | no marker under pointer");
	}

	//------------------------------------------------------------------------------------------------
	//! Resolve on press so moving markers cannot lose a click before mouse-up.
	protected void OnWorldClick()
	{
		if (m_bTeamView || !m_bInterfaceVisible || m_bSpectatorMapOpen || !m_InputManager || !m_InputManager.IsUsingMouseAndKeyboard())
			return;
		if (GetGame().GetMenuManager().GetTopMenu() != this || !m_HealthController)
			return;
		int mouseX, mouseY;
		WidgetManager.GetMousePos(mouseX, mouseY);
		if (IsPointerOverScrollPanel(mouseX, mouseY))
			return;
		// The health display is deliberately cursor-transparent, but is still UI.
		Widget health = GetRootWidget().FindAnyWidget("SpectatorSelectedHealth");
		if (health && health.IsVisibleInHierarchy())
		{
			float x, y, width, height;
			health.GetScreenPos(x, y);
			health.GetScreenSize(width, height);
			if (mouseX >= x && mouseX <= x + width && mouseY >= y && mouseY <= y + height)
				return;
		}
		WidgetManager.ReportMouse(mouseX, mouseY, GetGame().GetWorkspace());
		Widget hit = WidgetManager.GetWidgetUnderCursor();
		if (hit && hit != GetRootWidget())
		{
			while (hit)
			{
				GC_SpectatorCharacterEditableEntityUIComponent marker = GC_SpectatorCharacterEditableEntityUIComponent.Cast(hit.FindHandler(GC_SpectatorCharacterEditableEntityUIComponent));
				if (marker && marker.GetEntity())
				{
					FocusCharacter(marker.GetEntity().GetOwner());
					return;
				}
				hit = hit.GetParent();
			}
			return;
		}

		// A visible character is also clickable below its floating marker.
		TraceParam trace = TraceCursor();
		if (trace && FocusCharacter(trace.TraceEnt))
			return;
		m_HealthController.GC_SelectSpectatorPlayer(0);
	}

	//------------------------------------------------------------------------------------------------
	protected bool FocusCharacter(IEntity entity)
	{
		while (entity && !ChimeraCharacter.Cast(entity))
			entity = entity.GetParent();
		int playerId = GC_LobbyPlayerController.GC_GetSpectatorEntityPlayer(entity);
		if (playerId <= 0)
			return false;
		m_HealthController.GC_CancelSpectatorPlayerJump();
		m_HealthController.GC_SelectSpectatorPlayer(playerId);
		return true;
	}

	void SetProjectileTracersEnabled(bool enabled)
	{
		UpdateBooleanOption("ProjectileTracers", enabled);
	}

	void SetMapProjectileTracer(GC_SpectatorProjectileTracer projectileTracer)
	{
		if (m_SpectatorMapOverlay)
			m_SpectatorMapOverlay.SetProjectileTracer(projectileTracer);
	}

	void SetNightModeEnabled(bool enabled)
	{
		UpdateBooleanOption("NightMode", enabled);
	}

	void SetKilledFromEnabled(bool enabled)
	{
		UpdateBooleanOption("KilledFrom", enabled);
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateBooleanOption(string name, bool enabled)
	{
		Widget row = GetRootWidget().FindAnyWidget("Spectator" + name + "OptionButton");
		row.FindAnyWidget("Tick").SetVisible(enabled);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnOptionClicked(SCR_ButtonBaseComponent button)
	{
		HideOptionTooltip();
		switch (button.GetRootWidget().GetName())
		{
			case "SpectatorInterfaceOptionButton":
				OnToggleSpectatorInterface();
				break;
			case "SpectatorNightModeOptionButton":
				OnToggleNightMode();
				break;
			case "SpectatorProjectileTracersOptionButton":
				OnToggleProjectileTracers();
				break;
			case "SpectatorOutlinesOptionButton":
				OnToggleOutlines();
				break;
			case "SpectatorKilledFromOptionButton":
				OnToggleKilledFrom();
				break;
			case "SpectatorEventLogOptionButton":
				OnToggleEventLog();
				break;
			case "SpectatorWorldHealthOptionButton":
				OnToggleWorldHealth();
				break;
		}
	}

	protected void OnToggleProjectileTracers()
	{
		if (m_bTeamView)
			return;
		GC_LobbyPlayerController playerController = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (playerController)
			playerController.ToggleSpectatorProjectileTracers();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnToggleOutlines()
	{
		if (m_bTeamView)
			return;

		m_bOutlinesEnabled = !m_bOutlinesEnabled;
		UpdateBooleanOption("Outlines", m_bOutlinesEnabled);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnToggleNightMode()
	{
		GC_LobbyPlayerController playerController = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (playerController)
			playerController.ToggleSpectatorNightMode();
	}

	protected void OnToggleKilledFrom()
	{
		if (m_bTeamView)
			return;
		GC_LobbyPlayerController playerController = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (playerController)
			playerController.ToggleSpectatorKilledFrom();
	}

	//------------------------------------------------------------------------------------------------
	void ShowFocusedPlayer()
	{
		if (!m_bTeamView && m_EventLog)
			m_EventLog.ShowFocusedPlayer();
	}

	protected void OnToggleWorldHealth()
	{
		if (m_bTeamView)
			return;
		if (m_HealthController)
			m_HealthController.GC_ToggleWorldHealth();
	}


	protected void RefreshHealthOptions()
	{
		if (!m_HealthController)
			return;
		UpdateBooleanOption("WorldHealth", m_HealthController.GC_AreWorldHealthBarsEnabled());
	}

	protected void OnToggleEventLog()
	{
		if (m_bTeamView)
			return;
		m_bEventLogEnabled = !m_bEventLogEnabled;
		UpdateBooleanOption("EventLog", m_bEventLogEnabled);
		if (m_EventLog)
			m_EventLog.SetActive(m_bEventLogEnabled && m_bInterfaceVisible);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnTeleportToCursor()
	{
		if (m_bTeamView || !IsFocused() || !GC_LobbyManager.GetManager())
			return;
		BaseWorld world = GetGame().GetWorld();
		CameraManager cameraManager = GetGame().GetCameraManager();
		if (!world || !cameraManager)
			return;

		GC_SpectatorManualCamera spectatorCamera = GC_SpectatorManualCamera.Cast(cameraManager.CurrentCamera());
		if (!spectatorCamera)
			return;

		SCR_MapEntity mapEntity = SCR_MapEntity.GetMapInstance();
		if (m_bSpectatorMapOpen)
		{
			if (!mapEntity || !mapEntity.IsOpen() || mapEntity.GetMapConfig().RootWidgetRef != m_wMapFrame)
				return;
			int mouseX;
			int mouseY;
			WidgetManager.GetMousePos(mouseX, mouseY);

			float worldX;
			float worldZ;
			mapEntity.ScreenToWorld(mouseX, mouseY, worldX, worldZ);

			float height = Math.Max(world.GetSurfaceY(worldX, worldZ), world.GetOceanBaseHeight());
			vector mapWorldPosition = {worldX, height, worldZ};
			if (SCR_Global.IsPositionWithinTerrainBounds(mapWorldPosition) && spectatorCamera.TeleportToWorldPosition(mapWorldPosition))
			{
				m_HealthController.GC_CancelSpectatorPlayerJump();
				CloseSpectatorMap();
			}
			return;
		}

		TraceParam trace = TraceCursor();
		if (trace && spectatorCamera.TeleportToWorldPosition(trace.End, true))
			m_HealthController.GC_CancelSpectatorPlayerJump();
	}

	//------------------------------------------------------------------------------------------------
	protected TraceParam TraceCursor()
	{
		WorkspaceWidget workspace = GetGame().GetWorkspace();
		BaseWorld world = GetGame().GetWorld();
		if (!workspace || !world)
			return null;

		int cursorX;
		int cursorY;
		WidgetManager.GetMousePos(cursorX, cursorY);

		vector traceDirection;
		vector traceStart = workspace.ProjScreenToWorld(workspace.DPIUnscale(cursorX), workspace.DPIUnscale(cursorY), traceDirection, world, -1);
		traceDirection *= 1000.0;

		TraceParam trace = new TraceParam();
		trace.Start = traceStart;
		trace.End = traceStart + traceDirection;
		trace.Flags = TraceFlags.WORLD | TraceFlags.ENTS | TraceFlags.OCEAN;
		trace.LayerMask = EPhysicsLayerPresets.Projectile;

		float traceDistance = world.TraceMove(trace, null);
		trace.End = traceStart + traceDirection * traceDistance;
		return trace;
	}

	//------------------------------------------------------------------------------------------------
	//! Editor camera input can report a hovered row without activating a native widget tooltip.
	protected void UpdateSpectatorHover()
	{
		Widget source = WidgetManager.GetWidgetUnderCursor();
		if (m_InputManager && !m_InputManager.IsUsingMouseAndKeyboard())
			source = GetGame().GetWorkspace().GetFocusedWidget();
		if (m_PlayerTabs)
			m_PlayerTabs.UpdateSpectatorHeaderHover(source);
		if (source && source == m_wHoveredOptionSource && source.IsVisibleInHierarchy())
			return;
		if (m_wHoveredOptionSource || !m_sHoveredOptionDescription.IsEmpty())
			HideOptionTooltip();
		if (!source || !source.IsVisibleInHierarchy())
			return;
		GC_SpectatorOptionButtonComponent option = GC_SpectatorOptionButtonComponent.Cast(source.FindHandler(GC_SpectatorOptionButtonComponent));
		if (option)
			m_sHoveredOptionDescription = option.m_sDescription;
		else if (!m_bTeamView && m_bEventLogEnabled && m_EventLog && source.GetName().StartsWith("SpectatorEvent_"))
			m_sHoveredOptionDescription = m_EventLog.GetEventTooltip(source);
		if (m_sHoveredOptionDescription.IsEmpty())
			return;
		m_wHoveredOptionSource = source;
		source.FindAnyWidget("HoverFill").SetVisible(true);
		GetGame().GetCallqueue().CallLater(ShowOptionTooltip, OPTION_TOOLTIP_DELAY_MS);
	}

	protected void ShowOptionTooltip()
	{
		if (!m_wHoveredOptionSource || !m_wHoveredOptionSource.IsVisibleInHierarchy() || !m_wOptionTooltipLayer || !m_wOptionTooltip || !m_wOptionTooltipText)
			return;

		m_wOptionTooltipText.SetText(m_sHoveredOptionDescription);
		m_wOptionTooltip.SetVisible(true);
		GetGame().GetCallqueue().Remove(PositionOptionTooltip);
		GetGame().GetCallqueue().CallLater(PositionOptionTooltip, 0);
	}

	protected void PositionOptionTooltip()
	{
		if (!m_wHoveredOptionSource || !m_wOptionTooltipLayer || !m_wOptionTooltip)
			return;

		float layerX;
		float layerY;
		float layerWidth;
		float layerHeight;
		float tooltipWidth;
		float tooltipHeight;
		m_wOptionTooltipLayer.GetScreenPos(layerX, layerY);
		m_wOptionTooltipLayer.GetScreenSize(layerWidth, layerHeight);
		m_wOptionTooltip.GetScreenSize(tooltipWidth, tooltipHeight);
		float rowX, rowY;
		m_wHoveredOptionSource.GetScreenPos(rowX, rowY);

		WorkspaceWidget workspace = GetGame().GetWorkspace();
		float localX = workspace.DPIUnscale(rowX - layerX - tooltipWidth) - OPTION_TOOLTIP_GAP;
		if (localX < 0)
		{
			float rowWidth, rowHeight;
			m_wHoveredOptionSource.GetScreenSize(rowWidth, rowHeight);
			localX = workspace.DPIUnscale(rowX - layerX + rowWidth) + OPTION_TOOLTIP_GAP;
		}
		float localY = workspace.DPIUnscale(rowY - layerY);
		float localTooltipWidth = workspace.DPIUnscale(tooltipWidth);
		float localTooltipHeight = workspace.DPIUnscale(tooltipHeight);
		float availableWidth = workspace.DPIUnscale(layerWidth);
		float availableHeight = workspace.DPIUnscale(layerHeight);
		if (localX + localTooltipWidth > availableWidth)
			localX = availableWidth - localTooltipWidth;
		if (localX < 0)
			localX = 0;
		if (localY + localTooltipHeight > availableHeight)
			localY = availableHeight - localTooltipHeight;
		if (localY < 0)
			localY = 0;

		FrameSlot.SetPos(m_wOptionTooltip, localX, localY);
	}

	protected void HideOptionTooltip()
	{
		if (m_wHoveredOptionSource)
			m_wHoveredOptionSource.FindAnyWidget("HoverFill").SetVisible(false);
		m_wHoveredOptionSource = null;
		m_sHoveredOptionDescription = string.Empty;
		GetGame().GetCallqueue().Remove(ShowOptionTooltip);
		GetGame().GetCallqueue().Remove(PositionOptionTooltip);
		if (m_wOptionTooltip)
			m_wOptionTooltip.SetVisible(false);
	}

	protected void OnPauseMenuRequested()
	{
		if (!IsFocused())
			return;
		HideOptionTooltip();
		GetGame().GetCallqueue().Remove(OpenPauseMenu);
		GetGame().GetCallqueue().CallLater(OpenPauseMenu, 0);
	}

	override protected void OpenPauseMenu()
	{
		if (!GetGame().GetMenuManager().IsAnyDialogOpen() && IsFocused())
			ArmaReforgerScripted.OpenPauseMenu(false, true);
	}
}
