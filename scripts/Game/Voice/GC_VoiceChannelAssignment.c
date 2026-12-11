enum GC_VoiceChannelType
{
	GLOBAL = 0,
	FACTION = 1,
	GROUP = 2,
	PERSONAL = 3
}

enum GC_EBriefingVoiceChannel
{
	GROUP = 0,
	FACTION_HQ = 1
}

enum GC_EVoiceAssignmentFlags
{
	DEAFENED = 1,
	MUTED = 2,
	PRIORITY = 4
}

//! One server-authoritative active voice channel for one connected player.
class GC_VoiceChannelAssignment
{
	protected int m_iPlayerId = -1;
	//! Server-resolved base-game identity reference used by client presentation.
	protected UUID m_PlayerIdentity;
	protected GC_VoiceChannelType m_eChannelType = GC_VoiceChannelType.GLOBAL;
	protected string m_sFactionKey;
	protected RplId m_GroupRplId = RplId.Invalid();
	protected UUID m_PersonalOwnerIdentity;
	//! Authority-only provenance; clients render the replicated destination itself.
	protected bool m_bAdminAssigned;
	protected bool m_bDeafened;
	protected bool m_bAdminMuted;
	protected bool m_bPrioritySpeaker;


	//------------------------------------------------------------------------------------------------
	bool IsAdminAssigned()
	{
		return m_bAdminAssigned;
	}

	//------------------------------------------------------------------------------------------------
	void SetAdminAssigned(bool value)
	{
		m_bAdminAssigned = value;
	}

	//------------------------------------------------------------------------------------------------
	bool IsAdminMuted()
	{
		return m_bAdminMuted;
	}

	//------------------------------------------------------------------------------------------------
	void SetAdminMuted(bool value)
	{
		m_bAdminMuted = value;
	}

	//------------------------------------------------------------------------------------------------
	bool IsPrioritySpeaker()
	{
		return m_bPrioritySpeaker;
	}

	//------------------------------------------------------------------------------------------------
	void SetPrioritySpeaker(bool value)
	{
		m_bPrioritySpeaker = value;
	}

	//------------------------------------------------------------------------------------------------
	string GetRoomKey()
	{
		switch (m_eChannelType)
		{
			case GC_VoiceChannelType.FACTION:
				return "faction:" + m_sFactionKey;
			case GC_VoiceChannelType.GROUP:
				return string.Format("group:%1", m_GroupRplId);
			case GC_VoiceChannelType.PERSONAL:
				return "personal:" + m_PersonalOwnerIdentity;
		}
		return "global";
	}

	int GetPlayerId()
	{
		return m_iPlayerId;
	}

	UUID GetPlayerIdentity()
	{
		return m_PlayerIdentity;
	}

	GC_VoiceChannelType GetChannelType()
	{
		return m_eChannelType;
	}

	string GetFactionKey()
	{
		return m_sFactionKey;
	}

	RplId GetGroupRplId()
	{
		return m_GroupRplId;
	}

	UUID GetPersonalOwnerIdentity()
	{
		return m_PersonalOwnerIdentity;
	}

	bool IsDeafened()
	{
		return m_bDeafened;
	}

	void SetDeafened(bool deafened)
	{
		m_bDeafened = deafened;
	}

	void SetPlayerIdentity(UUID playerIdentity)
	{
		m_PlayerIdentity = playerIdentity;
	}

	void Set(int playerId, GC_VoiceChannelType channelType, string factionKey = "", RplId groupRplId = RplId.Invalid(), UUID personalOwnerIdentity = "")
	{
		m_iPlayerId = playerId;
		m_eChannelType = channelType;
		m_sFactionKey = factionKey;
		m_GroupRplId = groupRplId;
		m_PersonalOwnerIdentity = personalOwnerIdentity;
	}

	int GetVoiceFlags()
	{
		int flags;
		if (m_bDeafened)
			flags |= GC_EVoiceAssignmentFlags.DEAFENED;
		if (m_bAdminMuted)
			flags |= GC_EVoiceAssignmentFlags.MUTED;
		if (m_bPrioritySpeaker)
			flags |= GC_EVoiceAssignmentFlags.PRIORITY;
		return flags;
	}

	void SetVoiceFlags(int flags)
	{
		m_bDeafened = (flags & GC_EVoiceAssignmentFlags.DEAFENED) != 0;
		m_bAdminMuted = (flags & GC_EVoiceAssignmentFlags.MUTED) != 0;
		m_bPrioritySpeaker = (flags & GC_EVoiceAssignmentFlags.PRIORITY) != 0;
	}

	bool RplSave(ScriptBitWriter writer)
	{
		writer.WriteInt(m_iPlayerId);
		string playerIdentity = m_PlayerIdentity;
		writer.WriteString(playerIdentity);
		writer.WriteIntRange(m_eChannelType, GC_VoiceChannelType.GLOBAL, GC_VoiceChannelType.PERSONAL);
		writer.WriteString(m_sFactionKey);
		writer.WriteRplId(m_GroupRplId);
		string personalOwnerIdentity = m_PersonalOwnerIdentity;
		writer.WriteString(personalOwnerIdentity);
		writer.WriteBool(m_bDeafened);
		writer.WriteBool(m_bAdminMuted);
		writer.WriteBool(m_bPrioritySpeaker);

		return true;
	}

	bool RplLoad(ScriptBitReader reader)
	{
		if (!reader.ReadInt(m_iPlayerId))
			return false;
		string playerIdentity;
		if (!reader.ReadString(playerIdentity))
			return false;
		m_PlayerIdentity = playerIdentity;
		if (!reader.ReadIntRange(m_eChannelType, GC_VoiceChannelType.GLOBAL, GC_VoiceChannelType.PERSONAL))
			return false;
		if (!reader.ReadString(m_sFactionKey))
			return false;
		if (!reader.ReadRplId(m_GroupRplId))
			return false;
		string personalOwnerIdentity;
		if (!reader.ReadString(personalOwnerIdentity))
			return false;
		m_PersonalOwnerIdentity = personalOwnerIdentity;
		if (!reader.ReadBool(m_bDeafened))
			return false;
		if (!reader.ReadBool(m_bAdminMuted))
			return false;
		if (!reader.ReadBool(m_bPrioritySpeaker))
			return false;


		return true;
	}
}
