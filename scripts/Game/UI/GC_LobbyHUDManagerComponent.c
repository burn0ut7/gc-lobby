[ComponentEditorProps(icon: HYBRID_COMPONENT_ICON)]
class GC_LobbyHUDManagerComponentClass : SCR_HUDManagerComponentClass
{
}

//! Lower the HUD only while a GC phase menu covers the world.
class GC_LobbyHUDManagerComponent : SCR_HUDManagerComponent
{
	protected bool m_bListening;
	protected Widget m_wLoweredLegacy;
	protected Widget m_wLoweredLayout;
	protected int m_iLegacyOrder;
	protected int m_iLayoutOrder;

	//------------------------------------------------------------------------------------------------
	override protected void OnInit(IEntity owner)
	{
		super.OnInit(owner);
		if (!GC_LobbyGameMode.GetGameMode() || GetGame().GetHUDManager() != this)
			return;

		SCR_MenuHelper.GetOnMenuOpened().Insert(OnMenuOpened);
		SCR_MenuHelper.GetOnMenuClose().Insert(OnMenuClosed);
		m_bListening = true;
		if (HasPhaseMenu())
			LowerHUD();
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsPhaseMenu(MenuBase menu)
	{
		return GC_Lobby_PreviewMenu.Cast(menu) || GC_Lobby_SlottingMenu.Cast(menu)
			|| GC_Lobby_VotingMenu.Cast(menu) || GC_Lobby_DebriefMenu.Cast(menu);
	}

	//------------------------------------------------------------------------------------------------
	protected bool HasPhaseMenu(MenuBase closing = null)
	{
		MenuManager menus = GetGame().GetMenuManager();
		if (!menus)
			return false;
		array<ChimeraMenuPreset> presets = {ChimeraMenuPreset.GC_Lobby_PreviewMenu, ChimeraMenuPreset.GC_Lobby_SlottingMenu,
			ChimeraMenuPreset.GC_Lobby_BriefingMenu, ChimeraMenuPreset.GC_Lobby_VotingMenu, ChimeraMenuPreset.GC_Lobby_DebriefMenu};
		foreach (ChimeraMenuPreset preset : presets)
		{
			MenuBase menu = menus.FindMenuByPreset(preset);
			if (menu && menu != closing)
				return true;
		}
		return false;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnMenuOpened(ChimeraMenuBase menu)
	{
		if (GC_LobbyGameMode.GetGameMode() && IsPhaseMenu(menu))
			LowerHUD();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnMenuClosed(ChimeraMenuBase menu)
	{
		if (IsPhaseMenu(menu) && !HasPhaseMenu(menu))
			RestoreHUD();
	}

	//------------------------------------------------------------------------------------------------
	protected void LowerHUD()
	{
		if (!m_wLoweredLegacy)
		{
			m_wLoweredLegacy = GetHUDRootWidget();
			if (m_wLoweredLegacy)
			{
				m_iLegacyOrder = m_wLoweredLegacy.GetZOrder();
				m_wLoweredLegacy.SetZOrder(-1);
			}
		}
		if (m_wLoweredLayout)
			return;
		SCR_HUDManagerLayoutHandler handler = SCR_HUDManagerLayoutHandler.Cast(FindHandler(SCR_HUDManagerLayoutHandler));
		if (handler && handler.GetActiveLayout())
			m_wLoweredLayout = handler.GetActiveLayout().GetRootWidget();
		if (m_wLoweredLayout)
		{
			m_iLayoutOrder = m_wLoweredLayout.GetZOrder();
			m_wLoweredLayout.SetZOrder(-2);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void RestoreHUD()
	{
		if (m_wLoweredLegacy && m_wLoweredLegacy.GetZOrder() == -1)
			m_wLoweredLegacy.SetZOrder(m_iLegacyOrder);
		if (m_wLoweredLayout && m_wLoweredLayout.GetZOrder() == -2)
			m_wLoweredLayout.SetZOrder(m_iLayoutOrder);
		m_wLoweredLegacy = null;
		m_wLoweredLayout = null;
	}

	//------------------------------------------------------------------------------------------------
	void ~GC_LobbyHUDManagerComponent()
	{
		if (!m_bListening)
			return;
		SCR_MenuHelper.GetOnMenuOpened().Remove(OnMenuOpened);
		SCR_MenuHelper.GetOnMenuClose().Remove(OnMenuClosed);
		RestoreHUD();
	}
}
