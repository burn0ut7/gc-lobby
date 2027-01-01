//! Game-mode-owned subscription; player and AI hits share the session credit lookup.
class GC_StatsAIDamageTracker
{
	protected GC_MissionStatsComponent m_Stats;
	protected IEntity m_Character;
	protected Vehicle m_Vehicle;
	protected SCR_CharacterControllerComponent m_Controller;
	protected SCR_DamageManagerComponent m_Damage;
	protected EventHandlerManagerComponent m_Events;
	protected int m_iLastInstigator;
	protected float m_fLastImpact = -1;

	//------------------------------------------------------------------------------------------------
	void Start(GC_MissionStatsComponent stats, IEntity character)
	{
		m_Stats = stats;
		m_Character = character;
		m_Vehicle = Vehicle.Cast(character);
		ChimeraCharacter body = ChimeraCharacter.Cast(character);
		if (body)
		{
			m_Events = EventHandlerManagerComponent.Cast(body.FindComponent(EventHandlerManagerComponent));
			if (m_Events)
				m_Events.RegisterScriptHandler("OnGrenadeThrown", this, OnThrown);
			m_Controller = SCR_CharacterControllerComponent.Cast(body.GetCharacterController());
			if (m_Controller)
				m_Controller.m_OnLifeStateChanged.Insert(OnLifeStateChanged);
		}
		m_Damage = SCR_DamageManagerComponent.Cast(character.FindComponent(SCR_DamageManagerComponent));
		if (m_Damage)
			m_Damage.GetOnDamage().Insert(OnDamage);
	}

	//------------------------------------------------------------------------------------------------
	void Detach()
	{
		if (m_Events)
			m_Events.RemoveScriptHandler("OnGrenadeThrown", this, OnThrown);
		m_Events = null;
		if (m_Damage)
			m_Damage.GetOnDamage().Remove(OnDamage);
		if (m_Controller)
			m_Controller.m_OnLifeStateChanged.Remove(OnLifeStateChanged);
		m_Controller = null;
		m_Vehicle = null;
		m_Damage = null;
		m_Character = null;
		m_Stats = null;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnThrown(int playerId, BaseWeaponComponent weapon, IEntity projectile)
	{
		if (m_Stats && playerId <= 0)
			m_Stats.RecordAIThrow(m_Character, weapon, projectile);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnLifeStateChanged(ECharacterLifeState previous, ECharacterLifeState state, bool isJIP, SCR_CharacterControllerComponent controller)
	{
		if (!isJIP && previous == ECharacterLifeState.ALIVE && state == ECharacterLifeState.INCAPACITATED
			&& controller == m_Controller && m_Character && m_Stats && !m_Stats.IsPlayerCharacter(m_Character))
			m_Stats.RecordDown(m_Character, true);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnDamage(notnull BaseDamageContext context)
	{
		if (context.damageType == EDamageType.HEALING || context.damageType == EDamageType.REGENERATION
			|| !m_Character || !m_Stats)
			return;
		if (m_Vehicle)
		{
			m_Stats.RecordVehicleImpact(m_Vehicle, context);
			return;
		}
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
