//! Pause opens over the focused phase screen so resuming returns to the same view.
class GC_LobbyPhaseMenu : ChimeraMenuBase
{
	//------------------------------------------------------------------------------------------------
	override void OnMenuFocusGained()
	{
		super.OnMenuFocusGained();
		GetGame().GetInputManager().AddActionListener(UIConstants.MENU_ACTION_BACK, EActionTrigger.DOWN, RequestPhasePause);
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuFocusLost()
	{
		GetGame().GetInputManager().RemoveActionListener(UIConstants.MENU_ACTION_BACK, EActionTrigger.DOWN, RequestPhasePause);
		GetGame().GetCallqueue().Remove(OpenPhasePause);
		super.OnMenuFocusLost();
	}

	//------------------------------------------------------------------------------------------------
	protected void RequestPhasePause()
	{
		// Opening after the back event prevents that same press from dismissing Pause.
		if (!IsFocused())
			return;
		GetGame().GetCallqueue().Remove(OpenPhasePause);
		GetGame().GetCallqueue().CallLater(OpenPhasePause, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void OpenPhasePause()
	{
		if (IsFocused() && GC_LobbyGameMode.GetGameMode() && !GetGame().GetMenuManager().IsAnyDialogOpen())
			ArmaReforgerScripted.OpenPauseMenu(false, true);
	}
}
