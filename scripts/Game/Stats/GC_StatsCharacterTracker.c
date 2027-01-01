//! Per-identity subscriptions. A disconnected living body retains its current-life damage history.
class GC_StatsCharacterTracker
{
	protected GC_MissionStatsComponent m_Stats;
	protected GC_SessionLogComponent m_Logs;
	protected GC_StatsPlayer m_Record;
	protected int m_iPlayerId;
	protected IEntity m_Character;
	protected EventHandlerManagerComponent m_Events;
	protected SCR_CharacterControllerComponent m_Controller;
	protected SCR_DamageManagerComponent m_Damage;
	protected ref GC_StatsRole m_Role;
	protected int m_iSlotId = -1;
	protected float m_fRoleFrom;
	protected float m_fMovementFrom;
	protected bool m_bSprinting;
	protected vector m_vPreviousPosition;
	protected IEntity m_MovementEntity;
	protected IEntity m_PreviousPilot;
	protected int m_iMovementKind = -1;
	protected static const int ON_FOOT = 0;
	protected static const int DRIVER = 1;
	protected static const int PILOT = 2;
	protected static const int GUNNER = 3;
	protected static const int PASSENGER = 4;
	protected int m_iDamageInstigator;
	protected string m_sDamageWeapon;
	protected float m_fDamageImpactTime = -1;
	protected EntityID m_DamageCharacterId;
	protected EntityID m_RespawnVictim;
	protected EntityID m_LifeCharacterId;

	//------------------------------------------------------------------------------------------------
	void Start(GC_MissionStatsComponent stats, int playerId, GC_StatsPlayer record)
	{
		m_Stats = stats;
		// Session ownership is fixed for this binding. Record still validates
		// the active mode on every event.
		m_Logs = GC_SessionLogComponent.GetInstance();
		m_iPlayerId = playerId;
		m_Record = record;
	}

	//------------------------------------------------------------------------------------------------
	GC_StatsPlayer GetRecord()
	{
		return m_Record;
	}

	//------------------------------------------------------------------------------------------------
	int GetPlayerId()
	{
		return m_iPlayerId;
	}

	//------------------------------------------------------------------------------------------------
	bool TracksLife(IEntity victim)
	{
		return victim && victim.GetID() == m_LifeCharacterId;
	}

	//------------------------------------------------------------------------------------------------
	EntityID GetLifeId()
	{
		return m_LifeCharacterId;
	}

	//------------------------------------------------------------------------------------------------
	void Disconnect(float until)
	{
		SyncRole(until);
		m_Role = null;
		m_iSlotId = -1;
		m_Record.SetMeasuredLife(until, ECharacterLifeState.DEAD);
		m_Record.CloseAssignment();
		m_iPlayerId = 0;
		m_MovementEntity = null;
	}

	//------------------------------------------------------------------------------------------------
	void Detach()
	{
		if (m_Record && m_Stats)
			m_Record.SetMeasuredLife(m_Stats.GetDuration(), ECharacterLifeState.DEAD);
		if (m_Events)
		{
			m_Events.RemoveScriptHandler("OnProjectileShot", this, OnShot);
			m_Events.RemoveScriptHandler("OnADSChanged", this, OnADSChanged);
			m_Events.RemoveScriptHandler("OnGrenadeThrown", this, OnGrenade);
		}
		if (m_Controller)
		{
			m_Controller.m_OnItemUseEndedInvoker.Remove(OnItemUsed);
			m_Controller.m_OnLifeStateChanged.Remove(OnLifeStateChanged);
		}
		if (m_Damage)
			m_Damage.GetOnDamage().Remove(OnDamage);
		m_Events = null;
		m_Controller = null;
		m_Damage = null;
		m_Character = null;
		m_MovementEntity = null;
		m_iMovementKind = -1;
		// Spectator possession can precede the game-mode death callback. Keep the
		// last impact keyed to its victim; a new body must never inherit it.
		m_fDamageImpactTime = -1;
	}

	//------------------------------------------------------------------------------------------------
	protected void Attach(IEntity character)
	{
		Detach();
		SCR_ChimeraCharacter player = SCR_ChimeraCharacter.Cast(character);
		if (!player || player.FindComponent(GC_LobbySpectatorBodyComponent))
			return;
		m_Character = player;
		m_LifeCharacterId = player.GetID();
		m_Events = EventHandlerManagerComponent.Cast(player.FindComponent(EventHandlerManagerComponent));
		if (m_Events)
		{
			m_Events.RegisterScriptHandler("OnProjectileShot", this, OnShot);
			m_Events.RegisterScriptHandler("OnADSChanged", this, OnADSChanged);
			m_Events.RegisterScriptHandler("OnGrenadeThrown", this, OnGrenade);
		}
		m_Controller = SCR_CharacterControllerComponent.Cast(player.GetCharacterController());
		if (m_Controller)
		{
			m_Controller.m_OnItemUseEndedInvoker.Insert(OnItemUsed);
			m_Controller.m_OnLifeStateChanged.Insert(OnLifeStateChanged);
		}
		m_Damage = SCR_DamageManagerComponent.Cast(player.FindComponent(SCR_DamageManagerComponent));
		if (m_Damage)
			m_Damage.GetOnDamage().Insert(OnDamage);
	}

	//------------------------------------------------------------------------------------------------
	void SyncRole(float until)
	{
		if (m_Role)
			m_Role.m_fSeconds += Math.Max(0, until - m_fRoleFrom);
		m_fRoleFrom = until;
	}

	//------------------------------------------------------------------------------------------------
	void UpdateRole(GC_LobbyManager manager)
	{
		SyncRole(m_Stats.GetDuration());
		GC_Slot slot = m_Stats.UpdateAssignment(m_iPlayerId, m_Record);
		if (!slot)
		{
			m_iSlotId = -1;
			m_Role = null;
			return;
		}
		if (slot.GetID() != m_iSlotId)
		{
			m_iSlotId = slot.GetID();
			m_Role = null;
			foreach (GC_StatsRole role : m_Record.m_aRoles)
			{
				if (role.m_iSlotId == m_iSlotId && role.m_sPrefab == slot.GetAuthoredPrefab())
					m_Role = role;
			}
			if (!m_Role)
			{
				m_Role = new GC_StatsRole();
				m_Role.m_iSlotId = m_iSlotId;
				m_Role.m_sPrefab = slot.GetAuthoredPrefab();
				SCR_UIInfo info = GC_Slot.GetPrefabRoleInfo(slot.GetAuthoredPrefab());
				if (info)
					m_Role.m_sName = info.GetName();
				m_Record.m_aRoles.Insert(m_Role);
			}
			if (m_Record.m_iLastSlotId != m_iSlotId)
				m_Role.m_iSelections++;
			m_Record.m_iLastSlotId = m_iSlotId;
		}
		Faction faction = manager.GetPlayerFaction(m_iPlayerId);
		if (faction && manager.GetFactionCommanderPlayerId(faction.GetFactionKey()) == m_iPlayerId)
			m_Record.m_iCommanderMissions = 1;
		SCR_AIGroup group = manager.GetPlayerGroup(m_iPlayerId);
		if (group && group.GetLeaderID() == m_iPlayerId)
			m_Record.m_iLeaderMissions = 1;
	}

	//------------------------------------------------------------------------------------------------
	void BindCharacter(IEntity character)
	{
		// A live body retained for damage credit is not connected play time.
		m_Record.SetMeasuredLife(m_Stats.GetDuration(), ECharacterLifeState.DEAD);
		if (m_Character != character)
		{
			// Losing possession during reconnect does not end a living character's life.
			if (!character && m_Character && SCR_AIDamageHandling.IsAlive(m_Character))
			{
				m_MovementEntity = null;
				return;
			}
			Attach(character);
		}
		// OnControlledEntityChanged supplies the new body before PlayerManager
		// necessarily returns it. Only the authority's binding path gets this exception.
		if (character && m_Controller && m_Stats.InMatch())
			m_Record.SetMeasuredLife(m_Stats.GetDuration(), m_Controller.GetLifeState());
	}

	//------------------------------------------------------------------------------------------------
	bool HasLivingBody()
	{
		return m_Character && m_Controller && m_Controller.GetLifeState() != ECharacterLifeState.DEAD;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnADSChanged(BaseWeaponComponent weapon, bool inADS)
	{
		if (m_Stats && m_Stats.InMatch() && ControlsBody())
			m_Record.SetAim(m_Stats.GetDuration(), inADS);
	}

	//------------------------------------------------------------------------------------------------
	protected bool ControlsBody()
	{
		return m_iPlayerId > 0 && m_Controller && m_Character
			&& GetGame().GetPlayerManager().GetPlayerControlledEntity(m_iPlayerId) == m_Character;
	}

	//------------------------------------------------------------------------------------------------
	void BeginLifeObservation()
	{
		m_MovementEntity = null;
		if (ControlsBody())
		{
			float now = m_Stats.GetDuration();
			m_Record.SetMeasuredLife(now, m_Controller.GetLifeState());
			// Start the first interval at GAME, even if a periodic sample is not due yet.
			SampleMovement(now);
		}
	}

	//------------------------------------------------------------------------------------------------
	void EndLifeObservation(float until)
	{
		m_Record.SetMeasuredLife(until, ECharacterLifeState.DEAD);
		GC_StatsService service = m_Record.CurrentService();
		if (!service || !ControlsBody())
			return;
		switch (m_Controller.GetLifeState())
		{
			case ECharacterLifeState.ALIVE: service.m_sEndState = "conscious"; break;
			case ECharacterLifeState.INCAPACITATED: service.m_sEndState = "unconscious"; break;
			case ECharacterLifeState.DEAD: service.m_sEndState = "dead"; break;
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void OnLifeStateChanged(ECharacterLifeState previous, ECharacterLifeState state, bool isJIP, SCR_CharacterControllerComponent controller)
	{
		if (controller != m_Controller || !m_Stats || !m_Stats.InMatch() || !ControlsBody())
			return;
		m_Stats.EnsureAssignment(m_iPlayerId, m_Record);
		m_Record.SetMeasuredLife(m_Stats.GetDuration(), state, !isJIP && previous != state);
		if (!isJIP && previous == ECharacterLifeState.ALIVE && state == ECharacterLifeState.INCAPACITATED)
			m_Stats.RecordDown(m_Character, false);
		else if (state == ECharacterLifeState.ALIVE)
			m_Stats.CancelAidWatch(m_Character);
	}

	//------------------------------------------------------------------------------------------------
	bool SampleMovement(float now)
	{
		float elapsed = now - m_fMovementFrom;
		m_fMovementFrom = now;
		if (!m_Character || !SCR_AIDamageHandling.IsAlive(m_Character))
		{
			m_MovementEntity = null;
			return false;
		}
		bool playing = m_Stats && m_Stats.InMatch() && ControlsBody() && m_Controller.GetLifeState() == ECharacterLifeState.ALIVE;
		if (playing)
		{
			CharacterInputContext input = m_Controller.GetInputContext();
			m_Record.SetAim(now, m_Controller.IsWeaponADS() || (input && input.IsWeaponADS()));
		}
		bool sprinting = playing && m_Controller.IsSprinting();
		IEntity moving = m_Character;
		int kind = ON_FOOT;
		CompartmentAccessComponent access = CompartmentAccessComponent.Cast(m_Character.FindComponent(CompartmentAccessComponent));
		if (access && access.IsInCompartment())
		{
			BaseCompartmentSlot seat = access.GetCompartment();
			moving = CompartmentAccessComponent.GetVehicleIn(m_Character);
			kind = -1;
			if (moving && seat && seat.GetType() == ECompartmentType.PILOT)
			{
				kind = DRIVER;
				if (moving.FindComponent(HelicopterControllerComponent) || moving.FindComponent(AirplaneControllerComponent))
					kind = PILOT;
			}
			else if (seat && seat.GetType() == ECompartmentType.TURRET)
				kind = GUNNER;
			else if (seat && seat.GetType() == ECompartmentType.CARGO)
				kind = PASSENGER;
		}
		if (!moving || kind < 0)
		{
			m_MovementEntity = null;
			return true;
		}
		vector position = moving.GetOrigin();
		Vehicle vehicle = Vehicle.Cast(moving);
		IEntity pilot;
		if (kind == PASSENGER && vehicle)
			pilot = vehicle.GetPilot();
		if (moving == m_MovementEntity && kind == m_iMovementKind && elapsed > 0)
		{
			float distance = vector.Distance(position, m_vPreviousPosition);
			float maximumSpeed = 15;
			if (kind == DRIVER || kind == PASSENGER || kind == GUNNER)
				maximumSpeed = 100;
			if (kind == PILOT || ((kind == PASSENGER || kind == GUNNER) && (moving.FindComponent(HelicopterControllerComponent) || moving.FindComponent(AirplaneControllerComponent))))
				maximumSpeed = 400;
			GC_StatsAssignment assignment = m_Record.m_ActiveAssignment;
			if (kind != ON_FOOT && assignment && m_Stats.InMatch() && ControlsBody())
			{
				// Never charge the previous assignment's time to a new role.
				float seconds = Math.Clamp(now - assignment.m_fFrom, 0, elapsed);
				GC_StatsService service = assignment.m_Service;
				// A player in a seat travels once, independent of driving or transport credit.
				if (distance <= maximumSpeed * elapsed)
					assignment.m_fMatchVehicleMetres += distance * seconds / elapsed;
				if (kind == DRIVER)
					service.m_fDriverSeconds += seconds;
				else if (kind == PILOT)
					service.m_fPilotSeconds += seconds;
				else if (kind == GUNNER)
					service.m_fGunnerSeconds += seconds;
				else if (kind == PASSENGER)
				{
					service.m_fPassengerSeconds += seconds;
					if (distance <= maximumSpeed * elapsed)
					{
						service.m_fPassengerMetres += distance * seconds / elapsed;
						if (pilot && pilot == m_PreviousPilot && distance > 0)
							CreditTransport(pilot, now, seconds, distance / elapsed);
					}
				}
			}
			// Discard teleport-sized jumps; never convert them to credited capped distance.
			if (distance <= maximumSpeed * elapsed)
			{
				if (kind == ON_FOOT)
				{
					m_Record.m_fWalkMetres += distance;
					if (playing && assignment)
						assignment.m_fMatchFootMetres += distance * Math.Clamp(now - assignment.m_fFrom, 0, elapsed) / elapsed;
					if (sprinting && m_bSprinting && assignment)
						assignment.m_Service.m_fSprintMetres += distance * Math.Clamp(now - assignment.m_fFrom, 0, elapsed) / elapsed;
				}
				else if (kind == DRIVER)
					m_Record.m_fDriveMetres += distance;
				else if (kind == PILOT)
					m_Record.m_fPilotMetres += distance;
			}
		}
		m_bSprinting = sprinting;
		m_MovementEntity = moving;
		m_PreviousPilot = pilot;
		m_iMovementKind = kind;
		m_vPreviousPosition = position;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! The current primary pilot must match both samples. Each tracked cargo
	//! passenger contributes once, without enumerating vehicles or other seats.
	protected void CreditTransport(IEntity pilot, float now, float seconds, float speed)
	{
		int id = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(pilot);
		if (id <= 0 || id == m_iPlayerId || !SCR_AIDamageHandling.IsAlive(pilot))
			return;
		GC_StatsPlayer driver = m_Stats.GetRecordedPlayer(id);
		if (!driver || !driver.m_ActiveAssignment)
			return;
		GC_StatsAssignment assignment = driver.m_ActiveAssignment;
		assignment.m_Service.m_fTransportedPlayerMetres += speed * Math.Clamp(now - assignment.m_fFrom, 0, seconds);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnShot(int playerId, BaseWeaponComponent weapon, IEntity projectile)
	{
		RecordFire(playerId, weapon, projectile, false);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnGrenade(int playerId, BaseWeaponComponent weapon, IEntity projectile)
	{
		RecordFire(playerId, weapon, projectile, true);
	}

	//------------------------------------------------------------------------------------------------
	protected void RecordFire(int playerId, BaseWeaponComponent weapon, IEntity projectile, bool grenade)
	{
		if (!m_Stats || m_iPlayerId <= 0 || playerId != m_iPlayerId)
			return;
		bool inMatch = m_Stats.InMatch();
		if (!inMatch && !m_Stats.IsCollecting())
			return;
		m_Stats.EnsureAssignment(m_iPlayerId, m_Record);
		string eventType = "shot";
		if (grenade)
		{
			eventType = "grenade";
			m_Record.m_iGrenades++;
		}
		else
			m_Record.m_iShots++;
		GC_StatsService service = m_Record.CurrentService();
		bool active = service && inMatch && ControlsBody();
		if (active)
		{
			if (!grenade)
				service.RecordShot(weapon);
			else if (weapon)
				service.RecordThrow(weapon.GetWeaponType());
			else
				service.RecordThrow(EWeaponType.WT_NONE);
		}
		GC_SessionEvent shot;
		if (m_Logs)
		{
			shot = new GC_SessionEvent(eventType);
			// This subscription is rebound on registration/possession and disabled
			// on disconnect. Use the same identity as the round counter, but take
			// the display name at event time.
			PlayerManager players = GetGame().GetPlayerManager();
			if (players.IsPlayerConnected(playerId))
			{
				shot.m_sActor = m_Record.m_sIdentity;
				shot.m_sActorName = players.GetPlayerName(playerId);
			}
		}
		GC_StatsAmmunition.Record(m_Stats, m_Record.m_ActiveAssignment, weapon, projectile, true, active, shot);
		if (shot)
			m_Logs.RecordShot(shot, playerId, weapon, projectile);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnItemUsed(IEntity item, bool completed, ItemUseParameters parameters)
	{
		if (!m_Stats || !m_Stats.IsCollecting() || m_iPlayerId <= 0 || !item || !completed)
			return;
		SCR_ConsumableItemComponent consumable = SCR_ConsumableItemComponent.Cast(item.FindComponent(SCR_ConsumableItemComponent));
		if (!consumable || consumable.GetCharacterOwner() != m_Character)
			return;
		IEntity target = consumable.GetTargetCharacter();
		if (!target)
			return;
		bool self = target == m_Character;
		PlayerManager players = GetGame().GetPlayerManager();
		int patient = players.GetPlayerIdFromControlledEntity(target);
		if (!self && patient <= 0)
			return;
		m_Stats.EnsureAssignment(m_iPlayerId, m_Record);
		SCR_EConsumableType type = consumable.GetConsumableType();
		if (type == SCR_EConsumableType.BANDAGE || type == SCR_EConsumableType.TOURNIQUET
			|| type == SCR_EConsumableType.SALINE || type == SCR_EConsumableType.MORPHINE)
			m_Stats.CancelAidWatch(target);
		// Keep the legacy "other player" counter independent of faction.
		if (!self && type == SCR_EConsumableType.BANDAGE)
			m_Record.m_iBandagesOthers++;
		GC_StatsService service = m_Record.CurrentService();
		if (!service || !m_Stats.InMatch() || !ControlsBody() || target.FindComponent(GC_LobbySpectatorBodyComponent))
			return;
		string patientId;
		if (!self)
		{
			GC_LobbyManager manager = GC_LobbyManager.GetManager();
			if (!manager)
				return;
			Faction sourceFaction = manager.GetPlayerFaction(m_iPlayerId);
			Faction patientFaction = manager.GetPlayerFaction(patient);
			if (!sourceFaction || !patientFaction || !sourceFaction.IsFactionFriendly(patientFaction))
				return;
			patientId = SCR_PlayerIdentityUtils.GetPlayerIdentityId(patient);
		}
		ChimeraCharacter character = ChimeraCharacter.Cast(target);
		if (character && character.GetCharacterController())
			service.RecordTreatment(type, self, character.GetCharacterController().GetLifeState() == ECharacterLifeState.INCAPACITATED, patientId);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnDamage(notnull BaseDamageContext context)
	{
		if (context.damageType == EDamageType.HEALING || context.damageType == EDamageType.REGENERATION
			|| !m_Stats || !m_Stats.IsCollecting())
			return;
		// The engine follows projectile impacts with an empty notification. It must
		// not erase the source captured by the actual impact callback.
		if (context.damageType == EDamageType.KINETIC && context.instigator
			&& context.instigator.GetInstigatorPlayerID() == m_iDamageInstigator
			&& GetGame().GetWorld().GetWorldTime() == m_fDamageImpactTime
			&& !context.damageSource && context.hitPosition.LengthSq() < 0.0001
			&& context.impactVelocity.LengthSq() < 0.0001)
			return;
		string weapon;
		if (m_Logs)
			m_Logs.RecordDamage(context, m_Character, m_Stats, m_Record, weapon);
		else
			weapon = m_Stats.GetProjectileWeapon(context.damageSource);
		// Native bleed-out Kill() emits a source-less TRUE damage notification with
		// the retained instigator. Keep that event, but do not call it a new hit.
		if (context.damageType == EDamageType.BLEEDING
			|| (context.damageType == EDamageType.TRUE && m_Character && GetDeathCause(m_Character) != "other"))
			return;
		m_iDamageInstigator = 0;
		if (context.instigator)
			m_iDamageInstigator = context.instigator.GetInstigatorPlayerID();
		m_sDamageWeapon = weapon;
		m_fDamageImpactTime = GetGame().GetWorld().GetWorldTime();
		if (m_Character)
			m_DamageCharacterId = m_Character.GetID();

	}

	//------------------------------------------------------------------------------------------------
	void MarkRespawn(IEntity victim)
	{
		if (victim)
			m_RespawnVictim = victim.GetID();
	}

	//------------------------------------------------------------------------------------------------
	string GetDeathCause(IEntity victim)
	{
		if (victim && victim.GetID() == m_RespawnVictim)
			return "respawn";
		SCR_CharacterDamageManagerComponent damage = SCR_CharacterDamageManagerComponent.Cast(victim.FindComponent(SCR_CharacterDamageManagerComponent));
		if (damage && damage.GetBloodHitZone() && damage.GetBloodHitZone().GetDamageState() == ECharacterBloodState.DESTROYED)
			return "bleeding";
		return "other";
	}

	//------------------------------------------------------------------------------------------------
	string GetDamageWeapon(int killerId, IEntity victim)
	{
		if (!victim || victim.GetID() != m_DamageCharacterId || killerId != m_iDamageInstigator)
			return string.Empty;
		return m_sDamageWeapon;
	}
}
