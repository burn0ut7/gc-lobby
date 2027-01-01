class GC_MissionStatsComponentClass : SCR_BaseGameModeComponentClass
{
}

//! Authority owns collection and the disk outbox. No network request runs on the game thread.
class GC_MissionStatsComponent : SCR_BaseGameModeComponent
{
	protected ref GC_MissionStatsBatch m_Batch;
	protected ref GC_StatsDebrief m_AllReport;
	protected ref array<string> m_aDebriefNotes = {};
	protected ref map<string, int> m_mReportOrdinals = new map<string, int>();
	protected ref GC_MissionStatsAI m_AIStats = new GC_MissionStatsAI();
	protected ref map<string, ref GC_StatsPlayer> m_mPlayers = new map<string, ref GC_StatsPlayer>();
	protected ref map<string, ref GC_StatsCharacterTracker> m_mTrackers = new map<string, ref GC_StatsCharacterTracker>();
	//! Weak index of the same retained lives. Native possession still decides who controls a body.
	protected ref map<EntityID, GC_StatsCharacterTracker> m_mLives = new map<EntityID, GC_StatsCharacterTracker>();
	protected ref map<EntityID, ref GC_StatsAIDamageTracker> m_mDamageObservers = new map<EntityID, ref GC_StatsAIDamageTracker>();
	protected ref map<EntityID, ref GC_StatsEngagement> m_mEngagements = new map<EntityID, ref GC_StatsEngagement>();
	protected bool m_bFirstKill;
	protected bool m_bFirstPlayerKill;
	protected ref set<EntityID> m_RecordedDeaths = new set<EntityID>();
	protected ref map<EntityID, string> m_mProjectileWeapons = new map<EntityID, string>();
	//! Only player rounds need launch coordinates. Eviction follows the existing weapon ring.
	protected ref map<EntityID, vector> m_mShotOrigins = new map<EntityID, vector>();
	protected ref array<EntityID> m_aProjectileOrder = {};
	protected int m_iProjectileCursor;
	protected GC_LobbyManager m_Manager;
	protected GC_IncidentReportComponent m_Incidents;
	protected SCR_SupportStationManagerComponent m_Stations;
	protected ref set<GC_StatsCharacterTracker> m_Moving = new set<GC_StatsCharacterTracker>();
	protected float m_fStarted;
	protected int m_iDeathSequence;
	protected bool m_bCollecting;
	protected bool m_bInMatch;
	protected bool m_bLiveCombatOnly;
	protected bool m_bFlushEmptyPopulation;
	protected int m_iLastPopulation = -1;
	protected bool m_bWriteFailureLogged;
	protected ref GC_StatsOutbox m_Pending;
	protected int m_iPendingDeathCount;
	protected bool m_bPendingFinal;
	protected bool m_bAwaitingFinal;
	protected int m_iAssignmentCount;
	protected int m_iAmmoTypeCount;
	protected ref map<string, ref GC_StatsDebrief> m_mPersonalReports = new map<string, ref GC_StatsDebrief>();
	protected ref map<string, ref GC_StatsDebrief> m_mFactionReports = new map<string, ref GC_StatsDebrief>();
	static const string OUTBOX = "$profile:Lobby2Stats";
	static const int MAX_PENDING_DEATHS = 256;

	//------------------------------------------------------------------------------------------------
	//! Diagnostic preview of the next batch, including only death events not yet persisted.
	string GetPendingBatchPreview()
	{
		if (!m_Batch || !Replication.IsServer())
			return string.Empty;
		m_Batch.m_fDuration = GetDuration();
		SyncAssignments();
		return m_Batch.Encode();
	}

	//------------------------------------------------------------------------------------------------
	float GetDuration()
	{
		if (!m_Batch)
			return 0;
		if (m_bCollecting)
			return GetGame().GetWorld().GetWorldTime() * 0.001 - m_fStarted;
		return m_Batch.m_fDuration;
	}

	//------------------------------------------------------------------------------------------------
	//! Small personal report, independent of drained persistent death-event batches.
	GC_StatsDebrief GetDebrief(int playerId, string factionKey)
	{
		if (!Replication.IsServer() || !m_Batch || !m_Batch.m_bFinal)
			return null;
		if (!factionKey.IsEmpty())
			return m_mFactionReports.Get(factionKey);
		return m_mPersonalReports.Get(SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId));
	}

	//------------------------------------------------------------------------------------------------
	bool IsFinalized()
	{
		return m_Batch && m_Batch.m_bFinal;
	}

	//------------------------------------------------------------------------------------------------
	bool IsHistoryComplete()
	{
		return m_Batch && m_Batch.m_bComplete;
	}

	//------------------------------------------------------------------------------------------------
	void OnPlayerCharacterChanged(int playerId, IEntity character)
	{
		if (!IsCollecting() || !GetGame().GetPlayerManager().IsPlayerConnected(playerId))
			return;
		GC_StatsPlayer record = GetPlayer(playerId);
		if (!record || !m_Manager)
			return;
		GC_StatsCharacterTracker tracker = m_mTrackers.Get(record.m_sIdentity);
		// A listen host can register under a provisional identity before audit completes.
		if (!tracker || tracker.GetPlayerId() != playerId)
		{
			for (int i = m_mTrackers.Count() - 1; i >= 0; i--)
			{
				GC_StatsCharacterTracker previous = m_mTrackers.GetElement(i);
				if (previous.GetPlayerId() == playerId && previous != tracker)
				{
					StopMovement(previous);
					UnindexLife(previous, previous.GetLifeId());
					previous.Disconnect(GetDuration());
					previous.Detach();
					m_mTrackers.Remove(m_mTrackers.GetKey(i));
				}
			}
		}
		if (!tracker)
		{
			tracker = new GC_StatsCharacterTracker();
			m_mTrackers.Set(record.m_sIdentity, tracker);
		}
		tracker.Start(this, playerId, record);
		tracker.UpdateRole(m_Manager);
		EntityID previousLife = tracker.GetLifeId();
		tracker.BindCharacter(character);
		// Keep the index while a live body is disconnected or spectator possession
		// precedes its death callback. Only a new playing body supersedes it.
		if (tracker.TracksLife(character))
		{
			EntityID id = character.GetID();
			if (previousLife != id)
			{
				record.m_iKillStreak = 0;
				UnindexLife(tracker, previousLife);
			}
			// A new possessor supersedes a retained body. Only one observer
			// may consume its damage and life callbacks.
			GC_StatsCharacterTracker displaced = m_mLives.Get(id);
			if (displaced && displaced != tracker)
				ReleaseBody(displaced);
			m_mLives.Set(id, tracker);
		}
		if (character)
			RefreshMovement(playerId);
		else
			StopMovement(tracker);
	}

	//------------------------------------------------------------------------------------------------
	protected void UnindexLife(GC_StatsCharacterTracker tracker, EntityID id)
	{
		if (m_mLives.Get(id) == tracker)
			m_mLives.Remove(id);
	}

	//------------------------------------------------------------------------------------------------
	protected void ReleaseBody(GC_StatsCharacterTracker tracker)
	{
		StopMovement(tracker);
		tracker.Detach();
		// Connected membership outlives a body, including deletion before disconnect.
		if (tracker.GetPlayerId() <= 0)
			m_mTrackers.Remove(tracker.GetRecord().m_sIdentity);
	}

	//------------------------------------------------------------------------------------------------
	void RefreshMovement(int playerId)
	{
		if (!IsCollecting())
			return;
		GC_StatsCharacterTracker tracker = m_mTrackers.Get(SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId));
		if (!tracker || tracker.GetPlayerId() != playerId)
			return;
		if (tracker.SampleMovement(GetDuration()))
		{
			if (m_Moving.IsEmpty())
				GetGame().GetCallqueue().CallLater(SampleMovement, 1000, true);
			m_Moving.Insert(tracker);
		}
		else
			StopMovement(tracker);
	}

	//------------------------------------------------------------------------------------------------
	protected void StopMovement(GC_StatsCharacterTracker tracker)
	{
		m_Moving.RemoveItem(tracker);
		if (m_Moving.IsEmpty())
			GetGame().GetCallqueue().Remove(SampleMovement);
	}

	//------------------------------------------------------------------------------------------------
	protected void BuildDebriefs()
	{
		m_AllReport = new GC_StatsDebrief();
		GC_SessionLogComponent events = GC_SessionLogComponent.GetInstance();
		foreach (int ordinal, GC_StatsPlayer player : m_Batch.m_aPlayers)
		{
			// A provisional identity can leave an empty connection record before a body is assigned.
			// Preserve the sealed batch and its ordinals, but omit empty records from the scoreboard.
			if (!GC_StatsDebrief.HasParticipation(player))
				continue;
			GC_StatsDebrief personal = new GC_StatsDebrief();
			personal.UsePersonalCounters(player);
			personal.BuildCard(player, events);
			m_AllReport.UsePersonalCounters(player);
			foreach (GC_StatsAssignment assignment : player.m_aAssignments)
			{
				personal.AddAssignment(assignment, player.m_sIdentity, false);
				m_AllReport.AddAssignment(assignment, player.m_sIdentity, false);
				if (assignment.m_sFaction.IsEmpty())
					continue;
				GC_StatsDebrief faction = m_mFactionReports.Get(assignment.m_sFaction);
				if (!faction)
				{
					faction = new GC_StatsDebrief();
					m_mFactionReports.Set(assignment.m_sFaction, faction);
				}
				faction.AddAssignment(assignment, player.m_sIdentity, true);
			}
			m_mReportOrdinals.Set(player.m_sIdentity, ordinal);
			m_mPersonalReports.Set(player.m_sIdentity, personal);
		}
		m_AIStats.AddToReports(m_AllReport, m_mFactionReports);
		foreach (string key, GC_StatsDebrief report : m_mFactionReports)
			report.AppendFaction(key, m_aDebriefNotes);
	}

	//------------------------------------------------------------------------------------------------
	bool AcceptsRadioReport()
	{
		return Replication.IsServer() && GetInstance() == this && (m_bCollecting || m_bAwaitingFinal);
	}

	//------------------------------------------------------------------------------------------------
	//! Client-estimated speech is apportioned across overlapping membership intervals.
	void CreditRadio(GC_StatsPlayer player, float seconds, float serverFrom, float serverUntil)
	{
		if (!AcceptsRadioReport() || !player || seconds <= 0)
			return;
		float from = Math.Max(0, serverFrom - m_fStarted);
		float until = Math.Min(GetDuration(), serverUntil - m_fStarted);
		player.SyncAssignment(until);
		float covered;
		foreach (GC_StatsAssignment assignment : player.m_aAssignments)
			covered += Math.Max(0, Math.Min(until, assignment.m_fUntil) - Math.Max(from, assignment.m_fFrom));
		if (covered <= 0)
			return;
		seconds = Math.Min(seconds, covered);
		player.m_fRadioSecondsReported += seconds;
		GC_StatsDebrief personal;
		if (m_bAwaitingFinal)
			personal = m_mPersonalReports.Get(player.m_sIdentity);
		if (personal)
		{
			personal.CreditFinalRadio(seconds);
			m_AllReport.CreditFinalRadio(seconds);
		}
		foreach (GC_StatsAssignment segment : player.m_aAssignments)
		{
			float overlap = Math.Max(0, Math.Min(until, segment.m_fUntil) - Math.Max(from, segment.m_fFrom));
			float credit = seconds * overlap / covered;
			segment.m_fRadioSecondsReported += credit;
			if (m_bAwaitingFinal)
			{
				GC_StatsDebrief faction = m_mFactionReports.Get(segment.m_sFaction);
				if (faction)
					faction.CreditFinalRadio(credit);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	GC_StatsPlayer GetRecordedPlayer(int playerId)
	{
		return m_mPlayers.Get(SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId));
	}

	//------------------------------------------------------------------------------------------------
	void MarkIncomplete()
	{
		if (m_Batch)
			m_Batch.m_bComplete = false;
	}

	//------------------------------------------------------------------------------------------------
	bool AllocateAmmoType()
	{
		if (m_iAmmoTypeCount >= 8192)
		{
			MarkIncomplete();
			return false;
		}
		m_iAmmoTypeCount++;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Counter events can arrive before this frame's affiliation changes have been delivered.
	void EnsureAssignment(int playerId, GC_StatsPlayer player)
	{
		if (m_Manager && player && !player.m_bAssignmentLimitReached && (!player.m_ActiveAssignment || m_Manager.HasPendingAffiliation(playerId)))
			UpdateAssignment(playerId, player);
	}

	//------------------------------------------------------------------------------------------------
	GC_Slot UpdateAssignment(int playerId, GC_StatsPlayer player)
	{
		if (!IsCollecting() || !m_Manager || !player || playerId <= 0
			|| !GetGame().GetPlayerManager().IsPlayerConnected(playerId)
			|| SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId) != player.m_sIdentity)
			return null;
		float now = GetGame().GetWorld().GetWorldTime() * 0.001 - m_fStarted;
		GC_Slot slot = m_Manager.GetSlotByPlayerId(playerId);
		SCR_AIGroup group = m_Manager.GetPlayerGroup(playerId);
		Faction faction = m_Manager.GetPlayerFaction(playerId);
		string factionKey;
		string groupId;
		string groupName;
		string leader;
		string role;
		int slotId = -1;
		if (faction)
			factionKey = faction.GetFactionKey();
		if (group)
		{
			groupId = group.GetGroupID().ToString();
			groupName = GC_GroupCallsignHelper.GetDisplayName(group);
			if (group.GetLeaderID() > 0)
				leader = SCR_PlayerIdentityUtils.GetPlayerIdentityId(group.GetLeaderID());
		}
		if (slot)
		{
			slotId = slot.GetID();
			role = slot.GetAuthoredPrefab();
		}
		player.SyncAssignment(now);
		GC_StatsAssignment current = player.m_ActiveAssignment;
		if (current && current.m_sFaction == factionKey && current.m_sGroup == groupId
			&& current.m_sLeader == leader && current.m_sRole == role && current.m_iSlotId == slotId)
			return slot;
		player.CloseAssignment();
		if (player.m_aAssignments.Count() >= 256 || m_iAssignmentCount >= 4096)
		{
			player.m_bAssignmentLimitReached = true;
			MarkIncomplete();
			return slot;
		}
		GC_StatsAssignment assignment = new GC_StatsAssignment();
		m_iAssignmentCount++;
		assignment.m_sFaction = factionKey;
		assignment.m_sGroup = groupId;
		assignment.m_sGroupName = groupName;
		assignment.m_sLeader = leader;
		assignment.m_sRole = role;
		assignment.m_iSlotId = slotId;
		assignment.m_fFrom = now;
		assignment.m_fUntil = now;
		assignment.m_Start = new GC_StatsCounters();
		assignment.m_Start.Add(player);
		player.m_aAssignments.Insert(assignment);
		player.m_ActiveAssignment = assignment;
		return slot;
	}

	//------------------------------------------------------------------------------------------------
	//! The existing muzzle callbacks also cover emplacements and vehicle weapons. Attribute
	//! shots to the actual gunner when the instigator is a vehicle or a turret.
	protected IEntity DebriefGunner(BaseMuzzleComponent muzzle, Instigator instigator)
	{
		IEntity source;
		if (instigator)
		{
			source = instigator.GetInstigatorEntity();
			if (ChimeraCharacter.Cast(source))
				return source;
			int playerId = instigator.GetInstigatorPlayerID();
			if (playerId > 0)
			{
				IEntity gunner = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
				if (gunner)
					return gunner;
			}
		}
		for (IEntity parent = muzzle.GetOwner(); parent; parent = parent.GetParent())
		{
			TurretControllerComponent turret = TurretControllerComponent.Cast(parent.FindComponent(TurretControllerComponent));
			if (turret && turret.GetCompartmentSlot() && turret.GetCompartmentSlot().GetOccupant())
				return turret.GetCompartmentSlot().GetOccupant();
			if (ChimeraCharacter.Cast(parent) || Vehicle.Cast(parent))
				return parent;
		}
		return source;
	}

	//------------------------------------------------------------------------------------------------
	void RecordAIFired(BaseMuzzleComponent muzzle, IEntity projectile)
	{
		if (!IsCollecting() || !muzzle || !projectile || m_mProjectileWeapons.Contains(projectile.GetID()))
			return;
		BaseProjectileComponent flight = BaseProjectileComponent.Cast(projectile.FindComponent(BaseProjectileComponent));
		Instigator instigator;
		if (flight)
			instigator = flight.GetInstigator();
		IEntity shooter = DebriefGunner(muzzle, instigator);
		if (!shooter || shooter.FindComponent(GC_LobbySpectatorBodyComponent))
			return;

		// A mounted weapon need not raise the character event. The shared projectile ring
		// prevents charging a second round when both callbacks do arrive.
		if (IsPlayerCharacter(shooter))
		{
			if (!m_bInMatch)
				return;
			GC_StatsCharacterTracker tracker = m_mLives.Get(shooter.GetID());
			if (!tracker || tracker.GetPlayerId() <= 0 || GetGame().GetPlayerManager().GetPlayerControlledEntity(tracker.GetPlayerId()) != shooter)
				return;
			GC_StatsPlayer player = tracker.GetRecord();
			EnsureAssignment(tracker.GetPlayerId(), player);
			if (player && player.m_ActiveAssignment)
				ObserveProjectile(GC_StatsAmmunition.Prefab(muzzle.GetOwner()), projectile, false, player.m_ActiveAssignment, GC_StatsAmmunition.Prefab(projectile));
			return;
		}
		BaseWeaponComponent weapon = BaseWeaponComponent.Cast(muzzle.GetOwner().FindComponent(BaseWeaponComponent));
		if (ChimeraCharacter.Cast(shooter) && weapon)
			m_AIStats.RecordShot(this, shooter, weapon, projectile);
		else if (m_bInMatch)
			ObserveProjectile(GC_StatsAmmunition.Prefab(muzzle.GetOwner()), projectile, false, m_AIStats.AIStats(shooter), GC_StatsAmmunition.Prefab(projectile));
	}

	//------------------------------------------------------------------------------------------------
	void RecordAIThrow(IEntity character, BaseWeaponComponent weapon, IEntity projectile)
	{
		if (!InMatch() || !character || IsPlayerCharacter(character))
			return;
		GC_StatsAssignment assignment = m_AIStats.AIStats(character);
		if (!assignment)
			return;
		string weaponPrefab;
		if (weapon)
			weaponPrefab = GC_StatsAmmunition.Prefab(weapon.GetOwner());
		ObserveProjectile(weaponPrefab, projectile, false, assignment, GC_StatsAmmunition.Prefab(projectile));
	}

	//------------------------------------------------------------------------------------------------
	//! A projectile has one launch, even when muzzle and character callbacks arrive in reverse order.
	void ObserveProjectile(string weaponPrefab, IEntity projectile, bool playerShot, GC_StatsAssignment report, string projectilePrefab)
	{
		if (projectile && m_mProjectileWeapons.Contains(projectile.GetID()))
		{
			if (playerShot && m_bInMatch && !m_mShotOrigins.Contains(projectile.GetID()))
				m_mShotOrigins.Set(projectile.GetID(), projectile.GetOrigin());
			return;
		}
		if (report)
		{
			if (projectilePrefab.IsEmpty())
				projectilePrefab = weaponPrefab;
			report.CountProjectile(projectilePrefab);
		}
		if (!projectile || (weaponPrefab.IsEmpty() && !report))
			return;
		EntityID id = projectile.GetID();
		if (m_aProjectileOrder.Count() < 4096)
			m_aProjectileOrder.Insert(id);
		else
		{
			m_mProjectileWeapons.Remove(m_aProjectileOrder[m_iProjectileCursor]);
			m_mShotOrigins.Remove(m_aProjectileOrder[m_iProjectileCursor]);
			m_aProjectileOrder[m_iProjectileCursor] = id;
			m_iProjectileCursor = (m_iProjectileCursor + 1) % 4096;
		}
		m_mProjectileWeapons.Set(id, weaponPrefab);
		if (playerShot && m_bInMatch)
			m_mShotOrigins.Set(id, projectile.GetOrigin());
	}

	//------------------------------------------------------------------------------------------------
	string GetProjectileWeapon(IEntity projectile, out string projectilePrefab = "")
	{
		projectilePrefab = string.Empty;
		if (!projectile)
			return string.Empty;
		EntityPrefabData data = projectile.GetPrefabData();
		// Melee contexts carry the weapon itself instead of a projectile.
		if (data)
		{
			if (projectile.FindComponent(BaseWeaponComponent))
				return data.GetPrefabName();
			projectilePrefab = data.GetPrefabName();
		}
		return m_mProjectileWeapons.Get(projectile.GetID());
	}

	//------------------------------------------------------------------------------------------------
	static GC_MissionStatsComponent GetInstance()
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!mode || !mode.IsCollectionEnabled())
			return null;
		return GC_MissionStatsComponent.Cast(mode.FindComponent(GC_MissionStatsComponent));
	}

	//------------------------------------------------------------------------------------------------
	bool IsCollecting()
	{
		return m_bCollecting && Replication.IsServer() && GetInstance() == this && GetGame().GetPlayerManager().GetPlayerCount() > 0;
	}

	//------------------------------------------------------------------------------------------------
	bool InMatch()
	{
		return m_bInMatch && IsCollecting();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnStatsPhase(SCR_EGameModeState phase)
	{
		if (!m_bCollecting || !Replication.IsServer() || GetInstance() != this)
			return;
		if (phase == SCR_EGameModeState.GAME && !m_bInMatch)
		{
			m_bInMatch = true;
			m_Incidents = GC_IncidentReportComponent.GetInstance();
			GC_SessionLogComponent events = GC_SessionLogComponent.GetInstance();
			if (events)
				events.BeginDebriefWindow();
			SCR_PlaceableInventoryItemComponent.GetOnPlacementDoneInvoker().Insert(OnPlacementDone);
			m_Stations = SCR_SupportStationManagerComponent.GetInstance();
			if (m_Stations)
				m_Stations.GetOnSupportStationExecutedSuccessfully().Insert(OnSupportCompleted);
			foreach (string identity, GC_StatsCharacterTracker tracker : m_mTrackers)
				tracker.BeginLifeObservation();
		}
		else if (phase == SCR_EGameModeState.POSTGAME)
			FinishMatchObservation();
	}

	//------------------------------------------------------------------------------------------------
	protected void FinishMatchObservation()
	{
		if (!m_bInMatch)
			return;
		// Both the lobby phase and the engine end event can arrive first.
		SampleMovement();
		StopMatchListeners();
		float until = GetDuration();
		foreach (string identity, GC_StatsCharacterTracker tracker : m_mTrackers)
			tracker.EndLifeObservation(until);
	}

	//------------------------------------------------------------------------------------------------
	protected void StopMatchListeners()
	{
		if (!m_bInMatch)
			return;
		m_bInMatch = false;
		m_Incidents = null;
		m_mEngagements.Clear();
		SCR_PlaceableInventoryItemComponent.GetOnPlacementDoneInvoker().Remove(OnPlacementDone);
		if (m_Stations)
			m_Stations.GetOnSupportStationExecutedSuccessfully().Remove(OnSupportCompleted);
		m_Stations = null;
	}

	//------------------------------------------------------------------------------------------------
	protected GC_StatsPlayer MatchParticipant(IEntity user)
	{
		if (!user || !InMatch() || user.FindComponent(GC_LobbySpectatorBodyComponent))
			return null;
		int playerId = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(user);
		if (playerId <= 0)
			return null;
		GC_StatsCharacterTracker tracker = m_mLives.Get(user.GetID());
		if (!tracker || tracker.GetPlayerId() != playerId)
			return null;
		GC_StatsPlayer player = tracker.GetRecord();
		EnsureAssignment(playerId, player);
		return player;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSupportCompleted(SCR_BaseSupportStationComponent station, ESupportStationType type,
		IEntity target, IEntity user, SCR_BaseUseSupportStationAction action)
	{
		if (!station || !target || !user || user == target)
			return;
		if (type == ESupportStationType.LOAD_CASUALTY)
		{
			if (!ChimeraCharacter.Cast(target) || target.FindComponent(GC_LobbySpectatorBodyComponent)
				|| GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(target) <= 0)
				return;
		}
		else if ((type != ESupportStationType.REPAIR && type != ESupportStationType.FUEL) || !Vehicle.Cast(target))
			return;
		GC_StatsPlayer player = MatchParticipant(user);
		if (player)
			player.RecordSupport(target.GetID(), type);
	}

	//------------------------------------------------------------------------------------------------
	//! Both ground and attached placements finish here on authority. Use only
	//! this invoker so the mine-specific notification cannot double credit.
	protected void OnPlacementDone(ChimeraCharacter user, SCR_PlaceableInventoryItemComponent item)
	{
		if (!item)
			return;
		bool mine = SCR_MineInventoryItemComponent.Cast(item) != null;
		if (!mine && !SCR_ExplosiveChargeInventoryItemComponent.Cast(item))
			return;
		GC_StatsPlayer player = MatchParticipant(user);
		if (!player)
			return;
		GC_StatsService service = player.CurrentService();
		if (!service)
			return;
		if (mine)
			service.m_iMinesPlaced++;
		else
			service.m_iChargesPlaced++;
	}

	//------------------------------------------------------------------------------------------------
	bool TracksLiveCombat()
	{
		if (!m_bLiveCombatOnly)
			return IsCollecting();
		return Replication.IsServer() && GetInstance() == this && GetGame().GetPlayerManager().GetPlayerCount() > 0;
	}

	//------------------------------------------------------------------------------------------------
	//! Late arrivals need live identity without adding them to the frozen batch.
	GC_StatsPlayer CombatPlayer(int playerId)
	{
		if (!m_bLiveCombatOnly)
			return GetPlayer(playerId);
		if (playerId <= 0)
			return null;
		GC_StatsPlayer player = new GC_StatsPlayer();
		player.m_sIdentity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId);
		player.m_sName = GetGame().GetPlayerManager().GetPlayerName(playerId);
		return player;
	}

	//------------------------------------------------------------------------------------------------
	GC_StatsPlayer GetPlayer(int playerId)
	{
		if (!IsCollecting() || playerId <= 0)
			return null;
		string identity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId);
		if (identity.IsEmpty())
			return null;
		GC_StatsPlayer player = m_mPlayers.Get(identity);
		if (!player)
		{
			if (m_mPlayers.Count() >= 1024)
			{
				m_Batch.m_bComplete = false;
				return null;
			}
			player = new GC_StatsPlayer();
			player.m_sIdentity = identity;
			m_mPlayers.Set(identity, player);
			m_Batch.m_aPlayers.Insert(player);
		}
		player.m_sName = GetGame().GetPlayerManager().GetPlayerName(playerId);
		if (player.m_sPlatform.IsEmpty())
			player.m_sPlatform = GC_PlayerPlatformIdentity.Platform(playerId);
		if (player.m_sPlatform == "steam" && player.m_sSteamId.IsEmpty())
			player.m_sSteamId = GC_PlayerPlatformIdentity.SteamId(playerId);
		return player;
	}

	//------------------------------------------------------------------------------------------------
	override void OnGameModeStart()
	{
		super.OnGameModeStart();
		StartForPlayers();
	}

	//------------------------------------------------------------------------------------------------
	void StartForPlayers()
	{
		if (m_Batch || !Replication.IsServer() || GetInstance() != this
			|| GC_LobbyGameMode.GetGameMode().GetState() == SCR_EGameModeState.POSTGAME || GetGame().GetPlayerManager().GetPlayerCount() == 0)
			return;
		m_Manager = GC_LobbyManager.GetManager();
		GC_SessionLogComponent logs = GC_SessionLogComponent.GetInstance();
		if (!m_Manager || (logs && (logs.GetSessionId().IsEmpty() || logs.IsDetailExpired())))
			return;
		m_Batch = new GC_MissionStatsBatch();
		FileIO.MakeDirectory(OUTBOX);
		m_Batch.m_sMissionId = PersistenceIdUtils.Generate();
		if (logs && !logs.GetSessionId().IsEmpty())
			m_Batch.m_sMissionId = logs.GetSessionId();
		m_Batch.m_sWorld = GetGame().GetWorldFile();
		m_Batch.m_iStartedAt = System.GetUnixTime();
		m_fStarted = GetGame().GetWorld().GetWorldTime() * 0.001;
		m_bCollecting = true;
		m_Manager.m_OnLobbyPhaseChanged.Insert(OnStatsPhase);
		OnStatsPhase(m_Manager.GetLobbyPhase());
		m_Manager.m_OnPlayerAffiliationChanged.Insert(RefreshAssignment);
		SCR_AIGroup.GetOnPlayerLeaderChanged().Insert(OnLeaderChanged);
		array<int> connected = {};
		PlayerManager players = GetGame().GetPlayerManager();
		players.GetPlayers(connected);
		RecordPopulation(connected.Count());
		foreach (int playerId : connected)
			OnPlayerCharacterChanged(playerId, players.GetPlayerControlledEntity(playerId));
		PrintFormat("GC | Stats | started mission=%1", m_Batch.m_sMissionId);
	}

	//------------------------------------------------------------------------------------------------
	protected void RefreshAssignment(int playerId)
	{
		if (!IsCollecting() || !GetGame().GetPlayerManager().IsPlayerConnected(playerId))
			return;
		GC_StatsCharacterTracker tracker = m_mTrackers.Get(SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId));
		if (tracker && tracker.GetPlayerId() == playerId)
			tracker.UpdateRole(m_Manager);
		else
			OnPlayerCharacterChanged(playerId, GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId));
	}

	//------------------------------------------------------------------------------------------------
	protected void OnLeaderChanged(int groupId, int leaderId)
	{
		SCR_GroupsManagerComponent groups = SCR_GroupsManagerComponent.GetInstance();
		if (!IsCollecting() || !groups)
			return;
		SCR_AIGroup group = groups.FindGroup(groupId);
		if (group)
		{
			foreach (int member : group.GetPlayerIDs())
				RefreshAssignment(member);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void SampleMovement()
	{
		if (!m_bCollecting || !Replication.IsServer() || GetInstance() != this)
			return;
		float now = GetDuration();
		if (m_Incidents)
			m_Incidents.Sample(now);
		for (int i = m_Moving.Count() - 1; i >= 0; i--)
		{
			GC_StatsCharacterTracker tracker = m_Moving[i];
			if (!tracker || !tracker.SampleMovement(now))
				m_Moving.Remove(i);
		}
		if (m_Moving.IsEmpty())
			GetGame().GetCallqueue().Remove(SampleMovement);
	}

	//------------------------------------------------------------------------------------------------
	//! Durability is independent of character motion. Stop after the empty-server snapshot.
	protected void Checkpoint()
	{
		if (!m_bCollecting || !Replication.IsServer() || GetInstance() != this)
			return;
		if (m_bFlushEmptyPopulation)
		{
			if (!m_Pending || Flush())
				m_bFlushEmptyPopulation = !Flush();
		}
		else if (m_iLastPopulation > 0)
			Flush(true);
		if (m_iLastPopulation > 0 || m_bFlushEmptyPopulation)
			GetGame().GetCallqueue().CallLater(Checkpoint, 30000);
	}

	//------------------------------------------------------------------------------------------------
	protected void RecordPopulation(int count)
	{
		int size = m_Batch.m_aPopulation.Count();
		if (m_iLastPopulation == count)
			return;
		if (count == 0 && m_iLastPopulation > 0)
		{
			m_bFlushEmptyPopulation = true;
			GetGame().GetCallqueue().Remove(Checkpoint);
			GetGame().GetCallqueue().CallLater(Checkpoint, 0);
		}
		else if (count > 0 && m_iLastPopulation <= 0 && !m_bFlushEmptyPopulation)
			GetGame().GetCallqueue().CallLater(Checkpoint, 30000);
		m_iLastPopulation = count;
		if (size >= 4096)
		{
			MarkIncomplete();
			return;
		}
		GC_StatsPopulation point = new GC_StatsPopulation();
		if (size > 0)
			point.m_fFrom = GetDuration();
		point.m_iPlayers = count;
		m_Batch.m_aPopulation.Insert(point);
	}

	//------------------------------------------------------------------------------------------------
	override void OnPlayerConnected(int playerId)
	{
		super.OnPlayerConnected(playerId);
		if (!IsCollecting())
			return;
		array<int> connected = {};
		GetGame().GetPlayerManager().GetPlayers(connected);
		if (!connected.Contains(playerId))
			connected.Insert(playerId);
		RecordPopulation(connected.Count());
	}

	//------------------------------------------------------------------------------------------------
	override void OnPlayerRegistered(int playerId)
	{
		super.OnPlayerRegistered(playerId);
		StartForPlayers();
		if (IsCollecting())
			OnPlayerCharacterChanged(playerId, GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId));
	}

	//------------------------------------------------------------------------------------------------
	override void OnPlayerDisconnected(int playerId, KickCauseCode cause, int timeout)
	{
		super.OnPlayerDisconnected(playerId, cause, timeout);
		foreach (string identity, GC_StatsCharacterTracker tracker : m_mTrackers)
		{
			if (tracker.GetPlayerId() == playerId)
			{
				StopMovement(tracker);
				tracker.Disconnect(GetDuration());
			}
		}
		if (m_bCollecting && Replication.IsServer() && GetInstance() == this)
		{
			array<int> connected = {};
			GetGame().GetPlayerManager().GetPlayers(connected);
			connected.RemoveItem(playerId);
			RecordPopulation(connected.Count());
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Called only by the owning respawn component on authority, immediately before ForceDeath.
	void MarkRespawn(int playerId, IEntity victim)
	{
		GC_StatsCharacterTracker tracker = m_mTrackers.Get(SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId));
		if (!IsCollecting() || !tracker || !victim)
			return;
		if (m_Incidents && InMatch())
			m_Incidents.CheckBeforeRespawn(victim, GetDuration());
		tracker.MarkRespawn(victim);
	}

	//------------------------------------------------------------------------------------------------
	protected GC_StatsEngagement Engagement(EntityID id)
	{
		GC_StatsEngagement current = m_mEngagements.Get(id);
		if (current)
			return current;
		if (m_mEngagements.Count() >= 1024)
		{
			MarkIncomplete();
			return null;
		}
		current = new GC_StatsEngagement();
		m_mEngagements.Set(id, current);
		return current;
	}

	//------------------------------------------------------------------------------------------------
	//! Reuse the event's resolved identities and relation. Keep the same
	//! engine-reported units as the permanent damage log, including overkill.
	void RecordImpact(IEntity victim, GC_StatsPlayer patient, int actorId, GC_SessionEvent hit, BaseDamageContext context)
	{
		if (!m_bInMatch || hit.m_fDamage <= 0 || hit.m_iDamageType == EDamageType.BLEEDING
			|| hit.m_iDamageType == EDamageType.TRUE || m_RecordedDeaths.Contains(victim.GetID()) || !InMatch())
			return;
		GC_StatsPlayer attacker;
		if (hit.m_sActorKind == "player" && !hit.m_sActor.IsEmpty())
			attacker = m_mPlayers.Get(hit.m_sActor);
		if (!attacker && !patient)
			return;
		bool self = (attacker && attacker == patient) || hit.m_sActorEntity == hit.m_sTargetEntity;
		bool friendly = !self && (hit.m_bFriendly || (hit.m_iRelation & SCR_ECharacterDeathStatusRelations.KILLED_BY_FRIENDLY_PLAYER)
			|| (hit.m_iRelation & SCR_ECharacterDeathStatusRelations.KILLED_BY_FRIENDLY_AI));
		if (m_Incidents)
			m_Incidents.Impact(hit, friendly);
		if (patient)
		{
			GC_StatsAssignment assignment = patient.CombatAssignment();
			if (assignment)
			{
				assignment.m_Service.m_fDamageReceived += hit.m_fDamage;
				if (friendly)
					assignment.m_Service.m_fFriendlyDamageReceived += hit.m_fDamage;
			}
		}
		GC_StatsService service;
		if (attacker && !self)
		{
			EnsureAssignment(actorId, attacker);
			service = attacker.CurrentService();
			if (service)
			{
				service.m_fDamageDealt += hit.m_fDamage;
				if (friendly)
					service.m_fFriendlyDamageDealt += hit.m_fDamage;
			}
		}
		EntityID id = victim.GetID();
		GC_StatsEngagement fight = m_mEngagements.Get(id);
		if (friendly || !(hit.m_iRelation & SCR_ECharacterDeathStatusRelations.KILLED_BY_ENEMY_PLAYER))
			service = null;
		if (service)
		{
			if (!fight)
				fight = Engagement(id);
			if (fight)
				fight.RecordContributor(attacker, service, GetDuration(), this);
		}
		if (fight)
		{
			bool head = hit.m_sHitRegion == "head" && context.struckHitZone && context.struckHitZone.GetHealth() <= 0;
			fight.m_fShotMetres = -1;
			vector origin;
			if (service && hit.m_iDamageType == EDamageType.KINETIC && context.damageSource
				&& context.hitPosition.LengthSq() > 0.0001 && m_mShotOrigins.Find(context.damageSource.GetID(), origin)
				&& origin.LengthSq() > 0.0001 && vector.DistanceSq(context.hitPosition, victim.GetOrigin()) <= 25)
				fight.m_fShotMetres = vector.Distance(origin, context.hitPosition);
			fight.RecordImpact(service, GetGame().GetWorld().GetFrameNumber(), hit.m_iSequence, head, !patient);
		}
	}

	//------------------------------------------------------------------------------------------------
	void CancelAidWatch(IEntity victim)
	{
		if (m_Incidents && InMatch())
			m_Incidents.Cancel(victim);
	}

	//------------------------------------------------------------------------------------------------
	void RecordDown(IEntity victim, bool ai)
	{
		if (!victim || !InMatch() || m_RecordedDeaths.Contains(victim.GetID()))
			return;
		if (!ai && m_Incidents)
			m_Incidents.Down(victim);
		GC_StatsEngagement fight = Engagement(victim.GetID());
		if (fight)
			fight.RecordDown(GetGame().GetWorld().GetFrameNumber(), ai);
	}

	//------------------------------------------------------------------------------------------------
	protected void RecordCombatResult(IEntity victim, GC_StatsPlayer killer, GC_StatsPlayer patient, GC_StatsDeath death,
		GC_SessionEvent hit, bool delayed, bool friendly)
	{
		GC_StatsEngagement fight = m_mEngagements.Get(victim.GetID());
		if (fight)
			m_mEngagements.Remove(victim.GetID());
		if (patient)
			patient.m_iKillStreak = 0;
		if (!killer || killer == patient || friendly || !(death.m_iRelation & SCR_ECharacterDeathStatusRelations.KILLED_BY_ENEMY_PLAYER))
			return;
		bool ai = death.m_sVictimKind == "ai";
		if (!ai && death.m_sVictimKind != "player")
			return;
		if (fight)
			fight.AwardAssists(killer, GetDuration(), ai, false);
		GC_StatsAssignment assignment = killer.CombatAssignment();
		bool first = !m_bFirstKill;
		bool firstPlayer = !ai && !m_bFirstPlayerKill;
		m_bFirstKill = true;
		if (!ai)
			m_bFirstPlayerKill = true;
		if (!assignment)
			return;
		GC_StatsService service = assignment.m_Service;
		if (first)
			service.m_bFirstKill = true;
		if (firstPlayer)
			service.m_bFirstPlayerKill = true;

		// Death can follow a bleed-out long after the attacker respawns.
		// Only advance a streak for a living, matching attacking body.
		GC_StatsCharacterTracker tracker = m_mTrackers.Get(killer.m_sIdentity);
		if (tracker && tracker.HasLivingBody() && (!delayed || (hit && hit.m_sActorEntity == tracker.GetLifeId().ToString())))
		{
			killer.m_iKillStreak++;
			service.m_iLongestKillStreak = Math.Max(service.m_iLongestKillStreak, killer.m_iKillStreak);
		}
		GC_SessionEvent evidence;
		bool headshot;
		if (hit && fight && death.m_iDamageEventSequence == hit.m_iSequence && hit.m_sActor == killer.m_sIdentity
			&& fight.m_iImpactSequence == hit.m_iSequence && (hit.m_iRelation & SCR_ECharacterDeathStatusRelations.KILLED_BY_ENEMY_PLAYER))
		{
			bool direct = !delayed && fight.IsDirectHit(GetGame().GetWorld().GetFrameNumber(), hit.m_iSequence);
			if (direct || delayed)
				evidence = hit;
			headshot = direct && fight.m_bDestroyedHead && hit.m_sHitRegion == "head";
		}
		if (evidence)
			service.RecordEnemyKill(ai, evidence, headshot, fight.m_fShotMetres);
	}

	//------------------------------------------------------------------------------------------------
	//! Resolve current vehicle affiliation first, as in the stock XP handler.
	protected int VehicleRelation(Vehicle vehicle, int playerId)
	{
		Faction source = m_Manager.GetPlayerFaction(playerId);
		Faction target = vehicle.GetFaction();
		if (!target)
			target = vehicle.GetDefaultFaction();
		if (!source || !target)
			return 0;
		if (source.IsFactionFriendly(target))
			return -1;
		if (source.IsFactionEnemy(target))
			return 1;
		return 0;
	}

	//------------------------------------------------------------------------------------------------
	void RecordVehicleImpact(Vehicle vehicle, BaseDamageContext context)
	{
		if (!m_bInMatch || context.damageValue <= 0 || !context.instigator || context.damageType == EDamageType.TRUE
			|| context.instigator.GetInstigatorType() != InstigatorType.INSTIGATOR_PLAYER || !InMatch() || m_RecordedDeaths.Contains(vehicle.GetID()))
			return;
		int playerId = context.instigator.GetInstigatorPlayerID();
		if (playerId <= 0 || VehicleRelation(vehicle, playerId) != 1)
			return;
		GC_StatsPlayer player = GetRecordedPlayer(playerId);
		if (!player)
			return;
		EnsureAssignment(playerId, player);
		GC_StatsService service = player.CurrentService();
		if (!service)
			return;
		GC_StatsEngagement fight = Engagement(vehicle.GetID());
		if (fight)
			fight.RecordContributor(player, service, GetDuration(), this);
	}

	//------------------------------------------------------------------------------------------------
	protected void RecordVehicleLoss(Vehicle vehicle, Instigator instigator)
	{
		if (!InMatch() || m_RecordedDeaths.Contains(vehicle.GetID()))
			return;
		GC_StatsEngagement fight = m_mEngagements.Get(vehicle.GetID());
		if (fight)
			m_mEngagements.Remove(vehicle.GetID());
		if (!instigator || instigator.GetInstigatorType() != InstigatorType.INSTIGATOR_PLAYER)
			return;
		int playerId = instigator.GetInstigatorPlayerID();
		if (playerId <= 0)
			return;
		GC_StatsPlayer killer = GetRecordedPlayer(playerId);
		if (!killer)
			return;
		if (m_RecordedDeaths.Count() >= 16384)
		{
			MarkIncomplete();
			return;
		}
		m_RecordedDeaths.Insert(vehicle.GetID());
		EnsureAssignment(playerId, killer);
		GC_StatsService service = killer.CurrentService();
		int relation = VehicleRelation(vehicle, playerId);
		if (relation == 1 && fight)
			fight.AwardAssists(killer, GetDuration(), false, true);
		if (!service)
			return;
		if (relation == 1)
			service.m_iVehicleKills++;
		else if (relation == -1)
			service.m_iFriendlyVehiclesDestroyed++;
	}

	//------------------------------------------------------------------------------------------------
	override void OnControllableDestroyed(notnull SCR_InstigatorContextData instigatorContextData)
	{
		super.OnControllableDestroyed(instigatorContextData);
		if (!TracksLiveCombat())
			return;
		IEntity victim = instigatorContextData.GetVictimEntity();
		Vehicle vehicle = Vehicle.Cast(victim);
		if (vehicle)
		{
			RecordVehicleLoss(vehicle, instigatorContextData.GetInstigator());
			return;
		}
		if (!victim || !ChimeraCharacter.Cast(victim) || victim.FindComponent(GC_LobbySpectatorBodyComponent)
			|| m_RecordedDeaths.Contains(victim.GetID()))
			return;
		GC_StatsPlayer victimRecord = CombatPlayer(instigatorContextData.GetVictimPlayerID());
		GC_StatsCharacterTracker tracker = m_mLives.Get(victim.GetID());
		if (tracker)
			victimRecord = tracker.GetRecord();
		GC_StatsPlayer killerRecord = CombatPlayer(instigatorContextData.GetKillerPlayerID());
		if (m_bLiveCombatOnly && victimRecord && instigatorContextData.GetKillerPlayerID() == instigatorContextData.GetVictimPlayerID())
			killerRecord = victimRecord;
		UpdateAssignment(instigatorContextData.GetVictimPlayerID(), victimRecord);
		UpdateAssignment(instigatorContextData.GetKillerPlayerID(), killerRecord);
		GC_StatsDeath death = new GC_StatsDeath();
		death.m_iRelation = instigatorContextData.GetVictimKillerRelation();
		IEntity killer = instigatorContextData.GetKillerEntity();
		if (killer)
			death.m_fDistance = vector.Distance(victim.GetOrigin(), killer.GetOrigin());
		if (tracker)
		{
			death.m_sWeapon = tracker.GetDamageWeapon(instigatorContextData.GetKillerPlayerID(), victim);
			death.m_sCause = tracker.GetDeathCause(victim);
		}
		// A disconnected player's tracked body remains a player victim, not an AI kill.
		if (victimRecord || instigatorContextData.GetVictimPlayerID() > 0)
			death.m_sVictimKind = "player";
		else if (instigatorContextData.GetVictimCharacterControlType() == SCR_ECharacterControlType.AI)
			death.m_sVictimKind = "ai";
		if (killerRecord)
			death.m_sKillerKind = "player";
		else if (instigatorContextData.GetKillerCharacterControlType() == SCR_ECharacterControlType.AI)
			death.m_sKillerKind = "ai";
		if (victim.GetPrefabData())
			death.m_sVictimPrefab = victim.GetPrefabData().GetPrefabName();
		if (killer && killer.GetPrefabData())
			death.m_sKillerPrefab = killer.GetPrefabData().GetPrefabName();
		if (death.m_sCreditSource.IsEmpty() && ((killerRecord && killerRecord != victimRecord) || death.m_sKillerKind == "ai"))
			death.m_sCreditSource = "engine";
		if (death.m_sCause.IsEmpty() || death.m_sCause == "other")
		{
			SCR_CharacterDamageManagerComponent damageManager = SCR_CharacterDamageManagerComponent.Cast(victim.FindComponent(SCR_CharacterDamageManagerComponent));
			if (damageManager && damageManager.GetBloodHitZone() && damageManager.GetBloodHitZone().GetDamageState() == ECharacterBloodState.DESTROYED)
				death.m_sCause = "bleeding";
			else if (killer == victim)
				death.m_sCause = "suicide";
		}
		GC_SessionLogComponent logs = GC_SessionLogComponent.GetInstance();
		GC_SessionEvent lastDamage;
		if (logs)
			lastDamage = logs.GetLastMeaningfulDamage(victim);
		// Resolve delayed credit before any totals or persisted records are produced.
		bool delayed = lastDamage && (death.m_sCause == "respawn" || death.m_sCause == "bleeding" || death.m_sCause == "suicide");
		if (delayed)
		{
			killerRecord = m_mPlayers.Get(lastDamage.m_sActor);
			death.m_sKillerKind = lastDamage.m_sActorKind;
			death.m_sKiller = lastDamage.m_sActor;
			death.m_sKillerName = lastDamage.m_sActorName;
			death.m_sKillerPrefab = lastDamage.m_sActorPrefab;
			death.m_sWeapon = lastDamage.m_sWeapon;
			death.m_fDistance = lastDamage.m_fDistance;
			death.m_iRelation = lastDamage.m_iRelation;
			death.m_iDamageEventSequence = lastDamage.m_iSequence;
			death.m_sCreditSource = "lastDamage";
		}
		bool matchingDamage;
		if (lastDamage)
		{
			if (delayed)
				matchingDamage = true;
			else if (killerRecord)
				matchingDamage = lastDamage.m_sActor == killerRecord.m_sIdentity;
			else if (killer)
				matchingDamage = lastDamage.m_sActorEntity == killer.GetID().ToString();
		}
		if (matchingDamage)
		{
			if (death.m_sWeapon.IsEmpty())
				death.m_sWeapon = lastDamage.m_sWeapon;
			death.m_iDamageEventSequence = lastDamage.m_iSequence;
		}

		bool teamKill = (death.m_iRelation & SCR_ECharacterDeathStatusRelations.KILLED_BY_FRIENDLY_PLAYER) != 0;
		if (delayed)
			teamKill = lastDamage.m_bFriendly;
		if (!victimRecord && !killerRecord && death.m_sVictimKind != "ai")
			return;
		if (m_RecordedDeaths.Count() >= 16384)
		{
			MarkIncomplete();
			m_AIStats.MarkIncomplete();
			return;
		}
		m_RecordedDeaths.Insert(victim.GetID());
		if (m_bInMatch && m_bCollecting)
			RecordCombatResult(victim, killerRecord, victimRecord, death, lastDamage, delayed, teamKill);
		if (!m_bLiveCombatOnly)
		{
			GC_SessionEvent creditedHit;
			if (delayed)
				creditedHit = lastDamage;
			bool enemyAIKill = m_bInMatch && (death.m_iRelation & SCR_ECharacterDeathStatusRelations.KILLED_BY_ENEMY_AI);
			m_AIStats.RecordDeath(victim, killer, death.m_sVictimKind, death.m_sKillerKind, creditedHit, enemyAIKill);
			if (victimRecord)
			{
				bool byPlayer = killerRecord && killerRecord != victimRecord;
				bool byAI = death.m_sKillerKind == "ai";
				victimRecord.RecordDeath(byPlayer, byAI);
				GC_StatsAssignment victimAssignment = victimRecord.CombatAssignment();
				if (m_bInMatch && victimAssignment)
					victimAssignment.m_Service.RecordDeath(byPlayer, byAI, teamKill, death.m_iRelation);
				if (victimAssignment && !victimRecord.m_ActiveAssignment)
					victimAssignment.RecordDeath(byPlayer, byAI);
			}
			if (killerRecord && killerRecord != victimRecord && death.m_sVictimKind != "other")
			{
				bool aiVictim = death.m_sVictimKind == "ai";
				killerRecord.RecordKill(aiVictim, teamKill);
				GC_StatsAssignment killerAssignment = killerRecord.CombatAssignment();
				if (m_bInMatch && killerAssignment)
					killerAssignment.m_Service.RecordKill(aiVictim, teamKill, death.m_iRelation);
				// A disconnected attacker has no open interval to receive later counter differences.
				if (killerAssignment && !killerRecord.m_ActiveAssignment)
					killerAssignment.RecordKill(aiVictim, teamKill);
			}
			death.m_iSequence = ++m_iDeathSequence;
			death.m_fMissionSeconds = GetGame().GetWorld().GetWorldTime() * 0.001 - m_fStarted;
		}
		if (victimRecord)
		{
			death.m_sVictim = victimRecord.m_sIdentity;
			death.m_sVictimName = victimRecord.m_sName;
		}
		if (killerRecord)
		{
			death.m_sKiller = killerRecord.m_sIdentity;
			death.m_sKillerName = killerRecord.m_sName;
		}
		if (death.m_sVictimKind == "ai")
		{
			death.m_sVictim = "ai:" + victim.GetID().ToString();
			death.m_sVictimName = "AI";
		}
		if (death.m_sKillerKind == "ai" && !delayed)
		{
			death.m_sKillerName = "AI";
			if (killer)
				death.m_sKiller = "ai:" + killer.GetID().ToString();
		}
		if (logs)
		{
			string type = "death";
			if (killerRecord && killerRecord != victimRecord)
			{
				type = "kill";
				if (victimRecord && teamKill)
					type = "teamKill";
				else if (death.m_sVictimKind == "ai")
					type = "aiKill";
			}
			GC_SessionEvent entry = logs.CreateEvent(type, instigatorContextData.GetKillerPlayerID(), instigatorContextData.GetVictimPlayerID());
			entry.m_sTargetEntity = victim.GetID().ToString();
			if (killer && !delayed)
				entry.m_sActorEntity = killer.GetID().ToString();
			if (delayed)
			{
				entry.m_sActorEntity = lastDamage.m_sActorEntity;
				entry.m_sActorFaction = lastDamage.m_sActorFaction;
				entry.m_aActorPosition.Copy(lastDamage.m_aActorPosition);
			}
			entry.m_iRelation = death.m_iRelation;
			entry.m_sActor = death.m_sKiller;
			entry.m_sActorName = death.m_sKillerName;
			entry.m_sTarget = death.m_sVictim;
			entry.m_sTargetName = death.m_sVictimName;
			entry.m_sActorKind = death.m_sKillerKind;
			entry.m_sTargetKind = death.m_sVictimKind;
			entry.m_sActorPrefab = death.m_sKillerPrefab;
			entry.m_sTargetPrefab = death.m_sVictimPrefab;
			entry.m_sWeapon = death.m_sWeapon;
			entry.m_fDistance = death.m_fDistance;
			entry.m_sDeathCause = death.m_sCause;
			entry.m_sCreditSource = death.m_sCreditSource;
			entry.m_iDamageEventSequence = death.m_iDamageEventSequence;
			entry.m_LastDamage = lastDamage;
			if (matchingDamage)
				entry.m_sProjectile = lastDamage.m_sProjectile;
			if (death.m_sCause == "respawn")
				entry.m_sDetail = "Respawn selected";
			else if (death.m_sCause == "bleeding")
				entry.m_sDetail = "Bled to death";
			if (delayed)
				entry.m_sDetail += " | last attacker credited";
			logs.RecordDeath(entry, victim, killer);
		}
		// AI-only deaths belong in the session event feed, not player statistics.
		if (m_bLiveCombatOnly || (!victimRecord && !killerRecord))
			return;
		if (m_Batch.m_aDeaths.Count() >= MAX_PENDING_DEATHS)
		{
			if (m_Batch.m_bComplete)
				Print("GC | Stats | death queue full; history marked incomplete", LogLevel.ERROR);
			m_Batch.m_bComplete = false;
			return;
		}
		m_Batch.m_aDeaths.Insert(death);
	}

	//------------------------------------------------------------------------------------------------
	override void OnControllableSpawned(IEntity entity)
	{
		super.OnControllableSpawned(entity);
		ObserveControllable(entity);
	}

	//------------------------------------------------------------------------------------------------
	//! Some authored AI already exist when the mode first receives spawn notifications.
	void ObserveControllable(IEntity entity, bool deployedAI = false)
	{
		if (!Replication.IsServer() || GetInstance() != this || (!ChimeraCharacter.Cast(entity) && !Vehicle.Cast(entity))
			|| entity.FindComponent(GC_LobbySpectatorBodyComponent) || (m_Batch && !m_bCollecting && !m_bLiveCombatOnly))
			return;
		// A deployed AI faction can legitimately finish the match without firing a round.
		if (deployedAI)
			m_AIStats.AIStats(entity);
		if (m_mDamageObservers.Contains(entity.GetID()))
			return;
		GC_StatsAIDamageTracker observer = new GC_StatsAIDamageTracker();
		observer.Start(this, entity);
		m_mDamageObservers.Set(entity.GetID(), observer);
	}

	//------------------------------------------------------------------------------------------------
	//! Native possession and retained player lives take precedence over AI classification.
	bool IsPlayerCharacter(IEntity entity)
	{
		if (GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(entity) > 0)
			return true;
		return m_mLives.Get(entity.GetID()) != null;
	}

	//------------------------------------------------------------------------------------------------
	override void OnControllableDeleted(IEntity entity)
	{
		if (entity)
		{
			GC_StatsAIDamageTracker observer = m_mDamageObservers.Get(entity.GetID());
			if (observer)
				observer.Detach();
			m_mDamageObservers.Remove(entity.GetID());
			GC_SessionLogComponent logs = GC_SessionLogComponent.GetInstance();
			if (logs)
				logs.ForgetDamage(entity);
			m_RecordedDeaths.RemoveItem(entity.GetID());
			m_mEngagements.Remove(entity.GetID());
			GC_StatsCharacterTracker tracker = m_mLives.Get(entity.GetID());
			if (tracker)
			{
				m_mLives.Remove(entity.GetID());
				ReleaseBody(tracker);
			}
		}
		super.OnControllableDeleted(entity);
	}

	//------------------------------------------------------------------------------------------------
	protected void PublishScheduled()
	{
		if (m_Pending && m_bCollecting && Replication.IsServer() && GetInstance() == this)
			Flush(true);
	}

	protected bool Flush(bool staged = false)
	{
		if (!m_Batch)
			return false;
		if (!m_Pending)
		{
			m_Batch.m_fDuration = GetDuration();
			SyncAssignments();
			JsonSaveContext context = new JsonSaveContext();
			m_Batch.Write(context);
			m_Pending = GC_StatsOutbox.Freeze(context);
			if (!m_Pending)
			{
				Print("GC | Stats | serialization failed; retaining all pending events", LogLevel.ERROR);
				return false;
			}
			m_iPendingDeathCount = m_Batch.m_aDeaths.Count();
			m_bPendingFinal = m_Batch.m_bFinal;
			// Defer I/O until after the roster has been encoded. Later changes
			// accumulate behind this immutable snapshot as before.
			if (staged)
			{
				GetGame().GetCallqueue().CallLater(PublishScheduled, 1);
				return true;
			}
		}
		string path = string.Format("%1/%2-%3.json", OUTBOX, m_Batch.m_sMissionId, m_Batch.m_iRevision);
		GC_EStatsPublication result = m_Pending.PublishPending(path, staged);
		if (result == GC_EStatsPublication.FAILED)
		{
			FileIO.MakeDirectory(OUTBOX);
			if (!m_bWriteFailureLogged)
				PrintFormat("GC | Stats | outbox write failed path=%1; retaining pending events", path, level: LogLevel.ERROR);
			m_bWriteFailureLogged = true;
			return false;
		}
		if (result == GC_EStatsPublication.PENDING)
		{
			GetGame().GetCallqueue().CallLater(PublishScheduled, 1);
			return true;
		}
		m_bWriteFailureLogged = false;
		m_Batch.m_iRevision++;
		// A retry can accumulate later deaths behind the immutable revision.
		if (m_iPendingDeathCount > 0)
		{
			int remaining = m_Batch.m_aDeaths.Count() - m_iPendingDeathCount;
			for (int index; index < remaining; index++)
				m_Batch.m_aDeaths[index] = m_Batch.m_aDeaths[index + m_iPendingDeathCount];
			m_Batch.m_aDeaths.Resize(remaining);
		}
		m_Pending = null;
		if (m_Batch.m_bFinal && !m_bPendingFinal)
			return Flush();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	void FreezeDetails()
	{
		if (!Replication.IsServer() || GetInstance() != this || m_bLiveCombatOnly)
			return;
		m_bLiveCombatOnly = true;
		if (!m_bCollecting)
			return;
		SampleMovement();
		m_Batch.m_fDuration = GetDuration();
		m_Batch.m_bComplete = false;
		SyncAssignments();
		Stop();
		m_mProjectileWeapons.Clear();
		m_mShotOrigins.Clear();
		m_aProjectileOrder.Clear();
		// Publish any immutable revision before the frozen checkpoint.
		if (!FlushFrozen())
			GetGame().GetCallqueue().CallLater(RetryFrozen, 30000, true);
	}

	//------------------------------------------------------------------------------------------------
	protected bool FlushFrozen()
	{
		if (m_Pending && !Flush())
			return false;
		return Flush();
	}

	//------------------------------------------------------------------------------------------------
	protected void RetryFrozen()
	{
		if (GetInstance() != this || !m_bLiveCombatOnly || FlushFrozen())
			GetGame().GetCallqueue().Remove(RetryFrozen);
	}

	//------------------------------------------------------------------------------------------------
	override void OnGameModeEnd(SCR_GameModeEndData data)
	{
		super.OnGameModeEnd(data);
		// Defer until all POSTGAME listeners, including the objective snapshot, have finished.
		// Disabled collectors still send the mission result and game clock.
		if (Replication.IsServer() && GC_LobbyGameMode.GetGameMode() == GetOwner())
			GetGame().GetCallqueue().CallLater(GC_MissionStatsComponent.Cast(this).PublishDebrief, 0);
		if ((!m_bCollecting && !m_bLiveCombatOnly) || !Replication.IsServer() || GetInstance() != this)
			return;
		if (m_bLiveCombatOnly)
		{
			m_bLiveCombatOnly = false;
			Stop();
			if (m_Batch)
				Finalize();
			return;
		}
		m_Batch.m_fDuration = GetDuration();
		FinishMatchObservation();
		SyncAssignments();
		Stop();
		m_bAwaitingFinal = true;
		BuildDebriefs();
		// Give owners a bounded window to submit their last radio sample; gameplay counters are frozen.
		GetGame().GetCallqueue().CallLater(Finalize, 2000, false);
	}

	//------------------------------------------------------------------------------------------------
	protected void Finalize()
	{
		m_bAwaitingFinal = false;
		SyncAssignments();
		m_Batch.m_bFinal = true;
		if (!m_AllReport)
			BuildDebriefs();
		foreach (string identity, GC_StatsDebrief personal : m_mPersonalReports)
			personal.Seal(true);
		foreach (string key, GC_StatsDebrief faction : m_mFactionReports)
			faction.Seal(false);
		m_AllReport.Seal(false);
		if (!Flush())
			GetGame().GetCallqueue().CallLater(RetryFinal, 30000, true);
	}

	//------------------------------------------------------------------------------------------------
	protected void RetryFinal()
	{
		if (GetInstance() != this || Flush())
			GetGame().GetCallqueue().Remove(RetryFinal);
	}

	//------------------------------------------------------------------------------------------------
	protected void SyncAssignments()
	{
		foreach (string identity, GC_StatsCharacterTracker tracker : m_mTrackers)
			tracker.SyncRole(m_Batch.m_fDuration);
		foreach (GC_StatsPlayer player : m_Batch.m_aPlayers)
			player.SyncAssignment(m_Batch.m_fDuration);
	}

	//------------------------------------------------------------------------------------------------
	protected void Stop()
	{
		StopMatchListeners();
		m_bCollecting = false;
		GC_SessionLogComponent logs = GC_SessionLogComponent.GetInstance();
		if (logs && !m_bLiveCombatOnly)
			logs.ClearDamageCredit();
		if (GetGame())
		{
			GetGame().GetCallqueue().Remove(SampleMovement);
			GetGame().GetCallqueue().Remove(Checkpoint);
			GetGame().GetCallqueue().Remove(PublishScheduled);
		}
		m_Moving.Clear();
		if (m_Manager)
		{
			m_Manager.m_OnLobbyPhaseChanged.Remove(OnStatsPhase);
			m_Manager.m_OnPlayerAffiliationChanged.Remove(RefreshAssignment);
			SCR_AIGroup.GetOnPlayerLeaderChanged().Remove(OnLeaderChanged);
		}
		foreach (string identity, GC_StatsCharacterTracker tracker : m_mTrackers)
			tracker.Detach();
		m_mLives.Clear();
		m_mTrackers.Clear();
		m_Manager = null;
		if (m_bLiveCombatOnly)
			return;
		if (GetGame())
			GetGame().GetCallqueue().Remove(RetryFrozen);
		foreach (EntityID entityId, GC_StatsAIDamageTracker observer : m_mDamageObservers)
			observer.Detach();
		m_mDamageObservers.Clear();
	}

	//------------------------------------------------------------------------------------------------
	override void OnGameEnd()
	{
		GC_MissionStatsComponent.Cast(this).StopDebrief();
		if (m_bCollecting)
			SampleMovement();
		if (m_bAwaitingFinal)
			Finalize();
		else if (IsCollecting())
		{
			if (!m_Pending || Flush())
				Flush();
		}
		else if (m_Pending)
			Flush();
		m_bLiveCombatOnly = false;
		Stop();
		GetGame().GetCallqueue().Remove(Finalize);
		GetGame().GetCallqueue().Remove(RetryFinal);
		super.OnGameEnd();
	}

	//------------------------------------------------------------------------------------------------
	void ~GC_MissionStatsComponent()
	{
		m_bLiveCombatOnly = false;
		Stop();
		if (GetGame())
		{
			GetGame().GetCallqueue().Remove(RetryFinal);
			GetGame().GetCallqueue().Remove(Finalize);
		}
	}
}
