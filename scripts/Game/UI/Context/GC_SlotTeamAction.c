//! CSI's own settings panel requires a player ID. These choices also target vacant roles.
class GC_SlotTeamAction : GC_ContextMenuAction
{
	protected int m_iTeam;
	protected string m_sLabel;

	//------------------------------------------------------------------------------------------------
	void GC_SlotTeamAction(int team = -1, string label = "Set team color")
	{
		m_iTeam = team;
		m_sLabel = label;
	}

	//------------------------------------------------------------------------------------------------
	static void CollectChoices(out array<ref GC_ContextMenuAction> actions)
	{
		actions.Insert(new GC_SlotTeamAction(GC_ESlotTeam.RED, "Red"));
		actions.Insert(new GC_SlotTeamAction(GC_ESlotTeam.BLUE, "Blue"));
		actions.Insert(new GC_SlotTeamAction(GC_ESlotTeam.YELLOW, "Yellow"));
		actions.Insert(new GC_SlotTeamAction(GC_ESlotTeam.GREEN, "Green"));
		actions.Insert(new GC_SlotTeamAction(GC_ESlotTeam.NONE, "No team"));
#ifdef CSI_CoalitionSquadInterface
		array<int> teams = {};
		SCR_Enum.GetEnumValues(CSI_EColorTeam, teams);
		foreach (int team : teams)
		{
			if (team <= GC_ESlotTeam.YELLOW)
				continue;

			string label = SCR_Enum.GetEnumName(CSI_EColorTeam, team);
			label.Replace("GCC_", "");
			label.Replace("_", " ");
			actions.Insert(new GC_SlotTeamAction(team, label));
		}
#endif
	}

	//------------------------------------------------------------------------------------------------
	override string GetLabel(GC_ContextMenuContext context)
	{
		if (context.GetSlot() && m_iTeam == context.GetSlot().GetTeamColor())
			return m_sLabel + "  (current)";

		return m_sLabel;
	}

	//------------------------------------------------------------------------------------------------
	override bool CanExecute(GC_ContextMenuContext context)
	{
		if (!context || (context.GetTargetType() != GC_EContextTargetType.SLOT && context.GetTargetType() != GC_EContextTargetType.PLAYER))
			return false;

		GC_Slot slot = context.GetSlot();
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager || !manager.CanSetSlotTeam(context.GetRequesterPlayerId(), slot))
			return false;

		return context.GetTargetType() == GC_EContextTargetType.SLOT || slot.GetPlayerId() == context.GetPlayerId();
	}

	//------------------------------------------------------------------------------------------------
	bool OpensPicker()
	{
		return m_iTeam < 0;
	}

	//------------------------------------------------------------------------------------------------
	void TintChoice(ImageWidget icon)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager || OpensPicker())
			return;

		Color tint = manager.GetSlotTeamTint(m_iTeam);
		if (!tint)
			return;

		icon.SetColor(tint);
		icon.SetVisible(true);
	}

	//------------------------------------------------------------------------------------------------
	override void Execute(GC_ContextMenuContext context)
	{
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (controller && !OpensPicker() && CanExecute(context))
			controller.RequestSlotTeam(context.GetSlot().GetID(), m_iTeam);
	}
}
