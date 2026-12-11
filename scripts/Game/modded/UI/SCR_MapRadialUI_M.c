modded class SCR_MapRadialUI
{
	//------------------------------------------------------------------------------------------------
	override protected void OnInputMenuOpen(float value, EActionTrigger reason)
	{
		GC_BriefingMapCursorModule cursor = GC_BriefingMapCursorModule.Cast(m_CursorModule);
		if (cursor && cursor.BlocksMarkerInput())
			return;

		// Reject the input before the controller opens an empty placement menu.
		SCR_MapMarkersUI markers = SCR_MapMarkersUI.Cast(m_MapEntity.GetMapUIComponent(SCR_MapMarkersUI));
		if (GC_LobbyPhase.UsesBriefingLeaderMarkers() || (markers && markers.GC_IsMarkerPlacementBlocked()))
			return;

		super.OnInputMenuOpen(value, reason);
	}
}
