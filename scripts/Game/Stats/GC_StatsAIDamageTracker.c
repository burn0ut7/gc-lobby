//! Game-mode-owned subscription; player and AI hits share the session credit lookup.
class GC_StatsAIDamageTracker
{
	protected GC_MissionStatsComponent m_Stats;
	protected IEntity m_Character;
	protected SCR_DamageManagerComponent m_Damage;
	protected int m_iLastInstigator;
	protected float m_fLastImpact = -1;

	//------------------------------------------------------------------------------------------------
	void Start(GC_MissionStatsComponent stats, IEntity character)
	{
		m_Stats = stats;
		m_Character = character;
		m_Damage = SCR_DamageManagerComponent.Cast(character.FindComponent(SCR_DamageManagerComponent));
		if (m_Damage)
			m_Damage.GetOnDamage().Insert(OnDamage);
	}

	//------------------------------------------------------------------------------------------------
	void Detach()
	{
		if (m_Damage)
			m_Damage.GetOnDamage().Remove(OnDamage);
		m_Damage = null;
		m_Character = null;
		m_Stats = null;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnDamage(notnull BaseDamageContext context)
	{
		if (context.damageType == EDamageType.HEALING || context.damageType == EDamageType.REGENERATION
			|| !m_Character || !m_Stats)
			return;
		bool collecting = m_Stats.IsCollecting();
		if (collecting)
		{
			if (m_Stats.IsPlayerCharacter(m_Character))
				return;
		}
		else if (!m_Stats.TracksLiveCombat())
			return;
		int instigatorId;
		if (context.instigator)
			instigatorId = context.instigator.GetInstigatorPlayerID();
		float now = GetGame().GetWorld().GetWorldTime();
		// Match the player's suppression of the engine's empty post-impact notification.
		if (context.damageType == EDamageType.KINETIC && context.instigator
			&& instigatorId == m_iLastInstigator && now == m_fLastImpact
			&& !context.damageSource && context.hitPosition.LengthSq() < 0.0001
			&& context.impactVelocity.LengthSq() < 0.0001)
			return;
		GC_SessionLogComponent logs = GC_SessionLogComponent.GetInstance();
		if (logs)
		{
			GC_StatsPlayer player;
			if (!collecting)
				player = m_Stats.CombatPlayer(GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(m_Character));
			logs.RecordDamage(context, m_Character, m_Stats, player);
		}
		m_iLastInstigator = instigatorId;
		m_fLastImpact = now;
	}
}
