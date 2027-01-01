//! One aggregate per known weapon prefab within this assignment.
class GC_StatsWeaponKills
{
	int m_iPlayers;
	int m_iAI;
}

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
	int m_iKillAssists;
	int m_iAIKillAssists;
	int m_iHeadshotKills;
	int m_iExplosiveKills;
	int m_iMeleeKills;
	int m_iCloseQuartersKills;
	int m_iLongRangeKills;
	int m_iVehicleKills;
	int m_iVehicleAssists;
	int m_iFriendlyVehiclesDestroyed;
	int m_iEnemyIncapacitations;
	int m_iEnemyAIIncapacitations;
	int m_iLongestKillStreak;
	bool m_bFirstKill;
	bool m_bFirstPlayerKill;
	float m_fLongestPlayerKillMetres;
	float m_fLongestAIKillMetres;
	float m_fLongestPlayerShotMetres;
	float m_fLongestAIShotMetres;
	string m_sLongestPlayerShotWeapon;
	string m_sLongestAIShotWeapon;
	float m_fDamageDealt;
	float m_fDamageReceived;
	float m_fFriendlyDamageDealt;
	float m_fFriendlyDamageReceived;
	float m_fSprintMetres;
	float m_fAdsSeconds;
	bool m_bWeaponKillsIncomplete;
	protected ref map<string, ref GC_StatsWeaponKills> m_mWeaponKills;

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
	//! A confirmed enemy kill. Unknown sources stay out of the weapon breakdown.
	void RecordEnemyKill(bool ai, notnull GC_SessionEvent hit, bool headshot, float shotMetres)
	{
		if (ai && shotMetres > m_fLongestAIShotMetres)
		{
			m_fLongestAIShotMetres = shotMetres;
			m_sLongestAIShotWeapon = hit.m_sWeapon;
		}
		else if (!ai && shotMetres > m_fLongestPlayerShotMetres)
		{
			m_fLongestPlayerShotMetres = shotMetres;
			m_sLongestPlayerShotWeapon = hit.m_sWeapon;
		}
		if (headshot)
			m_iHeadshotKills++;
		if (hit.m_iDamageType == EDamageType.EXPLOSIVE || hit.m_iDamageType == EDamageType.FRAGMENTATION || hit.m_iDamageType == EDamageType.PROCESSED_FRAGMENTATION)
			m_iExplosiveKills++;
		else if (hit.m_iDamageType == EDamageType.MELEE)
			m_iMeleeKills++;

		float distance = hit.m_fDistance;
		if (distance >= 0)
		{
			if (ai)
				m_fLongestAIKillMetres = Math.Max(m_fLongestAIKillMetres, distance);
			else
				m_fLongestPlayerKillMetres = Math.Max(m_fLongestPlayerKillMetres, distance);
			if (distance < 10)
				m_iCloseQuartersKills++;
			else if (distance > 300)
				m_iLongRangeKills++;
		}
		if (hit.m_sWeapon.IsEmpty())
			return;
		if (!m_mWeaponKills)
			m_mWeaponKills = new map<string, ref GC_StatsWeaponKills>();
		GC_StatsWeaponKills kills = m_mWeaponKills.Get(hit.m_sWeapon);
		if (!kills)
		{
			if (m_mWeaponKills.Count() >= 32)
			{
				m_bWeaponKillsIncomplete = true;
				return;
			}
			kills = new GC_StatsWeaponKills();
			m_mWeaponKills.Set(hit.m_sWeapon, kills);
		}
		if (ai)
			kills.m_iAI++;
		else
			kills.m_iPlayers++;
	}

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
	//! Deduplicate a medic's patients across assignments on the server. Only the count is displayed.
	bool CollectPatients(notnull set<string> patients)
	{
		if (m_aPatients)
		{
			foreach (GC_StatsPatient patient : m_aPatients)
				patients.Insert(patient.m_sIdentity);
		}
		return !m_bPatientsIncomplete;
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
		context.WriteValue("version", 3);
		if (m_iKillAssists > 0)
			context.WriteValue("killAssists", m_iKillAssists);
		if (m_iAIKillAssists > 0)
			context.WriteValue("aiKillAssists", m_iAIKillAssists);
		if (m_iHeadshotKills > 0)
			context.WriteValue("headshotKills", m_iHeadshotKills);
		if (m_iExplosiveKills > 0)
			context.WriteValue("explosiveKills", m_iExplosiveKills);
		if (m_iMeleeKills > 0)
			context.WriteValue("meleeKills", m_iMeleeKills);
		if (m_iCloseQuartersKills > 0)
			context.WriteValue("closeQuartersKills", m_iCloseQuartersKills);
		if (m_iLongRangeKills > 0)
			context.WriteValue("longRangeKills", m_iLongRangeKills);
		if (m_iVehicleKills > 0)
			context.WriteValue("vehicleKills", m_iVehicleKills);
		if (m_iVehicleAssists > 0)
			context.WriteValue("vehicleAssists", m_iVehicleAssists);
		if (m_iFriendlyVehiclesDestroyed > 0)
			context.WriteValue("friendlyVehiclesDestroyed", m_iFriendlyVehiclesDestroyed);
		if (m_iEnemyIncapacitations > 0)
			context.WriteValue("enemyIncapacitations", m_iEnemyIncapacitations);
		if (m_iEnemyAIIncapacitations > 0)
			context.WriteValue("enemyAIIncapacitations", m_iEnemyAIIncapacitations);
		if (m_iLongestKillStreak > 0)
			context.WriteValue("longestKillStreak", m_iLongestKillStreak);
		if (m_bFirstKill)
			context.WriteValue("firstKill", m_bFirstKill);
		if (m_bFirstPlayerKill)
			context.WriteValue("firstPlayerKill", m_bFirstPlayerKill);
		if (m_fLongestPlayerShotMetres > 0)
		{
			context.WriteValue("longestPlayerShotMetres", m_fLongestPlayerShotMetres);
			context.WriteValue("longestPlayerShotWeapon", m_sLongestPlayerShotWeapon);
		}
		if (m_fLongestAIShotMetres > 0)
		{
			context.WriteValue("longestAIShotMetres", m_fLongestAIShotMetres);
			context.WriteValue("longestAIShotWeapon", m_sLongestAIShotWeapon);
		}
		if (m_fLongestPlayerKillMetres > 0)
			context.WriteValue("longestPlayerKillMetres", m_fLongestPlayerKillMetres);
		if (m_fLongestAIKillMetres > 0)
			context.WriteValue("longestAIKillMetres", m_fLongestAIKillMetres);
		if (m_fDamageDealt > 0)
			context.WriteValue("damageDealt", m_fDamageDealt);
		if (m_fDamageReceived > 0)
			context.WriteValue("damageReceived", m_fDamageReceived);
		if (m_fFriendlyDamageDealt > 0)
			context.WriteValue("friendlyDamageDealt", m_fFriendlyDamageDealt);
		if (m_fFriendlyDamageReceived > 0)
			context.WriteValue("friendlyDamageReceived", m_fFriendlyDamageReceived);
		if (m_fSprintMetres > 0)
			context.WriteValue("sprintMetres", m_fSprintMetres);
		if (m_fAdsSeconds > 0)
			context.WriteValue("adsSeconds", m_fAdsSeconds);
		if (m_bWeaponKillsIncomplete)
			context.WriteValue("weaponKillsIncomplete", m_bWeaponKillsIncomplete);
		if (m_mWeaponKills)
		{
			int weapons = m_mWeaponKills.Count();
			context.StartArray("weaponKills", weapons);
			foreach (string prefab, GC_StatsWeaponKills kills : m_mWeaponKills)
			{
				context.StartObject();
				context.WriteValue("weapon", prefab);
				context.WriteValue("players", kills.m_iPlayers);
				context.WriteValue("ai", kills.m_iAI);
				context.EndObject();
			}
			context.EndArray();
		}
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
