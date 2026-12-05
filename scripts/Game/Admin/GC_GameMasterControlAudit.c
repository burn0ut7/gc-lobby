//! Native possession notifications also cover saved-character restoration. The
//! stock Edit mode's action list is global and exposes no action-result invoker.
//! Audit the specific context action here, scoped to GC Lobby authority.
modded class SCR_ContextActionsEditorComponent
{
	//------------------------------------------------------------------------------------------------
	override protected void ActionPerform(SCR_BaseEditorAction action, SCR_EditableEntityComponent hoveredEntityComponent,
		set<SCR_EditableEntityComponent> selectedEntityComponents, vector cursorWorldPosition, int flags, int param)
	{
		GC_LobbyManager lobby = GC_LobbyManager.GetManager();
		SCR_PlayerController controller;
		IEntity previous;
		if (Replication.IsServer() && lobby && SCR_TakeControlContextAction.Cast(action))
		{
			controller = GC_GetAuditedTakeControlOwner(param);
			if (controller)
				previous = controller.GetControlledEntity();
		}

		super.ActionPerform(action, hoveredEntityComponent, selectedEntityComponents, cursorWorldPosition, flags, param);
		if (!controller || GC_LobbyManager.GetManager() != lobby || GC_GetAuditedTakeControlOwner(param) != controller)
			return;

		IEntity controlled = controller.GetControlledEntity();
		if (!ChimeraCharacter.Cast(controlled) || controlled.IsDeleted() || controlled == previous || !controller.IsPossessing())
			return;

		GC_AdminActionLogger.Log(controller.GetPlayerId(), "gm-take-control", "unit=" + GC_AdminGearAudit.Entity(controlled), "applied");
	}

	//------------------------------------------------------------------------------------------------
	protected SCR_PlayerController GC_GetAuditedTakeControlOwner(int playerId)
	{
		SCR_EditorManagerEntity editor = GetManager();
		if (playerId <= 0 || !editor || editor.GetPlayerID() != playerId)
			return null;
		PlayerManager players = GetGame().GetPlayerManager();
		if (!players.IsPlayerConnected(playerId))
			return null;
		return SCR_PlayerController.Cast(players.GetPlayerController(playerId));
	}
}
