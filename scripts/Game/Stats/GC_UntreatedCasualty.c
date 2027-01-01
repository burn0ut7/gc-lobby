//! One opportunity during a single, continuous period of unconscious bleeding.
class GC_AidOpportunity
{
	static const float NEAR_METRES_SQ = 8 * 8;
	static const float AWAY_METRES_SQ = 12 * 12;
	static const float NEAR_SECONDS = 5;
	static const float AWAY_SECONDS = 10;

	SCR_ChimeraCharacter m_Helper;
	float m_fNearSince;
	float m_fAwaySince = -1;
	bool m_bCouldHelp;

	//------------------------------------------------------------------------------------------------
	bool Available(SCR_ChimeraCharacter patient, SCR_AIGroup group, int id)
	{
		if (!m_Helper || !group || !group.GetPlayerIDs().Contains(id) || m_Helper == patient
			|| GetGame().GetPlayerManager().GetPlayerControlledEntity(id) != m_Helper
			|| m_Helper.GetFactionKey() != patient.GetFactionKey() || m_Helper.IsInVehicle()
			|| m_Helper.FindComponent(GC_LobbySpectatorBodyComponent))
			return false;
		CharacterControllerComponent controller = m_Helper.GetCharacterController();
		SCR_CharacterDamageManagerComponent health = SCR_CharacterDamageManagerComponent.Cast(m_Helper.GetDamageManager());
		return controller && controller.GetLifeState() == ECharacterLifeState.ALIVE && health && !health.IsBleeding();
	}

	//------------------------------------------------------------------------------------------------
	//! Only a helper who could see and bandage the casualty can qualify. Walking past is insufficient.
	bool Observe(SCR_ChimeraCharacter patient, float now)
	{
		float distanceSq = vector.DistanceSq(m_Helper.GetOrigin(), patient.GetOrigin());
		if (distanceSq > AWAY_METRES_SQ)
		{
			if (!m_bCouldHelp)
				return false;
			if (m_fAwaySince < 0)
				m_fAwaySince = now;
			return true;
		}
		if (m_fAwaySince >= 0)
			return false;
		if (m_bCouldHelp)
			return true;
		if (distanceSq > NEAR_METRES_SQ)
			return false;
		TraceParam trace = new TraceParam();
		trace.Start = m_Helper.GetOrigin() + "0 1.2 0";
		trace.End = patient.GetOrigin() + "0 0.35 0";
		trace.Flags = TraceFlags.WORLD | TraceFlags.ENTS;
		trace.LayerMask = TRACE_LAYER_CAMERA;
		if (ChimeraCharacter.TraceMoveWithoutCharacters(GetGame().GetWorld(), trace) < 1)
			return false;
		if (now - m_fNearSince < NEAR_SECONDS)
			return true;
		SCR_InventoryStorageManagerComponent inventory = SCR_InventoryStorageManagerComponent.Cast(m_Helper.FindComponent(SCR_InventoryStorageManagerComponent));
		m_bCouldHelp = inventory && inventory.GetBandageItem();
		return m_bCouldHelp;
	}
}

//! Exists only while a player is down. Recheck native squad membership, body and state every sample.
class GC_UntreatedCasualty
{
	SCR_ChimeraCharacter m_Patient;
	int m_iId;
	int m_iDownFrame;
	vector m_vOrigin;
	protected ref map<int, ref GC_AidOpportunity> m_mOpportunities = new map<int, ref GC_AidOpportunity>();

	//------------------------------------------------------------------------------------------------
	void GC_UntreatedCasualty(SCR_ChimeraCharacter patient, int id)
	{
		m_Patient = patient;
		m_iId = id;
		m_vOrigin = patient.GetOrigin();
		m_iDownFrame = GetGame().GetWorld().GetFrameNumber();
	}

	//------------------------------------------------------------------------------------------------
	protected bool MovedOrTreated(SCR_CharacterDamageManagerComponent health)
	{
		if (!health || m_Patient.IsInVehicle() || vector.DistanceSq(m_vOrigin, m_Patient.GetOrigin()) > 9)
			return true;
		foreach (ECharacterHitZoneGroup limb : SCR_CharacterDamageManagerComponent.LIMB_GROUPS)
		{
			if (health.GetGroupIsBeingHealed(limb) || health.GetGroupTourniquetted(limb) || health.GetGroupSalineBagged(limb))
				return true;
		}
		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! Reuse the server's movement sample. Check squad members only, never the world or the entire roster.
	bool Sample(float now)
	{
		GC_LobbyManager lobby = GC_LobbyManager.GetManager();
		PlayerManager players = GetGame().GetPlayerManager();
		if (!lobby || !m_Patient || players.GetPlayerControlledEntity(m_iId) != m_Patient || !m_Patient.GetCharacterController()
			|| m_Patient.GetCharacterController().GetLifeState() != ECharacterLifeState.INCAPACITATED)
			return false;
		SCR_CharacterDamageManagerComponent health = SCR_CharacterDamageManagerComponent.Cast(m_Patient.GetDamageManager());
		if (MovedOrTreated(health) || !health.IsBleeding())
			return false;
		SCR_AIGroup group = lobby.GetPlayerGroup(m_iId);
		if (!group || !group.GetPlayerIDs().Contains(m_iId))
			return false;
		for (int i = m_mOpportunities.Count() - 1; i >= 0; i--)
		{
			int existing = m_mOpportunities.GetKey(i);
			if (!m_mOpportunities.GetElement(i).Available(m_Patient, group, existing))
				m_mOpportunities.Remove(existing);
		}
		foreach (int id : group.GetPlayerIDs())
		{
			if (id == m_iId)
				continue;
			GC_AidOpportunity helper = m_mOpportunities.Get(id);
			if (!helper)
			{
				SCR_ChimeraCharacter body = SCR_ChimeraCharacter.Cast(players.GetPlayerControlledEntity(id));
				if (!body || vector.DistanceSq(body.GetOrigin(), m_Patient.GetOrigin()) > GC_AidOpportunity.NEAR_METRES_SQ)
					continue;
				helper = new GC_AidOpportunity();
				helper.m_Helper = body;
				helper.m_fNearSince = now;
				if (!helper.Available(m_Patient, group, id))
					continue;
				m_mOpportunities.Set(id, helper);
			}
			if (!helper.Observe(m_Patient, now))
				m_mOpportunities.Remove(id);
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	void Resolve(GC_IncidentReportComponent report, GC_SessionEvent death, GC_MissionStatsComponent stats)
	{
		GC_LobbyManager lobby = GC_LobbyManager.GetManager();
		bool respawn = death.m_sDeathCause == "respawn";
		if (!lobby || !m_Patient || (!respawn && death.m_sDeathCause != "bleeding") || death.m_sTargetKind != "player")
			return;
		GC_StatsPlayer patient = stats.GetRecordedPlayer(m_iId);
		if (!patient || patient.m_sIdentity != death.m_sTarget)
			return;
		SCR_CharacterDamageManagerComponent health = SCR_CharacterDamageManagerComponent.Cast(m_Patient.GetDamageManager());
		if (MovedOrTreated(health))
			return;
		if (!respawn && (!health.GetBloodHitZone() || health.GetBloodHitZone().GetDamageState() != ECharacterBloodState.DESTROYED))
			return;
		float now = stats.GetDuration();
		SCR_AIGroup group = lobby.GetPlayerGroup(m_iId);
		if (!group || !group.GetPlayerIDs().Contains(m_iId))
			return;
		foreach (int id, GC_AidOpportunity helper : m_mOpportunities)
		{
			if (helper.m_fAwaySince < 0 || now - helper.m_fAwaySince < GC_AidOpportunity.AWAY_SECONDS || !helper.Available(m_Patient, group, id)
				|| vector.DistanceSq(helper.m_Helper.GetOrigin(), m_Patient.GetOrigin()) <= GC_AidOpportunity.AWAY_METRES_SQ)
				continue;
			GC_StatsPlayer player = stats.GetRecordedPlayer(id);
			if (player && player.m_sIdentity != death.m_sActor && player.m_sIdentity != death.m_sTarget)
				report.LeftUntreated(player, helper.m_Helper.GetFactionKey(), death);
		}
	}
}
