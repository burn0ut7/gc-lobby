//! Cached final-mission views; UI filtering never calls gameplay collectors.
class GC_DebriefPlayerRow
{
	string m_sId;
	string m_sName;
	string m_sFaction;
	ref array<string> m_aValues = {};
}

class GC_Lobby_DebriefMenu : GC_LobbyPhaseMenu
{
	protected GC_LobbyPlayerController m_Controller;
	protected ref GC_MissionReviewPanel m_Review;
	protected ref map<SCR_ButtonBaseComponent, string> m_mSelections = new map<SCR_ButtonBaseComponent, string>();
	protected ref map<SCR_ButtonBaseComponent, string> m_mRows = new map<SCR_ButtonBaseComponent, string>();
	protected ref array<SCR_ButtonBaseComponent> m_aActions = {};
	protected ref array<ref GC_DebriefPlayerRow> m_aPlayers = {};
	protected ref set<int> m_PlayerPages = new set<int>();
	protected ref set<int> m_CombatPages = new set<int>();
	protected ref array<string> m_aCombat = {};
	protected static const int DETAIL_FIELDS = 19;
	protected ref array<string> m_aValues = {};
	protected ref array<string> m_aLabels = {"#GC-Report_PlayerKills", "#GC-Report_AIKills", "#GC-Report_Assists", "#GC-Report_Deaths", "#GC-Report_Alive", "#GC-Report_Aid", "#GC-Report_Projectiles"};
	protected ref GC_DebriefMission m_Mission = new GC_DebriefMission();
	protected GC_AdminSearchFilter m_MissionFilter;
	protected EditBoxWidget m_Search;
	protected SCR_EventHandlerComponent m_SearchEvents;
	protected string m_sHighlight;
	protected string m_sPriorPage;
	protected int m_iVoteSeconds = -1;
	protected bool m_bFromSummary;
	protected float m_fOverviewScroll;
	protected GC_AdminSearchFilter m_Sort;
	protected GC_AdminSearchFilter m_EventFilter;
	protected string m_sSelection = "summary";
	protected string m_sSubject;
	protected string m_sPlayerName;
	protected string m_sView = "summary";
	protected string m_sReportKey;
	protected string m_sCombatPrefix;
	protected string m_sPlayerStatus;
	protected static const int INCIDENT_FIELDS = 8;
	protected ref array<string> m_aIncidents = {};
	protected string m_sIncidentStatus;
	protected int m_iIncidentNext;
	protected int m_iPlayerNext;
	protected int m_iCombatNext;
	protected int m_iCombatStart;
	protected ref array<int> m_aCombatStarts = {};
	protected bool m_bCombatLoading;
	protected bool m_bDescending;

	//------------------------------------------------------------------------------------------------
	override void OnMenuOpen()
	{
		super.OnMenuOpen();
		m_MenuChat = new GC_LobbyMenuChat();
		m_MenuChat.Start(this);
		Widget root = GetRootWidget();
		Widget voiceDrawer = root.FindAnyWidget("DebriefVoiceSlideOut");
		if (voiceDrawer)
		{
			GC_SlideOutComponent drawer = GC_SlideOutComponent.Cast(voiceDrawer.FindHandler(GC_SlideOutComponent));
			if (drawer)
				drawer.CollapseOnOpen();
		}

		m_Controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		TextWidget.Cast(root.FindAnyWidget("ReportMission")).SetText(MissionName());
		AddSelection("#GC-Report_Overview", "summary", "scenarios");
		AddSelection("#GC-Report_Players", "players", "players");
		AddSelection("#GC-Report_YourStats", "", "player");
		AddSelection("#GC-Report_Activity", "activity", "listView");
		GC_IncidentReportComponent incidents = GC_IncidentReportComponent.GetInstance();
		if (incidents)
			AddSelection(incidents.GetTitle(), "incidents", "warning");
		AddSelection("#GC-Review_Title", "review", "comments");
		m_Review = new GC_MissionReviewPanel(root.FindAnyWidget("MissionReview"), m_Controller);
		Bind("MissionVote", "#GC-Report_Vote");
		Bind("DebriefBack", "#GC-Report_Back");
		Bind("PlayerActivity", "#GC-Report_Activity");
		Bind("ActivityNewer", "#GC-Report_Newer");
		Bind("ActivityOlder", "#GC-Report_Older");
		Bind("ReportDirection", "");
		m_Search = EditBoxWidget.Cast(root.FindAnyWidget("PlayerSearch"));
		m_SearchEvents = SCR_EventHandlerComponent.Cast(m_Search.FindHandler(SCR_EventHandlerComponent));
		m_SearchEvents.GetOnChange().Insert(OnSearch);
		m_Sort = GC_AdminSearchFilter.Cast(root.FindAnyWidget("ReportSort").FindHandler(GC_AdminSearchFilter));
		array<string> labels = {WidgetManager.Translate("#GC-Report_Name")};
		array<string> values = {""};
		array<string> terms = {""};
		foreach (int index, string label : m_aLabels)
		{
			if (index > 3)
				break;
			string translated = WidgetManager.Translate(label);
			labels.Insert(translated);
			values.Insert(index.ToString());
			terms.Insert(translated);
		}
		m_Sort.SetChoices(labels, values, terms);
		EditBoxWidget.Cast(m_Sort.GetRootWidget().FindAnyWidget("FilterInput")).SetPlaceholderText(WidgetManager.Translate("#GC-Report_Sort"));
		m_Sort.m_OnFilterChanged.Insert(OnSort);
		m_EventFilter = BindFilter("ReportFilter", {"#GC-Report_AllEvents", "#GC-Report_Kills", "#GC-Report_Deaths", "#GC-Report_DamageReceived", "#GC-Report_DamageDealt"});
		m_MissionFilter = BindFilter("MissionFilter", {"#GC-Report_AllEvents", "#GC-Report_Kills", "#GC-Report_TeamKills", "#GC-Report_Damage", "#GC-Report_OtherDeaths"});
		if (m_Controller)
		{
			m_Controller.m_GC_OnReportPage.Insert(OnPage);
			m_Controller.m_GC_OnVoteChanged.Insert(RefreshVote);
		}
		RefreshVote();
		Refresh();
		ContinueSummary();
	}

	//------------------------------------------------------------------------------------------------
	protected string MissionName()
	{
		SCR_MissionHeader mission = SCR_MissionHeader.Cast(GetGame().GetMissionHeader());
#ifdef WORKBENCH
		if (!mission || mission.m_sName.IsEmpty())
			mission = GC_MissionMetadataConfig.ReadEditorHeader();
#endif
		if (mission && !mission.m_sName.IsEmpty())
			return mission.m_sName;
		string world = FilePath.StripExtension(FilePath.StripPath(GetGame().GetWorldFile()));
		world.Replace("_", " ");
		return world;
	}

	//------------------------------------------------------------------------------------------------
	protected GC_AdminSearchFilter BindFilter(string name, array<string> labels)
	{
		GC_AdminSearchFilter control = GC_AdminSearchFilter.Cast(GetRootWidget().FindAnyWidget(name).FindHandler(GC_AdminSearchFilter));
		for (int i; i < labels.Count(); i++)
			labels[i] = WidgetManager.Translate(labels[i]);
		control.SetChoices(labels, {"", "1", "2", "3", "4"}, labels);
		EditBoxWidget.Cast(control.GetRootWidget().FindAnyWidget("FilterInput")).SetPlaceholderText(labels[0]);
		control.m_OnFilterChanged.Insert(OnEventFilter);
		return control;
	}

	//------------------------------------------------------------------------------------------------
	protected void RefreshVote()
	{
		if (!m_Controller)
			return;
		m_iVoteSeconds = m_Controller.GC_VoteSeconds();
		bool available = m_Controller.GC_HasVoteChoices();
		SCR_ButtonTextComponent vote = SCR_ButtonTextComponent.GetButtonText("MissionVote", GetRootWidget());
		vote.GetRootWidget().SetVisible(available);
		TextWidget status = TextWidget.Cast(GetRootWidget().FindAnyWidget("VoteStatus"));
		status.SetVisible(!available && m_Controller.m_sGC_VoteStatus != "#GC-Vote_NotConfigured" && m_Controller.m_sGC_VoteStatus != "#GC-Vote_Empty");
		if (!available)
		{
			status.SetText(m_Controller.m_sGC_VoteStatus);
			return;
		}
		string caption = WidgetManager.Translate("#GC-Report_Vote");
		if (m_Controller.m_bGC_VoteClosed)
			caption = WidgetManager.Translate("#GC-Report_VoteResult");
		else
			caption += "    " + GC_SessionLogComponent.FormatEventTime(m_iVoteSeconds, false);
		vote.SetText(caption);
	}

	//------------------------------------------------------------------------------------------------
	override protected Widget GetDefaultControllerFocus()
	{
		Widget root = GetRootWidget();
		if (m_sView == "players" && !m_sSubject.IsEmpty())
		{
			Widget player = root.FindAnyWidget("ReportPlayer_" + m_sSubject);
			if (player && player.IsVisibleInHierarchy() && player.IsEnabledInHierarchy() && player.IsFocusable())
				return player;
		}
		if (CanGoBack())
			return root.FindAnyWidget("DebriefBack");
		return root.FindAnyWidget("DebriefSelection_" + m_sSelection);
	}

	//------------------------------------------------------------------------------------------------
	protected void Bind(string name, string label)
	{
		SCR_ButtonTextComponent button = SCR_ButtonTextComponent.GetButtonText(name, GetRootWidget());
		button.SetToggleable(false);
		button.SetText(label);
		button.m_OnClicked.Insert(OnAction);
		m_aActions.Insert(button);
	}

	//------------------------------------------------------------------------------------------------
	protected void AddSelection(string label, string key, string icon)
	{
		string group = "DebriefSelections";
		if (key == "summary")
			group = "OverviewSelection";
		else if (icon == "faction")
			group = "FactionSelections";
		Widget parent = GetRootWidget().FindAnyWidget(group);
		Widget row = Row({label}, {0, 1}, 52, parent);
		TextWidget caption = TextWidget.Cast(row.FindAnyWidget("Cell1"));
		row.FindAnyWidget("ReportRule").SetVisible(false);
		row.SetName("DebriefSelection_" + key);
		ImageWidget symbol = ImageWidget.Cast(row.FindAnyWidget("NavIcon"));
		if (icon == "faction")
			FactionIcon(symbol, key.Substring(5, key.Length() - 5), 12, 32);
		else
			symbol.LoadImageFromSet(0, "{2EFEA2AF1F38E7F0}UI/Textures/Icons/icons_wrapperUI-64.imageset", icon);
		symbol.SetVisible(true);
		caption.SetDesiredFontSize(24);
		FrameSlot.SetOffsets(caption, 56, 0, 6, 0);
		RouteCellClickToRow(caption, row);
		SCR_ButtonBaseComponent button = SCR_ButtonBaseComponent.Cast(row.FindHandler(SCR_ButtonBaseComponent));
		button.m_OnClicked.Insert(OnSelection);
		m_mSelections.Set(button, key);
	}

	//------------------------------------------------------------------------------------------------
	protected void FactionIcon(ImageWidget symbol, string key, int left, int width, int center = 0)
	{
		Faction faction = GetGame().GetFactionManager().GetFactionByKey(key);
		SCR_Faction scr = SCR_Faction.Cast(faction);
		bool flag = scr && !scr.GetFactionFlag().IsEmpty() && symbol.LoadImageTexture(0, scr.GetFactionFlag(), false, false);
		float halfHeight = width * 0.32;
		if (!flag)
		{
			ResourceName icon;
			if (faction && faction.GetUIInfo())
				icon = faction.GetUIInfo().GetIconPath();
			if (!icon.EndsWith(".edds") || !symbol.LoadImageTexture(0, icon))
				symbol.LoadImageFromSet(0, "{2EFEA2AF1F38E7F0}UI/Textures/Icons/icons_wrapperUI-64.imageset", "faction");
			halfHeight = width * 0.5;
		}
		FrameSlot.SetOffsets(symbol, left, center - halfHeight, -(left + width), -center - halfHeight);
		symbol.SetVisible(true);
	}

	//------------------------------------------------------------------------------------------------
	protected void RouteCellClickToRow(Widget cell, Widget row)
	{
		// Navigable rows own pointer input; their details open in the report view.
		while (cell && cell != row)
		{
			cell.SetFlags(WidgetFlags.IGNORE_CURSOR);
			cell = cell.GetParent();
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSelection(SCR_ButtonBaseComponent selected)
	{
		m_bFromSummary = false;
		m_sSelection = m_mSelections.Get(selected);
		m_sSubject = "";
		SetStatus("");
		if (m_sSelection == "summary")
		{
			m_sView = m_sSelection;
			Refresh();
		}
		else if (m_sSelection == "review")
		{
			m_sView = "review";
			Refresh();
			m_Review.Open();
		}
		else if (m_sSelection == "players")
			ShowPlayers();
		else if (m_sSelection == "activity")
			ShowCombat();
		else if (m_sSelection == "incidents")
			ShowIncidents();
		else
			ShowDetails();
	}

	//------------------------------------------------------------------------------------------------
	protected void ShowDetails()
	{
		m_sView = "details";
		m_aValues.Clear();
		m_sHighlight = "";
		m_sReportKey = "";
		if (IsFactionDetail())
		{
			SetStatus(m_Mission.m_sStatus);
			Refresh();
			return;
		}
		SetStatus("#GC-Report_Loading");
		m_sReportKey = string.Format("player|%1|0|0", m_sSubject);
		Refresh();
		if (m_Controller)
			m_Controller.GC_RequestReport("player", m_sSubject);
	}

	//------------------------------------------------------------------------------------------------
	protected void ShowPlayers()
	{
		m_sView = "players";
		m_sSelection = "players";
		Refresh();
		if (m_iPlayerNext >= 0 && m_Controller)
			m_Controller.GC_RequestReport("players", "", m_iPlayerNext);
	}

	//------------------------------------------------------------------------------------------------
	protected void ShowIncidents()
	{
		m_sView = "incidents";
		Refresh();
		ContinueIncidents();
	}

	//------------------------------------------------------------------------------------------------
	protected string CombatKind()
	{
		if (m_sSelection == "activity")
			return "missionCombat";
		return "combat";
	}

	protected int CombatFilter()
	{
		GC_AdminSearchFilter selected = m_EventFilter;
		if (m_sSelection == "activity")
			selected = m_MissionFilter;
		if (!selected.HasChoice())
			return 0;
		return Math.Max(0, GC_DebriefText.Ordinal(selected.GetFilterValue()));
	}

	protected void ShowCombat()
	{
		m_aCombatStarts.Clear();
		LoadCombat(0);
	}

	protected void LoadCombat(int cursor)
	{
		m_sView = "combat";
		m_aCombat.Clear();
		m_CombatPages.Clear();
		m_iCombatStart = cursor;
		m_iCombatNext = cursor;
		m_bCombatLoading = true;
		m_sCombatPrefix = CombatKind() + "|" + m_sSubject + "|";
		SetStatus("#GC-Report_Loading");
		Refresh();
		ContinueCombat();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnPage(string key, GC_DebriefPage page)
	{
		if (key == string.Format("ending||%1|0", m_Mission.m_iNext))
		{
			int added = m_Mission.m_aSides.Count();
			m_Mission.Append(page);
			m_Mission.ShowClock(GetRootWidget());
			// A postgame join can precede registration of the client's playable factions.
			for (int s = added; s < m_Mission.m_aSides.Count(); s++)
			{
				string team = m_Mission.m_aSides[s].m_sKey;
				AddSelection(FactionName(team), "team_" + team, "faction");
			}
			if (m_Mission.m_iNext >= 0)
				GetGame().GetCallqueue().CallLater(ContinueSummary, 0);
			if (m_sView == "summary" || (m_sView == "details" && IsFactionDetail()))
				QueueRefresh();
		}
		else if (key.IndexOf("players|") == 0)
		{
			m_sPlayerStatus = page.m_sStatus;
			// Request keys contain an empty subject; extract cursor from the stable suffix.
			array<string> fields = {};
			key.Split("|", fields, false);
			int offset = fields[2].ToInt();
			if (!m_PlayerPages.Contains(offset))
			{
				m_PlayerPages.Insert(offset);
				for (int i; i + 3 < page.m_aRows.Count(); i += 4)
				{
					GC_DebriefPlayerRow player = new GC_DebriefPlayerRow();
					player.m_sId = page.m_aRows[i];
					player.m_sName = page.m_aRows[i + 1];
					player.m_sFaction = page.m_aRows[i + 2];
					page.m_aRows[i + 3].Split("\n", player.m_aValues, false);
					m_aPlayers.Insert(player);
				}
			}
			m_iPlayerNext = page.m_iNext;
			if (m_sView == "players")
			{
				SetStatus(page.m_sStatus);
				QueueRefresh();
				if (m_iPlayerNext >= 0)
					GetGame().GetCallqueue().CallLater(ContinuePlayers, 0);
			}
		}
		else if (key.IndexOf("incidents|") == 0)
		{
			array<string> fields = {};
			key.Split("|", fields, false);
			if (fields[2].ToInt() != m_iIncidentNext)
				return;
			m_aIncidents.InsertAll(page.m_aRows);
			m_iIncidentNext = page.m_iNext;
			m_sIncidentStatus = page.m_sStatus;
			if (m_sView == "incidents")
			{
				QueueRefresh();
				if (m_iIncidentNext >= 0)
					GetGame().GetCallqueue().CallLater(ContinueIncidents, 0);
			}
		}
		else if (key == m_sReportKey && m_sView == "details" && !IsFactionDetail())
		{
			m_aValues.Clear();
			if (page.m_aRows.Count() == 2)
			{
				page.m_aRows[0].Split("\n", m_aValues, false);
				m_sHighlight = GC_DebriefHighlight.Present(page.m_aRows[1]);
			}
			SetStatus(page.m_sStatus);
			QueueRefresh();
		}
		else if (m_sView == "combat" && key.IndexOf(m_sCombatPrefix) == 0)
		{
			array<string> fields = {};
			key.Split("|", fields, false);
			if (fields.Count() != 4 || fields[3].ToInt() != CombatFilter())
				return;
			int cursor = fields[2].ToInt();
			if (!m_bCombatLoading || cursor != m_iCombatNext)
				return;
			if (!m_CombatPages.Contains(cursor))
			{
				m_CombatPages.Insert(cursor);
				m_aCombat.InsertAll(page.m_aRows);
			}
			m_iCombatNext = page.m_iNext;
			SetStatus(page.m_sStatus);
			QueueRefresh();
			// Ten small replies fill a page without growing thousands of row widgets.
			m_bCombatLoading = m_iCombatNext >= 0 && m_aCombat.Count() < 480;
			if (m_bCombatLoading)
				GetGame().GetCallqueue().CallLater(ContinueCombat, 0);
		}
	}

	protected void ContinueSummary()
	{
		if (m_Controller && m_Mission.m_iNext >= 0)
			m_Controller.GC_RequestReport("ending", "", m_Mission.m_iNext);
	}

	protected void ContinuePlayers()
	{
		if (m_sView == "players" && m_iPlayerNext >= 0 && m_Controller)
			m_Controller.GC_RequestReport("players", "", m_iPlayerNext);
	}

	protected void ContinueIncidents()
	{
		if (m_sView == "incidents" && m_iIncidentNext >= 0 && m_Controller)
			m_Controller.GC_RequestReport("incidents", "", m_iIncidentNext);
	}

	protected void ContinueCombat()
	{
		if (m_sView == "combat" && m_bCombatLoading && m_iCombatNext >= 0 && m_Controller)
			m_Controller.GC_RequestReport(CombatKind(), m_sSubject, m_iCombatNext, CombatFilter());
	}

	//------------------------------------------------------------------------------------------------
	protected void OnAction(SCR_ButtonBaseComponent button)
	{
		string name = button.GetRootWidget().GetName();
		if (name == "DebriefBack")
			OnBack();
		else if (name == "MissionVote" && m_Controller && m_Controller.GC_HasVoteChoices())
		{
			Close();
			GetGame().GetMenuManager().OpenMenu(ChimeraMenuPreset.GC_Lobby_VotingMenu, 0, true);
		}
		else if (name == "PlayerActivity")
			ShowCombat();
		else if (name == "ActivityOlder" && !m_bCombatLoading && m_iCombatNext >= 0)
		{
			m_aCombatStarts.Insert(m_iCombatStart);
			LoadCombat(m_iCombatNext);
		}
		else if (name == "ActivityNewer" && !m_bCombatLoading && !m_aCombatStarts.IsEmpty())
		{
			int last = m_aCombatStarts.Count() - 1;
			int cursor = m_aCombatStarts[last];
			m_aCombatStarts.RemoveOrdered(last);
			LoadCombat(cursor);
		}
		else if (name == "ReportDirection")
		{
			m_bDescending = !m_bDescending;
			Refresh();
		}
	}

	protected bool IsFactionDetail()
	{
		return m_sSelection.StartsWith("team_");
	}

	protected void OnSort()
	{
		m_bDescending = m_Sort.HasChoice() && !m_Sort.GetFilterValue().IsEmpty();
		QueueRefresh();
	}

	protected void OnSearch(Widget input)
	{
		GetRootWidget().FindAnyWidget("SearchPrompt").SetVisible(m_Search.GetText().IsEmpty());
		if (m_sView == "players")
			QueueRefresh();
	}

	protected void OnEventFilter()
	{
		GC_AdminSearchFilter filter = m_EventFilter;
		if (m_sSelection == "activity")
			filter = m_MissionFilter;
		if (m_sView == "combat" && filter.HasChoice())
			ShowCombat();
	}

	protected void QueueRefresh()
	{
		GetGame().GetCallqueue().Remove(Refresh);
		GetGame().GetCallqueue().CallLater(Refresh, 100);
	}

	protected void SetStatus(string status)
	{
		TextWidget.Cast(GetRootWidget().FindAnyWidget("DebriefStatus")).SetText(status);
	}

	//------------------------------------------------------------------------------------------------
	protected void Refresh()
	{
		Widget root = GetRootWidget();
		Widget focused = GetGame().GetWorkspace().GetFocusedWidget();
		string focusedRow;
		while (focused && focused != root)
		{
			if (focused.GetName().StartsWith("ReportPlayer_") || focused.GetName().StartsWith("ReportSide_"))
				focusedRow = focused.GetName();
			focused = focused.GetParent();
		}
		bool summary = m_sView == "summary";
		bool details = m_sView == "details";
		bool faction = details && IsFactionDetail();
		bool totals = details && (faction || m_aValues.Count() == DETAIL_FIELDS);
		bool review = m_sView == "review";
		bool players = m_sView == "players";
		bool combat = m_sView == "combat";
		bool incidents = m_sView == "incidents";
		bool table = players || combat || (incidents && !m_aIncidents.IsEmpty());
		string page = m_sView + "|" + m_sSelection + "|" + m_sSubject;
		if (combat)
			page += string.Format("|%1|%2", m_iCombatStart, CombatFilter());
		if (m_sPriorPage != page)
		{
			ScrollLayoutWidget.Cast(root.FindAnyWidget("ReportTable")).SetSliderPos(0, 0);
			m_sPriorPage = page;
		}
		foreach (SCR_ButtonBaseComponent selection, string key : m_mSelections)
		{
			selection.SetToggleable(true);
			selection.SetToggled(key == m_sSelection, false, false, true);
			selection.SetToggleable(false);
		}
		root.FindAnyWidget("MissionReview").SetVisible(review);
		root.FindAnyWidget("MissionResultTitle").SetVisible(summary);
		root.FindAnyWidget("ReportTotals").SetVisible(totals);
		root.FindAnyWidget("ReportFactionFlag").SetVisible(false);
		root.FindAnyWidget("ReportFactionContext").SetVisible(false);
		root.FindAnyWidget("ReportTable").SetVisible(!review);
		root.FindAnyWidget("ReportTableHeader").SetVisible(table);
		root.FindAnyWidget("PlayerTools").SetVisible(players);
		root.FindAnyWidget("ReportFilter").SetVisible(combat && m_sSelection != "activity");
		root.FindAnyWidget("MissionFilter").SetVisible(combat && m_sSelection == "activity");
		root.FindAnyWidget("PlayerActivity").SetVisible(details && !faction);
		root.FindAnyWidget("ActivityNewer").SetVisible(combat && !m_bCombatLoading && !m_aCombatStarts.IsEmpty());
		root.FindAnyWidget("ActivityOlder").SetVisible(combat && !m_bCombatLoading && m_iCombatNext >= 0);
		bool player = (details || combat) && !m_sSubject.IsEmpty();
		Widget back = root.FindAnyWidget("DebriefBack");
		back.SetVisible(CanGoBack());
		if (combat)
		{
			float left;
			if (player)
				left = 0.33;
			Place(back, left, 0.025, left + 0.11, 0.08);
			Place(root.FindAnyWidget("ReportFilter"), left + 0.125, 0.025, left + 0.42, 0.08);
		}
		else if (faction)
			Place(back, 0.89, 0.025, 1, 0.080);
		else
			Place(back, 0.69, 0.025, 0.80, 0.080);

		// The sidebar already labels each tab. Only a selected person or side needs a heading.
		TextWidget heading = TextWidget.Cast(root.FindAnyWidget("ReportSectionTitle"));
		heading.SetVisible(faction || player);
		if (player)
		{
			float width = 0.68;
			if (combat)
				width = 0.315;
			Place(heading, 0, 0, width, 0.10);
			FrameSlot.SetOffsets(heading, 0, 0, 0, 0);
			heading.SetText(m_sPlayerName);
		}

		float top = TableTop();
		if (summary)
			top = 0.022;
		else if (details)
		{
			top = 0.10;
			float right = 1;
			float actionTop = 0.025;
			if (faction)
				top = 0.135;
			else if (!player)
			{
				top = 0.015;
				right = 0.78;
				actionTop = 0.05;
			}
			Place(root.FindAnyWidget("PlayerActivity"), 0.812, actionTop, 1, actionTop + 0.055);
			if (totals)
			{
				Place(root.FindAnyWidget("ReportTotals"), 0, top, right, top + 0.125);
				top += 0.125;
			}
		}
		Place(root.FindAnyWidget("ReportTable"), 0, top, 1, 0.95);
		if (incidents && m_aIncidents.IsEmpty())
			Place(root.FindAnyWidget("DebriefStatus"), 0.004, 0.02, 1, 0.08);
		else
			Place(root.FindAnyWidget("DebriefStatus"), 0.004, 0.952, 1, 1);
		ClearRows();
		if (summary)
			RenderSummary();
		else if (faction)
			RenderFaction();
		else if (details)
			RenderDetails();
		else if (players)
			RenderPlayers();
		else if (combat)
			RenderCombat();
		else if (incidents)
			RenderIncidents();
		GetGame().GetCallqueue().Remove(AlignReportHeader);
		if (table)
			GetGame().GetCallqueue().CallLater(AlignReportHeader, 0);
		if (!focusedRow.IsEmpty())
		{
			Widget restored = root.FindAnyWidget(focusedRow);
			if (restored && IsFocused())
				GetGame().GetWorkspace().SetFocusedWidget(restored);
		}
		RestoreControllerFocus();
	}

	//------------------------------------------------------------------------------------------------
	protected void Place(Widget widget, float left, float top, float right, float bottom)
	{
		FrameSlot.SetAnchorMin(widget, left, top);
		FrameSlot.SetAnchorMax(widget, right, bottom);
	}

	//------------------------------------------------------------------------------------------------
	protected float TableTop()
	{
		if (m_sView == "incidents")
			return 0.066;
		return 0.15;
	}

	//------------------------------------------------------------------------------------------------
	protected void AlignReportHeader()
	{
		if (m_sView != "players" && m_sView != "combat" && m_sView != "incidents")
			return;
		Widget root = GetRootWidget().FindAnyWidget("ReportPage");
		root.Update();
		Widget row = root.FindAnyWidget("ReportRows").GetChildren();
		if (!row)
			return;
		float rootX, rootY, rootWidth, rootHeight;
		float rowX, rowY, rowWidth, rowHeight;
		root.GetScreenPos(rootX, rootY);
		root.GetScreenSize(rootWidth, rootHeight);
		row.GetScreenPos(rowX, rowY);
		row.GetScreenSize(rowWidth, rowHeight);
		if (rootWidth <= 0)
			return;
		// Match the width left after the native scrollbar reserves its gutter.
		float top = TableTop();
		Place(root.FindAnyWidget("ReportTableHeader"), (rowX - rootX) / rootWidth, top - 0.05, (rowX + rowWidth - rootX) / rootWidth, top);
	}

	//------------------------------------------------------------------------------------------------
	protected string FactionName(string key)
	{
		if (key.IsEmpty())
			return "—";
		Faction faction = GetGame().GetFactionManager().GetFactionByKey(key);
		string name = key;
		if (faction)
			name = WidgetManager.Translate(faction.GetFactionName());
		GC_DebriefSide side = m_Mission.Side(key);
		if (side && side.IsAIOnly())
			name += "  ·  " + WidgetManager.Translate("#GC-Report_AIOnly");
		return name;
	}

	//------------------------------------------------------------------------------------------------
	protected void Total(int index, string label, string value)
	{
		string caption = WidgetManager.Translate(label);
		caption.ToUpper();
		if (value == "-1" || value.IsEmpty())
			value = "—";
		TextWidget.Cast(GetRootWidget().FindAnyWidget("HeroValue" + index)).SetText(value);
		TextWidget.Cast(GetRootWidget().FindAnyWidget("HeroLabel" + index)).SetText(caption);
	}

	//------------------------------------------------------------------------------------------------
	//! Each pair grows with its longer projectile list. Only the outer report scrolls.
	protected void RenderSummary()
	{
		SetStatus(m_Mission.m_sStatus);
		Widget root = GetRootWidget();
		array<GC_DebriefSide> sides = {};
		foreach (GC_DebriefSide side : m_Mission.m_aSides)
		{
			if (side.HasSummary())
				sides.Insert(side);
		}
		root.FindAnyWidget("MissionResultTitle").SetVisible(sides.IsEmpty());
		if (sides.IsEmpty())
		{
			TextWidget.Cast(root.FindAnyWidget("MissionResultTitle")).SetText(m_Mission.m_sTitle);
			return;
		}

		Widget rows = root.FindAnyWidget("ReportRows");
		for (int start; start < sides.Count(); start += 2)
		{
			SizeLayoutWidget group = SizeLayoutWidget.Cast(GetGame().GetWorkspace().CreateWidgets("{E37A21004D940003}UI/layouts/Lobby_DebriefOverview.layout", rows));
			int height;
			for (int column; column < 2; column++)
			{
				Widget panel = group.FindAnyWidget("Side" + column);
				if (start + column >= sides.Count())
				{
					panel.SetVisible(false);
					break;
				}
				GC_DebriefSide team = sides[start + column];
				RenderSide(panel, team);
				// Let the pair grow together without stretching the shorter side's click target.
				int contentHeight = 254;
				if (team.m_Match)
					contentHeight = 304 + 33 * Math.Max(team.m_aAmmunition.Count(), 2);
				FrameSlot.SetOffsets(panel, 0, 0, 0, -contentHeight);
				height = Math.Max(height, contentHeight);
			}
			group.SetHeightOverride(height);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected string CountText(int amount)
	{
		string digits = amount.ToString();
		for (int i = digits.Length() - 3; i > 0; i -= 3)
			digits = digits.Substring(0, i) + "," + digits.Substring(i, digits.Length() - i);
		return digits;
	}

	//------------------------------------------------------------------------------------------------
	protected void SideFigure(Widget panel, int index, string label, int amount, int total = -1)
	{
		string value = CountText(amount);
		if (total > 0)
			value += " / " + total.ToString();
		TextWidget.Cast(panel.FindAnyWidget("Value" + index)).SetText(value);
		TextWidget.Cast(panel.FindAnyWidget("Label" + index)).SetText(label);
	}

	//------------------------------------------------------------------------------------------------
	protected void RenderMatchStats(Widget panel, GC_DebriefSide side)
	{
		GC_DebriefTotals totals = side.m_Match;
		panel.FindAnyWidget("MatchStats").SetVisible(totals != null);
		if (!totals)
			return;
		TextWidget.Cast(panel.FindAnyWidget("Projectiles")).SetText(CountText(totals.m_iProjectiles));
		// Assists, hand grenades and aid are player service counters.
		panel.FindAnyWidget("Contributions").SetVisible(side.m_iPlayers > 0);
		TextWidget.Cast(panel.FindAnyWidget("Assists")).SetText(CountText(totals.m_iAssists));
		TextWidget.Cast(panel.FindAnyWidget("Grenades")).SetText(CountText(totals.m_iGrenades));
		TextWidget.Cast(panel.FindAnyWidget("Treatments")).SetText(CountText(totals.m_iAid));
		Projectiles(panel.FindAnyWidget("ProjectileRows"), side, 33);
	}

	//------------------------------------------------------------------------------------------------
	protected void Projectiles(Widget list, GC_DebriefSide side, int height)
	{
		foreach (GC_DebriefAmmo type : side.m_aAmmunition)
			Figure(list, type.m_sName, CountText(type.m_iRounds), height);
	}

	//------------------------------------------------------------------------------------------------
	//! Static figures share one native row. They never acquire button hover, selection or focus.
	protected void Figure(Widget list, string label, string value, int height = 37, bool heading = false)
	{
		SizeLayoutWidget line = SizeLayoutWidget.Cast(GetGame().GetWorkspace().CreateWidgets("{E37A21004D940005}UI/layouts/Lobby_DebriefFigure.layout", list));
		line.SetHeightOverride(height);
		TextWidget name = TextWidget.Cast(line.FindAnyWidget("FigureLabel"));
		TextWidget amount = TextWidget.Cast(line.FindAnyWidget("FigureValue"));
		name.SetText(label);
		amount.SetText(value);
		if (!heading)
			return;
		name.SetBold(true);
		amount.SetBold(true);
		name.SetDesiredFontSize(27);
		amount.SetDesiredFontSize(27);
		name.SetColor(Color.White);
	}

	//------------------------------------------------------------------------------------------------
	protected void RenderSide(Widget panel, GC_DebriefSide side)
	{
		panel.SetName("ReportSide_" + side.m_sKey);
		ImageWidget flag = ImageWidget.Cast(panel.FindAnyWidget("Flag"));
		FactionIcon(flag, side.m_sKey, 14, 54, 30);
		TextWidget.Cast(panel.FindAnyWidget("Faction")).SetText(FactionName(side.m_sKey));
		TextWidget verdict = TextWidget.Cast(panel.FindAnyWidget("Verdict"));
		if (side.m_eOutcome == GC_EOutcome.UNDECIDED)
			verdict.SetText("#GC-Report_NoDecision");
		else
			verdict.SetText(side.Verdict());
		if (side.m_eOutcome == GC_EOutcome.VICTORY)
			verdict.SetColor(Color.FromRGBA(255, 223, 149, 255));

		int index;
		if (side.m_iObjectives > 0)
		{
			SideFigure(panel, index, "#GC-Report_Objectives", side.m_iCompleted, side.m_iObjectives);
			index++;
		}
		if (side.m_Match)
		{
			SideFigure(panel, index, "#GC-Report_Kills", side.m_Match.Kills());
			index++;
		}
		SideFigure(panel, index, "#GC-Report_Deaths", side.m_iPlayerDeaths + side.m_iAIDeaths);
		index++;
		SideFigure(panel, index, "#GC-Report_Participants", side.m_iPlayers + side.m_iAI);
		index++;
		for (int i; i < 4; i++)
		{
			Widget value = panel.FindAnyWidget("Value" + i);
			Widget caption = panel.FindAnyWidget("Label" + i);
			value.SetVisible(i < index);
			caption.SetVisible(i < index);
			if (i >= index)
				continue;
			Place(value, i * 1.0 / index, 0, (i + 1.0) / index, 0);
			Place(caption, i * 1.0 / index, 0, (i + 1.0) / index, 0);
		}
		RenderMatchStats(panel, side);
		SCR_ButtonBaseComponent button = SCR_ButtonBaseComponent.Cast(panel.FindHandler(SCR_ButtonBaseComponent));
		m_mRows.Set(button, side.m_sKey);
		button.m_OnClicked.Insert(OnRow);
	}

	//------------------------------------------------------------------------------------------------
	protected void Highlight(string caption)
	{
		if (caption.IsEmpty())
			return;
		Widget row = Row({caption}, {0, 1}, 83);
		row.SetEnabled(false);
		row.FindAnyWidget("ReportRule").SetVisible(false);
		TextWidget.Cast(row.FindAnyWidget("Cell1")).SetDesiredFontSize(25);
		row.FindAnyWidget("Cell1").SetOpacity(0.90);
	}

	//------------------------------------------------------------------------------------------------
	protected void RenderFaction()
	{
		SetStatus(m_Mission.m_sStatus);
		Widget root = GetRootWidget();
		GC_DebriefSide side = m_Mission.Side(m_sSelection.Substring(5, m_sSelection.Length() - 5));
		if (!side)
		{
			root.FindAnyWidget("ReportTotals").SetVisible(false);
			if (m_Mission.m_iNext < 0)
				SetStatus("#GC-Report_NoStats");
			return;
		}

		FactionIcon(ImageWidget.Cast(root.FindAnyWidget("ReportFactionFlag")), side.m_sKey, 6, 55);
		TextWidget heading = TextWidget.Cast(root.FindAnyWidget("ReportSectionTitle"));
		Place(heading, 0, 0, 0.87, 0.082);
		FrameSlot.SetOffsets(heading, 79, 0, 0, 0);
		string verdict = side.Verdict();
		if (side.m_eOutcome == GC_EOutcome.UNDECIDED)
			verdict = "#GC-Report_NoDecision";
		heading.SetText(FactionName(side.m_sKey) + "    ·    " + WidgetManager.Translate(verdict));
		TextWidget context = TextWidget.Cast(root.FindAnyWidget("ReportFactionContext"));
		context.SetText(FactionContext(side));
		context.SetVisible(true);

		string kills;
		if (side.m_Match)
			kills = CountText(side.m_Match.Kills());
		Total(0, "#GC-Report_Kills", kills);
		Total(1, "#GC-Report_Deaths", CountText(side.m_iPlayerDeaths + side.m_iAIDeaths));
		Total(2, "#GC-Report_Participants", CountText(side.m_iPlayers + side.m_iAI));

		Widget columns = GetGame().GetWorkspace().CreateWidgets("{E37A21004D940006}UI/layouts/Lobby_DebriefFaction.layout", root.FindAnyWidget("ReportRows"));
		Widget mission = columns.FindAnyWidget("FactionMission");
		bool shown;
		foreach (GC_DebriefObjective task : m_Mission.m_aObjectives)
		{
			if (task.m_sFaction != side.m_sKey)
				continue;
			if (!shown)
			{
				// Cancelled orders stay visible but never inflate the scoring denominator.
				string count;
				if (side.m_iObjectives > 0)
					count = string.Format("%1 / %2", side.m_iCompleted, side.m_iObjectives);
				Figure(mission, "#GC-Report_Objectives", count, 64, true);
				shown = true;
			}
			ObjectiveLine(mission, task);
		}
		if (!side.m_Match)
			return;
		Figure(mission, "#GC-Report_Projectiles", CountText(side.m_Match.m_iProjectiles), 64, true);
		Projectiles(mission, side, 37);
		FactionFigures(columns.FindAnyWidget("FactionFigures"), side);
	}

	//------------------------------------------------------------------------------------------------
	protected string FactionContext(GC_DebriefSide side)
	{
		array<string> facts = {};
		if (!side.m_sBasis.IsEmpty())
			facts.Insert(WidgetManager.Translate(side.m_sBasis));
		if (side.m_eModifier == GC_EOutcomeModifier.PYRRHIC)
		{
			if (side.m_eOutcome == GC_EOutcome.DEFEAT)
				facts.Insert(WidgetManager.Translate("#GC-Report_CostlyLoss"));
			else
				facts.Insert(WidgetManager.Translate("#GC-Report_CostlyWin"));
		}
		if (side.m_iPlayers == 1 && side.m_iAI > 0)
			facts.Insert(string.Format(WidgetManager.Translate("#GC-Report_OnePlayerForce"), side.m_iAI));
		else if (side.m_iPlayers > 1 && side.m_iAI > 0)
			facts.Insert(string.Format(WidgetManager.Translate("#GC-Report_MixedForce"), side.m_iPlayers, side.m_iAI));
		string losses = side.Losses();
		if (!losses.IsEmpty())
			facts.Insert(WidgetManager.Translate(losses));
		return string.Join("    ·    ", facts, false);
	}

	//------------------------------------------------------------------------------------------------
	protected void ObjectiveLine(Widget list, GC_DebriefObjective task)
	{
		string title = task.m_sTitle;
		if (task.m_bRequired)
			title += "  ·  " + WidgetManager.Translate("#GC-Report_Required");
		string status = WidgetManager.Translate(task.m_sStatus);
		if (task.m_iTarget > 1 && task.m_iSteps > 0 && task.m_iSteps < task.m_iTarget)
			status += string.Format("  ·  %1/%2", task.m_iSteps, task.m_iTarget);
		string time;
		if (task.m_iResolvedAt >= 0)
			time = GC_SessionLogComponent.FormatEventTime(task.m_iResolvedAt, false);
		Widget row = GetGame().GetWorkspace().CreateWidgets("{E37A21004D940007}UI/layouts/Lobby_DebriefTask.layout", list);
		TextWidget.Cast(row.FindAnyWidget("TaskTitle")).SetText(title);
		TextWidget.Cast(row.FindAnyWidget("TaskState")).SetText(status);
		TextWidget.Cast(row.FindAnyWidget("TaskTime")).SetText(time);
	}

	//------------------------------------------------------------------------------------------------
	protected void FactionFigures(Widget list, GC_DebriefSide side)
	{
		GC_DebriefTotals totals = side.m_Match;
		Figure(list, "#GC-Report_Combat", "", 64, true);
		Figure(list, "#GC-Report_PlayerKills", CountText(totals.m_iPlayerKills));
		Figure(list, "#GC-Report_AIKills", CountText(totals.m_iAIKills));
		if (side.m_iPlayers > 0 && side.m_iAI > 0)
		{
			Figure(list, "#GC-Report_PlayerDeaths", CountText(side.m_iPlayerDeaths));
			Figure(list, "#GC-Report_AIDeaths", CountText(side.m_iAIDeaths));
		}
		// The remaining service records exist only for players.
		if (side.m_iPlayers == 0)
			return;
		Figure(list, "#GC-Report_Assists", CountText(totals.m_iAssists));
		Figure(list, "#GC-Report_Headshots", CountText(totals.m_iHeadshots));
		Figure(list, "#GC-Report_Range", KillRange(totals.m_iLongest));
		Figure(list, "#GC-Report_Streak", CountText(totals.m_iStreak));
		Figure(list, "#GC-Report_Grenades", CountText(totals.m_iGrenades));

		Figure(list, "#GC-Report_Support", "", 64, true);
		Figure(list, "#GC-Report_Aid", CountText(totals.m_iAid));
		Figure(list, "#GC-Report_UnconsciousAid", CountText(totals.m_iUnconsciousAid));
		Figure(list, "#GC-Report_Casualties", CountText(totals.m_iCasualtiesLoaded));
		Figure(list, "#GC-Report_Repairs", CountText(totals.m_iVehiclesRepaired));
		Figure(list, "#GC-Report_Explosives", CountText(totals.m_iExplosives));
	}

	//------------------------------------------------------------------------------------------------
	protected string KillRange(int metres)
	{
		if (metres <= 0)
			return "—";
		return CountText(metres) + " m";
	}

	//------------------------------------------------------------------------------------------------
	protected void RenderDetails()
	{
		if (m_aValues.Count() != DETAIL_FIELDS)
			return;
		Total(0, m_aLabels[4], GC_SessionLogComponent.FormatEventTime(m_aValues[4].ToInt(), false));
		string kills = m_aValues[0];
		string caption = m_aLabels[0];
		if (kills == "0" && m_aValues[1].ToInt() > 0)
		{
			kills = m_aValues[1];
			caption = m_aLabels[1];
		}
		else if (m_aValues[1].ToInt() > 0)
		{
			kills += "  /  " + m_aValues[1];
			caption = "#GC-Report_SplitKills";
		}
		Total(1, caption, kills);
		Total(2, m_aLabels[6], CountText(m_aValues[6].ToInt()));

		Widget titles = Row({"#GC-Report_Combat", "#GC-Report_Support", "#GC-Report_Survival"}, {0, 0.36, 0.72, 1}, 85);
		titles.SetEnabled(false);
		titles.FindAnyWidget("ReportRule").SetVisible(false);
		for (int i = 1; i <= 3; i++)
		{
			TextWidget heading = TextWidget.Cast(titles.FindAnyWidget("Cell" + i));
			heading.SetBold(true);
			heading.SetDesiredFontSize(27);
		}
		string range = KillRange(m_aValues[8].ToInt());
		DetailLine(m_aLabels[2], m_aValues[2], m_aLabels[5], m_aValues[5], m_aLabels[3], m_aValues[3]);
		DetailLine("#GC-Report_Headshots", m_aValues[7], "#GC-Report_UnconsciousAid", m_aValues[11], "#GC-Report_Downs", m_aValues[15]);
		DetailLine("#GC-Report_Range", range, "#GC-Report_Casualties", m_aValues[12], "#GC-Report_Unconscious", GC_SessionLogComponent.FormatEventTime(m_aValues[16].ToInt(), false));
		DetailLine("#GC-Report_Streak", m_aValues[9], "#GC-Report_Repairs", m_aValues[13], "#GC-Report_Sprint", CountText(m_aValues[17].ToInt()) + " m");
		DetailLine("#GC-Report_Grenades", m_aValues[10], "#GC-Report_Explosives", m_aValues[14], "#GC-Report_Riding", GC_SessionLogComponent.FormatEventTime(m_aValues[18].ToInt(), false));
		Highlight(m_sHighlight);
	}

	//------------------------------------------------------------------------------------------------
	protected void DetailLine(string combat, string first, string support, string second, string survival, string third)
	{
		Widget row = Row({combat, first, support, second, survival, third}, {0, 0.206, 0.36, 0.566, 0.72, 0.916, 1}, 49);
		row.SetEnabled(false);
		row.FindAnyWidget("ReportRule").SetVisible(false);
		for (int i = 1; i <= 5; i += 2)
			row.FindAnyWidget("Cell" + i).SetOpacity(0.78);
	}

	//------------------------------------------------------------------------------------------------
	protected void RenderPlayers()
	{
		string direction = "sortArrowUp";
		if (m_bDescending)
			direction = "sortArrowDown";
		ImageWidget.Cast(GetRootWidget().FindAnyWidget("ReportSortArrow")).LoadImageFromSet(0, "{3262679C50EF4F01}UI/Textures/Icons/icons_wrapperUI.imageset", direction);
		string query = m_Search.GetText();
		query.TrimInPlace();
		query.ToLower();
		string sort = m_Sort.GetFilterValue();
		int index = -1;
		if (m_Sort.HasChoice() && !sort.IsEmpty())
			index = sort.ToInt();
		bool numeric = m_Sort.HasChoice() && !sort.IsEmpty() && index >= 0 && index < 4;
		array<GC_DebriefPlayerRow> ordered = {};
		foreach (GC_DebriefPlayerRow player : m_aPlayers)
		{
			if (player.m_aValues.Count() != m_aLabels.Count())
				continue;
			if (!query.IsEmpty())
			{
				string searchable = player.m_sName + " " + player.m_sFaction + " " + FactionName(player.m_sFaction);
				searchable.ToLower();
				if (!searchable.Contains(query))
					continue;
			}
			int position = ordered.Count();
			for (int j; j < ordered.Count(); j++)
			{
				string left = player.m_sName;
				string right = ordered[j].m_sName;
				left.ToLower();
				right.ToLower();
				bool before = left.Compare(right) < 0;
				if (numeric)
				{
					int difference = player.m_aValues[index].ToInt() - ordered[j].m_aValues[index].ToInt();
					if (difference != 0)
						before = (m_bDescending && difference > 0) || (!m_bDescending && difference < 0);
				}
				else if (m_bDescending)
					before = left.Compare(right) > 0;
				if (before)
				{
					position = j;
					break;
				}
			}
			if (position == ordered.Count())
				ordered.Insert(player);
			else
				ordered.InsertAt(player, position);
		}
		array<float> widths = {0, 0.28, 0.50, 0.65, 0.77, 0.89, 1};
		Columns({"#GC-Report_Player", "#GC-Report_Faction", m_aLabels[0], m_aLabels[1], m_aLabels[2], m_aLabels[3]}, widths);
		foreach (GC_DebriefPlayerRow entry : ordered)
		{
			Widget row = Row({entry.m_sName, FactionName(entry.m_sFaction), entry.m_aValues[0], entry.m_aValues[1], entry.m_aValues[2], entry.m_aValues[3]}, widths);
			LinkPlayer(row, entry.m_sId);
		}
		string status;
		if (!query.IsEmpty())
			status = string.Format("%1  /  %2", ordered.Count(), m_aPlayers.Count());
		if (m_iPlayerNext >= 0)
			status += "  ·  " + WidgetManager.Translate("#GC-Report_Loading");
		if (!m_sPlayerStatus.IsEmpty())
			status = m_sPlayerStatus;
		SetStatus(status);
	}

	//------------------------------------------------------------------------------------------------
	protected void RenderCombat()
	{
		array<float> widths = {0, 0.10, 0.225, 0.423, 0.62, 0.715, 1};
		Columns({"#GC-Report_Time", "#GC-Report_Event", "#GC-Report_From", "#GC-Report_To", "#GC-Report_Damage", "#GC-Report_Cause"}, widths);
		for (int i; i + 7 < m_aCombat.Count(); i += 8)
		{
			Widget row = Row({m_aCombat[i], m_aCombat[i + 1], m_aCombat[i + 2], m_aCombat[i + 3], m_aCombat[i + 4], m_aCombat[i + 5]}, widths);
			ColorName(row, "Cell3", m_aCombat[i + 6]);
			ColorName(row, "Cell4", m_aCombat[i + 7]);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void RenderIncidents()
	{
		bool civilians;
		for (int n = 6; n < m_aIncidents.Count(); n += INCIDENT_FIELDS)
		{
			if (m_aIncidents[n].ToInt() > 0)
			{
				civilians = true;
				break;
			}
		}
		array<float> widths = {0, 0.28, 0.56, 0.69, 0.84, 1};
		array<string> headings = {"#GC-Report_Player", "#GC-Report_Victims", "#GC-Report_TeamKills", "#GC-Report_TeamDamage", "#GC-Report_Untreated"};
		if (civilians)
		{
			widths = {0, 0.24, 0.48, 0.59, 0.72, 0.86, 1};
			headings.Insert("#GC-Report_Civilians");
		}
		if (!m_aIncidents.IsEmpty())
			Columns(headings, widths);

		for (int i; i + INCIDENT_FIELDS <= m_aIncidents.Count(); i += INCIDENT_FIELDS)
		{
			array<string> values = {m_aIncidents[i], m_aIncidents[i + 2]};
			for (int j = 3; j <= headings.Count(); j++)
			{
				string amount = m_aIncidents[i + j];
				if (amount == "0")
					amount = "—";
				values.Insert(amount);
			}
			Widget row = Row(values, widths);
			ColorName(row, "Cell1", m_aIncidents[i + 1]);
			if (!m_aIncidents[i + 7].IsEmpty())
			{
				LinkPlayer(row, m_aIncidents[i + 7]);
				row.SetName("ReportPlayer_incident_" + i);
			}
			else
				row.SetEnabled(false);
		}
		string status = m_sIncidentStatus;
		if (m_iIncidentNext >= 0)
			status = "#GC-Report_Loading";
		else if (status.IsEmpty() && m_aIncidents.IsEmpty())
			status = "#GC-Report_NoIncidents";
		SetStatus(status);
	}

	//------------------------------------------------------------------------------------------------
	protected Widget Row(array<string> cells, array<float> widths, int height = 42, Widget parent = null)
	{
		if (!parent)
			parent = GetRootWidget().FindAnyWidget("ReportRows");
		Widget row = GetGame().GetWorkspace().CreateWidgets("{E37A21004D940001}UI/layouts/Lobby_DebriefRow.layout", parent);
		SizeLayoutWidget.Cast(row.GetChildren()).SetHeightOverride(height);
		SCR_ButtonBaseComponent.Cast(row.FindHandler(SCR_ButtonBaseComponent)).SetToggleable(false);
		for (int i; i < 6; i++)
		{
			TextWidget cell = TextWidget.Cast(row.FindAnyWidget("Cell" + (i + 1)));
			cell.GetParent().SetVisible(i < cells.Count());
			if (i >= cells.Count())
				continue;
			cell.SetText(cells[i]);
			Place(cell.GetParent(), widths[i], 0, widths[i + 1], 1);
		}
		return row;
	}

	//------------------------------------------------------------------------------------------------
	protected void Columns(array<string> labels, array<float> widths)
	{
		Widget parent = GetRootWidget().FindAnyWidget("ReportTableHeader");
		for (int i; i < labels.Count(); i++)
		{
			string name = WidgetManager.Translate(labels[i]);
			name.ToUpper();
			labels[i] = name;
		}
		Widget row = Row(labels, widths, 40, parent);
		row.SetEnabled(false);
		row.SetOpacity(0.74);
		for (int j; j < labels.Count(); j++)
			TextWidget.Cast(row.FindAnyWidget("Cell" + (j + 1))).SetDesiredFontSize(19);
	}

	//------------------------------------------------------------------------------------------------
	protected void LinkPlayer(Widget row, string id)
	{
		for (int i = 1; i <= 6; i++)
			RouteCellClickToRow(row.FindAnyWidget("Cell" + i), row);
		row.SetName("ReportPlayer_" + id);
		SCR_ButtonBaseComponent button = SCR_ButtonBaseComponent.Cast(row.FindHandler(SCR_ButtonBaseComponent));
		m_mRows.Set(button, id);
		button.m_OnClicked.Insert(OnRow);
	}

	protected void ColorName(Widget row, string cellName, string key)
	{
		Faction faction = GetGame().GetFactionManager().GetFactionByKey(key);
		if (faction)
			row.FindAnyWidget(cellName).SetColor(faction.GetFactionColor().LerpNew(Color.FromRGBA(255, 255, 255, 255), 0.42));
	}

	//------------------------------------------------------------------------------------------------
	protected void OnRow(SCR_ButtonBaseComponent button)
	{
		string subject = m_mRows.Get(button);
		if (subject.IsEmpty())
			return;
		if (m_sView == "summary")
		{
			float horizontal;
			ScrollLayoutWidget.Cast(GetRootWidget().FindAnyWidget("ReportTable")).GetSliderPos(horizontal, m_fOverviewScroll);
			m_sSelection = "team_" + subject;
			m_sSubject = "";
			m_bFromSummary = true;
			ShowDetails();
			return;
		}
		if (m_sView == "incidents")
		{
			m_sSubject = subject;
			m_sPlayerName = TextWidget.Cast(button.GetRootWidget().FindAnyWidget("Cell1")).GetText();
			ShowDetails();
			return;
		}
		foreach (GC_DebriefPlayerRow player : m_aPlayers)
		{
			if (player.m_sId != subject)
				continue;
			m_sSelection = "players";
			m_sSubject = subject;
			m_sPlayerName = player.m_sName;
			ShowDetails();
			return;
		}
	}

	protected void ClearRows()
	{
		foreach (SCR_ButtonBaseComponent button, string id : m_mRows)
			button.m_OnClicked.Remove(OnRow);
		m_mRows.Clear();
		Widget parent = GetRootWidget().FindAnyWidget("ReportRows");
		while (parent.GetChildren())
			parent.GetChildren().RemoveFromHierarchy();
		parent = GetRootWidget().FindAnyWidget("ReportTableHeader");
		while (parent.GetChildren())
			parent.GetChildren().RemoveFromHierarchy();
	}

	//------------------------------------------------------------------------------------------------
	protected bool CanGoBack()
	{
		return m_bFromSummary || (m_sView == "combat" && m_sSelection != "activity")
			|| (m_sView == "details" && (m_sSelection == "players" || m_sSelection == "incidents"));
	}

	//------------------------------------------------------------------------------------------------
	override protected bool DismissOverlay()
	{
		if (super.DismissOverlay())
			return true;
		if (!CanGoBack() || GetGame().GetWorkspace().GetModal())
			return false;
		OnBack();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnBack()
	{
		if (!IsFocused())
			return;
		if (m_bFromSummary)
		{
			m_bFromSummary = false;
			m_sSelection = "summary";
			m_sView = "summary";
			Refresh();
			ScrollLayoutWidget scroll = ScrollLayoutWidget.Cast(GetRootWidget().FindAnyWidget("ReportTable"));
			scroll.Update();
			scroll.SetSliderPos(0, m_fOverviewScroll);
		}
		else if (m_sView == "combat" && m_sSelection != "activity")
			ShowDetails();
		else if (m_sSelection == "players" && m_sView != "players")
			ShowPlayers();
		else if (m_sSelection == "incidents" && m_sView == "details")
			ShowIncidents();
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuUpdate(float tDelta)
	{
		super.OnMenuUpdate(tDelta);
		if (m_Controller && m_iVoteSeconds != m_Controller.GC_VoteSeconds())
			RefreshVote();
		if (m_MenuChat)
			m_MenuChat.Update(tDelta);
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuFocusGained()
	{
		super.OnMenuFocusGained();
		if (m_MenuChat)
			m_MenuChat.Show();
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuFocusLost()
	{
		if (m_MenuChat)
			m_MenuChat.Hide();
		super.OnMenuFocusLost();
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuClose()
	{
		if (m_Review)
			m_Review.Close();
		m_Review = null;
		if (m_MenuChat)
			m_MenuChat.Stop();
		m_MenuChat = null;
		if (m_Controller)
		{
			m_Controller.m_GC_OnReportPage.Remove(OnPage);
			m_Controller.m_GC_OnVoteChanged.Remove(RefreshVote);
		}
		m_SearchEvents.GetOnChange().Remove(OnSearch);
		m_MissionFilter.m_OnFilterChanged.Remove(OnEventFilter);
		m_Sort.m_OnFilterChanged.Remove(OnSort);
		m_EventFilter.m_OnFilterChanged.Remove(OnEventFilter);
		foreach (SCR_ButtonBaseComponent button : m_aActions)
			button.m_OnClicked.Remove(OnAction);
		foreach (SCR_ButtonBaseComponent selection, string key : m_mSelections)
			selection.m_OnClicked.Remove(OnSelection);
		ClearRows();
		GetGame().GetCallqueue().Remove(Close);
		GetGame().GetCallqueue().Remove(Refresh);
		GetGame().GetCallqueue().Remove(ContinueSummary);
		GetGame().GetCallqueue().Remove(AlignReportHeader);
		GetGame().GetCallqueue().Remove(ContinuePlayers);
		GetGame().GetCallqueue().Remove(ContinueCombat);
		GetGame().GetCallqueue().Remove(ContinueIncidents);
		super.OnMenuClose();
	}
}
