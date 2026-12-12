//! Sort numerically even when a manual name or a native callsign fallback is displayed.
class GC_GroupCallsignOrder
{
	protected int m_iCompany = int.MAX;
	protected int m_iPlatoon = int.MAX;
	protected int m_iSquad = int.MAX;

	//------------------------------------------------------------------------------------------------
	void GC_GroupCallsignOrder(SCR_AIGroup group)
	{
		int company, platoon, squad;
		if (!group.GC_ReadCallsignIndices(company, platoon, squad))
		{
			company = -1;
			platoon = -1;
			squad = -1;
		}

		// Blank levels follow the native assignment. Unresolved levels sort last.
		if (company < 0 || platoon < 0 || squad < 0)
		{
			SCR_CallsignGroupComponent component = SCR_CallsignGroupComponent.Cast(group.FindComponent(SCR_CallsignGroupComponent));
			int c, p, s;
			if (component && component.GetCallsignIndexes(c, p, s))
			{
				m_iCompany = c;
				m_iPlatoon = p;
				m_iSquad = s;
			}
		}
		if (company >= 0)
			m_iCompany = company;
		if (platoon >= 0)
			m_iPlatoon = platoon;
		if (squad >= 0)
			m_iSquad = squad;
	}

	//------------------------------------------------------------------------------------------------
	bool Precedes(GC_GroupCallsignOrder other)
	{
		if (m_iCompany != other.m_iCompany)
			return m_iCompany < other.m_iCompany;
		if (m_iPlatoon != other.m_iPlatoon)
			return m_iPlatoon < other.m_iPlatoon;
		return m_iSquad < other.m_iSquad;
	}
}

//! GC Lobby's derived index of base-game factions, groups, and lobby-only slots.
//! Group membership itself remains owned by SCR_AIGroup and the groups manager.
class GC_LobbyRoster
{
	protected ref array<SCR_AIGroup> m_aGroups = {};
	protected ref array<SCR_AIGroup> m_aGroupsByCallsign;
	protected ref array<Faction> m_aFactions = {};
	protected ref array<ref GC_Slot> m_aSlots = {};
	protected ref array<RplId> m_aPendingGroupIds = {};
	//! Snapshot presentation order, independent of entity streaming readiness.
	protected ref array<RplId> m_aGroupOrder = {};
	protected int m_iNextSlotId = 1;
	protected int m_iJipResolveAttempt;

	bool AddGroup(SCR_AIGroup group, out bool wasEmpty)
	{
		wasEmpty = m_aGroups.IsEmpty();
		if (!group || m_aGroups.Contains(group))
			return false;

		int order = m_aGroupOrder.Find(Replication.FindItemId(group));
		int insertionIndex = m_aGroups.Count();
		if (order >= 0)
		{
			foreach (int index, SCR_AIGroup existingGroup : m_aGroups)
			{
				int existingOrder = m_aGroupOrder.Find(Replication.FindItemId(existingGroup));
				if (existingOrder < 0 || existingOrder > order)
				{
					insertionIndex = index;
					break;
				}
			}
		}
		m_aGroups.InsertAt(group, insertionIndex);
		InvalidateCallsignOrder();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Retain snapshot order even after a reference has resolved.
	void QueueJipGroup(RplId groupId)
	{
		if (!m_aGroupOrder.Contains(groupId))
			m_aGroupOrder.Insert(groupId);
		if (!m_aPendingGroupIds.Contains(groupId))
			m_aPendingGroupIds.Insert(groupId);
	}

	bool RemoveGroup(SCR_AIGroup group)
	{
		int index = m_aGroups.Find(group);
		if (index < 0)
			return false;

		m_aGroups.RemoveOrdered(index);
		InvalidateCallsignOrder();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! A removed slot must not leave a deferred, now-empty dynamic group behind.
	void CancelPendingGroupWithoutSlots(RplId groupId)
	{
		foreach (GC_Slot slot : m_aSlots)
		{
			if (slot && slot.GetGroupRplId() == groupId)
				return;
		}
		m_aPendingGroupIds.RemoveItem(groupId);
	}

	bool ContainsGroup(SCR_AIGroup group) { return m_aGroups.Contains(group); }
	bool HasGroups() { return !m_aGroups.IsEmpty(); }
	array<SCR_AIGroup> GetGroups() { return m_aGroups; }

	bool AddFaction(Faction faction)
	{
		if (!faction || m_aFactions.Contains(faction))
			return false;

		m_aFactions.Insert(faction);
		return true;
	}

	bool RemoveFaction(Faction faction)
	{
		int index = m_aFactions.Find(faction);
		if (index < 0)
			return false;

		m_aFactions.RemoveOrdered(index);
		return true;
	}

	bool ContainsFaction(Faction faction) { return m_aFactions.Contains(faction); }
	//------------------------------------------------------------------------------------------------
	//! Present factions in their first group's order, followed by any explicitly
	//! registered factions without groups. Membership still comes from the engine.
	array<Faction> GetFactions()
	{
		array<Faction> orderedFactions = {};
		foreach (SCR_AIGroup group : m_aGroups)
		{
			if (!group)
				continue;
			Faction faction = group.GetFaction();
			if (faction && m_aFactions.Contains(faction) && !orderedFactions.Contains(faction))
				orderedFactions.Insert(faction);
		}
		foreach (Faction faction : m_aFactions)
		{
			if (faction && !orderedFactions.Contains(faction))
				orderedFactions.Insert(faction);
		}
		return orderedFactions;
	}

	Faction GetFaction(FactionKey factionKey)
	{
		foreach (Faction faction : m_aFactions)
		{
			if (faction && faction.GetFactionKey() == factionKey)
				return faction;
		}

		return null;
	}

	int AllocateSlotId() { return m_iNextSlotId++; }
	void AddSlot(GC_Slot slot) { if (slot && !m_aSlots.Contains(slot)) m_aSlots.Insert(slot); }
	bool RemoveSlot(GC_Slot slot)
	{
		int index = m_aSlots.Find(slot);
		if (index < 0)
			return false;

		m_aSlots.RemoveOrdered(index);
		return true;
	}
	bool ContainsSlot(GC_Slot slot) { return m_aSlots.Contains(slot); }
	array<ref GC_Slot> GetSlots() { return m_aSlots; }

	GC_Slot GetSlot(int id)
	{
		foreach (GC_Slot slot : m_aSlots)
		{
			if (slot && slot.GetID() == id)
				return slot;
		}

		return null;
	}

	GC_Slot GetSlotByPlayerId(int playerId)
	{
		if (playerId < 0)
			return null;

		foreach (GC_Slot slot : m_aSlots)
		{
			if (slot && slot.GetPlayerId() == playerId)
				return slot;
		}

		return null;
	}

	GC_Slot GetSlotByUUID(UUID identity)
	{
		if (identity.IsEmpty())
			return null;

		foreach (GC_Slot slot : m_aSlots)
		{
			if (slot && slot.GetUUID() == identity)
				return slot;
		}

		return null;
	}

	GC_Slot GetSlotByEntity(IEntity entity)
	{
		if (!entity)
			return null;

		foreach (GC_Slot slot : m_aSlots)
		{
			if (slot && slot.GetEntity() == entity)
				return slot;
		}

		return null;
	}

	//------------------------------------------------------------------------------------------------
	void InvalidateCallsignOrder()
	{
		m_aGroupsByCallsign = null;
	}

	//------------------------------------------------------------------------------------------------
	//! Stable ties use the registration/JIP snapshot order. Keep group and slot IDs untouched.
	array<SCR_AIGroup> GetGroupsByCallsign()
	{
		if (m_aGroupsByCallsign)
			return m_aGroupsByCallsign;

		m_aGroupsByCallsign = {};
		array<ref GC_GroupCallsignOrder> keys = {};
		foreach (SCR_AIGroup group : m_aGroups)
		{
			if (!group)
				continue;
			GC_GroupCallsignOrder key = new GC_GroupCallsignOrder(group);
			int index = keys.Count();
			while (index > 0 && key.Precedes(keys[index - 1]))
				index--;
			keys.InsertAt(key, index);
			m_aGroupsByCallsign.InsertAt(group, index);
		}
		return m_aGroupsByCallsign;
	}

	//------------------------------------------------------------------------------------------------
	array<SCR_AIGroup> GetGroupsForFaction(FactionKey factionKey)
	{
		array<SCR_AIGroup> groups = {};
		foreach (SCR_AIGroup group : GetGroupsByCallsign())
		{
			if (group && group.GetFaction() && group.GetFaction().GetFactionKey() == factionKey)
				groups.Insert(group);
		}

		return groups;
	}

	array<ref GC_Slot> GetSlotsForGroup(SCR_AIGroup group)
	{
		array<ref GC_Slot> slots = {};
		if (!group)
			return slots;

		foreach (GC_Slot slot : m_aSlots)
		{
			if (slot && slot.GetGroup() == group)
				InsertSlotByIndex(slots, slot);
		}

		return slots;
	}

	//------------------------------------------------------------------------------------------------
	//! Registration and network arrival order need not match row order.
	static void InsertSlotByIndex(array<ref GC_Slot> slots, GC_Slot slot)
	{
		int index = slots.Count();
		while (index > 0 && slots[index - 1].GetGroupSlotIndex() > slot.GetGroupSlotIndex())
			index--;
		slots.InsertAt(slot, index);
	}

	//------------------------------------------------------------------------------------------------
	//! Same group order and stable slot-index order as the slotting roster.
	GC_Slot GetFactionCommanderSlot(FactionKey key)
	{
		foreach (SCR_AIGroup group : GetGroupsByCallsign())
		{
			if (!group || !group.GetFaction() || group.GetFaction().GetFactionKey() != key)
				continue;
			GC_Slot first;
			foreach (GC_Slot slot : m_aSlots)
			{
				if (slot && slot.GetGroup() == group && (!first || slot.GetGroupSlotIndex() < first.GetGroupSlotIndex()))
					first = slot;
			}
			if (first)
				return first;
		}
		return null;
	}

	SCR_AIGroup GetGroupByRplId(RplId groupRplId)
	{
		if (groupRplId == RplId.Invalid())
			return null;

		foreach (SCR_AIGroup group : m_aGroups)
		{
			if (group && Replication.FindItemId(group) == groupRplId)
				return group;
		}

		return null;
	}

	SCR_AIGroup GetPlayerGroup(int playerId)
	{
		foreach (SCR_AIGroup group : m_aGroups)
		{
			if (group && group.GetPlayerIDs().Contains(playerId))
				return group;
		}

		SCR_GroupsManagerComponent groupsManager = SCR_GroupsManagerComponent.GetInstance();
		if (groupsManager)
			return groupsManager.GetPlayerGroup(playerId);

		return null;
	}

	Faction GetPlayerFaction(int playerId)
	{
		SCR_AIGroup group = GetPlayerGroup(playerId);
		if (group && group.GetFaction())
			return group.GetFaction();

		GC_Slot slot = GetSlotByPlayerId(playerId);
		if (slot && slot.GetGroup())
			return slot.GetGroup().GetFaction();

		return null;
	}

	int GetGroupPlayerCount(SCR_AIGroup group)
	{
		array<int> playerIds = {};
		foreach (GC_Slot slot : GetSlotsForGroup(group))
		{
			if (slot && slot.GetPlayerId() > 0 && !playerIds.Contains(slot.GetPlayerId()))
				playerIds.Insert(slot.GetPlayerId());
		}
		return playerIds.Count();
	}

	int GetFactionPlayerCount(FactionKey factionKey)
	{
		array<int> playerIds = {};
		foreach (SCR_AIGroup group : GetGroupsForFaction(factionKey))
		{
			foreach (GC_Slot slot : GetSlotsForGroup(group))
			{
				if (slot && slot.GetPlayerId() > 0 && !playerIds.Contains(slot.GetPlayerId()))
					playerIds.Insert(slot.GetPlayerId());
			}
		}
		return playerIds.Count();
	}

	//------------------------------------------------------------------------------------------------
	//! Capacity includes claims and other restrictions; only admin locks can be excluded.
	int GetGroupSlotCount(SCR_AIGroup group, bool includeLocked = true)
	{
		int count;
		foreach (GC_Slot slot : GetSlotsForGroup(group))
		{
			if (slot && (includeLocked || !slot.IsAdminLocked()))
				count++;
		}
		return count;
	}

	//------------------------------------------------------------------------------------------------
	int GetFactionSlotCount(FactionKey factionKey, bool includeLocked = true)
	{
		int count;
		foreach (SCR_AIGroup group : GetGroupsForFaction(factionKey))
			count += GetGroupSlotCount(group, includeLocked);
		return count;
	}

	array<RplId> GetPendingGroupIds() { return m_aPendingGroupIds; }
	void ResetJipAttempts() { m_iJipResolveAttempt = 0; }
	int IncrementJipAttempt() { return ++m_iJipResolveAttempt; }
	int GetJipAttempt() { return m_iJipResolveAttempt; }

	void Clear()
	{
		m_aGroups.Clear();
		InvalidateCallsignOrder();
		m_aFactions.Clear();
		m_aSlots.Clear();
		m_aPendingGroupIds.Clear();
		m_aGroupOrder.Clear();
		m_iJipResolveAttempt = 0;
	}
}
