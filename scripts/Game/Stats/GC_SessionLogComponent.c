class GC_SessionLogComponentClass : SCR_BaseGameModeComponentClass
{
}

//! Bounded current-session view plus permanent, append-only server batches.
class GC_SessionLogComponent : SCR_BaseGameModeComponent
{
	protected ref GC_MissionHistory m_History;
	protected ref GC_TelemetryRecorder m_Telemetry;
	protected bool m_bTelemetryEnabled = true;
	protected int m_iEmptySince;
	protected bool m_bObservedEmpty;
	static const int EMPTY_REPLAY_GRACE_MS = 120000;
	protected bool m_bResumeAfterEmpty;
	protected float m_fPreviousSegmentBytes;
	static const int DEFAULT_REPLAY_MIB = 2048;
	static const int DETAIL_LIMIT_SECONDS = 10800;
	protected int m_iTelemetryQuotaMiB = DEFAULT_REPLAY_MIB;
	protected int m_iGameStartedAt;
	[RplProp()]
	protected bool m_bDetailExpired;
	protected string m_sSessionId;
	protected int m_iStartedAt;
	protected float m_fStarted;
	protected int m_iSequence;
	protected int m_iSpectatorRevision;
	protected ref map<string, ref GC_SessionEvent> m_mLastDamage = new map<string, ref GC_SessionEvent>();
	protected ref GC_SpectatorEventBuffer m_SpectatorEvents = new GC_SpectatorEventBuffer(4096);
	protected ref map<string, ref GC_SpectatorEventBuffer> m_mPersonalEvents = new map<string, ref GC_SpectatorEventBuffer>();
	protected bool m_bSpectatorUpdateQueued;
	ref ScriptInvoker m_OnSpectatorCombat = new ScriptInvoker();
	//! Server only: each recorded death after its credit is settled.
	ref ScriptInvoker m_OnDeathRecorded = new ScriptInvoker();
	protected int m_iRevision;
	protected int m_iDropped;
	protected int m_iQueuedCount;
	protected bool m_bWriteFailure;
	protected bool m_bPublishScheduled;
	protected bool m_bWaitingForBatch;
	protected bool m_bPromptBatch;
	protected ref GC_StatsOutbox m_Pending;
	protected int m_iPublicationFrame = -1;
	protected bool m_bClosed;
	protected bool m_bPendingClosed;
	//! Only the tail is mutable. A published batch releases its own records
	//! without shifting every event that arrived behind it.
	protected ref array<ref array<ref GC_SessionEvent>> m_aQueued = {};
	protected ref array<ref GC_SessionEvent> m_aTail;
	protected ref array<ref GC_SessionEvent> m_aStartupAdmin = {};
	static const int MAX_QUEUED = 8192;
	static const int BATCH_SIZE = 256;
	protected static const int BATCH_DELAY_MS = 3000;
	static const string OUTBOX = "$profile:Lobby2SessionLogs";

	//------------------------------------------------------------------------------------------------
	static GC_SessionLogComponent GetInstance()
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!mode || !mode.IsCollectionEnabled())
			return null;
		return GC_SessionLogComponent.Cast(mode.FindComponent(GC_SessionLogComponent));
	}

	//------------------------------------------------------------------------------------------------
	string GetSessionId()
	{
		return m_sSessionId;
	}

	//------------------------------------------------------------------------------------------------
	float GetSessionMilliseconds()
	{
		return Math.Max(0, GetGame().GetWorld().GetWorldTime() - m_fStarted * 1000);
	}

	//------------------------------------------------------------------------------------------------
	int GetSessionStartedAt()
	{
		return m_iStartedAt;
	}

	//------------------------------------------------------------------------------------------------
	string GetTelemetryReport()
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (mode && !mode.IsPlaybackTelemetryEnabled())
			return "Telemetry disabled by startup collection settings.";
		if (m_bDetailExpired)
			return "Detailed collection stopped at the three-hour gameplay limit.";
		if (m_Telemetry)
			return m_Telemetry.Report();
		if (m_bTelemetryEnabled && !m_bClosed)
			return "Telemetry armed; waiting for gameplay with a connected player.";
		return "Telemetry disabled; no recording created.";
	}

	//------------------------------------------------------------------------------------------------
	void ObserveVoice(int playerId, IEntity body, int mask)
	{
		if (Replication.IsServer() && GetInstance() == this && m_Telemetry)
			m_Telemetry.ObserveVoice(playerId, body, mask);
	}

	//------------------------------------------------------------------------------------------------
	//! Authority entry point; callers must supply the authenticated requesting player.
	bool SetTelemetry(int requester, bool enabled, int quotaMiB = DEFAULT_REPLAY_MIB)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager || !manager.AuthorizeAdminAction(requester, "telemetry", enabled.ToString()))
			return false;
		if (GetInstance() != this || m_bClosed || m_sSessionId.IsEmpty() || quotaMiB < 64 || quotaMiB > 8192)
		{
			GC_AdminActionLogger.Log(requester, "telemetry", enabled.ToString(), "rejected-inactive-session");
			return false;
		}
		if (enabled)
		{
			if (m_bDetailExpired)
			{
				GC_AdminActionLogger.Log(requester, "telemetry", enabled.ToString(), "rejected-duration-limit");
				return false;
			}
			if (!GC_LobbyGameMode.GetGameMode().IsPlaybackTelemetryEnabled())
			{
				GC_AdminActionLogger.Log(requester, "telemetry", enabled.ToString(), "rejected-startup-settings");
				return false;
			}
			if (GC_LobbyGameMode.GetGameMode().GetState() == SCR_EGameModeState.POSTGAME)
			{
				GC_AdminActionLogger.Log(requester, "telemetry", enabled.ToString(), "rejected-postgame");
				return false;
			}
			if (m_Telemetry && !m_Telemetry.IsSealed())
			{
				GC_AdminActionLogger.Log(requester, "telemetry", enabled.ToString(), "rejected-unsealed-recording");
				return false;
			}
			m_bTelemetryEnabled = true;
			m_iTelemetryQuotaMiB = quotaMiB;
			if (m_Telemetry)
				m_fPreviousSegmentBytes += m_Telemetry.GetWrittenBytes();
			m_Telemetry = null;
			m_bResumeAfterEmpty = false;
			StartTelemetry();
		}
		else
		{
			m_bTelemetryEnabled = false;
			if (m_Telemetry)
				m_Telemetry.Stop("disabled");
		}
		GC_AdminActionLogger.Log(requester, "telemetry", enabled.ToString(), "accepted");
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void StartTelemetry()
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!Replication.IsServer() || GetInstance() != this || !mode || mode.GetState() != SCR_EGameModeState.GAME
			|| !mode.IsPlaybackTelemetryEnabled() || !m_bTelemetryEnabled || m_bDetailExpired || m_bClosed || m_sSessionId.IsEmpty() || (m_Telemetry && !m_Telemetry.IsSealed()))
			return;
		if (GetGame().GetPlayerManager().GetPlayerCount() == 0)
			return;
		bool resuming = m_bResumeAfterEmpty;
		if (resuming && m_Telemetry)
			m_fPreviousSegmentBytes += m_Telemetry.GetWrittenBytes();
		m_bResumeAfterEmpty = false;
		float remaining = m_iTelemetryQuotaMiB * 1048576.0 - m_fPreviousSegmentBytes;
		if (remaining <= 0)
			return;
		m_bObservedEmpty = false;
		m_Telemetry = new GC_TelemetryRecorder();
		m_Telemetry.Start(this, m_iTelemetryQuotaMiB, m_fPreviousSegmentBytes);
		if (resuming && m_Telemetry.IsRunning())
		{
			GC_SessionEvent resumed = CreateEvent("session", 0, 0);
			resumed.m_sDetail = "Replay resumed after server was empty";
			Record(resumed);
		}
	}

	//------------------------------------------------------------------------------------------------
	override void OnGameModeStart()
	{
		super.OnGameModeStart();
		StartTelemetry();
	}

	//------------------------------------------------------------------------------------------------
	override void OnWorldPostProcess(World world)
	{
		super.OnWorldPostProcess(world);
		if (!Replication.IsServer() || GetInstance() != this || !m_sSessionId.IsEmpty())
			return;
		m_sSessionId = PersistenceIdUtils.Generate();
		m_iStartedAt = System.GetUnixTime();
		m_fStarted = world.GetWorldTime() * 0.001;
		m_History = new GC_MissionHistory();
		if (!m_History.Start(m_sSessionId))
		{
			Print("GC | Mission history | unavailable: cannot read/create profile server identity", LogLevel.ERROR);
			m_History = null;
		}
		UpdateDetailWindow();
		FileIO.MakeDirectory(OUTBOX);
		GC_SessionEvent entry = CreateEvent("session", 0, 0);
		entry.m_sDetail = "Session opened";
		Record(entry);
		foreach (GC_SessionEvent startup : m_aStartupAdmin)
			Record(startup);
		m_aStartupAdmin.Clear();
		// Registration and game-mode start also check this. Session identity can
		// become ready last when a player is already connected.
		GC_MissionStatsComponent stats = GC_MissionStatsComponent.GetInstance();
		if (stats)
			stats.StartForPlayers();
		GetGame().GetCallqueue().CallLater(Tick, 1000, true);
		StartTelemetry();
	}

	//------------------------------------------------------------------------------------------------
	GC_SessionEvent CreateEvent(string type, int actorId, int targetId)
	{
		return GC_AdminLog.CreateEvent(type, actorId, targetId);
	}

	//------------------------------------------------------------------------------------------------
	//! Snapshot event-time identity and world origins before entities can move or disappear.
	int RecordDamage(BaseDamageContext context, IEntity victim, GC_MissionStatsComponent stats, GC_StatsPlayer player = null, out string weapon = "")
	{
		int actorId;
		IEntity actor;
		InstigatorType instigatorType = InstigatorType.INSTIGATOR_NONE;
		if (context.instigator)
		{
			actorId = context.instigator.GetInstigatorPlayerID();
			actor = context.instigator.GetInstigatorEntity();
			instigatorType = context.instigator.GetInstigatorType();
		}
		GC_SessionEvent entry = CreateEvent("damage", actorId, 0);
		entry.m_sTargetKind = "ai";
		entry.m_sTargetName = "AI";
		entry.m_sTarget = "ai:" + victim.GetID().ToString();
		if (player)
		{
			entry.m_sTargetKind = "player";
			entry.m_sTargetName = player.m_sName;
			entry.m_sTarget = player.m_sIdentity;
		}
		entry.m_sTargetEntity = victim.GetID().ToString();
		vector targetPosition = victim.GetOrigin();
		entry.m_aTargetPosition = {targetPosition[0], targetPosition[1], targetPosition[2]};
		if (victim.GetPrefabData())
			entry.m_sTargetPrefab = victim.GetPrefabData().GetPrefabName();
		entry.m_sActorKind = "other";
		if (instigatorType == InstigatorType.INSTIGATOR_AI)
		{
			entry.m_sActorKind = "ai";
			entry.m_sActorName = "AI";
			if (actor)
				entry.m_sActor = "ai:" + actor.GetID().ToString();
		}
		else if (actorId > 0 && instigatorType != InstigatorType.INSTIGATOR_GM)
			entry.m_sActorKind = "player";
		if (actor)
		{
			entry.m_sActorEntity = actor.GetID().ToString();
			vector actorPosition = actor.GetOrigin();
			entry.m_aActorPosition = {actorPosition[0], actorPosition[1], actorPosition[2]};
			entry.m_fDistance = vector.Distance(actorPosition, targetPosition);
			if (actor.GetPrefabData())
				entry.m_sActorPrefab = actor.GetPrefabData().GetPrefabName();
		}
		entry.m_sActorFaction = EventFaction(actor);
		entry.m_sTargetFaction = EventFaction(victim);
		// Native death classification only accepts AI, player and GM instigators.
		// Environmental damage still records the hit and any available source details.
		entry.m_iRelation = SCR_ECharacterDeathStatusRelations.OTHER_DEATH;
		if (instigatorType == InstigatorType.INSTIGATOR_AI || instigatorType == InstigatorType.INSTIGATOR_PLAYER
			|| instigatorType == InstigatorType.INSTIGATOR_GM)
		{
			int victimId = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(victim);
			SCR_InstigatorContextData relation = new SCR_InstigatorContextData(victimId, victim, actor, context.instigator);
			entry.m_iRelation = relation.GetVictimKillerRelation();
		}
		Faction sourceFaction = GetGame().GetFactionManager().GetFactionByKey(entry.m_sActorFaction);
		Faction targetFaction = GetGame().GetFactionManager().GetFactionByKey(entry.m_sTargetFaction);
		entry.m_bFriendly = sourceFaction && targetFaction && sourceFaction.IsFactionFriendly(targetFaction);
		entry.m_fDamage = context.damageValue;
		entry.m_iDamageType = context.damageType;
		if (context.damageType == EDamageType.KINETIC && context.damageValue > 0)
			entry.m_sHitRegion = HitRegion(SCR_CharacterHitZone.Cast(context.struckHitZone));
		weapon = stats.GetProjectileWeapon(context.damageSource, entry.m_sProjectile);
		entry.m_sWeapon = weapon;
		Record(entry);
		if (entry.m_iSequence > 0)
			stats.RecordImpact(victim, player, actorId, entry, context);
		if (m_Telemetry && entry.m_iSequence > 0)
			m_Telemetry.RecordDamage(context, victim, entry);
		return entry.m_iSequence;
	}

	//------------------------------------------------------------------------------------------------
	//! Anatomical evidence belongs to the damage event. A delayed credit or
	//! later death linked to this sequence is not necessarily a fatal headshot.
	protected string HitRegion(SCR_CharacterHitZone zone)
	{
		if (!zone)
			return string.Empty;
		switch (zone.GetHitZoneGroup())
		{
			case ECharacterHitZoneGroup.HEAD: return "head";
			case ECharacterHitZoneGroup.UPPERTORSO: return "upperTorso";
			case ECharacterHitZoneGroup.LOWERTORSO: return "lowerTorso";
			case ECharacterHitZoneGroup.LEFTARM: return "leftArm";
			case ECharacterHitZoneGroup.RIGHTARM: return "rightArm";
			case ECharacterHitZoneGroup.LEFTLEG: return "leftLeg";
			case ECharacterHitZoneGroup.RIGHTLEG: return "rightLeg";
		}
		return string.Empty;
	}

	//------------------------------------------------------------------------------------------------
	//! Every accepted callback gets its own sequence, even within the same engine tick.
	void Record(GC_SessionEvent entry)
	{
		if (!entry || !Replication.IsServer() || GetInstance() != this || m_bClosed)
			return;
		if (m_sSessionId.IsEmpty())
		{
			if (entry.m_sType == "admin")
			{
				if (m_aStartupAdmin.Count() < BATCH_SIZE)
					m_aStartupAdmin.Insert(entry);
				else
					m_iDropped++;
			}
			return;
		}
		bool combat = IsSpectatorCombat(entry);
		if (combat && GetGame().GetPlayerManager().GetPlayerCount() == 0)
			return;
		entry.m_iSequence = ++m_iSequence;
		entry.m_fSeconds = Math.Max(0, GetGame().GetWorld().GetWorldTime() * 0.001 - m_fStarted);
		if (combat)
		{
			RememberDamage(entry);
			m_iSpectatorRevision = entry.m_iSequence;
			m_SpectatorEvents.Insert(entry);
			if (entry.m_sActorKind == "player")
				RetainPersonalEvent(entry.m_sActor, entry);
			if (entry.m_sTargetKind == "player" && entry.m_sTarget != entry.m_sActor)
				RetainPersonalEvent(entry.m_sTarget, entry);
			if (!m_bSpectatorUpdateQueued)
			{
				m_bSpectatorUpdateQueued = true;
				GetGame().GetCallqueue().CallLater(PublishSpectatorCombat, 1000);
			}
		}
		GC_AdminLog recent = GC_AdminLog.Current();
		if (recent)
			recent.Retain(entry);
		// Keep live spectator and admin feeds independent of disk capture.
		if (m_bDetailExpired && combat)
			return;
		if (m_iQueuedCount < MAX_QUEUED)
		{
			if (!m_aTail || m_aTail.Count() == BATCH_SIZE)
			{
				m_aTail = {};
				m_aTail.Reserve(BATCH_SIZE);
				m_aQueued.Insert(m_aTail);
			}
			m_aTail.Insert(entry);
			m_iQueuedCount++;
			if (entry.m_sType != "shot" && entry.m_sType != "grenade" && entry.m_sType != "damage")
				m_bPromptBatch = true;
			if (!m_bPublishScheduled)
				ScheduleBatch();
			else if (m_bWaitingForBatch && (m_bPromptBatch || m_iQueuedCount == BATCH_SIZE))
				PublishSoon();
		}
		else
		{
			if (m_iDropped == 0)
				Print("GC | Session logs | persistence queue full; history incomplete", LogLevel.ERROR);
			m_iDropped++;
		}
	}

	//------------------------------------------------------------------------------------------------
	//! One immutable hit per living victim, independent of the presentation ring's eviction.
	protected void RememberDamage(GC_SessionEvent hit)
	{
		if (hit.m_sType != "damage" || hit.m_sTargetEntity.IsEmpty() || hit.m_fDamage <= 0
			|| hit.m_iDamageType == EDamageType.BLEEDING || hit.m_iDamageType == EDamageType.TRUE
			|| hit.m_iDamageType == EDamageType.HEALING || hit.m_iDamageType == EDamageType.REGENERATION
			|| (hit.m_sActorKind != "player" && hit.m_sActorKind != "ai") || hit.m_sActor.IsEmpty()
			|| hit.m_sActorEntity == hit.m_sTargetEntity || hit.m_sActor == hit.m_sTarget)
			return;
		if (!m_mLastDamage.Contains(hit.m_sTargetEntity) && m_mLastDamage.Count() >= 16384)
		{
			GC_MissionStatsComponent stats = GC_MissionStatsComponent.GetInstance();
			if (stats)
				stats.MarkIncomplete();
			return;
		}
		m_mLastDamage.Set(hit.m_sTargetEntity, hit);
	}

	//------------------------------------------------------------------------------------------------
	GC_SessionEvent GetLastMeaningfulDamage(IEntity victim)
	{
		if (!victim)
			return null;
		return m_mLastDamage.Get(victim.GetID().ToString());
	}

	//------------------------------------------------------------------------------------------------
	void ForgetDamage(IEntity victim)
	{
		if (victim)
			m_mLastDamage.Remove(victim.GetID().ToString());
	}

	//------------------------------------------------------------------------------------------------
	void ClearDamageCredit()
	{
		m_mLastDamage.Clear();
	}

	//------------------------------------------------------------------------------------------------
	protected string EventFaction(IEntity entity)
	{
		if (!entity)
			return string.Empty;
		FactionAffiliationComponent affiliation = FactionAffiliationComponent.Cast(entity.FindComponent(FactionAffiliationComponent));
		if (!affiliation || !affiliation.GetAffiliatedFaction())
			return string.Empty;
		return affiliation.GetAffiliatedFaction().GetFactionKey();
	}

	//------------------------------------------------------------------------------------------------
	void RecordDeath(GC_SessionEvent entry, IEntity victim, IEntity killer)
	{
		entry.m_sTargetFaction = EventFaction(victim);
		if (entry.m_sCreditSource != "lastPlayerDamage" && entry.m_sCreditSource != "lastDamage")
			entry.m_sActorFaction = EventFaction(killer);
		if (victim)
		{
			vector position = victim.GetOrigin();
			entry.m_aTargetPosition = {position[0], position[1], position[2]};
		}
		if (killer && entry.m_sCreditSource != "lastPlayerDamage" && entry.m_sCreditSource != "lastDamage")
		{
			vector origin = killer.GetOrigin();
			entry.m_aActorPosition = {origin[0], origin[1], origin[2]};
		}
		Record(entry);
		ForgetDamage(victim);
		if (m_Telemetry && entry.m_iSequence > 0)
			m_Telemetry.RecordDeath(entry, victim, killer);
		m_OnDeathRecorded.Invoke(entry);
	}

	//------------------------------------------------------------------------------------------------
	void RecordProjectileImpact(IEntity projectile, IEntity target, vector position, vector normal)
	{
		if (GetInstance() != this || !Replication.IsServer() || m_bClosed || !m_Telemetry)
			return;
		m_Telemetry.RecordImpact(projectile, target, position, normal);
	}

	//------------------------------------------------------------------------------------------------
	void RecordExplosion(IEntity source, vector position, vector normal)
	{
		if (GetInstance() != this || !Replication.IsServer() || m_bClosed || !m_Telemetry)
			return;
		m_Telemetry.RecordDetonation(source, position, normal);
	}

	//------------------------------------------------------------------------------------------------
	void RecordShot(notnull GC_SessionEvent entry, int playerId, BaseWeaponComponent weapon, IEntity projectile)
	{
		if (m_bDetailExpired)
			return;
		Record(entry);
		if (m_Telemetry && entry.m_iSequence > 0)
			m_Telemetry.RecordShot(entry, playerId, weapon, projectile);
	}

	//------------------------------------------------------------------------------------------------
	bool IsDetailExpired()
	{
		return m_bDetailExpired;
	}

	//------------------------------------------------------------------------------------------------
	//! Count elapsed time across empty-server pauses and replay segment changes.
	protected void UpdateDetailWindow()
	{
		if (m_bDetailExpired || m_bClosed || GC_LobbyGameMode.GetGameMode().GetState() != SCR_EGameModeState.GAME)
			return;
		int now = System.GetUnixTime();
		if (m_iGameStartedAt == 0)
			m_iGameStartedAt = now;
		if (now - m_iGameStartedAt < DETAIL_LIMIT_SECONDS)
			return;

		m_bDetailExpired = true;
		Replication.BumpMe();
		m_bResumeAfterEmpty = false;
		if (m_Telemetry)
			m_Telemetry.Stop("duration_limit");
		GC_MissionStatsComponent stats = GC_MissionStatsComponent.GetInstance();
		if (stats)
			stats.FreezeDetails();
		if (m_History)
			m_History.FreezeDetails(DETAIL_LIMIT_SECONDS);
		GC_SessionEvent entry = CreateEvent("session", 0, 0);
		entry.m_sDetail = "Detailed collection stopped after three hours in GAME";
		Record(entry);
	}

	//------------------------------------------------------------------------------------------------
	protected void Tick()
	{
		if (GetInstance() != this || !Replication.IsServer() || m_bClosed)
			return;
		UpdateDetailWindow();
		if (m_bDetailExpired)
		{
			if (m_Telemetry && m_Telemetry.IsSealed())
				m_Telemetry = null;
			if (m_History)
				m_History.Tick();
			return;
		}
		int players = GetGame().GetPlayerManager().GetPlayerCount();
		if (players == 0 && !m_bObservedEmpty)
		{
			m_iEmptySince = System.GetTickCount();
			m_bObservedEmpty = true;
		}
		if (m_bObservedEmpty && m_Telemetry && m_Telemetry.IsRunning()
			&& System.GetTickCount(m_iEmptySince) >= EMPTY_REPLAY_GRACE_MS)
		{
			m_Telemetry.Stop("server_empty");
			m_bResumeAfterEmpty = true;
			GC_SessionEvent paused = CreateEvent("session", 0, 0);
			paused.m_sDetail = "Replay paused after server was empty for two minutes";
			Record(paused);
		}
		if (players > 0)
		{
			m_bObservedEmpty = false;
			if (!m_Telemetry || m_bResumeAfterEmpty)
				StartTelemetry();
		}
		if (m_History)
			m_History.Tick();
	}

	//------------------------------------------------------------------------------------------------
	//! Stagger coincident player, history and event I/O. Each step yields
	//! at most once so a busy stream cannot starve another one.
	bool ReservePublicationFrame(bool yielded)
	{
		int frame = GetGame().GetWorld().GetFrameNumber();
		if (frame == m_iPublicationFrame && !yielded)
			return false;
		m_iPublicationFrame = frame;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Coalesce fire and hit events. Preserve prompt session and admin
	//! delivery, including events arriving behind an immutable publication.
	protected void ScheduleBatch()
	{
		if (m_Pending || m_iQueuedCount >= BATCH_SIZE)
			SchedulePublication(1);
		else if (m_bPromptBatch)
			SchedulePublication(1000);
		else
			SchedulePublication(BATCH_DELAY_MS, true);
	}

	protected void PublishSoon()
	{
		GetGame().GetCallqueue().Remove(PublishQueued);
		SchedulePublication(1);
	}

	protected void SchedulePublication(int delay, bool waiting = false)
	{
		m_bPublishScheduled = true;
		m_bWaitingForBatch = waiting;
		GetGame().GetCallqueue().CallLater(PublishQueued, delay);
	}

	protected void PublishQueued()
	{
		m_bPublishScheduled = false;
		m_bWaitingForBatch = false;
		if (m_bClosed || !Replication.IsServer() || GetInstance() != this)
			return;
		bool advanced = Flush(false);
		if (m_aQueued.IsEmpty())
			return;
		if (advanced)
			ScheduleBatch();
		else
			SchedulePublication(1000);
	}

	//! Retry the identical payload until published; new callbacks remain queued behind it.
	protected bool Flush(bool drain)
	{
		if (!m_Pending)
		{
			array<ref GC_SessionEvent> batch;
			int count;
			if (!m_aQueued.IsEmpty())
			{
				batch = m_aQueued[0];
				count = batch.Count();
			}
			JsonSaveContext context = new JsonSaveContext();
			context.WriteValue("kind", "sessionEvents");
			context.WriteValue("schemaVersion", 1);
			context.WriteValue("sessionId", m_sSessionId);
			context.WriteValue("world", GetGame().GetWorldFile());
			context.WriteValue("startedAt", m_iStartedAt);
			context.WriteValue("revision", m_iRevision);
			bool closed = m_bClosed && count == m_iQueuedCount;
			m_bPendingClosed = closed;
			context.WriteValue("closed", closed);
			context.WriteValue("droppedRecords", m_iDropped);
			context.StartArray("events", count);
			for (int i; i < count; i++)
			{
				context.StartObject();
				batch[i].Write(context);
				context.EndObject();
			}
			context.EndArray();
			m_Pending = GC_StatsOutbox.Freeze(context);
			if (!m_Pending)
				return false;
			// A partial batch also freezes here, including across write retries.
			if (batch == m_aTail)
			{
				m_aTail = null;
				m_bPromptBatch = false;
			}
		}
		string path = string.Format("%1/%2-events-%3.json", OUTBOX, m_sSessionId, m_iRevision);
		GC_EStatsPublication result = m_Pending.PublishPending(path, !drain);
		if (result == GC_EStatsPublication.PENDING)
			return true;
		if (result == GC_EStatsPublication.FAILED)
		{
			if (!m_bWriteFailure)
				PrintFormat("GC | Session logs | write failed path=%1; pending records retained", path, level: LogLevel.ERROR);
			m_bWriteFailure = true;
			return false;
		}
		m_bWriteFailure = false;
		m_iRevision++;
		DrainPublishedEvents();
		m_Pending = null;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Only batch references move, at most 32 even with a pending partial batch.
	protected void DrainPublishedEvents()
	{
		if (m_aQueued.IsEmpty())
			return;
		m_iQueuedCount -= m_aQueued[0].Count();
		m_aQueued.RemoveOrdered(0);
	}

	//------------------------------------------------------------------------------------------------
	//! Display elapsed mission time with optional milliseconds; hours appear only when needed.
	static string FormatEventTime(float seconds, bool precise = true)
	{
		seconds = Math.Max(0, seconds);
		int wholeSeconds = Math.Floor(seconds);
		int milliseconds = Math.Round((seconds - wholeSeconds) * 1000);
		if (precise && milliseconds == 1000)
		{
			wholeSeconds++;
			milliseconds = 0;
		}
		int hours = wholeSeconds / 3600;
		int minutes = (wholeSeconds / 60) % 60;
		int remainder = wholeSeconds % 60;
		string minuteText = minutes.ToString();
		string secondText = remainder.ToString();
		string millisecondText = milliseconds.ToString();
		if (minutes < 10)
			minuteText = "0" + minuteText;
		if (remainder < 10)
			secondText = "0" + secondText;
		if (milliseconds < 100)
			millisecondText = "0" + millisecondText;
		if (milliseconds < 10)
			millisecondText = "0" + millisecondText;
		string result = minuteText + ":" + secondText;
		if (precise)
			result += ":" + millisecondText;
		if (hours == 0)
			return result;
		string hourText = hours.ToString();
		if (hours < 10)
			hourText = "0" + hourText;
		return hourText + ":" + result;
	}

	//------------------------------------------------------------------------------------------------
	//! Server-filtered bounded page. Cursor excludes that sequence and all newer records.
	void ReadPage(int requester, string query, string type, int before, out array<string> rows, out int next, out string status, bool includePreview = false)
	{
		rows = {};
		next = 0;
		status = "Access denied.";
		GC_AdminLog recent = GC_AdminLog.Current();
		if (GetInstance() != this || !recent)
			return;
		recent.ReadPage(requester, query, type, before, rows, next, status, includePreview);
		if (m_iDropped > 0 || m_bWriteFailure)
			status += " Server log storage is incomplete or delayed.";
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsSpectatorCombat(GC_SessionEvent entry)
	{
		return entry && (entry.m_sType == "damage" || entry.m_sType == "kill" || entry.m_sType == "teamKill" || entry.m_sType == "aiKill" || entry.m_sType == "death");
	}

	//------------------------------------------------------------------------------------------------
	protected void RetainPersonalEvent(string identity, GC_SessionEvent entry)
	{
		if (identity.IsEmpty())
			return;
		GC_SpectatorEventBuffer history;
		if (!m_mPersonalEvents.Find(identity, history))
		{
			history = new GC_SpectatorEventBuffer(256);
			m_mPersonalEvents.Set(identity, history);
		}
		history.Insert(entry);
	}

	//------------------------------------------------------------------------------------------------
	protected void PublishSpectatorCombat()
	{
		m_bSpectatorUpdateQueued = false;
		if (Replication.IsServer() && GetInstance() == this && !m_bClosed)
			m_OnSpectatorCombat.Invoke();
	}

	int GetSpectatorRevision()
	{
		return m_iSpectatorRevision;
	}

	//------------------------------------------------------------------------------------------------
	//! Spectator-only combat projection. Never exposes identities or administrative events.
	void ReadSpectatorPage(int requester, bool everyone, int before, out array<string> rows, out int next, out string status, out int revision, out bool unchanged, int knownRevision = -1, int subject = 0)
	{
		rows = {};
		next = 0;
		revision = -1;
		unchanged = false;
		status = "Spectator access required.";
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager || manager.SpectatesTeammatesOnly())
			return;
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(requester));
		if (!Replication.IsServer() || GetInstance() != this || !controller || controller.GetLobbyPlayerState() != GC_ELobbyPlayerState.SPECTATOR)
			return;
		string identity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(requester);
		if (identity.IsEmpty() || before < 0)
		{
			status = "Player identity or cursor unavailable.";
			return;
		}
		status = string.Empty;
		revision = m_iSpectatorRevision;
		if (everyone && before == 0 && knownRevision == revision)
		{
			unchanged = true;
			return;
		}
		GC_SpectatorEventBuffer buffer = m_SpectatorEvents;
		string subjectIdentity = identity;
		if (subject > 0)
			subjectIdentity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(subject);
		if (!everyone && !m_mPersonalEvents.Find(subjectIdentity, buffer))
		{
			status = "No events";
			return;
		}
		int count = buffer.Count();
		buffer.UpdateIndex();
		int matched;
		for (int offset; offset < count; offset++)
		{
			GC_SessionEvent entry = buffer.GetNewest(offset);
			if ((before > 0 && entry.m_iSequence >= before) || buffer.IsCombined(entry.m_iSequence))
				continue;
			bool damage = entry.m_sType == "damage";
			if (!damage && entry.m_sType != "kill" && entry.m_sType != "teamKill" && entry.m_sType != "aiKill" && entry.m_sType != "death")
				continue;
			if (!everyone && (entry.m_sTargetKind == "ai" || (entry.m_sActor != subjectIdentity && entry.m_sTarget != subjectIdentity)))
				continue;
			if (matched == 20)
			{
				next = rows[rows.Count() - GC_ESpectatorEventField.COUNT].ToInt();
				break;
			}
			GC_SessionEvent hit;
			if (damage)
				hit = entry;
			else
				buffer.GetFatalHit(entry.m_iSequence, hit);
			AppendSpectatorEvent(rows, entry, hit, identity);
			matched++;
		}
		if (matched == 0)
			status = "No events";
	}

	//------------------------------------------------------------------------------------------------
	//! Keep private IDs out of the display strings and retain the item for localized hover details.
	protected void AppendSpectatorEvent(array<string> rows, GC_SessionEvent entry, GC_SessionEvent hit, string viewer)
	{
		string actor = entry.m_sActorName;
		string target = entry.m_sTargetName;
		if (entry.m_sActor == viewer)
			actor = "You";
		if (entry.m_sTarget == viewer)
			target = "You";
		if (target.IsEmpty())
			target = "Unknown";

		bool self = (!entry.m_sActor.IsEmpty() && entry.m_sActor == entry.m_sTarget)
			|| (!entry.m_sActorEntity.IsEmpty() && entry.m_sActorEntity == entry.m_sTargetEntity);
		bool damage = entry.m_sType == "damage";
		string kind = "death";
		if (damage)
			kind = "damage";
		else if (entry.m_sDeathCause == "respawn")
			kind = "respawn";

		string headline;
		string fullHeadline;
		string detail;
		string metrics;
		bool delayed = entry.m_sCreditSource == "lastDamage";
		if (kind == "respawn" || entry.m_sDeathCause == "bleeding" || delayed)
		{
			headline = target + " died";
			if (entry.m_sDeathCause == "bleeding")
				headline = target + " bled out";
			if (kind == "respawn")
				headline = target + " chose respawn";
			if (entry.m_sActor == viewer)
				actor = "you";
			if (!self && !actor.IsEmpty())
			{
				metrics = "Credited to " + EventName(actor);
				if (metrics != "Credited to " + actor)
					detail = "Credited to " + actor;
			}
			if (entry.m_sType == "teamKill")
				metrics = JoinEventValues(metrics, "Team kill");
		}
		else if (self || actor.IsEmpty() || entry.m_sDeathCause == "suicide")
		{
			headline = target + " died";
			if (damage)
				headline = target + " took damage";
			if (self || entry.m_sDeathCause == "suicide")
				detail = "Self-inflicted";
			else
				detail = "Environment / unknown";
		}
		else
		{
			if (entry.m_sTarget == viewer)
				target = "you";
			string action = " killed ";
			if (damage)
				action = " hit ";
			else if (entry.m_sType == "teamKill")
				action = " team-killed ";
			headline = EventName(actor) + action + EventName(target);
			if (headline != actor + action + target)
				fullHeadline = actor + action + target;
		}

		if (hit)
		{
			string amount = string.Format("%1 dmg", Math.Round(hit.m_fDamage * 10) * 0.1);
			string cause = SCR_Enum.GetEnumName(EDamageType, hit.m_iDamageType);
			cause.ToLower();
			cause.Replace("_", " ");
			if (hit.m_iDamageType == EDamageType.PROCESSED_FRAGMENTATION)
				cause = "fragmentation";
			if (hit.m_iDamageType == EDamageType.KINETIC)
				cause = "bullet";
			if (!cause.IsEmpty())
			{
				string initial = cause.Substring(0, 1);
				initial.ToUpper();
				cause = initial + cause.Substring(1, cause.Length() - 1);
			}
			if (hit.m_iDamageType == EDamageType.COLLISION)
			{
				detail = JoinEventValues(detail, amount);
				amount = "Collision";
			}
			else if (!cause.IsEmpty() && hit.m_iDamageType != EDamageType.TRUE)
				detail = JoinEventValues(detail, cause);
			metrics = JoinEventValues(metrics, amount);
		}
		if (entry.m_fDistance >= 0)
		{
			int distance = Math.Round(entry.m_fDistance);
			if (distance > 0 && !delayed)
				metrics = JoinEventValues(metrics, distance.ToString() + " m");
			else if (!self)
				detail = JoinEventValues(detail, distance.ToString() + " m");
		}
		if (metrics.IsEmpty())
		{
			metrics = detail;
			detail = string.Empty;
		}
		if (fullHeadline.IsEmpty() && headline.Length() > 30)
			fullHeadline = headline;
		if (!fullHeadline.IsEmpty())
		{
			if (!detail.IsEmpty())
				fullHeadline += "\n" + detail;
			detail = fullHeadline;
		}

		string positionText;
		if (entry.m_aTargetPosition.Count() == 3)
		{
			vector position = {entry.m_aTargetPosition[0], entry.m_aTargetPosition[1], entry.m_aTargetPosition[2]};
			positionText = position.ToString(false);
		}
		rows.Insert(entry.m_iSequence.ToString());
		rows.Insert(FormatEventTime(entry.m_fSeconds, false));
		rows.Insert(kind);
		rows.Insert(headline);
		rows.Insert(metrics);
		rows.Insert(detail);
		rows.Insert(positionText);
		rows.Insert(SpectatorEventItem(entry, hit));
	}

	//------------------------------------------------------------------------------------------------
	//! Prefer the recorded item. A thrown item may itself be the damage source.
	protected static ResourceName SpectatorEventItem(GC_SessionEvent entry, GC_SessionEvent hit)
	{
		if (!entry.m_sWeapon.IsEmpty())
			return entry.m_sWeapon;
		if (hit && !hit.m_sWeapon.IsEmpty())
			return hit.m_sWeapon;
		if (!entry.m_sProjectile.IsEmpty() && entry.m_sProjectile != entry.m_sActorPrefab && entry.m_sProjectile != entry.m_sTargetPrefab)
			return entry.m_sProjectile;
		if (hit && hit.m_sProjectile != hit.m_sActorPrefab && hit.m_sProjectile != hit.m_sTargetPrefab)
			return hit.m_sProjectile;
		return string.Empty;
	}

	//------------------------------------------------------------------------------------------------
	//! Bound each name separately so the action and both participants stay visible.
	protected static string EventName(string name)
	{
		if (name.Length() <= 14)
			return name;

		int end = 13;
		while (end > 0 && (name.ToAscii(end) & 192) == 128)
			end--;
		return name.Substring(0, end) + "…";
	}

	//------------------------------------------------------------------------------------------------
	protected static string JoinEventValues(string first, string second)
	{
		if (first.IsEmpty())
			return second;

		return first + "   ·   " + second;
	}

	//------------------------------------------------------------------------------------------------
	void RecordPhase()
	{
		if (!Replication.IsServer() || GetInstance() != this)
			return;
		UpdateDetailWindow();
		if (m_History)
			m_History.RecordPhase();
	}

	//------------------------------------------------------------------------------------------------
	override void OnGameModeEnd(SCR_GameModeEndData data)
	{
		super.OnGameModeEnd(data);
		if (!Replication.IsServer() || GetInstance() != this)
			return;
		if (m_bWaitingForBatch)
			PublishSoon();
		if (m_Telemetry)
			m_Telemetry.Stop("mission-end");
		if (m_History)
			m_History.EndMission(data);
	}

	//------------------------------------------------------------------------------------------------
	override void OnGameEnd()
	{
		ClearDamageCredit();
		if (m_Telemetry)
			m_Telemetry.Close();
		GetGame().GetCallqueue().Remove(PublishQueued);
		GetGame().GetCallqueue().Remove(Tick);
		GetGame().GetCallqueue().Remove(PublishSpectatorCombat);
		if (m_History)
			m_History.Close();
		if (Replication.IsServer() && !m_sSessionId.IsEmpty() && !m_bClosed)
		{
			m_bClosed = true;
			// At most 32 data batches plus a seal after an already encoded retry.
			while (Flush(true) && !m_bPendingClosed)
			{
			}
		}
		super.OnGameEnd();
	}

	//------------------------------------------------------------------------------------------------
	void ~GC_SessionLogComponent()
	{
		if (GetGame())
		{
			GetGame().GetCallqueue().Remove(PublishQueued);
			GetGame().GetCallqueue().Remove(Tick);
			GetGame().GetCallqueue().Remove(PublishSpectatorCombat);
		}
	}
}
