class GC_AdminOpenToolsAction : GC_ContextMenuAction
{
	//------------------------------------------------------------------------------------------------
	override string GetGroupLabel(GC_ContextMenuContext context)
	{
		return "ADMIN";
	}

	//------------------------------------------------------------------------------------------------
	override string GetLabel(GC_ContextMenuContext context)
	{
		return "Open Admin Tools";
	}

	//------------------------------------------------------------------------------------------------
	override bool IsVisible(GC_ContextMenuContext context)
	{
		return context && GC_LobbyManager.GetManager() && SCR_Global.IsAdmin(context.GetRequesterPlayerId());
	}

	//------------------------------------------------------------------------------------------------
	override bool CanExecute(GC_ContextMenuContext context)
	{
		return IsVisible(context);
	}

	// A stale target should clear the preselection when opening the workspace.
	protected int GetCurrentTarget(GC_ContextMenuContext context)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		int playerId = context.GetPlayerId();
		GC_Slot slot = context.GetSlot();
		if (slot || context.GetTargetType() == GC_EContextTargetType.SLOT)
		{
			if (!slot || manager.GetSlot(slot.GetID()) != slot || slot.GetUUID() != context.GetPlayerIdentity())
				return -1;
			playerId = slot.GetPlayerId();
		}

		if (playerId <= 0 || context.GetPlayerIdentity().IsEmpty() || !GetGame().GetPlayerManager().IsPlayerConnected(playerId)
			|| manager.GetPlayerVoiceIdentity(playerId) != context.GetPlayerIdentity())
			return -1;
		return playerId;
	}

	//------------------------------------------------------------------------------------------------
	override void Execute(GC_ContextMenuContext context)
	{
		if (!CanExecute(context))
			return;
		int target = GetCurrentTarget(context);
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (target <= 0 && context.GetTargetType() == GC_EContextTargetType.ENTITY && manager.GetPlayableCharacterGroup(context.GetEntity()))
		{
			GC_AdminToolsComponent.ReviewMakePlayable(context.GetEntity());
			return;
		}
		GC_AdminToolsComponent.Open(target, false, context);
	}
}
