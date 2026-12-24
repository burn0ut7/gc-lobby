//! Optional authority recorder. Native observations only; never drives animation.
//! Session-log ownership keeps the exact same clock and mission ID as audit events.
class GC_TelemetryRecorder
{
	protected GC_SessionLogComponent m_Logs;
	protected ref GC_TelemetryMap m_Map = new GC_TelemetryMap();
	protected string m_sRecordingId;
	protected ref array<string> m_aColdRecords = {};
	protected string m_sPending;
	protected string m_sPendingRecords;
	protected ref GC_TelemetryBinaryBatch m_PendingBinary;
	protected bool m_bPublicationFailed;
	protected bool m_bPendingVerified;
	protected string m_sStopReason;
	protected int m_iSequence;
	protected int m_iFirstSequence = 1;
	// Snapshot the lobby configuration once, before the first batch is sealed.
	protected void WriteRoster(JsonSaveContext context)
	{
		array<Faction> available = {};
		GetGame().GetFactionManager().GetFactionsList(available);
		array<Faction> factions = {};
		foreach (Faction item : available)
		{
			if (item && !item.GetFactionKey().IsEmpty())
				factions.Insert(item);
		}
		int count = factions.Count();
		context.StartArray("factions", count);
		foreach (Faction faction : factions)
		{
			context.StartObject();
			context.WriteValue("key", faction.GetFactionKey());
			context.WriteValue("name", WidgetManager.Translate(faction.GetFactionName()));
			context.WriteValue("color", faction.GetFactionColor().PackToInt());
			context.EndObject();
		}
		context.EndArray();
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager)
			return;
		array<GC_Slot> slots = {};
		foreach (GC_Slot candidate : manager.GetSlots())
		{
			if (candidate)
				slots.Insert(candidate);
		}
		count = slots.Count();
		context.StartArray("slots", count);
		foreach (GC_Slot slot : slots)
		{
			context.StartObject();
			WriteSlot(context, slot);
			context.EndObject();
		}
		context.EndArray();
	}

	static void WriteSlot(JsonSaveContext context, GC_Slot slot)
	{
		context.WriteValue("slotId", slot.GetID());
		ResourceName prefab = slot.GetAuthoredPrefab();
		context.WriteValue("rolePrefab", prefab);
		SCR_UIInfo role = GC_Slot.GetPrefabRoleInfo(prefab);
		if (role)
			context.WriteValue("slotRole", WidgetManager.Translate(role.GetName()));
		SCR_AIGroup group = slot.GetGroup();
		if (!group)
			return;
		context.WriteValue("groupId", group.GetGroupID());
		context.WriteValue("groupName", GC_GroupCallsignHelper.GetDisplayName(group));
		if (group.GetFaction())
			context.WriteValue("slotFaction", group.GetFaction().GetFactionKey());
	}

	protected int m_iRevision;
	protected int m_iRecordCount;
	protected int m_iQueuedBytes;
	protected ref GC_TelemetryBinaryBatch m_Binary = new GC_TelemetryBinaryBatch();
	protected int m_iDropped;
	protected int m_iSkippedAppearances;
	protected int m_iObservationGaps;
	protected int m_iMaxObservationGapMs;
	protected float m_fBytes;
	protected float m_fByteLimit;
	protected int m_iActorSequence;
	protected int m_iRetiredCursor;
	protected ref array<ref GC_TelemetryActor> m_aRetired = {};
	protected int m_iCursor;
	protected int m_iSteps;
	protected int m_iCaptureMs;
	protected int m_iMaxCaptureMs;
	protected int m_iWriteMs;
	protected int m_iMaxWriteMs;
	protected int m_iTickMs;
	protected int m_iMaxTickMs;
	protected int m_iSlowTicks;
	protected float m_fNextSlowLog;
	protected int m_iFlushes;
	protected int m_iCaptureStage;
	protected bool m_bInsideTick;
	protected float m_fScheduledAt = -1;
	protected float m_fFrom;
	protected float m_fLastDiscovery = -1000;
	protected float m_fLastFlush;
	protected bool m_bRunning;
	protected bool m_bSealed;
	protected bool m_bPendingClosed;
	protected ref array<int> m_aPlayers = {};
	protected int m_iPlayerCursor;
	protected ref array<AIAgent> m_aAgents = {};
	protected int m_iAgentCursor;
	protected float m_fLastAgentDiscovery = -1000;
	protected ref array<ref GC_TelemetryActor> m_aActors = {};
	protected ref map<EntityID, GC_TelemetryActor> m_mActors = new map<EntityID, GC_TelemetryActor>();
	protected ref map<EntityID, ref GC_TelemetryProjectile> m_mProjectiles = new map<EntityID, ref GC_TelemetryProjectile>();
	protected ref array<ref GC_TelemetryProjectile> m_aProjectileOrder = {};
	protected ref array<ref GC_TelemetryProjectile> m_aTrackedGrenades = {};
	protected ref GC_TelemetryExplosionSize m_ExplosionSize = new GC_TelemetryExplosionSize();
	protected int m_iProjectileCursor;
	protected int m_iGrenadeCursor;
	protected int m_iProjectileSequence;
	static const string OUTBOX = "$profile:Lobby2Telemetry";
	static const int MAX_QUEUED_BYTES = 131072;
	static const int TICK_BUDGET_MS = 2;
	protected static const int SLOW_TICK_MS = 50;
	protected static const int SLOW_LOG_INTERVAL_MS = 5000;

	//------------------------------------------------------------------------------------------------
	void Start(GC_SessionLogComponent logs, int quotaMiB, float previousBytes = 0)
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!Replication.IsServer() || !mode || mode.GetState() != SCR_EGameModeState.GAME
			|| !logs || GC_SessionLogComponent.GetInstance() != logs || !m_sRecordingId.IsEmpty())
			return;
		m_Logs = logs;
		m_fByteLimit = quotaMiB * 1048576.0 - previousBytes;
		m_sRecordingId = PersistenceIdUtils.Generate();
		m_fFrom = logs.GetSessionMilliseconds();
		m_fLastFlush = m_fFrom;
		m_bRunning = true;
		FileIO.MakeDirectory(OUTBOX);
		ScheduleTick(m_fFrom);
	}

	//------------------------------------------------------------------------------------------------
	bool IsRunning()
	{
		return m_bRunning;
	}

	//------------------------------------------------------------------------------------------------
	float GetWrittenBytes()
	{
		return m_fBytes;
	}

	//------------------------------------------------------------------------------------------------
	bool IsSealed()
	{
		return m_bSealed;
	}

	//------------------------------------------------------------------------------------------------
	float Now()
	{
		return m_Logs.GetSessionMilliseconds();
	}

	//------------------------------------------------------------------------------------------------
	string Report()
	{
		return string.Format("recording=%1 running=%2 sealed=%3 records=%4 batches=%5 bytes=%6 dropped=%7 actors=%8", m_sRecordingId, m_bRunning, m_bSealed, m_iSequence, m_iRevision, m_fBytes, m_iDropped, m_aActors.Count())
			+ string.Format(" steps=%1 captureMs=%2 maxCaptureMs=%3 writeMs=%4 maxWriteMs=%5 stop=%6", m_iSteps, m_iCaptureMs, m_iMaxCaptureMs, m_iWriteMs, m_iMaxWriteMs, m_sStopReason)
			+ string.Format(" tickMs=%1 maxTickMs=%2 flushes=%3 slowTicks=%4", m_iTickMs, m_iMaxTickMs, m_iFlushes, m_iSlowTicks)
			+ string.Format(" skippedAppearances=%1 observationGaps=%2 maxObservationGapMs=%3", m_iSkippedAppearances, m_iObservationGaps, m_iMaxObservationGapMs)
			+ " quotaMiB=" + (m_fByteLimit / 1048576.0);
	}

	//------------------------------------------------------------------------------------------------
	void ObservationGap(string actor, float now, float interval)
	{
		m_iObservationGaps++;
		m_iMaxObservationGapMs = Math.Max(m_iMaxObservationGapMs, Math.Round(interval));
		if (m_iObservationGaps <= 5)
			PrintFormat("GC | Telemetry gap | recording=%1 entity=%2 sessionMs=%3 intervalMs=%4", m_sRecordingId, actor, Math.Round(now), Math.Round(interval), level: LogLevel.WARNING);
	}

	//------------------------------------------------------------------------------------------------
	void SkipAppearance(string actor, string reason)
	{
		m_iSkippedAppearances++;
		if (m_iSkippedAppearances <= 5)
			PrintFormat("GC | Telemetry appearance | recording=%1 entity=%2 sessionMs=%3 skipped=%4", m_sRecordingId, actor, Math.Round(Now()), reason, level: LogLevel.WARNING);
	}

	//------------------------------------------------------------------------------------------------
	void Stop(string reason)
	{
		if (!m_bRunning)
			return;
		m_bRunning = false;
		ScheduleTick(Now());
		m_sStopReason = reason;
		foreach (GC_TelemetryActor actor : m_aActors)
			actor.ReleaseListeners();
	}

	//------------------------------------------------------------------------------------------------
	//! Shutdown drains at most the frozen batch and the final live batch. Native IO
	//! cannot continue after world termination; failure still retains both payloads.
	void Close()
	{
		Stop("mission-end");
		GetGame().GetCallqueue().Remove(Tick);
		m_bPublicationFailed = false;
		Flush(true);
		if (!m_bSealed && !m_bPublicationFailed)
			Flush(true);
		Print("GC | Telemetry | " + Report());
	}

	//------------------------------------------------------------------------------------------------
	JsonSaveContext BeginRecord(string type)
	{
		JsonSaveContext context = new JsonSaveContext();
		context.SetMaxDecimalPlaces(6);
		context.WriteValue("sequence", m_iSequence + 1);
		context.WriteValue("timeMs", Now());
		context.WriteValue("type", type);
		context.StartObject("data");
		return context;
	}

	//------------------------------------------------------------------------------------------------
	int CommitRecord(JsonSaveContext context, bool optionalAppearance = false)
	{
		if (!m_bRunning)
			return 0;
		context.EndObject();
		string record = context.SaveToString();
		// Optional appearance payloads can grow when JSON escapes nested loadouts.
		// Leave the actor's revision pending for the next appearance sample.
		if (optionalAppearance && (!context.IsValid() || !FitsRecord(record)))
			return 0;

		if (!context.IsValid())
		{
			Stop("overflow");
			return 0;
		}
		return CommitEncoded(record);
	}

	//! Map data was serialized incrementally. Add sequence/time only at commit,
	//! after any intervening event callbacks, without serializing the data twice.
	int CommitMapSnapshot(string encoded)
	{
		return CommitSnapshot("map-state", encoded);
	}

	int CommitSnapshot(string type, string encoded)
	{
		if (!m_bRunning)
			return 0;
		JsonSaveContext envelope = new JsonSaveContext();
		envelope.SetMaxDecimalPlaces(6);
		envelope.WriteValue("sequence", m_iSequence + 1);
		envelope.WriteValue("timeMs", Now());
		envelope.WriteValue("type", type);
		string header = envelope.SaveToString();
		if (!envelope.IsValid() || header.Length() < 2)
		{
			Stop("overflow");
			return 0;
		}
		return CommitEncoded(header.Substring(0, header.Length() - 1) + ",\"data\":" + encoded + "}");
	}

	//------------------------------------------------------------------------------------------------
	int CommitState(int entity, vector position, vector angles, vector velocity, GC_SpectatorSample sample, bool discontinuity, float previousSampleMs)
	{
		if (!m_bRunning)
			return 0;
		int size = 56;
		if (sample)
			size = 96;
		if (m_iQueuedBytes + size > MAX_QUEUED_BYTES || m_iRecordCount >= 512)
		{
			m_iDropped++;
			Stop("overflow");
			return 0;
		}
		m_iQueuedBytes += size;
		m_Binary.Add(m_iSequence + 1, Now(), entity, position, angles, velocity, sample, discontinuity, previousSampleMs);
		m_iRecordCount++;
		if (!m_bInsideTick && BatchDue(Now()))
			ScheduleTick(Now());
		return ++m_iSequence;
	}

	//------------------------------------------------------------------------------------------------
	protected bool FitsRecord(string record)
	{
		return record.Length() >= 2 && m_iQueuedBytes + record.Length() + 1 <= MAX_QUEUED_BYTES && m_iRecordCount < 512;
	}

	//------------------------------------------------------------------------------------------------
	protected int CommitEncoded(string record)
	{
		if (!m_bRunning)
			return 0;
		if (!FitsRecord(record))
		{
			m_iDropped++;
			Stop("overflow");
			return 0;
		}
		m_iQueuedBytes += record.Length();
		if (!m_aColdRecords.IsEmpty())
			m_iQueuedBytes++;
		m_aColdRecords.Insert(record);
		m_iRecordCount++;
		if (!m_bInsideTick && BatchDue(Now()))
			ScheduleTick(Now());
		return ++m_iSequence;
	}

	//------------------------------------------------------------------------------------------------
	static void WriteVector(JsonSaveContext context, string name, vector value)
	{
		array<float> values = {value[0], value[1], value[2]};
		context.WriteValue(name, values);
	}

	//------------------------------------------------------------------------------------------------
	GC_TelemetryActor Track(IEntity entity, bool wasPlayer = false, string identity = "", bool deathEvent = false)
	{
		if (!m_bRunning || !entity || !entity.GetPrefabData() || (!ChimeraCharacter.Cast(entity) && !Vehicle.Cast(entity) && !Turret.Cast(entity)) || entity.FindComponent(GC_LobbySpectatorBodyComponent))
			return null;
		GC_TelemetryActor actor = m_mActors.Get(entity.GetID());
		if (actor && actor.GetEntity() == entity)
		{
			if (wasPlayer)
				actor.TrackPlayerStatus();
			return actor;
		}
		ChimeraCharacter character = ChimeraCharacter.Cast(entity);
		// Existing tracks survive ownership loss. Never admit unused player slots
		// through discovery, damage or target lookup merely because a body exists.
		if (character && !wasPlayer && GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(entity) <= 0)
		{
			GC_LobbyManager manager = GC_LobbyManager.GetManager();
			if (manager && manager.GetSlotByEntity(entity))
				return null;
			AIControlComponent control = AIControlComponent.Cast(entity.FindComponent(AIControlComponent));
			if (control && control.GetAIAgent())
			{
				SCR_AIGroup group = SCR_AIGroup.Cast(control.GetAIAgent().GetParentGroup());
				if (group && group.IsPlayable())
					return null;
			}
		}
		if (!deathEvent && character && character.GetCharacterController() && character.GetCharacterController().IsDead())
			return null;
		if (m_aActors.Count() >= 256)
		{
			m_iDropped++;
			Stop("overflow");
			return null;
		}
		actor = new GC_TelemetryActor();
		m_aActors.Insert(actor);
		m_mActors.Set(entity.GetID(), actor);
		actor.Start(this, entity, "entity-" + (++m_iActorSequence), wasPlayer, identity);
		ScheduleTick(actor.NextSampleTime());
		return actor;
	}

	//------------------------------------------------------------------------------------------------
	string EntityId(IEntity entity)
	{
		GC_TelemetryActor actor = Track(entity);
		if (actor)
			return actor.GetId();
		return string.Empty;
	}

	//------------------------------------------------------------------------------------------------
	void ObserveVoice(int playerId, IEntity body, int mask)
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		ChimeraCharacter character = ChimeraCharacter.Cast(body);
		if (!m_bRunning || !Replication.IsServer() || !mode || mode.GetState() != SCR_EGameModeState.GAME || playerId <= 0 || mask < 0 || mask > 3)
			return;
		if (!character || !character.GetCharacterController() || character.GetCharacterController().IsDead() || GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId) != body)
			return;
		GC_TelemetryActor actor = Track(body);
		if (actor && !actor.HasEnded())
			actor.ReportVoice(playerId, mask);
	}

	//------------------------------------------------------------------------------------------------
	string ProjectileId(IEntity projectile, bool create)
	{
		if (!projectile)
			return string.Empty;
		GC_TelemetryProjectile known = m_mProjectiles.Get(projectile.GetID());
		if (known && known.m_Entity == projectile)
			return known.m_sId;
		if (!create)
			return string.Empty;
		GC_TelemetryProjectile entry = new GC_TelemetryProjectile();
		entry.m_Entity = projectile;
		entry.m_NativeId = projectile.GetID();
		entry.m_sId = "projectile-" + (++m_iProjectileSequence);
		if (m_aProjectileOrder.Count() < 4096)
			m_aProjectileOrder.Insert(entry);
		else
		{
			GC_TelemetryProjectile old = m_aProjectileOrder[m_iProjectileCursor];
			if (m_mProjectiles.Get(old.m_NativeId) == old)
				m_mProjectiles.Remove(old.m_NativeId);
			m_aProjectileOrder[m_iProjectileCursor] = entry;
			m_iProjectileCursor = (m_iProjectileCursor + 1) % 4096;
		}
		m_mProjectiles.Set(entry.m_NativeId, entry);
		return entry.m_sId;
	}

	//------------------------------------------------------------------------------------------------
	protected void SampleGrenades(int started, float now)
	{
		int limit = Math.Min(m_aTrackedGrenades.Count(), 8);
		for (int i; i < limit && !m_aTrackedGrenades.IsEmpty() && CanCapture(started, now); i++)
		{
			m_iGrenadeCursor = m_iGrenadeCursor % m_aTrackedGrenades.Count();
			GC_TelemetryProjectile entry = m_aTrackedGrenades[m_iGrenadeCursor];
			IEntity grenade = entry.m_Entity;
			if (!grenade || grenade.IsDeleted() || entry.m_bDetonated || now >= entry.m_fTrackUntil)
			{
				m_aTrackedGrenades.Remove(m_iGrenadeCursor);
				continue;
			}
			m_iGrenadeCursor++;
			if (now < entry.m_fNextSample)
				continue;
			entry.m_fNextSample = now + 150;
			vector position = grenade.GetOrigin();
			// The throw callback may still see the release transform. Wait for observed motion.
			if (!entry.m_bSampled && vector.Distance(position, entry.m_vReleasePosition) < 0.25)
				continue;
			ProjectileMoveComponent movement = ProjectileMoveComponent.Cast(grenade.FindComponent(ProjectileMoveComponent));
			vector velocity;
			if (movement)
				velocity = movement.GetVelocity();
			else if (grenade.GetPhysics())
				velocity = grenade.GetPhysics().GetVelocity();
			JsonSaveContext context = BeginRecord("projectile-sample");
			context.WriteValue("projectileId", entry.m_sId);
			WriteVector(context, "position", position);
			WriteVector(context, "velocity", velocity);
			CommitRecord(context);
			entry.m_bSampled = true;
		}
	}

	//------------------------------------------------------------------------------------------------
	void RecordShot(string type, int playerId, BaseWeaponComponent weapon, IEntity projectile, int eventSequence)
	{
		if (!m_bRunning || !projectile || !projectile.GetPrefabData())
			return;
		string actorId = EntityId(GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId));
		if (actorId.IsEmpty())
			return;
		JsonSaveContext context = BeginRecord(type);
		context.WriteValue("entity", actorId);
		context.WriteValue("projectileId", ProjectileId(projectile, true));
		string prefab;
		if (weapon && weapon.GetOwner() && weapon.GetOwner().GetPrefabData())
			prefab = weapon.GetOwner().GetPrefabData().GetPrefabName();
		context.WriteValue("weaponPrefab", prefab);
		context.WriteValue("projectilePrefab", projectile.GetPrefabData().GetPrefabName());
		WriteVector(context, "origin", projectile.GetOrigin());
		if (type == "grenade")
			context.WriteValue("originEvidence", "projectile-entity-at-throw");
		else
			context.WriteValue("originEvidence", "projectile-entity-at-shot");
		IEntity shooter = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
		BaseWeaponManagerComponent weapons;
		if (shooter)
			weapons = BaseWeaponManagerComponent.Cast(shooter.FindComponent(BaseWeaponManagerComponent));
		vector muzzleTransform[4];
		if (weapon && weapons && weapons.GetCurrentWeapon() == weapon && weapons.GetCurrentMuzzleTransform(muzzleTransform))
			WriteVector(context, "muzzlePosition", muzzleTransform[3]);
		vector velocity;
		ProjectileMoveComponent movement = ProjectileMoveComponent.Cast(projectile.FindComponent(ProjectileMoveComponent));
		if (movement)
			velocity = movement.GetVelocity();
		else if (projectile.GetPhysics())
			velocity = projectile.GetPhysics().GetVelocity();
		WriteVector(context, "velocity", velocity);
		context.WriteValue("sessionEventSequence", eventSequence);
		if (CommitRecord(context) <= 0 || type != "grenade" || m_aTrackedGrenades.Count() >= 64)
			return;
		GC_TelemetryProjectile entry = m_mProjectiles.Get(projectile.GetID());
		if (entry.m_fTrackUntil > 0)
			return;
		float now = Now();
		entry.m_vReleasePosition = projectile.GetOrigin();
		entry.m_fNextSample = now + 100;
		entry.m_fTrackUntil = now + 30000;
		m_aTrackedGrenades.Insert(entry);
		ScheduleTick(entry.m_fNextSample);
	}

	//------------------------------------------------------------------------------------------------
	void RecordDetonation(IEntity source, vector position, vector normal)
	{
		if (!m_bRunning)
			return;
		float blastRadius = m_ExplosionSize.Read(source);
		if (blastRadius < 0)
			return;
		// Damage containers may belong to independent warheads with no recorded shooter.
		string identity = ProjectileId(source, true);
		if (identity.IsEmpty())
			return;
		m_mProjectiles.Get(source.GetID()).m_bDetonated = true;
		JsonSaveContext context = BeginRecord("detonation");
		context.WriteValue("projectileId", identity);
		context.WriteValue("target", string.Empty);
		WriteVector(context, "position", position);
		WriteVector(context, "normal", normal);
		context.WriteValue("evidence", "engine-event");
		if (blastRadius > 0)
			context.WriteValue("blastRadiusM", blastRadius);
		CommitRecord(context);
	}

	//------------------------------------------------------------------------------------------------
	//! Each event is a contact, not a claim that the projectile stopped there.
	void RecordImpact(IEntity projectile, IEntity target, vector position, vector normal)
	{
		if (!m_bRunning)
			return;
		// Native rewind can report a contact before the character shot callback.
		// Allocate from the same identity map; a later shot reuses this exact ID.
		string projectileId = ProjectileId(projectile, true);
		if (projectileId.IsEmpty())
			return;
		string targetId = EntityId(target);
		JsonSaveContext context = BeginRecord("impact");
		context.WriteValue("projectileId", projectileId);
		context.WriteValue("target", targetId);
		WriteVector(context, "position", position);
		WriteVector(context, "normal", normal);
		context.WriteValue("evidence", "engine-event");
		CommitRecord(context);
	}

	//------------------------------------------------------------------------------------------------
	void RecordDamage(BaseDamageContext damage, IEntity victim, GC_SessionEvent entry)
	{
		if (!m_bRunning)
			return;
		GC_TelemetryActor victimActor = Track(victim, entry.m_sTargetKind == "player", entry.m_sTarget);
		if (!victimActor)
			return;
		string victimId = victimActor.GetId();
		if (victimId.IsEmpty())
			return;
		IEntity attacker;
		if (damage.instigator)
			attacker = damage.instigator.GetInstigatorEntity();
		string attackerId = EntityId(attacker);
		JsonSaveContext context = BeginRecord("damage");
		context.WriteValue("entity", victimId);
		context.WriteValue("attacker", attackerId);
		context.WriteValue("projectileId", ProjectileId(damage.damageSource, false));
		context.WriteValue("reportedDamage", damage.damageValue);
		int damageType = damage.damageType;
		context.WriteValue("damageType", damageType);
		WriteVector(context, "position", damage.hitPosition);
		context.WriteValue("sessionEventSequence", entry.m_iSequence);
		int sequence = CommitRecord(context);
		// Session logs own which hit survives bleed notifications and delayed death credit.
		if (sequence > 0 && m_Logs.GetLastMeaningfulDamage(victim) == entry)
			victimActor.RememberDamage(entry.m_iSequence, sequence);
	}

	//------------------------------------------------------------------------------------------------
	void RecordDeath(GC_SessionEvent entry, IEntity victim, IEntity killer)
	{
		if (!m_bRunning || (entry.m_sType != "death" && entry.m_sType != "kill" && entry.m_sType != "teamKill" && entry.m_sType != "aiKill"))
			return;
		GC_TelemetryActor victimActor = Track(victim, entry.m_sTargetKind == "player", entry.m_sTarget, true);
		if (!victimActor || victimActor.HasEnded())
			return;
		victimActor.Finish();
		string victimId = victimActor.GetId();
		string killerId;
		// Delayed statistical credit does not establish the current killer body.
		if (entry.m_sCreditSource != "lastPlayerDamage" && entry.m_sCreditSource != "lastDamage")
			killerId = EntityId(killer);
		if (victimId.IsEmpty())
			return;
		JsonSaveContext context = BeginRecord("death");
		context.WriteValue("entity", victimId);
		context.WriteValue("killer", killerId);
		context.WriteValue("damageSequence", victimActor.GetDamageSequence(entry.m_iDamageEventSequence));
		context.WriteValue("sessionEventSequence", entry.m_iSequence);
		string cause = entry.m_sDeathCause;
		if (cause.IsEmpty())
			cause = "unknown";
		context.WriteValue("cause", cause);
		WriteVector(context, "position", victim.GetOrigin());
		WriteVector(context, "anglesDegrees", victim.GetAngles());
		CommitRecord(context);
	}

	//------------------------------------------------------------------------------------------------
	protected void ScheduleTick(float deadline)
	{
		if (m_bInsideTick || m_bPublicationFailed || m_bSealed || (m_fScheduledAt >= 0 && m_fScheduledAt <= deadline))
			return;
		if (m_fScheduledAt >= 0)
			GetGame().GetCallqueue().Remove(Tick);
		m_fScheduledAt = Math.Max(0, deadline);
		GetGame().GetCallqueue().CallLater(Tick, Math.Max(1, Math.Ceil(deadline - Now())));
	}

	protected float NextWorkTime(float now)
	{
		if (NeedsFlush(now) || m_iPlayerCursor < m_aPlayers.Count() || m_iAgentCursor < m_aAgents.Count())
			return now;
		float deadline = Math.Min(m_fLastDiscovery + 1000, m_fLastAgentDiscovery + 1000);
		deadline = Math.Min(deadline, m_Map.NextSampleTime());
		if (m_iRecordCount > 0)
			deadline = Math.Min(deadline, m_fLastFlush + 5000);
		if (!m_aActors.IsEmpty())
			deadline = Math.Min(deadline, m_aActors[m_iCursor % m_aActors.Count()].NextSampleTime());
		foreach (GC_TelemetryProjectile grenade : m_aTrackedGrenades)
			deadline = Math.Min(deadline, grenade.m_fNextSample);
		return deadline;
	}

	protected void Tick()
	{
		m_fScheduledAt = -1;
		if (GC_SessionLogComponent.GetInstance() != m_Logs || !Replication.IsServer())
		{
			Close();
			return;
		}
		int started = System.GetTickCount();
		m_bInsideTick = true;
		float now = Now();
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (m_bRunning && (!mode || mode.GetState() != SCR_EGameModeState.GAME))
			Stop("mission-end");
		// Advance publication first, one bounded step. Remaining capture work
		// shares the same allowance rather than appending IO after an exhausted tick.
		int previousWriteMs = m_iWriteMs;
		bool flushing = NeedsFlush(now);
		if (flushing)
			Flush();
		int captureStarted = System.GetTickCount();
		// Round robin prevents a costly map/discovery stage from starving actors.
		// Native calls are indivisible: this is a cooperative, not hard, time limit.
		int currentStage = -1;
		for (int stage; stage < 5 && CanCapture(started, now); stage++)
		{
			currentStage = m_iCaptureStage;
			m_iCaptureStage = (m_iCaptureStage + 1) % 5;
			switch (currentStage)
			{
				case 0: m_Map.Sample(this, now, started); break;
				case 1: DiscoverPlayers(started, now); break;
				case 2: DiscoverAgents(started, now); break;
				case 3: SampleActors(started, now); break;
				case 4: SampleGrenades(started, now); break;
			}
		}
		int elapsed = System.GetTickCount(captureStarted);
		m_iSteps++;
		m_iCaptureMs += elapsed;
		m_iMaxCaptureMs = Math.Max(m_iMaxCaptureMs, elapsed);
		RecordTickTime(System.GetTickCount(started), now, elapsed, currentStage, flushing, m_iWriteMs - previousWriteMs);
		m_bInsideTick = false;
		ScheduleTick(NextWorkTime(now));
	}

	//------------------------------------------------------------------------------------------------
	protected bool NeedsFlush(float now)
	{
		return !m_sPending.IsEmpty() || BatchDue(now);
	}

	protected bool BatchDue(float now)
	{
		return !m_bRunning || m_iQueuedBytes >= 65536
			|| m_iRecordCount >= 384 || (m_iRecordCount > 0 && now - m_fLastFlush >= 5000);
	}

	protected bool CanCapture(int started, float now)
	{
		return m_bRunning && System.GetTickCount(started) < TICK_BUDGET_MS && !BatchDue(now);
	}

	// Capture timing covers the whole pass. Record the last stage reached
	// before the budget check ended the pass without timing individual actors.
	protected void RecordTickTime(int tickMs, float now, int captureMs, int lastStage, bool flushing, int writeMs)
	{
		m_iTickMs += tickMs;
		m_iMaxTickMs = Math.Max(m_iMaxTickMs, tickMs);
		if (tickMs < SLOW_TICK_MS)
			return;

		m_iSlowTicks++;
		if (now < m_fNextSlowLog)
			return;
		m_fNextSlowLog = now + SLOW_LOG_INTERVAL_MS;

		string stage = "none";
		switch (lastStage)
		{
			case 0: stage = "map"; break;
			case 1: stage = "player-discovery"; break;
			case 2: stage = "ai-discovery"; break;
			case 3: stage = "actors"; break;
			case 4: stage = "projectiles"; break;
		}
		Print(string.Format("GC | Telemetry slow tick | recording=%1 sessionMs=%2 tickMs=%3 captureMs=%4 lastCaptureStage=%5", m_sRecordingId, Math.Round(now), tickMs, captureMs, stage)
			+ string.Format(" flush=%1 writeMs=%2 actors=%3 queuedRecords=%4 queuedBytes=%5 slowTicks=%6", flushing, writeMs, m_aActors.Count(), m_iRecordCount, m_iQueuedBytes, m_iSlowTicks), LogLevel.WARNING);
	}

	//------------------------------------------------------------------------------------------------
	protected void DiscoverPlayers(int started, float now)
	{
		if (m_bRunning && now - m_fLastDiscovery >= 1000 && m_iPlayerCursor >= m_aPlayers.Count())
		{
			m_fLastDiscovery = now;
			m_aPlayers.Clear();
			GetGame().GetPlayerManager().GetPlayers(m_aPlayers);
			m_iPlayerCursor = 0;
		}
		for (int discovered; discovered < 8 && m_iPlayerCursor < m_aPlayers.Count() && CanCapture(started, now); discovered++)
			Track(GetGame().GetPlayerManager().GetPlayerControlledEntity(m_aPlayers[m_iPlayerCursor++]));
	}

	//------------------------------------------------------------------------------------------------
	protected void DiscoverAgents(int started, float now)
	{
		// Native AI registration includes stationary units; movement and combat
		// are not discovery signals. Drain a snapshot in bounded per-frame work.
		if (m_bRunning && now - m_fLastAgentDiscovery >= 1000 && m_iAgentCursor >= m_aAgents.Count())
		{
			m_fLastAgentDiscovery = now;
			m_aAgents.Clear();
			if (GetGame().GetAIWorld())
				GetGame().GetAIWorld().GetAIAgents(m_aAgents);
			m_iAgentCursor = 0;
		}
		for (int aiDiscovered; aiDiscovered < 8 && m_iAgentCursor < m_aAgents.Count() && CanCapture(started, now); aiDiscovered++)
		{
			AIAgent agent = m_aAgents[m_iAgentCursor++];
			if (agent)
				Track(agent.GetControlledEntity());
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void SampleActors(int started, float now)
	{
		int count = m_aActors.Count();
		for (int step; step < count && CanCapture(started, now); step++)
		{
			if (m_iCursor >= count)
				m_iCursor = 0;
			GC_TelemetryActor actor = m_aActors[m_iCursor];
			// Successful observations are ordered by this cursor. Wait for the
			// next due actor instead of scanning every actor on every frame.
			if (!actor.IsDue(now))
				break;
			actor.Sample();
			if (actor.HasEnded())
			{
				// Bounded tombstones preserve late death/damage attribution without
				// sampling corpses or admitting them again during player discovery.
				if (m_aRetired.Count() < 256)
					m_aRetired.Insert(actor);
				else
				{
					GC_TelemetryActor old = m_aRetired[m_iRetiredCursor];
					if (m_mActors.Get(old.GetNativeId()) == old)
						m_mActors.Remove(old.GetNativeId());
					m_aRetired[m_iRetiredCursor] = actor;
					m_iRetiredCursor = (m_iRetiredCursor + 1) % 256;
				}
				m_aActors.Remove(m_iCursor);
				count--;
			}
			else
				m_iCursor++;
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void Flush(bool drain = false)
	{
		if (m_bSealed || (m_sPending.IsEmpty() && m_bRunning && m_iRecordCount == 0))
			return;
		if (m_sPending.IsEmpty())
		{
			m_iFlushes++;
			JsonSaveContext context = new JsonSaveContext();
			// Match record timestamp precision, including a start and event in one tick.
			context.SetMaxDecimalPlaces(6);
			context.WriteValue("kind", "telemetry");
			context.WriteValue("schemaVersion", 2);
			context.WriteValue("missionId", m_Logs.GetSessionId());
			context.WriteValue("recordingId", m_sRecordingId);
			context.WriteValue("revision", m_iRevision);
			context.WriteValue("startedAt", m_Logs.GetSessionStartedAt());
			context.WriteValue("world", GetGame().GetWorldFile());
			context.WriteValue("gameVersion", GetGame().GetBuildVersion());
			context.WriteValue("assetManifestId", "native-resources:" + m_sRecordingId);
			context.WriteValue("clock", "session-world-ms");
			context.WriteValue("coordinates", "enfusion-world-metres");
			context.WriteValue("sampleHz", 5);
			context.WriteValue("firstSequence", m_iFirstSequence);
			context.WriteValue("fromMs", m_fFrom);
			context.WriteValue("untilMs", Now());
			bool closed = !m_bRunning;
			m_bPendingClosed = closed;
			context.WriteValue("closed", closed);
			// Existing schema-2 readers accept "disabled" for a deliberate capture stop.
			if (m_sStopReason == "server_empty" || m_sStopReason == "duration_limit")
			{
				context.WriteValue("stopReason", "disabled");
				context.WriteValue("captureStopReason", m_sStopReason);
			}
			else
				context.WriteValue("stopReason", m_sStopReason);
			context.WriteValue("droppedRecords", m_iDropped);
			if (m_iRevision == 0)
				WriteRoster(context);
			context.StartObject("coverage");
			context.WriteValue("actors", "players-and-ai");
			context.WriteValue("map", "server-faction-snapshots-1s");
			context.WriteValue("pose", "inferred");
			context.WriteValue("voice", "client-capture-500ms-timeout");
			bool captured = true;
			context.WriteValue("shots", captured);
			context.WriteValue("impacts", captured);
			context.WriteValue("impactScope", "projectiles-inheriting-stock-bullet-base");
			context.WriteValue("damage", captured);
			context.WriteValue("grenades", captured);
			context.WriteValue("vehicles", captured);
			context.WriteValue("gear", captured);
			context.EndObject();
			m_sPending = context.SaveToString();
			// Freeze the publication payload. Event callbacks can keep recording
			// into the next bounded batch while this one is written and verified.
			m_sPendingRecords = "[" + string.Join(",", m_aColdRecords, false) + "]";
			m_PendingBinary = m_Binary;
			m_aColdRecords.Clear();
			m_iRecordCount = 0;
			m_iQueuedBytes = 0;
			m_Binary = new GC_TelemetryBinaryBatch();
			m_iFirstSequence = m_iSequence + 1;
			m_fFrom = Now();
			m_fLastFlush = m_fFrom;
			if (!drain)
				return;
		}
		int started = System.GetTickCount();
		string path = string.Format("%1/%2-telemetry-%3.l2t", OUTBOX, m_sRecordingId, m_iRevision);
		int result;
		if (m_bPendingVerified)
			result = 1;
		else if (drain)
		{
			if (m_PendingBinary.SaveVerified(path, m_sPending, m_sPendingRecords))
				result = 1;
			else
				result = -1;
		}
		else
			result = m_PendingBinary.SaveVerifiedSlice(path, m_sPending, m_sPendingRecords, started, TICK_BUDGET_MS);
		// A native file call can exhaust the budget on its own. Publish the
		// marker on the next callback if readback used the remaining time.
		if (result > 0 && !m_bPendingVerified && !drain && System.GetTickCount(started) >= TICK_BUDGET_MS)
		{
			m_bPendingVerified = true;
			result = 0;
		}
		bool saved = result > 0 && GC_StatsOutbox.WriteReady(path + ".ready");
		int elapsed = System.GetTickCount(started);
		m_iWriteMs += elapsed;
		m_iMaxWriteMs = Math.Max(m_iMaxWriteMs, elapsed);
		if (result == 0)
			return;
		m_bPendingVerified = false;
		if (!saved)
		{
			m_bPublicationFailed = true;
			Stop("storage-error");
			GetGame().GetCallqueue().Remove(Tick);
			Print("GC | Telemetry | publication failed; retained pending payload; " + Report(), LogLevel.ERROR);
			return;
		}
		m_fBytes += 24 + m_sPending.Length() + m_sPendingRecords.Length() + m_PendingBinary.GetNumericBytes();
		m_iRevision++;
		m_sPending = string.Empty;
		m_sPendingRecords = string.Empty;
		m_PendingBinary = null;
		if (m_bPendingClosed)
		{
			m_bSealed = true;
			GetGame().GetCallqueue().Remove(Tick);
			Print("GC | Telemetry | " + Report());
		}
		else if (m_fBytes >= m_fByteLimit)
			Stop("overflow");
	}
	//------------------------------------------------------------------------------------------------
	void ~GC_TelemetryRecorder()
	{
		if (GetGame())
			GetGame().GetCallqueue().Remove(Tick);
	}
}

//! Weak entity reference prevents native-ID reuse from linking different projectiles.
class GC_TelemetryProjectile
{
	IEntity m_Entity;
	EntityID m_NativeId;
	string m_sId;
	vector m_vReleasePosition;
	float m_fNextSample;
	float m_fTrackUntil;
	bool m_bSampled;
	bool m_bDetonated;
}
