//! Stable slot wire values match CSI_EColorTeam even when CSI is absent.
enum GC_ESlotTeam
{
	NONE,
	BLUE,
	RED,
	GREEN,
	YELLOW
}

class GC_SlotTeams
{
	//------------------------------------------------------------------------------------------------
	static bool ShowAccent(ImageWidget accent, GC_Slot slot)
	{
		if (!slot || slot.GetTeamColor() == GC_ESlotTeam.NONE)
			return false;

		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager)
			return false;

		Color tint = manager.GetSlotTeamTint(slot.GetTeamColor());
		if (!tint)
			return false;

		accent.SetColor(tint);
		accent.SetOpacity(1);
		return true;
	}
}

modded class GC_LobbyManager
{
	//------------------------------------------------------------------------------------------------
	Color GetSlotTeamTint(int team)
	{
#ifdef CSI_CoalitionSquadInterface
		return CSI_UIHelper.ConvertColorTeamToColor(team);
#else
		switch (team)
		{
			case GC_ESlotTeam.BLUE:
				return Color.FromRGBA(60, 135, 255, 255);
			case GC_ESlotTeam.RED:
				return Color.FromRGBA(240, 65, 65, 255);
			case GC_ESlotTeam.GREEN:
				return Color.FromRGBA(45, 185, 80, 255);
			case GC_ESlotTeam.YELLOW:
				return Color.FromRGBA(255, 235, 0, 255);
			case GC_ESlotTeam.NONE:
				return Color.FromRGBA(225, 225, 225, 255);
		}

		return null;
#endif
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsSupportedTeam(int team)
	{
#ifdef CSI_CoalitionSquadInterface
		array<int> teams = {};
		SCR_Enum.GetEnumValues(CSI_EColorTeam, teams);
		return teams.Contains(team);
#else
		return team >= GC_ESlotTeam.NONE && team <= GC_ESlotTeam.YELLOW;
#endif
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsSquadSlot(int playerId, GC_Slot slot)
	{
		GC_Slot own = GetSlotByPlayerId(playerId);
		return own && own.GetGroup() && own.GetGroup() == slot.GetGroup() && own.GetState() != GC_SlotState.DISCONNECTED;
	}

	//------------------------------------------------------------------------------------------------
	bool CanSetSlotTeam(int playerId, GC_Slot slot)
	{
		if (playerId <= 0 || !slot || GetManager() != this || m_bShutdown || GetSlot(slot.GetID()) != slot)
			return false;

		SCR_EGameModeState phase = GetLobbyPhase();
		if (phase != SCR_EGameModeState.SLOTTING && phase != SCR_EGameModeState.BRIEFING && phase != SCR_EGameModeState.GAME)
			return false;

		if (!IsSquadSlot(playerId, slot))
			return false;

		// During play a roster row can outlive the occupant's native group membership.
		int targetId = slot.GetPlayerId();
		if (phase == SCR_EGameModeState.GAME && targetId > 0
			&& (GetSlotByPlayerId(targetId) != slot || GetPlayerGroup(targetId) != slot.GetGroup()))
			return false;

		return CanEditSquadColor(playerId, slot);
	}

	//------------------------------------------------------------------------------------------------
	//! Only a current claim grants self-service. Vacant roles always require the squad leader.
	protected bool CanEditSquadColor(int playerId, GC_Slot slot)
	{
		SCR_AIGroup group = slot.GetGroup();
		if (!group || !group.GetFaction() || GetPlayerGroup(playerId) != group)
			return false;

		if (slot.GetPlayerId() == playerId)
			return true;

		// Before deployment the engine can elect whoever joined first. Only
		// the squad's lead slot or its CO may edit another role in this group.
		if (GetLobbyPhase() == SCR_EGameModeState.GAME)
			return group.IsPlayerLeader(playerId);

		GC_Slot own = GetSlotByPlayerId(playerId);
		return own && own.GetGroup() == group && !own.IsKIA()
			&& (own.GetGroupSlotIndex() == 0 || own == GetFactionCommanderSlot(group.GetFaction().GetFactionKey()));
	}

	//------------------------------------------------------------------------------------------------
	//! CSI's live settings identify a player, never an empty role.
	bool CanSetPlayerTeam(int requesterId, int targetId)
	{
#ifdef CSI_CoalitionSquadInterface
		if (requesterId <= 0 || targetId <= 0 || GetManager() != this || m_bShutdown)
			return false;

		GC_Slot slot = GetSlotByPlayerId(targetId);
		if (!slot || !slot.GetGroup() || GetPlayerGroup(targetId) != slot.GetGroup())
			return false;

		return CanSetSlotTeam(requesterId, slot);
#else
		return false;
#endif
	}

	//------------------------------------------------------------------------------------------------
	bool TrySetPlayerTeam(int requesterId, int targetId, int team)
	{
		if (!Replication.IsServer() || !IsSupportedTeam(team))
			return false;

		PlayerManager players = GetGame().GetPlayerManager();
		if (!players.IsPlayerConnected(requesterId) || !players.IsPlayerConnected(targetId) || !CanSetPlayerTeam(requesterId, targetId))
			return false;

		GC_Slot slot = GetSlotByPlayerId(targetId);
		slot.SetTeamColor(team);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	bool TrySetSlotTeam(int playerId, int slotId, int team)
	{
		if (!Replication.IsServer() || !IsSupportedTeam(team))
			return false;

		GC_Slot slot = GetSlot(slotId);
		if (!CanSetSlotTeam(playerId, slot) || !GetGame().GetPlayerManager().IsPlayerConnected(playerId))
			return false;

		slot.SetTeamColor(team);
#ifdef CSI_CoalitionSquadInterface
		// The lobby RPC bypasses CSI's settings panel. Publish the same live
		// update as deployment, including clearing a team. Vacancies keep the
		// slot color until their next occupant takes control.
		if (GetLobbyPhase() == SCR_EGameModeState.GAME && slot.GetPlayerId() > 0)
			ApplySlotTeam(slot.GetPlayerId());
#endif
		return true;
	}

#ifdef CSI_CoalitionSquadInterface
	//------------------------------------------------------------------------------------------------
	override protected bool AssignSlotEntity(int playerId, GC_Slot slot)
	{
		if (!super.AssignSlotEntity(playerId, slot))
			return false;

		ApplySlotTeam(playerId);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override void OnGameEnd()
	{
		GetGame().GetCallqueue().Remove(ApplySlotTeam);
		super.OnGameEnd();
	}

	//------------------------------------------------------------------------------------------------
	//! Resolve the canonical claim even when possession uses a temporary respawn slot.
	protected void ApplySlotTeam(int playerId, int retries = 5)
	{
		if (!Replication.IsServer() || GetManager() != this || m_bShutdown || GetLobbyPhase() != SCR_EGameModeState.GAME)
			return;

		GC_Slot slot = GetSlotByPlayerId(playerId);
		if (!slot || !slot.GetGroup() || !GetGame().GetPlayerManager().IsPlayerConnected(playerId))
			return;

		if (retries < 5 && (!slot.GetEntity() || GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId) != slot.GetEntity()))
			return;

		CSI_RplBroadcastManager broadcast = CSI_RplBroadcastManager.GetInstance();
		CSI_PlayerDataManager players = CSI_PlayerDataManager.GetInstance();
		if (GetPlayerGroup(playerId) == slot.GetGroup() && broadcast && players && players.GetPlayerData(playerId))
		{
			broadcast.UpdatePlayerColorTeam(playerId, slot.GetTeamColor());
			return;
		}

		if (retries > 0)
			GetGame().GetCallqueue().CallLater(ApplySlotTeam, 250, false, playerId, retries - 1);
	}
#endif
}

#ifdef CSI_CoalitionSquadInterface
//! Only this RPC exposes the controller that requested a manual change. CSI's
//! data notifications also fire on automatic group resets and cannot authorize edits.
modded class CSI_RplToAuthorityManager
{
	override protected void RpcAsk_UpdatePlayerColorTeam(PlayerId playerID, CSI_EColorTeam colorTeam)
	{
		GC_LobbyManager lobby = GC_LobbyManager.GetManager();
		if (lobby)
		{
			PlayerController requester = PlayerController.Cast(GetOwner());
			CSI_PlayerDataManager players = CSI_PlayerDataManager.GetInstance();
			if (!requester || !m_RplBroadcastManager || !players || !players.GetPlayerData(playerID))
				return;

			if (!lobby.TrySetPlayerTeam(requester.GetPlayerId(), playerID, colorTeam))
				return;
		}

		super.RpcAsk_UpdatePlayerColorTeam(playerID, colorTeam);
	}
}
#endif

modded class GC_LobbyPlayerController
{
	//------------------------------------------------------------------------------------------------
	void RequestSlotTeam(int slotId, int team)
	{
		Rpc(RpcAsk_SetSlotTeam, slotId, team);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_SetSlotTeam(int slotId, int team)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager)
			manager.TrySetSlotTeam(GetPlayerId(), slotId, team);
	}
}
