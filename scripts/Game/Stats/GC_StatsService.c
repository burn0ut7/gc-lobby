//! One friendly recipient in this assignment, regardless of item or repeat visits.
class GC_StatsPatient
{
	string m_sIdentity;
	int m_iTreatments;
	int m_iUnconscious;
}

//! Sparse additive statistics for one assignment. The current website preserves
//! assignments verbatim, independently of replay. Never sum snapshot revisions.
class GC_StatsService
{
	float m_fAliveSeconds;
	float m_fUnconsciousSeconds;
	int m_iIncapacitations;
	int m_iRecoveries;
	string m_sEndState;

	int m_iMatchShots;
	int m_iMatchDeaths;
	int m_iEnemyPlayerKills;
	int m_iFriendlyPlayerKills;
	int m_iEnemyAIKills;
	int m_iFriendlyAIKills;
	int m_iDeathsToEnemyPlayers;
	int m_iDeathsToFriendlyPlayers;
	int m_iDeathsToEnemyAI;
	int m_iDeathsToFriendlyAI;
	int m_iFragThrows;
	int m_iSmokeThrows;
	int m_iOtherThrows;
	int m_iLauncherShots;
	int m_iRocketShots;
	int m_iMinesPlaced;
	int m_iChargesPlaced;

	int m_iSelfBandages;
	int m_iSelfTourniquets;
	int m_iSelfSaline;
	int m_iSelfMorphine;
	int m_iFriendlyBandages;
	int m_iFriendlyTourniquets;
	int m_iFriendlySaline;
	int m_iFriendlyMorphine;
	int m_iUnconsciousTreatments;
	protected ref array<ref GC_StatsPatient> m_aPatients;
	protected bool m_bPatientsIncomplete;
	protected static const int MAX_PATIENTS = 64;

	float m_fDriverSeconds;
	float m_fPilotSeconds;
	float m_fGunnerSeconds;
	float m_fPassengerSeconds;
	float m_fPassengerMetres;
	float m_fTransportedPlayerMetres;
	int m_iVehiclesRepaired;
	int m_iVehiclesRefueled;
	int m_iCasualtiesLoaded;
	bool m_bSupportIncomplete;

	//------------------------------------------------------------------------------------------------
	void RecordShot(BaseWeaponComponent weapon)
	{
		m_iMatchShots++;
		if (!weapon)
			return;
		EWeaponType type = weapon.GetWeaponType();
		if (type == EWeaponType.WT_GRENADELAUNCHER)
			m_iLauncherShots++;
		else if (type == EWeaponType.WT_ROCKETLAUNCHER)
			m_iRocketShots++;
		else
		{
			// A rifle can fire from an attached launcher without changing weapon type.
			BaseMuzzleComponent muzzle = weapon.GetCurrentMuzzle();
			if (muzzle && muzzle.GetMuzzleType() == EMuzzleType.MT_UGLMuzzle)
				m_iLauncherShots++;
		}
	}

	//------------------------------------------------------------------------------------------------
	void RecordThrow(EWeaponType type)
	{
		if (type == EWeaponType.WT_FRAGGRENADE)
			m_iFragThrows++;
		else if (type == EWeaponType.WT_SMOKEGRENADE)
			m_iSmokeThrows++;
		else
			m_iOtherThrows++;
	}

	//------------------------------------------------------------------------------------------------
	void RecordTreatment(SCR_EConsumableType type, bool self, bool unconscious, string patientId = "")
	{
		switch (type)
		{
			case SCR_EConsumableType.BANDAGE:
				if (self)
					m_iSelfBandages++;
				else
					m_iFriendlyBandages++;
				break;
			case SCR_EConsumableType.TOURNIQUET:
				if (self)
					m_iSelfTourniquets++;
				else
					m_iFriendlyTourniquets++;
				break;
			case SCR_EConsumableType.SALINE:
				if (self)
					m_iSelfSaline++;
				else
					m_iFriendlySaline++;
				break;
			case SCR_EConsumableType.MORPHINE:
				if (self)
					m_iSelfMorphine++;
				else
					m_iFriendlyMorphine++;
				break;
			default:
				return;
		}
		if (self)
			return;
		if (unconscious)
			m_iUnconsciousTreatments++;
		RecordPatient(patientId, unconscious);
	}

	//------------------------------------------------------------------------------------------------
	protected void RecordPatient(string identity, bool unconscious)
	{
		if (identity.IsEmpty())
		{
			m_bPatientsIncomplete = true;
			return;
		}
		if (!m_aPatients)
			m_aPatients = {};
		GC_StatsPatient patient;
		foreach (GC_StatsPatient existing : m_aPatients)
		{
			if (existing.m_sIdentity == identity)
			{
				patient = existing;
				break;
			}
		}
		if (!patient)
		{
			if (m_aPatients.Count() >= MAX_PATIENTS)
			{
				m_bPatientsIncomplete = true;
				return;
			}
			patient = new GC_StatsPatient();
			patient.m_sIdentity = identity;
			m_aPatients.Insert(patient);
		}
		patient.m_iTreatments++;
		if (unconscious)
			patient.m_iUnconscious++;
	}

	//------------------------------------------------------------------------------------------------
	void RecordDeath(bool byPlayer, bool byAI, bool friendly, int relation)
	{
		m_iMatchDeaths++;
		if (byPlayer)
		{
			if (friendly)
				m_iDeathsToFriendlyPlayers++;
			else if (relation & SCR_ECharacterDeathStatusRelations.KILLED_BY_ENEMY_PLAYER)
				m_iDeathsToEnemyPlayers++;
		}
		else if (byAI)
		{
			if (friendly || (relation & SCR_ECharacterDeathStatusRelations.KILLED_BY_FRIENDLY_AI))
				m_iDeathsToFriendlyAI++;
			else if (relation & SCR_ECharacterDeathStatusRelations.KILLED_BY_ENEMY_AI)
				m_iDeathsToEnemyAI++;
		}
	}

	//------------------------------------------------------------------------------------------------
	void RecordKill(bool aiVictim, bool friendly, int relation)
	{
		if (friendly)
		{
			if (aiVictim)
				m_iFriendlyAIKills++;
			else
				m_iFriendlyPlayerKills++;
			return;
		}
		if (!(relation & SCR_ECharacterDeathStatusRelations.KILLED_BY_ENEMY_PLAYER))
			return;
		if (aiVictim)
			m_iEnemyAIKills++;
		else
			m_iEnemyPlayerKills++;
	}

	//------------------------------------------------------------------------------------------------
	void Write(SaveContext context)
	{
		context.StartObject("service");
		context.WriteValue("version", 2);
		if (m_fAliveSeconds > 0)
			context.WriteValue("aliveSeconds", m_fAliveSeconds);
		if (m_fUnconsciousSeconds > 0)
			context.WriteValue("unconsciousSeconds", m_fUnconsciousSeconds);
		if (m_iIncapacitations > 0)
			context.WriteValue("incapacitations", m_iIncapacitations);
		if (m_iRecoveries > 0)
			context.WriteValue("recoveries", m_iRecoveries);
		if (!m_sEndState.IsEmpty())
			context.WriteValue("endState", m_sEndState);
		if (m_iMatchShots > 0)
			context.WriteValue("matchShots", m_iMatchShots);
		if (m_iMatchDeaths > 0)
			context.WriteValue("matchDeaths", m_iMatchDeaths);
		if (m_iEnemyPlayerKills > 0)
			context.WriteValue("enemyPlayerKills", m_iEnemyPlayerKills);
		if (m_iFriendlyPlayerKills > 0)
			context.WriteValue("friendlyPlayerKills", m_iFriendlyPlayerKills);
		if (m_iEnemyAIKills > 0)
			context.WriteValue("enemyAIKills", m_iEnemyAIKills);
		if (m_iFriendlyAIKills > 0)
			context.WriteValue("friendlyAIKills", m_iFriendlyAIKills);
		if (m_iDeathsToEnemyPlayers > 0)
			context.WriteValue("deathsToEnemyPlayers", m_iDeathsToEnemyPlayers);
		if (m_iDeathsToFriendlyPlayers > 0)
			context.WriteValue("deathsToFriendlyPlayers", m_iDeathsToFriendlyPlayers);
		if (m_iDeathsToEnemyAI > 0)
			context.WriteValue("deathsToEnemyAI", m_iDeathsToEnemyAI);
		if (m_iDeathsToFriendlyAI > 0)
			context.WriteValue("deathsToFriendlyAI", m_iDeathsToFriendlyAI);
		if (m_iFragThrows > 0)
			context.WriteValue("fragThrows", m_iFragThrows);
		if (m_iSmokeThrows > 0)
			context.WriteValue("smokeThrows", m_iSmokeThrows);
		if (m_iOtherThrows > 0)
			context.WriteValue("otherThrows", m_iOtherThrows);
		if (m_iLauncherShots > 0)
			context.WriteValue("grenadeLauncherShots", m_iLauncherShots);
		if (m_iRocketShots > 0)
			context.WriteValue("rocketLauncherShots", m_iRocketShots);
		if (m_iMinesPlaced > 0)
			context.WriteValue("minesPlaced", m_iMinesPlaced);
		if (m_iChargesPlaced > 0)
			context.WriteValue("chargesPlaced", m_iChargesPlaced);
		if (m_iSelfBandages > 0)
			context.WriteValue("selfBandages", m_iSelfBandages);
		if (m_iSelfTourniquets > 0)
			context.WriteValue("selfTourniquets", m_iSelfTourniquets);
		if (m_iSelfSaline > 0)
			context.WriteValue("selfSaline", m_iSelfSaline);
		if (m_iSelfMorphine > 0)
			context.WriteValue("selfMorphine", m_iSelfMorphine);
		if (m_iFriendlyBandages > 0)
			context.WriteValue("friendlyBandages", m_iFriendlyBandages);
		if (m_iFriendlyTourniquets > 0)
			context.WriteValue("friendlyTourniquets", m_iFriendlyTourniquets);
		if (m_iFriendlySaline > 0)
			context.WriteValue("friendlySaline", m_iFriendlySaline);
		if (m_iFriendlyMorphine > 0)
			context.WriteValue("friendlyMorphine", m_iFriendlyMorphine);
		if (m_iUnconsciousTreatments > 0)
			context.WriteValue("unconsciousTreatments", m_iUnconsciousTreatments);
		if (m_bPatientsIncomplete)
			context.WriteValue("patientsIncomplete", true);
		if (m_aPatients)
		{
			int patientCount = m_aPatients.Count();
			context.StartArray("patients", patientCount);
			foreach (GC_StatsPatient patient : m_aPatients)
			{
				context.StartObject();
				context.WriteValue("identity", patient.m_sIdentity);
				context.WriteValue("treatments", patient.m_iTreatments);
				if (patient.m_iUnconscious > 0)
					context.WriteValue("unconsciousTreatments", patient.m_iUnconscious);
				context.EndObject();
			}
			context.EndArray();
		}
		if (m_fDriverSeconds > 0)
			context.WriteValue("driverSeconds", m_fDriverSeconds);
		if (m_fPilotSeconds > 0)
			context.WriteValue("pilotSeconds", m_fPilotSeconds);
		if (m_fGunnerSeconds > 0)
			context.WriteValue("gunnerSeconds", m_fGunnerSeconds);
		if (m_fPassengerSeconds > 0)
			context.WriteValue("passengerSeconds", m_fPassengerSeconds);
		if (m_fPassengerMetres > 0)
			context.WriteValue("passengerMetres", m_fPassengerMetres);
		if (m_fTransportedPlayerMetres > 0)
			context.WriteValue("transportedPlayerMetres", m_fTransportedPlayerMetres);
		if (m_iVehiclesRepaired > 0)
			context.WriteValue("vehiclesRepaired", m_iVehiclesRepaired);
		if (m_iVehiclesRefueled > 0)
			context.WriteValue("vehiclesRefueled", m_iVehiclesRefueled);
		if (m_iCasualtiesLoaded > 0)
			context.WriteValue("casualtiesLoaded", m_iCasualtiesLoaded);
		if (m_bSupportIncomplete)
			context.WriteValue("supportIncomplete", true);
		context.EndObject();
	}
}
