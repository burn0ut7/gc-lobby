//! Mission makers define the task once. The native replicated task owns its live progress and state.
[BaseContainerProps(), BaseContainerCustomTitleField("m_sTitle")]
class GC_MissionObjective
{
	[Attribute("", UIWidgets.EditBox, "Unique short name used by Objective actions and conditions. Keep this stable when changing the title.")]
	string m_sId;

	[Attribute("", UIWidgets.Auto, "The faction that sees this task during briefing and Match and receives its score.")]
	FactionKey m_sFaction;

	[Attribute("", UIWidgets.EditBox, "Task name. Multi-step tasks automatically show progress, e.g. Secure crossings (2/3).")]
	string m_sTitle;

	[Attribute("", UIWidgets.EditBoxMultiline, "Optional orders for the briefing and task journal.")]
	string m_sDescription;

	[Attribute("1", UIWidgets.EditBox, "Steps needed to complete this objective. Use Add progress or Set progress from mission events.", "1 1000 1")]
	int m_iTarget;

	[Attribute("0", UIWidgets.CheckBox, "On a neutral ending this side must complete every required objective to win. Cancelled and unrevealed tasks are ignored. Explicit mission outcomes take priority.")]
	bool m_bRequiredForVictory;

	[Attribute("1", UIWidgets.EditBox, "Relative importance within this faction. 0 excludes the task from scoring. Required objectives still decide the outcome.", "0 100 1")]
	int m_iWeight;

	[Attribute("0", UIWidgets.CheckBox, "Award proportional credit for unfinished steps. Failed tasks earn nothing. Cancelled tasks do not count.")]
	bool m_bPartialCredit;

	[Attribute("0", UIWidgets.CheckBox, "Withhold from briefing and journal until the first Objective action. Unrevealed tasks do not count.")]
	bool m_bHidden;

	[Attribute("", UIWidgets.EditBox, "Optional named world entity. Show the task on the map at its position when revealed. Blank uses the journal only.")]
	string m_sMapAnchor;

	protected SCR_Task m_Task;
	protected string m_sNewTitle;
	protected int m_iResolvedAt = -1;
	protected static const ResourceName TASK_PREFAB = "{CF6A2A13DF7B1018}Prefabs/Tasks/ExtendedTask.et";

	//------------------------------------------------------------------------------------------------
	bool IsValid()
	{
		return !SCR_StringHelper.IsEmptyOrWhiteSpace(m_sId) && m_sId.Length() <= 64
			&& !SCR_StringHelper.IsEmptyOrWhiteSpace(m_sTitle) && m_sTitle.Length() <= 128
			&& m_sDescription.Length() <= 1024 && m_iTarget >= 1 && m_iTarget <= 1000
			&& m_iWeight >= 0 && m_iWeight <= 100 && !m_sFaction.IsEmpty()
			&& GetGame().GetFactionManager().GetFactionByKey(m_sFaction);
	}

	//------------------------------------------------------------------------------------------------
	SCR_Task GetTask()
	{
		return m_Task;
	}

	//------------------------------------------------------------------------------------------------
	string Title()
	{
		if (!m_sNewTitle.IsEmpty())
			return m_sNewTitle;
		return m_sTitle;
	}

	//------------------------------------------------------------------------------------------------
	int ResolvedAt()
	{
		return m_iResolvedAt;
	}

	//------------------------------------------------------------------------------------------------
	int Progress()
	{
		if (!m_Task)
			return 0;
		if (m_Task.GetTaskState() == SCR_ETaskState.COMPLETED)
			return m_iTarget;
		return Math.Round(SCR_TaskSystem.GetInstance().GetTaskProgress(m_Task) * m_iTarget / 100.0);
	}

	//------------------------------------------------------------------------------------------------
	protected void RefreshTitle()
	{
		string label = Title();
		if (m_iTarget > 1)
			label = string.Format("%1 (%2/%3)", label, Progress(), m_iTarget);
		if (m_Task.GetTaskName() != label)
			m_Task.SetTaskName(label);
	}

	//------------------------------------------------------------------------------------------------
	bool Reveal()
	{
		SCR_TaskSystem tasks = SCR_TaskSystem.GetInstance();
		if (!tasks || !Replication.IsServer())
			return false;
		if (m_Task)
			return true;

		IEntity anchor;
		vector position;
		if (!m_sMapAnchor.IsEmpty())
		{
			anchor = GetGame().GetWorld().FindEntityByName(m_sMapAnchor);
			if (anchor)
				position = anchor.GetOrigin();
			else
				PrintFormat("GC | Objective %1 | Missing map anchor %2, using journal only", m_sId, m_sMapAnchor, level: LogLevel.WARNING);
		}
		m_Task = tasks.CreateTask(TASK_PREFAB, "GC_Objective_" + m_sId, "", "", position);
		if (!m_Task)
			return false;

		tasks.SetTaskVisibility(m_Task, SCR_ETaskVisibility.FACTION);
		tasks.SetTaskOwnership(m_Task, SCR_ETaskOwnership.FACTION);
		if (!anchor)
			tasks.SetTaskUIVisibility(m_Task, SCR_ETaskUIVisibility.LIST_ONLY);
		tasks.AddTaskFaction(m_Task, m_sFaction);
		tasks.ShowProgressForTask(m_Task, m_iTarget > 1);
		if (!m_sDescription.IsEmpty())
			m_Task.SetTaskDescription(m_sDescription);
		RefreshTitle();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Called only by the authoritative manager. Explicit Set or Reopen can reverse a capture.
	bool Apply(GC_EObjectiveChange change, int amount, string title, int elapsed)
	{
		if (!Reveal())
			return false;
		SCR_TaskSystem tasks = SCR_TaskSystem.GetInstance();
		SCR_ETaskState state = m_Task.GetTaskState();
		bool terminal = state == SCR_ETaskState.COMPLETED || state == SCR_ETaskState.FAILED || state == SCR_ETaskState.CANCELLED;
		if (terminal && change != GC_EObjectiveChange.REOPEN && change != GC_EObjectiveChange.RENAME && change != GC_EObjectiveChange.SET_PROGRESS)
			return false;

		switch (change)
		{
			case GC_EObjectiveChange.COMPLETE:
				tasks.SetTaskProgress(m_Task, 100);
				break;
			case GC_EObjectiveChange.FAIL:
				tasks.SetTaskState(m_Task, SCR_ETaskState.FAILED);
				break;
			case GC_EObjectiveChange.CANCEL:
				tasks.SetTaskState(m_Task, SCR_ETaskState.CANCELLED);
				break;
			case GC_EObjectiveChange.ADD_PROGRESS:
			case GC_EObjectiveChange.SET_PROGRESS:
			case GC_EObjectiveChange.REOPEN:
				int steps = amount;
				if (change == GC_EObjectiveChange.ADD_PROGRESS)
					steps += Progress();
				else if (change == GC_EObjectiveChange.REOPEN)
					steps = 0;
				steps = Math.ClampInt(steps, 0, m_iTarget);
				tasks.SetTaskProgress(m_Task, 100.0 * steps / m_iTarget);
				// Native progress may cache the state before the last increment or ignore a repeated value.
				if (steps == 0 && m_Task.GetTaskState() != SCR_ETaskState.CREATED && m_Task.GetTaskAssigneeCount() == 0)
					tasks.SetTaskState(m_Task, SCR_ETaskState.CREATED);
				else if (terminal && steps > 0 && steps < m_iTarget && m_Task.GetTaskState() != SCR_ETaskState.PROGRESSED)
					tasks.SetTaskState(m_Task, SCR_ETaskState.PROGRESSED);
				break;
		}

		if (!title.IsEmpty())
			m_sNewTitle = title;
		RefreshTitle();
		SCR_ETaskState current = m_Task.GetTaskState();
		if (current != state)
		{
			m_iResolvedAt = -1;
			if (current == SCR_ETaskState.COMPLETED || current == SCR_ETaskState.FAILED || current == SCR_ETaskState.CANCELLED)
				m_iResolvedAt = Math.Max(0, elapsed);
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	void Release()
	{
		SCR_TaskSystem tasks = SCR_TaskSystem.GetInstance();
		if (m_Task && tasks && Replication.IsServer())
			tasks.DeleteTask(m_Task);
		m_Task = null;
	}
}
