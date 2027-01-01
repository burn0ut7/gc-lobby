//! The game mode owns the cache. Only release this controller's presentation and pending callback.
modded class GC_LobbyPlayerController
{
	//------------------------------------------------------------------------------------------------
	void GC_ClearDebriefCache()
	{
		GC_LobbyPlayerController.Cast(this).GC_CloseDebriefView();
		GC_LobbyPlayerController.Cast(this).GC_ResetReportOwner();
	}

	//------------------------------------------------------------------------------------------------
	override void ShutdownLobbyPresentation()
	{
		GC_ClearDebriefCache();
		super.ShutdownLobbyPresentation();
	}
}
