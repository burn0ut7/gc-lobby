enum GC_EObjectiveChange
{
	COMPLETE,
	ADD_PROGRESS,
	SET_PROGRESS,
	FAIL,
	CANCEL,
	REVEAL,
	RENAME,
	REOPEN
}

[BaseContainerProps(), BaseContainerCustomStringTitleField("Objective Action")]
class GC_ObjectiveAction : GC_ActionBase
{
	[Attribute("", UIWidgets.EditBox, "Objective ID on the Lobby Manager. Runs during Match only.")]
	string m_sObjective;

	[Attribute("0", UIWidgets.ComboBox, "The first action reveals the objective. Reopen resets progress. Set progress can reverse a capture.", enumType: GC_EObjectiveChange)]
	GC_EObjectiveChange m_eChange;

	[Attribute("1", UIWidgets.EditBox, "Steps to add or set. Progress stops at the target and completes the task. Use a negative increment for lost ground.", "-1000 1000 1")]
	int m_iSteps;

	[Attribute("", UIWidgets.EditBox, "Optional new task name, without the progress counter. Required for Rename.")]
	string m_sNewTitle;

	//------------------------------------------------------------------------------------------------
	override GC_RuleAction BuildAction()
	{
		GC_ChangeObjective change = new GC_ChangeObjective();
		change.m_sId = m_sObjective;
		change.m_eChange = m_eChange;
		change.m_iSteps = m_iSteps;
		change.m_sNewTitle = m_sNewTitle;
		change.m_sNewTitle.TrimInPlace();
		GC_RuleAction action = new GC_RuleAction();
		action.m_eDo = GC_ERuleAction.CUSTOM_SCRIPT;
		action.m_sTextOrName = m_sObjective;
		action.m_Script = change;
		return action;
	}
}

class GC_ChangeObjective : GC_MissionScript
{
	string m_sId;
	GC_EObjectiveChange m_eChange;
	int m_iSteps;
	string m_sNewTitle;

	//------------------------------------------------------------------------------------------------
	override bool IsValid()
	{
		return !m_sId.IsEmpty() && m_eChange >= GC_EObjectiveChange.COMPLETE && m_eChange <= GC_EObjectiveChange.REOPEN
			&& m_iSteps >= -1000 && m_iSteps <= 1000 && m_sNewTitle.Length() <= 128
			&& (m_eChange != GC_EObjectiveChange.RENAME || !m_sNewTitle.IsEmpty());
	}

	//------------------------------------------------------------------------------------------------
	override bool Run(GC_LobbyManager manager)
	{
		return manager && manager.GC_UpdateObjective(this);
	}
}
