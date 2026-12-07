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
	protected int m_iTelemetryQuotaMiB = 1024;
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
	protected int m_iRevision;
	protected int m_iDropped;
	protected int m_iPendingCount;
	protected string m_sPendingPayload;
	protected bool m_bWriteFailure;
	protected bool m_bPublishScheduled;
	protected int m_iPublishStage;
	protected bool m_bClosed;
	protected bool m_bPendingClosed;
	protected ref GC_SessionEventRing m_RecentEvents = new GC_SessionEventRing(4096);
	protected ref GC_SessionEventRing m_RecentAdmin = new GC_SessionEventRing(4096);
	protected ref GC_SessionEventRing m_RecentAdminActions = new GC_SessionEventRing(4096);
	protected ref array<ref GC_SessionEvent> m_aQueued = {};
	protected ref array<ref GC_SessionEvent> m_aStartupAdmin = {};
	static const int MAX_QUEUED = 8192;
	static const int BATCH_SIZE = 256;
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
	bool SetTelemetry(int requester, bool enabled, int quotaMiB = 1024)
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
			m_fPreviousSegmentBytes = 0;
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
			|| !mode.IsPlaybackTelemetryEnabled() || !m_bTelemetryEnabled || m_bClosed || m_sSessionId.IsEmpty() || (m_Telemetry && !m_Telemetry.IsSealed()))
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
		if (GC_LobbyGameMode.GetGameMode().IsPlaybackTelemetryEnabled())
			GC_TelemetryDrawings.InitializeMap();
		m_History = new GC_MissionHistory();
		if (!m_History.Start(m_sSessionId))
		{
			Print("GC | Mission history | unavailable: cannot read/create profile server identity", LogLevel.ERROR);
			m_History = null;
		}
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
		GC_SessionEvent entry = new GC_SessionEvent();
		entry.m_sType = type;
		PlayerManager players = GetGame().GetPlayerManager();
		if (actorId > 0)
		{
			entry.m_sActor = SCR_PlayerIdentityUtils.GetPlayerIdentityId(actorId);
			entry.m_sActorName = players.GetPlayerName(actorId);
		}
		if (targetId > 0)
		{
			entry.m_sTarget = SCR_PlayerIdentityUtils.GetPlayerIdentityId(targetId);
			entry.m_sTargetName = players.GetPlayerName(targetId);
		}
		return entry;
	}

	//------------------------------------------------------------------------------------------------
	//! Snapshot event-time identity and world origins before entities can move or disappear.
	int RecordDamage(BaseDamageContext context, IEntity victim, GC_MissionStatsComponent stats, GC_StatsPlayer player = null)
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
		entry.m_sWeapon = stats.GetProjectileWeapon(context.damageSource);
		if (context.damageSource && !context.damageSource.FindComponent(BaseWeaponComponent) && context.damageSource.GetPrefabData())
			entry.m_sProjectile = context.damageSource.GetPrefabData().GetPrefabName();
		Record(entry);
		if (m_Telemetry && entry.m_iSequence > 0)
			m_Telemetry.RecordDamage(context, victim, entry);
		return entry.m_iSequence;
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
		if (IsSpectatorCombat(entry) && GetGame().GetPlayerManager().GetPlayerCount() == 0)
			return;
		entry.m_iSequence = ++m_iSequence;
		RememberDamage(entry);
		entry.m_fSeconds = Math.Max(0, GetGame().GetWorld().GetWorldTime() * 0.001 - m_fStarted);
		if (IsSpectatorCombat(entry))
		{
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
		m_RecentEvents.Insert(entry);
		if (entry.m_sType == "admin")
		{
			m_RecentAdmin.Insert(entry);
			if (!entry.m_sAdminSummary.IsEmpty())
				m_RecentAdminActions.Insert(entry);
		}
		if (m_aQueued.Count() < MAX_QUEUED)
		{
			m_aQueued.Insert(entry);
			if (!m_bPublishScheduled)
				SchedulePublication(1000);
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
	void RecordShot(string type, int playerId, BaseWeaponComponent weapon, IEntity projectile)
	{
		GC_SessionEvent entry = CreateEvent(type, playerId, 0);
		if (projectile && projectile.GetPrefabData())
			entry.m_sProjectile = projectile.GetPrefabData().GetPrefabName();
		if (weapon)
		{
			if (weapon.GetOwner() && weapon.GetOwner().GetPrefabData())
				entry.m_sWeapon = weapon.GetOwner().GetPrefabData().GetPrefabName();
			BaseMagazineComponent magazine = weapon.GetCurrentMagazine();
			if (magazine && magazine.GetOwner() && magazine.GetOwner().GetPrefabData())
				entry.m_sMagazine = magazine.GetOwner().GetPrefabData().GetPrefabName();
		}
		Record(entry);
		if (m_Telemetry && entry.m_iSequence > 0)
			m_Telemetry.RecordShot(type, playerId, weapon, projectile, entry.m_iSequence);
	}

	//------------------------------------------------------------------------------------------------
	protected void Tick()
	{
		if (GetInstance() != this || !Replication.IsServer() || m_bClosed)
			return;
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
	protected void SchedulePublication(int delay)
	{
		m_bPublishScheduled = true;
		GetGame().GetCallqueue().CallLater(PublishQueued, delay);
	}

	protected void PublishQueued()
	{
		m_bPublishScheduled = false;
		if (m_bClosed || !Replication.IsServer() || GetInstance() != this)
			return;
		bool advanced = Flush(false);
		if (!m_aQueued.IsEmpty())
		{
			int delay = 1;
			// Coalesce a fresh partial batch. Full batches can drain immediately.
			if (!advanced || (m_iPublishStage == 0 && m_aQueued.Count() < BATCH_SIZE))
				delay = 1000;
			SchedulePublication(delay);
		}
	}

	//! Retry the identical payload until published; new callbacks remain queued behind it.
	protected bool Flush(bool drain)
	{
		if (m_sPendingPayload.IsEmpty())
		{
			m_iPendingCount = Math.Min(BATCH_SIZE, m_aQueued.Count());
			JsonSaveContext context = new JsonSaveContext();
			context.WriteValue("kind", "sessionEvents");
			context.WriteValue("schemaVersion", 1);
			context.WriteValue("sessionId", m_sSessionId);
			context.WriteValue("world", GetGame().GetWorldFile());
			context.WriteValue("startedAt", m_iStartedAt);
			context.WriteValue("revision", m_iRevision);
			bool closed = m_bClosed && m_iPendingCount == m_aQueued.Count();
			m_bPendingClosed = closed;
			context.WriteValue("closed", closed);
			context.WriteValue("droppedRecords", m_iDropped);
			context.StartArray("events", m_iPendingCount);
			for (int i; i < m_iPendingCount; i++)
			{
				context.StartObject();
				m_aQueued[i].Write(context);
				context.EndObject();
			}
			context.EndArray();
			if (!context.IsValid())
				return false;
			m_sPendingPayload = context.SaveToString();
			if (m_sPendingPayload.Length() <= 2)
				return false;
		}
		string path = string.Format("%1/%2-events-%3.json", OUTBOX, m_sSessionId, m_iRevision);
		// Each normal callback performs at most one filesystem stage. Shutdown
		// completes the same frozen revision synchronously before sealing.
		bool success = true;
		if (m_iPublishStage == 0)
		{
			success = GC_StatsOutbox.WritePayload(path, m_sPendingPayload);
			if (success)
			{
				m_iPublishStage = 1;
				if (!drain)
					return true;
			}
		}
		if (success && m_iPublishStage == 1)
		{
			success = GC_StatsOutbox.VerifyPayload(path, m_sPendingPayload);
			if (success)
			{
				m_iPublishStage = 2;
				if (!drain)
					return true;
			}
		}
		if (!success || !GC_StatsOutbox.WriteReady(path + ".ready"))
		{
			if (!m_bWriteFailure)
				PrintFormat("GC | Session logs | write failed path=%1; pending records retained", path, level: LogLevel.ERROR);
			m_iPublishStage = 0;
			m_bWriteFailure = true;
			return false;
		}
		m_iPublishStage = 0;
		m_bWriteFailure = false;
		m_iRevision++;
		DrainPublishedEvents();
		m_sPendingPayload = string.Empty;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Compact once after successful publication; retries retain the identical prefix.
	protected void DrainPublishedEvents()
	{
		if (m_iPendingCount == 0)
			return;
		int remaining = m_aQueued.Count() - m_iPendingCount;
		for (int index; index < remaining; index++)
			m_aQueued[index] = m_aQueued[index + m_iPendingCount];
		m_aQueued.Resize(remaining);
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
		if (!Replication.IsServer() || GetInstance() != this || !SCR_Global.IsAdmin(requester))
			return;
		status = "Showing latest events.";
		if (before > 0)
			status = "Showing earlier events.";
		if (query.Length() > 128 || type.Length() > 32 || before < 0)
		{
			status = "Invalid filter.";
			return;
		}
		query.TrimInPlace();
		query.ToLower();
		array<string> identities = {};
		GC_LobbyManager.GetManager().GetAdminLogSearchIdentities(query, identities);
		bool searchType = type.StartsWith("~");
		bool focused = type == GC_AdminAuditPresentation.FOCUSED_FILTER;
		string eventQuery;
		if (searchType)
		{
			eventQuery = type.Substring(1, type.Length() - 1);
			eventQuery.ToLower();
		}
		GC_SessionEventRing events = m_RecentEvents;
		if (focused)
			events = m_RecentAdminActions;
		else if (type == "admin")
			events = m_RecentAdmin;
		int count = events.Count();
		int matched;
		bool hasMore;
		for (int offset; offset < count; offset++)
		{
			GC_SessionEvent entry = events.GetNewest(offset);
			if (before > 0 && entry.m_iSequence >= before)
				continue;
			bool death = entry.m_sType == "kill" || entry.m_sType == "aiKill" || entry.m_sType == "teamKill" || entry.m_sType == "death";
			if (!focused && !searchType && !type.IsEmpty() && entry.m_sType != type && !(type == "death" && death))
				continue;
			if (searchType)
			{
				string eventTerms = entry.m_sType;
				if (eventTerms == "kill")
					eventTerms = "kill player kills deaths (all)";
				else if (eventTerms == "teamKill")
					eventTerms = "teamKill team kills deaths (all)";
				else if (eventTerms == "aiKill")
					eventTerms = "aiKill AI kills deaths (all)";
				else if (eventTerms == "death")
					eventTerms = "death deaths (all)";
				else if (eventTerms == "slot")
					eventTerms = "slot slotting";
				else
					eventTerms += "s";
				eventTerms.ToLower();
				if (!eventTerms.Contains(eventQuery))
					continue;
			}
			string detail = entry.m_sDetail;
			if (!entry.m_sWeapon.IsEmpty())
				detail += " " + FilePath.StripExtension(FilePath.StripPath(entry.m_sWeapon));
			if (entry.m_sType == "damage")
				detail += string.Format(" | reported damage %1", entry.m_fDamage);
			if (entry.m_fDistance >= 0)
				detail += string.Format(" | %1 m", Math.Round(entry.m_fDistance));
			string eventName = entry.m_sType;
			if (eventName == "teamKill")
				eventName = "Team kill";
			else if (eventName == "aiKill")
				eventName = "AI kill";
			else if (eventName == "slot")
				eventName = "Slotting";
			string search = FormatEventTime(entry.m_fSeconds) + " " + eventName + " " + entry.m_sType
				+ " " + entry.m_sActor + " " + entry.m_sActorName + " " + entry.m_sTarget + " " + entry.m_sTargetName + " " + detail + " " + entry.m_sAdminSummary;
			search.ToLower();
			if (!query.IsEmpty() && !search.Contains(query)
				&& !identities.Contains(entry.m_sActor) && !identities.Contains(entry.m_sTarget))
				continue;
			if (matched == 20)
			{
				hasMore = true;
				break;
			}
			rows.Insert(entry.m_iSequence.ToString());
			rows.Insert(FormatEventTime(entry.m_fSeconds));
			rows.Insert(entry.m_sType);
			string people = entry.m_sActorName;
			if (!entry.m_sTargetName.IsEmpty())
				people += " > " + entry.m_sTargetName;
			rows.Insert(people);
			rows.Insert(detail);
			if (includePreview)
			{
				string summary = "";
				if (focused)
					summary = entry.m_sAdminSummary;
				rows.Insert(summary);
			}
			next = entry.m_iSequence;
			matched++;
		}
		if (!hasMore)
			next = 0;
		if (matched == 0)
			status = "No matching events.";
		if (events.WasTruncated())
			status += " Earlier events are in the server archive.";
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
				next = rows[rows.Count() - 7].ToInt();
				break;
			}
			string actor = entry.m_sActorName;
			string target = entry.m_sTargetName;
			if (actor.IsEmpty())
				actor = "Environment / unknown";
			if (target.IsEmpty())
				target = "Unknown";
			if (entry.m_sActor == identity)
				actor = "You";
			if (entry.m_sTarget == identity)
				target = "You";
			GC_SessionEvent hitEntry = entry;
			bool fatal = buffer.GetFatalHit(entry.m_iSequence, hitEntry);
			if (!fatal)
				hitEntry = entry;
			string eventName = "Killed";
			string detail;
			if (damage || fatal)
			{
				eventName = string.Format("%1 damage", Math.Round(hitEntry.m_fDamage * 10) * 0.1);
				if (fatal)
					eventName += " (killed)";
				detail = SCR_Enum.GetEnumName(EDamageType, hitEntry.m_iDamageType);
				detail.ToLower();
				if (hitEntry.m_iDamageType == EDamageType.KINETIC)
					detail = "bullet";
			}
			if (entry.m_sType == "teamKill")
			{
				if (fatal)
					eventName.Replace("killed", "team kill");
				else
					eventName = "Team kill";
			}
			if (entry.m_sDeathCause == "bleeding")
				eventName = "Bled out";
			else if (entry.m_sDeathCause == "respawn")
				eventName = "Respawn";
			if (!entry.m_sWeapon.IsEmpty())
			{
				if (!detail.IsEmpty())
					detail += " | ";
				string weapon = FilePath.StripExtension(FilePath.StripPath(entry.m_sWeapon));
				weapon.Replace("_", " ");
				detail += weapon;
			}
			if (entry.m_fDistance >= 0)
			{
				if (!detail.IsEmpty())
					detail += " | ";
				detail += string.Format("%1 m", Math.Round(entry.m_fDistance));
			}
			string positionText;
			string location = "Location unavailable";
			if (entry.m_aTargetPosition.Count() == 3)
			{
				vector position = {entry.m_aTargetPosition[0], entry.m_aTargetPosition[1], entry.m_aTargetPosition[2]};
				positionText = position.ToString(false);
				location = string.Format("X %1 / Z %2 m", Math.Round(position[0]), Math.Round(position[2]));
			}
			rows.Insert(entry.m_iSequence.ToString());
			rows.Insert(FormatEventTime(entry.m_fSeconds, false));
			rows.Insert(eventName);
			rows.Insert(actor + " > " + target);
			rows.Insert(detail);
			rows.Insert(location);
			rows.Insert(positionText);
			matched++;
		}
		if (matched == 0)
			status = "No events";
	}

	//------------------------------------------------------------------------------------------------
	void RecordPhase()
	{
		if (Replication.IsServer() && GetInstance() == this && m_History)
			m_History.RecordPhase();
	}

	//------------------------------------------------------------------------------------------------
	override void OnGameModeEnd(SCR_GameModeEndData data)
	{
		super.OnGameModeEnd(data);
		if (Replication.IsServer() && GetInstance() == this && m_Telemetry)
			m_Telemetry.Stop("mission-end");
		if (Replication.IsServer() && GetInstance() == this && m_History)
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
