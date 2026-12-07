//! Attached only to the GC Lobby notification HUD. The native log calls this
//! for both incoming messages and messages restored from its history.
class GC_LobbyNotificationsLogComponent : SCR_NotificationsLogComponent
{
	//------------------------------------------------------------------------------------------------
	override protected bool OnNotification(SCR_NotificationData data)
	{
		if (!data || !GC_LobbyGameMode.GetGameMode())
			return false;

		// Resolve optional addon IDs by name because the numeric values depend on the loaded mods.
		string key = typename.EnumToString(ENotification, data.GetID());
		if (!key.StartsWith("ACE_") || key.StartsWith("ACE_FINGER_"))
			return false;

		return super.OnNotification(data);
	}

	//------------------------------------------------------------------------------------------------
	override protected void ShowSavingWarning(bool state)
	{
		// The native log receives save activity separately from notification messages.
	}
}
