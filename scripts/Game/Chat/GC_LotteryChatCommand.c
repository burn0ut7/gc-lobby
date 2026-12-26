//! Only locally generated lobby notices receive the announcement styling.
class GC_LobbyNoticeChatMessage : SCR_ChatMessage
{
	string m_sIcon;

	void GC_LobbyNoticeChatMessage(string message) {}
}

//! Use native slash-command parsing. Unrelated modes retain their command handler.
[BaseContainerProps(configRoot: true)]
modded class SCR_ChatPanelManager
{
	protected static const string GC_LOTTERY_COMMAND = "join";

	//------------------------------------------------------------------------------------------------
	//! Native invokers persist across sessions. Keep mode-only commands local to this list.
	void GC_CollectChatCommands(GC_ChatCompletion list, bool allowPrivateMessages)
	{
		GC_BabelComponent babel = GC_GetTranslator();
		if (babel)
			list.Add("language", "Switch language (" + babel.Spoken() + ")");
		list.Add(GC_LOTTERY_COMMAND, "Enter lottery");
		if (GC_LobbyGameMode.GetGameMode())
			list.Add("fixaudio", "Refresh muffled hearing");
		if (allowPrivateMessages)
			list.Add(GC_ChatArguments.PM, "Private message");

		foreach (string name : GetAllRegisteredCommands())
		{
			if (name != GC_ChatArguments.PM)
				list.Add(name);
		}
	}

	//------------------------------------------------------------------------------------------------
	void GC_ShowLotteryMessage(string message)
	{
		GC_ShowLobbyNotice("SLOT LOTTERY", message, "gameMechanics");
	}

	//------------------------------------------------------------------------------------------------
	void GC_ShowLobbyNotice(string title, string message, string icon)
	{
		if (!GC_LobbyManager.GetManager() || message.IsEmpty())
			return;

		// Native delivery wakes the history panel without opening the editor or taking focus.
		GC_LobbyNoticeChatMessage notice = new GC_LobbyNoticeChatMessage(title + "  |  " + message);
		notice.m_sIcon = icon;
		OnNewMessage(notice);
		GC_AdminMessagePopupComponent.PlayNotificationSound();
	}

	//------------------------------------------------------------------------------------------------
	protected GC_BabelComponent GC_GetTranslator()
	{
		GC_LobbyPlayerController local = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (!local)
			return null;

		GC_BabelComponent babel = local.GC_LocalBabel();
		if (!babel)
			return null;

		if (babel.NextLanguage() == babel.Spoken())
			return null;

		return babel;
	}

	//------------------------------------------------------------------------------------------------
	override void Internal_OnChatCommand(SCR_ChatPanel panel, string command, string otherData)
	{
		if (command == "fixaudio" && GC_LobbyGameMode.GetGameMode() && GC_LobbyManager.GetManager())
		{
			if (!GC_LobbyNoiseFilterEffect.RefreshLocalHearing())
				GC_ShowLobbyNotice("AUDIO", "Use /fixaudio above water while conscious or spectating.", "gameMechanics");
			return;
		}

		if (command == "language" && GC_GetTranslator())
		{
			GC_LobbyPlayerController.Cast(GetGame().GetPlayerController()).GC_CycleLanguage();
			return;
		}

		if (command == GC_ChatArguments.PM && GC_LobbyManager.GetManager())
		{
			GC_LobbyPlayerController sender = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
			if (!sender || !panel || !panel.GC_CanUsePrivateMessages())
			{
				GC_AdminActionLogger.Log(SCR_PlayerController.GetLocalPlayerId(), "chat-pm", "chat", "rejected-admin-chat-required");
				return;
			}

			sender.GC_RequestPrivateMessage(otherData, panel.GC_SelectedRecipient());
			return;
		}

		if (command != GC_LOTTERY_COMMAND || !GC_LobbyManager.GetManager())
		{
			super.Internal_OnChatCommand(panel, command, otherData);
			return;
		}
		otherData.TrimInPlace();
		if (!otherData.IsEmpty())
		{
			GC_ShowLotteryMessage("Type /join to enter the newest open lottery.");
			return;
		}
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (controller)
			controller.RequestEnterSlotLottery();
	}
}
