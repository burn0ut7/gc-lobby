//! Owns GC Lobby-only voice presentation state. Audio and authoritative group
//! membership remain owned by the base game.
class GC_LobbyVoiceState
{
	static const string ADMIN_BROADCAST = "admin";
	protected ref map<int, string> m_mPriorityRooms = new map<int, string>();
	protected ref map<int, ref GC_VoiceChannelAssignment> m_mAssignments = new map<int, ref GC_VoiceChannelAssignment>();
	protected ref array<UUID> m_aPersonalChannelOwners = {};
	//! Server-only transport allocation; controllers replicate resolved frequencies.
	protected ref map<string, int> m_mFrequencies = new map<string, int>();
	protected int m_iNextFrequency = 2;

	int GetFrequency(string roomKey)
	{
		if (!Replication.IsServer() || roomKey.IsEmpty())
			return GC_LobbyRadio.INACTIVE_FREQUENCY;
		if (!m_mFrequencies.Contains(roomKey))
		{
			if (m_iNextFrequency >= GC_LobbyRadio.ADMIN_FREQUENCY)
				return GC_LobbyRadio.INACTIVE_FREQUENCY;
			m_mFrequencies.Set(roomKey, m_iNextFrequency);
			m_iNextFrequency++;
		}
		return m_mFrequencies.Get(roomKey);
	}

	bool RegisterPersonalChannel(UUID ownerIdentity)
	{
		if (ownerIdentity.IsEmpty() || m_aPersonalChannelOwners.Contains(ownerIdentity))
			return false;

		m_aPersonalChannelOwners.Insert(ownerIdentity);
		if (Replication.IsServer())
			GetFrequency("personal:" + ownerIdentity);
		return true;
	}

	bool HasPersonalChannel(UUID ownerIdentity)
	{
		return !ownerIdentity.IsEmpty() && m_aPersonalChannelOwners.Contains(ownerIdentity);
	}

	GC_VoiceChannelAssignment Get(int playerId)
	{
		return m_mAssignments.Get(playerId);
	}

	UUID GetPlayerIdentity(int playerId)
	{
		GC_VoiceChannelAssignment assignment = Get(playerId);
		if (!assignment)
			return UUID.NULL_UUID;

		return assignment.GetPlayerIdentity();
	}

	int GetPlayerIdByIdentity(UUID identity)
	{
		if (identity.IsEmpty())
			return -1;

		foreach (int id, GC_VoiceChannelAssignment assignment : m_mAssignments)
		{
			if (assignment && assignment.GetPlayerIdentity() == identity)
				return assignment.GetPlayerId();
		}

		return -1;
	}

	bool SetPlayerIdentity(int playerId, UUID identity, out GC_VoiceChannelAssignment changed)
	{
		changed = Get(playerId);
		if (playerId <= 0 || identity.IsEmpty())
			return false;

		if (!changed)
		{
			changed = new GC_VoiceChannelAssignment();
			changed.Set(playerId, GC_VoiceChannelType.GLOBAL);
			m_mAssignments.Set(playerId, changed);
		}
		else if (changed.GetPlayerIdentity() == identity)
		{
			return false;
		}

		changed.SetPlayerIdentity(identity);
		return true;
	}

	bool IsDeafened(int playerId)
	{
		GC_VoiceChannelAssignment assignment = Get(playerId);
		return assignment && assignment.IsDeafened();
	}

	//------------------------------------------------------------------------------------------------
	string GetPriorityRoom(int playerId)
	{
		return m_mPriorityRooms.Get(playerId);
	}

	//------------------------------------------------------------------------------------------------
	//! Every listener evaluates the same two receivers tuned by RefreshPlayerRadio.
	bool ShouldLowerVoice(int playerId, int listenerId, int slot, GC_LobbyRoster roster)
	{
		if (m_mPriorityRooms.IsEmpty() || m_mPriorityRooms.Contains(playerId))
			return false;

		GC_VoiceChannelAssignment sender = Get(playerId);
		GC_VoiceChannelAssignment listener = Get(listenerId);
		if (!sender || !listener || listener.IsDeafened())
			return false;

		Faction faction;
		if (slot == GC_LobbyRadio.FACTION)
		{
			faction = roster.GetPlayerFaction(playerId);
			if (!faction || roster.GetPlayerFaction(listenerId) != faction)
				return false;
		}
		else if (slot != GC_LobbyRadio.CHAT || sender.GetRoomKey() != listener.GetRoomKey())
			return false;

		foreach (int speakerId, string activeRoom : m_mPriorityRooms)
		{
			if (activeRoom == ADMIN_BROADCAST)
				continue;
			GC_VoiceChannelAssignment priority = Get(speakerId);
			if (!priority || priority.IsDeafened())
				continue;

			if (slot == GC_LobbyRadio.FACTION)
			{
				if (roster.GetPlayerFaction(speakerId) == faction)
					return true;
			}
			else if (priority.GetRoomKey() == sender.GetRoomKey())
				return true;
		}
		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! Only the first active G broadcast owns the lobby microphone.
	bool CanTransmit(int playerId, int slot)
	{
		foreach (int speakerId, string room : m_mPriorityRooms)
		{
			if (room == ADMIN_BROADCAST)
				return speakerId == playerId && slot == GC_LobbyRadio.ADMIN;
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	bool ClearPrioritySpeakers()
	{
		int previous = m_mPriorityRooms.Count();
		for (int i = previous - 1; i >= 0; i--)
		{
			if (m_mPriorityRooms.GetElement(i) != ADMIN_BROADCAST)
				m_mPriorityRooms.Remove(m_mPriorityRooms.GetKey(i));
		}
		return previous != m_mPriorityRooms.Count();
	}

	//------------------------------------------------------------------------------------------------
	void SetPriorityRoom(int playerId, string room)
	{
		if (room.IsEmpty())
			m_mPriorityRooms.Remove(playerId);
		else
			m_mPriorityRooms.Set(playerId, room);
	}

	bool SetDeafened(int playerId, bool deafened, out GC_VoiceChannelAssignment changed)
	{
		changed = Get(playerId);
		if (!changed)
		{
			changed = new GC_VoiceChannelAssignment();
			changed.Set(playerId, GC_VoiceChannelType.GLOBAL);
			m_mAssignments.Set(playerId, changed);
		}

		if (changed.IsDeafened() == deafened)
			return false;

		changed.SetDeafened(deafened);
		return true;
	}

	bool SetChannel(int playerId, GC_VoiceChannelType channelType, string factionKey, RplId groupRplId, UUID personalOwnerIdentity, out GC_VoiceChannelAssignment changed)
	{
		changed = Get(playerId);
		if (!changed)
		{
			changed = new GC_VoiceChannelAssignment();
			m_mAssignments.Set(playerId, changed);
		}
		else if (changed.GetChannelType() == channelType && changed.GetFactionKey() == factionKey && changed.GetGroupRplId() == groupRplId && changed.GetPersonalOwnerIdentity() == personalOwnerIdentity)
		{
			return false;
		}

		bool deafened = changed.IsDeafened();
		changed.Set(playerId, channelType, factionKey, groupRplId, personalOwnerIdentity);
		changed.SetDeafened(deafened);
		return true;
	}

	array<int> GetPersonalChannelMembers(UUID ownerIdentity)
	{
		array<int> members = {};
		foreach (int id, GC_VoiceChannelAssignment assignment : m_mAssignments)
		{
			if (assignment && assignment.GetChannelType() == GC_VoiceChannelType.PERSONAL && assignment.GetPersonalOwnerIdentity() == ownerIdentity)
				members.Insert(assignment.GetPlayerId());
		}

		return members;
	}

	bool Remove(int playerId)
	{
		if (!m_mAssignments.Contains(playerId))
			return false;
		m_mPriorityRooms.Remove(playerId);
		m_mAssignments.Remove(playerId);
		return true;
	}

	void ApplyAssignment(int playerId, UUID identity, GC_VoiceChannelType channel, string factionKey, RplId groupId, UUID personalOwner, int flags)
	{
		GC_VoiceChannelAssignment assignment = Get(playerId);
		if (!assignment)
		{
			assignment = new GC_VoiceChannelAssignment();
			m_mAssignments.Set(playerId, assignment);
		}

		assignment.Set(playerId, channel, factionKey, groupId, personalOwner);
		assignment.SetPlayerIdentity(identity);
		assignment.SetVoiceFlags(flags);
	}

	bool Save(ScriptBitWriter writer)
	{
		writer.WriteInt(m_aPersonalChannelOwners.Count());
		foreach (UUID ownerIdentity : m_aPersonalChannelOwners)
		{
			string serializedIdentity = ownerIdentity;
			writer.WriteString(serializedIdentity);
		}

		writer.WriteInt(m_mAssignments.Count());
		foreach (int id, GC_VoiceChannelAssignment assignment : m_mAssignments)
		{
			if (!assignment || !assignment.RplSave(writer))
				return false;
			string room = GetPriorityRoom(id);
			writer.WriteBool(!room.IsEmpty());
			if (!room.IsEmpty())
				writer.WriteString(room);
		}

		return true;
	}

	bool Load(ScriptBitReader reader)
	{
		int personalChannelCount;
		if (!reader.ReadInt(personalChannelCount) || personalChannelCount < 0)
			return false;

		m_aPersonalChannelOwners.Clear();
		for (int personalChannelIndex; personalChannelIndex < personalChannelCount; personalChannelIndex++)
		{
			string ownerIdentity;
			if (!reader.ReadString(ownerIdentity))
				return false;
			m_aPersonalChannelOwners.Insert(ownerIdentity);
		}

		int assignmentCount;
		if (!reader.ReadInt(assignmentCount) || assignmentCount < 0)
			return false;

		m_mAssignments.Clear();
		m_mPriorityRooms.Clear();
		for (int assignmentIndex; assignmentIndex < assignmentCount; assignmentIndex++)
		{
			GC_VoiceChannelAssignment assignment = new GC_VoiceChannelAssignment();
			if (!assignment.RplLoad(reader))
				return false;

			bool active;
			if (!reader.ReadBool(active))
				return false;
			if (active)
			{
				string room;
				if (!reader.ReadString(room))
					return false;
				SetPriorityRoom(assignment.GetPlayerId(), room);
			}
			m_mAssignments.Set(assignment.GetPlayerId(), assignment);
		}

		return true;
	}

	void Clear()
	{
		m_mPriorityRooms.Clear();
		m_mFrequencies.Clear();
		m_iNextFrequency = 2;
		m_mAssignments.Clear();
		m_aPersonalChannelOwners.Clear();
	}
}
