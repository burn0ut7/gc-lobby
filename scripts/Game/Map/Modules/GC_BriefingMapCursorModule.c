[BaseContainerProps()]
class GC_BriefingMapCursorModule : SCR_MapCursorModule
{
	protected bool m_bMenuFocused;
	protected Widget m_wMapFrame;

	void SetMenuFocused(bool focused)
	{
		if (m_bMenuFocused == focused)
			return;

		m_bMenuFocused = focused;
		if (focused)
			super.OnPauseMenuClosed();
		else
			super.OnPauseMenuOpened();
	}

	// Pause can close into Admin Tools while the underlying map is still covered.
	override protected void OnPauseMenuClosed()
	{
		if (m_bMenuFocused)
			super.OnPauseMenuClosed();
	}

	override void OnMapOpen(MapConfiguration config)
	{
		super.OnMapOpen(config);
		m_wMapFrame = config.RootWidgetRef.FindAnyWidget("MapFrame");
		m_bMenuFocused = true;
		MenuBase top = GetGame().GetMenuManager().GetTopMenu();
		SetMenuFocused(top && top.GetRootWidget() == config.RootWidgetRef);
	}

	//------------------------------------------------------------------------------------------------
	//! Map actions bypass widget click consumption. Only the exposed map owns pointer input.
	bool BlocksMarkerInput()
	{
		if (!GC_LobbyGameMode.GetGameMode())
			return false;

		MenuBase top = GetGame().GetMenuManager().GetTopMenu();
		if (!m_bMenuFocused || !top || !m_wMapFrame || top.GetRootWidget() != m_wMapFrame.GetParent())
			return true;
		if (!GetGame().GetInputManager().IsUsingMouseAndKeyboard())
			return false;

		Widget hit = WidgetManager.GetWidgetUnderCursor();
		while (hit)
		{
			if (hit == m_wMapFrame)
				return false;
			hit = hit.GetParent();
		}

		return true;
	}

	override protected void OnInputZoomWheelUp(float value, EActionTrigger reason)
	{
		if (IsPointerOverScrollableUI())
			return;

		super.OnInputZoomWheelUp(value, reason);
	}

	override protected void OnInputZoomWheelDown(float value, EActionTrigger reason)
	{
		if (IsPointerOverScrollableUI())
			return;

		super.OnInputZoomWheelDown(value, reason);
	}

	//! The map wheel actions bypass widget event propagation. Test the widgets
	//! beneath the pointer at action time so the block cannot become stale.
	protected bool IsPointerOverScrollableUI()
	{
		WorkspaceWidget workspace = GetGame().GetWorkspace();
		if (!workspace)
			return false;

		int mouseX;
		int mouseY;
		WidgetManager.GetMousePos(mouseX, mouseY);

		array<Widget> widgets = {};
		WidgetManager.TraceWidgets(mouseX, mouseY, workspace, widgets);
		foreach (Widget widget : widgets)
		{
			if (ScrollLayoutWidget.Cast(widget))
				return true;
		}

		return false;
	}
}
