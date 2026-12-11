modded class SCR_VONController
{
	//------------------------------------------------------------------------------------------------
	protected bool GC_IsLobbySpectator()
	{
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetOwner());
		if (!controller || !GC_LobbyManager.GetManager())
			return false;

		IEntity body = controller.GetControlledEntity();
		return body && body.FindComponent(GC_LobbySpectatorBodyComponent);
	}

	//------------------------------------------------------------------------------------------------
	//! Shared PTT actions still reach native input listeners with VON disabled. Block
	//! before entry activation, which radio addons can replace without calling super.
	override protected void ActivateVON(EVONTransmitType transmitType)
	{
		if (!GC_IsLobbySpectator())
			super.ActivateVON(transmitType);
	}

	//------------------------------------------------------------------------------------------------
	//! Cycling a selected radio bypasses the transmit-type overload.
	override protected bool ActivateVON(notnull SCR_VONEntry entry, EVONTransmitType transmitType = EVONTransmitType.NONE)
	{
		if (GC_IsLobbySpectator())
			return false;
		return super.ActivateVON(entry, transmitType);
	}

	//------------------------------------------------------------------------------------------------
	override void AddEntry(SCR_VONEntry entry)
	{
		//! The lobby transport is not a selectable gameplay radio. Its fixed
		//! admin receiver and spectator channels are owned by the lobby controller.
		SCR_VONEntryRadio lobbyEntry = SCR_VONEntryRadio.Cast(entry);
		if (GC_LobbyGameMode.GetGameMode() && lobbyEntry && lobbyEntry.GetTransceiver())
		{
			BaseRadioComponent lobbyRadio = lobbyEntry.GetTransceiver().GetRadio();
			GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetOwner());
			if (controller && lobbyRadio && lobbyRadio.GetOwner() && lobbyRadio.GetOwner().GetPrefabData() && lobbyRadio.GetOwner().GetPrefabData().GetPrefabName() == GC_LobbyRadio.PREFAB)
			{
				controller.ApplyLobbyRadio();
				return;
			}
		}
		super.AddEntry(entry);
	}
}
