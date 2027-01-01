//! A report tab, independent of the ballot for the next mission.
class GC_MissionReviewPanel
{
	protected GC_LobbyPlayerController m_Controller;
	protected SCR_ButtonTextComponent m_Up;
	protected SCR_ButtonTextComponent m_Down;
	protected SCR_ButtonTextComponent m_Send;
	protected SCR_ButtonTextComponent m_Retry;
	protected SCR_ButtonTextComponent m_Connect;
	protected MultilineEditBoxWidget m_Comment;
	protected Widget m_Input;
	protected TextWidget m_Label;
	protected TextWidget m_Status;
	protected string m_sState;
	protected string m_sChoice;
	protected bool m_bCanComment;
	protected bool m_bPending;
	protected int m_iUp;
	protected int m_iDown;

	//------------------------------------------------------------------------------------------------
	void GC_MissionReviewPanel(Widget root, GC_LobbyPlayerController controller)
	{
		m_Controller = controller;
		m_Input = root.FindAnyWidget("ReviewTextPanel");
		m_Comment = MultilineEditBoxWidget.Cast(root.FindAnyWidget("ReviewComment"));
		m_Label = TextWidget.Cast(root.FindAnyWidget("ReviewLabel"));
		m_Status = TextWidget.Cast(root.FindAnyWidget("ReviewStatus"));
		m_Up = SCR_ButtonTextComponent.GetButtonText("ReviewUp", root);
		m_Down = SCR_ButtonTextComponent.GetButtonText("ReviewDown", root);
		m_Send = SCR_ButtonTextComponent.GetButtonText("ReviewConfirm", root);
		m_Retry = SCR_ButtonTextComponent.GetButtonText("ReviewRefresh", root);
		m_Connect = SCR_ButtonTextComponent.GetButtonText("ReviewConnect", root);
		m_Connect.SetText("#GC-Review_Open");
		m_Connect.m_OnClicked.Insert(Act);
		m_Up.m_OnClicked.Insert(Act);
		m_Down.m_OnClicked.Insert(Act);
		m_Retry.m_OnClicked.Insert(Act);
		m_Send.m_OnClicked.Insert(Act);
		m_Retry.SetText("#GC-Review_Retry");
		if (m_Controller)
			m_Controller.m_GC_OnMissionReview.Insert(Receive);
	}

	//------------------------------------------------------------------------------------------------
	void Open()
	{
		if (!m_bPending)
			Request("status");
	}

	//------------------------------------------------------------------------------------------------
	void Close()
	{
		GetGame().GetCallqueue().Remove(Timeout);
		if (m_Controller)
			m_Controller.m_GC_OnMissionReview.Remove(Receive);
		m_Up.m_OnClicked.Remove(Act);
		m_Down.m_OnClicked.Remove(Act);
		m_Send.m_OnClicked.Remove(Act);
		m_Retry.m_OnClicked.Remove(Act);
		m_Connect.m_OnClicked.Remove(Act);
		m_Controller = null;
	}

	//------------------------------------------------------------------------------------------------
	//! Match the website's 300 UTF-16 unit limit without truncating multibyte text.
	static bool ValidCommentLength(string comment)
	{
		if (comment.Length() > 1200)
			return false;
		int units;
		for (int i; i < comment.Length(); i++)
		{
			int value = comment.ToAscii(i) & 0xff;
			if ((value & 0xc0) == 0x80)
				continue;
			units++;
			if (value >= 0xf0)
				units++;
		}
		return units <= 300;
	}

	//------------------------------------------------------------------------------------------------
	protected void Act(SCR_ButtonBaseComponent clicked)
	{
		if (m_bPending || !m_Controller)
			return;
		if (clicked == m_Connect)
		{
			GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
			if (m_sState == "link" && mode && mode.GetState() == SCR_EGameModeState.POSTGAME
				&& GetGame().GetPlayerController() == m_Controller && m_Connect.GetRootWidget().IsVisibleInHierarchy())
				OpenConnections();
			return;
		}
		if (clicked == m_Retry)
		{
			Open();
			return;
		}
		if (clicked == m_Up || clicked == m_Down)
		{
			if (m_sState != "ready")
				return;
			string choice = "up";
			if (clicked == m_Down)
				choice = "down";
			if (choice == m_sChoice)
				choice = "";
			m_sChoice = choice;
			Render();
			return;
		}

		if (clicked != m_Send)
			return;
		string comment;
		if (m_bCanComment)
			comment = m_Comment.GetText().Trim();
		if (!ValidCommentLength(comment))
		{
			m_Status.SetText("#GC-Review_Invalid");
			return;
		}
		if (m_sState == "reviewed" && m_bCanComment)
		{
			if (comment.IsEmpty())
				m_Status.SetText("#GC-Review_Empty");
			else
				Request("comment", comment);
		}
		else if (m_sState == "ready" && !m_sChoice.IsEmpty())
			Request(m_sChoice, comment);
	}

	//------------------------------------------------------------------------------------------------
	//! Keep this address fixed. No player, session or mission data go to the browser.
	protected void OpenConnections()
	{
		PlatformService platform = GetGame().GetPlatformService();
		if (platform)
			platform.OpenBrowser("https://new.globalconflicts.net/account.html#connections");
	}

	//------------------------------------------------------------------------------------------------
	protected void Request(string vote, string comment = "")
	{
		if (!m_Controller)
		{
			Timeout();
			return;
		}
		m_bPending = true;
		Render();
		if (vote == "status")
			m_Status.SetText("#GC-Review_Loading");
		else
			m_Status.SetText("#GC-Review_Saving");
		GetGame().GetCallqueue().CallLater(Timeout, 25000);
		m_Controller.GC_RequestMissionReview(vote, comment);
	}

	//------------------------------------------------------------------------------------------------
	protected void Timeout()
	{
		Receive("offline", 0, 0, "", false);
	}

	//------------------------------------------------------------------------------------------------
	protected void Receive(string state, int up, int down, string mine, bool canComment)
	{
		GetGame().GetCallqueue().Remove(Timeout);
		m_bPending = false;
		if (state == "invalid" && (m_sState == "ready" || m_sState == "reviewed"))
		{
			Render();
			m_Status.SetText("#GC-Review_Invalid");
			return;
		}
		m_sState = state;
		m_sChoice = mine;
		m_bCanComment = canComment;
		m_iUp = up;
		m_iDown = down;
		if (state == "reviewed" && !canComment)
			m_Comment.SetText("");
		Render();
	}

	//------------------------------------------------------------------------------------------------
	protected void Render()
	{
		bool ready = m_sState == "ready";
		bool reviewed = m_sState == "reviewed";
		bool canWrite = (ready || reviewed) && m_bCanComment;
		bool link = m_sState == "link";
		bool showCounts = ready || reviewed || ((link || m_sState == "restricted") && (m_iUp > 0 || m_iDown > 0));
		m_Up.GetRootWidget().SetVisible(showCounts);
		m_Down.GetRootWidget().SetVisible(showCounts);
		m_Up.SetText(m_iUp.ToString());
		m_Down.SetText(m_iDown.ToString());
		m_Up.SetToggled(m_sChoice == "up", false, false);
		m_Down.SetToggled(m_sChoice == "down", false, false);
		m_Up.SetEnabled(ready && !m_bPending);
		m_Down.SetEnabled(ready && !m_bPending);
		m_Input.SetVisible(canWrite);
		m_Comment.SetEnabled(canWrite && !m_bPending);
		m_Send.GetRootWidget().SetVisible(ready || canWrite);
		m_Send.SetEnabled(!m_bPending && ((ready && !m_sChoice.IsEmpty()) || (reviewed && canWrite)));
		m_Retry.GetRootWidget().SetVisible(!ready && !reviewed && !m_bPending);
		m_Connect.GetRootWidget().SetVisible(link && !m_bPending);

		float top = 0.012;
		if (showCounts)
			top = 0.14;
		if (canWrite)
			top = 0.49;
		FrameSlot.SetAnchorMin(m_Send.GetRootWidget(), 0, top);
		FrameSlot.SetAnchorMax(m_Send.GetRootWidget(), 0.32, top + 0.084);
		if (ready || canWrite)
			top += 0.105;
		FrameSlot.SetAnchorMin(m_Status, 0, top);
		FrameSlot.SetAnchorMax(m_Status, 1, top + 0.084);

		float retryLeft;
		if (link)
			retryLeft = 0.294;
		FrameSlot.SetAnchorMin(m_Connect.GetRootWidget(), 0, top + 0.10);
		FrameSlot.SetAnchorMax(m_Connect.GetRootWidget(), 0.27, top + 0.184);
		FrameSlot.SetAnchorMin(m_Retry.GetRootWidget(), retryLeft, top + 0.10);
		FrameSlot.SetAnchorMax(m_Retry.GetRootWidget(), retryLeft + 0.24, top + 0.184);

		m_Label.SetText("#GC-Review_Note");
		m_Send.SetText("#GC-Review_Post");
		if (reviewed)
		{
			m_Label.SetText("#GC-Review_Public");
			m_Send.SetText("#GC-Review_Comment");
		}

		if (m_sState == "link")
			m_Status.SetText("#GC-Review_Link");
		else if (m_sState == "restricted")
			m_Status.SetText("#GC-Review_Restricted");
		else if (m_sState == "unlisted")
			m_Status.SetText("#GC-Review_Unlisted");
		else if (m_sState == "invalid")
			m_Status.SetText("#GC-Review_Invalid");
		else if (m_sState == "busy")
			m_Status.SetText("#GC-Review_Busy");
		else if (ready)
			m_Status.SetText("#GC-Review_Once");
		else if (reviewed && canWrite)
			m_Status.SetText("#GC-Review_CommentOnly");
		else if (reviewed)
			m_Status.SetText("#GC-Review_Recorded");
		else
			m_Status.SetText("#GC-Review_Offline");
	}
}
