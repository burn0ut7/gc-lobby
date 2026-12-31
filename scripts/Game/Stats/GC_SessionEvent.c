//! Immutable authority record. Damage callbacks are never coalesced.
class GC_SessionEvent
{
	int m_iSequence;
	float m_fSeconds;
	string m_sType;
	string m_sActor;
	string m_sActorName;
	string m_sTarget;
	string m_sTargetName;
	string m_sActorKind;
	string m_sTargetKind;
	string m_sActorFaction;
	string m_sTargetFaction;
	string m_sActorPrefab;
	string m_sTargetPrefab;
	string m_sActorEntity;
	string m_sTargetEntity;
	ref array<float> m_aActorPosition;
	ref array<float> m_aTargetPosition;
	string m_sWeapon;
	string m_sProjectile;
	string m_sMagazine;
	string m_sDetail;
	string m_sAdminSummary;
	float m_fDamage;
	int m_iDamageType = -1;
	string m_sHitRegion;
	int m_iRelation;
	bool m_bFriendly;
	float m_fDistance = -1;
	int m_iDamageEventSequence;
	string m_sDeathCause;
	string m_sCreditSource;
	// Reference to an immutable damage record, never another death.
	ref GC_SessionEvent m_LastDamage;

	//------------------------------------------------------------------------------------------------
	void GC_SessionEvent(string type = "")
	{
		m_sType = type;
		// Shot origins belong to playback. Avoid two empty arrays per round.
		if (type == "shot" || type == "grenade")
			return;
		m_aActorPosition = {};
		m_aTargetPosition = {};
	}

	//------------------------------------------------------------------------------------------------
	void Write(SaveContext context)
	{
		context.WriteValue("sequence", m_iSequence);
		context.WriteValue("sessionSeconds", m_fSeconds);
		context.WriteValue("type", m_sType);
		context.WriteValue("actor", m_sActor);
		context.WriteValue("actorName", m_sActorName);
		context.WriteValue("target", m_sTarget);
		context.WriteValue("targetName", m_sTargetName);
		// RecordShot never populates the optional impact and death fields.
		// Keep the required session schema 1 fields even when they are empty.
		bool fired = m_sType == "shot" || m_sType == "grenade";
		if (!fired)
		{
			context.WriteValue("actorKind", m_sActorKind);
			context.WriteValue("targetKind", m_sTargetKind);
			context.WriteValue("actorFaction", m_sActorFaction);
			context.WriteValue("targetFaction", m_sTargetFaction);
			context.WriteValue("actorPrefab", m_sActorPrefab);
			context.WriteValue("targetPrefab", m_sTargetPrefab);
			context.WriteValue("actorEntity", m_sActorEntity);
			context.WriteValue("targetEntity", m_sTargetEntity);
			context.WriteValue("actorPosition", m_aActorPosition);
			context.WriteValue("targetPosition", m_aTargetPosition);
		}
		context.WriteValue("weapon", m_sWeapon);
		context.WriteValue("projectile", m_sProjectile);
		context.WriteValue("magazine", m_sMagazine);
		context.WriteValue("detail", m_sDetail);
		if (m_sType == "admin")
		{
			bool adminVisible = !m_sAdminSummary.IsEmpty();
			context.WriteValue("adminVisible", adminVisible);
			if (!m_sAdminSummary.IsEmpty())
				context.WriteValue("adminSummary", m_sAdminSummary);
		}
		context.WriteValue("reportedDamage", m_fDamage);
		context.WriteValue("damageType", m_iDamageType);
		context.WriteValue("distanceMetres", m_fDistance);
		if (fired)
			return;
		if (!m_sHitRegion.IsEmpty())
			context.WriteValue("hitRegion", m_sHitRegion);
		context.WriteValue("relation", m_iRelation);
		context.WriteValue("deathCause", m_sDeathCause);
		context.WriteValue("creditSource", m_sCreditSource);
		context.WriteValue("damageEventSequence", m_iDamageEventSequence);
		if (m_LastDamage)
		{
			context.WriteValue("lastDamageSequence", m_LastDamage.m_iSequence);
			context.WriteValue("lastDamageActor", m_LastDamage.m_sActor);
			context.WriteValue("lastDamageActorName", m_LastDamage.m_sActorName);
			context.WriteValue("lastDamageActorKind", m_LastDamage.m_sActorKind);
			context.WriteValue("lastDamageActorPrefab", m_LastDamage.m_sActorPrefab);
			context.WriteValue("lastDamageWeapon", m_LastDamage.m_sWeapon);
			context.WriteValue("lastDamageProjectile", m_LastDamage.m_sProjectile);
			context.WriteValue("lastDamageType", m_LastDamage.m_iDamageType);
		}
	}
}
