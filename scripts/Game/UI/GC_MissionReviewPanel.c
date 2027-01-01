//! A report tab, independent of the ballot for the next mission.
class GC_MissionReviewPanel
{
	protected GC_LobbyPlayerController m_Controller;
	protected SCR_ButtonTextComponent m_Up;
	protected SCR_ButtonTextComponent m_Down;
	protected SCR_ButtonTextComponent m_Send;
	protected SCR_ButtonTextComponent m_Retry;
	protected SCR_ButtonTextComponent m_Connect;
	protected SCR_ButtonTextComponent m_Anonymous;
	protected SCR_ButtonTextComponent m_Delete;
	protected SCR_ButtonTextComponent m_Cancel;
	protected SCR_ButtonTextComponent m_Manage;
	protected SCR_ButtonTextComponent m_Previous;
	protected SCR_ButtonTextComponent m_Next;
	protected GC_AdminSession m_Session;
	protected bool m_bAnonymous;
	protected bool m_bSavedAnonymous;
	protected bool m_bEditing;
	protected bool m_bDeleting;
	protected bool m_bReveal;
	protected string m_sRevision;
	protected string m_sSavedChoice;
	protected string m_sSavedComment;
	protected bool m_bModerating;
	protected bool m_bMore;
	protected int m_iOffset;
	protected string m_sTarget;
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
		m_Anonymous = Bind(root, "Anonymous");
		m_Delete = Bind(root, "Delete");
		m_Cancel = Bind(root, "Cancel");
		m_Manage = Bind(root, "Manage");
		m_Previous = Bind(root, "Previous");
		m_Next = Bind(root, "Next");
		m_Connect.SetText("#GC-Review_Open");
		m_Connect.m_OnClicked.Insert(Act);
		m_Up.m_OnClicked.Insert(Act);
		m_Down.m_OnClicked.Insert(Act);
		m_Retry.m_OnClicked.Insert(Act);
		m_Send.m_OnClicked.Insert(Act);
		m_Retry.SetText("#GC-Review_Retry");
		if (m_Controller)
		{
			m_Controller.m_GC_OnMissionReview.Insert(Receive);
			m_Controller.m_GC_OnReviewModeration.Insert(ReceiveModeration);
		}
		m_Session = GC_AdminSession.GetManager();
		if (m_Session)
			m_Session.m_OnPlayerRoleChanged.Insert(OnRoleChanged);
	}

	//------------------------------------------------------------------------------------------------
	protected SCR_ButtonTextComponent Bind(Widget root, string name)
	{
		SCR_ButtonTextComponent button = SCR_ButtonTextComponent.GetButtonText("Review" + name, root);
		button.SetText("#GC-Review_" + name);
		button.m_OnClicked.Insert(Act);
		return button;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnRoleChanged(int playerId)
	{
		if (!m_Controller || playerId != m_Controller.GetPlayerId())
			return;
		if (m_bModerating && !GC_AdminSession.HasAccess(m_Controller))
		{
			GetGame().GetCallqueue().Remove(Timeout);
			m_bPending = false;
			Open();
		}
		else if (!m_bPending)
			Render();
	}

	//------------------------------------------------------------------------------------------------
	void Open()
	{
		if (m_bPending)
			return;
		m_bModerating = false;
		m_bEditing = false;
		m_bDeleting = false;
		m_bReveal = false;
		m_sTarget = "";
		m_sState = "";
		m_Comment.SetText("");
		Request("status");
	}

	//------------------------------------------------------------------------------------------------
	void Close()
	{
		GetGame().GetCallqueue().Remove(Timeout);
		if (m_Controller)
		{
			m_Controller.m_GC_OnMissionReview.Remove(Receive);
			m_Controller.m_GC_OnReviewModeration.Remove(ReceiveModeration);
		}
		if (m_Session)
			m_Session.m_OnPlayerRoleChanged.Remove(OnRoleChanged);
		m_Anonymous.m_OnClicked.Remove(Act);
		m_Delete.m_OnClicked.Remove(Act);
		m_Cancel.m_OnClicked.Remove(Act);
		m_Manage.m_OnClicked.Remove(Act);
		m_Previous.m_OnClicked.Remove(Act);
		m_Next.m_OnClicked.Remove(Act);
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
			if (m_bModerating)
				Request("moderate");
			else
				Open();
			return;
		}
		if (clicked == m_Manage && GC_AdminSession.HasAccess(m_Controller))
		{
			if (m_bModerating)
				Open();
			else
			{
				m_bModerating = true;
				m_iOffset = 0;
				m_sState = "";
				m_Comment.SetText("");
				Request("moderate");
			}
			return;
		}
		if (clicked == m_Cancel)
		{
			m_bDeleting = false;
			m_bReveal = false;
			m_bEditing = false;
			if (!m_bModerating)
			{
				m_sChoice = m_sSavedChoice;
				m_bAnonymous = m_bSavedAnonymous;
				m_Comment.SetText(m_sSavedComment);
			}
			Render();
			return;
		}
		if (clicked == m_Delete)
		{
			if (m_bModerating && (!GC_AdminSession.HasAccess(m_Controller) || m_sTarget.IsEmpty()))
				return;
			if (!m_bModerating && (m_sState != "reviewed" || m_sRevision.IsEmpty()))
				return;
			if (!m_bDeleting)
			{
				m_bDeleting = true;
				Render();
			}
			else if (m_bModerating)
				Request("remove");
			else
				Request("delete");
			return;
		}
		if (m_bModerating)
		{
			if (clicked == m_Previous && m_iOffset > 0)
				m_iOffset--;
			else if (clicked == m_Next && m_bMore)
				m_iOffset++;
			else
				return;
			Request("moderate");
			return;
		}
		if ((clicked == m_Send || clicked == m_Up || clicked == m_Down) && m_sState == "reviewed"
			&& !m_bEditing && !m_bDeleting && !m_sRevision.IsEmpty())
		{
			m_bEditing = true;
			if (clicked == m_Send)
			{
				Render();
				return;
			}
		}
		if (m_sState != "ready" && !m_bEditing)
			return;
		if (clicked == m_Anonymous)
		{
			m_bAnonymous = !m_bAnonymous;
			m_bReveal = false;
			Render();
			return;
		}
		if (clicked == m_Up || clicked == m_Down)
		{
			string choice = "up";
			if (clicked == m_Down)
				choice = "down";
			if (choice == m_sChoice && !m_bEditing)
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
		if (m_bEditing)
		{
			if (m_bSavedAnonymous && !m_bAnonymous && !comment.IsEmpty() && !m_bReveal)
			{
				m_bReveal = true;
				Render();
				return;
			}
			Request("edit-" + m_sChoice, comment);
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
		if (m_bModerating && !GC_AdminSession.HasAccess(m_Controller))
			return;
		m_bPending = true;
		Render();
		if (vote == "status" || vote == "moderate")
			m_Status.SetText("#GC-Review_Loading");
		else
			m_Status.SetText("#GC-Review_Saving");
		GetGame().GetCallqueue().CallLater(Timeout, 25000);
		if (m_bModerating)
		{
			string target;
			if (vote == "remove")
				target = m_sTarget;
			m_Controller.GC_RequestMissionReview(vote, "", false, target, m_iOffset);
		}
		else if (vote == "status")
			m_Controller.GC_RequestMissionReview(vote);
		else if (vote == "delete")
			m_Controller.GC_RequestMissionReview(vote, "", false, m_sRevision);
		else
			m_Controller.GC_RequestMissionReview(vote, comment, m_bAnonymous, m_sRevision);
	}

	//------------------------------------------------------------------------------------------------
	protected void Timeout()
	{
		if (m_bModerating)
			ReceiveModeration("offline", "", "", false);
		else
			Receive("offline", 0, 0, "", false, "", false, "");
	}

	//------------------------------------------------------------------------------------------------
	protected void ReceiveModeration(string state, string comment, string target, bool more)
	{
		GetGame().GetCallqueue().Remove(Timeout);
		m_bPending = false;
		m_bDeleting = false;
		m_sState = state;
		m_sTarget = target;
		m_bMore = more;
		m_Comment.SetText(comment);
		Render();
	}

	//------------------------------------------------------------------------------------------------
	protected void Receive(string state, int up, int down, string mine, bool canComment, string comment, bool anonymous, string revision)
	{
		GetGame().GetCallqueue().Remove(Timeout);
		m_bPending = false;
		if ((state == "invalid" || state == "busy") && (m_sState == "ready" || m_sState == "reviewed"))
		{
			Render();
			m_Status.SetText("#GC-Review_Invalid");
			if (state == "busy")
				m_Status.SetText("#GC-Review_RetrySave");
			return;
		}
		m_bEditing = false;
		m_bDeleting = false;
		m_bReveal = false;
		m_sRevision = revision;
		m_sSavedChoice = mine;
		m_sSavedComment = comment;
		m_bAnonymous = anonymous;
		m_bSavedAnonymous = anonymous;
		m_sState = state;
		m_sChoice = mine;
		m_bCanComment = canComment;
		m_iUp = up;
		m_iDown = down;
		m_Comment.SetText(comment);
		Render();
	}

	//------------------------------------------------------------------------------------------------
	protected void Render()
	{
		bool ready = m_sState == "ready";
		bool reviewed = m_sState == "reviewed";
		bool owner = reviewed && !m_sRevision.IsEmpty();
		bool choosing = ready || m_bEditing;
		bool canWrite = choosing && m_bCanComment;
		bool moderating = m_bModerating && GC_AdminSession.HasAccess(m_Controller);
		bool hasText = canWrite || (owner && !m_sSavedComment.IsEmpty()) || (moderating && m_sState == "moderate");
		bool link = m_sState == "link";
		bool showCounts = !moderating && (ready || reviewed || m_sState == "deleted" || ((link || m_sState == "restricted") && (m_iUp > 0 || m_iDown > 0)));
		m_Up.GetRootWidget().SetVisible(showCounts);
		m_Down.GetRootWidget().SetVisible(showCounts);
		m_Up.SetText(m_iUp.ToString());
		m_Down.SetText(m_iDown.ToString());
		m_Up.SetToggled(m_sChoice == "up", false, false);
		m_Down.SetToggled(m_sChoice == "down", false, false);
		m_Up.SetEnabled((choosing || owner) && !m_bPending && !m_bDeleting);
		m_Down.SetEnabled((choosing || owner) && !m_bPending && !m_bDeleting);
		m_Anonymous.GetRootWidget().SetVisible(canWrite);
		m_Anonymous.SetEnabled(!m_bPending);
		m_Anonymous.SetToggled(m_bAnonymous, false, false);
		m_Manage.GetRootWidget().SetVisible(GC_AdminSession.HasAccess(m_Controller) && !m_bEditing && !m_bDeleting);
		m_Manage.SetEnabled(!m_bPending);
		m_Manage.SetText("#GC-Review_Manage");
		if (moderating)
			m_Manage.SetText("#GC-Review_Mine");
		m_Previous.GetRootWidget().SetVisible(moderating);
		m_Next.GetRootWidget().SetVisible(moderating);
		m_Previous.SetEnabled(m_iOffset > 0 && !m_bPending && !m_bDeleting);
		m_Next.SetEnabled(m_bMore && !m_bPending && !m_bDeleting);
		m_Input.SetVisible(hasText);
		m_Comment.SetEnabled(canWrite && !m_bPending);
		m_Send.GetRootWidget().SetVisible((ready || owner) && !m_bDeleting);
		m_Send.SetEnabled(!m_bPending && !m_sChoice.IsEmpty());
		bool canDelete = (owner && !m_bEditing) || (moderating && !m_sTarget.IsEmpty());
		m_Delete.GetRootWidget().SetVisible(canDelete);
		m_Delete.SetEnabled(!m_bPending);
		m_Delete.SetText("#GC-Review_Delete");
		if (moderating)
			m_Delete.SetText("#GC-Review_Remove");
		if (m_bDeleting)
			m_Delete.SetText("#GC-Review_ConfirmDelete");
		m_Cancel.GetRootWidget().SetVisible(m_bEditing || m_bDeleting);
		m_Cancel.SetEnabled(!m_bPending);
		bool retry = !ready && !reviewed && m_sState != "deleted" && m_sState != "moderate" && m_sState != "denied";
		m_Retry.GetRootWidget().SetVisible(retry && !m_bPending);
		m_Connect.GetRootWidget().SetVisible(link && !m_bPending);

		float top = 0.012;
		if (showCounts || moderating || GC_AdminSession.HasAccess(m_Controller))
			top = 0.14;
		if (hasText)
			top = 0.49;
		FrameSlot.SetAnchorMin(m_Send.GetRootWidget(), 0, top);
		FrameSlot.SetAnchorMax(m_Send.GetRootWidget(), 0.32, top + 0.084);
		float left = 0.34;
		if (moderating)
			left = 0;
		FrameSlot.SetAnchorMin(m_Delete.GetRootWidget(), left, top);
		FrameSlot.SetAnchorMax(m_Delete.GetRootWidget(), left + 0.26, top + 0.084);
		FrameSlot.SetAnchorMin(m_Cancel.GetRootWidget(), left + 0.28, top);
		FrameSlot.SetAnchorMax(m_Cancel.GetRootWidget(), left + 0.46, top + 0.084);
		if (ready || owner || canDelete)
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
		if (m_bAnonymous)
			m_Label.SetText("#GC-Review_Private");
		if (owner && !m_bEditing)
		{
			m_Label.SetText("#GC-Review_Public");
			if (m_bAnonymous)
				m_Label.SetText("#GC-Review_AnonymousComment");
		}
		if (moderating)
			m_Label.SetText("#GC-Review_Moderating");
		if (owner)
			m_Send.SetText("#GC-Review_Edit");
		if (m_bEditing)
			m_Send.SetText("#GC-Review_Save");
		if (m_bReveal)
			m_Send.SetText("#GC-Review_Named");

		if (m_bDeleting && moderating)
			m_Status.SetText("#GC-Review_ConfirmRemove");
		else if (m_bDeleting)
			m_Status.SetText("#GC-Review_Permanent");
		else if (m_bReveal)
			m_Status.SetText("#GC-Review_Reveal");
		else if (m_sState == "conflict" || m_sState == "stale")
			m_Status.SetText("#GC-Review_Conflict");
		else if (m_sState == "deleted" || m_sState == "removed")
			m_Status.SetText("#GC-Review_Deleted");
		else if (m_sState == "denied")
			m_Status.SetText("#GC-Review_Denied");
		else if (m_sState == "empty")
			m_Status.SetText("#GC-Review_None");
		else if (m_sState == "moderate")
			m_Status.SetText("");
		else if (m_sState == "link")
			m_Status.SetText("#GC-Review_Link");
		else if (m_sState == "restricted")
			m_Status.SetText("#GC-Review_Restricted");
		else if (m_sState == "unlisted")
			m_Status.SetText("#GC-Review_Unlisted");
		else if (m_sState == "invalid")
			m_Status.SetText("#GC-Review_Invalid");
		else if (m_sState == "busy")
			m_Status.SetText("#GC-Review_Busy");
		else if (choosing)
			m_Status.SetText("#GC-Review_Once");
		else if (owner && m_bAnonymous)
			m_Status.SetText("#GC-Review_AnonSaved");
		else if (owner)
			m_Status.SetText("#GC-Review_Saved");
		else if (reviewed)
			m_Status.SetText("#GC-Review_Recorded");
		else
			m_Status.SetText("#GC-Review_Offline");
	}
}
