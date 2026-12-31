//! Server-only, transient website metadata. Native group membership and GC_Slot remain authoritative.
class GC_EventReservation
{
	string faction;
	string group;
	string callsign;
	int company;
	int platoon;
	int squad;
	int unitIndex;
	string prefab;
	string playerName;
	string steamId;
	UUID armaUid;
	GC_Slot target;

	//------------------------------------------------------------------------------------------------
	bool SerializationLoad(LoadContext context)
	{
		string uid;
		if (!context.ReadValue("steamId", steamId) || !GC_PlayerPlatformIdentity.IsSteamId(steamId)
			|| !context.ReadValue("armaUid", uid) || (!uid.IsEmpty() && !UUID.IsUUID(uid)))
			return false;
		uid.ToLower();
		armaUid = uid;
		if (!uid.IsEmpty() && armaUid.IsNull())
			return false;
		if (!context.ReadValue("faction", faction) || faction.IsEmpty() || faction.Length() > 128
			|| !context.ReadValue("group", group) || group.Length() > 256
			|| !context.ReadValue("callsign", callsign) || callsign.Length() > 256
			|| !context.ReadValue("unitIndex", unitIndex) || unitIndex < 0
			|| !context.ReadValue("prefab", prefab) || prefab.IsEmpty() || prefab.Length() > 1024)
			return false;
		if (!context.ReadValue("company", company) || !context.ReadValue("platoon", platoon) || !context.ReadValue("squad", squad))
			return false;
		return context.ReadValue("playerName", playerName) && !playerName.Trim().IsEmpty() && playerName.Length() <= 128
			&& !playerName.Contains("\n") && !playerName.Contains("\r") && !playerName.Contains("<") && !playerName.Contains(">");
	}

	//------------------------------------------------------------------------------------------------
	//! An unnamed exported group gets a generated label. Never use traversal order as a slot key.
	protected bool MatchesGroup(SCR_AIGroup nativeGroup)
	{
		if (!nativeGroup || !nativeGroup.GetFaction() || nativeGroup.GetFaction().GetFactionKey() != faction)
			return false;

		string name = nativeGroup.GetName();
		if (!name.IsEmpty() && name != group)
			return false;
		if (name.IsEmpty() && !group.IsEmpty() && !group.StartsWith("Group "))
			return false;

		string manual = nativeGroup.GC_GetManualCallsign();
		if (!manual.IsEmpty() && manual != callsign)
			return false;
		if (company < 0 && platoon < 0 && squad < 0)
			return true;
		int c, p, s;
		return nativeGroup.GC_ReadCallsignIndices(c, p, s)
			&& (company < 0 || c == company) && (platoon < 0 || p == platoon) && (squad < 0 || s == squad);
	}

	//------------------------------------------------------------------------------------------------
	GC_Slot Resolve(GC_LobbyManager manager)
	{
		GC_Slot match;
		foreach (GC_Slot slot : manager.GetSlots())
		{
			if (!slot || slot.GetAdminSpawnPoint() || slot.GetGroupSlotIndex() != unitIndex)
				continue;
			string authored = slot.GetAuthoredPrefab();
			if (authored != prefab && (prefab.Length() < 18 || !prefab.StartsWith("{") || prefab.Substring(17, 1) != "}" || !authored.StartsWith(prefab.Substring(0, 18))))
				continue;
			if (!MatchesGroup(manager.ResolveSlotGroup(slot)))
				continue;
			if (match)
				return null;
			match = slot;
		}
		return match;
	}

	//------------------------------------------------------------------------------------------------
	//! Resolve the entire incoming set before mutating live slots. Skip stale/ambiguous anchors,
	//! occupied seats, manual claims, explicit locks and casualties. Duplicate identities/targets fail closed.
	static bool Stage(GC_LobbyManager manager, array<ref GC_EventReservation> seats, map<string, string> teams)
	{
		array<string> steamIds = {};
		array<string> identities = {};
		array<GC_Slot> targets = {};
		foreach (GC_EventReservation seat : seats)
		{
			if (!seat || !teams.Contains(seat.faction) || steamIds.Contains(seat.steamId))
				return false;
			steamIds.Insert(seat.steamId);
			if (!seat.armaUid.IsEmpty())
			{
				if (identities.Contains(seat.armaUid))
					return false;
				identities.Insert(seat.armaUid);
				GC_Slot claim = manager.GetSlotByUUID(seat.armaUid);
				if (claim && !claim.IsWaitingForEventPlayer())
					continue;
			}
			GC_Slot slot = seat.Resolve(manager);
			if (!slot || slot.IsKIA() || slot.HasExplicitAdminLock() || manager.GetLotteryForSlot(slot.GetID())
				|| slot.GetPlayerId() > 0 || (!slot.IsWaitingForEventPlayer() && (slot.HasClaim() || slot.GetState() != GC_SlotState.FREE)))
				continue;
			if (targets.Contains(slot))
				return false;
			targets.Insert(slot);
			seat.target = slot;
		}
		return true;
	}
}
