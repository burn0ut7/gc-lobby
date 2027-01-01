//! Presentation for the existing authoritative mission-ending owner.
class GC_AdminEndingComponent : SCR_ScriptedWidgetComponent
{
	protected GC_LobbyPlayerController m_Controller;
	protected GC_AdminSearchFilter m_Result;
	protected GC_AdminSearchFilter m_Faction;
	protected int m_iRevision;
	protected int m_iPending = -1;
	protected int m_iPoll = -1;
	protected bool m_bActive;
	protected bool m_bEnding;
	protected bool m_bReceived;
	protected bool m_bManual;

	//------------------------------------------------------------------------------------------------
	override void HandlerAttached(Widget w)
	{
		super.HandlerAttached(w);
		m_Controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		m_Result = GC_AdminSearchFilter.Cast(w.FindAnyWidget("EndResult").FindHandler(GC_AdminSearchFilter));
		m_Faction = GC_AdminSearchFilter.Cast(w.FindAnyWidget("EndFaction").FindHandler(GC_AdminSearchFilter));
		EditBoxWidget.Cast(m_Result.GetRootWidget().FindAnyWidget("FilterInput")).SetPlaceholderText("Choose result");
		EditBoxWidget.Cast(m_Faction.GetRootWidget().FindAnyWidget("FilterInput")).SetPlaceholderText("Choose faction");
		m_Result.m_OnFilterChanged.Insert(RefreshChoice);
		Bind("EndManual", "Manual result");
		SetManual(false);
		Bind("EndStart", "Start countdown");
		Bind("EndCancel", "Cancel ending");
		Bind("EndNow", "Finish countdown now");
		EditBoxWidget.Cast(w.FindAnyWidget("EndSeconds")).SetText("120");
		if (m_Controller)
			m_Controller.m_GC_OnBoundaryResult.Insert(OnResult);
		GetGame().GetCallqueue().CallLater(Poll, 1000, true);
	}

	//------------------------------------------------------------------------------------------------
	protected void Bind(string name, string label)
	{
		SCR_ButtonTextComponent button = SCR_ButtonTextComponent.GetButtonText(name, m_wRoot);
		button.SetText(label);
		button.m_OnClicked.Insert(OnAction);
	}

	//------------------------------------------------------------------------------------------------
	protected bool HasAccess()
	{
		return GC_LobbyGameMode.GetGameMode() && GC_AdminSession.HasAccess(m_Controller);
	}

	protected void SetManual(bool manual)
	{
		m_bManual = manual;
		SCR_ButtonTextComponent.GetButtonText("EndManual", m_wRoot).SetToggled(manual, false, false);
		m_Result.CloseList();
		m_Faction.CloseList();
		m_Result.SetContextChoice("", "");
		if (manual)
		{
			array<string> labels = {"Choose result"}, values = {""}, terms = {""};
			for (int code = GC_EManualResult.DECISIVE_VICTORY; code <= GC_EManualResult.PYRRHIC_DEFEAT; code++)
			{
				GC_ManualResult option = new GC_ManualResult(code, "");
				labels.Insert(option.Title());
				values.Insert(code.ToString());
				terms.Insert("");
			}
			m_Result.SetChoices(labels, values, terms);
		}
		else
			m_Result.SetChoices({"Choose result", "Mission complete", "Faction victory", "Faction defeat", "Faction draw", "Mission failed"}, {"", "0", "1", "2", "3", "4"}, {"", "", "", "", "", ""});
		RefreshChoice();
	}

	protected void RefreshChoice()
	{
		int code;
		if (m_Result.HasChoice())
		{
			string selected = m_Result.GetFilterValue();
			if (!selected.IsEmpty())
				code = selected.ToInt();
		}
		bool chosen = m_Result.HasChoice() && GC_ManualResult.IsManual(code);
		bool draw = chosen && code == GC_EManualResult.DRAW;
		m_Faction.GetRootWidget().SetVisible(!draw);
		m_wRoot.FindAnyWidget("EndFactionLabel").SetVisible(!draw);
		string hint;
		if (draw)
			hint = "All factions draw. No winner.";
		else if (chosen && code < GC_EManualResult.DRAW)
			hint = "All other factions receive the matching defeat.";
		else if (chosen)
			hint = "All other factions receive the matching victory.";
		else if (m_bManual)
			hint = "Choose the exact result. Automatic grading will be skipped.";
		TextWidget.Cast(m_wRoot.FindAnyWidget("EndHint")).SetText(hint);
	}

	//------------------------------------------------------------------------------------------------
	void SetActive(bool active)
	{
		bool opening = active && !m_bActive;
		m_bActive = active;
		m_wRoot.SetVisible(active);
		if (!active)
		{
			m_Result.CloseList();
			m_Faction.CloseList();
		}
		if (!opening)
			return;
		RefreshFactions();
		Poll();
	}

	//------------------------------------------------------------------------------------------------
	void RefreshFactions()
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!m_bActive || !manager)
			return;
		array<Faction> factions = manager.GetRegisteredFactions();
		array<string> labels = {"Choose faction"}, values = {""}, terms = {""};
		foreach (Faction faction : factions)
		{
			labels.Insert(WidgetManager.Translate(faction.GetFactionName()));
			values.Insert(faction.GetFactionKey());
			terms.Insert(faction.GetFactionKey());
		}
		m_Faction.SetChoices(labels, values, terms);
	}

	//------------------------------------------------------------------------------------------------
	protected void Poll()
	{
		if (!m_bActive || !HasAccess() || m_iPending >= 0 || m_iPoll >= 0)
			return;
		m_iPoll = m_Controller.ReserveAdminPlayerToolRequest();
		array<string> factions = {};
		m_Controller.GC_RequestBoundary("status", "", "", 0, factions, m_iPoll);
	}

	//------------------------------------------------------------------------------------------------
	protected void Status(string text)
	{
		TextWidget.Cast(m_wRoot.FindAnyWidget("EndStatus")).SetText(text);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnResult(int requestId, string outcome, string snapshot)
	{
		if (requestId == m_iPoll)
			m_iPoll = -1;
		else if (requestId == m_iPending)
			m_iPending = -1;
		else
			return;
		if (!outcome.IsEmpty())
			Status(outcome);
		JsonLoadContext json = new JsonLoadContext(false);
		float remaining;
		string announcement;
		m_bReceived = !snapshot.IsEmpty() && json.LoadFromString(snapshot);
		if (m_bReceived)
		{
			json.ReadValue("endingRevision", m_iRevision);
			json.ReadValue("ending", m_bEnding);
			json.ReadValue("remaining", remaining);
			json.ReadValue("announcement", announcement);
		}
		string timer = "No mission ending scheduled";
		if (m_bEnding)
			timer = announcement + "  ·  " + Math.Ceil(remaining).ToString() + " seconds";
		TextWidget.Cast(m_wRoot.FindAnyWidget("EndCountdown")).SetText(timer);
		bool enabled = HasAccess() && m_bReceived && GC_LobbyGameMode.GetGameMode().GetState() == SCR_EGameModeState.GAME;
		SCR_ButtonTextComponent.GetButtonText("EndManual", m_wRoot).SetEnabled(enabled);
		SCR_ButtonTextComponent start = SCR_ButtonTextComponent.GetButtonText("EndStart", m_wRoot);
		if (m_bEnding)
			start.SetText("Replace countdown");
		else
			start.SetText("Start countdown");
		start.SetEnabled(enabled);
		SCR_ButtonTextComponent.GetButtonText("EndNow", m_wRoot).SetEnabled(enabled && m_bEnding);
		SCR_ButtonTextComponent.GetButtonText("EndCancel", m_wRoot).SetEnabled(enabled && m_bEnding);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnAction(SCR_ButtonBaseComponent button)
	{
		if (!HasAccess() || !m_bReceived || m_iPending >= 0)
			return;
		string name = button.GetRootWidget().GetName();
		if (name == "EndManual")
		{
			SetManual(!m_bManual);
			m_Result.OpenList();
			return;
		}
		m_iPoll = -1;
		if (name == "EndCancel" || name == "EndNow")
		{
			m_iPending = m_Controller.ReserveAdminPlayerToolRequest();
			array<string> factions = {};
			string action = "ending-cancel";
			if (name == "EndNow")
				action = "ending-force";
			m_Controller.GC_RequestBoundary(action, m_iRevision.ToString(), "", 0, factions, m_iPending);
			return;
		}
		string result = m_Result.GetFilterValue();
		if (!m_Result.HasChoice() || result.IsEmpty())
		{
			Status("Choose a mission result.");
			return;
		}
		string faction = m_Faction.GetFilterValue();
		int code = result.ToInt();
		bool needsFaction = (code > 0 && code < 4) || (GC_ManualResult.IsManual(code) && code != GC_EManualResult.DRAW);
		if (!needsFaction)
			faction = "";
		if (needsFaction && (!m_Faction.HasChoice() || faction.IsEmpty()))
		{
			Status("Choose the faction for this result.");
			return;
		}
		string seconds = EditBoxWidget.Cast(m_wRoot.FindAnyWidget("EndSeconds")).GetText();
		int duration = seconds.ToInt();
		if (seconds != duration.ToString() || duration < 1 || duration > 3600)
		{
			Status("Enter whole seconds from 1 to 3600.");
			return;
		}
		string message = MultilineEditBoxWidget.Cast(m_wRoot.FindAnyWidget("EndMessage")).GetText();
		m_iPending = m_Controller.ReserveAdminPlayerToolRequest();
		Status("Waiting for server...");
		m_Controller.GC_RequestMissionEnding(m_iRevision, code, faction, message, duration, m_iPending);
	}

	//------------------------------------------------------------------------------------------------
	override void HandlerDeattached(Widget w)
	{
		GetGame().GetCallqueue().Remove(Poll);
		if (m_Result)
			m_Result.m_OnFilterChanged.Remove(RefreshChoice);
		if (m_Controller)
			m_Controller.m_GC_OnBoundaryResult.Remove(OnResult);
		super.HandlerDeattached(w);
	}
}
