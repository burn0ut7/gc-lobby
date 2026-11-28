class GC_CommanderVoicePullAction : GC_ContextMenuAction
{
	protected bool m_bLeadersOnly;

	//------------------------------------------------------------------------------------------------
	void GC_CommanderVoicePullAction(bool leadersOnly)
	{
		m_bLeadersOnly = leadersOnly;
	}

	//------------------------------------------------------------------------------------------------
	override string GetGroupLabel(GC_ContextMenuContext context)
	{
		return "#GC-Voice_Command";
	}

	//------------------------------------------------------------------------------------------------
	override string GetLabel(GC_ContextMenuContext context)
	{
		if (m_bLeadersOnly)
			return "#GC-Voice_PullLeaders";
		return "#GC-Voice_PullFaction";
	}

	//------------------------------------------------------------------------------------------------
	override bool IsVisible(GC_ContextMenuContext context)
	{
		return CanExecute(context);
	}

	//------------------------------------------------------------------------------------------------
	protected bool Resolve(GC_ContextMenuContext context, out FactionKey factionKey, out RplId groupId)
	{
		groupId = RplId.Invalid();
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!context || !manager)
			return false;
		if (context.GetTargetType() == GC_EContextTargetType.GROUP && context.GetVoiceChannelType() == GC_VoiceChannelType.GROUP)
		{
			SCR_AIGroup group = context.GetGroup();
			if (!group || !group.GetFaction())
				return false;
			groupId = Replication.FindItemId(group);
			factionKey = group.GetFaction().GetFactionKey();
		}
		else if (context.GetTargetType() == GC_EContextTargetType.VOICE_CHANNEL)
			factionKey = context.GetFactionKey();
		else
			return false;
		return manager.CanPullFactionVoice(context.GetRequesterPlayerId(), factionKey, context.GetVoiceChannelType(),
			groupId, context.GetVoicePersonalOwnerIdentity(), m_bLeadersOnly);
	}

	//------------------------------------------------------------------------------------------------
	override bool CanExecute(GC_ContextMenuContext context)
	{
		FactionKey factionKey;
		RplId groupId;
		return Resolve(context, factionKey, groupId);
	}

	//------------------------------------------------------------------------------------------------
	override void Execute(GC_ContextMenuContext context)
	{
		FactionKey factionKey;
		RplId groupId;
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (controller && Resolve(context, factionKey, groupId) && controller.GetPlayerId() == context.GetRequesterPlayerId())
			controller.RequestFactionVoicePull(factionKey, context.GetVoiceChannelType(), groupId,
				context.GetVoicePersonalOwnerIdentity(), m_bLeadersOnly);
	}
}
