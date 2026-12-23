//! Builds the voice-channel cards from the authoritative lobby registry.
class GC_VoiceChannelListComponent : SCR_ScriptedWidgetComponent
{
	protected static const ResourceName CHANNEL_LAYOUT = "{6A34000000000001}UI/layouts/Voice/Lobby_Voice_Channel.layout";

	protected Widget m_wChannels;
	protected GC_LobbyManager m_LobbyManager;
	protected ref map<string, Widget> m_mChannelWidgets = new map<string, Widget>();

	override void HandlerAttached(Widget w)
	{
		super.HandlerAttached(w);

		if (SCR_Global.IsEditMode())
			return;

		m_wChannels = m_wRoot.FindAnyWidget("Channels");
		m_LobbyManager = GC_LobbyManager.GetManager();
		if (!m_wChannels || !m_LobbyManager)
		{
			PrintFormat("GC | Voice channel list attach failed: channels=%1 lobbyManager=%2", m_wChannels != null, m_LobbyManager != null, level: LogLevel.WARNING);
			return;
		}

		m_LobbyManager.m_OnRegistryReset.Insert(OnRegistryReset);
		m_LobbyManager.m_OnPlayerConnected.Insert(OnPlayerConnected);
		m_LobbyManager.m_OnRosterPlayerRemoved.Insert(OnPlayerDisconnected);
		m_LobbyManager.m_OnPlayerAffiliationChanged.Insert(OnPlayerAffiliationChanged);
		m_LobbyManager.m_OnFactionTopologyChanged.Insert(OnFactionTopologyChanged);
		m_LobbyManager.m_OnFactionPresentationChanged.Insert(OnFactionPresentationChanged);
		m_LobbyManager.m_OnVoiceAssignmentChanged.Insert(OnVoiceAssignmentChanged);
		m_LobbyManager.m_OnVoiceTopologyChanged.Insert(OnVoiceTopologyChanged);
		m_LobbyManager.m_OnSlotPresentationChanged.Insert(OnSlotPresentationChanged);
		m_LobbyManager.m_OnPlayerRoleChanged.Insert(OnPlayerRoleChanged);
		m_LobbyManager.m_OnLobbyPhaseChanged.Insert(OnLobbyPhaseChanged);
		SCR_AIGroup.GetOnPlayerLeaderChanged().Insert(OnPlayerLeaderChanged);
		Refresh();
	}

	override void HandlerDeattached(Widget w)
	{
		SCR_AIGroup.GetOnPlayerLeaderChanged().Remove(OnPlayerLeaderChanged);
		if (m_LobbyManager)
		{
			m_LobbyManager.m_OnRegistryReset.Remove(OnRegistryReset);
			m_LobbyManager.m_OnPlayerConnected.Remove(OnPlayerConnected);
			m_LobbyManager.m_OnRosterPlayerRemoved.Remove(OnPlayerDisconnected);
			m_LobbyManager.m_OnPlayerAffiliationChanged.Remove(OnPlayerAffiliationChanged);
			m_LobbyManager.m_OnFactionTopologyChanged.Remove(OnFactionTopologyChanged);
			m_LobbyManager.m_OnFactionPresentationChanged.Remove(OnFactionPresentationChanged);
			m_LobbyManager.m_OnVoiceAssignmentChanged.Remove(OnVoiceAssignmentChanged);
			m_LobbyManager.m_OnVoiceTopologyChanged.Remove(OnVoiceTopologyChanged);
			m_LobbyManager.m_OnSlotPresentationChanged.Remove(OnSlotPresentationChanged);
			m_LobbyManager.m_OnPlayerRoleChanged.Remove(OnPlayerRoleChanged);
			m_LobbyManager.m_OnLobbyPhaseChanged.Remove(OnLobbyPhaseChanged);
		}

		ClearChannelWidgets();
		m_LobbyManager = null;
		m_wChannels = null;
		super.HandlerDeattached(w);
	}

	protected void RefreshAdminNamePresentation(int playerId)
	{
		foreach (string channelKey, Widget channelWidget : m_mChannelWidgets)
		{
			if (!channelWidget)
				continue;

			GC_VoiceChannelWidgetComponent channel = GC_VoiceChannelWidgetComponent.Cast(channelWidget.FindHandler(GC_VoiceChannelWidgetComponent));
			if (channel)
				channel.RefreshAdminNamePresentation(playerId);
		}
	}

	protected void OnPlayerRoleChanged(int playerId)
	{
		RefreshAdminNamePresentation(playerId);
		if (ReconcileChannels())
			RefreshPlayers();
	}

	//! Rebuilds the visible channel hierarchy and its membership.
	void Refresh()
	{
		if (!m_wChannels || !m_LobbyManager)
			return;

		ClearChannelWidgets();
		ReconcileChannels();
		RefreshPlayers();
	}

	//! Preserves existing cards and creates/removes only genuine topology changes.
	protected bool ReconcileChannels(int excludedPlayerId = -1)
	{
		if (!m_wChannels || !m_LobbyManager)
			return false;

		array<string> desiredKeys = {};
		bool changed;
		int localPlayerId = GetLocalPlayerId();
		if (!m_LobbyManager.CanUseLobbyVoiceChannels(localPlayerId))
		{
			ClearChannelWidgets();
			return false;
		}

		Faction localFaction = m_LobbyManager.GetPlayerFaction(localPlayerId);
		SCR_EGameModeState phase = m_LobbyManager.GetLobbyPhase();
		bool afterBriefing = GC_LobbyPhase.IsAtOrAfter(phase, SCR_EGameModeState.GAME);
		bool admin = SCR_Global.IsAdmin(localPlayerId);
		GC_VoiceChannelAssignment assigned = m_LobbyManager.GetPlayerVoiceAssignment(localPlayerId);

		// Reopening a lobby view during play or debrief must not restore team rooms, even for admins.
		if (!afterBriefing)
			changed = EnsureTeamChannels(desiredKeys, localFaction, admin, assigned);

		if (admin || phase != SCR_EGameModeState.BRIEFING || !localFaction || (assigned && assigned.GetChannelType() == GC_VoiceChannelType.GLOBAL))
			changed = EnsureChannel(desiredKeys, GC_VoiceChannelType.GLOBAL) || changed;

		array<int> connectedPlayers = {};
		GetGame().GetPlayerManager().GetPlayers(connectedPlayers);
		set<UUID> occupiedRooms;
		if (afterBriefing)
		{
			occupiedRooms = new set<UUID>();
			foreach (int memberId : connectedPlayers)
			{
				if (memberId == excludedPlayerId)
					continue;
				GC_VoiceChannelAssignment member = m_LobbyManager.GetPlayerVoiceAssignment(memberId);
				if (member && member.GetChannelType() == GC_VoiceChannelType.PERSONAL)
					occupiedRooms.Insert(member.GetPersonalOwnerIdentity());
			}
		}

		foreach (int ownerPlayerId : connectedPlayers)
		{
			if (ownerPlayerId == excludedPlayerId || ownerPlayerId == localPlayerId)
				continue;
			UUID ownerIdentity = m_LobbyManager.GetPlayerVoiceIdentity(ownerPlayerId);
			if (ownerIdentity.IsEmpty() || (afterBriefing && !occupiedRooms.Contains(ownerIdentity)))
				continue;
			bool assignedPersonal = assigned && assigned.GetChannelType() == GC_VoiceChannelType.PERSONAL && assigned.GetPersonalOwnerIdentity() == ownerIdentity;
			if (admin || assignedPersonal || m_LobbyManager.CanAccessPersonalVoiceChannel(localPlayerId, ownerIdentity))
				changed = EnsureChannel(desiredKeys, GC_VoiceChannelType.PERSONAL, m_LobbyManager.GetPersonalVoiceChannelFaction(ownerIdentity), null, ownerIdentity, ownerPlayerId) || changed;
		}

		// The local personal channel follows the other personal rooms.
		if (localPlayerId > 0)
		{
			UUID localIdentity = m_LobbyManager.GetPlayerVoiceIdentity(localPlayerId);
			if (!localIdentity.IsEmpty())
				changed = EnsureChannel(desiredKeys, GC_VoiceChannelType.PERSONAL, m_LobbyManager.GetPersonalVoiceChannelFaction(localIdentity), null, localIdentity, localPlayerId) || changed;
		}

		array<string> removedKeys = {};
		foreach (string existingKey, Widget channelWidget : m_mChannelWidgets)
		{
			if (!desiredKeys.Contains(existingKey))
				removedKeys.Insert(existingKey);
		}
		foreach (string removedKey : removedKeys)
		{
			Widget removedWidget;
			if (m_mChannelWidgets.Find(removedKey, removedWidget) && removedWidget)
				removedWidget.RemoveFromHierarchy();
			m_mChannelWidgets.Remove(removedKey);
			changed = true;
		}

		return changed;
	}

	//------------------------------------------------------------------------------------------------
	protected bool EnsureTeamChannels(array<string> desiredKeys, Faction localFaction, bool admin, GC_VoiceChannelAssignment assigned)
	{
		bool changed;
		// An admin may assign the player a room outside their usual visible faction.
		foreach (Faction faction : m_LobbyManager.GetRegisteredFactions())
		{
			if (!faction)
				continue;

			FactionKey key = faction.GetFactionKey();
			bool showFaction = admin || localFaction == faction;
			if (!showFaction && (!assigned || assigned.GetFactionKey() != key))
				continue;

			if (showFaction || assigned.GetChannelType() == GC_VoiceChannelType.FACTION)
				changed = EnsureChannel(desiredKeys, GC_VoiceChannelType.FACTION, faction) || changed;

			foreach (SCR_AIGroup group : m_LobbyManager.GetGroupsForFaction(key))
			{
				if (showFaction || (assigned.GetChannelType() == GC_VoiceChannelType.GROUP && assigned.GetGroupRplId() == Replication.FindItemId(group)))
					changed = EnsureChannel(desiredKeys, GC_VoiceChannelType.GROUP, faction, group) || changed;
			}
		}
		return changed;
	}

	//------------------------------------------------------------------------------------------------
	protected int GetLocalPlayerId()
	{
		SCR_PlayerController playerController = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		if (!playerController)
			return -1;

		return playerController.GetPlayerId();
	}

	protected void OnRegistryReset(int revision)
	{
		Refresh();
	}

	protected void OnPlayerConnected(int playerId)
	{
		if (ReconcileChannels())
			RefreshPlayers();
		else
			RefreshPlayer(playerId);
	}

	protected void OnPlayerDisconnected(int playerId)
	{
		foreach (string channelKey, Widget channelWidget : m_mChannelWidgets)
		{
			GC_VoiceChannelWidgetComponent channel;
			if (channelWidget)
				channel = GC_VoiceChannelWidgetComponent.Cast(channelWidget.FindHandler(GC_VoiceChannelWidgetComponent));
			if (channel)
				channel.RemovePlayer(playerId);
		}
		ReconcileChannels(playerId);
	}

	protected void OnPlayerAffiliationChanged(int playerId)
	{
		if (playerId == GetLocalPlayerId() && ReconcileChannels())
			RefreshPlayers();
		else
			RefreshPlayer(playerId);
	}

	protected void OnFactionTopologyChanged(Faction faction)
	{
		if (ReconcileChannels())
			RefreshPlayers();
		else
			QueuePlayerOrder();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnPlayerLeaderChanged(int groupId, int playerId)
	{
		if (m_LobbyManager && GC_LobbyPhase.IsAtOrAfter(m_LobbyManager.GetLobbyPhase(), SCR_EGameModeState.GAME))
			QueuePlayerOrder();
	}

	//------------------------------------------------------------------------------------------------
	//! A squad can be split across HQ, personal and other squads' rooms.
	protected void QueuePlayerOrder(Faction refreshFaction = null)
	{
		foreach (string key, Widget card : m_mChannelWidgets)
		{
			if (!card)
				continue;
			GC_VoiceChannelWidgetComponent channel = GC_VoiceChannelWidgetComponent.Cast(card.FindHandler(GC_VoiceChannelWidgetComponent));
			if (!channel)
				continue;
			channel.QueuePlayerOrder();
			if (refreshFaction && channel.GetFaction() == refreshFaction)
				channel.RefreshPresentation();
		}
	}

	protected void OnFactionPresentationChanged(Faction faction)
	{
		QueuePlayerOrder(faction);
	}

	protected void OnVoiceAssignmentChanged(int playerId)
	{
		if (ReconcileChannels())
			RefreshPlayers();
		else
			RefreshPlayer(playerId);
	}

	protected void OnVoiceTopologyChanged(int playerId)
	{
		if (ReconcileChannels())
			RefreshPlayers();
	}

	protected void OnSlotPresentationChanged(GC_Slot slot)
	{
		if (slot && slot.GetPlayerId() > 0)
			RefreshPlayer(slot.GetPlayerId());
	}

	protected void OnLobbyPhaseChanged(SCR_EGameModeState phase)
	{
		RefreshMembership();
	}

	// An unslotted spectator can keep both the same body and the same
	// assignment through briefing, so no assignment event is guaranteed.
	void RefreshMembership()
	{
		if (!m_wChannels || !m_LobbyManager)
			return;

		ReconcileChannels();
		RefreshPlayers();
	}

	protected void RefreshPlayers()
	{
		if (!m_LobbyManager)
		{
			Print("GC | Voice channel player refresh skipped: lobby manager unavailable", level: LogLevel.WARNING);
			return;
		}

		array<int> connectedPlayers = {};
		GetGame().GetPlayerManager().GetPlayers(connectedPlayers);

		foreach (string channelKey, Widget channelWidget : m_mChannelWidgets)
		{
			if (!channelWidget)
				continue;

			GC_VoiceChannelWidgetComponent channel = GC_VoiceChannelWidgetComponent.Cast(channelWidget.FindHandler(GC_VoiceChannelWidgetComponent));
			if (!channel)
				continue;

			array<int> members = m_LobbyManager.GetVoiceChannelMembers(channel.GetChannelType(), channel.GetFaction(), channel.GetGroup(), channel.GetPersonalOwnerIdentity(), connectedPlayers);
			channel.SetPlayers(members, m_LobbyManager);
		}

	}

	protected void RefreshPlayer(int playerId)
	{
		if (!m_LobbyManager || playerId <= 0)
			return;

		foreach (string channelKey, Widget channelWidget : m_mChannelWidgets)
		{
			if (!channelWidget)
				continue;
			GC_VoiceChannelWidgetComponent channel = GC_VoiceChannelWidgetComponent.Cast(channelWidget.FindHandler(GC_VoiceChannelWidgetComponent));
			if (!channel)
				continue;

			if (IsChannelMember(channel, playerId))
				channel.UpsertPlayer(playerId, m_LobbyManager);
			else
				channel.RemovePlayer(playerId);
		}
	}

	protected bool IsChannelMember(GC_VoiceChannelWidgetComponent channel, int playerId)
	{
		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (!channel || !playerManager || !playerManager.IsPlayerConnected(playerId))
			return false;

		GC_VoiceChannelAssignment assignment = m_LobbyManager.GetPlayerVoiceAssignment(playerId);
		GC_VoiceChannelType assignedType = GC_VoiceChannelType.GLOBAL;
		if (assignment)
			assignedType = assignment.GetChannelType();
		if (assignedType != channel.GetChannelType())
			return false;

		if (assignedType == GC_VoiceChannelType.GLOBAL)
			return true;
		if (!assignment)
			return false;
		if (assignedType == GC_VoiceChannelType.FACTION && channel.GetFaction())
			return assignment.GetFactionKey() == channel.GetFaction().GetFactionKey();
		if (assignedType == GC_VoiceChannelType.GROUP && channel.GetGroup())
			return assignment.GetGroupRplId() == Replication.FindItemId(channel.GetGroup());
		if (assignedType == GC_VoiceChannelType.PERSONAL)
			return assignment.GetPersonalOwnerIdentity() == channel.GetPersonalOwnerIdentity();

		return false;
	}

	protected bool EnsureChannel(array<string> desiredKeys, GC_VoiceChannelType channelType, Faction faction = null, SCR_AIGroup group = null, UUID personalOwnerIdentity = "", int personalOwnerPlayerId = -1)
	{
		string channelKey = GetChannelKey(channelType, faction, group, personalOwnerIdentity);
		if (desiredKeys.Contains(channelKey))
			return false;
		desiredKeys.Insert(channelKey);
		int channelOrder = desiredKeys.Count() - 1;
		if (m_mChannelWidgets.Contains(channelKey))
		{
			Widget existingWidget;
			m_mChannelWidgets.Find(channelKey, existingWidget);
			if (existingWidget)
				existingWidget.SetZOrder(channelOrder);
			GC_VoiceChannelWidgetComponent existingChannel;
			if (existingWidget)
				existingChannel = GC_VoiceChannelWidgetComponent.Cast(existingWidget.FindHandler(GC_VoiceChannelWidgetComponent));
			if (existingChannel && (existingChannel.GetFaction() != faction || existingChannel.GetGroup() != group || existingChannel.GetPersonalOwnerPlayerId() != personalOwnerPlayerId))
				existingChannel.Configure(channelType, faction, group, personalOwnerIdentity, personalOwnerPlayerId);
			return false;
		}

		Widget channelWidget = GetGame().GetWorkspace().CreateWidgets(CHANNEL_LAYOUT, m_wChannels);
		if (!channelWidget)
		{
			PrintFormat("GC | Failed to create voice channel widget type=%1", channelType, level: LogLevel.WARNING);
			return false;
		}

		GC_VoiceChannelWidgetComponent channel = GC_VoiceChannelWidgetComponent.Cast(channelWidget.FindHandler(GC_VoiceChannelWidgetComponent));
		if (!channel)
		{
			PrintFormat("GC | Voice channel widget missing GC_VoiceChannelWidgetComponent type=%1", channelType, level: LogLevel.WARNING);
			channelWidget.RemoveFromHierarchy();
			return false;
		}

		channel.Configure(channelType, faction, group, personalOwnerIdentity, personalOwnerPlayerId);
		channelWidget.SetZOrder(channelOrder);
		m_mChannelWidgets.Set(channelKey, channelWidget);
		return true;
	}

	protected string GetChannelKey(GC_VoiceChannelType channelType, Faction faction = null, SCR_AIGroup group = null, UUID personalOwnerIdentity = "")
	{
		if (channelType == GC_VoiceChannelType.GLOBAL)
			return "global";
		if (channelType == GC_VoiceChannelType.FACTION && faction)
			return "faction:" + faction.GetFactionKey();
		if (channelType == GC_VoiceChannelType.GROUP && group)
			return string.Format("group:%1", Replication.FindItemId(group));
		if (channelType == GC_VoiceChannelType.PERSONAL)
			return "personal:" + personalOwnerIdentity;
		return string.Format("invalid:%1", channelType);
	}

	protected void ClearChannelWidgets()
	{
		foreach (string channelKey, Widget channelWidget : m_mChannelWidgets)
		{
			if (channelWidget)
				channelWidget.RemoveFromHierarchy();
		}

		m_mChannelWidgets.Clear();

		if (!m_wChannels)
			return;

		Widget previewChannel = m_wChannels.GetChildren();
		while (previewChannel)
		{
			Widget nextChannel = previewChannel.GetSibling();
			previewChannel.RemoveFromHierarchy();
			previewChannel = nextChannel;
		}
	}
}
