//! Optional HUD integrations can retain a previously displayed row while its role is still claimed.
class GC_SquadHudRosterComponentClass : ScriptComponentClass
{
}

class GC_SquadHudRosterComponent : ScriptComponent
{
	bool RetainMember(SCR_AIGroup group, int playerId)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!group || !manager || manager.GetOwner() != GetOwner() || manager.GetLobbyPhase() != SCR_EGameModeState.GAME)
			return false;
		if (!GetGame().GetPlayerManager().IsPlayerConnected(playerId))
			return false;

		GC_Slot slot = manager.GetSlotByPlayerId(playerId);
		return slot && slot.GetGroup() == group;
	}
}
