[BaseContainerProps(), BaseContainerCustomStringTitleField("Objective Condition")]
class GC_ObjectiveCondition : GC_ConditionBase
{
	[Attribute("", UIWidgets.EditBox, "Objective ID on the Lobby Manager. Checked once per second during Match.")]
	string m_sObjective;

	[Attribute("0", UIWidgets.ComboBox, "Unrevealed tasks never pass.", enums: {ParamEnum("Completed", "0"), ParamEnum("Failed", "1"), ParamEnum("At least this many steps", "2"), ParamEnum("Cancelled", "3")})]
	int m_iCheck;

	[Attribute("1", UIWidgets.EditBox, "Minimum progress for a step check.", "1 1000 1")]
	int m_iSteps;

	//------------------------------------------------------------------------------------------------
	override GC_RuleCondition BuildCheck(int depth = 0)
	{
		GC_CheckObjective condition = new GC_CheckObjective();
		condition.m_sId = m_sObjective;
		condition.m_iCheck = m_iCheck;
		condition.m_iSteps = m_iSteps;
		GC_CustomScriptCondition sample = new GC_CustomScriptCondition();
		sample.m_Script = condition;
		return sample.BuildCheck(depth);
	}
}

class GC_CheckObjective : GC_MissionScript
{
	string m_sId;
	int m_iCheck;
	int m_iSteps;

	//------------------------------------------------------------------------------------------------
	override bool IsValid()
	{
		return !m_sId.IsEmpty() && m_iCheck >= 0 && m_iCheck <= 3 && m_iSteps > 0 && m_iSteps <= 1000;
	}

	//------------------------------------------------------------------------------------------------
	override bool Run(GC_LobbyManager manager)
	{
		if (!manager)
			return false;
		GC_MissionObjective objective = manager.GC_FindObjective(m_sId);
		if (!objective || !objective.GetTask())
			return false;
		SCR_ETaskState state = objective.GetTask().GetTaskState();
		switch (m_iCheck)
		{
			case 0: return state == SCR_ETaskState.COMPLETED;
			case 1: return state == SCR_ETaskState.FAILED;
			case 2: return state != SCR_ETaskState.CANCELLED && state != SCR_ETaskState.FAILED && objective.Progress() >= m_iSteps;
			case 3: return state == SCR_ETaskState.CANCELLED;
		}
		return false;
	}
}
