class GC_Lobby_VotingMenu : GC_LobbyPhaseMenu
{
	protected GC_LobbyPlayerController m_Controller;
	protected GC_DebriefCache m_Cache;
	protected int m_iClockSeconds = -1;
	protected ref array<SCR_ButtonBaseComponent> m_aCards = {};
	protected ref array<SCR_ButtonTextComponent> m_aDetails = {};
	protected ref array<string> m_aRendered = {};
	protected ref GC_CountdownAudio m_VoteAudio = new GC_CountdownAudio();
	protected SCR_ButtonTextComponent m_Continue;
	protected bool m_bBallotAvailable;
	protected SCR_ButtonBaseComponent m_Reroll;
	protected SCR_ButtonBaseComponent m_Abstain;
	protected static const ResourceName CASTLE_THUMBNAIL = "{EC0B73DC1409A326}UI/Textures/MissionLoadingScreens/CAH_Castle_UI.edds";
	protected static const ResourceName COAST_THUMBNAIL = "{2771A4843EF492BF}UI/Textures/MissionLoadingScreens/CAH_BriarsCoast_UI.edds";

	//------------------------------------------------------------------------------------------------
	override void OnMenuOpen()
	{
		super.OnMenuOpen();
		m_Controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		m_MenuChat = new GC_LobbyMenuChat();
		m_MenuChat.Start(this);
		m_Continue = SCR_ButtonTextComponent.GetButtonText("VotingContinue", GetRootWidget());
		m_Continue.SetText("#GC-Vote_Continue");
		m_Continue.SetToggleable(false);
		m_Continue.m_OnClicked.Insert(OnContinue);
		m_Reroll = BindOption("VotingReroll", "#GC-Vote_Reroll");
		m_Abstain = BindOption("VotingAbstain", "#GC-Vote_Abstain");
		for (int i; i < GC_MissionVote.MAX_MISSIONS; i++)
		{
			Widget card = GetGame().GetWorkspace().CreateWidgets("{E37A21004D950002}UI/layouts/Lobby_VoteCard.layout", GetRootWidget().FindAnyWidget("VotingCards"));
			card.SetName("VoteCard" + i);
			// Scale the 608 x 342 cards and 20-unit gaps together. Fixed offsets would change the ratio.
			int left = (i % 3) * (608 + 20);
			int top = (i / 3) * (342 + 20);
			FrameSlot.SetAnchorMin(card, left / 1864.0, top / 772.0);
			FrameSlot.SetAnchorMax(card, (left + 608) / 1864.0, (top + 342) / 772.0);
			FrameSlot.SetOffsets(card, 0, 0, 0, 0);
			// Sibling buttons keep Details / Preview clicks out of the vote handler.
			SCR_ButtonBaseComponent button = SCR_ButtonBaseComponent.Cast(card.FindAnyWidget("VoteBody").FindHandler(SCR_ButtonBaseComponent));
			button.GetRootWidget().SetName("VoteBody" + i);
			button.m_OnClicked.Insert(OnCard);
			m_aCards.Insert(button);
			SCR_ButtonTextComponent details = SCR_ButtonTextComponent.GetButtonText("DetailsButton", card);
			details.GetRootWidget().SetName("VoteDetails" + i);
			details.SetToggleable(false);
			details.m_OnClicked.Insert(OnDetails);
			m_aDetails.Insert(details);
			m_aRendered.Insert("");
		}
		if (m_Controller)
			m_Controller.m_GC_OnVoteChanged.Insert(Refresh);
		GC_MissionStatsComponent stats = GC_MissionStatsComponent.GetReportSource();
		if (stats)
		{
			m_Cache = stats.ClientReport();
			m_Cache.m_OnChanged.Insert(OnResult);
			OnResult();
		}
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	//! The same sealed mission result stays visible during the timed ballot and on return.
	protected void OnResult()
	{
		if (!m_Cache || !m_Cache.m_Mission.m_bReady)
			return;
		m_Cache.m_OnChanged.Remove(OnResult);
		GC_DebriefMission mission = m_Cache.m_Mission;
		mission.ShowClock(GetRootWidget());
		string result = WidgetManager.Translate(mission.Headline(m_Controller));
		TextWidget.Cast(GetRootWidget().FindAnyWidget("VotingResult")).SetText(result);
	}

	//------------------------------------------------------------------------------------------------
	override protected Widget GetDefaultControllerFocus()
	{
		Widget first;
		foreach (int index, SCR_ButtonBaseComponent button : m_aCards)
		{
			Widget body = button.GetRootWidget();
			if (!body.IsVisibleInHierarchy() || !body.IsEnabledInHierarchy() || !body.IsFocusable())
				continue;
			if (m_Controller && index == m_Controller.m_iGC_VoteSelected)
				return body;
			if (!first)
				first = body;
		}
		if (first)
			return first;
		if (m_Continue)
			return m_Continue.GetRootWidget();
		return null;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnCard(SCR_ButtonBaseComponent button)
	{
		if (m_Controller)
			m_Controller.GC_VoteForMission(m_aCards.Find(button));
	}

	//------------------------------------------------------------------------------------------------
	protected SCR_ButtonBaseComponent BindOption(string name, string label)
	{
		Widget root = GetRootWidget().FindAnyWidget(name);
		TextWidget.Cast(root.FindAnyWidget("Label")).SetText(label);
		SCR_ButtonBaseComponent button = SCR_ButtonBaseComponent.Cast(root.FindHandler(SCR_ButtonBaseComponent));
		button.m_OnClicked.Insert(OnOption);
		return button;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnOption(SCR_ButtonBaseComponent button)
	{
		if (!m_Controller)
			return;
		int choice = m_Controller.m_aGC_VoteCards.Count();
		if (button == m_Abstain)
			choice++;
		m_Controller.GC_VoteForMission(choice);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnDetails(SCR_ButtonBaseComponent button)
	{
		int index = m_aDetails.Find(SCR_ButtonTextComponent.Cast(button));
		Widget card = m_aCards[index].GetRootWidget().GetParent();
		ShowDetails(card, index, !card.FindAnyWidget("DescriptionScroll").IsVisible());
	}

	//------------------------------------------------------------------------------------------------
	protected void ShowDetails(Widget card, int index, bool show)
	{
		card.FindAnyWidget("ThumbnailFrame").SetVisible(!show);
		card.FindAnyWidget("History").SetVisible(!show);
		card.FindAnyWidget("Tags").SetVisible(!show);
		card.FindAnyWidget("DescriptionScroll").SetVisible(show);
		SCR_ButtonTextComponent button = m_aDetails[index];
		if (show)
		{
			button.SetText("#GC-Vote_Preview");
			GetGame().GetCallqueue().Remove(ResizeDescriptions);
			GetGame().GetCallqueue().CallLater(ResizeDescriptions, 0);
		}
		else
			button.SetText("#GC-Vote_Details");
	}

	//------------------------------------------------------------------------------------------------
	protected void OnContinue(SCR_ButtonBaseComponent button)
	{
		Close();
		GetGame().GetMenuManager().OpenMenu(ChimeraMenuPreset.GC_Lobby_DebriefMenu, 0, true);
	}

	//------------------------------------------------------------------------------------------------
	protected void Refresh()
	{
		if (!m_Controller)
			return;
		int seconds = m_Controller.GC_VoteSeconds();
		RefreshClock(seconds);
		RefreshCards(seconds);
	}

	//------------------------------------------------------------------------------------------------
	protected void RefreshClock(int seconds)
	{
		m_iClockSeconds = seconds;
		int minutes = seconds / 60;
		int remainder = seconds % 60;
		string clock = string.Format(WidgetManager.Translate("#GC-Vote_Clock"), minutes, remainder.ToString(2));
		if (m_Controller.m_bGC_VoteClosed)
			clock = "#GC-Vote_Closed";
		TextWidget clockWidget = TextWidget.Cast(GetRootWidget().FindAnyWidget("PhaseElapsed"));
		clockWidget.SetText(clock);
		if (GetGame().GetMenuManager().GetTopMenu() == this)
			m_VoteAudio.Update(clockWidget, seconds);
		else
			m_VoteAudio.Reset();
	}

	//------------------------------------------------------------------------------------------------
	protected void RefreshChoice(SCR_ButtonBaseComponent button, int index, int seconds)
	{
		button.SetToggleable(true);
		button.SetToggled(m_Controller.m_iGC_VoteSelected == index, false, false, true);
		button.SetToggleable(false);
		button.SetEnabled(!m_Controller.m_bGC_VoteClosed && seconds > 0);
		int count = m_Controller.m_aGC_VoteCounts[index];
		string votes = string.Format(WidgetManager.Translate("#GC-Vote_Votes"), count);
		if (count == 1)
			votes = "#GC-Vote_OneVote";
		if (m_Controller.m_iGC_VoteWinner == index)
			votes = WidgetManager.Translate("#GC-Vote_Winner");
		TextWidget.Cast(button.GetRootWidget().FindAnyWidget("Votes")).SetText(votes);
		if (m_Controller.m_bGC_VoteClosed && m_Controller.m_iGC_VoteWinner == index)
			button.GetRootWidget().SetOpacity(1);
	}

	//------------------------------------------------------------------------------------------------
	protected void RefreshCards(int seconds)
	{
		TextWidget title = TextWidget.Cast(GetRootWidget().FindAnyWidget("VotingTitle"));
		if (m_Controller.m_bGC_VoteClosed)
			title.SetText("#GC-Report_VoteResult");
		else
			title.SetText("#GC-Vote_Choose");
		string status = m_Controller.m_sGC_VoteStatus;
		if (!m_Controller.m_aGC_VoteCards.IsEmpty() && !m_Controller.m_bGC_VoteClosed)
			status = string.Empty;
		TextWidget.Cast(GetRootWidget().FindAnyWidget("VotingStatus")).SetText(status);
		int reroll = m_Controller.m_aGC_VoteCounts.Count() - 2;
		bool open = !m_Controller.m_bGC_VoteClosed && reroll > 0 && reroll == m_Controller.m_aGC_VoteCards.Count();
		m_Abstain.GetRootWidget().SetVisible(open);
		if (open)
			RefreshChoice(m_Abstain, reroll + 1, seconds);
		bool showReroll = open && m_Controller.m_aGC_VoteCounts[reroll] >= 0;
		m_Reroll.GetRootWidget().SetVisible(showReroll);
		if (showReroll)
			RefreshChoice(m_Reroll, reroll, seconds);
		for (int i; i < m_aCards.Count(); i++)
		{
			Widget card = m_aCards[i].GetRootWidget().GetParent();
			bool visible = i < m_Controller.m_aGC_VoteCards.Count() && i < reroll
				&& !m_Controller.m_aGC_VoteCards[i].IsEmpty();
			card.SetVisible(visible);
			if (!visible)
			{
				m_aRendered[i] = "";
				continue;
			}
			string row = m_Controller.m_aGC_VoteCards[i];
			if (row != m_aRendered[i])
			{
				m_aRendered[i] = row;
				RenderCard(card, row, i);
			}
			RefreshChoice(m_aCards[i], i, seconds);
			// Details overlaps the body. Spatial navigation alone can skip it.
			Widget body = m_aCards[i].GetRootWidget();
			Widget details = m_aDetails[i].GetRootWidget();
			if (details.IsVisible() && body.IsEnabled())
			{
				body.SetNavigation(WidgetNavigationDirection.RIGHT, WidgetNavigationRuleType.EXPLICIT, details.GetName());
				details.SetNavigation(WidgetNavigationDirection.LEFT, WidgetNavigationRuleType.EXPLICIT, body.GetName());
			}
			else
			{
				body.SetNavigation(WidgetNavigationDirection.RIGHT, WidgetNavigationRuleType.ESCAPE);
				details.SetNavigation(WidgetNavigationDirection.LEFT, WidgetNavigationRuleType.ESCAPE);
			}
		}
		// The empty ballot initially focuses Continue. Transfer it once when the choices arrive.
		if (open && !m_bBallotAvailable && CanFocusController() && GetGame().GetWorkspace().GetFocusedWidget() == m_Continue.GetRootWidget())
			GetGame().GetWorkspace().SetFocusedWidget(GetDefaultControllerFocus());
		m_bBallotAvailable = open;
		RestoreControllerFocus();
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
	protected void RenderCard(Widget card, string row, int slot)
	{
		JsonLoadContext json = new JsonLoadContext(false);
		if (!json.LoadFromString(row))
			return;
		string name, description, tags, thumbnail, plays, lastPlayed, author, mods;
		json.ReadValue("author", author);
		bool categorized = json.ReadValue("mods", mods);
		json.ReadValue("name", name);
		json.ReadValue("description", description);
		json.ReadValue("tags", tags);
		json.ReadValue("thumbnail", thumbnail);
		json.ReadValue("plays", plays);
		json.ReadValue("lastPlayed", lastPlayed);
		int maxPlayers, minPlayers;
		if (json.ReadValue("maxPlayers", maxPlayers) && json.ReadValue("minPlayers", minPlayers)
			&& maxPlayers > 0 && minPlayers > 0 && minPlayers <= maxPlayers && !name.Contains("("))
			name = string.Format("%1 (%2-%3)", name, minPlayers, maxPlayers);
		if (lastPlayed == "Never played")
			lastPlayed = WidgetManager.Translate("#GC-Vote_Never");
		else if (lastPlayed.IndexOf(" ") == 10)
			lastPlayed = lastPlayed.Substring(0, 10);
		TextWidget.Cast(card.FindAnyWidget("MissionName")).SetText(name);
		array<string> labels = {};
		tags.Split(" · ", labels, true);
		if (!categorized)
		{
			// Legacy search tags mix mission labels and dependencies.
			if (!tags.IsEmpty())
				description += "\n\n" + tags;
			labels.Clear();
		}
		string mode = GC_MissionVote.GetMissionType(json);
		if (!mode.IsEmpty())
		{
			for (int i = labels.Count() - 1; i >= 0; i--)
			{
				if (GC_MissionVote.NormalizeMissionType(labels[i]) == mode)
					labels.RemoveOrdered(i);
			}
			if (mode == "COOP")
				mode = "CO-OP";
			labels.InsertAt(mode, 0);
		}
		if (!author.IsEmpty())
			description = string.Format(WidgetManager.Translate("#GC-Vote_Author"), author) + "\n\n" + description;
		if (!mods.IsEmpty())
			description += "\n\n" + WidgetManager.Translate("#GC-Loadout_RequiredMods") + "\n" + mods;
		TextWidget.Cast(card.FindAnyWidget("Description")).SetText(description);
		m_aDetails[slot].GetRootWidget().SetVisible(!description.IsEmpty());
		ShowDetails(card, slot, false);
		Widget tagList = card.FindAnyWidget("Tags");
		SCR_WidgetHelper.RemoveAllChildren(tagList);
		GetRootWidget().Update();
		float width, height;
		tagList.GetScreenSize(width, height);
		float remaining = GetGame().GetWorkspace().DPIUnscale(width);
		// A cached ballot can render before the first layout pass. Use the card's design width then.
		if (remaining <= 0)
			remaining = 608 - 14 - 222;
		int shown;
		foreach (string label : labels)
		{
			if (label.Length() > 18 || label.Contains("…") || label.StartsWith("#"))
				continue;
			Widget tag = GetGame().GetWorkspace().CreateWidgets("{E37A21004D950003}UI/layouts/Lobby_VoteTag.layout", tagList);
			TextWidget text = TextWidget.Cast(tag.FindAnyWidget("Label"));
			text.SetText(label);
			text.GetTextSize(width, height);
			// Include the tag layout's horizontal padding and gap.
			if (width + 28 > remaining)
			{
				tag.RemoveFromHierarchy();
				continue;
			}
			remaining -= width + 28;
			shown++;
			if (shown >= 3)
				break;
		}
		TextWidget.Cast(card.FindAnyWidget("History")).SetText(string.Format(WidgetManager.Translate("#GC-Vote_History"), plays) + "\n" + lastPlayed);
		ImageWidget preview = ImageWidget.Cast(card.FindAnyWidget("Thumbnail"));
		thumbnail.TrimInPlace();
		string scenario;
		bool hasImage;
		if (json.ReadValue("scenario", scenario))
		{
			SCR_MissionHeader header = SCR_MissionHeader.Cast(MissionHeader.ReadMissionHeader(scenario));
			if (header && !header.m_sPreviewImage.IsEmpty())
				hasImage = preview.LoadImageTexture(0, header.m_sPreviewImage);
		}
		if (!hasImage && !thumbnail.IsEmpty())
			hasImage = preview.LoadImageTexture(0, thumbnail);
		if (!hasImage)
		{
			// The three-column grid alternates across both rows. Keep each fallback tied to its slot.
			ResourceName fallback = COAST_THUMBNAIL;
			if (slot % 2 == 1)
				fallback = CASTLE_THUMBNAIL;
			hasImage = preview.LoadImageTexture(0, fallback);
		}
		if (hasImage)
			SCR_WidgetHelper.ResizeToImage(preview);
		preview.SetVisible(hasImage);
	}

	//------------------------------------------------------------------------------------------------
	protected void ResizeDescriptions()
	{
		GetRootWidget().Update();
		foreach (SCR_ButtonBaseComponent button : m_aCards)
		{
			Widget card = button.GetRootWidget();
			if (!card.FindAnyWidget("DescriptionScroll").IsVisible())
				continue;
			float width, height;
			TextWidget.Cast(card.FindAnyWidget("Description")).GetTextSize(width, height);
			SizeLayoutWidget.Cast(card.FindAnyWidget("DescriptionSize")).SetHeightOverride(height + 4);
		}
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuUpdate(float tDelta)
	{
		super.OnMenuUpdate(tDelta);
		if (m_Controller && !m_Controller.m_bGC_VoteClosed)
		{
			int seconds = m_Controller.GC_VoteSeconds();
			if (seconds != m_iClockSeconds)
			{
				RefreshClock(seconds);
				if (seconds == 0)
					RefreshCards(seconds);
			}
		}
		if (m_MenuChat)
			m_MenuChat.Update(tDelta);
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuClose()
	{
		GetGame().GetCallqueue().Remove(ResizeDescriptions);
		if (m_Controller)
			m_Controller.m_GC_OnVoteChanged.Remove(Refresh);
		if (m_Cache)
			m_Cache.m_OnChanged.Remove(OnResult);
		if (m_MenuChat)
			m_MenuChat.Stop();
		foreach (SCR_ButtonBaseComponent card : m_aCards)
			card.m_OnClicked.Remove(OnCard);
		foreach (SCR_ButtonTextComponent details : m_aDetails)
			details.m_OnClicked.Remove(OnDetails);
		m_Continue.m_OnClicked.Remove(OnContinue);
		m_Reroll.m_OnClicked.Remove(OnOption);
		m_Abstain.m_OnClicked.Remove(OnOption);
		super.OnMenuClose();
	}
}
