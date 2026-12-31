//! One recording-local life. Identity never reuses a native entity ID.
class GC_TelemetryActor
{
	protected GC_TelemetryRecorder m_Recorder;
	protected IEntity m_Entity;
	protected string m_sId;
	protected int m_iId;
	protected EntityID m_NativeId;
	protected string m_sIdentity;
	protected string m_sLoadout;
	protected string m_sFaction;
	protected string m_sVehicle;
	protected int m_iSeat = -2;
	protected int m_iCompartment = -2;
	protected int m_iAppearanceRevision;
	protected float m_fLastSample = -1000;
	protected float m_fLastAppearance = -5000;
	protected bool m_bAppearancePending;
	protected bool m_bEnded;
	protected ref GC_SpectatorSample m_LastState;
	protected ref GC_SpectatorSample m_ScratchState;
	protected ref CharacterMovementState m_Movement;
	protected float m_fNextAttempt;
	protected vector m_vWrittenPosition;
	protected vector m_vWrittenAngles;
	protected vector m_vWrittenVelocity;
	protected bool m_bWrittenDiscontinuity;
	protected string m_sWeapon;
	protected ref array<IEntity> m_aWeapons;
	protected int m_iWeapon = -2;
	protected int m_iSights = -2;
	protected float m_fLastWritten = -5000;
	protected vector m_vLastPosition;
	protected int m_iVoiceMask;
	protected int m_iVoicePlayer;
	protected float m_fVoiceUntil;
	protected ref GC_TelemetryTurrets m_Turrets;
	protected ref GC_TelemetryTurrets m_ScratchTurrets;
	protected float m_fLastTurrets = -5000;
	protected string m_sTurretHeartbeat;
	protected int m_iDamageEventSequence;
	protected int m_iDamageSequence;
	protected CharacterControllerComponent m_StatusController;
	protected string m_sCharacterStatus;
	protected VehicleControllerComponent m_EngineController;
	protected bool m_bEngineOn;

	//------------------------------------------------------------------------------------------------
	//! Cache the session owner's retained meaningful hit for this recorded life only.
	void RememberDamage(int eventSequence, int sequence)
	{
		m_iDamageEventSequence = eventSequence;
		m_iDamageSequence = sequence;
	}

	//------------------------------------------------------------------------------------------------
	int GetDamageSequence(int eventSequence)
	{
		if (eventSequence <= 0 || eventSequence != m_iDamageEventSequence)
			return 0;
		return m_iDamageSequence;
	}

	//------------------------------------------------------------------------------------------------
	//! Server-timed, owner-reported capture transitions and bounded renewals.
	void ReportVoice(int playerId, int mask)
	{
		if (m_iVoiceMask && mask && playerId != m_iVoicePlayer)
			ReportVoice(0, 0);
		if (mask)
			SampleOwnership();
		int previous = m_iVoiceMask;
		m_iVoiceMask = mask;
		m_iVoicePlayer = playerId;
		m_fVoiceUntil = m_Recorder.Now() + 1500;
		for (int bit = 1; bit <= 2; bit *= 2)
		{
			if (!(previous & bit) && !(mask & bit))
				continue;
			string type = "voice-stop";
			if (mask & bit)
			{
				type = "voice-start";
				if (previous & bit)
					type = "voice-refresh";
			}
			string channel = "local";
			if (bit == 2)
				channel = "radio";
			JsonSaveContext context = m_Recorder.BeginRecord(type);
			context.WriteValue("entity", m_sId);
			context.WriteValue("channel", channel);
			context.WriteValue("source", "client-capture");
			int validForMs = 1500;
			if (type == "voice-stop")
				validForMs = 0;
			context.WriteValue("validForMs", validForMs);
			m_Recorder.CommitRecord(context);
		}
	}

	//------------------------------------------------------------------------------------------------
	IEntity GetEntity()
	{
		return m_Entity;
	}

	//------------------------------------------------------------------------------------------------
	string GetId()
	{
		return m_sId;
	}

	//------------------------------------------------------------------------------------------------
	EntityID GetNativeId()
	{
		return m_NativeId;
	}

	//------------------------------------------------------------------------------------------------
	bool Start(GC_TelemetryRecorder recorder, IEntity entity, string id, bool wasPlayer, string identity)
	{
		m_Recorder = recorder;
		m_Entity = entity;
		m_sId = id;
		m_iId = id.Substring(7, id.Length() - 7).ToInt();
		m_NativeId = entity.GetID();
		if (wasPlayer)
			m_sIdentity = identity;
		int playerId = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(entity);
		if (playerId > 0)
			m_sIdentity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId);
		string kind = "ai";
		if (Vehicle.Cast(entity) || Turret.Cast(entity))
			kind = "vehicle";
		else if (playerId > 0 || wasPlayer)
			kind = "player";
		JsonSaveContext context = recorder.BeginRecord("spawn");
		context.WriteValue("entity", id);
		context.WriteValue("kind", kind);
		string prefab;
		if (entity.GetPrefabData())
			prefab = entity.GetPrefabData().GetPrefabName();
		context.WriteValue("prefab", prefab);
		context.WriteValue("playerIdentity", m_sIdentity);
		if (playerId > 0)
			WriteAssignment(context, playerId, FindPlayerSlot(playerId));
		context.WriteValue("faction", FactionKey());
		// Record the native editor presentation identity; websites choose supported artwork.
		SCR_EditableEntityComponent editable = SCR_EditableEntityComponent.Cast(entity.FindComponent(SCR_EditableEntityComponent));
		if (editable && editable.GetInfo())
		{
			SCR_UIInfo info = editable.GetInfo();
			context.WriteValue("iconResource", info.GetIcon());
			context.WriteValue("iconName", info.GetIconSetName());
			if (kind == "ai" || kind == "vehicle")
			{
				string displayName = ResolveRoleName(info.GetName());
				if (!displayName.IsEmpty())
				{
					if (kind == "vehicle")
						context.WriteValue("displayName", displayName);
					else
						context.WriteValue("roleName", displayName);
				}
			}
		}
		GC_TelemetryRecorder.WriteVector(context, "position", entity.GetOrigin());
		GC_TelemetryRecorder.WriteVector(context, "anglesDegrees", GetPlaybackAngles(playerId > 0));
		if (kind == "vehicle")
		{
			m_EngineController = VehicleControllerComponent.Cast(entity.FindComponent(VehicleControllerComponent));
			if (m_EngineController)
			{
				m_bEngineOn = m_EngineController.IsEngineOn();
				context.WriteValue("engineOn", m_bEngineOn);
				m_EngineController.GetOnEngineStart().Insert(OnEngineStart);
				m_EngineController.GetOnEngineStop().Insert(OnEngineStop);
			}
		}
		if (!recorder.CommitRecord(context))
		{
			ReleaseListeners();
			return false;
		}
		if (kind == "player")
			TrackPlayerStatus();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected string ResolveRoleName(string name)
	{
		if (!name.StartsWith("#"))
			return name;

		// Translation uses the process language. Keep that setting intact during recording.
		string language;
		WidgetManager.GetLanguage(language);
		if (language != "en_us")
			return string.Empty;

		string translated = WidgetManager.Translate(name);
		if (translated.StartsWith("#"))
			return string.Empty;
		return translated;
	}

	//------------------------------------------------------------------------------------------------
	//! Once observed as a player body, follow the recorded life through ownership loss.
	void TrackPlayerStatus()
	{
		if (m_bEnded || m_StatusController || !m_Recorder.IsRunning())
			return;
		ChimeraCharacter character = ChimeraCharacter.Cast(m_Entity);
		if (!character)
			return;
		m_StatusController = character.GetCharacterController();
		if (!m_StatusController)
			return;
		SCR_CharacterControllerComponent controller = SCR_CharacterControllerComponent.Cast(m_StatusController);
		if (controller)
			controller.m_OnLifeStateChanged.Insert(OnLifeStateChanged);
		RecordCharacterStatus(m_StatusController.GetLifeState());
	}

	//------------------------------------------------------------------------------------------------
	protected void OnEngineStart()
	{
		RecordEngine(true);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnEngineStop()
	{
		RecordEngine(false);
	}

	//------------------------------------------------------------------------------------------------
	protected void RecordEngine(bool running)
	{
		if (!m_EngineController || m_bEngineOn == running || m_bEnded || !m_Recorder || !m_Recorder.IsRunning())
			return;
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!Replication.IsServer() || !mode || mode.GetState() != SCR_EGameModeState.GAME)
			return;

		JsonSaveContext context = m_Recorder.BeginRecord("engine-state");
		context.WriteValue("entity", m_sId);
		context.WriteValue("engineOn", running);
		if (m_Recorder.CommitRecord(context) > 0)
			m_bEngineOn = running;
	}

	//------------------------------------------------------------------------------------------------
	void ReleaseListeners()
	{
		if (m_EngineController)
		{
			m_EngineController.GetOnEngineStart().Remove(OnEngineStart);
			m_EngineController.GetOnEngineStop().Remove(OnEngineStop);
			m_EngineController = null;
		}
		SCR_CharacterControllerComponent controller = SCR_CharacterControllerComponent.Cast(m_StatusController);
		if (controller)
			controller.m_OnLifeStateChanged.Remove(OnLifeStateChanged);
		m_StatusController = null;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnLifeStateChanged(ECharacterLifeState previousState, ECharacterLifeState newState, bool isJIP, SCR_CharacterControllerComponent controller)
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (controller != m_StatusController || !Replication.IsServer() || !mode || mode.GetState() != SCR_EGameModeState.GAME)
			return;
		RecordCharacterStatus(newState);
	}

	//------------------------------------------------------------------------------------------------
	protected void RecordCharacterStatus(ECharacterLifeState state)
	{
		if (m_bEnded || !m_Recorder.IsRunning() || m_sCharacterStatus == "dead")
			return;
		string status;
		switch (state)
		{
			case ECharacterLifeState.ALIVE: status = "conscious"; break;
			case ECharacterLifeState.INCAPACITATED: status = "unconscious"; break;
			case ECharacterLifeState.DEAD: status = "dead"; break;
			default: return;
		}
		if (status == m_sCharacterStatus)
			return;
		JsonSaveContext context = m_Recorder.BeginRecord("character-status");
		context.WriteValue("entity", m_sId);
		context.WriteValue("status", status);
		if (m_Recorder.CommitRecord(context) > 0)
			m_sCharacterStatus = status;
	}

	//------------------------------------------------------------------------------------------------
	protected vector GetPlaybackAngles(bool playerControlled)
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(m_Entity);
		if (!playerControlled || !character)
			return m_Entity.GetAngles();
		CharacterControllerComponent controller = character.GetCharacterController();
		if (!controller || controller.IsDead())
			return m_Entity.GetAngles();
		CharacterHeadAimingComponent headAiming = controller.GetHeadAimingComponent();
		if (!headAiming)
			return m_Entity.GetAngles();
		vector direction = headAiming.GetAimingDirectionWorld();
		if (!(direction.LengthSq() > 0.5))
			return m_Entity.GetAngles();

		// Keep the recording's GetAngles() axis order: X pitch, Y yaw, Z roll.
		vector lookAngles = direction.VectorToAngles();
		return Vector(lookAngles[1], lookAngles[0], 0);
	}

	//------------------------------------------------------------------------------------------------
	protected string FactionKey()
	{
		FactionAffiliationComponent affiliation = FactionAffiliationComponent.Cast(m_Entity.FindComponent(FactionAffiliationComponent));
		if (affiliation && affiliation.GetAffiliatedFaction())
			return affiliation.GetAffiliatedFaction().GetFactionKey();
		return string.Empty;
	}

	//------------------------------------------------------------------------------------------------
	float NextSampleTime()
	{
		if (m_bEnded)
			return 0;
		return m_fNextAttempt;
	}

	bool IsDue(float now)
	{
		return m_bEnded || now >= NextSampleTime();
	}

	//------------------------------------------------------------------------------------------------
	bool HasEnded()
	{
		return m_bEnded;
	}

	//------------------------------------------------------------------------------------------------
	void Finish()
	{
		if (m_StatusController || !m_sCharacterStatus.IsEmpty())
			RecordCharacterStatus(ECharacterLifeState.DEAD);
		ReleaseListeners();
		ReportVoice(0, 0);
		Sample(true);
		CancelAppearance();
		m_bEnded = true;
		m_LastState = null;
		m_ScratchState = null;
		m_Movement = null;
		m_ScratchTurrets = null;
		m_Turrets = null;
		m_sTurretHeartbeat = string.Empty;
		m_sLoadout = string.Empty;
		m_aWeapons = null;
		m_sWeapon = string.Empty;
	}

	//------------------------------------------------------------------------------------------------
	void Sample(bool finalState = false)
	{
		if (m_iVoiceMask)
		{
			GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
			if (m_Recorder.Now() >= m_fVoiceUntil || !mode || mode.GetState() != SCR_EGameModeState.GAME || !m_Entity || GetGame().GetPlayerManager().GetPlayerControlledEntity(m_iVoicePlayer) != m_Entity)
				ReportVoice(0, 0);
		}
		if (m_bEnded)
			return;
		if (!m_Entity || m_Entity.IsDeleted())
		{
			CancelAppearance();
			ReleaseListeners();
			JsonSaveContext removed = m_Recorder.BeginRecord("despawn");
			removed.WriteValue("entity", m_sId);
			removed.WriteValue("reason", "deleted");
			m_Recorder.CommitRecord(removed);
			m_bEnded = true;
			return;
		}
		ChimeraCharacter observed = ChimeraCharacter.Cast(m_Entity);
		if (!finalState && observed && observed.GetCharacterController() && observed.GetCharacterController().IsDead())
		{
			// An uncredited AI death may not enter the player statistics stream.
			Finish();
			JsonSaveContext ended = m_Recorder.BeginRecord("despawn");
			ended.WriteValue("entity", m_sId);
			ended.WriteValue("reason", "dead");
			m_Recorder.CommitRecord(ended);
			return;
		}
		float now = m_Recorder.Now();
		if (!finalState && now < m_fNextAttempt)
			return;
		m_fNextAttempt = now + 200;
		bool playerControlled = !finalState && SampleOwnership() > 0;
		if (m_StatusController && !SCR_CharacterControllerComponent.Cast(m_StatusController))
			RecordCharacterStatus(m_StatusController.GetLifeState());
		ChimeraCharacter character = observed;
		GC_SpectatorSample sample;
		if (character)
		{
			if (!m_ScratchState)
				m_ScratchState = new GC_SpectatorSample();
			if (!m_Movement)
				m_Movement = new CharacterMovementState();
			sample = m_ScratchState;
			sample.m_iFlags = 0;
			CharacterControllerComponent controller = character.GetCharacterController();
			if (!sample.CaptureAnimation(controller, m_Movement))
				return;
			if (controller.IsWeaponADS() || controller.GetInputContext().IsWeaponADS())
				sample.m_iFlags |= GC_SpectatorSample.FLAG_ADS;
		}
		float previousSample = Math.Max(0, m_fLastSample);
		vector position = m_Entity.GetOrigin();
		vector angles = GetPlaybackAngles(playerControlled);
		vector velocity;
		if (m_Entity.GetPhysics())
			velocity = m_Entity.GetPhysics().GetVelocity();
		bool observationGap = m_fLastSample >= 0 && now - m_fLastSample > 1000;
		if (observationGap)
			m_Recorder.ObservationGap(m_sId, now, now - m_fLastSample);
		bool discontinuity = m_fLastSample < 0 || observationGap || vector.DistanceSq(m_vLastPosition, position) > 10000;
		bool changed = finalState || now - m_fLastWritten >= 5000 || discontinuity != m_bWrittenDiscontinuity;
		changed = changed || vector.DistanceSq(position, m_vWrittenPosition) >= 0.000001;
		changed = changed || vector.DistanceSq(angles, m_vWrittenAngles) >= 0.000001;
		changed = changed || vector.DistanceSq(velocity, m_vWrittenVelocity) >= 0.000001;
		if (sample)
			changed = changed || AnimationChanged(sample);
		if (changed)
		{
			if (!m_Recorder.CommitState(m_iId, position, angles, velocity, sample, discontinuity, previousSample))
				return;
			m_ScratchState = m_LastState;
			m_LastState = sample;
			m_vWrittenPosition = position;
			m_vWrittenAngles = angles;
			m_vWrittenVelocity = velocity;
			m_bWrittenDiscontinuity = discontinuity;
			m_fLastWritten = now;
		}
		m_vLastPosition = position;
		m_fLastSample = now;
		if (!character)
		{
			SampleTurrets(now);
			return;
		}
		SampleEquipment(character);
		SampleSeat(character);
		if (now - m_fLastAppearance < 5000)
			return;
		// Keep players and a dying actor's last chance synchronous. An AI
		// refresh can otherwise hold up movement for everyone behind it.
		if (!playerControlled && !finalState)
		{
			if (m_bAppearancePending)
				return;
			m_bAppearancePending = m_Recorder.QueueAppearance(this);
			if (m_bAppearancePending)
				return;
		}
		m_bAppearancePending = false;
		m_fLastAppearance = now;
		SampleAppearance();
	}

	//------------------------------------------------------------------------------------------------
	void CancelAppearance()
	{
		if (!m_bAppearancePending)
			return;
		m_bAppearancePending = false;
		if (m_fLastAppearance < 0)
			m_Recorder.SkipAppearance(m_sId, "ended-before-first-look");
	}

	//------------------------------------------------------------------------------------------------
	void CaptureQueuedAppearance()
	{
		if (!m_bAppearancePending || m_bEnded || !m_Entity || m_Entity.IsDeleted())
			return;
		m_bAppearancePending = false;
		m_fLastAppearance = m_Recorder.Now();
		SampleAppearance();
	}

	//------------------------------------------------------------------------------------------------
	protected void SampleTurrets(float now)
	{
		if (!m_ScratchTurrets)
			m_ScratchTurrets = new GC_TelemetryTurrets();
		GC_TelemetryTurrets snapshot = m_ScratchTurrets;
		if (!snapshot.Capture(m_Entity))
		{
			m_Recorder.DropRecord("turret-state", "capture");
			return;
		}
		bool heartbeat = now - m_fLastTurrets >= 5000;
		if (snapshot.Matches(m_Turrets, heartbeat))
		{
			if (!heartbeat)
				return;
			// The heartbeat still gets its own current sequence and timestamp.
			if (m_sTurretHeartbeat.IsEmpty())
			{
				JsonSaveContext data = new JsonSaveContext();
				data.SetMaxDecimalPlaces(6);
				data.WriteValue("entity", m_sId);
				snapshot.Write(data);
				m_sTurretHeartbeat = data.SaveToString();
				if (!data.IsValid())
				{
					m_sTurretHeartbeat = string.Empty;
					m_Recorder.DropRecord("turret-state", "encoding");
					return;
				}
			}
			if (m_Recorder.CommitSnapshot("turret-state", m_sTurretHeartbeat) > 0)
				m_fLastTurrets = now;
			return;
		}
		JsonSaveContext context = m_Recorder.BeginRecord("turret-state");
		context.WriteValue("entity", m_sId);
		snapshot.Write(context);
		if (m_Recorder.CommitRecord(context) > 0)
		{
			m_sTurretHeartbeat = string.Empty;
			m_ScratchTurrets = m_Turrets;
			m_Turrets = snapshot;
			m_fLastTurrets = now;
		}
	}

	//------------------------------------------------------------------------------------------------
	protected bool AnimationChanged(GC_SpectatorSample sample)
	{
		if (!m_LastState)
			return true;
		return sample.m_iStance != m_LastState.m_iStance || sample.m_iCommand != m_LastState.m_iCommand
			|| sample.m_iFlags != m_LastState.m_iFlags
			|| vector.DistanceSq(sample.m_vAimAngles, m_LastState.m_vAimAngles) >= 0.000001
			|| vector.DistanceSq(sample.m_vLookAngles, m_LastState.m_vLookAngles) >= 0.000001
			|| Math.AbsFloat(sample.m_fLean - m_LastState.m_fLean) >= 0.001
			|| Math.AbsFloat(sample.m_fDynamicStance - m_LastState.m_fDynamicStance) >= 0.001
			|| Math.AbsFloat(sample.m_fMovement - m_LastState.m_fMovement) >= 0.001;
	}

	//------------------------------------------------------------------------------------------------
	protected void SampleEquipment(ChimeraCharacter character)
	{
		CharacterWeaponManagerComponent manager = CharacterWeaponManagerComponent.Cast(character.GetWeaponManager());
		if (!manager)
			manager = CharacterWeaponManagerComponent.Cast(character.FindComponent(CharacterWeaponManagerComponent));
		string weaponPrefab;
		int weaponIndex = -1;
		int sightsIndex = -1;
		if (manager)
		{
			BaseWeaponComponent weapon = manager.GetCurrentWeapon();
			IEntity owner;
			if (weapon)
				owner = weapon.GetOwner();
			if (owner && owner.GetPrefabData())
			{
				weaponPrefab = owner.GetPrefabData().GetPrefabName();
				if (!m_aWeapons)
					m_aWeapons = {};
				m_aWeapons.Clear();
				manager.GetWeaponsList(m_aWeapons);
				weaponIndex = m_aWeapons.Find(owner);
				sightsIndex = manager.GetCurrentSightsIndex();
			}
		}
		if (weaponPrefab == m_sWeapon && weaponIndex == m_iWeapon && sightsIndex == m_iSights)
			return;
		JsonSaveContext equipment = m_Recorder.BeginRecord("equipment");
		equipment.WriteValue("entity", m_sId);
		equipment.WriteValue("weaponPrefab", weaponPrefab);
		equipment.WriteValue("weaponIndex", weaponIndex);
		equipment.WriteValue("sightsIndex", sightsIndex);
		if (!m_Recorder.CommitRecord(equipment))
			return;
		m_sWeapon = weaponPrefab;
		m_iWeapon = weaponIndex;
		m_iSights = sightsIndex;
	}

	//------------------------------------------------------------------------------------------------
	protected void SampleSeat(ChimeraCharacter character)
	{
		string vehicleId;
		int seatIndex = -1;
		int compartmentType = -1;
		CompartmentAccessComponent access = character.GetCompartmentAccessComponent();
		if (access && access.IsInCompartment() && access.GetCompartment())
		{
			IEntity vehicle = access.GetVehicleCompartmentManagerOwner();
			if (!vehicle)
				return;
			SCR_BaseCompartmentManagerComponent manager = SCR_BaseCompartmentManagerComponent.Cast(vehicle.FindComponent(SCR_BaseCompartmentManagerComponent));
			if (manager)
			{
				array<BaseCompartmentSlot> compartments = {};
				ECompartmentType type = access.GetCompartment().GetType();
				manager.GetCompartmentsOfType(compartments, type);
				seatIndex = compartments.Find(access.GetCompartment());
				if (seatIndex < 0)
					return;
				compartmentType = type;
				vehicleId = m_Recorder.EntityId(vehicle);
				if (vehicleId.IsEmpty())
					return;
			}
		}
		if (vehicleId == m_sVehicle && seatIndex == m_iSeat && compartmentType == m_iCompartment)
			return;
		JsonSaveContext context = m_Recorder.BeginRecord("seat");
		context.WriteValue("entity", m_sId);
		context.WriteValue("vehicle", vehicleId);
		context.WriteValue("seatIndex", seatIndex);
		context.WriteValue("compartmentType", compartmentType);
		if (!m_Recorder.CommitRecord(context))
			return;
		m_sVehicle = vehicleId;
		m_iSeat = seatIndex;
		m_iCompartment = compartmentType;
	}

	//------------------------------------------------------------------------------------------------
	protected int m_iRecordedSlot = -1;

	protected GC_Slot FindPlayerSlot(int playerId)
	{
		if (playerId <= 0)
			return null;
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager)
			return manager.GetSlotByPlayerId(playerId);
		return null;
	}

	protected void WriteAssignment(JsonSaveContext context, int playerId, GC_Slot slot)
	{
		string name;
		if (playerId > 0)
			name = GetGame().GetPlayerManager().GetPlayerName(playerId);
		context.WriteValue("playerName", name);
		if (slot)
		{
			m_iRecordedSlot = slot.GetID();
			GC_TelemetryRecorder.WriteSlot(context, slot);
		}
		else
		{
			m_iRecordedSlot = -1;
			context.WriteValue("slotId", -1);
		}
	}

	protected int SampleOwnership()
	{
		int playerId = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(m_Entity);
		string identity;
		if (playerId > 0)
			identity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId);
		GC_Slot slot = FindPlayerSlot(playerId);
		int slotId = -1;
		if (slot)
			slotId = slot.GetID();
		if (identity != m_sIdentity || slotId != m_iRecordedSlot)
		{
			if (identity != m_sIdentity)
				ReportVoice(0, 0);
			int previousSlot = m_iRecordedSlot;
			JsonSaveContext owner = m_Recorder.BeginRecord("ownership");
			owner.WriteValue("entity", m_sId);
			owner.WriteValue("playerIdentity", identity);
			WriteAssignment(owner, playerId, slot);
			if (m_Recorder.CommitRecord(owner))
				m_sIdentity = identity;
			else
				m_iRecordedSlot = previousSlot;
		}
		if (playerId > 0)
			TrackPlayerStatus();
		return playerId;
	}

	//------------------------------------------------------------------------------------------------
	protected void SampleAppearance()
	{
		if (!m_Entity.GetVObject())
			return;
		string loadout;
		string failure;
		if (!GC_VisualLoadout.Capture(m_Entity, loadout, failure))
		{
			m_Recorder.SkipAppearance(m_sId, failure);
			return;
		}
		if (loadout.Length() > 65536)
		{
			m_Recorder.SkipAppearance(m_sId, "oversized-loadout");
			return;
		}
		string faction = FactionKey();
		if (loadout == m_sLoadout && faction == m_sFaction)
			return;
		JsonSaveContext context = m_Recorder.BeginRecord("appearance");
		context.WriteValue("entity", m_sId);
		context.WriteValue("revision", m_iAppearanceRevision);
		context.WriteValue("faction", faction);
		context.WriteValue("visualResource", m_Entity.GetVObject().GetResourceName());
		context.WriteValue("loadoutFormat", "SCR_PlayerArsenalLoadout");
		context.WriteValue("loadout", loadout);
		if (!m_Recorder.CommitRecord(context, true))
		{
			m_Recorder.SkipAppearance(m_sId, "record-unavailable");
			return;
		}

		m_sLoadout = loadout;
		m_sFaction = faction;
		m_iAppearanceRevision++;
	}

}
