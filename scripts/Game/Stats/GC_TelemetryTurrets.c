//! A gun position is identified by its native manager/slot pair within the recorded vehicle.
class GC_TelemetryTurretState
{
	int m_iManager;
	int m_iSlot;
	int m_iSeat;
	int m_iType;
	bool m_bAvailable;
	bool m_bHasWeapon;
	vector m_vDirection;

	void Write(JsonSaveContext context)
	{
		context.WriteValue("managerId", m_iManager);
		context.WriteValue("slotId", m_iSlot);
		context.WriteValue("seatIndex", m_iSeat);
		context.WriteValue("compartmentType", m_iType);
		context.WriteValue("directionAvailable", m_bAvailable);
		context.WriteValue("hasWeapon", m_bHasWeapon);
		if (m_bAvailable)
			GC_TelemetryRecorder.WriteVector(context, "direction", m_vDirection);
	}
}

//! Replacement snapshot, including empty/unavailable states; never substitutes hull or head aim.
class GC_TelemetryTurrets
{
	protected bool m_bAvailable;
	protected ref array<BaseCompartmentSlot> m_aSlots = {};
	protected ref array<TurretControllerComponent> m_aSeen = {};
	protected ref array<IEntity> m_aWeapons = {};
	protected ref map<int, int> m_mSeatCounts = new map<int, int>();
	protected ref array<ref GC_TelemetryTurretState> m_aTurrets = {};

	//------------------------------------------------------------------------------------------------
	bool Capture(IEntity entity)
	{
		int count;
		m_aSlots.Clear();
		m_aSeen.Clear();
		m_mSeatCounts.Clear();
		SCR_BaseCompartmentManagerComponent manager = SCR_BaseCompartmentManagerComponent.Cast(entity.FindComponent(SCR_BaseCompartmentManagerComponent));
		m_bAvailable = manager != null;
		if (!manager)
		{
			m_aTurrets.Clear();
			return true;
		}
		manager.GetCompartments(m_aSlots);
		foreach (BaseCompartmentSlot slot : m_aSlots)
		{
			if (!slot)
				continue;
			// GetCompartmentsOfType filters this same ordered list. Count every
			// seat, including unarmed seats and seats sharing a turret controller.
			ECompartmentType type = slot.GetType();
			int seatIndex = m_mSeatCounts.Get(type);
			m_mSeatCounts.Set(type, seatIndex + 1);
			TurretControllerComponent controller = TurretControllerComponent.Cast(slot.GetController());
			if (!controller)
				controller = slot.GetAttachedTurret();
			if (!controller || m_aSeen.Contains(controller))
				continue;
			m_aSeen.Insert(controller);
			if (count >= 64)
				return false;
			GC_TelemetryTurretState state;
			if (count < m_aTurrets.Count())
				state = m_aTurrets[count];
			else
			{
				state = new GC_TelemetryTurretState();
				m_aTurrets.Insert(state);
			}
			count++;
			state.m_iManager = slot.GetCompartmentMgrID();
			state.m_iSlot = slot.GetCompartmentSlotID();
			state.m_iType = type;
			state.m_iSeat = seatIndex;
			BaseWeaponManagerComponent weapons = controller.GetWeaponManager();
			m_aWeapons.Clear();
			if (weapons)
				weapons.GetWeaponsList(m_aWeapons);
			state.m_bHasWeapon = !m_aWeapons.IsEmpty();
			TurretComponent turret = controller.GetTurretComponent();
			state.m_bAvailable = false;
			if (turret)
			{
				state.m_vDirection = turret.GetAimingDirectionWorld();
				state.m_bAvailable = state.m_vDirection.LengthSq() > 0.000001;
				if (state.m_bAvailable)
					state.m_vDirection.Normalize();
			}
		}
		m_aTurrets.Resize(count);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Compare native observations before allocating a JSON serialization tree.
	bool Matches(GC_TelemetryTurrets previous, bool exactDirection = false)
	{
		if (!previous || m_bAvailable != previous.m_bAvailable || m_aTurrets.Count() != previous.m_aTurrets.Count())
			return false;
		float toleranceSq = 0.000000000001;
		if (exactDirection)
			toleranceSq = 0;
		foreach (int index, GC_TelemetryTurretState state : m_aTurrets)
		{
			GC_TelemetryTurretState old = previous.m_aTurrets[index];
			if (state.m_iManager != old.m_iManager || state.m_iSlot != old.m_iSlot || state.m_iSeat != old.m_iSeat
				|| state.m_iType != old.m_iType || state.m_bAvailable != old.m_bAvailable || state.m_bHasWeapon != old.m_bHasWeapon)
				return false;
			if (state.m_bAvailable && vector.DistanceSq(state.m_vDirection, old.m_vDirection) > toleranceSq)
				return false;
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	void Write(JsonSaveContext context)
	{
		context.WriteValue("available", m_bAvailable);
		int count = m_aTurrets.Count();
		context.StartArray("turrets", count);
		foreach (GC_TelemetryTurretState turret : m_aTurrets)
		{
			context.StartObject();
			turret.Write(context);
			context.EndObject();
		}
		context.EndArray();
	}
}
