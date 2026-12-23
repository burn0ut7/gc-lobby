//! Presentation binding for one dynamically-created voice-channel card.
class GC_VoiceChannelWidgetComponent : SCR_ScriptedWidgetComponent
{
	protected static const ResourceName PLAYER_ROW_LAYOUT = "{6A33000000000001}UI/layouts/Players/Lobby_Player_Row.layout";

	protected GC_VoiceChannelType m_ChannelType;
	protected Faction m_Faction;
	protected SCR_AIGroup m_Group;
	protected SCR_CallsignGroupComponent m_CallsignComponent;
	protected UUID m_PersonalOwnerIdentity;
	protected int m_iPersonalOwnerPlayerId = -1;
	protected Widget m_wPlayers;
	protected ref map<int, Widget> m_mPlayerRows = new map<int, Widget>();

	override void HandlerAttached(Widget w)
	{
		super.HandlerAttached(w);

		if (SCR_Global.IsEditMode())
			return;

		m_wPlayers = m_wRoot.FindAnyWidget("Players");
		Widget headerWidget = m_wRoot.FindAnyWidget("ChannelHeader");
		if (headerWidget)
		{
			GC_VoiceChannelHeaderComponent header = GC_VoiceChannelHeaderComponent.Cast(headerWidget.FindHandler(GC_VoiceChannelHeaderComponent));
			if (header)
				header.SetChannel(this);
			else
				Print("GC | Voice channel header missing GC_VoiceChannelHeaderComponent", level: LogLevel.ERROR);
		}
		else
		{
			Print("GC | Voice channel root missing ChannelHeader widget", level: LogLevel.ERROR);
		}

		ClearPlayerRows();
	}

	void RefreshAdminNamePresentation(int playerId = -1)
	{
		if (!m_wRoot)
			return;

		int presentedPlayerId = -1;
		if (m_ChannelType == GC_VoiceChannelType.PERSONAL)
			presentedPlayerId = m_iPersonalOwnerPlayerId;
		GC_PlayerNamePresentation.Apply(m_wRoot.FindAnyWidget("ChannelName"), presentedPlayerId);

		if (playerId > 0)
		{
			Widget rowWidget;
			if (!m_mPlayerRows.Find(playerId, rowWidget) || !rowWidget)
				return;
			GC_VoicePlayerRowComponent row = GC_VoicePlayerRowComponent.Cast(rowWidget.FindHandler(GC_VoicePlayerRowComponent));
			if (row)
				row.RefreshAdminNamePresentation();
			return;
		}

		foreach (int rowPlayerId, Widget rowWidget : m_mPlayerRows)
		{
			if (!rowWidget)
				continue;
			GC_VoicePlayerRowComponent row = GC_VoicePlayerRowComponent.Cast(rowWidget.FindHandler(GC_VoicePlayerRowComponent));
			if (row)
				row.RefreshAdminNamePresentation();
		}
	}

	void Configure(GC_VoiceChannelType channelType, Faction faction = null, SCR_AIGroup group = null, UUID personalOwnerIdentity = "", int personalOwnerPlayerId = -1)
	{
		if (m_CallsignComponent)
			m_CallsignComponent.GetOnCallsignChanged().Remove(OnCallsignChanged);
		m_CallsignComponent = null;

		m_ChannelType = channelType;
		m_Faction = faction;
		m_Group = group;
		m_PersonalOwnerIdentity = personalOwnerIdentity;
		m_iPersonalOwnerPlayerId = personalOwnerPlayerId;
		if (channelType == GC_VoiceChannelType.GROUP && group)
		{
			m_CallsignComponent = SCR_CallsignGroupComponent.Cast(group.FindComponent(SCR_CallsignGroupComponent));
			if (m_CallsignComponent)
				m_CallsignComponent.GetOnCallsignChanged().Insert(OnCallsignChanged);
		}
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	//! Preview cards can exist before the base game assigns or replicates callsigns.
	protected void OnCallsignChanged(int companyIndex, int platoonIndex, int squadIndex, int characterNumber, ERoleCallsign characterRole)
	{
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	override void HandlerDeattached(Widget w)
	{
		GetGame().GetCallqueue().Remove(ApplyPlayerOrder);
		if (m_CallsignComponent)
			m_CallsignComponent.GetOnCallsignChanged().Remove(OnCallsignChanged);
		m_CallsignComponent = null;
		super.HandlerDeattached(w);
	}

	void RefreshPresentation()
	{
		Refresh();
	}

	GC_VoiceChannelType GetChannelType()
	{
		return m_ChannelType;
	}

	Faction GetFaction()
	{
		return m_Faction;
	}

	SCR_AIGroup GetGroup()
	{
		return m_Group;
	}

	UUID GetPersonalOwnerIdentity()
	{
		return m_PersonalOwnerIdentity;
	}

	int GetPersonalOwnerPlayerId()
	{
		return m_iPersonalOwnerPlayerId;
	}

	//! Replaces the card's player rows from a fresh authoritative membership query.
	void SetPlayers(array<int> playerIds, GC_LobbyManager lobbyManager)
	{
		if (!m_wPlayers || !lobbyManager)
		{
			PrintFormat("GC | Voice channel player rows skipped: playersWidget=%1 lobbyManager=%2", m_wPlayers != null, lobbyManager != null, level: LogLevel.WARNING);
			return;
		}

		// Preserve speaking indicators when refreshing an already open room.
		set<int> members = new set<int>();
		foreach (int id : playerIds)
			members.Insert(id);
		for (int i = m_mPlayerRows.Count() - 1; i >= 0; i--)
		{
			int existing = m_mPlayerRows.GetKey(i);
			if (!members.Contains(existing))
				RemovePlayer(existing);
		}

		foreach (int playerId : playerIds)
			UpsertPlayer(playerId, lobbyManager);
	}

	void UpsertPlayer(int playerId, GC_LobbyManager lobbyManager)
	{
		if (!m_wPlayers || !lobbyManager || playerId <= 0)
			return;

		Widget rowWidget;
		if (!m_mPlayerRows.Find(playerId, rowWidget))
		{
			rowWidget = GetGame().GetWorkspace().CreateWidgets(PLAYER_ROW_LAYOUT, m_wPlayers);
			if (!rowWidget)
				return;
			m_mPlayerRows.Set(playerId, rowWidget);
		}

		GC_VoicePlayerRowComponent row = GC_VoicePlayerRowComponent.Cast(rowWidget.FindHandler(GC_VoicePlayerRowComponent));
		if (!row)
		{
			Print("GC | Voice channel player row missing GC_VoicePlayerRowComponent", level: LogLevel.WARNING);
			RemovePlayer(playerId);
			return;
		}

		row.SetPlayer(playerId, lobbyManager.GetSlotByPlayerId(playerId));
		QueuePlayerOrder();
	}

	//------------------------------------------------------------------------------------------------
	void QueuePlayerOrder()
	{
		if (m_mPlayerRows.Count() < 2)
			return;

		GetGame().GetCallqueue().Remove(ApplyPlayerOrder);
		GetGame().GetCallqueue().CallLater(ApplyPlayerOrder, 0);
	}

	//------------------------------------------------------------------------------------------------
	//! Keep row instances and their voice activity intact across moves and team edits.
	protected void ApplyPlayerOrder()
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager || !m_wPlayers || m_mPlayerRows.Count() < 2)
			return;

		array<int> remaining = {};
		foreach (int playerId, Widget row : m_mPlayerRows)
			remaining.Insert(playerId);
		array<int> ordered = {};
		if (m_Group)
			AppendSquad(manager, m_Group, remaining, ordered);

		foreach (Faction faction : manager.GetRegisteredFactions())
		{
			if (!faction || remaining.IsEmpty())
				continue;
			foreach (SCR_AIGroup group : manager.GetGroupsForFaction(faction.GetFactionKey()))
			{
				if (remaining.IsEmpty())
					break;
				if (group != m_Group)
					AppendSquad(manager, group, remaining, ordered);
			}
		}

		remaining.Sort();
		ordered.InsertAll(remaining);
		foreach (int index, int memberId : ordered)
		{
			Widget member = m_mPlayerRows.Get(memberId);
			if (member && member.GetZOrder() != index)
				member.SetZOrder(index);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void AppendSquad(GC_LobbyManager manager, SCR_AIGroup group, array<int> remaining, array<int> ordered)
	{
		array<int> members = {};
		foreach (int playerId : group.GetPlayerIDs())
		{
			if (remaining.RemoveItem(playerId))
				members.Insert(playerId);
		}
		if (members.IsEmpty())
			return;

		// During slotting the engine may elect the first joiner instead of the lead role.
		int leaderId = -1;
		if (GC_LobbyPhase.IsAtOrAfter(manager.GetLobbyPhase(), SCR_EGameModeState.GAME))
			leaderId = group.GetLeaderID();
		bool useTeams = false;
#ifdef CSI_CoalitionSquadInterface
		useTeams = GC_SlotTeams.IsLocalSquad(manager, group);
#endif
		AppendMembers(manager.GetSlotsForGroup(group), members, leaderId, useTeams, ordered);
	}

	//------------------------------------------------------------------------------------------------
	protected static void AppendMembers(array<ref GC_Slot> slots, array<int> members, int leaderId, bool useTeams, array<int> ordered)
	{
		if (leaderId <= 0 && !slots.IsEmpty() && slots[0].GetGroupSlotIndex() == 0)
			leaderId = slots[0].GetPlayerId();
		if (!members.RemoveItem(leaderId))
			leaderId = -1;
		else
			ordered.Insert(leaderId);

		int leaderTeam = GC_ESlotTeam.NONE;
		array<int> teams = {};
		map<int, ref array<int>> byTeam = new map<int, ref array<int>>();
		foreach (GC_Slot slot : slots)
		{
			int occupant = slot.GetPlayerId();
			if (useTeams && leaderId > 0 && occupant == leaderId)
				leaderTeam = slot.GetTeamColor();
			if (!members.RemoveItem(occupant))
				continue;

			if (!useTeams)
			{
				ordered.Insert(occupant);
				continue;
			}

			int team = slot.GetTeamColor();
			array<int> bucket = byTeam.Get(team);
			if (!bucket)
			{
				bucket = {};
				byTeam.Set(team, bucket);
				if (team != GC_ESlotTeam.NONE)
					teams.Insert(team);
			}
			bucket.Insert(occupant);
		}

		if (teams.RemoveItemOrdered(leaderTeam))
			teams.InsertAt(leaderTeam, 0);
		if (byTeam.Contains(GC_ESlotTeam.NONE))
			teams.Insert(GC_ESlotTeam.NONE);
		foreach (int color : teams)
			ordered.InsertAll(byTeam.Get(color));

		// Native members waiting for a claim still belong with their squad.
		members.Sort();
		ordered.InsertAll(members);
	}

	void RemovePlayer(int playerId)
	{
		Widget rowWidget;
		if (!m_mPlayerRows.Find(playerId, rowWidget))
			return;
		if (rowWidget)
			rowWidget.RemoveFromHierarchy();
		m_mPlayerRows.Remove(playerId);
		QueuePlayerOrder();
	}

	protected void Refresh()
	{
		if (!m_wRoot)
			return;

		TextWidget channelName = TextWidget.Cast(m_wRoot.FindAnyWidget("ChannelName"));
		if (!channelName)
			return;

		switch (m_ChannelType)
		{
			case GC_VoiceChannelType.GLOBAL:
				channelName.SetText("GLOBAL");
				break;
			case GC_VoiceChannelType.FACTION:
			{
				string factionName;
				if (m_Faction)
				{
					UIInfo factionUIInfo = m_Faction.GetUIInfo();
					if (factionUIInfo)
						factionName = WidgetManager.Translate(factionUIInfo.GetName());
					else
						factionName = WidgetManager.Translate(m_Faction.GetFactionName());
				}

				if (factionName.IsEmpty())
					channelName.SetText("FACTION HQ");
				else
					channelName.SetTextFormat("%1 HQ", factionName);
				break;
			}
			case GC_VoiceChannelType.GROUP:
				channelName.SetText(GC_GroupCallsignHelper.GetDisplayName(m_Group));
				break;
			case GC_VoiceChannelType.PERSONAL:
			{
				string ownerName = GetGame().GetPlayerManager().GetPlayerName(m_iPersonalOwnerPlayerId);
				if (ownerName.IsEmpty())
					channelName.SetText("PERSONAL CHANNEL");
				else
					channelName.SetTextFormat("%1's CHANNEL", ownerName);
				break;
			}
		}

		RefreshFactionColor();
		RefreshAdminNamePresentation();
	}

	//! Use the same configured dark faction color as the faction-card backing.
	void RefreshFactionColor()
	{
		if (!m_wRoot)
			return;

		ImageWidget background = ImageWidget.Cast(m_wRoot.FindAnyWidget("ChannelHeaderBackground"));
		if (!background)
			return;

		SCR_Faction faction = SCR_Faction.Cast(m_Faction);
		if (faction && (m_ChannelType == GC_VoiceChannelType.FACTION || m_ChannelType == GC_VoiceChannelType.GROUP))
			background.SetColor(faction.GetOutlineFactionColor());
		else
			background.SetColor(GC_LobbyPalette.Surface());
	}

	protected void ClearPlayerRows()
	{
		if (!m_wPlayers)
			return;

		Widget child = m_wPlayers.GetChildren();
		while (child)
		{
			Widget nextChild = child.GetSibling();
			child.RemoveFromHierarchy();
			child = nextChild;
		}

		m_mPlayerRows.Clear();
	}
}
