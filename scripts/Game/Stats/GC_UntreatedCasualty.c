//! Server-only evidence captured at incapacitation and resolved once at death.
class GC_UntreatedCasualty
{
	protected static const float NEAR_METRES_SQ = 8 * 8;
	protected static const float AWAY_METRES_SQ = 12 * 12;
	protected static const float MIN_DOWN_MS = 15000;

	int m_iDownFrame;
	protected float m_fDownTime;
	protected SCR_ChimeraCharacter m_Patient;
	protected int m_iId;
	protected vector m_vOrigin;
	protected ref map<int, SCR_ChimeraCharacter> m_mHelpers = new map<int, SCR_ChimeraCharacter>();

	//------------------------------------------------------------------------------------------------
	protected static bool Available(SCR_ChimeraCharacter helper, SCR_ChimeraCharacter patient)
	{
		if (helper.GetFactionKey() != patient.GetFactionKey() || helper.IsInVehicle()
			|| helper.FindComponent(GC_LobbySpectatorBodyComponent))
			return false;
		CharacterControllerComponent controller = helper.GetCharacterController();
		SCR_CharacterDamageManagerComponent health = SCR_CharacterDamageManagerComponent.Cast(helper.GetDamageManager());
		return controller && controller.GetLifeState() == ECharacterLifeState.ALIVE && health && !health.IsBleeding();
	}

	//------------------------------------------------------------------------------------------------
	//! Only inspect this squad. Keep the body as well as the ID so a respawn cannot inherit blame.
	bool Capture(SCR_ChimeraCharacter patient, int id)
	{
		GC_LobbyManager lobby = GC_LobbyManager.GetManager();
		if (!lobby || patient.IsInVehicle())
			return false;
		SCR_AIGroup group = lobby.GetPlayerGroup(id);
		if (!group || !group.GetPlayerIDs().Contains(id))
			return false;

		m_Patient = patient;
		m_iId = id;
		m_vOrigin = patient.GetOrigin();
		m_iDownFrame = GetGame().GetWorld().GetFrameNumber();
		m_fDownTime = GetGame().GetWorld().GetWorldTime();
		PlayerManager players = GetGame().GetPlayerManager();
		foreach (int member : group.GetPlayerIDs())
		{
			if (member == id)
				continue;
			SCR_ChimeraCharacter helper = SCR_ChimeraCharacter.Cast(players.GetPlayerControlledEntity(member));
			if (!helper || helper == patient || vector.DistanceSq(helper.GetOrigin(), m_vOrigin) > NEAR_METRES_SQ || !Available(helper, patient))
				continue;
			SCR_InventoryStorageManagerComponent inventory = SCR_InventoryStorageManagerComponent.Cast(helper.FindComponent(SCR_InventoryStorageManagerComponent));
			if (inventory && inventory.GetBandageItem())
				m_mHelpers.Set(member, helper);
		}
		return !m_mHelpers.IsEmpty();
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
	//! Check before ForceDeath clears the casualty's medical state.
	bool CanRespawnUntreated()
	{
		if (!m_Patient || !m_Patient.GetCharacterController()
			|| m_Patient.GetCharacterController().GetLifeState() != ECharacterLifeState.INCAPACITATED)
			return false;
		SCR_CharacterDamageManagerComponent health = SCR_CharacterDamageManagerComponent.Cast(m_Patient.GetDamageManager());
		return health && health.IsBleeding() && !MovedOrTreated(health);
	}

	//------------------------------------------------------------------------------------------------
	void Resolve(GC_IncidentReportComponent report, GC_SessionEvent death, GC_MissionStatsComponent stats)
	{
		GC_LobbyManager lobby = GC_LobbyManager.GetManager();
		bool respawn = death.m_sDeathCause == "respawn";
		if (!lobby || !m_Patient || (!respawn && death.m_sDeathCause != "bleeding") || death.m_sTargetKind != "player")
			return;
		// One elapsed-time comparison, not a timer or a claim of continuous proximity.
		if (GetGame().GetWorld().GetWorldTime() - m_fDownTime < MIN_DOWN_MS)
			return;
		GC_StatsPlayer patient = stats.GetRecordedPlayer(m_iId);
		if (!patient || patient.m_sIdentity != death.m_sTarget)
			return;
		SCR_CharacterDamageManagerComponent health = SCR_CharacterDamageManagerComponent.Cast(m_Patient.GetDamageManager());
		if (MovedOrTreated(health))
			return;
		if (!respawn && (!health.GetBloodHitZone() || health.GetBloodHitZone().GetDamageState() != ECharacterBloodState.DESTROYED))
			return;
		PlayerManager players = GetGame().GetPlayerManager();
		SCR_AIGroup group = lobby.GetPlayerGroup(m_iId);
		if (!group || !group.GetPlayerIDs().Contains(m_iId))
			return;
		foreach (int id, SCR_ChimeraCharacter helper : m_mHelpers)
		{
			if (!helper || players.GetPlayerControlledEntity(id) != helper || !group.GetPlayerIDs().Contains(id)
				|| vector.DistanceSq(helper.GetOrigin(), m_Patient.GetOrigin()) <= AWAY_METRES_SQ || !Available(helper, m_Patient))
				continue;
			GC_StatsPlayer player = stats.GetRecordedPlayer(id);
			if (player && player.m_sIdentity != death.m_sActor && player.m_sIdentity != death.m_sTarget)
				report.LeftUntreated(player, helper.GetFactionKey(), death);
		}
	}
}
