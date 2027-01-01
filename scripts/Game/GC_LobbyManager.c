class GC_LobbyManagerClass : SCR_BaseGameModeComponentClass
{
}

class GC_LobbyManager : SCR_BaseGameModeComponent
{
	[Attribute("", UIWidgets.Object, "Add a mission event with conditions and actions. No conditions means always true. Top-level events with no conditions run at match start. Add Game Mode State to require a particular phase.", category: "GC Lobby")]
	protected ref array<ref GC_EventDefinition> m_aMissionEvents;

	[Attribute("", UIWidgets.Object, "Faction tasks shown in briefing, the native task journal and debrief. Update them from mission events with Objective Action.", category: "GC Lobby")]
	protected ref array<ref GC_MissionObjective> m_aObjectives;

	[Attribute("", UIWidgets.Object, "Optional debrief grading. Explicit mission results take precedence. Defaults use objective scores, then a two-sided starting loss estimate.", category: "GC Lobby")]
	protected ref GC_ResultRules m_ResultRules;

	[Attribute("", UIWidgets.Object, "Optional mission memory. Each flag remembers accepted calls. Set Repeatable and Conditions to control future calls; Call Flag notifies dependent events and flags.", category: "GC Lobby")]
	protected ref array<ref GC_MissionFlag> m_aMissionFlags;

	[Attribute("", UIWidgets.Object, "Optional ordered area observers that publish flag changes during staging and Match.", category: "GC Lobby")]
	protected ref array<ref GC_AreaFlagObserver> m_aAreaFlagObservers;

	[Attribute("", UIWidgets.Object, "Optional ordered definitions that compute mission flags from other flags.", category: "GC Lobby")]
	protected ref array<ref GC_DerivedMissionFlag> m_aDerivedMissionFlags;

	[Attribute("", UIWidgets.Object, "Server-authoritative briefing definitions", category: "GC Lobby")]
	protected ref array<ref GC_Briefing> m_aBriefings;

	protected ref GC_LobbyBriefingCatalog m_BriefingCatalog;

	protected GC_LobbyBriefingCatalog GetBriefingCatalog()
	{
		if (!m_BriefingCatalog)
		{
			if (!m_aBriefings)
				m_aBriefings = {};
			// Share the authored array with runtime updates and replicated snapshots.
			m_BriefingCatalog = new GC_LobbyBriefingCatalog(m_aBriefings);
		}
		return m_BriefingCatalog;
	}

	[Attribute("", UIWidgets.Object, "GC Lobby scenario parameter definitions", category: "GC Lobby")]
	protected ref array<ref GC_LobbyParameterDefinition> m_aParameters;

	protected ref GC_LobbyParameterCatalog m_ParameterCatalog;

	[Attribute("120", UIWidgets.EditBox, "Seconds after briefing begins before CO parameters lock; mission start locks earlier", params: "30 3600 1")]
	protected int m_iParameterLockSeconds;

	[Attribute("0", UIWidgets.CheckBox, "Keep the normal role icon for faction commanders in slot and voice lists. Command permissions are unchanged.", category: "GC Lobby")]
	protected bool m_bHideCommanderStar;

	bool ShowCommanderStar()
	{
		return !m_bHideCommanderStar;
	}

	[Attribute("1", UIWidgets.CheckBox, "Allow these mission events to run on the server in their matching mission phases. An empty mission event list does nothing.")]
	protected bool m_bMissionEventsEnabled;

	protected string m_sEndMessage;
	protected ref GC_ManualResult m_ManualResult;

	protected const ResourceName SPECTATOR_PREFAB = "{8A578DE95771CC1D}Prefabs/Characters/Core/Character_Spectator.et";
	protected const float SPECTATOR_CLEARANCE_SQ = 0.2 * 0.2;
	protected const ResourceName DEFAULT_FORMATION_SOURCE = "{E0A05C76552E7F58}Prefabs/AI/SCR_AIWorld.et";
	protected const string DEFAULT_FORMATION_NAME = "File";
	protected const int JIP_REFERENCE_RETRY_MS = 1000;
	protected const int PLAYER_CATCHUP_RETRY_MS = 250;
	protected const int PLAYER_CATCHUP_MAX_RETRIES = 8;
	protected const int PLAYER_CATCHUP_BATCH_SIZE = 4;
	protected const int PLAYER_HANDOFF_INTERVAL_MS = 50;
	protected const int SPECTATOR_RETIRE_DELAY_MS = 2000;
	protected const int ROLE_PRESENTATION_RETRY_MS = 100;
	protected const int ROLE_PRESENTATION_MAX_RETRIES = 20;

    //! Game-mode setting: group headers in the voice list may be selectable
    //! without changing the player's lobby slot or base-game group.
    [Attribute("1", UIWidgets.CheckBox, "Allow group voice-channel selection")]
    protected bool m_bVoiceGroupHeaderSwitchesGroup;

	//! Game-mode setting: faction-assigned players who are still in Global when
	//! briefing begins are moved to their base-game group by default, or to HQ.
	[Attribute("0", UIWidgets.ComboBox, "Default faction voice channel during briefing", enumType: GC_EBriefingVoiceChannel)]
	protected GC_EBriefingVoiceChannel m_eBriefingDefaultVoiceChannel;

	[Attribute("0", UIWidgets.CheckBox, "Follow living teammates only. Without a teammate, spectators can look around from the spot where they died.")]
	protected bool m_bSpectateTeammatesOnly;

	//! Server-side grace period for reconnecting to a claimed slot.
	[Attribute("120", UIWidgets.EditBox, "Reconnect grace period in seconds (0 releases immediately)")]
	protected int m_iSlotReservationTimeoutSeconds;

	[Attribute("-2", UIWidgets.EditBox, "Match reconnect grace in seconds. -2 uses the same policy in every phase. -1 keeps the slot indefinitely.")]
	protected int m_iMatchSlotReservationTimeoutSeconds;

	[Attribute("1", UIWidgets.CheckBox, "Start lobby slots locked. Admins can unlock all slots with the padlock in Lobby.")]
	protected bool m_bSlotsStartLocked;

	[Attribute("{E0A05C76552E7F58}Prefabs/AI/SCR_AIWorld.et", UIWidgets.ResourcePickerThumbnail, "AI world resource used only as a formation-data source", params: "et")]
	protected ResourceName m_sFormationSource;

	[Attribute("File", UIWidgets.EditBox, "Formation name used when a group formation is unavailable")]
	protected string m_sDefaultFormation;

	protected ref GC_MissionRuleEngine m_MissionRuleEngine;
	protected ref GC_MissionCasualtyTracker m_MissionCasualties;
	protected float m_fMissionRulesStartedAt;
	protected float m_fMissionWake = -1;
	protected bool m_bMissionRulesStarted;

	//! Authority-only policy for slots added after an all-slot action; -1 uses authoring.
	protected int m_iNewSlotLockOverride = -1;
	protected bool m_bPublishingSlotBatch;

	protected ref map<string, ref GC_FactionReadiness> m_mFactionReadiness = new map<string, ref GC_FactionReadiness>();
	protected int m_iFactionReadinessRevision;
	protected SCR_EGameModeState m_ClockPhase = -1;
	protected WorldTimestamp m_PhaseStartedAt;
	ref ScriptInvoker<int> m_OnFactionReadinessChanged = new ScriptInvoker<int>();

	protected ref GC_LobbyRoster m_Roster = new GC_LobbyRoster();
	protected ref GC_LobbyVoiceState m_VoiceState = new GC_LobbyVoiceState();
	protected ref map<int, float> m_mPriorityVoiceExpiry = new map<int, float>();
	protected ref GC_SlotLotteryRuntime m_SlotLotteries;
	ref ScriptInvoker m_OnSlotLotteriesChanged = new ScriptInvoker();
	//! 0 follows the phase, 1 locks faction switching, 2 permits switching.
	protected int m_iFactionLockOverride;
	protected bool m_bEnforceFactionBalance = true;
	protected int m_iFactionRulesRevision;
	//! Mission-local permission exceptions, never faction ownership.
	protected ref array<string> m_aFactionUnlockedIdentities = {};
	ref ScriptInvoker<int> m_OnFactionRulesChanged = new ScriptInvoker<int>();
    //! Narrow presentation events. Payloads identify the changed authoritative
    //! record; consumers re-query base-game state and update only affected widgets.
    ref ScriptInvoker<int> m_OnRegistryReset = new ScriptInvoker<int>();
    ref ScriptInvoker<int> m_OnPlayerConnected = new ScriptInvoker<int>();
    ref ScriptInvoker<int> m_OnPlayerDisconnected = new ScriptInvoker<int>();
	[RplProp(onRplName: "OnConnectionCountChanged")]
	protected int m_iConnectionCount;
	ref ScriptInvoker m_OnConnectionCountChanged = new ScriptInvoker();
	//! Idempotent UI removal. Native disconnect and replicated cleanup can arrive in either order.
	ref ScriptInvoker<int> m_OnRosterPlayerRemoved = new ScriptInvoker<int>();
    ref ScriptInvoker<int> m_OnPlayerAffiliationChanged = new ScriptInvoker<int>();
    ref ScriptInvoker<Faction> m_OnFactionTopologyChanged = new ScriptInvoker<Faction>();
    ref ScriptInvoker<Faction> m_OnFactionPresentationChanged = new ScriptInvoker<Faction>();
    ref ScriptInvoker<GC_Slot> m_OnSlotPresentationChanged = new ScriptInvoker<GC_Slot>();
    ref ScriptInvoker<int> m_OnVoiceAssignmentChanged = new ScriptInvoker<int>();
	ref ScriptInvoker m_OnPriorityVoiceChanged = new ScriptInvoker();
    ref ScriptInvoker<int> m_OnVoiceTopologyChanged = new ScriptInvoker<int>();
    ref ScriptInvoker<int> m_OnPlayerRoleChanged = new ScriptInvoker<int>();
    //! Signals that the complete local briefing view changed. Consumers re-query
    //! this manager and current authoritative faction state.
    ref ScriptInvoker<int> m_OnBriefingsChanged = new ScriptInvoker<int>();
	ref ScriptInvoker<int> m_OnBriefingMarkersChanged = new ScriptInvoker<int>();
	ref ScriptInvoker<SCR_EGameModeState> m_OnLobbyPhaseChanged = new ScriptInvoker<SCR_EGameModeState>();
	ref ScriptInvoker<int> m_OnScenarioParametersChanged = new ScriptInvoker<int>();
	protected ref GC_PlayerFormationCatalog m_FormationCatalog = new GC_PlayerFormationCatalog();
	static const int MAX_ROSTER_SLOTS = 512;
	protected SCR_AIGroup m_DuplicateSource;

	protected ref array<ref GC_PlayerGroupSpawnTransform> m_aGroupSpawnTransforms = {};
	protected bool m_bShutdown;
	protected bool m_bFormationDefaultLogged;
	protected bool m_bFormationFallbackLogged;
	protected ref map<int, IEntity> m_mLobbySpectators = new map<int, IEntity>();
	protected ref map<UUID, IEntity> m_mReservedSpectators = new map<UUID, IEntity>();
	protected ref array<GC_Slot> m_aPendingBriefingSpawns = {};
	protected ref array<int> m_aPendingPlayerCatchUps = {};
	protected ref array<int> m_aRetryPlayerCatchUps = {};
	protected ref map<int, int> m_mPlayerCatchUpAttempts = new map<int, int>();
	//! Transport-convergence hints only. Never consulted for authorization or UI state.
	protected ref map<int, EPlayerRole> m_mPendingRoles = new map<int, EPlayerRole>();
	protected ref map<int, int> m_mPendingRoleAttempts = new map<int, int>();
	protected ref set<int> m_sPendingAffiliationPlayers = new set<int>();
	protected ref set<Faction> m_sPendingFactionPresentation = new set<Faction>();
	protected bool m_bCallsignOrderChanged;
	//! Cleanup ownership only; membership remains in the native groups manager.
	protected ref set<SCR_AIGroup> m_NativeGroupRegistrations = new set<SCR_AIGroup>();
	protected bool m_bBriefingSpawnQueued;
	protected bool m_bCatchUpQueued;
	protected bool m_bStartGamePending;
	protected static const int READY_COUNTDOWN_SECONDS = 10;
	protected static const int MAX_READY_TRANSIT_MS = 250;
	protected float m_fReadyDeadline;
	protected WorldTimestamp m_EndingDeadline;
	protected string m_sEndingTitle;
	protected int m_iEndingGeneration;
	protected bool m_bStartRequiresReadiness;
	protected int m_iStartRequester;
	protected UUID m_sStartRequesterIdentity;

	//------------------------------------------------------------------------------------------------
	protected static ref ScriptInvoker s_MissionStateChanged = new ScriptInvoker();

	//------------------------------------------------------------------------------------------------
	static ScriptInvoker GetMissionStateChanged()
	{
		return s_MissionStateChanged;
	}

	//------------------------------------------------------------------------------------------------
	protected void PublishMissionStateChanged()
	{
		s_MissionStateChanged.Invoke();
	}

	//------------------------------------------------------------------------------------------------
	bool AreMissionInteractionsActive()
	{
		return HasMissionRuleAuthority() && m_bMissionEventsEnabled && GetLobbyPhase() == SCR_EGameModeState.GAME
			&& m_MissionRuleEngine && m_MissionRuleEngine.IsRunning();
	}

	//------------------------------------------------------------------------------------------------
	void QueueInteractionRemoval()
	{
		if (!AreMissionInteractionsActive())
			return;
		GetGame().GetCallqueue().Remove(RefreshRemovedInteraction);
		GetGame().GetCallqueue().CallLater(RefreshRemovedInteraction, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void RefreshRemovedInteraction()
	{
		NotifyMissionInteraction("");
	}

	//------------------------------------------------------------------------------------------------
	void NotifyMissionInteraction(string callFlag)
	{
		if (AreMissionInteractionsActive())
			m_MissionRuleEngine.NotifyInteraction(callFlag);
	}

	//------------------------------------------------------------------------------------------------
	protected bool HasMissionRuleAuthority()
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		return !m_bShutdown && Replication.IsServer() && mode && mode == GetOwner() && GC_LobbyPhase.IsValid(mode.GetState());
	}

	//------------------------------------------------------------------------------------------------
	//! Trusted server extension point, not a player RPC or admin command.
	bool SendTestEvent(string name)
	{
		if (!HasMissionRuleAuthority() || !m_bMissionEventsEnabled || !m_MissionRuleEngine)
			return false;
		return m_MissionRuleEngine.SendTestEvent(name);
	}

	//------------------------------------------------------------------------------------------------
	bool GetFlag(string name)
	{
		return m_MissionRuleEngine && m_MissionRuleEngine.GetFlag(name);
	}

	//------------------------------------------------------------------------------------------------
	//! Trusted server extension point, not a player RPC.
	bool CallFlag(string name)
	{
		if (!HasMissionRuleAuthority() || !m_bMissionEventsEnabled || !m_MissionRuleEngine)
			return false;
		return m_MissionRuleEngine.CallFlag(name);
	}

	//------------------------------------------------------------------------------------------------
	//! Trusted server extension point, not a player RPC.
	bool ResetFlag(string name)
	{
		if (!HasMissionRuleAuthority() || !m_bMissionEventsEnabled || !m_MissionRuleEngine)
			return false;
		return m_MissionRuleEngine.ResetFlag(name);
	}

	//------------------------------------------------------------------------------------------------
	int GetFlagCallCount(string name)
	{
		if (!m_MissionRuleEngine)
			return 0;
		return m_MissionRuleEngine.GetFlagCallCount(name);
	}

	//------------------------------------------------------------------------------------------------
	int GetRunCount()
	{
		if (!m_MissionRuleEngine)
			return 0;
		return m_MissionRuleEngine.GetRunCount();
	}

	//------------------------------------------------------------------------------------------------
	protected void StartMissionRules()
	{
		if (m_bMissionRulesStarted || !m_bMissionEventsEnabled || !HasMissionRuleAuthority())
			return;

		GC_LobbySetupGateComponent setup = GC_LobbySetupGateComponent.Cast(GetOwner().FindComponent(GC_LobbySetupGateComponent));
		if (!m_aMissionEvents)
			m_aMissionEvents = {};
		array<ref GC_EventDefinition> definitions = m_aMissionEvents;
		if (setup && setup.ProvidesMatchEvents())
		{
			if (GetLobbyPhase() != SCR_EGameModeState.GAME || !setup.IsLobbySetupReady())
				return;
			array<ref GC_EventDefinition> generated = setup.GetMatchEvents();
			if (!generated || generated.IsEmpty())
				return;
			definitions = {};
			foreach (GC_EventDefinition authored : m_aMissionEvents)
				definitions.Insert(authored);
			foreach (GC_EventDefinition definition : generated)
				definitions.Insert(definition);
		}
		m_bMissionRulesStarted = true;
		m_fMissionRulesStartedAt = GetGame().GetWorld().GetWorldTime();
		m_MissionRuleEngine = new GC_MissionRuleEngine();
		m_MissionRuleEngine.m_OnStateChanged.Insert(PublishMissionStateChanged);
		array<ref GC_CompiledMissionRule> runtimeRules = {};
		array<string> eventNames = {};
		foreach (GC_EventDefinition definition : definitions)
		{
			GC_CompiledMissionRule rule = null;
			if (definition)
				definition.CollectEventNames(eventNames);
			if (definition && definitions.Count() <= 256)
				rule = definition.BuildRule();
			runtimeRules.Insert(rule);
		}
		CaptureMissionCasualties(GetLobbyPhase());
		GC_CasualtySnapshot casualties;
		if (m_MissionCasualties)
			casualties = m_MissionCasualties.GetSnapshot();
		m_MissionRuleEngine.Start(runtimeRules, m_aMissionFlags, GetLobbyPhase(), eventNames, casualties, GetGame().GetWorld(), this,
			m_aAreaFlagObservers, m_aDerivedMissionFlags);
		GC_LobbyManager.Cast(this).GC_PrepareCrews(runtimeRules);
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateMissionGameState(SCR_EGameModeState state)
	{
		if (!HasMissionRuleAuthority() || state != GetLobbyPhase())
			return;
		// The debrief needs the same starting cohort even on missions with events disabled.
		CaptureMissionCasualties(state);
		if (!m_bMissionEventsEnabled)
			return;
		StartMissionRules();
		if (m_MissionRuleEngine)
			m_MissionRuleEngine.SetGameModeState(state, (GetGame().GetWorld().GetWorldTime() - m_fMissionRulesStartedAt) * 0.001);
	}

	//------------------------------------------------------------------------------------------------
	protected void CaptureMissionCasualties(SCR_EGameModeState state)
	{
		if (state != SCR_EGameModeState.GAME || m_MissionCasualties || !HasMissionRuleAuthority())
			return;
		m_MissionCasualties = new GC_MissionCasualtyTracker();
		m_MissionCasualties.Capture(this);
		if (m_MissionRuleEngine)
			m_MissionRuleEngine.SetCasualties(m_MissionCasualties.GetSnapshot(), false);
	}

	//------------------------------------------------------------------------------------------------
	float MissionRuleTime(GC_MissionRuleEngine engine)
	{
		if (engine != m_MissionRuleEngine || !HasMissionRuleAuthority())
			return -1;
		return (GetGame().GetWorld().GetWorldTime() - m_fMissionRulesStartedAt) * 0.001;
	}

	//------------------------------------------------------------------------------------------------
	void ScheduleMissionRules(GC_MissionRuleEngine engine)
	{
		float now = MissionRuleTime(engine);
		if (now < 0 || !m_bMissionEventsEnabled)
			return;
		float next = engine.NextWake();
		if (next == m_fMissionWake)
			return;
		GetGame().GetCallqueue().Remove(TickMissionRules);
		m_fMissionWake = next;
		if (next >= 0)
			GetGame().GetCallqueue().CallLater(TickMissionRules, Math.Max(1, Math.Ceil((next - now) * 1000)));
	}

	//------------------------------------------------------------------------------------------------
	protected void TickMissionRules()
	{
		m_fMissionWake = -1;
		if (!HasMissionRuleAuthority() || !m_bMissionEventsEnabled || !m_MissionRuleEngine || !m_MissionRuleEngine.IsRunning())
		{
			StopMissionRules();
			return;
		}
		m_MissionRuleEngine.Advance((GetGame().GetWorld().GetWorldTime() - m_fMissionRulesStartedAt) * 0.001);
	}

	//------------------------------------------------------------------------------------------------
	protected void StopMissionRules()
	{
		m_fMissionWake = -1;
		if (GetGame())
			GetGame().GetCallqueue().Remove(RefreshRemovedInteraction);
		if (GetGame())
			GetGame().GetCallqueue().Remove(TickMissionRules);
		if (m_MissionRuleEngine)
		{
			m_MissionRuleEngine.Stop();
			m_MissionRuleEngine.m_OnStateChanged.Remove(PublishMissionStateChanged);
		}
		if (GetGame())
			GetGame().GetCallqueue().Remove(RecordReinforcement);
		m_MissionCasualties = null;
	}

	//------------------------------------------------------------------------------------------------
	void ~GC_LobbyManager()
	{
		if (m_SlotLotteries)
			m_SlotLotteries.Stop();
		StopMissionRules();
	}

	override void EOnInit(IEntity owner)
	{
		super.EOnInit(owner);

		if (Replication.IsServer() && !SCR_Global.IsEditMode())
			EnsureFormationCatalog();
	}

	//------------------------------------------------------------------------------------------------
	//! Initial PREGAME has no state-change event. The game mode dispatches this
	//! callback once its world is loaded, on both listen and dedicated servers.
	override void OnWorldPostProcess(World world)
	{
		super.OnWorldPostProcess(world);
		if (Replication.IsServer() && !SCR_Global.IsEditMode())
		{
			StartPhaseClock(GetLobbyPhase());
			UpdateConnectionCount();
			SCR_VoNComponent.GetOnVoNUsed().Insert(ObserveLobbyVoiceTransmission);
			StartMissionRules();
		}
	}

	//------------------------------------------------------------------------------------------------
	protected bool EnsureParameterCatalog()
	{
		if (!m_ParameterCatalog)
		{
			if (!m_aParameters)
				m_aParameters = {};
			m_ParameterCatalog = new GC_LobbyParameterCatalog(m_aParameters);
		}

		return m_ParameterCatalog.Initialize();
	}

	protected bool EnsureFormationCatalog()
	{
		if (m_sFormationSource == string.Empty)
			m_sFormationSource = DEFAULT_FORMATION_SOURCE;
		if (m_sDefaultFormation == string.Empty)
			m_sDefaultFormation = DEFAULT_FORMATION_NAME;

		if (!m_FormationCatalog)
			m_FormationCatalog = new GC_PlayerFormationCatalog();

		return m_FormationCatalog.Load(m_sFormationSource);
	}

	protected string ResolveGroupFormationName(SCR_AIGroup group)
	{
		string formationName = m_sDefaultFormation;
		AIFormationComponent formationComponent = null;
		AIFormationDefinition formationDefinition = null;
		BaseContainer formationSource;
		string authoredFormationName;
		if (group)
			formationComponent = AIFormationComponent.Cast(group.FindComponent(AIFormationComponent));
		if (formationComponent)
			formationDefinition = formationComponent.GetFormation();
		if (formationDefinition && formationDefinition.GetName() != string.Empty)
			return formationDefinition.GetName();

		// A playable group can author DefaultFormation on its world instance while
		// no live AI world exists to resolve a native AIFormationDefinition. The
		// component source preserves that effective config value without loading
		// the group prefab or AI-world resource during member spawning.
		if (formationComponent && group)
			formationSource = formationComponent.GetComponentSource(group);
		if (formationSource && formationSource.Get("DefaultFormation", authoredFormationName) && authoredFormationName != string.Empty)
			return authoredFormationName;

		if (!m_bFormationDefaultLogged)
		{
			m_bFormationDefaultLogged = true;
			PrintFormat("GC | Formation | using fallback formation: %1", m_sDefaultFormation);
		}

		return formationName;
	}

	//! Returns one local-space offset without loading a resource per group/member.
	vector ResolveGroupMemberOffset(SCR_AIGroup group, int slotIndex)
	{
		EnsureFormationCatalog();
		string formationName = ResolveGroupFormationName(group);

		vector offset;
		if (m_FormationCatalog && m_FormationCatalog.TryGetOffset(formationName, slotIndex, offset))
			return offset;

		if (formationName != m_sDefaultFormation && m_FormationCatalog && m_FormationCatalog.TryGetOffset(m_sDefaultFormation, slotIndex, offset))
			return offset;

		if (!m_bFormationFallbackLogged)
		{
			m_bFormationFallbackLogged = true;
			PrintFormat("GC | Formation | using linear fallback: formation=%1 default=%2 slot=%3", formationName, m_sDefaultFormation, slotIndex, level: LogLevel.WARNING);
		}

		return Vector(slotIndex * 2, 0, 0);
	}

	//! Re-evaluate briefing presentation on every machine when the authoritative
	//! base-game phase changes. The phase itself remains owned and replicated by
	//! SCR_BaseGameMode.
	override void OnGameStateChanged(SCR_EGameModeState state)
	{
		if (state != SCR_EGameModeState.GAME)
		{
			GC_LobbyPlayerController listener = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
			if (listener)
				listener.GC_ClearLanguageMix();
		}

		if (!IsPriorityVoicePhase(state))
			EndPriorityVoice();
		else if (state == SCR_EGameModeState.BRIEFING)
			m_OnPriorityVoiceChanged.Invoke();

		// Slotting and briefing have independent approvals, even for the same CO.
		if (Replication.IsServer() && state != m_ClockPhase)
		{
			CancelReadyCountdown();
			ReconcileFactionReadiness(true);
		}

		if (state != SCR_EGameModeState.BRIEFING)
		{
			m_bStartGamePending = false;
			m_bBriefingSpawnQueued = false;
			m_aPendingBriefingSpawns.Clear();
			GetGame().GetCallqueue().Remove(ProcessBriefingSlotSpawns);
			GetGame().GetCallqueue().Remove(CompleteLobbyGameStart);
		}
		if (state != SCR_EGameModeState.GAME)
		{
			GC_LobbyManager.Cast(this).GC_CancelRespawnWaves();
			GC_LobbyManager.Cast(this).GC_CancelAuthoredRespawns();
		}
		else
			GC_LobbyManager.Cast(this).GC_StartAuthoredRespawns();
		GC_LobbyManager.Cast(this).GC_ObjectivePhase(state);
		UpdateMissionGameState(state);

		string role = "proxy";
		if (Replication.IsServer())
			role = "authority";

		PrintFormat("GC | Phase | base state event: state=%1 role=%2", GetPhaseName(state), role);

		if (Replication.IsServer())
			StartPhaseClock(state);

		if (Replication.IsServer())
			GetLotteryRuntime().CancelAllForPhase();

		if (Replication.IsServer() && state == SCR_EGameModeState.BRIEFING)
		{
			QueueBriefingSlotSpawns();
			ReconcileBriefingVoiceAssignments();
			QueueCatchUpConnectedPlayers();
		}
		else if (Replication.IsServer() && state == SCR_EGameModeState.POSTGAME)
		{
			array<int> connectedPlayers = {};
			GetGame().GetPlayerManager().GetPlayers(connectedPlayers);
			foreach (int playerId : connectedPlayers)
			{
				EnterDebriefVoice(playerId);
			}
		}

		if (state == SCR_EGameModeState.GAME && Replication.IsServer())
		{
			GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
			if (mode && mode.GetJip())
				mode.GetJip().WindowChanged();
			QueueCatchUpConnectedPlayers();
			array<int> roleGearPlayers = {};
			GetGame().GetPlayerManager().GetPlayers(roleGearPlayers);
			foreach (int playerId : roleGearPlayers)
				GC_LobbyManager.Cast(this).GC_EnrollRoleGear(GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId)));
		}

		ReconcileFactionReadiness();
		GetAdminSelectedPlayer();
		m_OnLobbyPhaseChanged.Invoke(state);
		m_OnBriefingsChanged.Invoke(GetBriefingCatalog().GetBriefingRevision());
		m_OnBriefingMarkersChanged.Invoke(GetBriefingCatalog().GetMarkerRevision());
	}

	SCR_EGameModeState GetLobbyPhase()
	{
		GC_LobbyGameMode gameMode = GC_LobbyGameMode.GetGameMode();
		if (!gameMode)
			return SCR_EGameModeState.PREGAME;

		return gameMode.GetState();
	}

	static string GetPhaseName(SCR_EGameModeState phase)
	{
		return GC_LobbyPhase.GetName(phase);
	}

	static string GetBaseStateName(SCR_EGameModeState state)
	{
		return GC_LobbyPhase.GetName(state);
	}

	int GetSlotReservationTimeoutSeconds()
	{
		if (m_iMatchSlotReservationTimeoutSeconds >= -1)
		{
			SCR_EGameModeState phase = GetLobbyPhase();
			if (phase == SCR_EGameModeState.GAME || phase == SCR_EGameModeState.POSTGAME)
				return m_iMatchSlotReservationTimeoutSeconds;
			return Math.Max(-1, m_iSlotReservationTimeoutSeconds);
		}
		return Math.Max(0, m_iSlotReservationTimeoutSeconds);
	}

	//! Validates and applies an admin-owned request on the server authority.
	bool TryAdvanceLobbyPhase(int playerId, SCR_EGameModeState requestedPhase)
	{
		string requestedPhaseName = GetPhaseName(requestedPhase);
		if (!AuthorizeAdminAction(playerId, "advance-phase", requestedPhaseName))
			return false;
		if (!GC_LobbyPhase.IsValid(requestedPhase))
		{
			GC_AdminActionLogger.Log(playerId, "advance-phase", requestedPhaseName, "rejected-invalid-target");
			return false;
		}

		SCR_EGameModeState nextPhase = GC_LobbyPhase.GetNext(GetLobbyPhase());
		if (requestedPhase != nextPhase)
		{
			PrintFormat("GC | Phase | request rejected: player=%1 current=%2 requested=%3 expected=%4", playerId, GetPhaseName(GetLobbyPhase()), GetPhaseName(requestedPhase), GetPhaseName(nextPhase), level: LogLevel.WARNING);
			GC_AdminActionLogger.Log(playerId, "advance-phase", requestedPhaseName, "rejected-not-next-phase");
			return false;
		}

		if (requestedPhase == SCR_EGameModeState.POSTGAME)
		{
			GC_LobbyGameMode endingMode = GC_LobbyGameMode.GetGameMode();
			bool enteredPostGame = endingMode && endingMode.GetBoundaryAdmin() && endingMode.GetBoundaryAdmin().ForceMissionEnd();
			string outcome = "rejected-transition-failed";
			if (enteredPostGame)
				outcome = "succeeded";
			GC_AdminActionLogger.Log(playerId, "advance-phase", requestedPhaseName, outcome);
			return enteredPostGame;
		}

		SCR_BaseGameMode gameMode = GetGameMode();
		if (!gameMode)
		{
			Print("GC | Phase | request rejected: SCR_BaseGameMode is unavailable", LogLevel.ERROR);
			GC_AdminActionLogger.Log(playerId, "advance-phase", requestedPhaseName, "rejected-game-mode-unavailable");
			return false;
		}

		if (requestedPhase == SCR_EGameModeState.SLOTTING || requestedPhase == SCR_EGameModeState.BRIEFING)
		{
			if (!IsLobbySetupComplete(gameMode))
			{
				GC_AdminActionLogger.Log(playerId, "advance-phase", requestedPhaseName, "rejected-mission-setup-pending");
				return false;
			}
		}

		if (requestedPhase == SCR_EGameModeState.GAME)
		{
			if (gameMode.GetState() != SCR_EGameModeState.BRIEFING)
			{
				PrintFormat("GC | Phase | GAME transition rejected: expected state=BRIEFING actual=%1", GetBaseStateName(gameMode.GetState()), level: LogLevel.ERROR);
				GC_AdminActionLogger.Log(playerId, "advance-phase", requestedPhaseName, "rejected-invalid-base-state");
				return false;
			}

			if (!StartLobbyGame(playerId))
			{
				GC_AdminActionLogger.Log(playerId, "advance-phase", requestedPhaseName, "rejected-transition-failed");
				return false;
			}

			GC_AdminActionLogger.Log(playerId, "advance-phase", requestedPhaseName, "queued");
			return true;
		}

		if (!gameMode.GC_SetLobbyState(requestedPhase))
		{
			PrintFormat("GC | Phase | custom pre-match transition failed: requested=%1", GetPhaseName(requestedPhase), level: LogLevel.ERROR);
			GC_AdminActionLogger.Log(playerId, "advance-phase", requestedPhaseName, "rejected-transition-failed");
			return false;
		}

		GC_AdminActionLogger.Log(playerId, "advance-phase", requestedPhaseName, "succeeded");
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Shared start operation for authenticated admin requests and CO readiness.
	protected bool StartLobbyGame(int requesterId = 0, bool requireReadiness = false)
	{
		if (!Replication.IsServer() || GetManager() != this || m_bShutdown)
			return false;

		GC_LobbyGameMode gameMode = GC_LobbyGameMode.GetGameMode();
		if (!gameMode || gameMode.GetState() != SCR_EGameModeState.BRIEFING)
			return false;

		if (m_bStartGamePending)
			return false;
		CancelReadyCountdown();
		m_bStartGamePending = true;
		m_iStartRequester = requesterId;
		m_sStartRequesterIdentity = string.Empty;
		if (requesterId > 0)
			m_sStartRequesterIdentity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(requesterId);
		m_bStartRequiresReadiness = requireReadiness;
		QueueBriefingSlotSpawns();
		return true;
	}

	//! The existing briefing phase remains active until all staged attempts finish.
	protected void CompleteLobbyGameStart()
	{
		// A last-moment selection can enqueue another spawn before this callback.
		if (!m_bStartGamePending || m_bBriefingSpawnQueued)
			return;
		m_bStartGamePending = false;
		GC_LobbyGameMode gameMode = GC_LobbyGameMode.GetGameMode();
		if (!Replication.IsServer() || GetManager() != this || m_bShutdown || !gameMode
			|| gameMode.GetState() != SCR_EGameModeState.BRIEFING)
			return;
		if (m_iStartRequester > 0)
		{
			if (m_sStartRequesterIdentity != SCR_PlayerIdentityUtils.GetPlayerIdentityId(m_iStartRequester))
			{
				GC_AdminActionLogger.Log(m_iStartRequester, "advance-phase", "GAME", "rejected-requester-changed");
				return;
			}
			if (!AuthorizeAdminAction(m_iStartRequester, "advance-phase", "GAME"))
				return;
		}
		if (m_bStartRequiresReadiness && !AreCommandersReady())
			return;
		// A failed prefab does not block the mission; the affected player remains
		// a spectator and the existing spawn handler logs the failure.
		PrintFormat("GC | Phase | invoking native StartGameMode: lobby=%1 base=%2", GetPhaseName(GetLobbyPhase()), GetBaseStateName(gameMode.GetState()));
		gameMode.StartGameMode();
		string result = "succeeded";
		if (gameMode.GetState() != SCR_EGameModeState.GAME)
		{
			PrintFormat("GC | Phase | native StartGameMode failed: base=%1", GetBaseStateName(gameMode.GetState()), level: LogLevel.ERROR);
			result = "rejected-transition-failed";
		}
		if (m_iStartRequester > 0)
			GC_AdminActionLogger.Log(m_iStartRequester, "advance-phase", "GAME", result);
	}

	//------------------------------------------------------------------------------------------------
	string GetEndMessage()
	{
		return m_sEndMessage;
	}

	//------------------------------------------------------------------------------------------------
	//! Mission logic requests a cancellable ending, two minutes by default; GAME stays active meanwhile.
	bool EnterPostGame(SCR_GameModeEndData endData, string message = "", bool finishImmediately = false, string countdownTitle = "", int countdownSeconds = 120)
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!Replication.IsServer() || GetManager() != this || m_bShutdown || !mode || !mode.GetBoundaryAdmin())
			return false;
		return mode.GetBoundaryAdmin().StartMissionEnding(endData, message, finishImmediately, countdownSeconds, countdownTitle);
	}

	//------------------------------------------------------------------------------------------------
	GC_ManualResult GetManualResult()
	{
		return m_ManualResult;
	}

	//! Called by the countdown owner at expiry or an authenticated force-end request.
	bool CompletePostGame(SCR_GameModeEndData endData, string message = "", GC_ManualResult manual = null)
	{
		if (m_bShutdown)
		{
			Print("GC | Phase | POSTGAME entry rejected: GC Lobby manager is shutting down", LogLevel.WARNING);
			return false;
		}

		if (!Replication.IsServer())
		{
			Print("GC | Phase | POSTGAME entry rejected: caller is not authority", LogLevel.ERROR);
			return false;
		}

		if (GetManager() != this)
			return false;

		PrintFormat("GC | Phase | POSTGAME entry requested: lobby=%1 endDataProvided=%2", GetPhaseName(GetLobbyPhase()), endData != null);

		if (GetLobbyPhase() != SCR_EGameModeState.GAME)
		{
			PrintFormat("GC | Phase | POSTGAME entry rejected: expected lobby=GAME actual=%1", GetPhaseName(GetLobbyPhase()), level: LogLevel.WARNING);
			return false;
		}

		SCR_BaseGameMode gameMode = GetGameMode();
		if (!gameMode || gameMode.GetState() != SCR_EGameModeState.GAME)
		{
			string baseState = "UNAVAILABLE";
			if (gameMode)
				baseState = GetBaseStateName(gameMode.GetState());

			PrintFormat("GC | Phase | POSTGAME entry rejected: gameMode=%1 base=%2", gameMode != null, baseState, level: LogLevel.ERROR);
			return false;
		}

		// Parameters are weak references. Retain a newly created result until
		// EndGameMode takes ownership, including throughout its callbacks.
		ref SCR_GameModeEndData resolvedEndData = endData;
		if (!resolvedEndData)
			resolvedEndData = SCR_GameModeEndData.CreateSimple();

		PrintFormat("GC | Phase | invoking native EndGameMode: lobby=%1 base=%2", GetPhaseName(GetLobbyPhase()), GetBaseStateName(gameMode.GetState()));
		m_sEndMessage = message;
		m_ManualResult = manual;
		gameMode.EndGameMode(resolvedEndData);
		if (gameMode.GetState() != SCR_EGameModeState.POSTGAME)
		{
			m_sEndMessage = "";
			m_ManualResult = null;
			PrintFormat("GC | Phase | native EndGameMode failed: base=%1", GetBaseStateName(gameMode.GetState()), level: LogLevel.ERROR);
			return false;
		}

		return true;
	}

	//------------------------------------------------------------------------------------------------
	override void OnPlayerConnected(int playerId)
	{
		super.OnPlayerConnected(playerId);
		UpdateConnectionCount(playerId);
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (mode && mode.GetJip())
			mode.GetJip().Connected(playerId);
	}

    override void OnPlayerAuditSuccess(int playerId)
    {
        GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
        PrintFormat("GC | OnPlayerAuditSuccess: %1, connected!", playerId);

		if (Replication.IsServer())
		{
			GC_LobbyManager.Cast(this).GC_CheckFirstVisit(playerId);
			QueueAffiliationPresentation(playerId, null);
			if (mode && mode.GetMapPlans())
				mode.GetMapPlans().UpdatePlayerMarkerOwnership(playerId, true);
			QueuePlayerCatchUp(playerId);
		}

    }

    override void OnPlayerRegistered(int playerId)
    {
		m_OnPlayerConnected.Invoke(playerId);
		if (Replication.IsServer())
			QueueAffiliationPresentation(playerId, null);
        super.OnPlayerRegistered(playerId);
    }

    override void OnPlayerDisconnected(int playerId, KickCauseCode cause, int timeout)
    {
		UpdateConnectionCount(0, playerId);
		GC_LobbyManager.Cast(this).GC_EndVisit(playerId);
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (mode && mode.GetJip())
			mode.GetJip().Disconnected(playerId);
		if (Replication.IsServer() && mode && mode.GetBoundaries())
			mode.GetBoundaries().ForgetPlayer(playerId);
		const KickCauseGroup2 causeGroup = KickCauseCodeAPI.GetGroup(cause);
		bool isShutdown = causeGroup == RplKickCauseGroup.REPLICATION && KickCauseCodeAPI.GetReason(cause) == RplError.SHUTDOWN;
		if (Replication.IsServer() && !isShutdown)
		{
			if (mode && mode.GetMapPlans())
				mode.GetMapPlans().UpdatePlayerMarkerOwnership(playerId, false);
			HandlePlayerDisconnected(playerId);
		}

		if (!isShutdown)
		{
			RemovePlayerVoiceAssignment(playerId);
			if (m_iAdminSelectedPlayer == playerId)
				SelectAdminPlayer(-1);
			m_OnPlayerDisconnected.Invoke(playerId);
		}

		NotifyRosterPlayerRemoved(playerId);
        super.OnPlayerDisconnected(playerId, cause, timeout);
    }

	//------------------------------------------------------------------------------------------------
	int GetConnectionCount()
	{
		return m_iConnectionCount;
	}

	//------------------------------------------------------------------------------------------------
	//! The server can receive an event before the native player list reflects it.
	protected void UpdateConnectionCount(int joiningId = 0, int departingId = 0)
	{
		if (!Replication.IsServer() || m_bShutdown)
			return;

		PlayerManager players = GetGame().GetPlayerManager();
		array<int> ids = {};
		players.GetPlayers(ids);
		int active;
		if (joiningId > 0)
			active = 1;
		foreach (int id : ids)
		{
			if (id != joiningId && id != departingId && players.IsPlayerConnected(id))
				active++;
		}

		if (active == m_iConnectionCount)
			return;
		m_iConnectionCount = active;
		Replication.BumpMe();
		OnConnectionCountChanged();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnConnectionCountChanged()
	{
		m_OnConnectionCountChanged.Invoke();
	}

	//------------------------------------------------------------------------------------------------
	//! Presentation only. Never replay disconnect side effects when the second notification arrives.
	void NotifyRosterPlayerRemoved(int playerId)
	{
		if (playerId > 0 && GetManager() == this && !m_bShutdown)
			m_OnRosterPlayerRemoved.Invoke(playerId);
	}
    
	//------------------------------------------------------------------------------------------------
	bool SpectatesTeammatesOnly()
	{
		return m_bSpectateTeammatesOnly;
	}

	//------------------------------------------------------------------------------------------------
	//! Use the current roster on both sides, including a dead spectator's retained slot.
	bool CanSpectatePlayer(int viewer, int target)
	{
		if (!m_bSpectateTeammatesOnly)
			return true;
		if (viewer <= 0 || target <= 0 || viewer == target)
			return false;

		Faction faction = GetPlayerFaction(viewer);
		return faction && GetPlayerFaction(target) == faction;
	}

	//------------------------------------------------------------------------------------------------
	IEntity GetSpectatorTarget(int viewer, int target)
	{
		if (!CanSpectatePlayer(viewer, target))
			return null;
		PlayerManager players = GetGame().GetPlayerManager();
		if (viewer == target || !players.IsPlayerConnected(target))
			return null;
		ChimeraCharacter body = ChimeraCharacter.Cast(players.GetPlayerControlledEntity(target));
		if (!body || body.FindComponent(GC_LobbySpectatorBodyComponent))
			return null;
		CharacterControllerComponent controller = body.GetCharacterController();
		if (!controller || controller.IsDead() || controller.IsUnconscious())
			return null;
		return body;
	}

	//------------------------------------------------------------------------------------------------
	vector GetSpectatorMapCenter(float height = 100)
	{
		vector minimum, maximum;
		GetGame().GetWorldEntity().GetTerrain(0, 0).GetTerrainBoundBox(minimum, maximum);
		vector center = (minimum + maximum) * 0.5;
		BaseWorld world = GetGame().GetWorld();
		center[1] = Math.Max(world.GetOceanBaseHeight(), world.GetSurfaceY(center[0], center[2])) + height;
		return center;
	}

	//------------------------------------------------------------------------------------------------
	//! Only inspect registered spectator bodies, including those held for reconnect.
	bool IsSpectatorPositionFree(vector position, IEntity movingBody = null)
	{
		foreach (int id, IEntity body : m_mLobbySpectators)
		{
			if (!body || body == movingBody)
				continue;
			if (vector.DistanceSq(body.GetOrigin(), position) < SPECTATOR_CLEARANCE_SQ)
				return false;

			GC_LobbySpectatorBodyComponent spectator = GC_LobbySpectatorBodyComponent.Cast(body.FindComponent(GC_LobbySpectatorBodyComponent));
			if (spectator && spectator.IsFollowingTo(position, SPECTATOR_CLEARANCE_SQ))
				return false;
		}
		foreach (UUID identity, IEntity reserved : m_mReservedSpectators)
		{
			if (reserved && reserved != movingBody && vector.DistanceSq(reserved.GetOrigin(), position) < SPECTATOR_CLEARANCE_SQ)
				return false;
		}
		return true;
	}

    //! Make the player enter spectator mode from the server
    void SetSpectator(int playerId, bool state)
    {
        if (!Replication.IsServer())
            return;

		GC_LobbyPlayerController playerController = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
		if (!playerController)
		{
			PrintFormat("GC | Lifecycle | spectator controller unavailable: player=%1", playerId, level: LogLevel.WARNING);
			return;
		}

		if (!state)
		{
			playerController.SetLobbyPlayingState();
			return;
		}

        if (state)
        {
			PrintFormat("GC | Lifecycle | spectator requested: player=%1", playerId);
			SCR_EGameModeState phase = GetLobbyPhase();
			bool activateCamera = phase == SCR_EGameModeState.GAME;

			IEntity existingSpectator = m_mLobbySpectators.Get(playerId);
			if (!existingSpectator)
			{
				UUID identity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId);
				existingSpectator = m_mReservedSpectators.Get(identity);
				if (existingSpectator)
					m_mReservedSpectators.Remove(identity);
			}
			if (existingSpectator)
			{
				if (playerController.SetLobbySpectator(existingSpectator, activateCamera))
				{
					m_mLobbySpectators.Set(playerId, existingSpectator);
					return;
				}

				SCR_EntityHelper.DeleteEntityAndChildren(existingSpectator);
				m_mLobbySpectators.Remove(playerId);
			}

			EntitySpawnParams params = new EntitySpawnParams();
			params.TransformMode = ETransformMode.WORLD;
			vector spawnPosition = GetOwner().GetOrigin() + Vector(playerId, 0, 0);
			// Keep the new invisible radio body in streaming range of the final view.
			// Never reposition the character or an existing spectator.
			IEntity previous = playerController.GetControlledEntity();
			if (phase == SCR_EGameModeState.POSTGAME && previous && !previous.FindComponent(GC_LobbySpectatorBodyComponent))
				spawnPosition = previous.GetOrigin();
			while (!IsSpectatorPositionFree(spawnPosition))
				spawnPosition[0] = spawnPosition[0] + 1;
			params.Transform[3] = spawnPosition;
            Resource spectatorPrefab = Resource.Load(SPECTATOR_PREFAB);
			PrintFormat("GC | Lifecycle | spectator prefab loaded: valid=%1", spectatorPrefab != null);
			if (!spectatorPrefab)
			{
				PrintFormat("GC | Lifecycle | spectator prefab unavailable: %1", SPECTATOR_PREFAB, level: LogLevel.ERROR);
				return;
			}
			IEntity spectator = GetGame().SpawnEntityPrefab(spectatorPrefab, null, params);
			PrintFormat("GC | Lifecycle | spectator spawned: valid=%1", spectator != null);

			if (!spectator || !playerController.SetLobbySpectator(spectator, activateCamera))
			{
				PrintFormat("GC | Lifecycle | spectator assignment failed: player=%1", playerId, level: LogLevel.WARNING);
				return;
			}

			m_mLobbySpectators.Set(playerId, spectator);
			UUID identity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId);
			if (!identity.IsEmpty())
				m_mReservedSpectators.Remove(identity);
        }

    }

	//------------------------------------------------------------------------------------------------
	protected void HandlePlayerDisconnected(int playerId)
	{
		UUID identity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId);
		GC_Slot slot = m_Roster.GetSlotByPlayerId(playerId);
		IEntity spectator = m_mLobbySpectators.Get(playerId);
		if (spectator && !identity.IsEmpty())
			m_mReservedSpectators.Set(identity, spectator);
		m_mLobbySpectators.Remove(playerId);

		if (!slot)
		{
			if (GetSlotReservationTimeoutSeconds() == 0)
				OnLobbyReservationExpired(identity, spectator);
			return;
		}
		if (slot.GetUUID().IsEmpty())
		{
			ReleaseSlotClaim(slot);
			UpdateSlot(slot);
			PrintFormat("GC | Lifecycle | released identity-less disconnected claim: player=%1 slot=%2", playerId, slot.GetID(), level: LogLevel.WARNING);
			return;
		}

		slot.MarkDisconnected();
		UpdateSlot(slot);
		if (GetSlotReservationTimeoutSeconds() == 0)
			OnLobbyReservationExpired(slot.GetUUID(), spectator);
	}

	//------------------------------------------------------------------------------------------------
	void OnLobbyReservationExpired(UUID identity, IEntity reservedEntity)
	{
		if (!Replication.IsServer() || GetManager() != this || identity.IsEmpty())
			return;

		GC_Slot slot = m_Roster.GetSlotByUUID(identity);
		// A stale expiry must never release a currently connected assignment.
		if (slot && slot.GetPlayerId() > 0)
			return;

		IEntity spectator = m_mReservedSpectators.Get(identity);
		if (spectator && spectator == reservedEntity)
		{
			SCR_EntityHelper.DeleteEntityAndChildren(spectator);
			m_mReservedSpectators.Remove(identity);
		}

		if (!slot)
			return;

		// A timer from an older claim cannot expire a new initial reservation.
		if (slot.IsAwaitingInitialJoin())
			return;

		ReleaseSlotClaim(slot);
		UpdateSlot(slot);
		PrintFormat("GC | Lifecycle | slot reservation expired: slot=%1", slot.GetID());
	}

	protected void EnterDebriefVoice(int playerId)
	{
		SetSpectator(playerId, true);
		SetPlayerVoiceChannel(playerId, GC_VoiceChannelType.GLOBAL, "", RplId.Invalid(), "", true);
	}

	//------------------------------------------------------------------------------------------------
	protected void CatchUpPlayer(int playerId)
	{
		if (!Replication.IsServer() || playerId <= 0)
			return;

		UUID identity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId);
		SCR_EGameModeState phase = GetLobbyPhase();
		RegisterPlayerPersonalVoiceChannel(playerId, identity);
		PrintFormat("GC | Lifecycle | catch-up begin: player=%1 uuid=%2 phase=%3", playerId, identity, GetPhaseName(GetLobbyPhase()));
		SCR_ReconnectComponent reconnect = SCR_ReconnectComponent.GetInstance();
		if (reconnect)
			reconnect.HandlePlayerReconnect(playerId);

		// A connected player is authoritatively identified by the current session
		// player ID. UUID lookup is reserved for reconnecting players whose former
		// live player ID was cleared when they disconnected.
		GC_Slot slot = m_Roster.GetSlotByPlayerId(playerId);
		if (!slot)
		{
			slot = m_Roster.GetSlotByUUID(identity);
			// An event claim also requires the live platform identity, even for a known UID.
			if (!slot || slot.IsWaitingForEventPlayer())
				slot = GC_LobbyManager.Cast(this).GC_FindEventSeat(playerId, identity);
		}
		if (!slot)
		{
			PrintFormat("GC | Lifecycle | catch-up unassigned spectator: player=%1", playerId);
			if (phase == SCR_EGameModeState.POSTGAME)
			{
				EnterDebriefVoice(playerId);
				return;
			}
			SetPlayerVoiceChannel(playerId, GC_VoiceChannelType.GLOBAL);
			SetSpectator(playerId, true);
			return;
		}

		// Initial pre-assignment uses the same native group/slot transition as
		// ordinary assignment; reconnects keep their existing lifecycle.
		bool restoringClaim = false;
		if (slot.IsAwaitingInitialJoin())
		{
			if (!ApplyPlayerSlotAssignment(playerId, slot, false, false))
			{
				PrintFormat("GC | Lifecycle | initial reservation assignment failed: player=%1 slot=%2", playerId, slot.GetID(), level: LogLevel.WARNING);
				SetSpectator(playerId, true);
				return;
			}
		}
		else
		{
			restoringClaim = slot.GetPlayerId() <= 0;
			slot.ReconnectPlayer(playerId);
			if (restoringClaim && phase == SCR_EGameModeState.GAME)
			{
				GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
				if (mode && mode.GetJip())
					mode.GetJip().OnMatchClaim(slot);
			}
		}
		SCR_AIGroup group = slot.GetGroup();
		if (group && !group.GetPlayerIDs().Contains(playerId))
			group.AddPlayer(playerId);
		SynchronizePlayerNativeMembership(playerId);
		if (restoringClaim && (phase == SCR_EGameModeState.SLOTTING || phase == SCR_EGameModeState.BRIEFING))
			AssignDefaultSquadLeader(slot);

		if (phase == SCR_EGameModeState.POSTGAME)
		{
			EnterDebriefVoice(playerId);
			return;
		}

		if (group && group.GetFaction() && phase == SCR_EGameModeState.BRIEFING)
			AssignPlayerToBriefingVoiceChannel(playerId);
		else if (group && group.GetFaction())
			SetPlayerVoiceChannel(playerId, GC_VoiceChannelType.GROUP, group.GetFaction().GetFactionKey(), Replication.FindItemId(group));
		else
			SetPlayerVoiceChannel(playerId, GC_VoiceChannelType.GLOBAL);

		if (slot.IsKIA())
		{
			GC_LobbyManager.Cast(this).GC_RejoinRespawn(slot);
			SetPlayerVoiceChannel(playerId, GC_VoiceChannelType.GLOBAL);
			SetSpectator(playerId, true);
			return;
		}

		if (phase == SCR_EGameModeState.PREGAME || phase == SCR_EGameModeState.SLOTTING || phase == SCR_EGameModeState.BRIEFING)
		{
			if (phase == SCR_EGameModeState.BRIEFING)
				QueueBriefingSlotSpawns(slot);
			SetSpectator(playerId, true);
			return;
		}

		if (phase == SCR_EGameModeState.GAME)
		{
			if (!slot.GetEntity())
				SpawnSlotEntity(slot, true);

			if (slot.GetEntity() && AssignSlotEntity(playerId, slot))
				return;

			PrintFormat("GC | Lifecycle | GAME catch-up fell back to spectator: player=%1 slot=%2", playerId, slot.GetID(), level: LogLevel.WARNING);
		}

		SetPlayerVoiceChannel(playerId, GC_VoiceChannelType.GLOBAL);
		SetSpectator(playerId, true);
	}

	protected void QueuePlayerCatchUp(int playerId)
	{
		if (!Replication.IsServer() || playerId <= 0 || m_bShutdown)
			return;

		if (!m_aPendingPlayerCatchUps.Contains(playerId) && !m_aRetryPlayerCatchUps.Contains(playerId))
			m_aPendingPlayerCatchUps.Insert(playerId);

		if (m_bCatchUpQueued)
			return;

		m_bCatchUpQueued = true;
		GetGame().GetCallqueue().CallLater(ProcessPlayerCatchUps, 0);
	}

	protected void ProcessPlayerCatchUps()
	{
		if (m_bShutdown || !Replication.IsServer() || GetManager() != this)
		{
			m_bCatchUpQueued = false;
			m_aPendingPlayerCatchUps.Clear();
			m_aRetryPlayerCatchUps.Clear();
			m_mPlayerCatchUpAttempts.Clear();
			return;
		}

		PrintFormat("GC | Lifecycle | processing catch-up queue: count=%1", m_aPendingPlayerCatchUps.Count());
		int delay = 1;
		int started = System.GetTickCount();
		for (int processed; processed < PLAYER_CATCHUP_BATCH_SIZE && !m_aPendingPlayerCatchUps.IsEmpty() && (processed == 0 || System.GetTickCount(started) < 2); processed++)
		{
			int playerId = m_aPendingPlayerCatchUps[0];
			m_aPendingPlayerCatchUps.RemoveOrdered(0);
			GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
			if (!controller)
			{
				int attempts = m_mPlayerCatchUpAttempts.Get(playerId) + 1;
				if (attempts < PLAYER_CATCHUP_MAX_RETRIES)
				{
					m_mPlayerCatchUpAttempts.Set(playerId, attempts);
					m_aRetryPlayerCatchUps.Insert(playerId);
				}
				else
				{
					m_mPlayerCatchUpAttempts.Remove(playerId);
					PrintFormat("GC | Lifecycle | player catch-up abandoned after retries: player=%1", playerId, level: LogLevel.WARNING);
				}
				continue;
			}

			m_mPlayerCatchUpAttempts.Remove(playerId);
			IEntity previous = controller.GetControlledEntity();
			if (!TryEnterStagedSlot(playerId, controller))
				CatchUpPlayer(playerId);

			// Space out actual control changes, keeping the normal budget for roster-only work.
			if (GetLobbyPhase() == SCR_EGameModeState.GAME && controller && controller.GetControlledEntity() != previous)
			{
				delay = PLAYER_HANDOFF_INTERVAL_MS;
				break;
			}
		}

		if (m_aPendingPlayerCatchUps.IsEmpty())
		{
			m_aPendingPlayerCatchUps.Copy(m_aRetryPlayerCatchUps);
			m_aRetryPlayerCatchUps.Clear();
			delay = PLAYER_CATCHUP_RETRY_MS;
		}
		m_bCatchUpQueued = !m_aPendingPlayerCatchUps.IsEmpty();
		if (!m_aPendingPlayerCatchUps.IsEmpty())
		{
			GetGame().GetCallqueue().CallLater(ProcessPlayerCatchUps, delay);
		}
	}

	//! Players already present for briefing have a live group, voice registration
	//! and character. Leave reconnect and membership repair to the catch-up path.
	protected bool TryEnterStagedSlot(int playerId, GC_LobbyPlayerController controller)
	{
		if (GetLobbyPhase() != SCR_EGameModeState.GAME || !controller.GetControlledEntity()
			|| controller.GetControlledEntity() != m_mLobbySpectators.Get(playerId))
			return false;

		GC_Slot slot = m_Roster.GetSlotByPlayerId(playerId);
		if (!slot || slot.GetState() != GC_SlotState.LOCKED || !slot.GetEntity())
			return false;
		SCR_AIGroup group = slot.GetGroup();
		if (!group || !group.GetFaction() || !group.GetPlayerIDs().Contains(playerId))
			return false;

		SetPlayerVoiceChannel(playerId, GC_VoiceChannelType.GROUP, group.GetFaction().GetFactionKey(), Replication.FindItemId(group));
		return AssignSlotEntity(playerId, slot);
	}

	protected bool AssignSlotEntity(int playerId, GC_Slot slot)
	{
		if (!slot || !slot.GetEntity())
			return false;

		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
		if (!controller || !controller.SetLobbyControlledEntity(slot.GetEntity(), false))
			return false;

		if (m_MissionCasualties && GetLobbyPhase() == SCR_EGameModeState.GAME)
			m_MissionCasualties.RecordParticipant(slot.GetEntity(), playerId);

		IEntity spectator = m_mLobbySpectators.Get(playerId);
		if (!spectator)
		{
			// A briefing disconnect can reconnect after GAME has begun. Its old
			// spectator body was reserved by identity, not by the new session ID.
			UUID identity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId);
			spectator = m_mReservedSpectators.Get(identity);
			m_mReservedSpectators.Remove(identity);
		}
		if (spectator && spectator != slot.GetEntity())
		{
			// Detach now so a death or reconnect cannot reuse the outgoing body.
			// Give replication time to process possession before removing its old hierarchy.
			m_mLobbySpectators.Remove(playerId);
			PrintFormat("GC | Lifecycle | handoff: player=%1 slot=%2 spectator=%3", playerId, slot.GetID(), spectator);
			GetGame().GetCallqueue().CallLater(RetireSpectatorBody, SPECTATOR_RETIRE_DELAY_MS, false, spectator);
		}

		slot.SetState(GC_SlotState.LOCKED);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void RetireSpectatorBody(IEntity body)
	{
		if (m_bShutdown || !Replication.IsServer() || GetManager() != this || !body || !body.FindComponent(GC_LobbySpectatorBodyComponent))
			return;

		foreach (int playerId, IEntity active : m_mLobbySpectators)
		{
			if (active == body)
				return;
		}
		foreach (UUID identity, IEntity reserved : m_mReservedSpectators)
		{
			if (reserved == body)
				return;
		}

		if (GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(body) > 0 || SCR_PossessingManagerComponent.GetPlayerIdFromMainEntity(body) > 0)
			return;

		PrintFormat("GC | Lifecycle | retiring spectator: %1", body);
		SCR_EntityHelper.DeleteEntityAndChildren(body);
	}

	//------------------------------------------------------------------------------------------------
	protected EntitySpawnParams GetSlotSpawnParams(GC_Slot slot, SCR_AIGroup group)
	{
		if (slot.GetAdminSpawnPoint())
			return slot.GetAdminSpawnPoint().CreateParams();

		GC_PlayerGroupSpawnTransform groupSpawnTransform = FindGroupSpawnTransform(group);
		EntitySpawnParams params = new EntitySpawnParams();
		params.TransformMode = ETransformMode.WORLD;
		vector groupOriginDirect;
		if (groupSpawnTransform)
		{
			groupSpawnTransform.ApplyRotation(params);
			groupOriginDirect = groupSpawnTransform.GetOrigin();
		}
		else
		{
			group.GetWorldTransform(params.Transform);
			groupOriginDirect = group.GetOrigin();
			PrintFormat("GC | Formation | authored group transform unavailable; using current transform: slot=%1 group=%2", slot.GetID(), Replication.FindItemId(group), level: LogLevel.WARNING);
		}
		EnsureFormationCatalog();
		vector offset = ResolveGroupMemberOffset(group, slot.GetGroupSlotIndex());
		// Formation offsets are local to the group. CoordToParent applies the
		// group's authored rotation before the world-space spawn position is set.
		bool isExactGroupOrigin = offset[0] == 0 && offset[1] == 0 && offset[2] == 0;
		vector formationWorldPosition;
		if (isExactGroupOrigin)
			formationWorldPosition = groupOriginDirect;
		else if (groupSpawnTransform)
			formationWorldPosition = groupSpawnTransform.TransformOffset(offset);
		else
			formationWorldPosition = group.CoordToParent(offset);
		params.Transform[3] = formationWorldPosition;
		vector terrainPosition = formationWorldPosition;
		bool snapToTerrain = group.GC_ShouldSnapMembersToTerrain();
		if (snapToTerrain)
			terrainPosition[1] = GetGame().GetWorld().GetSurfaceY(terrainPosition[0], terrainPosition[2]);
		params.Transform[3] = terrainPosition;

		return params;
	}

	//------------------------------------------------------------------------------------------------
	protected bool SpawnSlotEntity(GC_Slot slot, bool force, SCR_AIGroup expectedGroup = null, EntitySpawnParams spawnOverride = null)
	{
		if (!Replication.IsServer() || !slot || slot.IsKIA())
			return false;

		if (slot.GetEntity())
			return true;

		SCR_AIGroup group = expectedGroup;
		if (!group)
			group = ResolveSlotGroup(slot);
		Resource prefab = Resource.Load(slot.GetResolvedPrefab());
		if (!group || !prefab)
		{
			PrintFormat("GC | Lifecycle | slot spawn failed: slot=%1 group=%2 prefab=%3 force=%4", slot.GetID(), group != null, slot.GetResolvedPrefab(), force, level: LogLevel.ERROR);
			return false;
		}

		EntitySpawnParams params = GetSlotSpawnParams(slot, group);
		if (spawnOverride)
			params = spawnOverride;
		IEntity entity = GetGame().SpawnEntityPrefab(prefab, null, params);
		if (!entity)
		{
			PrintFormat("GC | Lifecycle | slot spawn returned null: slot=%1 force=%2", slot.GetID(), force, level: LogLevel.ERROR);
			return false;
		}

		Faction faction = group.GetFaction();
		if (faction)
		{
			FactionAffiliationComponent affiliation = FactionAffiliationComponent.Cast(entity.FindComponent(FactionAffiliationComponent));
			if (affiliation)
				affiliation.SetAffiliatedFactionByKey(faction.GetFactionKey());
		}

		group.AddAIEntityToGroup(entity);
		AIControlComponent aiControl = AIControlComponent.Cast(entity.FindComponent(AIControlComponent));
		if (aiControl)
		{
			aiControl.DeactivateAI();
			if (aiControl.IsAIActivated())
			{
				PrintFormat("GC | Lifecycle | playable slot spawn rejected because AI remained active: slot=%1 entity=%2", slot.GetID(), entity, level: LogLevel.ERROR);
				SCR_EntityHelper.DeleteEntityAndChildren(entity);
				return false;
			}
		}

		slot.SetEntity(entity);
		group.GC_QueueRadioPresets(this, entity);
		if (slot.HasClaim())
			slot.SetState(GC_SlotState.LOCKED);
		else
			slot.SetState(GC_SlotState.FREE);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Only committed releases and replacements end a deployment, never a failed request.
	protected void EndJipDeployment(int playerId)
	{
		if (playerId <= 0 || GetLobbyPhase() != SCR_EGameModeState.GAME)
			return;
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (mode && mode.GetJip())
			mode.GetJip().EndDeployment(playerId);
	}

	//------------------------------------------------------------------------------------------------
	//! Releases lobby ownership and removes any staged character while the match
	//! has not started. GAME and POSTGAME entities are match records and must not
	//! be deleted by lobby slot changes or reservation expiry.
	protected void ReleaseSlotClaim(GC_Slot slot)
	{
		if (!slot)
			return;

		SCR_EGameModeState phase = GetLobbyPhase();
		bool deleteStagedEntity = phase == SCR_EGameModeState.PREGAME || phase == SCR_EGameModeState.SLOTTING || phase == SCR_EGameModeState.BRIEFING;
		IEntity stagedEntity = slot.GetEntity();
		if (deleteStagedEntity && stagedEntity)
			slot.ClearEntityReference(false);

		int previousOwner = slot.GetPlayerId();
		EndJipDeployment(previousOwner);
		slot.ReleaseClaim();
		if (previousOwner > 0)
			QueueAffiliationPresentation(previousOwner, slot.GetGroup());

		if (deleteStagedEntity && stagedEntity)
		{
			SCR_EntityHelper.DeleteEntityAndChildren(stagedEntity);
			PrintFormat("GC | Lifecycle | removed released pre-game slot entity: slot=%1 phase=%2", slot.GetID(), GetPhaseName(phase));
		}
	}

	//! Resolves the authored group for a slot without trusting a transient live
	//! pointer. The replicated RplId remains stable across the briefing spawn
	//! queue and is resolved through the roster's authoritative group index.
	SCR_AIGroup ResolveSlotGroup(GC_Slot slot)
	{
		if (!slot)
			return null;

		SCR_AIGroup group = slot.GetGroup();
		if (group && m_Roster.GetGroups().Contains(group))
			return group;

		RplId groupRplId = slot.GetGroupRplId();
		if (groupRplId != RplId.Invalid())
		{
			group = m_Roster.GetGroupByRplId(groupRplId);
			if (group)
			{
				return group;
			}
		}

		return null;
	}

	protected GC_PlayerGroupSpawnTransform FindGroupSpawnTransform(SCR_AIGroup group)
	{
		foreach (GC_PlayerGroupSpawnTransform spawnTransform : m_aGroupSpawnTransforms)
		{
			if (spawnTransform && spawnTransform.IsFor(group))
				return spawnTransform;
		}

		return null;
	}

	protected void CacheGroupSpawnTransform(SCR_AIGroup group)
	{
		if (!group || FindGroupSpawnTransform(group))
			return;

		m_aGroupSpawnTransforms.Insert(new GC_PlayerGroupSpawnTransform(group));
	}

	protected void RemoveGroupSpawnTransform(SCR_AIGroup group)
	{
		for (int index = m_aGroupSpawnTransforms.Count() - 1; index >= 0; index--)
		{
			GC_PlayerGroupSpawnTransform spawnTransform = m_aGroupSpawnTransforms[index];
			if (spawnTransform && spawnTransform.IsFor(group))
				m_aGroupSpawnTransforms.Remove(index);
		}
	}

	protected void QueueBriefingSlotSpawns(GC_Slot selection = null)
	{
		if (!Replication.IsServer())
			return;

		if (!selection)
			CollectMissingBriefingSlots();
		else if (!selection.GetEntity() && !selection.IsKIA() && !m_aPendingBriefingSpawns.Contains(selection))
			m_aPendingBriefingSpawns.Insert(selection);

		if (m_bBriefingSpawnQueued || (m_aPendingBriefingSpawns.IsEmpty() && !m_bStartGamePending))
			return;
		m_bBriefingSpawnQueued = true;
		GetGame().GetCallqueue().CallLater(ProcessBriefingSlotSpawns, 1);
	}

	protected void CollectMissingBriefingSlots()
	{
		m_aPendingBriefingSpawns.Clear();
		// Resolve the stable group ID when a slot's live pointer is transient.
		map<SCR_AIGroup, ref array<ref GC_Slot>> byGroup = new map<SCR_AIGroup, ref array<ref GC_Slot>>();
		array<GC_Slot> unresolved = {};
		foreach (GC_Slot slot : m_Roster.GetSlots())
		{
			if (!slot || !slot.HasClaim() || slot.IsKIA() || slot.GetEntity())
				continue;

			SCR_AIGroup group = ResolveSlotGroup(slot);
			if (!group)
			{
				unresolved.Insert(slot);
				continue;
			}
			array<ref GC_Slot> members = byGroup.Get(group);
			if (!members)
			{
				members = {};
				byGroup.Set(group, members);
			}
			GC_LobbyRoster.InsertSlotByIndex(members, slot);
		}
		foreach (SCR_AIGroup orderedGroup : m_Roster.GetGroupsByCallsign())
		{
			array<ref GC_Slot> orderedSlots = byGroup.Get(orderedGroup);
			if (!orderedSlots)
				continue;
			foreach (GC_Slot member : orderedSlots)
				m_aPendingBriefingSpawns.Insert(member);
		}
		// Give pending references a chance to resolve at spawn time.
		m_aPendingBriefingSpawns.InsertAll(unresolved);
	}

	protected void ProcessBriefingSlotSpawns()
	{
		if (m_bShutdown || !Replication.IsServer() || GetManager() != this || GetLobbyPhase() != SCR_EGameModeState.BRIEFING)
		{
			m_aPendingBriefingSpawns.Clear();
			m_bBriefingSpawnQueued = false;
			m_bStartGamePending = false;
			return;
		}

		// Spread character creation and the corresponding streaming moves across frames.
		while (!m_aPendingBriefingSpawns.IsEmpty())
		{
			GC_Slot slot = m_aPendingBriefingSpawns[0];
			m_aPendingBriefingSpawns.RemoveOrdered(0);
			if (!slot || !m_Roster.ContainsSlot(slot) || !slot.HasClaim() || slot.IsKIA() || slot.GetEntity())
				continue;
			SpawnSlotEntity(slot, m_bStartGamePending);
			break;
		}

		if (!m_aPendingBriefingSpawns.IsEmpty())
			GetGame().GetCallqueue().CallLater(ProcessBriefingSlotSpawns, 1);
		else
		{
			m_bBriefingSpawnQueued = false;
			if (m_bStartGamePending)
				GetGame().GetCallqueue().CallLater(CompleteLobbyGameStart, 1);
		}
	}

	protected void QueueCatchUpConnectedPlayers()
	{
		array<int> connectedPlayers = {};
		GetGame().GetPlayerManager().GetPlayers(connectedPlayers);
		foreach (int playerId : connectedPlayers)
			QueuePlayerCatchUp(playerId);
	}

	override void OnControllableSpawned(IEntity entity)
	{
		super.OnControllableSpawned(entity);
		if (m_MissionCasualties && HasMissionRuleAuthority() && GetLobbyPhase() == SCR_EGameModeState.GAME
			&& ChimeraCharacter.Cast(entity) && !entity.FindComponent(GC_LobbySpectatorBodyComponent))
			GetGame().GetCallqueue().CallLater(RecordReinforcement, 0, false, entity);
	}

	//------------------------------------------------------------------------------------------------
	protected void RecordReinforcement(IEntity entity)
	{
		if (!entity || !m_MissionCasualties || !HasMissionRuleAuthority() || GetLobbyPhase() != SCR_EGameModeState.GAME
			|| GetSlotByEntity(entity) || GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(entity) > 0)
			return;
		AIControlComponent control = AIControlComponent.Cast(entity.FindComponent(AIControlComponent));
		if (!control || !control.GetAIAgent())
			return;
		SCR_AIGroup group = SCR_AIGroup.Cast(control.GetAIAgent().GetParentGroup());
		if (!group || !group.IsPlayable())
			m_MissionCasualties.RecordParticipant(entity, 0);
	}

	//------------------------------------------------------------------------------------------------
	override void OnControllableDestroyed(notnull SCR_InstigatorContextData instigatorContextData)
	{
		super.OnControllableDestroyed(instigatorContextData);

		if (!Replication.IsServer())
			return;

		IEntity victim = instigatorContextData.GetVictimEntity();
		bool recorded = HasMissionRuleAuthority() && GetLobbyPhase() == SCR_EGameModeState.GAME
			&& m_MissionCasualties && m_MissionCasualties.RecordDeath(victim, this, instigatorContextData.GetVictimPlayerID());
		bool casualtyChanged = recorded && m_bMissionEventsEnabled && m_MissionRuleEngine && m_MissionRuleEngine.IsRunning();
		GC_Slot slot = m_Roster.GetSlotByEntity(victim);
		if (!slot)
		{
			if (casualtyChanged)
				m_MissionRuleEngine.SetCasualties(m_MissionCasualties.GetSnapshot());
			return;
		}
		PrintFormat("GC | Killed From | event=authority-destroyed victim=%1 killer=%2 slot=%3 phase=%4", victim, instigatorContextData.GetKillerEntity(), slot.GetID(), GetLobbyPhase());

		if (GetLobbyPhase() == SCR_EGameModeState.GAME)
		{
			slot.MarkKIA();
			GC_LobbyManager.Cast(this).GC_QueueAuthoredRespawn(slot);
			int playerId = slot.GetPlayerId();
			if (playerId > 0)
			{
				GC_LobbyPlayerController playerController = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
				if (playerController)
				{
					playerController.SendKilledFromDeath(victim, instigatorContextData.GetKillerEntity());
				}
				SetPlayerVoiceChannel(playerId, GC_VoiceChannelType.GLOBAL);
				SetSpectator(playerId, true);
			}
		}
		else
		{
			slot.ClearEntityReference(false);
			if (slot.HasClaim())
			{
				slot.SetState(GC_SlotState.RESERVED);
				if (GetLobbyPhase() == SCR_EGameModeState.BRIEFING)
					RespawnBriefingSlot(slot);
			}
		}

		UpdateSlot(slot);
		// Finish the native death/slot flow before mission actions may change phase.
		if (casualtyChanged)
			m_MissionRuleEngine.SetCasualties(m_MissionCasualties.GetSnapshot());
	}

	override void OnControllableDeleted(IEntity entity)
	{
		super.OnControllableDeleted(entity);

		if (!Replication.IsServer())
			return;

		if (m_MissionCasualties)
			m_MissionCasualties.ForgetEntity(entity);

		GC_Slot slot = m_Roster.GetSlotByEntity(entity);
		if (!slot)
			return;
		PrintFormat("GC | Killed From | event=authority-deleted victim=%1 slot=%2 phase=%3", entity, slot.GetID(), GetLobbyPhase());

		if (GetLobbyPhase() == SCR_EGameModeState.GAME)
		{
			bool wasKIA = slot.IsKIA();
			int playerId = slot.GetPlayerId();
			if (!wasKIA && playerId > 0)
			{
				IEntity killer;
				SCR_DamageManagerComponent damageManager = SCR_DamageManagerComponent.Cast(entity.FindComponent(SCR_DamageManagerComponent));
				if (damageManager)
				{
					Instigator instigator = damageManager.GetInstigator();
					if (instigator)
						killer = instigator.GetInstigatorEntity();
				}

				GC_LobbyPlayerController playerController = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
				if (playerController)
				{
					playerController.SendKilledFromDeath(entity, killer);
				}
			}
			slot.ClearEntityReference(true);
			slot.MarkKIA();
		}
		else
		{
			slot.ClearEntityReference(false);
			if (slot.HasClaim())
			{
				slot.SetState(GC_SlotState.RESERVED);
				if (GetLobbyPhase() == SCR_EGameModeState.BRIEFING)
					RespawnBriefingSlot(slot);
			}
		}

		UpdateSlot(slot);
	}

	//------------------------------------------------------------------------------------------------
	//! A lost briefing body is a replacement, not an initial deployment. Failed locations remain KIA
	//! so initial-spawn catch-up cannot silently bypass the configured destination.
	protected void RespawnBriefingSlot(GC_Slot slot)
	{
		slot.MarkKIA();
		string outcome = RespawnAdminSlot(slot, false);
		if (outcome != "applied")
			PrintFormat("GC | Briefing respawn | slot=%1 outcome=%2", slot.GetID(), outcome, level: LogLevel.WARNING);
	}

    void RegisterGroup(SCR_AIGroup group, bool createAuthoredSlots = true)
    {
        PrintFormat("GC | RegisterGroup: %1", group);
        if (!group)
            return;

        
        bool wasEmpty;
        if (!m_Roster.AddGroup(group, wasEmpty))
            return;

		if (Replication.IsServer())
		{
			// Authored lobby groups need native IDs before controller membership
			// can be published to native chat and other group consumers.
			SCR_GroupsManagerComponent groupsManager = SCR_GroupsManagerComponent.GetInstance();
			if (groupsManager)
			{
				if (groupsManager.FindGroup(group.GetGroupID()) != group)
					m_NativeGroupRegistrations.Insert(group);
				groupsManager.GC_RegisterLobbyGroup(group);
			}
			CacheGroupSpawnTransform(group);
		}

        SubscribeToGroupEvents(group);

        if (wasEmpty)
            SubscribeToGroupPlayerEvents();

        Faction faction = group.GetFaction();
        bool factionWasRegistered = faction && m_Roster.GetFactions().Contains(faction);
        if (faction)
            RegisterFaction(faction.GetFactionKey());

        if (Replication.IsServer())
        {
            RplId voiceGroupId = Replication.FindItemId(group);
            if (voiceGroupId != RplId.Invalid())
                m_VoiceState.GetFrequency(string.Format("group:%1", voiceGroupId));
            EnsureFormationCatalog();
            if (createAuthoredSlots)
                RegisterGroupMembers(group);
        }

        // RegisterFaction already notifies when this is a new faction. Notify
        // again only for an existing faction so dynamic faction/group views
        // can discover an additional group without duplicating the new-faction
        // callback.
        if (faction && factionWasRegistered)
            m_OnFactionTopologyChanged.Invoke(faction);
    }

    //! Removes a group from the manager's index and its lobby-only slot records.
    bool UnregisterGroup(SCR_AIGroup group)
    {
        if (!group)
            return false;

        if (!m_Roster.ContainsGroup(group))
            return false;

        Faction faction = group.GetFaction();
        UnsubscribeFromGroupEvents(group);
		if (m_NativeGroupRegistrations.Contains(group))
		{
			SCR_GroupsManagerComponent groupsManager = SCR_GroupsManagerComponent.GetInstance();
			if (groupsManager)
				groupsManager.GC_ReleaseLobbyGroup(group);
			m_NativeGroupRegistrations.RemoveItem(group);
		}
		RemoveGroupSpawnTransform(group);
        m_Roster.RemoveGroup(group);

        for (int i = m_Roster.GetSlots().Count() - 1; i >= 0; i--)
        {
            GC_Slot slot = m_Roster.GetSlots()[i];
            if (slot && slot.GetGroup() == group)
            {
                UnsubscribeFromSlotEvents(slot);
                m_Roster.RemoveSlot(slot);
            }
        }

        if (!m_Roster.HasGroups())
            UnsubscribeFromGroupPlayerEvents();

        if (faction)
            m_OnFactionTopologyChanged.Invoke(faction);
		QueueAffiliationPresentation(-1, group);

        return true;
    }

	//! An authority-owned mission may replace its unclaimed groups during setup.
	bool CanRetireMissionGroup(SCR_AIGroup group)
	{
		if (GetManager() != this || m_bShutdown || !Replication.IsServer() || !group
			|| !m_Roster.ContainsGroup(group) || group.GetPlayerCount() != 0)
			return false;
		SCR_EGameModeState phase = GetLobbyPhase();
		if (phase != SCR_EGameModeState.PREGAME && phase != SCR_EGameModeState.SLOTTING)
			return false;
		foreach (GC_Slot slot : m_Roster.GetSlotsForGroup(group))
		{
			if (slot && (slot.HasClaim() || slot.GetEntity()))
				return false;
		}
		return true;
	}

	//! Publish slot removals even to peers that have yet to resolve the group entity.
	bool RetireMissionGroup(SCR_AIGroup group)
	{
		if (!CanRetireMissionGroup(group))
			return false;

		foreach (GC_Slot slot : m_Roster.GetSlotsForGroup(group))
		{
			if (slot)
				Rpc(RpcDo_RemoveAdminSlot, slot.GetID());
		}
		return UnregisterGroup(group);
	}

    protected void SubscribeToGroupEvents(SCR_AIGroup group)
    {
        if (!group)
            return;

        group.GetOnFactionChanged().Insert(OnGroupFactionChanged);
		SCR_CallsignGroupComponent callsign = SCR_CallsignGroupComponent.Cast(group.FindComponent(SCR_CallsignGroupComponent));
		if (callsign)
			callsign.GetOnCallsignChanged().Insert(OnGroupCallsignChanged);
    }

    protected void SubscribeToGroupPlayerEvents()
    {
        SCR_AIGroup.GetOnPlayerAdded().Insert(OnGroupPlayerAdded);
        SCR_AIGroup.GetOnPlayerRemoved().Insert(OnGroupPlayerRemoved);
    }

    protected void UnsubscribeFromGroupEvents(SCR_AIGroup group)
    {
        if (!group)
            return;

        group.GetOnFactionChanged().Remove(OnGroupFactionChanged);
		SCR_CallsignGroupComponent callsign = SCR_CallsignGroupComponent.Cast(group.FindComponent(SCR_CallsignGroupComponent));
		if (callsign)
			callsign.GetOnCallsignChanged().Remove(OnGroupCallsignChanged);
    }

	//------------------------------------------------------------------------------------------------
	//! Native assignment and JIP replication may finish after registration.
	protected void OnGroupCallsignChanged(int company, int platoon, int squad, int number, ERoleCallsign role)
	{
		if (m_bShutdown || GetManager() != this)
			return;

		m_Roster.InvalidateCallsignOrder();
		// The native callback has no group argument. Coalesce one topology refresh.
		m_bCallsignOrderChanged = true;
		QueueAffiliationPresentation(-1, null);
	}

    protected void UnsubscribeFromGroupPlayerEvents()
    {
        SCR_AIGroup.GetOnPlayerAdded().Remove(OnGroupPlayerAdded);
        SCR_AIGroup.GetOnPlayerRemoved().Remove(OnGroupPlayerRemoved);
    }

    protected void UnsubscribeFromAllGroupEvents()
    {
        foreach (SCR_AIGroup group : m_Roster.GetGroups())
            UnsubscribeFromGroupEvents(group);

        UnsubscribeFromGroupPlayerEvents();
    }

    protected void OnGroupFactionChanged(Faction faction)
    {
		if (GetManager() != this)
			return;

		SCR_GroupsManagerComponent groupsManager = SCR_GroupsManagerComponent.GetInstance();
		if (groupsManager)
		{
			foreach (SCR_AIGroup ownedGroup : m_NativeGroupRegistrations)
				groupsManager.GC_ReconcileLobbyGroupFaction(ownedGroup);
		}

        if (faction)
        {
            m_Roster.AddFaction(faction);
            if (Replication.IsServer())
                m_VoiceState.GetFrequency("faction:" + faction.GetFactionKey());
        }

		// The base event does not identify the group or previous faction. One null
		// topology event asks consumers to reconcile from authoritative group state.
		ReconcileFactionReadiness();
		m_OnFactionTopologyChanged.Invoke(null);
		array<int> players = {};
		GetGame().GetPlayerManager().GetPlayers(players);
		foreach (int playerId : players)
		{
			if (Replication.IsServer())
			{
				Faction currentFaction = GetPlayerFaction(playerId);
				GC_VoiceChannelAssignment assignment = GetPlayerVoiceAssignment(playerId);
				if (assignment && assignment.GetChannelType() == GC_VoiceChannelType.FACTION)
				{
					if (currentFaction)
						SetPlayerVoiceChannel(playerId, GC_VoiceChannelType.FACTION, currentFaction.GetFactionKey());
					else
						SetPlayerVoiceChannel(playerId, GC_VoiceChannelType.GLOBAL);
				}
				else if (assignment && assignment.GetChannelType() == GC_VoiceChannelType.GROUP)
				{
					SCR_AIGroup selectedGroup = GetRegisteredGroupByRplId(assignment.GetGroupRplId());
					if (selectedGroup && currentFaction && selectedGroup.GetFaction() == currentFaction)
						SetPlayerVoiceChannel(playerId, GC_VoiceChannelType.GROUP, currentFaction.GetFactionKey(), assignment.GetGroupRplId());
					else
						SetPlayerVoiceChannel(playerId, GC_VoiceChannelType.GLOBAL);
				}
				else if (assignment && assignment.GetChannelType() == GC_VoiceChannelType.PERSONAL && !CanAccessPersonalVoiceChannel(playerId, assignment.GetPersonalOwnerIdentity()))
					SetPlayerVoiceChannel(playerId, GC_VoiceChannelType.GLOBAL);
			}
			QueueAffiliationPresentation(playerId, GetPlayerGroup(playerId));
		}
    }

    protected void OnGroupPlayerAdded(SCR_AIGroup group, int playerId)
    {
		if (GetManager() != this)
			return;

		if (Replication.IsServer() && group && group.GetFaction())
		{
			if (GetLobbyPhase() == SCR_EGameModeState.BRIEFING)
				AssignPlayerToBriefingVoiceChannel(playerId);
			else
				SetPlayerVoiceChannel(playerId, GC_VoiceChannelType.GROUP, group.GetFaction().GetFactionKey(), Replication.FindItemId(group));
		}

		QueueAffiliationPresentation(playerId, group);
    }

    protected void OnGroupPlayerRemoved(SCR_AIGroup group, int playerId)
    {
		if (GetManager() != this)
			return;

        if (Replication.IsServer() && group)
        {
			GC_VoiceChannelAssignment assignment = GetPlayerVoiceAssignment(playerId);
			if (assignment && assignment.GetChannelType() == GC_VoiceChannelType.GROUP && assignment.GetGroupRplId() == Replication.FindItemId(group))
			{
				if (GetLobbyPhase() != SCR_EGameModeState.BRIEFING || !AssignPlayerToBriefingVoiceChannel(playerId))
					SetPlayerVoiceChannel(playerId, GC_VoiceChannelType.GLOBAL);
			}
        }

		QueueAffiliationPresentation(playerId, group);
    }

    protected void NotifyGroupFactionUpdated(SCR_AIGroup group)
    {
        if (!group || !m_Roster.GetGroups().Contains(group))
            return;

        Faction faction = group.GetFaction();
        if (faction)
            m_OnFactionTopologyChanged.Invoke(faction);
		QueueAffiliationPresentation(-1, group);
    }

	protected void QueueAffiliationPresentation(int playerId, SCR_AIGroup group)
	{
		if (playerId > 0)
			m_sPendingAffiliationPlayers.Insert(playerId);
		if (group && group.GetFaction())
			m_sPendingFactionPresentation.Insert(group.GetFaction());

		GetGame().GetCallqueue().Remove(FlushAffiliationPresentation);
		GetGame().GetCallqueue().CallLater(FlushAffiliationPresentation, 0);
	}

	bool HasPendingAffiliation(int playerId)
	{
		return m_sPendingAffiliationPlayers.Contains(playerId);
	}

	//------------------------------------------------------------------------------------------------
	protected void FlushAffiliationPresentation()
	{
		if (GetManager() != this)
			return;

		ReconcileFactionReadiness();
		if (m_bCallsignOrderChanged)
		{
			m_bCallsignOrderChanged = false;
			m_OnFactionTopologyChanged.Invoke(null);
		}
		foreach (int playerId : m_sPendingAffiliationPlayers)
		{
			if (Replication.IsServer() && GetLobbyPhase() == SCR_EGameModeState.BRIEFING && m_mLobbySpectators.Get(playerId))
			{
				GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
				if (controller)
					controller.GC_StageBriefingView(this);
			}
			RefreshPlayerRadio(playerId);
			m_OnPlayerAffiliationChanged.Invoke(playerId);
			GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
			if (Replication.IsServer() && mode)
			{
				if (mode.GetBoundaries())
					mode.GetBoundaries().Observe(playerId);
				if (mode.GetBoundaryAdmin())
					mode.GetBoundaryAdmin().RefreshAudience(playerId);
				GC_LobbyPlayerController viewer = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
				if (viewer)
					viewer.GC_PublishMapChanges();
				if (mode.GetJip())
					mode.GetJip().Refresh(playerId);
			}
		}
		foreach (Faction faction : m_sPendingFactionPresentation)
			m_OnFactionPresentationChanged.Invoke(faction);

		m_sPendingAffiliationPlayers.Clear();
		m_sPendingFactionPresentation.Clear();
	}

    protected void SubscribeToSlotEvents(GC_Slot slot)
    {
        if (!slot)
            return;

        slot.m_OnChanged.Insert(OnSlotChanged);
    }

    protected void UnsubscribeFromSlotEvents(GC_Slot slot)
    {
        if (!slot)
            return;

        slot.m_OnChanged.Remove(OnSlotChanged);
    }

    protected void UnsubscribeFromAllSlotEvents()
    {
        foreach (GC_Slot slot : m_Roster.GetSlots())
            UnsubscribeFromSlotEvents(slot);
    }

    protected void OnSlotChanged(GC_Slot slot)
    {
        if (!slot || !m_Roster.GetSlots().Contains(slot))
            return;

		if (Replication.IsServer())
		{
			if (!m_bPublishingSlotBatch)
				UpdateSlot(slot);
			if (GetLobbyPhase() == SCR_EGameModeState.GAME)
				GC_LobbyManager.Cast(this).GC_RefreshRespawnNotices();
		}

		ReconcileFactionReadiness();
        m_OnSlotPresentationChanged.Invoke(slot);
        SCR_AIGroup group = slot.GetGroup();
		QueueAffiliationPresentation(slot.GetPlayerId(), group);
    }

    protected void RegisterGroupMembers(SCR_AIGroup group)
    {
        if (!Replication.IsServer())
            return;

        if (!group || !group.m_aUnitPrefabSlots)
            return;
        
        int unitSlotCount = group.m_aUnitPrefabSlots.Count();
        array<GC_SlotVariantPolicy> variantPolicies = {};
        variantPolicies.Resize(unitSlotCount);
        for (int policyIndex = 0; policyIndex < unitSlotCount; policyIndex++)
            variantPolicies[policyIndex] = GC_SlotVariantPolicy.KEEP_VARIANT;

        GC_GroupSlotVariantConfigComponent variantConfig = GC_GroupSlotVariantConfigComponent.Cast(group.FindComponent(GC_GroupSlotVariantConfigComponent));
        if (variantConfig)
            variantConfig.ResolvePolicies(unitSlotCount, variantPolicies);

        for (int unitIndex = 0; unitIndex < unitSlotCount; unitIndex++)
        {
            ResourceName prefab = group.m_aUnitPrefabSlots[unitIndex];
            if (prefab.IsEmpty())
                continue;

            ResourceName resolvedPrefab = SCR_EditableEntityComponentClass.GetRandomVariant(prefab);
            if (resolvedPrefab == string.Empty)
                resolvedPrefab = prefab;

            GC_Slot slot = new GC_Slot();
            slot.SetID(m_Roster.AllocateSlotId());
            slot.SetAdminLocked(ShouldNewSlotsStartLocked(), true, m_iNewSlotLockOverride < 0);
            slot.SetGroupSlotIndex(unitIndex);
            slot.SetAuthoredPrefab(prefab);
            slot.SetResolvedPrefab(resolvedPrefab);
            slot.SetVariantPolicy(variantPolicies[unitIndex]);
            slot.SetGroup(group);
            
            m_Roster.AddSlot(slot);
            SubscribeToSlotEvents(slot);

            UpdateSlot(slot);
        }

        NotifyGroupFactionUpdated(group);
    }

    //! Serializes GC Lobby's replicated snapshot. Save and load order must match.
    override protected bool RplSave(ScriptBitWriter writer)
    {
		// Faction-dependent authoring validation is intentionally deferred until
		// replication. Dedicated-server EOnInit can run before the faction manager
		// is ready, which previously cleared all parameter defaults permanently.
		if (!EnsureParameterCatalog())
		{
			Print("GC | JIP save failed: domain=parameters initialization", level: LogLevel.ERROR);
			return false;
		}

		array<SCR_AIGroup> groups = m_Roster.GetGroups();
        writer.WriteInt(groups.Count());
		PrintFormat("GC | JIP save begin: groups=%1 slots=%2", groups.Count(), m_Roster.GetSlots().Count());

        foreach (SCR_AIGroup group : groups)
        {
            RplId groupRplId = RplId.Invalid();
            if (group)
                groupRplId = Replication.FindItemId(group);

            writer.WriteRplId(groupRplId);
			if (groupRplId != RplId.Invalid())
				group.GC_WriteGroupPresentation(writer);
        }

		array<ref GC_Slot> slots = m_Roster.GetSlots();
        writer.WriteInt(slots.Count());
        foreach (GC_Slot slot : slots)
        {
            if (!slot || !slot.RplSave(writer))
                return false;
        }

		m_Roster.SaveCommanders(writer);
		if (!m_VoiceState.Save(writer) || !GetBriefingCatalog().Save(writer) || !m_ParameterCatalog.Save(writer))
			return false;

		writer.WriteInt(m_iFactionLockOverride);
		writer.WriteBool(m_bEnforceFactionBalance);
		writer.WriteInt(m_iFactionRulesRevision);
		writer.WriteInt(m_aFactionUnlockedIdentities.Count());
		foreach (string unlockedIdentity : m_aFactionUnlockedIdentities)
			writer.WriteString(unlockedIdentity);
		writer.WriteInt(m_iFactionReadinessRevision);
		writer.WriteInt(m_mFactionReadiness.Count());
		foreach (string factionKey, GC_FactionReadiness acknowledgement : m_mFactionReadiness)
		{
			writer.WriteString(factionKey);
			writer.WriteInt(acknowledgement.m_iSlotId);
			writer.WriteInt(acknowledgement.m_iPlayerId);
			writer.WriteString(acknowledgement.m_sIdentity);
		}

		if (!GetLotteryRuntime().Save(writer))
			return false;
		writer.WriteInt(m_ClockPhase);
		writer.Write(m_PhaseStartedAt, 64);
		writer.WriteFloat(m_fReadyDeadline);
		writer.Write(m_EndingDeadline, 64);
		writer.WriteString(m_sEndingTitle);
		writer.WriteInt(m_iEndingGeneration);
		PrintFormat("GC | JIP save complete: groups=%1 slots=%2", groups.Count(), slots.Count());
        return true;
    }

    //! Deserializes GC Lobby's snapshot from the authority.
    override protected bool RplLoad(ScriptBitReader reader)
    {
		if (!EnsureParameterCatalog())
		{
			Print("GC | JIP load failed: domain=parameters initialization", level: LogLevel.ERROR);
			return false;
		}

		GetGame().GetCallqueue().Remove(ResolvePendingJipReferences);
		m_Roster.ResetJipAttempts();

		int groupCount;
		if (!reader.ReadInt(groupCount) || groupCount < 0)
			return false;

		PrintFormat("GC | JIP load begin: serializedGroups=%1", groupCount);
		UnsubscribeFromAllGroupEvents();
		UnsubscribeFromAllSlotEvents();
		m_Roster.Clear();

		for (int groupIndex; groupIndex < groupCount; groupIndex++)
		{
			RplId groupRplId;
			if (!reader.ReadRplId(groupRplId))
				return false;

			if (groupRplId == RplId.Invalid())
			{
				PrintFormat("GC | JIP load group has invalid RplId: index=%1", groupIndex, level: LogLevel.WARNING);
				continue;
			}

			GC_JipGroupPresentation presentation = new GC_JipGroupPresentation();
			if (!presentation.Read(reader))
				return false;
			m_Roster.QueueJipGroup(groupRplId, presentation);
		}

		int slotCount;
		if (!reader.ReadInt(slotCount) || slotCount < 0)
			return false;

		PrintFormat("GC | JIP load slots: serializedSlots=%1", slotCount);
		for (int slotIndex; slotIndex < slotCount; slotIndex++)
		{
			GC_Slot slot = new GC_Slot();
			if (!slot.RplLoad(reader))
			{
				PrintFormat("GC | JIP load failed: domain=slots index=%1 count=%2", slotIndex, slotCount, level: LogLevel.ERROR);
				return false;
			}

			m_Roster.AddSlot(slot);
			SubscribeToSlotEvents(slot);
		}

		if (!m_Roster.LoadCommanders(reader))
			return false;

		if (!m_VoiceState.Load(reader))
		{
			Print("GC | JIP load failed: domain=voice", level: LogLevel.ERROR);
			return false;
		}
		if (!GetBriefingCatalog().Load(reader))
		{
			Print("GC | JIP load failed: domain=briefing", level: LogLevel.ERROR);
			return false;
		}
		if (!m_ParameterCatalog.Load(reader))
		{
			Print("GC | JIP load failed: domain=parameters", level: LogLevel.ERROR);
			return false;
		}

		if (!reader.ReadInt(m_iFactionLockOverride) || !reader.ReadBool(m_bEnforceFactionBalance)
			|| !reader.ReadInt(m_iFactionRulesRevision) || m_iFactionLockOverride < 0 || m_iFactionLockOverride > 2)
			return false;
		int unlockedCount;
		if (!reader.ReadInt(unlockedCount) || unlockedCount < 0)
			return false;
		m_aFactionUnlockedIdentities.Clear();
		for (int unlockedIndex; unlockedIndex < unlockedCount; unlockedIndex++)
		{
			string unlockedIdentity;
			if (!reader.ReadString(unlockedIdentity) || unlockedIdentity.IsEmpty())
				return false;
			m_aFactionUnlockedIdentities.Insert(unlockedIdentity);
		}
		m_OnFactionRulesChanged.Invoke(m_iFactionRulesRevision);
		int readinessCount;
		if (!reader.ReadInt(m_iFactionReadinessRevision) || !reader.ReadInt(readinessCount) || readinessCount < 0 || readinessCount > 256)
			return false;
		m_mFactionReadiness.Clear();
		for (int readinessIndex; readinessIndex < readinessCount; readinessIndex++)
		{
			string factionKey, identity;
			int slotId, playerId;
			if (!reader.ReadString(factionKey) || !reader.ReadInt(slotId) || !reader.ReadInt(playerId) || !reader.ReadString(identity))
				return false;
			m_mFactionReadiness.Set(factionKey, new GC_FactionReadiness(slotId, playerId, identity));
		}
		m_OnFactionReadinessChanged.Invoke(m_iFactionReadinessRevision);
		if (!GetLotteryRuntime().Load(reader))
			return false;
		if (!reader.ReadInt(m_ClockPhase) || !reader.Read(m_PhaseStartedAt, 64) || !reader.ReadFloat(m_fReadyDeadline)
			|| !reader.Read(m_EndingDeadline, 64) || !reader.ReadString(m_sEndingTitle) || !reader.ReadInt(m_iEndingGeneration))
			return false;


		m_OnBriefingsChanged.Invoke(GetBriefingCatalog().GetBriefingRevision());
		m_OnBriefingMarkersChanged.Invoke(GetBriefingCatalog().GetMarkerRevision());
		m_OnScenarioParametersChanged.Invoke(m_ParameterCatalog.GetRevision());
		ResolvePendingJipReferences();
		// The RplProp callback can run before the rest of the snapshot is available,
		// and PREGAME is a no-op on a fresh proxy. Publish one idempotent refresh
		// after every snapshot-owned domain has loaded so presentation can re-read
		// the complete replicated state.
		m_OnLobbyPhaseChanged.Invoke(GetLobbyPhase());
		WakeReadyCountdown();
		return true;
	}

	protected bool ResolveJipGroup(RplId groupRplId, GC_JipGroupPresentation presentation)
	{
		SCR_AIGroup group = SCR_AIGroup.Cast(Replication.FindItem(groupRplId));
		if (!group)
			return false;

		if (presentation)
		{
			group.GC_ApplyGroupPresentation(presentation);
			m_Roster.InvalidateCallsignOrder();
		}

		bool wasEmpty;
		if (m_Roster.AddGroup(group, wasEmpty))
		{
			SubscribeToGroupEvents(group);
			if (wasEmpty)
				SubscribeToGroupPlayerEvents();
		}

		Faction faction = group.GetFaction();
		if (!faction)
			return false;

		SCR_GroupsManagerComponent groupsManager = SCR_GroupsManagerComponent.GetInstance();
		if (groupsManager && groupsManager.FindGroup(group.GetGroupID()) != group)
		{
			groupsManager.RegisterGroup(group);
			m_NativeGroupRegistrations.Insert(group);
		}

		RegisterFaction(faction.GetFactionKey());
		return true;
	}

	protected void ResolvePendingJipReferences()
	{
		if (GetManager() != this)
			return;

		GetGame().GetCallqueue().Remove(ResolvePendingJipReferences);
		int attempt = m_Roster.IncrementJipAttempt();
		map<RplId, ref GC_JipGroupPresentation> pendingGroups = m_Roster.GetPendingGroups();

		// Resolve every available group. The roster preserves snapshot order
		// independently, so one delayed proxy cannot hide all subsequent groups.
		bool topologyChanged;
		for (int groupIndex = pendingGroups.Count() - 1; groupIndex >= 0; groupIndex--)
		{
			RplId groupId = pendingGroups.GetKey(groupIndex);
			if (!ResolveJipGroup(groupId, pendingGroups.GetElement(groupIndex)))
				continue;

			pendingGroups.Remove(groupId);
			topologyChanged = true;
		}

		int pendingSlotGroups;
		int pendingSlotEntities;
		foreach (GC_Slot slot : m_Roster.GetSlots())
		{
			if (!slot)
				continue;

			if (!slot.GetGroup())
			{
				RplId slotGroupRplId = slot.GetGroupRplId();
				if (slotGroupRplId == RplId.Invalid())
				{
					PrintFormat("GC | JIP slot has invalid group RplId: slot=%1", slot.GetID(), level: LogLevel.WARNING);
				}
				else if (!slot.ResolveReplicatedGroup())
				{
					pendingSlotGroups++;
				}
			}

			if (slot.GetEntityRplId() != RplId.Invalid() && !slot.ResolveReplicatedEntity())
				pendingSlotEntities++;
		}

		if (!pendingGroups.IsEmpty() || pendingSlotGroups > 0 || pendingSlotEntities > 0)
		{
			if (topologyChanged)
				m_OnRegistryReset.Invoke(attempt);
			GetGame().GetCallqueue().CallLater(ResolvePendingJipReferences, JIP_REFERENCE_RETRY_MS);
			return;
		}

		PrintFormat("GC | JIP topology ready: attempts=%1 groups=%2 factions=%3 slots=%4", attempt,
			m_Roster.GetGroups().Count(), m_Roster.GetFactions().Count(), m_Roster.GetSlots().Count());
		m_OnRegistryReset.Invoke(attempt);
	}

    bool RegisterFaction(FactionKey factionKey)
    {
		if (factionKey.IsEmpty())
			return false;

		FactionManager factionManager = GetGame().GetFactionManager();
		if (!factionManager)
			return false;

		Faction faction = factionManager.GetFactionByKey(factionKey);
		if (!m_Roster.AddFaction(faction))
			return false;

		if (Replication.IsServer())
			m_VoiceState.GetFrequency("faction:" + factionKey);
		m_OnFactionTopologyChanged.Invoke(faction);
		return true;
    }

    bool UnregisterFaction(FactionKey factionKey)
    {
		Faction faction = m_Roster.GetFaction(factionKey);
		if (!m_Roster.RemoveFaction(faction))
			return false;

		m_OnFactionTopologyChanged.Invoke(faction);
		return true;
    }

    Faction GetRegisteredFaction(FactionKey factionKey) { return m_Roster.GetFaction(factionKey); }

    void NotifyFactionUpdated(Faction faction)
    {
		if (m_Roster.ContainsFaction(faction))
			m_OnFactionPresentationChanged.Invoke(faction);
    }

    array<Faction> GetRegisteredFactions() { return m_Roster.GetFactions(); }
    array<SCR_AIGroup> GetRegisteredGroups() { return m_Roster.GetGroups(); }
    array<ref GC_Slot> GetSlots() { return m_Roster.GetSlots(); }
    array<SCR_AIGroup> GetGroupsForFaction(FactionKey factionKey) { return m_Roster.GetGroupsForFaction(factionKey); }
    int GetFactionPlayerCount(FactionKey factionKey) { return m_Roster.GetFactionPlayerCount(factionKey); }
    int GetGroupPlayerCount(SCR_AIGroup group) { return m_Roster.GetGroupPlayerCount(group); }
    array<ref GC_Slot> GetSlotsForGroup(SCR_AIGroup group) { return m_Roster.GetSlotsForGroup(group); }

	//------------------------------------------------------------------------------------------------
	int GetGroupSlotCount(SCR_AIGroup group, bool includeLocked = true)
	{
		return m_Roster.GetGroupSlotCount(group, includeLocked);
	}

	//------------------------------------------------------------------------------------------------
	int GetFactionSlotCount(FactionKey factionKey, bool includeLocked = true)
	{
		return m_Roster.GetFactionSlotCount(factionKey, includeLocked);
	}

    GC_Slot GetSlot(int id) { return m_Roster.GetSlot(id); }
    GC_Slot GetSlotByPlayerId(int playerId) { return m_Roster.GetSlotByPlayerId(playerId); }

	//------------------------------------------------------------------------------------------------
	//! A faction lock can survive unslotting. A replicated claim can also precede its group.
	GC_Slot GetBriefingSlot(int playerId)
	{
		GC_Slot slot = GetSlotByPlayerId(playerId);
		if (!slot || !GetPlayerFaction(playerId))
			return null;

		return slot;
	}

	GC_Slot GetSlotByUUID(UUID identity) { return m_Roster.GetSlotByUUID(identity); }
	GC_Slot GetSlotByEntity(IEntity entity) { return m_Roster.GetSlotByEntity(entity); }
    SCR_AIGroup GetRegisteredGroupByRplId(RplId groupRplId) { return m_Roster.GetGroupByRplId(groupRplId); }
    SCR_AIGroup GetPlayerGroup(int playerId) { return m_Roster.GetPlayerGroup(playerId); }
	Faction GetPlayerFaction(int playerId) { return m_Roster.GetPlayerFaction(playerId); }

	//! Publishes a role-change prompt from server authority. Transported role flags
	//! only wait for each client's PlayerManager view to converge;
	//! consumers re-query native player roles when applying presentation.
	void PublishPlayerRoleChanged(int playerId, EPlayerRole roleFlags)
	{
		if (!Replication.IsServer() || playerId <= 0)
			return;

		if (!SCR_Global.IsAdminRole(roleFlags))
		{
			GC_LobbyPlayerController voiceController = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
			if (voiceController)
			{
				voiceController.GC_SetBoundaryMap(false);
				voiceController.RevokeLobbyAdminVoice();
			}
			string activeRoom = m_VoiceState.GetPriorityRoom(playerId);
			if (!activeRoom.IsEmpty() && (activeRoom == GC_LobbyVoiceState.ADMIN_BROADCAST || !IsPrioritySpeaker(playerId)))
				ReleaseLobbyVoiceTransmission(playerId);
		}
		QueuePlayerRolePresentation(playerId, roleFlags);
		Rpc(RpcDo_PlayerRoleChanged, playerId, roleFlags);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_PlayerRoleChanged(int playerId, EPlayerRole expectedRoles)
	{
		if (Replication.IsServer())
			return;

		QueuePlayerRolePresentation(playerId, expectedRoles);
	}

	protected void QueuePlayerRolePresentation(int playerId, EPlayerRole expectedRoles)
	{
		m_mPendingRoles.Set(playerId, expectedRoles);
		m_mPendingRoleAttempts.Set(playerId, 0);
		GetGame().GetCallqueue().Remove(ReconcilePendingPlayerRoles);
		GetGame().GetCallqueue().CallLater(ReconcilePendingPlayerRoles, 0);
	}

	protected void ReconcilePendingPlayerRoles()
	{
		if (GetManager() != this)
			return;

		GetGame().GetCallqueue().Remove(ReconcilePendingPlayerRoles);
		array<int> completed = {};
		bool retry;
		foreach (int playerId, EPlayerRole expectedRoles : m_mPendingRoles)
		{
			int attempts;
			m_mPendingRoleAttempts.Find(playerId, attempts);
			EPlayerRole queriedRoles = GetGame().GetPlayerManager().GetPlayerRoles(playerId);
			if (queriedRoles == expectedRoles || attempts >= ROLE_PRESENTATION_MAX_RETRIES)
			{
				GetAdminSelectedPlayer();
				m_OnAdminSelectionChanged.Invoke();
				// Replace private choices on logout even when no parameter panel is open.
				if (Replication.IsServer() && !SCR_Global.IsAdmin(playerId))
				{
					GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
					if (controller)
						controller.SendParameterView();
				}
				m_OnPlayerRoleChanged.Invoke(playerId);
				completed.Insert(playerId);
				continue;
			}

			m_mPendingRoleAttempts.Set(playerId, attempts + 1);
			retry = true;
		}

		foreach (int completedPlayerId : completed)
		{
			m_mPendingRoles.Remove(completedPlayerId);
			m_mPendingRoleAttempts.Remove(completedPlayerId);
		}

		if (retry)
			GetGame().GetCallqueue().CallLater(ReconcilePendingPlayerRoles, ROLE_PRESENTATION_RETRY_MS);
	}

	//------------------------------------------------------------------------------------------------
	//! One server entry for manual reservations and versioned roster transfer.
	string ExecuteSlotReservation(int requesterId, string action, int slotId, UUID expectedClaim, string identityText, string playerName, string input, out string output)
	{
		output = "";
		string target = string.Format("slot=%1 operation=%2", slotId, action);
		if (!AuthorizeAdminAction(requesterId, "slot-reservation", target))
			return "Sign in as an administrator to manage reservations.";

		string outcome;
		if (action == "export")
			outcome = ExportSlotReservations(output);
		else if (GetLobbyPhase() == SCR_EGameModeState.POSTGAME)
			outcome = "This mission has ended.";
		else if (GetLobbyPhase() == SCR_EGameModeState.GAME && action != "reserve" && action != "clear")
			outcome = "Bulk reservations can be changed during slotting or briefing.";
		else if (action == "import")
			outcome = ImportSlotReservations(input);
		else if (action == "clear-all")
		{
			int cleared;
			foreach (GC_Slot reservedSlot : GetSlots())
			{
				if (!reservedSlot.IsAwaitingInitialJoin() || reservedSlot.GetPlayerId() > 0 || reservedSlot.IsKIA())
					continue;
				ReleaseSlotClaim(reservedSlot);
				cleared++;
			}
			outcome = string.Format("Cleared %1 reservations awaiting first join.", cleared);
		}
		else
		{
			GC_Slot slot = GetSlot(slotId);
			outcome = "The slot changed. Select it again and retry.";
			if (slot && slot.GetUUID() == expectedClaim)
			{
				if (action == "clear" && slot.IsAwaitingInitialJoin() && slot.GetPlayerId() <= 0 && !slot.IsKIA()
					&& (!expectedClaim.IsEmpty() || input == slot.GetCachedPlayerName()))
				{
					ReleaseSlotClaim(slot);
					outcome = "Reservation cleared.";
				}
				else if (action == "reserve")
				{
					identityText.TrimInPlace();
					identityText.ToLower();
					UUID identity = identityText;
					playerName.TrimInPlace();
					target += " identity=" + identity;
					outcome = ValidateSlotReservation(slot, identity);
					if (playerName.Length() > 128 || playerName.Contains("\n") || playerName.Contains("\r"))
						outcome = "Use a player name of 128 characters or fewer on one line.";
					if (outcome.IsEmpty())
					{
						int playerId = GetConnectedPlayerIdByIdentity(identity);
						if (slot.HasClaim())
							outcome = "This player already holds the slot. Its existing claim was kept.";
						else if (playerId > 0)
						{
							// Reuse the authoritative assignment path for connected players.
							string assigned = ExecuteAdminAssignSlot(requesterId, playerId, identity, slotId, expectedClaim);
							outcome = GC_AdminActionResultText.Get(assigned);
						}
						else
						{
							slot.ReserveIdentity(identity, playerName);
							outcome = "Slot reserved. The player will be assigned when they join.";
						}
					}
				}
				else
					outcome = "Only a reservation awaiting its first join can be cleared here.";
			}
		}
		GC_AdminActionLogger.Log(requesterId, "slot-reservation", target, outcome);
		return outcome;
	}

	//------------------------------------------------------------------------------------------------
	protected string ValidateSlotReservation(GC_Slot slot, UUID identity)
	{
		if (!UUID.IsUUID(identity) || identity.IsNull())
			return "Enter a valid Arma UID (xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx).";
		// Admin reservations can be prepared before player slot selection is opened.
		if (!slot || slot.IsKIA())
			return "This slot is unavailable.";
		SCR_AIGroup group = ResolveSlotGroup(slot);
		if (!group || !group.GetFaction())
			return "The slot's group is unavailable.";
		if (slot.HasClaim() && slot.GetUUID() != identity)
			return "This slot is already claimed. Clear its reservation or remove its player first.";
		if (GetLotteryForSlot(slot.GetID()))
			return "This slot has an active lottery.";
		GC_Slot current = m_Roster.GetSlotByUUID(identity);
		if (current && current != slot && (current.GetPlayerId() <= 0 || GetLobbyPhase() == SCR_EGameModeState.GAME))
			return "This UID already holds another slot. Clear that claim first.";
		return "";
	}

	//------------------------------------------------------------------------------------------------
	//! One synchronous snapshot of authored anchors; never a new slot authority.
	protected GC_SlotReservationDocument CreateReservationDocument()
	{
		GC_SlotReservationDocument document = new GC_SlotReservationDocument(GetGame().GetWorldFile());
		foreach (GC_Slot slot : GetSlots())
		{
			SCR_AIGroup group = ResolveSlotGroup(slot);
			document.AddSlot(slot, group, FindGroupSpawnTransform(group));
		}
		return document;
	}

	//------------------------------------------------------------------------------------------------
	protected string ExportSlotReservations(out string output)
	{
		return CreateReservationDocument().Export(output);
	}

	//------------------------------------------------------------------------------------------------
	//! Validate the entire proposed batch against live claims before any mutation.
	protected string ImportSlotReservations(string input)
	{
		array<ref GC_SlotReservationClaim> claims;
		string error = CreateReservationDocument().Parse(input, claims);
		if (!error.IsEmpty())
			return error;
		array<ref GC_SlotReservationClaim> pending = {};
		foreach (GC_SlotReservationClaim claim : claims)
		{
			error = ValidateSlotReservation(claim.m_Slot, claim.m_sIdentity);
			if (!error.IsEmpty())
				return string.Format("Slot %1: %2 No reservations were changed.", claim.m_Slot.GetID(), error);
			GC_Slot existingClaim = m_Roster.GetSlotByUUID(claim.m_sIdentity);
			if (existingClaim && existingClaim != claim.m_Slot)
				return "An imported player already occupies another slot. Use manual assignment to move them.";
			if (existingClaim != claim.m_Slot)
				pending.Insert(claim);
		}
		foreach (GC_SlotReservationClaim reservation : pending)
			reservation.m_Slot.ReserveIdentity(reservation.m_sIdentity, reservation.m_sPlayerName);
		foreach (GC_SlotReservationClaim accepted : pending)
		{
			int playerId = GetConnectedPlayerIdByIdentity(accepted.m_sIdentity);
			if (playerId > 0)
				QueuePlayerCatchUp(playerId);
		}
		return string.Format("Reserved %1 slots. Connected players will join their slots. Matching claims and blank UIDs made no changes.", pending.Count());
	}

	//------------------------------------------------------------------------------------------------
	//! Zero selects the most recently started open draw for /join.
	GC_SlotLottery GetSlotLottery(int lotteryId = 0)
	{
		return GetLotteryRuntime().GetSlotLottery(lotteryId);
	}

	//------------------------------------------------------------------------------------------------
	GC_SlotLottery GetLotteryForSlot(int slotId)
	{
		return GetLotteryRuntime().GetLotteryForSlot(slotId);
	}

	//------------------------------------------------------------------------------------------------
	//! Scope is resolved from native group/faction references, never client-provided slot lists.
	void CollectLotterySlots(string factionKey, RplId groupId, int slotId, out array<int> slots)
	{
		slots.Clear();
		foreach (GC_Slot slot : GetSlots())
		{
			if (!slot || slot.HasClaim() || slot.GetState() != GC_SlotState.FREE)
				continue;
			SCR_AIGroup group = ResolveSlotGroup(slot);
			if (!group || !group.GetFaction())
				continue;
			if (slotId >= 0 && slot.GetID() == slotId)
				slots.Insert(slot.GetID());
			else if (slotId < 0 && groupId != RplId.Invalid() && slot.GetGroupRplId() == groupId)
				slots.Insert(slot.GetID());
			else if (slotId < 0 && groupId == RplId.Invalid() && !factionKey.IsEmpty()
				&& group.GetFaction().GetFactionKey() == factionKey)
				slots.Insert(slot.GetID());
		}
	}

	//------------------------------------------------------------------------------------------------
	string StartSlotLottery(int requesterId, string factionKey, RplId groupId, int slotId, int durationSeconds = GC_SlotLottery.DEFAULT_SECONDS)
	{
		string target = string.Format("faction=%1 group=%2 slot=%3 seconds=%4", factionKey, groupId, slotId, durationSeconds);
		if (!AuthorizeAdminAction(requesterId, "lottery-start", target))
			return "You must be logged in as an admin.";
		if (durationSeconds < GC_SlotLottery.MIN_SECONDS || durationSeconds > GC_SlotLottery.MAX_SECONDS)
		{
			GC_AdminActionLogger.Log(requesterId, "lottery-start", target, "rejected-invalid-duration");
			return string.Format("Choose a lottery duration between %1 and %2 seconds.", GC_SlotLottery.MIN_SECONDS, GC_SlotLottery.MAX_SECONDS);
		}
		string outcome = GetLotteryRuntime().StartSlotLottery(requesterId, factionKey, groupId, slotId, durationSeconds);
		GC_AdminActionLogger.Log(requesterId, "lottery-start", target, outcome);
		return outcome;
	}

	//------------------------------------------------------------------------------------------------
	bool CanEnterSlotLottery(int playerId, int lotteryId)
	{
		return GetLotteryRuntime().CanEnterSlotLottery(playerId, lotteryId);
	}

	//------------------------------------------------------------------------------------------------
	string EnterSlotLottery(int playerId, int expectedId, bool enter)
	{
		return GetLotteryRuntime().EnterSlotLottery(playerId, expectedId, enter);
	}

	//------------------------------------------------------------------------------------------------
	protected GC_SlotLotteryRuntime GetLotteryRuntime()
	{
		if (!m_SlotLotteries)
		{
			m_SlotLotteries = new GC_SlotLotteryRuntime(this);
			m_SlotLotteries.m_OnChanged.Insert(PublishSlotLottery);
			m_SlotLotteries.m_OnAnnouncement.Insert(AnnounceSlotLottery);
		}
		return m_SlotLotteries;
	}

	//------------------------------------------------------------------------------------------------
	//! Shared admission policy for previews and delayed draws; no claim is made here.
	bool CanUseLotterySlot(int playerId, int slotId)
	{
		GC_Slot slot = GetSlot(slotId);
		return GetManager() == this && slot && !slot.HasClaim() && CanPlayerUseSlot(playerId, slot, true);
	}

	//------------------------------------------------------------------------------------------------
	//! The runtime may select a winner, but only this canonical transaction assigns it.
	bool TryAssignLotteryWinner(int playerId, int lotteryId, int slotId)
	{
		GC_SlotLottery lottery = GetLotteryForSlot(slotId);
		if (!Replication.IsServer() || GetManager() != this || m_bShutdown
			|| !lottery || lottery.m_iId != lotteryId || lottery.GetSecondsRemaining() > 0
			|| !lottery.m_aEntrants.Contains(GetPlayerVoiceIdentity(playerId)) || !CanUseLotterySlot(playerId, slotId))
			return false;
		return ApplyPlayerSlotAssignment(playerId, GetSlot(slotId), false, false);
	}

	//------------------------------------------------------------------------------------------------
	protected void AnnounceSlotLottery(GC_SlotLottery lottery, string message)
	{
		if (!Replication.IsServer() || GetManager() != this || m_bShutdown)
			return;

		Rpc(RpcDo_SlotLotteryAnnouncement, message);
		if (GetGame().GetPlayerController())
			SCR_ChatPanelManager.GetInstance().GC_ShowLotteryMessage(message);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_SlotLotteryAnnouncement(string message)
	{
		if (!Replication.IsServer() && GetManager() == this && !m_bShutdown)
			SCR_ChatPanelManager.GetInstance().GC_ShowLotteryMessage(message);
	}

	//------------------------------------------------------------------------------------------------
	protected void AnnounceLobbyNotice(string title, string message, int senderId = 0)
	{
		GC_AdminSession admin = GC_AdminSession.GetManager();
		if (!admin)
			return;
		int messageId = admin.NextMessageId();
		array<int> players = {};
		GetGame().GetPlayerManager().GetPlayers(players);
		foreach (int playerId : players)
		{
			GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
			if (controller)
				controller.DeliverAdminMessage(messageId, senderId, title, GC_EAdminMessageAudience.ALL_PLAYERS, message, true, false, true, title);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void PublishSlotLottery(GC_SlotLottery lottery)
	{
		Rpc(RpcDo_SlotLottery, lottery.m_iId, lottery.m_Deadline,
			lottery.m_sLabel, lottery.m_aSlotIds, lottery.m_aEntrants);
		m_OnSlotLotteriesChanged.Invoke();
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_SlotLottery(int id, WorldTimestamp deadline, string label, array<int> slots, array<string> entrants)
	{
		if (Replication.IsServer() || GetManager() != this || m_bShutdown)
			return;
		if (GetLotteryRuntime().ApplySnapshot(id, deadline, label, slots, entrants))
			m_OnSlotLotteriesChanged.Invoke();
	}

	//------------------------------------------------------------------------------------------------
	string ExecuteAdminAssignSlot(int requesterId, int playerId, UUID expectedIdentity, int slotId, UUID expectedClaim)
	{
		string target = string.Format("player=%1 identity=%2 slot=%3 claim=%4", playerId, expectedIdentity, slotId, expectedClaim);
		if (!AuthorizeAdminAction(requesterId, "slot-assign", target))
			return "rejected-not-logged-in";
		string outcome = "rejected-stale-target";
		GC_Slot slot = GetSlot(slotId);
		if (slot && slot.GetUUID() == expectedClaim && !expectedIdentity.IsEmpty() && GetConnectedPlayerIdByIdentity(expectedIdentity) == playerId)
			outcome = AssignAdminPlayer(playerId, slot, false);
		GC_AdminActionLogger.Log(requesterId, "slot-assign", target, outcome, playerId, expectedIdentity);
		return outcome;
	}

	//------------------------------------------------------------------------------------------------
	protected string AssignAdminPlayer(int playerId, GC_Slot slot, bool replaceCommander)
	{
		SCR_EGameModeState phase = GetLobbyPhase();
		SCR_AIGroup group = ResolveSlotGroup(slot);
		if (slot.IsKIA() || !group || !group.GetFaction() || phase == SCR_EGameModeState.POSTGAME
			|| (!replaceCommander && slot.HasClaim() && slot.GetPlayerId() != playerId))
			return "rejected-slot-unavailable";

		if ((phase == SCR_EGameModeState.BRIEFING || phase == SCR_EGameModeState.GAME) && !SpawnSlotEntity(slot, true, group))
			return "failed-character-spawn";
		if (!ApplyPlayerSlotAssignment(playerId, slot, false, true, replaceCommander))
			return "failed-group-assignment";

		PlayerController controller = GetGame().GetPlayerManager().GetPlayerController(playerId);
		if (phase == SCR_EGameModeState.GAME && (!controller || controller.GetControlledEntity() != slot.GetEntity()))
			return "assigned-character-entry-failed";
		return "applied";
	}

	//------------------------------------------------------------------------------------------------
	//! Slot actions designate a role. Player actions fill the displayed CO role only.
	string ExecuteAdminCommander(int requesterId, string key, int slotId, UUID claim, int playerId, UUID identity)
	{
		string target = string.Format("faction=%1 slot=%2 player=%3", key, slotId, playerId);
		if (!AuthorizeAdminAction(requesterId, "make-co", target))
			return "rejected-not-logged-in";

		string outcome = "rejected-stale-target";
		GC_Slot slot = GetSlot(slotId);
		Faction faction = GetRegisteredFaction(key);
		if (slot && faction && slot.GetGroup() && slot.GetGroup().GetFaction() == faction
			&& !slot.IsKIA() && GetLobbyPhase() != SCR_EGameModeState.POSTGAME)
		{
			if (playerId == 0 && identity.IsEmpty())
				outcome = "applied";
			else if (playerId > 0 && GetConnectedPlayerIdByIdentity(identity) == playerId
				&& slot == GetFactionCommanderSlot(key) && slot.GetUUID() == claim)
				outcome = AssignAdminPlayer(playerId, slot, true);

			if (outcome == "applied" || outcome == "assigned-character-entry-failed")
			{
				ApplyCommanderSlot(key, slotId);
				Rpc(RpcDo_CommanderSlot, key, slotId);
			}
		}
		GC_AdminActionLogger.Log(requesterId, "make-co", target, outcome, playerId, identity);
		return outcome;
	}

	//------------------------------------------------------------------------------------------------
	protected void ApplyCommanderSlot(string key, int slotId)
	{
		GC_Slot previous = GetFactionCommanderSlot(key);
		m_Roster.SetCommanderSlot(key, slotId);
		GC_Slot selected = GetSlot(slotId);
		if (previous == selected)
			return;

		array<GC_Slot> changed = {};
		if (previous)
			changed.Insert(previous);
		if (selected)
			changed.Insert(selected);
		NotifySlotBatch(changed);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_CommanderSlot(string key, int slotId)
	{
		if (!Replication.IsServer() && GetManager() == this && !m_bShutdown)
			ApplyCommanderSlot(key, slotId);
	}

	//------------------------------------------------------------------------------------------------
	int GetFactionLockOverride() { return m_iFactionLockOverride; }
	bool IsFactionBalanceEnforced() { return m_bEnforceFactionBalance; }
	int GetFactionRulesRevision() { return m_iFactionRulesRevision; }

	//------------------------------------------------------------------------------------------------
	bool IsFactionSwitchLocked()
	{
		if (m_iFactionLockOverride == 1)
			return true;
		if (m_iFactionLockOverride == 2)
			return false;
		return GC_LobbyPhase.IsAtOrAfter(GetLobbyPhase(), SCR_EGameModeState.BRIEFING);
	}

	//------------------------------------------------------------------------------------------------
	bool IsPlayerFactionLocked(int playerId)
	{
		if (playerId <= 0 || !IsFactionSwitchLocked() || !GetPlayerFaction(playerId))
			return false;
		if (SCR_Global.IsAdmin(playerId))
			return false;
		return !m_aFactionUnlockedIdentities.Contains(GetPlayerVoiceIdentity(playerId));
	}

	//------------------------------------------------------------------------------------------------
	string ExecuteAdminRemoveFactionLock(int requesterId, int playerId, UUID expectedIdentity)
	{
		string target = string.Format("player=%1 identity=%2", playerId, expectedIdentity);
		if (!AuthorizeAdminAction(requesterId, "faction-unlock", target))
			return "rejected-not-logged-in";

		string outcome = "applied";
		if (expectedIdentity.IsEmpty() || GetPlayerVoiceIdentity(playerId) != expectedIdentity
			|| !GetGame().GetPlayerManager().IsPlayerConnected(playerId))
			outcome = "rejected-stale-target";
		else if (GetLobbyPhase() == SCR_EGameModeState.POSTGAME || !IsPlayerFactionLocked(playerId))
			outcome = "rejected-not-faction-locked";
		else
		{
			m_aFactionUnlockedIdentities.Insert(expectedIdentity);
			m_iFactionRulesRevision++;
			Rpc(RpcDo_AdminFactionRules, m_iFactionRulesRevision, m_iFactionLockOverride,
				m_bEnforceFactionBalance, m_aFactionUnlockedIdentities);
			m_OnFactionRulesChanged.Invoke(m_iFactionRulesRevision);
		}
		GC_AdminActionLogger.Log(requesterId, "faction-unlock", target, outcome, playerId, expectedIdentity);
		return outcome;
	}

	//------------------------------------------------------------------------------------------------
	string ExecuteAdminFactionRules(int requesterId, int expectedRevision, int lockOverride, bool enforceBalance)
	{
		string target = string.Format("revision=%1 lockMode=%2 balance=%3", expectedRevision, lockOverride, enforceBalance);
		if (!AuthorizeAdminAction(requesterId, "faction-rules", target))
			return "rejected-not-logged-in";
		string outcome = "applied";
		if (expectedRevision != m_iFactionRulesRevision)
			outcome = "rejected-stale-rules";
		else if (lockOverride < 0 || lockOverride > 2 || GetLobbyPhase() == SCR_EGameModeState.POSTGAME)
			outcome = "rejected-faction-rules";
		else
		{
			m_iFactionLockOverride = lockOverride;
			m_bEnforceFactionBalance = enforceBalance;
			m_iFactionRulesRevision++;
			Rpc(RpcDo_AdminFactionRules, m_iFactionRulesRevision, lockOverride, enforceBalance, m_aFactionUnlockedIdentities);
			m_OnFactionRulesChanged.Invoke(m_iFactionRulesRevision);
		}
		GC_AdminActionLogger.Log(requesterId, "faction-rules", target, outcome);
		return outcome;
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_AdminFactionRules(int revision, int lockOverride, bool enforceBalance, array<string> unlockedIdentities)
	{
		if (Replication.IsServer() || GC_LobbyManager.GetManager() != this || m_bShutdown || revision <= m_iFactionRulesRevision)
			return;
		m_iFactionRulesRevision = revision;
		m_iFactionLockOverride = lockOverride;
		m_bEnforceFactionBalance = enforceBalance;
		m_aFactionUnlockedIdentities.Copy(unlockedIdentities);
		m_OnFactionRulesChanged.Invoke(revision);
	}

	//------------------------------------------------------------------------------------------------
	//! Regular players obey proportional quotas; authenticated admins are exempt.
	bool CanPlayerJoinBalancedFaction(int playerId, Faction targetFaction)
	{
		if (!targetFaction)
			return false;
		if (!m_bEnforceFactionBalance || GetPlayerFaction(playerId) == targetFaction
			|| (playerId > 0 && SCR_Global.IsAdmin(playerId)))
			return true;
		int quota = GetFactionBalanceQuota(targetFaction.GetFactionKey());
		if (quota < 0)
			return true;
		array<int> players = {};
		GetGame().GetPlayerManager().GetPlayers(players);
		int occupants;
		foreach (int connectedPlayerId : players)
		{
			if (GetPlayerFaction(connectedPlayerId) == targetFaction)
				occupants++;
		}
		return occupants < quota;
	}

	//------------------------------------------------------------------------------------------------
	//! Shared admission/display quota; -1 means this mission has no ratio limit.
	int GetFactionBalanceQuota(FactionKey factionKey)
	{
		if (!m_bEnforceFactionBalance)
			return -1;
		array<string> keys;
		array<int> quotas;
		array<int> players;
		GetFactionBalanceTargets(keys, quotas, players);
		if (keys.Count() < 2)
			return -1;
		int index = keys.Find(factionKey);
		if (index < 0)
			return 0;
		return quotas[index];
	}

	//------------------------------------------------------------------------------------------------
	//! Informational targets remain available when balance enforcement is off.
	//! Include every connected player and total capacity, including locked slots.
	void GetFactionBalanceTargets(out array<string> keys, out array<int> targets, out array<int> players)
	{
		keys = {};
		foreach (Faction faction : GetRegisteredFactions())
		{
			if (faction && GetFactionSlotCount(faction.GetFactionKey()) > 0)
				keys.Insert(faction.GetFactionKey());
		}
		keys.Sort();
		array<int> capacities = {};
		foreach (string key : keys)
			capacities.Insert(GetFactionSlotCount(key));
		players = {};
		GetGame().GetPlayerManager().GetPlayers(players);
		GC_FactionBalancePolicy.Calculate(capacities, players.Count(), targets);
	}

	//------------------------------------------------------------------------------------------------
	//! Validates a player target against the current session and character, not a cached menu.
	string ValidateAdminFollowPlayer(int requesterId, int targetId, UUID expectedIdentity, out RplId entityId)
	{
		entityId = RplId.Invalid();
		string target = string.Format("player=%1 identity=%2", targetId, expectedIdentity);
		if (!AuthorizeAdminAction(requesterId, "spectator-follow", target))
			return "rejected-not-logged-in";
		string outcome = "rejected-stale-player";
		PlayerManager players = GetGame().GetPlayerManager();
		GC_LobbyPlayerController requester = GC_LobbyPlayerController.Cast(players.GetPlayerController(requesterId));
		if (!expectedIdentity.IsEmpty() && players.IsPlayerConnected(targetId) && GetPlayerVoiceIdentity(targetId) == expectedIdentity)
		{
			outcome = "unavailable-follow-camera";
			IEntity entity = players.GetPlayerControlledEntity(targetId);
			if (requester && requester.GetLobbyPlayerState() == GC_ELobbyPlayerState.SPECTATOR && requesterId != targetId
				&& CanSpectatePlayer(requesterId, targetId) && entity && !entity.FindComponent(GC_LobbySpectatorBodyComponent))
			{
				CharacterControllerComponent character = CharacterControllerComponent.Cast(entity.FindComponent(CharacterControllerComponent));
				RplComponent replication = RplComponent.Cast(entity.FindComponent(RplComponent));
				if (character && !character.IsDead() && !character.IsUnconscious() && replication)
				{
					entityId = replication.Id();
					if (entityId.IsValid())
						outcome = "authorized";
				}
			}
		}
		// Authorization is not proof that the owner's local camera attached successfully.
		GC_AdminActionLogger.Log(requesterId, "spectator-follow", target, outcome);
		return outcome;
	}

	//------------------------------------------------------------------------------------------------
	string GetAdminSessionReport(int requesterId, string search)
	{
		string context = string.Format("search length=%1", search.Length());
		if (!AuthorizeAdminAction(requesterId, "admin-session-report", context))
			return "A current admin login is required.";
		if (search.Length() > 128)
		{
			GC_AdminActionLogger.Log(requesterId, "admin-session-report", context, "rejected: filter too long");
			return "Search must be at most 128 characters.";
		}
		GC_SessionLogComponent logs = GC_SessionLogComponent.GetInstance();
		if (!logs)
			return "Session logs unavailable.";
		array<string> rows;
		int next;
		string status;
		logs.ReadPage(requesterId, search, "", 0, rows, next, status);
		string report = status;
		for (int index; index < rows.Count(); index += 5)
			report += string.Format("\n%1 / %2 / %3 / %4", rows[index + 1], rows[index + 2], rows[index + 3], rows[index + 4]);
		GC_AdminActionLogger.Log(requesterId, "admin-session-report", search, "returned current page");
		return report;
	}

	//------------------------------------------------------------------------------------------------
	//! Resolve Game Master's selected group or character through native membership.
	bool GetEditorPlayableCharacters(IEntity entity, out array<IEntity> characters)
	{
		characters = {};
		if (GetManager() != this || !entity || GetLobbyPhase() == SCR_EGameModeState.POSTGAME)
			return false;

		SCR_AIGroup group = SCR_AIGroup.Cast(entity);
		if (group)
		{
			array<AIAgent> agents = {};
			group.GetAgents(agents);
			foreach (AIAgent agent : agents)
			{
				if (agent && agent.GetControlledEntity())
					characters.Insert(agent.GetControlledEntity());
			}
			foreach (GC_Slot slot : m_Roster.GetSlotsForGroup(group))
			{
				IEntity member = slot.GetEntity();
				if (member && !characters.Contains(member))
					characters.Insert(member);
			}
		}
		else if (ChimeraCharacter.Cast(entity))
		{
			characters.Insert(entity);
		}

		return !characters.IsEmpty();
	}

	//------------------------------------------------------------------------------------------------
	//! Game Master's server attribute supplies the editor owner's authenticated ID.
	//! Preflight the whole selection before changing any slot or AI state.
	string ExecuteEditorPlayable(int requesterId, IEntity entity, bool playable)
	{
		string target = string.Format("entity=%1 playable=%2", entity, playable);
		if (!AuthorizeAdminAction(requesterId, "editor-playable", target))
		{
			GC_LobbyPlayerController rejectedController = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(requesterId));
			if (rejectedController)
				rejectedController.SendEditorPlayableResult("rejected-not-logged-in");
			return "rejected-not-logged-in";
		}

		string outcome = ApplyEditorPlayable(entity, playable);
		GC_AdminActionLogger.Log(requesterId, "editor-playable", target, outcome);
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(requesterId));
		if (controller)
			controller.SendEditorPlayableResult(outcome);
		return outcome;
	}

	//------------------------------------------------------------------------------------------------
	protected string ApplyEditorPlayable(IEntity entity, bool playable)
	{
		array<IEntity> characters;
		if (!GetEditorPlayableCharacters(entity, characters))
			return "rejected-incompatible-character";

		SCR_AIGroup selectedGroup = SCR_AIGroup.Cast(entity);
		if (!playable && selectedGroup)
		{
			foreach (GC_Slot groupSlot : m_Roster.GetSlotsForGroup(selectedGroup))
			{
				if (groupSlot.HasClaim() || !groupSlot.GetEntity())
					return "rejected-playable-occupied";
			}
		}

		int addedSlots;
		foreach (IEntity character : characters)
		{
			GC_Slot existing = m_Roster.GetSlotByEntity(character);
			if (playable)
			{
				if (existing)
					continue;
				if (!GetPlayableCharacterGroup(character))
					return "rejected-incompatible-character";
				addedSlots++;
			}
			else if (existing)
			{
				// Removing a property must never evict a player or release a reservation.
				ChimeraCharacter soldier = ChimeraCharacter.Cast(character);
				if (existing.HasClaim() || !soldier || !soldier.GetCharacterController()
					|| soldier.GetCharacterController().IsPlayerControlled()
					|| !character.FindComponent(AIControlComponent))
					return "rejected-playable-occupied";
			}
		}

		if (m_Roster.GetSlots().Count() + addedSlots > MAX_ROSTER_SLOTS)
			return "rejected-slot-limit";

		int changed;
		foreach (IEntity character : characters)
		{
			GC_Slot existing = m_Roster.GetSlotByEntity(character);
			if (playable && !existing)
			{
				RplComponent replication = RplComponent.Cast(character.FindComponent(RplComponent));
				SCR_AIGroup group = GetPlayableCharacterGroup(character);
				int createdSlotId;
				string result = MakeAdminCharacterPlayable(replication.Id(), Replication.FindItemId(group), createdSlotId);
				if (result != "applied")
					return string.Format("%1 changed=%2", result, changed);
				changed++;
			}
			else if (!playable && existing)
			{
				AIControlComponent aiControl = AIControlComponent.Cast(character.FindComponent(AIControlComponent));
				aiControl.ActivateAI();
				if (!aiControl.IsAIActivated())
					return string.Format("failed-ai-activation changed=%1", changed);
				string result = ApplyAdminSlotAction(existing, GC_EAdminSlotAction.REMOVE);
				if (result != "applied")
				{
					aiControl.DeactivateAI();
					return string.Format("%1 changed=%2", result, changed);
				}
				changed++;
			}
		}
		return "applied";
	}

	//------------------------------------------------------------------------------------------------
	//! Shared presentation preflight. The server repeats it at execution time.
	SCR_AIGroup GetPlayableCharacterGroup(IEntity entity)
	{
		if (!entity || GetLobbyPhase() == SCR_EGameModeState.POSTGAME || m_Roster.GetSlotByEntity(entity))
			return null;
		ChimeraCharacter character = ChimeraCharacter.Cast(entity);
		if (!character || !character.GetCharacterController())
			return null;
		CharacterControllerComponent controller = character.GetCharacterController();
		if (controller.IsDead() || controller.IsUnconscious() || controller.IsPlayerControlled())
			return null;
		if (GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(entity) > 0)
			return null;
		AIControlComponent aiControl = AIControlComponent.Cast(entity.FindComponent(AIControlComponent));
		if (!aiControl || !aiControl.GetAIAgent())
			return null;
		SCR_AIGroup group = SCR_AIGroup.Cast(aiControl.GetAIAgent().GetParentGroup());
		if (!group || !group.GetFaction() || !Replication.FindItemId(group).IsValid())
			return null;
		FactionAffiliationComponent affiliation = FactionAffiliationComponent.Cast(entity.FindComponent(FactionAffiliationComponent));
		if (!affiliation || affiliation.GetAffiliatedFaction() != group.GetFaction())
			return null;
		EntityPrefabData prefabData = entity.GetPrefabData();
		RplComponent replication = RplComponent.Cast(entity.FindComponent(RplComponent));
		if (!prefabData || prefabData.GetPrefabName().IsEmpty() || !replication || !replication.Id().IsValid())
			return null;
		return group;
	}

	//------------------------------------------------------------------------------------------------
	string ExecuteAdminMakePlayable(int requesterId, RplId entityId, RplId expectedGroup)
	{
		string target = string.Format("character=%1 group=%2", entityId, expectedGroup);
		if (!AuthorizeAdminAction(requesterId, "slot-make-playable", target))
			return "rejected-not-logged-in";
		int createdSlotId = -1;
		string outcome = MakeAdminCharacterPlayable(entityId, expectedGroup, createdSlotId);
		GC_AdminActionLogger.Log(requesterId, "slot-make-playable", target, string.Format("%1 slot=%2", outcome, createdSlotId));
		return outcome;
	}

	//------------------------------------------------------------------------------------------------
	protected string MakeAdminCharacterPlayable(RplId entityId, RplId expectedGroup, out int createdSlotId)
	{
		createdSlotId = -1;
		RplComponent replication = RplComponent.Cast(Replication.FindItem(entityId));
		if (!replication || replication.IsProxy())
			return "rejected-stale-character";
		IEntity entity = replication.GetEntity();
		SCR_AIGroup group = GetPlayableCharacterGroup(entity);
		if (!group || Replication.FindItemId(group) != expectedGroup)
			return "rejected-incompatible-character";
		if (m_Roster.GetSlots().Count() >= MAX_ROSTER_SLOTS)
			return "rejected-slot-limit";

		bool insertLeaderFirst = !group.IsPlayable() && group.GetLeaderEntity() == entity;
		AIControlComponent aiControl = AIControlComponent.Cast(entity.FindComponent(AIControlComponent));
		aiControl.DeactivateAI();
		if (aiControl.IsAIActivated())
			return "failed-ai-deactivation";
		// Game Master groups already have their soldiers. Register only their
		// native group here; the authored-prefab path would duplicate their slots.
		RegisterGroup(group, false);
		int nextIndex;
		foreach (GC_Slot existing : m_Roster.GetSlotsForGroup(group))
		{
			// Native multi-selection can write a soldier's property before the
			// group's. Insert the leader ahead of those already adopted slots.
			// Keep authored playable-group indices (and their stable keys) intact.
			if (insertLeaderFirst)
				existing.SetGroupSlotIndex(existing.GetGroupSlotIndex() + 1);
			else if (existing.GetGroupSlotIndex() >= nextIndex)
				nextIndex = existing.GetGroupSlotIndex() + 1;
		}
		ResourceName prefab = entity.GetPrefabData().GetPrefabName();
		GC_Slot slot = new GC_Slot();
		slot.SetID(m_Roster.AllocateSlotId());
		slot.SetAdminLocked(ShouldNewSlotsStartLocked());
		slot.SetGroup(group);
		slot.SetGroupSlotIndex(nextIndex);
		slot.SetAuthoredPrefab(prefab);
		slot.SetResolvedPrefab(prefab);
		slot.SetAdminSpawnPoint(new GC_SlotSpawnPoint(entity.GetOrigin(), entity.GetAngles()));
		slot.SetEntity(entity);
		m_Roster.AddSlot(slot);
		SubscribeToSlotEvents(slot);
		UpdateSlot(slot);
		NotifyGroupFactionUpdated(group);
		createdSlotId = slot.GetID();
		return "applied";
	}

	//------------------------------------------------------------------------------------------------
	protected GC_Slot NewAdminSlot(GC_Slot source, SCR_AIGroup group, int index, GC_SlotSpawnPoint point)
	{
		GC_Slot slot = new GC_Slot();
		slot.SetID(m_Roster.AllocateSlotId());
		slot.SetAdminLocked(ShouldNewSlotsStartLocked());
		slot.SetGroup(group);
		slot.SetGroupSlotIndex(index);
		slot.SetAuthoredPrefab(source.GetAuthoredPrefab());
		slot.SetResolvedPrefab(source.GetResolvedPrefab());
		slot.SetVariantPolicy(source.GetVariantPolicy());
		slot.SetAdminSpawnPoint(point);
		return slot;
	}

	//------------------------------------------------------------------------------------------------
	//! Only the synchronous spawn of the matching group prefab may use the template.
	SCR_AIGroup GetDuplicateSource(SCR_AIGroup group)
	{
		if (!m_DuplicateSource || !group || !group.GetPrefabData() || group == m_DuplicateSource)
			return null;
		if (SCR_ResourceNameUtils.GetPrefabName(group) != SCR_ResourceNameUtils.GetPrefabName(m_DuplicateSource))
			return null;
		return m_DuplicateSource;
	}

	//------------------------------------------------------------------------------------------------
	//! Slot IDs are monotonic. A removed template cannot target a replacement group.
	string ExecuteAdminDuplicateGroup(int requesterId, int templateSlotId)
	{
		string target = string.Format("template=%1", templateSlotId);
		if (!AuthorizeAdminAction(requesterId, "group-duplicate", target))
			return "rejected-not-logged-in";

		GC_Slot templateSlot = GetSlot(templateSlotId);
		SCR_AIGroup source;
		if (templateSlot)
			source = m_Roster.GetGroupByRplId(templateSlot.GetGroupRplId());

		string outcome = "rejected-stale-template";
		SCR_AIGroup copy;
		if (source && source.GetFaction() && source.GetPrefabData() && templateSlot.GetGroup() == source)
		{
			target += string.Format(" group=%1 callsign=%2", templateSlot.GetGroupRplId(), GC_GroupCallsignHelper.GetDisplayName(source));
			outcome = DuplicateGroup(source, copy);
			if (copy)
				target += string.Format(" copy=%1 slots=%2 offset=%3", Replication.FindItemId(copy), GetGroupSlotCount(copy),
					copy.GetOrigin() - FindGroupSpawnTransform(source).GetOrigin());
		}
		GC_AdminActionLogger.Log(requesterId, "group-duplicate", target, outcome);
		return outcome;
	}

	//------------------------------------------------------------------------------------------------
	protected string DuplicateGroup(SCR_AIGroup source, out SCR_AIGroup copy)
	{
		GC_PlayerGroupSpawnTransform anchor = FindGroupSpawnTransform(source);
		if (!anchor || m_DuplicateSource || GetLobbyPhase() == SCR_EGameModeState.POSTGAME)
			return "rejected-create-state";

		array<ref GC_Slot> members = GetSlotsForGroup(source);
		if (members.IsEmpty() || GetSlots().Count() + members.Count() > MAX_ROSTER_SLOTS)
			return "rejected-slot-limit";

		array<ref EntitySpawnParams> points = {};
		foreach (GC_Slot member : members)
		{
			if (member.GetGroupSlotIndex() < 0 || member.GetResolvedPrefab().IsEmpty())
				return "rejected-slot-prefab";
			points.Insert(GetSlotSpawnParams(member, source));
		}
		vector shift;
		if (!FindDuplicateOffset(points, shift))
			return "rejected-group-space";

		ResourceName resourceName = SCR_ResourceNameUtils.GetPrefabName(source);
		if (resourceName.IsEmpty())
			return "rejected-group-prefab";
		Resource prefab = Resource.Load(resourceName);
		if (!prefab || !prefab.IsValid())
			return "rejected-group-prefab";

		EntitySpawnParams params = new EntitySpawnParams();
		params.TransformMode = ETransformMode.WORLD;
		anchor.ApplyRotation(params);
		params.Transform[3] = anchor.GetOrigin() + shift;
		m_DuplicateSource = source;
		IEntity entity = GetGame().SpawnEntityPrefab(prefab, null, params);
		m_DuplicateSource = null;

		SCR_AIGroup group = SCR_AIGroup.Cast(entity);
		if (!group || !group.IsPlayable() || group.GetFaction() != source.GetFaction() || !Replication.FindItemId(group).IsValid())
		{
			if (entity)
				SCR_EntityHelper.DeleteEntityAndChildren(entity);
			return "failed-group-spawn";
		}

		// World instances can replace the prefab's native unit list.
		group.m_aUnitPrefabSlots = {};
		foreach (GC_Slot unit : members)
		{
			int unitIndex = unit.GetGroupSlotIndex();
			if (unitIndex >= group.m_aUnitPrefabSlots.Count())
				group.m_aUnitPrefabSlots.Resize(unitIndex + 1);
			group.m_aUnitPrefabSlots[unitIndex] = unit.GetAuthoredPrefab();
		}
		RegisterGroup(group, false);
		foreach (int index, GC_Slot original : members)
		{
			EntitySpawnParams point = points[index];
			vector position = point.Transform[3] + shift;
			bool snap = source.GC_ShouldSnapMembersToTerrain();
			if (original.GetAdminSpawnPoint())
				snap = original.GetAdminSpawnPoint().ShouldSnapToTerrain();
			if (snap)
				position[1] = GetGame().GetWorld().GetSurfaceY(position[0], position[2]);

			GC_SlotSpawnPoint spawn = new GC_SlotSpawnPoint(position, Math3D.MatrixToAngles(point.Transform), snap);
			GC_Slot slot = NewAdminSlot(original, group, original.GetGroupSlotIndex(), spawn);
			slot.SetTeamColor(original.GetTeamColor());
			m_Roster.AddSlot(slot);
			SubscribeToSlotEvents(slot);
			UpdateSlot(slot);
		}
		NotifyGroupFactionUpdated(group);
		copy = group;
		return "applied";
	}

	//------------------------------------------------------------------------------------------------
	//! Move the entire formation together, avoiding other authored and copied slots.
	protected bool FindDuplicateOffset(array<ref EntitySpawnParams> points, out vector shift)
	{
		array<vector> occupied = {};
		foreach (GC_Slot slot : GetSlots())
		{
			SCR_AIGroup group = slot.GetGroup();
			if (group)
				occupied.Insert(GetSlotSpawnParams(slot, group).Transform[3]);
		}

		vector minimum, maximum;
		GetGame().GetWorld().GetBoundBox(minimum, maximum);
		for (float radius = 3; radius <= 12; radius += 3)
		{
			for (int angle = 0; angle < 360; angle += 45)
			{
				shift = Vector(angle, 0, 0).AnglesToVector() * radius;
				bool clear = true;
				foreach (EntitySpawnParams point : points)
				{
					vector candidate = point.Transform[3] + shift;
					if (candidate[0] < minimum[0] || candidate[0] > maximum[0] || candidate[2] < minimum[2] || candidate[2] > maximum[2])
					{
						clear = false;
						break;
					}
					foreach (vector other : occupied)
					{
						if (vector.DistanceSqXZ(candidate, other) < 2.25)
						{
							clear = false;
							break;
						}
					}
					if (!clear)
						break;
				}
				if (clear)
					return true;
			}
		}
		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! The existing registered slot supplies the approved prefab and group.
	//! No client-supplied resource name is loaded or spawned.
	string ExecuteAdminCreateSlot(int requesterId, int templateSlotId, RplId expectedGroup, vector position)
	{
		string target = string.Format("template=%1 group=%2 position=%3", templateSlotId, expectedGroup, position);
		if (!AuthorizeAdminAction(requesterId, "slot-create", target))
			return "rejected-not-logged-in";
		int createdSlotId = -1;
		string outcome = CreateAdminSlot(templateSlotId, expectedGroup, position, createdSlotId);
		GC_AdminActionLogger.Log(requesterId, "slot-create", target, string.Format("%1 slot=%2", outcome, createdSlotId));
		return outcome;
	}

	//------------------------------------------------------------------------------------------------
	protected string CreateAdminSlot(int templateSlotId, RplId expectedGroup, vector position, out int createdSlotId)
	{
		createdSlotId = -1;
		if (GetLobbyPhase() == SCR_EGameModeState.POSTGAME)
			return "rejected-create-state";
		GC_Slot source = GetSlot(templateSlotId);
		if (!source || source.GetGroupRplId() != expectedGroup)
			return "rejected-stale-template";
		SCR_AIGroup group = ResolveSlotGroup(source);
		if (!group || !m_Roster.ContainsGroup(group) || source.GetResolvedPrefab().IsEmpty())
			return "rejected-stale-template";

		vector minimum;
		vector maximum;
		GetGame().GetWorld().GetBoundBox(minimum, maximum);
		// Positive bounds checks reject NaN and infinity as well as outside-world positions.
		for (int axis; axis < 3; axis++)
		{
			if (!(position[axis] >= minimum[axis] && position[axis] <= maximum[axis]))
				return "rejected-spawn-position";
		}
		if (m_Roster.GetSlots().Count() >= MAX_ROSTER_SLOTS)
			return "rejected-slot-limit";

		int nextIndex;
		foreach (GC_Slot existing : m_Roster.GetSlotsForGroup(group))
		{
			if (existing.GetGroupSlotIndex() >= nextIndex)
				nextIndex = existing.GetGroupSlotIndex() + 1;
		}
		GC_Slot slot = NewAdminSlot(source, group, nextIndex, new GC_SlotSpawnPoint(position, group.GetAngles()));
		// Stage successfully before publishing the slot. Failure leaves the roster unchanged.
		if (!SpawnSlotEntity(slot, true, group))
			return "failed-character-spawn";
		createdSlotId = slot.GetID();
		m_Roster.AddSlot(slot);
		SubscribeToSlotEvents(slot);
		UpdateSlot(slot);
		NotifyGroupFactionUpdated(group);
		return "applied";
	}

	//------------------------------------------------------------------------------------------------
	//! Only empty slots can be locked. Free/remove explicitly release
	//! possession first; removal never deletes the represented character.
	string ExecuteAdminSlotAction(int requesterId, int slotId, UUID expectedClaim, GC_EAdminSlotAction action)
	{
		string actionName = GetAdminSlotActionName(action);
		string target = string.Format("slot=%1 claim=%2", slotId, expectedClaim);
		if (!AuthorizeAdminAction(requesterId, actionName, target))
			return "rejected-not-logged-in";
		GC_Slot slot = GetSlot(slotId);
		string outcome = "rejected-stale-slot";
		string label;
		int targetId;
		if (slot && slot.GetUUID() == expectedClaim)
		{
			label = GC_GameMasterAudit.SlotLabel(slot);
			targetId = slot.GetPlayerId();
			outcome = ApplyAdminSlotAction(slot, action);
		}
		GC_AdminActionLogger.Log(requesterId, actionName, target, outcome, targetId, expectedClaim, targetLabel: label);
		return outcome;
	}

	//------------------------------------------------------------------------------------------------
	protected string GetAdminSlotActionName(GC_EAdminSlotAction action)
	{
		switch (action)
		{
			case GC_EAdminSlotAction.LOCK:
				return "slot-lock";
			case GC_EAdminSlotAction.UNLOCK:
				return "slot-unlock";
			case GC_EAdminSlotAction.FREE:
				return "slot-free";
			case GC_EAdminSlotAction.REMOVE:
				return "slot-remove";
			case GC_EAdminSlotAction.RESPAWN_ORIGINAL:
				return "slot-respawn-original";
			case GC_EAdminSlotAction.RESPAWN_CURRENT:
				return "slot-respawn-current";
			case GC_EAdminSlotAction.FORCE_ENTRY:
				return "slot-force-entry";
			case GC_EAdminSlotAction.HEAL_OR_RESPAWN:
				return "slot-heal-respawn";
		}
		return "slot-unknown";
	}

	//------------------------------------------------------------------------------------------------
	protected string ApplyAdminSlotAction(GC_Slot slot, GC_EAdminSlotAction action)
	{
		switch (action)
		{
			case GC_EAdminSlotAction.LOCK:
				if (!slot.CanAdminLock())
					return "rejected-slot-not-empty";
				slot.SetAdminLocked(true);
				return "applied";
			case GC_EAdminSlotAction.UNLOCK:
				slot.SetAdminLocked(false);
				return "applied";
			case GC_EAdminSlotAction.FREE:
				if (!ReleaseAdminSlotPlayer(slot))
					return "failed-spectator-transfer";
				slot.SetAdminLocked(false);
				return "applied";
			case GC_EAdminSlotAction.REMOVE:
				if (!ReleaseAdminSlotPlayer(slot))
					return "failed-spectator-transfer";
				RemoveRegisteredSlot(slot);
				Rpc(RpcDo_RemoveAdminSlot, slot.GetID());
				return "applied";
			case GC_EAdminSlotAction.RESPAWN_ORIGINAL:
				return RespawnAdminSlot(slot, false, new GC_RespawnLocation());
			case GC_EAdminSlotAction.RESPAWN_CURRENT:
				return RespawnAdminSlot(slot, true, new GC_CurrentRespawnLocation());
			case GC_EAdminSlotAction.HEAL_OR_RESPAWN:
				if (GetLobbyPhase() == SCR_EGameModeState.POSTGAME)
					return "rejected-respawn-state";
				if (slot.IsKIA())
					return RespawnAdminSlot(slot, slot.GetEntity() != null);
				if (GC_AdminSession.GC_HealAdminCharacter(ChimeraCharacter.Cast(slot.GetEntity())))
					return "applied";
				return "failed-character-heal";
			case GC_EAdminSlotAction.FORCE_ENTRY:
				if (GetLobbyPhase() != SCR_EGameModeState.GAME || slot.IsKIA() || slot.GetPlayerId() <= 0)
					return "rejected-entry-state";
				if (!SpawnSlotEntity(slot, true) || !AssignSlotEntity(slot.GetPlayerId(), slot))
					return "failed-character-entry";
				return "applied";
		}
		return "rejected-unknown-action";
	}

	//------------------------------------------------------------------------------------------------
	protected bool ReleaseAdminSlotPlayer(GC_Slot slot)
	{
		int playerId = slot.GetPlayerId();
		if (playerId > 0 && GetGame().GetPlayerManager().IsPlayerConnected(playerId))
		{
			GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
			if (!controller)
				return false;
			SetSpectator(playerId, true);
			IEntity body = controller.GetControlledEntity();
			if (!body || !body.FindComponent(GC_LobbySpectatorBodyComponent))
				return false;
			SCR_AIGroup group = GetPlayerGroup(playerId);
			if (group)
				group.RemovePlayer(playerId);
			SynchronizePlayerNativeMembership(playerId);
			SetPlayerVoiceChannel(playerId, GC_VoiceChannelType.GLOBAL);
		}
		EndJipDeployment(playerId);
		slot.ReleaseClaim();
		if (playerId > 0)
			QueueAffiliationPresentation(playerId, slot.GetGroup());
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Stage a replacement before changing the claim or deleting the old body.
	//! A failed spawn/possession keeps the original slot and character intact.
	//! All replacement-character paths resolve their destination here before changing the slot.
	//! Explicit location policies override the faction default; current/original are fallback positions only.
	string RespawnAdminSlot(GC_Slot slot, bool atCurrentPosition, GC_RespawnLocation location = null, int locationIndex = 0, bool keepResolvedPrefab = false)
	{
		if (!Replication.IsServer() || GetManager() != this || m_bShutdown || !slot || locationIndex < 0)
			return "rejected-respawn-state";
		int playerId = slot.GetPlayerId();
		SCR_AIGroup group = ResolveSlotGroup(slot);
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
		if (!group || GetLobbyPhase() == SCR_EGameModeState.POSTGAME
			|| (playerId > 0 && (!controller || !GetGame().GetPlayerManager().IsPlayerConnected(playerId))))
			return "rejected-respawn-state";
		IEntity previous = slot.GetEntity();
		GC_RespawnLocation destination = location;
		if (!destination && group.GetFaction())
			destination = GC_LobbyManager.Cast(this).GC_GetRespawnLocation(group.GetFaction().GetFactionKey());
		EntitySpawnParams spawnOverride;
		if (destination)
		{
			if (!destination.IsValid() || !destination.Resolve(GetGame().GetWorld(), slot, locationIndex, spawnOverride))
				return "rejected-respawn-location";
			atCurrentPosition = false;
		}
		if (atCurrentPosition && !previous)
			return "rejected-no-current-character";
		if (!spawnOverride && !atCurrentPosition && !slot.GetAdminSpawnPoint() && !FindGroupSpawnTransform(group))
			return "rejected-original-spawn-unavailable";

		GC_Slot replacement = new GC_Slot();
		replacement.SetID(slot.GetID());
		replacement.SetAdminSpawnPoint(slot.GetAdminSpawnPoint());
		replacement.SetGroup(group);
		replacement.SetGroupSlotIndex(slot.GetGroupSlotIndex());
		replacement.SetAuthoredPrefab(slot.GetAuthoredPrefab());
		ResourceName prefab = slot.GetResolvedPrefab();
		if (!keepResolvedPrefab && slot.GetVariantPolicy() == GC_SlotVariantPolicy.REROLL_ON_RESPAWN)
			prefab = SCR_EditableEntityComponentClass.GetRandomVariant(slot.GetAuthoredPrefab());
		if (prefab.IsEmpty())
			return "failed-prefab-resolution";
		replacement.SetResolvedPrefab(prefab);
		if (atCurrentPosition)
		{
			spawnOverride = new EntitySpawnParams();
			spawnOverride.TransformMode = ETransformMode.WORLD;
			previous.GetWorldTransform(spawnOverride.Transform);
		}
		if (!SpawnSlotEntity(replacement, true, group, spawnOverride))
			return "failed-character-spawn";
		IEntity character = replacement.GetEntity();
		if (playerId > 0 && GetLobbyPhase() == SCR_EGameModeState.GAME && !AssignSlotEntity(playerId, replacement))
		{
			SCR_EntityHelper.DeleteEntityAndChildren(character);
			return "failed-character-possession";
		}

		EndJipDeployment(playerId);
		slot.SetResolvedPrefab(prefab);
		slot.SetEntity(character);
		if (playerId > 0)
		{
			slot.SetState(GC_SlotState.LOCKED);
			RefreshPlayerRadio(playerId);
		}
		else if (slot.HasClaim())
			slot.SetState(GC_SlotState.DISCONNECTED);
		else
			slot.SetState(GC_SlotState.FREE);
		// Dead player bodies keep their native garbage-collection deadline after
		// respawn. Living replacements and unclaimed AI retain immediate cleanup.
		ChimeraCharacter previousCharacter = ChimeraCharacter.Cast(previous);
		bool keepPlayerBody = playerId > 0 && previousCharacter && previousCharacter.GetCharacterController()
			&& previousCharacter.GetCharacterController().IsDead();
		if (previous && previous != character && !keepPlayerBody)
			SCR_EntityHelper.DeleteEntityAndChildren(previous);
		return "applied";
	}

	//------------------------------------------------------------------------------------------------
	string ExecuteAdminGroupLock(int requesterId, RplId groupId, bool locked)
	{
		GC_ESlotLockScope scope = GC_ESlotLockScope.GROUP;
		if (groupId == RplId.Invalid())
			scope = GC_ESlotLockScope.ALL;
		return ExecuteAdminSlotLocks(requesterId, scope, groupId, string.Empty, locked);
	}

	//------------------------------------------------------------------------------------------------
	//! Resolve the scope on authority. An invalid scoped target never means all slots.
	string ExecuteAdminSlotLocks(int requesterId, GC_ESlotLockScope scope, RplId groupId, FactionKey factionKey, bool locked, bool purge = false)
	{
		string action = "slot-group-lock";
		if (scope == GC_ESlotLockScope.FACTION)
			action = "slot-faction-lock";
		if (purge)
		{
			action = "slot-scope-purge";
			locked = true;
		}
		string target = string.Format("scope=%1 group=%2 faction=%3 locked=%4", scope, groupId, factionKey, locked);
		if (!AuthorizeAdminAction(requesterId, action, target))
			return "rejected-not-logged-in";
		if ((scope != GC_ESlotLockScope.ALL && scope != GC_ESlotLockScope.GROUP && scope != GC_ESlotLockScope.FACTION)
			|| (scope == GC_ESlotLockScope.GROUP && !GetRegisteredGroupByRplId(groupId))
			|| (scope == GC_ESlotLockScope.FACTION && (factionKey.IsEmpty() || !GetRegisteredFaction(factionKey))))
		{
			GC_AdminActionLogger.Log(requesterId, action, target, "rejected-invalid-target");
			return "rejected-invalid-target";
		}
		array<int> slotIds = {};
		foreach (GC_Slot slot : m_Roster.GetSlots())
		{
			if (scope == GC_ESlotLockScope.GROUP && slot.GetGroupRplId() != groupId)
				continue;
			if (scope == GC_ESlotLockScope.FACTION)
			{
				SCR_AIGroup group = ResolveSlotGroup(slot);
				if (!group || !group.GetFaction() || group.GetFaction().GetFactionKey() != factionKey)
					continue;
			}
			// Unlocking the lobby also cancels the opening lock behind a waiting event seat.
			if (!purge && !slot.CanAdminLock() && (locked || !slot.IsWaitingForEventPlayer()))
				continue;
			slotIds.Insert(slot.GetID());
		}
		string outcome = "applied";
		if (slotIds.IsEmpty())
			outcome = "rejected-no-slots";
		else
		{
			if (scope == GC_ESlotLockScope.ALL)
			{
				m_iNewSlotLockOverride = 0;
				if (locked)
					m_iNewSlotLockOverride = 1;
			}
			if (purge)
			{
				// A pending draw must not reclaim slots after this purge locks them.
				GetLotteryRuntime().CancelForSlots(slotIds);
				int failed;
				foreach (int slotId : slotIds)
				{
					GC_Slot targetSlot = GetSlot(slotId);
					if (!targetSlot || !ReleaseAdminSlotPlayer(targetSlot))
					{
						failed++;
						continue;
					}
					targetSlot.SetAdminLocked(true);
				}
				if (failed > 0)
					outcome = string.Format("failed-purge slots=%1 failed=%2", slotIds.Count(), failed);
			}
			else
			{
				bool changed = ApplySlotLocks(slotIds, locked);
				Rpc(RpcDo_ApplySlotLocks, slotIds, locked);
				if (changed && !locked && scope == GC_ESlotLockScope.ALL)
					AnnounceLobbyNotice("Slot selection", "Slots are unlocked.");
			}
		}
		GC_AdminActionLogger.Log(requesterId, action, target, string.Format("%1 slots=%2", outcome, slotIds.Count()));
		return outcome;
	}

	//------------------------------------------------------------------------------------------------
	protected bool ShouldNewSlotsStartLocked()
	{
		if (m_iNewSlotLockOverride >= 0)
			return m_iNewSlotLockOverride == 1;
		return m_bSlotsStartLocked;
	}

	//------------------------------------------------------------------------------------------------
	//! Apply the complete set before notifying UI. Claims and JIP slot data stay unchanged.
	protected bool ApplySlotLocks(array<int> slotIds, bool locked)
	{
		array<GC_Slot> changed = {};
		foreach (int slotId : slotIds)
		{
			GC_Slot slot = GetSlot(slotId);
			if (!slot || (!slot.CanAdminLock() && (locked || !slot.IsWaitingForEventPlayer())))
				continue;
			// Explicitly locking an already-locked seat upgrades the opening gate.
			if (slot.IsAdminLocked() != locked)
				changed.Insert(slot);
			slot.SetAdminLocked(locked, false);
		}
		NotifySlotBatch(changed);
		return !changed.IsEmpty();
	}

	//------------------------------------------------------------------------------------------------
	//! The batch has its own RPC. Refresh direct slot and manager subscribers together.
	protected void NotifySlotBatch(array<GC_Slot> changed)
	{
		m_bPublishingSlotBatch = true;
		foreach (GC_Slot changedSlot : changed)
			changedSlot.m_OnChanged.Invoke(changedSlot);
		m_bPublishingSlotBatch = false;
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_ApplySlotLocks(array<int> slotIds, bool locked)
	{
		if (!Replication.IsServer() && GetManager() == this)
			ApplySlotLocks(slotIds, locked);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_RemoveAdminSlot(int slotId)
	{
		if (Replication.IsServer())
			return;
		GC_Slot slot = GetSlot(slotId);
		if (!slot)
			return;
		RemoveRegisteredSlot(slot);
	}

	//------------------------------------------------------------------------------------------------
	//! Both peers remove an adopted group's card when its final slot is removed.
	protected void RemoveRegisteredSlot(GC_Slot slot)
	{
		UnsubscribeFromSlotEvents(slot);
		m_Roster.RemoveSlot(slot);
		m_Roster.CancelPendingGroupWithoutSlots(slot.GetGroupRplId());
		SCR_AIGroup group = slot.GetGroup();
		if (group && !group.IsPlayable() && m_Roster.GetSlotsForGroup(group).IsEmpty() && group.GetPlayerCount() == 0)
			UnregisterGroup(group);
		else
			NotifyGroupFactionUpdated(group);
	}

	//------------------------------------------------------------------------------------------------
	//! Call only on authority with a requester derived from the owning controller.
	bool AuthorizeAdminAction(int requesterId, string action, string target)
	{
		GC_AdminSession admin = GC_AdminSession.GetManager();
		if (GetManager() == this && !m_bShutdown && admin)
			return admin.AuthorizeAdminAction(requesterId, action, target);
		GC_AdminActionLogger.Log(requesterId, action, target, "rejected-not-logged-in");
		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! Expected identity prevents a stale menu from targeting a recycled player ID.
	bool TrySetAdminVoice(int requesterId, int targetId, UUID expectedIdentity, bool priorityControl, bool enabled)
	{
		string action = "voice-mute";
		if (priorityControl)
			action = "voice-priority";
		string target = string.Format("player=%1 identity=%2 enabled=%3", targetId, expectedIdentity, enabled);
		if (!AuthorizeAdminAction(requesterId, action, target))
			return false;

		if (priorityControl && !AllowsPriorityVoice())
		{
			GC_AdminActionLogger.Log(requesterId, action, target, "rejected-priority-outside-lobby");
			return false;
		}

		GC_VoiceChannelAssignment assignment = m_VoiceState.Get(targetId);
		if (!assignment || expectedIdentity.IsEmpty() || assignment.GetPlayerIdentity() != expectedIdentity || !GetGame().GetPlayerManager().IsPlayerConnected(targetId))
		{
			GC_AdminActionLogger.Log(requesterId, action, target, "rejected-stale-target");
			return false;
		}

		if (priorityControl)
			assignment.SetPrioritySpeaker(enabled, HasAutomaticVoicePriority(targetId));
		else
			assignment.SetAdminMuted(enabled);
		if (assignment.IsAdminMuted() || (priorityControl && !enabled && !IsAdminBroadcasting(targetId)))
			ReleaseLobbyVoiceTransmission(targetId);
		PublishVoiceAssignment(assignment);
		GC_AdminActionLogger.Log(requesterId, action, target, "applied", targetId, expectedIdentity);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	bool IsVoiceCommander(int playerId, string room = "")
	{
		Faction faction = GetPlayerFaction(playerId);
		if (!faction || (!room.IsEmpty() && room != "faction:" + faction.GetFactionKey()))
			return false;
		return GetFactionCommanderPlayerId(faction.GetFactionKey()) == playerId;
	}

	//------------------------------------------------------------------------------------------------
	protected string GetVoiceRoom(GC_VoiceChannelAssignment assignment, int slot)
	{
		if (slot == GC_LobbyRadio.CHAT)
			return assignment.GetRoomKey();
		if (slot == GC_LobbyRadio.ADMIN && SCR_Global.IsAdmin(assignment.GetPlayerId()))
			return GC_LobbyVoiceState.ADMIN_BROADCAST;
		if (slot == GC_LobbyRadio.FACTION)
		{
			Faction faction = GetPlayerFaction(assignment.GetPlayerId());
			if (faction)
				return "faction:" + faction.GetFactionKey();
		}
		return string.Empty;
	}

	//------------------------------------------------------------------------------------------------
	//! Lobby screens and in-match spectators share the same invisible voice body.
	//! The replicated phase distinguishes them, including the in-match JIP roster.
	protected bool IsPriorityVoicePhase(SCR_EGameModeState phase)
	{
		return phase == SCR_EGameModeState.PREGAME || phase == SCR_EGameModeState.SLOTTING || phase == SCR_EGameModeState.BRIEFING;
	}

	//------------------------------------------------------------------------------------------------
	bool AllowsPriorityVoice()
	{
		return GetManager() == this && IsPriorityVoicePhase(GetLobbyPhase());
	}

	//------------------------------------------------------------------------------------------------
	//! Clear both authority and proxy state immediately, keeping the independent G broadcast.
	protected void EndPriorityVoice()
	{
		for (int i = m_mPriorityVoiceExpiry.Count() - 1; i >= 0; i--)
		{
			int playerId = m_mPriorityVoiceExpiry.GetKey(i);
			if (!IsAdminBroadcasting(playerId))
				m_mPriorityVoiceExpiry.Remove(playerId);
		}
		if (m_mPriorityVoiceExpiry.IsEmpty())
			GetGame().GetCallqueue().Remove(ExpirePriorityVoice);

		GC_LobbyPlayerController local = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		if (local)
			local.ResetLobbyVoiceGain();
		if (m_VoiceState.ClearPrioritySpeakers())
			m_OnPriorityVoiceChanged.Invoke();
	}

	//------------------------------------------------------------------------------------------------
	protected bool HasAutomaticVoicePriority(int playerId)
	{
		SCR_EGameModeState phase = GetLobbyPhase();
		if ((phase == SCR_EGameModeState.PREGAME || phase == SCR_EGameModeState.SLOTTING) && SCR_Global.IsAdmin(playerId))
			return true;

		return IsVoiceCommander(playerId);
	}

	//------------------------------------------------------------------------------------------------
	//! T and Caps Lock share the speaker grant. G always requires admin login.
	protected bool HasVoicePriority(GC_VoiceChannelAssignment assignment, int slot)
	{
		if (slot == GC_LobbyRadio.ADMIN)
			return SCR_Global.IsAdmin(assignment.GetPlayerId());
		if (!AllowsPriorityVoice() || (slot != GC_LobbyRadio.FACTION && slot != GC_LobbyRadio.CHAT))
			return false;
		return assignment.HasManualPriority() || (!assignment.IsAutomaticPriorityDisabled() && HasAutomaticVoicePriority(assignment.GetPlayerId()));
	}

	//------------------------------------------------------------------------------------------------
	//! The same toggle controls manual grants and the admin/CO default.
	bool IsPrioritySpeaker(int playerId)
	{
		GC_VoiceChannelAssignment assignment = m_VoiceState.Get(playerId);
		return assignment && HasVoicePriority(assignment, GC_LobbyRadio.FACTION);
	}

	//------------------------------------------------------------------------------------------------
	bool CanTransmitLobbyVoice(int playerId, int slot = GC_LobbyRadio.CHAT)
	{
		GC_VoiceChannelAssignment assignment = m_VoiceState.Get(playerId);
		if (m_bShutdown || !assignment || assignment.IsAdminMuted())
			return false;
		if (slot == GC_LobbyRadio.FACTION && GetLobbyPhase() == SCR_EGameModeState.GAME)
			return false;
		if (slot == GC_LobbyRadio.ADMIN && !SCR_Global.IsAdmin(playerId))
			return false;
		return m_VoiceState.CanTransmit(playerId, slot);
	}

	//------------------------------------------------------------------------------------------------
	bool IsAdminBroadcasting(int playerId)
	{
		return m_VoiceState.GetPriorityRoom(playerId) == GC_LobbyVoiceState.ADMIN_BROADCAST;
	}

	//------------------------------------------------------------------------------------------------
	bool ShouldLowerLobbyVoice(int playerId, int listenerId, int slot)
	{
		GC_VoiceChannelAssignment assignment = m_VoiceState.Get(playerId);
		if (!AllowsPriorityVoice() || !assignment || !m_VoiceState.ShouldLowerVoice(playerId, listenerId, slot, m_Roster))
			return false;
		// The first audio packet may arrive before the speaker's priority RPC.
		return !HasVoicePriority(assignment, slot);
	}

	//------------------------------------------------------------------------------------------------
	bool IsPriorityTransmitting(int playerId)
	{
		string room = m_VoiceState.GetPriorityRoom(playerId);
		if (room.IsEmpty())
			return false;
		return room == GC_LobbyVoiceState.ADMIN_BROADCAST || (AllowsPriorityVoice() && m_VoiceState.CanTransmit(playerId, GC_LobbyRadio.FACTION));
	}

	//------------------------------------------------------------------------------------------------
	protected string GetAuthorizedPriorityRoom(int playerId)
	{
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
		if (!controller || !controller.HasAuthorizedLobbyCapture())
			return string.Empty;
		GC_VoiceChannelAssignment assignment = m_VoiceState.Get(playerId);
		if (!assignment || assignment.IsAdminMuted())
			return string.Empty;
		int slot = controller.GetServerLobbyVoiceSlot();
		if (m_VoiceState.CanTransmit(playerId, slot) && HasVoicePriority(assignment, slot))
			return GetVoiceRoom(assignment, slot);
		return string.Empty;
	}

	//------------------------------------------------------------------------------------------------
	//! Replicate only the active speaker's route. Renewals and listener decisions stay local.
	protected void PublishPriorityRoom(int playerId, string room)
	{
		if (m_VoiceState.GetPriorityRoom(playerId) == room)
			return;
		m_VoiceState.SetPriorityRoom(playerId, room);
		Rpc(RpcDo_PriorityRoom, playerId, room);
		m_OnPriorityVoiceChanged.Invoke();
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_PriorityRoom(int playerId, string room)
	{
		if (Replication.IsServer() || GetManager() != this || m_bShutdown)
			return;
		if (!room.IsEmpty() && room != GC_LobbyVoiceState.ADMIN_BROADCAST && !AllowsPriorityVoice())
			return;
		m_VoiceState.SetPriorityRoom(playerId, room);
		m_OnPriorityVoiceChanged.Invoke();
	}

	//------------------------------------------------------------------------------------------------
	//! Only the server's native VoN-used event acquires/renews a priority lease.
	void ObserveLobbyVoiceTransmission(int playerId)
	{
		if (m_bShutdown || !Replication.IsServer() || GetManager() != this)
			return;
		string room = GetAuthorizedPriorityRoom(playerId);
		if (room.IsEmpty())
			return;

		bool startExpiry = m_mPriorityVoiceExpiry.IsEmpty();
		m_mPriorityVoiceExpiry.Set(playerId, GetGame().GetWorld().GetWorldTime() + 750);
		PublishPriorityRoom(playerId, room);
		if (startExpiry)
		{
			GetGame().GetCallqueue().Remove(ExpirePriorityVoice);
			GetGame().GetCallqueue().CallLater(ExpirePriorityVoice, 250);
		}
	}

	//------------------------------------------------------------------------------------------------
	void ReleaseLobbyVoiceTransmission(int playerId)
	{
		if (!Replication.IsServer())
			return;
		m_mPriorityVoiceExpiry.Remove(playerId);
		PublishPriorityRoom(playerId, string.Empty);
	}

	//------------------------------------------------------------------------------------------------
	protected void ExpirePriorityVoice()
	{
		if (m_bShutdown || !Replication.IsServer())
			return;
		float now = GetGame().GetWorld().GetWorldTime();
		for (int i = m_mPriorityVoiceExpiry.Count() - 1; i >= 0; i--)
		{
			int playerId = m_mPriorityVoiceExpiry.GetKey(i);
			if (m_mPriorityVoiceExpiry.GetElement(i) <= now || GetAuthorizedPriorityRoom(playerId) != m_VoiceState.GetPriorityRoom(playerId))
				ReleaseLobbyVoiceTransmission(playerId);
		}
		if (!m_mPriorityVoiceExpiry.IsEmpty())
			GetGame().GetCallqueue().CallLater(ExpirePriorityVoice, 250);
	}

	//------------------------------------------------------------------------------------------------
	protected void PublishVoiceAssignment(GC_VoiceChannelAssignment assignment)
	{
		string identity = assignment.GetPlayerIdentity();
		string personalOwner = assignment.GetPersonalOwnerIdentity();
		Rpc(RpcDo_UpdateVoiceAssignment, assignment.GetPlayerId(), identity, assignment.GetChannelType(),
			assignment.GetFactionKey(), assignment.GetGroupRplId(), personalOwner, assignment.GetVoiceFlags());
		m_OnVoiceAssignmentChanged.Invoke(assignment.GetPlayerId());
	}

	array<int> GetVoiceChannelMembers(GC_VoiceChannelType channelType, Faction faction, SCR_AIGroup group, UUID personalOwnerIdentity, array<int> connectedPlayers)
	{
		array<int> members = {};

		foreach (int playerId : connectedPlayers)
		{
			if (!GetGame().GetPlayerManager().IsPlayerConnected(playerId))
				continue;

			GC_VoiceChannelAssignment assignment = GetPlayerVoiceAssignment(playerId);
			GC_VoiceChannelType assignedType = GC_VoiceChannelType.GLOBAL;
			if (assignment)
				assignedType = assignment.GetChannelType();

			if (assignedType != channelType)
				continue;

			if (channelType == GC_VoiceChannelType.GLOBAL)
				members.Insert(playerId);
			else if (channelType == GC_VoiceChannelType.FACTION && faction && assignment.GetFactionKey() == faction.GetFactionKey())
				members.Insert(playerId);
			else if (channelType == GC_VoiceChannelType.GROUP && group && assignment.GetGroupRplId() == Replication.FindItemId(group))
				members.Insert(playerId);
			else if (channelType == GC_VoiceChannelType.PERSONAL && assignment.GetPersonalOwnerIdentity() == personalOwnerIdentity)
				members.Insert(playerId);
		}

		return members;
	}

	GC_VoiceChannelAssignment GetPlayerVoiceAssignment(int playerId) { return m_VoiceState.Get(playerId); }

	//! Resolve transport from accepted assignments and live base-game affiliation.
	void RefreshPlayerRadio(int playerId)
	{
		if (!Replication.IsServer() || m_bShutdown)
			return;
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
		if (!controller)
			return;
		int chatFrequency = GC_LobbyRadio.GLOBAL_FREQUENCY;
		int factionFrequency = GC_LobbyRadio.INACTIVE_FREQUENCY;
		Faction faction = GetPlayerFaction(playerId);
		if (faction)
			factionFrequency = m_VoiceState.GetFrequency("faction:" + faction.GetFactionKey());
		GC_VoiceChannelAssignment assignment = GetPlayerVoiceAssignment(playerId);
		if (assignment && assignment.GetChannelType() != GC_VoiceChannelType.GLOBAL)
			chatFrequency = m_VoiceState.GetFrequency(assignment.GetRoomKey());
		controller.SetLobbyRadioChannels(chatFrequency, factionFrequency, IsPlayerVoiceDeafened(playerId));
	}
	UUID GetPlayerVoiceIdentity(int playerId) { return m_VoiceState.GetPlayerIdentity(playerId); }
	bool IsPlayerVoiceDeafened(int playerId) { return m_VoiceState.IsDeafened(playerId); }

	bool TrySetPlayerVoiceDeafened(int playerId, bool deafened)
	{
		if (!Replication.IsServer() || playerId <= 0)
			return false;

		GC_VoiceChannelAssignment assignment;
		if (!m_VoiceState.SetDeafened(playerId, deafened, assignment))
			return assignment != null;

		PrintFormat("GC | Voice deafen state changed: player=%1 deafened=%2", playerId, deafened);
		RefreshPlayerRadio(playerId);
		PublishVoiceAssignment(assignment);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Destination existence is independent of the moved player's faction or slot.
	//! Client-local interaction selection, never a permission or gameplay owner.
	protected int m_iAdminSelectedPlayer = -1;
	protected UUID m_AdminSelectedIdentity;
	ref ScriptInvoker m_OnAdminSelectionChanged = new ScriptInvoker();

	//------------------------------------------------------------------------------------------------
	void SelectAdminPlayer(int playerId)
	{
		PlayerController local = GetGame().GetPlayerController();
		if (GetManager() != this || !local || !SCR_Global.IsAdmin(local.GetPlayerId()))
			playerId = -1;
		if (playerId > 0 && !GetGame().GetPlayerManager().IsPlayerConnected(playerId))
			playerId = -1;
		m_iAdminSelectedPlayer = playerId;
		m_AdminSelectedIdentity = GetPlayerVoiceIdentity(playerId);
		m_OnAdminSelectionChanged.Invoke();
	}

	//------------------------------------------------------------------------------------------------
	int GetAdminSelectedPlayer()
	{
		PlayerController local = GetGame().GetPlayerController();
		if (GetManager() != this || !local || !SCR_Global.IsAdmin(local.GetPlayerId())
			|| GC_LobbyPhase.IsAtOrAfter(GetLobbyPhase(), SCR_EGameModeState.GAME)
			|| m_AdminSelectedIdentity.IsEmpty() || GetPlayerVoiceIdentity(m_iAdminSelectedPlayer) != m_AdminSelectedIdentity
			|| !GetGame().GetPlayerManager().IsPlayerConnected(m_iAdminSelectedPlayer))
		{
			m_iAdminSelectedPlayer = -1;
			m_AdminSelectedIdentity = string.Empty;
		}
		return m_iAdminSelectedPlayer;
	}

	//------------------------------------------------------------------------------------------------
	//! Validates the room address. Each caller authorizes its own requester and audience.
	bool IsAdminVoiceDestinationValid(GC_VoiceChannelType channelType, string factionKey, RplId groupRplId, UUID personalOwnerIdentity)
	{
		switch (channelType)
		{
			case GC_VoiceChannelType.GLOBAL:
				return factionKey.IsEmpty() && groupRplId == RplId.Invalid() && personalOwnerIdentity.IsEmpty();
			case GC_VoiceChannelType.FACTION:
				return GetRegisteredFaction(factionKey) && groupRplId == RplId.Invalid() && personalOwnerIdentity.IsEmpty();
			case GC_VoiceChannelType.GROUP:
			{
				SCR_AIGroup group = GetRegisteredGroupByRplId(groupRplId);
				return group && group.GetFaction() && group.GetFaction().GetFactionKey() == factionKey && personalOwnerIdentity.IsEmpty();
			}
			case GC_VoiceChannelType.PERSONAL:
				return factionKey.IsEmpty() && groupRplId == RplId.Invalid() && m_VoiceState.HasPersonalChannel(personalOwnerIdentity) && GetConnectedPlayerIdByIdentity(personalOwnerIdentity) > 0;
		}
		return false;
	}

	//------------------------------------------------------------------------------------------------
	string ExecuteAdminVoiceChannel(int requesterId, int targetId, UUID expectedIdentity,
		GC_VoiceChannelType channelType, string factionKey, RplId groupRplId, UUID personalOwnerIdentity)
	{
		string context = string.Format("player=%1 identity=%2 type=%3 faction=%4 group=%5 personalOwner=%6",
			targetId, expectedIdentity, channelType, factionKey, groupRplId, personalOwnerIdentity);
		if (!AuthorizeAdminAction(requesterId, "voice-channel", context))
			return "rejected-not-logged-in";
		string outcome;
		GC_VoiceChannelAssignment assignment = GetPlayerVoiceAssignment(targetId);
		SCR_EGameModeState phase = GetLobbyPhase();
		if (!CanUseLobbyVoiceChannels(requesterId))
			outcome = "rejected-lobby-voice-inactive";
		else if (requesterId != targetId && phase != SCR_EGameModeState.PREGAME
			&& phase != SCR_EGameModeState.SLOTTING && phase != SCR_EGameModeState.BRIEFING)
			outcome = "rejected-lobby-voice-inactive";
		else if (!assignment || expectedIdentity.IsEmpty() || assignment.GetPlayerIdentity() != expectedIdentity || !GetGame().GetPlayerManager().IsPlayerConnected(targetId))
			outcome = "rejected-stale-target";
		else if (!IsAdminVoiceDestinationValid(channelType, factionKey, groupRplId, personalOwnerIdentity))
			outcome = "rejected-voice-destination";
		else
		{
			context += string.Format(" previousType=%1 previousFaction=%2 previousGroup=%3 previousOwner=%4",
				assignment.GetChannelType(), assignment.GetFactionKey(), assignment.GetGroupRplId(), assignment.GetPersonalOwnerIdentity());
			outcome = "failed-voice-channel";
			if (SetPlayerVoiceChannel(targetId, channelType, factionKey, groupRplId, personalOwnerIdentity, true, true))
				outcome = "applied";
		}
		GC_AdminActionLogger.Log(requesterId, "voice-channel", context, outcome, targetId, expectedIdentity);
		return outcome;
	}

	protected bool IsFactionSquadLeader(int playerId, Faction faction)
	{
		SCR_AIGroup group = GetPlayerGroup(playerId);
		if (!group || group.GetFaction() != faction)
			return false;
		int leaderId = group.GetLeaderID();
		if (leaderId > 0)
			return leaderId == playerId;

		// A slotted squad can still be waiting for a native player leader.
		GC_Slot slot = GetSlotByPlayerId(playerId);
		return slot && slot.GetGroup() == group && slot.GetGroupSlotIndex() == 0 && !slot.IsKIA()
			&& slot.GetState() != GC_SlotState.DISCONNECTED;
	}

	//------------------------------------------------------------------------------------------------
	bool CanPullPlayerVoice(int requesterId, int targetId, UUID expectedIdentity)
	{
		if (GetManager() != this || m_bShutdown || requesterId <= 0 || targetId <= 0 || requesterId == targetId
			|| expectedIdentity.IsEmpty() || !GetGame().GetPlayerManager().IsPlayerConnected(targetId))
			return false;

		GC_VoiceChannelAssignment destination = GetPlayerVoiceAssignment(requesterId);
		GC_VoiceChannelAssignment target = GetPlayerVoiceAssignment(targetId);
		if (!destination || !target || target.GetPlayerIdentity() != expectedIdentity || target.GetRoomKey() == destination.GetRoomKey())
			return false;

		Faction faction = GetPlayerFaction(requesterId);
		if (!faction || GetPlayerFaction(targetId) != faction)
			return false;

		GC_VoiceChannelType channelType = destination.GetChannelType();
		if (channelType == GC_VoiceChannelType.GLOBAL)
			return IsVoiceCommander(requesterId) && (GetLobbyPhase() == SCR_EGameModeState.PREGAME || GetLobbyPhase() == SCR_EGameModeState.SLOTTING);

		if (channelType != GC_VoiceChannelType.PERSONAL && destination.GetFactionKey() != faction.GetFactionKey())
			return false;

		return CanPullFactionVoice(requesterId, faction.GetFactionKey(), channelType, destination.GetGroupRplId(),
			destination.GetPersonalOwnerIdentity(), false);
	}

	//------------------------------------------------------------------------------------------------
	//! Resolve the destination at execution time. The client only identifies the clicked player.
	bool PullPlayerVoice(int requesterId, int targetId, UUID expectedIdentity)
	{
		if (!Replication.IsServer() || !CanPullPlayerVoice(requesterId, targetId, expectedIdentity))
			return false;

		GC_VoiceChannelAssignment room = GetPlayerVoiceAssignment(requesterId);
		return SetPlayerVoiceChannel(targetId, room.GetChannelType(), room.GetFactionKey(), room.GetGroupRplId(),
			room.GetPersonalOwnerIdentity(), true);
	}

	//------------------------------------------------------------------------------------------------
	bool CanPullFactionVoice(int requesterId, FactionKey factionKey, GC_VoiceChannelType channelType,
		RplId groupId, UUID personalOwner, bool leadersOnly)
	{
		if (GetManager() != this || m_bShutdown || requesterId <= 0 || factionKey.IsEmpty()
			|| GetFactionCommanderPlayerId(factionKey) != requesterId)
			return false;
		SCR_EGameModeState phase = GetLobbyPhase();
		if (phase != SCR_EGameModeState.PREGAME && phase != SCR_EGameModeState.SLOTTING && phase != SCR_EGameModeState.BRIEFING)
			return false;

		if (channelType == GC_VoiceChannelType.FACTION || channelType == GC_VoiceChannelType.GROUP)
			return IsAdminVoiceDestinationValid(channelType, factionKey, groupId, personalOwner);
		if (channelType != GC_VoiceChannelType.PERSONAL || groupId != RplId.Invalid() || !CanAccessPersonalVoiceChannel(requesterId, personalOwner))
			return false;

		int ownerId = GetConnectedPlayerIdByIdentity(personalOwner);
		Faction faction = GetPlayerFaction(requesterId);
		if (SCR_Global.IsAdmin(ownerId) || GetPlayerFaction(ownerId) != faction)
			return false;
		GC_VoiceChannelAssignment roomOwner = GetPlayerVoiceAssignment(ownerId);
		if (roomOwner && roomOwner.GetChannelType() == channelType && roomOwner.GetPersonalOwnerIdentity() == personalOwner)
			return true;
		// A closed personal room opens only if its owner is part of this move.
		return requesterId == ownerId && (!leadersOnly || IsFactionSquadLeader(ownerId, faction));
	}

	//------------------------------------------------------------------------------------------------
	bool PullFactionVoice(int requesterId, FactionKey factionKey, GC_VoiceChannelType channelType,
		RplId groupId, UUID personalOwner, bool leadersOnly)
	{
		if (!Replication.IsServer() || !CanPullFactionVoice(requesterId, factionKey, channelType, groupId, personalOwner, leadersOnly))
			return false;

		Faction faction = GetPlayerFaction(requesterId);
		string destinationFaction = factionKey;
		if (channelType == GC_VoiceChannelType.PERSONAL)
			destinationFaction = string.Empty;
		array<int> players = {};
		GetGame().GetPlayerManager().GetPlayers(players);
		foreach (int playerId : players)
		{
			if (GetPlayerFaction(playerId) != faction || (leadersOnly && !IsFactionSquadLeader(playerId, faction)))
				continue;
			GC_VoiceChannelAssignment current = GetPlayerVoiceAssignment(playerId);
			if (current && current.GetChannelType() == channelType && current.GetFactionKey() == destinationFaction
				&& current.GetGroupRplId() == groupId && current.GetPersonalOwnerIdentity() == personalOwner)
				continue;
			SetPlayerVoiceChannel(playerId, channelType, destinationFaction, groupId, personalOwner, true);
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! A stored room can outlive spectator possession. During play only the
	//! spectator body receives lobby chat, including for logged-in admins.
	bool CanUseLobbyVoiceChannels(int playerId)
	{
		if (GetLobbyPhase() != SCR_EGameModeState.GAME)
			return true;

		IEntity body = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
		return body && body.FindComponent(GC_LobbySpectatorBodyComponent);
	}

	//------------------------------------------------------------------------------------------------
	bool TrySetPlayerVoiceChannel(int playerId, GC_VoiceChannelType channelType, string factionKey = "", RplId groupRplId = RplId.Invalid(), UUID personalOwnerIdentity = "")
	{
		if (!Replication.IsServer() || playerId <= 0 || !CanUseLobbyVoiceChannels(playerId))
			return false;

		switch (channelType)
		{
			case GC_VoiceChannelType.GLOBAL:
				if (GetLobbyPhase() == SCR_EGameModeState.BRIEFING && GetPlayerFaction(playerId))
					return false;
				return SetPlayerVoiceChannel(playerId, channelType, "", RplId.Invalid(), "", true);
			case GC_VoiceChannelType.FACTION:
			{
				Faction requestedFaction = GetRegisteredFaction(factionKey);
				if (!requestedFaction || GetPlayerFaction(playerId) != requestedFaction)
					return false;
				return SetPlayerVoiceChannel(playerId, channelType, factionKey, RplId.Invalid(), "", true);
			}
			case GC_VoiceChannelType.GROUP:
				return TryJoinGroupFromVoiceHeader(playerId, groupRplId);
			case GC_VoiceChannelType.PERSONAL:
				if (!CanAccessPersonalVoiceChannel(playerId, personalOwnerIdentity))
					return false;
				return SetPlayerVoiceChannel(playerId, channelType, "", RplId.Invalid(), personalOwnerIdentity, true);
		}

		return false;
	}

	//! Applies the configured briefing policy using authoritative base-game
	//! faction/group membership. HQ is the safe fallback if a group is not yet
	//! replicated, so a faction-assigned player never remains in Global.
	protected bool AssignPlayerToBriefingVoiceChannel(int playerId)
	{
		if (!Replication.IsServer() || playerId <= 0)
			return false;

		Faction faction = GetPlayerFaction(playerId);
		if (!faction)
			return false;

		if (m_eBriefingDefaultVoiceChannel == GC_EBriefingVoiceChannel.GROUP)
		{
			SCR_AIGroup group = GetPlayerGroup(playerId);
			if (group && group.GetFaction() == faction)
			{
				RplId groupRplId = Replication.FindItemId(group);
				if (groupRplId != RplId.Invalid())
					return SetPlayerVoiceChannel(playerId, GC_VoiceChannelType.GROUP, faction.GetFactionKey(), groupRplId);
			}

			PrintFormat("GC | Voice briefing group unavailable; using faction HQ: player=%1 faction=%2", playerId, faction.GetFactionKey(), level: LogLevel.WARNING);
		}

		return SetPlayerVoiceChannel(playerId, GC_VoiceChannelType.FACTION, faction.GetFactionKey());
	}

	//! Reconciles only implicit/explicit Global assignments. Same-faction
	//! personal channels remain valid and deliberate player selections.
	protected void ReconcileBriefingVoiceAssignments()
	{
		array<int> connectedPlayers = {};
		GetGame().GetPlayerManager().GetPlayers(connectedPlayers);
		foreach (int playerId : connectedPlayers)
		{
			// A held press can lose admin priority without changing rooms.
			if (!m_VoiceState.GetPriorityRoom(playerId).IsEmpty() && !IsAdminBroadcasting(playerId) && !IsPrioritySpeaker(playerId))
				ReleaseLobbyVoiceTransmission(playerId);

			GC_VoiceChannelAssignment assignment = GetPlayerVoiceAssignment(playerId);
			if (assignment && assignment.GetChannelType() != GC_VoiceChannelType.GLOBAL)
				continue;

			AssignPlayerToBriefingVoiceChannel(playerId);
		}
	}

	protected bool SetPlayerVoiceChannel(int playerId, GC_VoiceChannelType channelType, string factionKey = "", RplId groupRplId = RplId.Invalid(), UUID personalOwnerIdentity = "", bool explicitChange = false, bool adminAssigned = false)
	{
		if (!Replication.IsServer() || playerId <= 0)
			return false;

		GC_VoiceChannelAssignment previousAssignment = m_VoiceState.Get(playerId);
		if (previousAssignment && previousAssignment.IsAdminAssigned() && !explicitChange
			&& IsAdminVoiceDestinationValid(previousAssignment.GetChannelType(), previousAssignment.GetFactionKey(), previousAssignment.GetGroupRplId(), previousAssignment.GetPersonalOwnerIdentity()))
			return true;
		if (previousAssignment)
			previousAssignment.SetAdminAssigned(adminAssigned);
		bool speakingInChat = previousAssignment && m_VoiceState.GetPriorityRoom(playerId) == previousAssignment.GetRoomKey();
		UUID playerIdentity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId);
		bool wasOpenPersonalOwner = previousAssignment && previousAssignment.GetChannelType() == GC_VoiceChannelType.PERSONAL && previousAssignment.GetPersonalOwnerIdentity() == playerIdentity;

		GC_VoiceChannelAssignment assignment;
		if (!m_VoiceState.SetChannel(playerId, channelType, factionKey, groupRplId, personalOwnerIdentity, assignment))
			return assignment != null;

		// The next native voice packet can renew priority in the new room.
		if (speakingInChat && m_VoiceState.GetPriorityRoom(playerId) != assignment.GetRoomKey())
			ReleaseLobbyVoiceTransmission(playerId);
		assignment.SetAdminAssigned(adminAssigned);
		PrintFormat("GC | Voice assignment changed: player=%1 type=%2 faction=%3 group=%4 personalOwner=%5", playerId, channelType, factionKey, groupRplId, personalOwnerIdentity);
		RefreshPlayerRadio(playerId);
		PublishVoiceAssignment(assignment);

		if (wasOpenPersonalOwner && (channelType != GC_VoiceChannelType.PERSONAL || personalOwnerIdentity != playerIdentity))
			ClosePersonalVoiceChannel(playerIdentity);
		return true;
	}

	//! Admin-owned rooms permit voluntary entry only by logged-in admins.
	//! Other personal rooms require the owner to be inside and both players to
	//! share a faction scope (or both be unassigned spectators).
	bool CanAccessPersonalVoiceChannel(int playerId, UUID ownerIdentity)
	{
		if (playerId <= 0 || ownerIdentity.IsEmpty() || !m_VoiceState.HasPersonalChannel(ownerIdentity))
			return false;

		int ownerPlayerId = GetConnectedPlayerIdByIdentity(ownerIdentity);
		if (!GetGame().GetPlayerManager().IsPlayerConnected(playerId) || ownerPlayerId <= 0)
			return false;
		if (m_VoiceState.GetPlayerIdentity(playerId) == ownerIdentity)
			return true;

		// Admin-owned rooms require an authenticated admin for voluntary entry.
		// Server-authorized moves use ExecuteAdminVoiceChannel instead.
		if (SCR_Global.IsAdmin(ownerPlayerId))
			return SCR_Global.IsAdmin(playerId);

		GC_VoiceChannelAssignment ownerAssignment = m_VoiceState.Get(ownerPlayerId);
		if (!ownerAssignment || ownerAssignment.GetChannelType() != GC_VoiceChannelType.PERSONAL || ownerAssignment.GetPersonalOwnerIdentity() != ownerIdentity)
			return false;

		Faction playerFaction = GetPlayerFaction(playerId);
		Faction ownerFaction = GetPersonalVoiceChannelFaction(ownerIdentity);
		if (!playerFaction || !ownerFaction)
			return !playerFaction && !ownerFaction;

		return playerFaction == ownerFaction;
	}

	//! A personal channel follows its owner's authoritative faction. Connected
	//! base-group membership wins; a UUID-reserved lobby slot preserves the same
	//! faction while the player is reconnecting.
	Faction GetPersonalVoiceChannelFaction(UUID ownerIdentity)
	{
		int ownerPlayerId = GetConnectedPlayerIdByIdentity(ownerIdentity);
		if (ownerPlayerId > 0)
		{
			Faction playerFaction = GetPlayerFaction(ownerPlayerId);
			if (playerFaction)
				return playerFaction;
		}

		GC_Slot ownerSlot = GetSlotByUUID(ownerIdentity);
		if (ownerSlot && ownerSlot.GetGroup())
			return ownerSlot.GetGroup().GetFaction();

		return null;
	}

	int GetConnectedPlayerIdByIdentity(UUID identity)
	{
		if (identity.IsEmpty())
			return -1;

		int playerId = m_VoiceState.GetPlayerIdByIdentity(identity);
		if (playerId > 0 && GetGame().GetPlayerManager().IsPlayerConnected(playerId))
			return playerId;

		return -1;
	}

	protected void RegisterPlayerPersonalVoiceChannel(int playerId, UUID identity)
	{
		if (!Replication.IsServer() || playerId <= 0 || identity.IsEmpty())
			return;

		bool changed;
		GC_VoiceChannelAssignment identityAssignment;
		if (m_VoiceState.SetPlayerIdentity(playerId, identity, identityAssignment))
		{
			PublishVoiceAssignment(identityAssignment);
			changed = true;
		}

		if (m_VoiceState.RegisterPersonalChannel(identity))
		{
			PrintFormat("GC | Voice personal channel registered: player=%1 identity=%2", playerId, identity);
			Rpc(RpcDo_RegisterPersonalVoiceChannel, identity);
			changed = true;
		}

		if (changed)
			m_OnVoiceTopologyChanged.Invoke(playerId);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_RegisterPersonalVoiceChannel(string ownerIdentity)
	{
		if (Replication.IsServer() || !m_VoiceState.RegisterPersonalChannel(ownerIdentity))
			return;

		m_OnVoiceTopologyChanged.Invoke(GetConnectedPlayerIdByIdentity(ownerIdentity));
	}

	protected void ClosePersonalVoiceChannel(UUID ownerIdentity, bool ownerDisconnected = false)
	{
		array<int> members = m_VoiceState.GetPersonalChannelMembers(ownerIdentity);
		foreach (int memberPlayerId : members)
		{
			if (m_VoiceState.GetPlayerIdentity(memberPlayerId) != ownerIdentity)
				SetPlayerVoiceChannel(memberPlayerId, GC_VoiceChannelType.GLOBAL, "", RplId.Invalid(), "", ownerDisconnected);
		}
	}

	protected void RemovePlayerVoiceAssignment(int playerId)
	{
		if (!Replication.IsServer())
			return;

		ReleaseLobbyVoiceTransmission(playerId);
		ClosePersonalVoiceChannel(m_VoiceState.GetPlayerIdentity(playerId), true);
		// A registered player can leave before their first voice assignment.
		m_VoiceState.Remove(playerId);
		Rpc(RpcDo_RemoveVoiceAssignment, playerId);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_UpdateVoiceAssignment(int playerId, string identity, GC_VoiceChannelType channel,
		string factionKey, RplId groupId, string personalOwner, int flags)
	{
		if (Replication.IsServer() || GetManager() != this || m_bShutdown)
			return;

		m_VoiceState.ApplyAssignment(playerId, identity, channel, factionKey, groupId, personalOwner, flags);
		m_OnVoiceAssignmentChanged.Invoke(playerId);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_RemoveVoiceAssignment(int playerId)
	{
		if (Replication.IsServer() || GetManager() != this || m_bShutdown)
			return;

		m_VoiceState.Remove(playerId);
		NotifyRosterPlayerRemoved(playerId);
	}

    //! Returns one briefing by its authored index, including zero.
	GC_Briefing GetBriefing(int briefingOrder)
	{
		return GetBriefingCatalog().GetBriefing(briefingOrder);
	}

	GC_LobbyParameterCatalog GetScenarioParameterCatalog()
	{
		EnsureParameterCatalog();
		return m_ParameterCatalog;
	}

	array<ref GC_LobbyParameterDefinition> GetScenarioParameterDefinitions()
	{
		if (!GetScenarioParameterCatalog())
			return {};

		return m_ParameterCatalog.GetDefinitions();
	}

	array<ref GC_LobbyParameterValue> GetScenarioParameterValues()
	{
		if (!GetScenarioParameterCatalog())
			return {};

		return m_ParameterCatalog.GetValues();
	}

	int GetScenarioParameterRevision()
	{
		if (!GetScenarioParameterCatalog())
			return 0;

		return m_ParameterCatalog.GetRevision();
	}

	bool HasScenarioParameters()
	{
		return GetScenarioParameterCatalog() && m_ParameterCatalog.HasDefinitions();
	}

	bool IsScenarioParameterCatalogValid()
	{
		return GetScenarioParameterCatalog() && m_ParameterCatalog.IsValid();
	}

	//------------------------------------------------------------------------------------------------
	int GC_GetParameterLockRemaining()
	{
		if (GetLobbyPhase() == SCR_EGameModeState.PREGAME || GetLobbyPhase() == SCR_EGameModeState.SLOTTING)
			return -1;
		if (GetLobbyPhase() != SCR_EGameModeState.BRIEFING)
			return 0;
		int elapsed = GetPhaseElapsedSeconds();
		if (elapsed < 0)
			return -2;
		return Math.Max(0, Math.Clamp(m_iParameterLockSeconds, 30, 3600) - elapsed);
	}

	//------------------------------------------------------------------------------------------------
	bool GC_AreParametersLocked()
	{
		int remaining = GC_GetParameterLockRemaining();
		return remaining == 0 || remaining == -2;
	}

	//! Shared by the pre-match UI and the authoritative commit path.
	bool CanManageMissionParameters(int playerId)
	{
		if (GetManager() != this || m_bShutdown || playerId <= 0)
			return false;
		SCR_EGameModeState phase = GetLobbyPhase();
		if (phase != SCR_EGameModeState.PREGAME && phase != SCR_EGameModeState.SLOTTING && phase != SCR_EGameModeState.BRIEFING)
			return false;

		PlayerController controller = GetGame().GetPlayerController();
		if (Replication.IsServer())
			controller = GetGame().GetPlayerManager().GetPlayerController(playerId);
		return controller && controller.GetPlayerId() == playerId && GC_AdminSession.HasAccess(controller);
	}

	//------------------------------------------------------------------------------------------------
	//! Authentication and current command ownership are checked on every execution.
	bool CanModifyScenarioParameter(int playerId, int definitionIndex)
	{
		if (GetManager() != this || m_bShutdown || playerId <= 0 || !IsScenarioParameterCatalogValid()
			|| !GetGame().GetPlayerManager().IsPlayerConnected(playerId) || GetLobbyPhase() == SCR_EGameModeState.POSTGAME)
			return false;

		GC_LobbyParameterDefinition definition = m_ParameterCatalog.FindDefinition(definitionIndex);
		if (!definition)
			return false;

		if (definition.IsAdminOnly())
			return CanManageMissionParameters(playerId);

		if (SCR_Global.IsAdmin(playerId))
			return true;

		return !GC_AreParametersLocked() && GetFactionCommanderPlayerId(definition.GetOwnerFactionKey()) == playerId;
	}

	//! Merges only submitted changes into the authoritative batch atomically on the server. The player id
	//! is derived by GC_LobbyPlayerController from the owning RPC endpoint.
	bool TryApplyScenarioParameters(int playerId, int baseRevision, array<ref GC_LobbyParameterValue> values)
	{
		if (m_bShutdown || GetManager() != this || !Replication.IsServer())
		{
			GC_AdminActionLogger.Log(playerId, "apply-parameters", "scenario-parameters", "rejected-inactive-or-not-authority");
			return false;
		}

		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (playerId <= 0 || !playerManager || !playerManager.IsPlayerConnected(playerId))
		{
			GC_AdminActionLogger.Log(playerId, "apply-parameters", "scenario-parameters", "rejected-not-logged-in");
			return false;
		}

		if (GetLobbyPhase() == SCR_EGameModeState.POSTGAME)
		{
			GC_AdminActionLogger.Log(playerId, "apply-parameters", "scenario-parameters", "rejected-mission-ended");
			return false;
		}

		if (!IsScenarioParameterCatalogValid() || baseRevision != GetScenarioParameterRevision())
		{
			GC_AdminActionLogger.Log(playerId, "apply-parameters", "scenario-parameters", "rejected-stale-catalog");
			return false;
		}

		array<ref GC_LobbyParameterValue> merged = {};
		foreach (GC_LobbyParameterValue current : m_ParameterCatalog.GetValues())
			merged.Insert(current);

		if (!values || values.IsEmpty() || values.Count() > merged.Count())
		{
			GC_AdminActionLogger.Log(playerId, "apply-parameters", "scenario-parameters", "rejected-invalid-batch");
			return false;
		}

		bool adminScope;
		array<int> changed = {};
		foreach (GC_LobbyParameterValue value : values)
		{
			if (!value || changed.Contains(value.GetDefinitionIndex()) || !CanModifyScenarioParameter(playerId, value.GetDefinitionIndex()))
			{
				GC_AdminActionLogger.Log(playerId, "apply-parameters", "scenario-parameters", "rejected-access-or-index");
				return false;
			}

			int index = value.GetDefinitionIndex();
			bool adminOnly = m_ParameterCatalog.FindDefinition(index).IsAdminOnly();
			if (!changed.IsEmpty() && adminScope != adminOnly)
			{
				GC_AdminActionLogger.Log(playerId, "apply-parameters", "scenario-parameters", "rejected-mixed-scope");
				return false;
			}
			adminScope = adminOnly;
			if (GC_LobbyParameterCatalog.AreValuesEqual(merged[index], value))
			{
				GC_AdminActionLogger.Log(playerId, "apply-parameters", "scenario-parameters", "rejected-no-change");
				return false;
			}
			changed.Insert(index);
			merged[index] = value;
		}

		if (!m_ParameterCatalog.ApplyValues(merged))
		{
			GC_AdminActionLogger.Log(playerId, "apply-parameters", "scenario-parameters", "rejected-apply-failed");
			return false;
		}

		int revision = m_ParameterCatalog.GetRevision();
		m_OnScenarioParametersChanged.Invoke(revision);
		PlayerManager players = GetGame().GetPlayerManager();
		array<int> recipients = {};
		players.GetPlayers(recipients);
		foreach (int recipient : recipients)
		{
			GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(players.GetPlayerController(recipient));
			if (controller)
				controller.SendParameterView();
		}
		GC_AdminActionLogger.Log(playerId, "apply-parameters", string.Format("revision=%1 changes=%2 adminOnly=%3", revision, changed.Count(), adminScope), "succeeded");
		return true;
	}

	//------------------------------------------------------------------------------------------------
	void ReceiveParameterView(int revision, array<ref GC_LobbyParameterValue> values)
	{
		if (!Replication.IsServer() && GetManager() == this && !m_bShutdown && EnsureParameterCatalog()
			&& m_ParameterCatalog.ApplySnapshot(revision, values))
			m_OnScenarioParametersChanged.Invoke(revision);
	}

	array<ref GC_Briefing> GetBriefings()
    {
        return GetBriefingCatalog().GetBriefings();
    }

    array<ref GC_Briefing> GetBriefingsForPlayer(int playerId)
    {
        return GetBriefingCatalog().GetBriefingsFor(GetPlayerFaction(playerId), GetLobbyPhase());
    }

    bool UpsertBriefing(GC_Briefing update)
    {
        if (!Replication.IsServer() || !ValidateBriefing(update))
            return false;

        GC_Briefing briefing;
        if (!GetBriefingCatalog().UpsertBriefing(update, briefing))
            return false;

        m_OnBriefingsChanged.Invoke(GetBriefingCatalog().GetBriefingRevision());
        Rpc(RpcDo_UpsertBriefing, briefing);
        return true;
    }

    bool SetBriefing(int order, string title, string content, array<string> factionKeys = null, SCR_EGameModeState showAtGameModeState = SCR_EGameModeState.GAME,
        bool invertGameModeState = false, bool visible = true, GC_EBriefingAudience audience = GC_EBriefingAudience.DEFAULT,
        ResourceName icon = "", string iconName = "")
    {
        GC_Briefing update = new GC_Briefing();
        update.Set(order, title, content, factionKeys, showAtGameModeState, invertGameModeState, visible, audience, icon, iconName);
        return UpsertBriefing(update);
    }

    bool SetBriefingVisible(int briefingOrder, bool visible)
    {
        if (!Replication.IsServer())
            return false;

        GC_Briefing briefing = GetBriefing(briefingOrder);
        if (!briefing || briefing.IsVisible() == visible)
            return briefing != null;

        return SetBriefing(briefing.GetOrder(), briefing.GetTitle(), briefing.GetContent(),
            briefing.GetFactionKeys(), briefing.GetShowAtGameModeState(),
            briefing.IsGameModeStateInverted(), visible, briefing.GetAudience(), briefing.GetIcon(), briefing.GetIconName());
    }

    bool RemoveBriefing(int briefingOrder)
    {
        if (!Replication.IsServer() || briefingOrder < 0)
            return false;

        int revision;
        if (!GetBriefingCatalog().RemoveBriefing(briefingOrder, revision))
            return false;

        m_OnBriefingsChanged.Invoke(revision);
        Rpc(RpcDo_RemoveBriefing, briefingOrder, revision);
        return true;
    }

    protected bool ValidateBriefing(GC_Briefing briefing)
    {
        if (!briefing || briefing.GetOrder() < 0 || briefing.GetOrder() > GC_LobbyBriefingCatalog.MAX_BRIEFINGS)
            return false;

        if (briefing.GetTitle().Length() > GC_LobbyBriefingCatalog.MAX_BRIEFING_TITLE_LENGTH
            || briefing.GetContent().Length() > GC_LobbyBriefingCatalog.MAX_BRIEFING_CONTENT_LENGTH
            || !GC_LobbyPhase.IsValid(briefing.GetShowAtGameModeState()))
            return false;

        return GC_Briefing.IsValidAudience(briefing.GetAudience())
            && ValidateFactionKeys(briefing.GetFactionKeys(), GC_Briefing.MAX_FACTION_KEYS);
    }

    protected bool ValidateFactionKeys(array<string> factionKeys, int maximumCount)
    {
        if (!factionKeys || factionKeys.Count() > maximumCount)
            return false;

        if (factionKeys.IsEmpty())
            return true;

        FactionManager factionManager = GetGame().GetFactionManager();
        if (!factionManager)
            return false;

        array<string> validatedFactionKeys = {};
        foreach (string factionKey : factionKeys)
        {
            if (factionKey.IsEmpty() || validatedFactionKeys.Contains(factionKey)
                || !factionManager.GetFactionByKey(factionKey))
                return false;

            validatedFactionKeys.Insert(factionKey);
        }

        return true;
    }

    [RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
    protected void RpcDo_UpsertBriefing(GC_Briefing update)
    {
        if (Replication.IsServer() || !GetBriefingCatalog().ApplyBriefing(update))
            return;

        m_OnBriefingsChanged.Invoke(GetBriefingCatalog().GetBriefingRevision());
    }

    [RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
    protected void RpcDo_RemoveBriefing(int briefingOrder, int revision)
    {
        if (Replication.IsServer() || !GetBriefingCatalog().ApplyBriefingRemoval(briefingOrder, revision))
            return;

        m_OnBriefingsChanged.Invoke(GetBriefingCatalog().GetBriefingRevision());
    }

    bool RegisterBriefingMarker(GC_BriefingMarkerComponent component)
    {
        if (!Replication.IsServer() || !component)
            return false;

        GC_BriefingMarker marker = component.CreateMarkerSnapshot();
        if (UpsertBriefingMarker(marker))
            return true;

        string markerName;
        if (marker)
            markerName = marker.GetName();

        PrintFormat("GC | Briefing marker component registration rejected: marker=%1", markerName, level: LogLevel.WARNING);
        return false;
    }

    GC_BriefingMarker GetBriefingMarker(string markerName)
    {
        return GetBriefingCatalog().GetMarker(markerName);
    }

    array<ref GC_BriefingMarker> GetBriefingMarkers()
    {
        return GetBriefingCatalog().GetMarkers();
    }

	int GetBriefingMarkerRevision()
	{
		return GetBriefingCatalog().GetMarkerRevision();
	}

    array<ref GC_BriefingMarker> GetBriefingMarkersForPlayer(int playerId)
    {
        return GetBriefingCatalog().GetMarkersFor(GetPlayerFaction(playerId), GetLobbyPhase());
    }

    bool UpsertBriefingMarker(GC_BriefingMarker update)
    {
        if (!Replication.IsServer() || !ValidateBriefingMarker(update))
            return false;

        GC_BriefingMarker marker;
        if (!GetBriefingCatalog().UpsertMarker(update, marker))
            return false;

        m_OnBriefingMarkersChanged.Invoke(GetBriefingCatalog().GetMarkerRevision());
        Rpc(RpcDo_UpsertBriefingMarker, marker);
        return true;
    }

    bool SetBriefingMarker(string markerName, ResourceName image, ResourceName highlightImage, string quadName, vector worldPosition,
        float rotation, bool worldScale, float size, float minSize, string description, array<string> factionKeys = null,
        SCR_EGameModeState showAtGameModeState = SCR_EGameModeState.GAME,
        bool invertGameModeState = false, bool visible = true, int color = Color.WHITE)
    {
        GC_BriefingMarker update = new GC_BriefingMarker();
        update.Set(markerName, image, highlightImage, quadName, worldPosition, rotation, worldScale, size, minSize,
            description, factionKeys, showAtGameModeState, invertGameModeState, visible, color);
        return UpsertBriefingMarker(update);
    }

    bool SetBriefingMarkerVisible(string markerName, bool visible)
    {
        if (!Replication.IsServer())
            return false;

        GC_BriefingMarker marker = GetBriefingMarker(markerName);
        if (!marker || marker.IsVisible() == visible)
            return marker != null;

        GC_BriefingMarker update = new GC_BriefingMarker();
        update.CopyFrom(marker);
        update.SetVisible(visible);
        return UpsertBriefingMarker(update);
    }

    bool RemoveBriefingMarker(string markerName)
    {
        if (!Replication.IsServer() || markerName.IsEmpty())
            return false;

        int revision;
        if (!GetBriefingCatalog().RemoveMarker(markerName, revision))
            return false;

        m_OnBriefingMarkersChanged.Invoke(revision);
        Rpc(RpcDo_RemoveBriefingMarker, markerName, revision);
        return true;
    }

    protected bool ValidateBriefingMarker(GC_BriefingMarker marker)
    {
        if (!marker || marker.GetName().IsEmpty()
            || marker.GetName().Length() > GC_LobbyBriefingCatalog.MAX_MARKER_NAME_LENGTH
            || marker.GetImage().IsEmpty()
            || marker.GetDescription().Length() > GC_LobbyBriefingCatalog.MAX_MARKER_DESCRIPTION_LENGTH
            || marker.GetSize() <= 0
			|| marker.GetMinSize() < 0
            || !GC_LobbyPhase.IsValid(marker.GetShowAtGameModeState()))
            return false;

        ResourceName highlightImage = marker.GetHighlightImage();
        bool highlightUsesQuad = highlightImage.EndsWith(".imageset");
        if ((marker.GetImage().EndsWith(".imageset") || highlightUsesQuad)
            && marker.GetQuadName().IsEmpty())
            return false;
        if (!highlightImage.IsEmpty() && !highlightUsesQuad && !highlightImage.EndsWith(".edds"))
            return false;

        return ValidateFactionKeys(marker.GetFactionKeys(), GC_BriefingMarker.MAX_FACTION_KEYS);
    }

    [RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
    protected void RpcDo_UpsertBriefingMarker(GC_BriefingMarker update)
    {
        if (Replication.IsServer() || !GetBriefingCatalog().ApplyMarker(update))
            return;

        m_OnBriefingMarkersChanged.Invoke(GetBriefingCatalog().GetMarkerRevision());
    }

    [RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
    protected void RpcDo_RemoveBriefingMarker(string markerName, int revision)
    {
        if (Replication.IsServer() || !GetBriefingCatalog().ApplyMarkerRemoval(markerName, revision))
            return;

        m_OnBriefingMarkersChanged.Invoke(GetBriefingCatalog().GetMarkerRevision());
    }

	//------------------------------------------------------------------------------------------------
	//! Shared by player menus and the authority; membership is always queried live.
	bool CanPlayerJoinGroupVoiceChannel(int playerId, RplId groupRplId)
	{
		if (GetManager() != this || playerId <= 0 || !m_bVoiceGroupHeaderSwitchesGroup || groupRplId == RplId.Invalid())
			return false;

		SCR_AIGroup targetGroup = GetRegisteredGroupByRplId(groupRplId);
		if (!targetGroup)
			return false;

		Faction playerFaction = GetPlayerFaction(playerId);
		return playerFaction && playerFaction == targetGroup.GetFaction();
	}

	//------------------------------------------------------------------------------------------------
	bool TryJoinGroupFromVoiceHeader(int playerId, RplId groupRplId)
	{
		if (!Replication.IsServer())
		{
			Print("GC | Voice group join rejected: request reached a non-authority instance", level: LogLevel.ERROR);
			return false;
		}

		if (!CanPlayerJoinGroupVoiceChannel(playerId, groupRplId))
		{
			PrintFormat("GC | Voice group join rejected: player=%1 group=%2 channel is unavailable", playerId, groupRplId, level: LogLevel.WARNING);
			return false;
		}

		SCR_AIGroup targetGroup = GetRegisteredGroupByRplId(groupRplId);
		// Voice selection must not change native group membership or the lobby slot.
		return SetPlayerVoiceChannel(playerId, GC_VoiceChannelType.GROUP, targetGroup.GetFaction().GetFactionKey(), groupRplId, "", true);
	}

    //! Validates and applies a player-owned slot request on the server authority.
    bool TryAssignPlayerToSlot(int playerId, int slotId)
    {
        if (!Replication.IsServer() || playerId <= 0)
            return false;

		SCR_EGameModeState phase = GetLobbyPhase();
        GC_Slot targetSlot = GetSlot(slotId);
        if (!CanPlayerRequestSlot(playerId, targetSlot))
        {
			GC_AdminActionLogger.Log(playerId, "slot-self-select", string.Format("slot=%1", slotId), "rejected-policy");
			PrintFormat("GC | Slot request rejected: player=%1 slot=%2 phase=%3 faction=%4", playerId, slotId, GetPhaseName(phase), GetPlayerFaction(playerId), level: LogLevel.WARNING);
            return false;
		}

		bool applied = ApplyPlayerSlotAssignment(playerId, targetSlot, true, false);
		string outcome = "rejected-assignment";
		if (applied)
		{
			outcome = "selected";
			if (!GetSlotByPlayerId(playerId))
				outcome = "released";
		}
		string role = FilePath.StripExtension(FilePath.StripPath(targetSlot.GetAuthoredPrefab()));
		GC_AdminActionLogger.Log(playerId, "slot-self-select", string.Format("slot=%1 role=%2", slotId, role), outcome);
		return applied;
	}

	//------------------------------------------------------------------------------------------------
	protected void SynchronizePlayerNativeMembership(int playerId)
	{
		PlayerController player = GetGame().GetPlayerManager().GetPlayerController(playerId);
		if (!player)
			return;
		SCR_PlayerControllerGroupComponent membership = SCR_PlayerControllerGroupComponent.Cast(player.FindComponent(SCR_PlayerControllerGroupComponent));
		if (membership)
			membership.GC_SynchronizeLobbyMembership();
	}

	//------------------------------------------------------------------------------------------------
	//! Native admission favors join order. Apply the slot default once so later promotions stand.
	protected void AssignDefaultSquadLeader(GC_Slot slot)
	{
		if (!Replication.IsServer() || slot.GetGroupSlotIndex() != 0 || slot.IsKIA())
			return;

		int playerId = slot.GetPlayerId();
		SCR_AIGroup group = slot.GetGroup();
		if (playerId > 0 && group && group.GetPlayerIDs().Contains(playerId) && !group.IsPlayerLeader(playerId))
			group.SetGroupLeader(playerId);
	}

	//------------------------------------------------------------------------------------------------
	//! Canonical claim/group/voice transition for both self-service and admin requests.
	protected bool ApplyPlayerSlotAssignment(int playerId, GC_Slot targetSlot, bool toggleCurrent, bool immediateCatchUp, bool replaceCommander = false)
	{
		SCR_EGameModeState phase = GetLobbyPhase();
		int slotId = targetSlot.GetID();
        int occupyingPlayerId = targetSlot.GetPlayerId();
		SCR_AIGroup targetGroup = ResolveSlotGroup(targetSlot);

		SCR_GroupsManagerComponent groupsManager = SCR_GroupsManagerComponent.GetInstance();
        if (!groupsManager)
            return false;

        GC_Slot currentSlot = GetSlotByPlayerId(playerId);
        SCR_AIGroup currentGroup = GetPlayerGroup(playerId);

		// Releasing a role must not erase the native faction membership used
		// to validate the next selection while factions are locked.
		if (occupyingPlayerId == playerId)
		{
			if (!toggleCurrent)
				return true;
			if (phase == SCR_EGameModeState.GAME)
			{
				SetSpectator(playerId, true);
				GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
				if (!controller || controller.GetLobbyPlayerState() != GC_ELobbyPlayerState.SPECTATOR
					|| controller.GetControlledEntity() == targetSlot.GetEntity())
					return false;
			}
			if (currentGroup && !IsFactionSwitchLocked())
				currentGroup.RemovePlayer(playerId);
			SynchronizePlayerNativeMembership(playerId);

			ReleaseSlotClaim(targetSlot);
			SetPlayerVoiceChannel(playerId, GC_VoiceChannelType.GLOBAL);
            PrintFormat("GC | Slot request accepted (unslotted): player=%1 slot=%2", playerId, slotId);
            return true;
        }

        if (currentGroup != targetGroup)
        {
            if (currentGroup)
                currentGroup.RemovePlayer(playerId);

            targetGroup.AddPlayer(playerId);
            if (!targetGroup.GetPlayerIDs().Contains(playerId))
            {
                if (currentGroup)
                    currentGroup.AddPlayer(playerId);

                PrintFormat("GC | Slot request rejected after group assignment failed: player=%1 slot=%2", playerId, slotId, level: LogLevel.WARNING);
                return false;
            }
        }

		// Keep the incumbent until the incoming player's native group admission succeeds.
		if (replaceCommander && targetSlot.HasClaim() && !ReleaseAdminSlotPlayer(targetSlot))
		{
			if (currentGroup != targetGroup)
			{
				targetGroup.RemovePlayer(playerId);
				if (currentGroup)
					currentGroup.AddPlayer(playerId);
			}
			SynchronizePlayerNativeMembership(playerId);
			return false;
		}

		SynchronizePlayerNativeMembership(playerId);
		if (currentSlot && currentSlot != targetSlot)
			ReleaseSlotClaim(currentSlot);

		targetSlot.SetPlayer(playerId);
		// Binding a first-join reservation must not revive a character killed
		// while its claimant was offline.
		if (!targetSlot.IsKIA())
		{
			if (phase != SCR_EGameModeState.SLOTTING && targetSlot.GetEntity())
				targetSlot.SetState(GC_SlotState.LOCKED);
			else
				targetSlot.SetState(GC_SlotState.RESERVED);
			AssignDefaultSquadLeader(targetSlot);
		}
        SetPlayerVoiceChannel(playerId, GC_VoiceChannelType.GROUP, targetGroup.GetFaction().GetFactionKey(), Replication.FindItemId(targetGroup));
		if (phase == SCR_EGameModeState.BRIEFING)
			QueueBriefingSlotSpawns(targetSlot);
		else if (phase == SCR_EGameModeState.GAME)
		{
			GC_LobbyGameMode matchMode = GC_LobbyGameMode.GetGameMode();
			if (matchMode && matchMode.GetJip())
				matchMode.GetJip().OnMatchClaim(targetSlot);
			if (immediateCatchUp)
				CatchUpPlayer(playerId);
			else
				QueuePlayerCatchUp(playerId);
		}

        PrintFormat("GC | Slot request accepted: player=%1 slot=%2", playerId, slotId);
        return true;
    }

	//------------------------------------------------------------------------------------------------
	//! Shared presentation and authority policy for player-owned slot requests.
	//! Base-game group membership supplies the faction lock; GC Lobby stores no
	//! parallel faction ownership value.
	bool CanPlayerRequestSlot(int playerId, GC_Slot targetSlot)
	{
		return CanPlayerUseSlot(playerId, targetSlot, false);
	}

	//------------------------------------------------------------------------------------------------
	protected bool CanPlayerUseSlot(int playerId, GC_Slot targetSlot, bool lottery)
	{
		if (playerId <= 0 || !targetSlot)
			return false;

		GC_Slot currentSlot = GetSlotByPlayerId(playerId);
		if (currentSlot && currentSlot.IsKIA())
			return false;
		if (!lottery && ((targetSlot.IsAdminLocked() && !SCR_Global.IsAdmin(playerId))
			|| GetLotteryForSlot(targetSlot.GetID()) != null)
			&& targetSlot.GetPlayerId() != playerId)
			return false;

		SCR_EGameModeState phase = GetLobbyPhase();
		if (phase != SCR_EGameModeState.SLOTTING
			&& phase != SCR_EGameModeState.BRIEFING
			&& phase != SCR_EGameModeState.GAME)
			return false;

		int occupyingPlayerId = targetSlot.GetPlayerId();
		if (targetSlot.GetState() != GC_SlotState.FREE && occupyingPlayerId != playerId)
			return false;
		if (occupyingPlayerId >= 0 && occupyingPlayerId != playerId)
			return false;
		if (occupyingPlayerId == playerId)
			return true;

		SCR_AIGroup targetGroup = ResolveSlotGroup(targetSlot);
		if (!targetGroup || !targetGroup.GetFaction())
			return false;

		if (!CanPlayerJoinBalancedFaction(playerId, targetGroup.GetFaction()))
			return false;
		if (phase == SCR_EGameModeState.SLOTTING && !IsPlayerFactionLocked(playerId))
			return true;

		Faction lockedFaction = GetPlayerFaction(playerId);
		return !IsPlayerFactionLocked(playerId) || !lockedFaction || lockedFaction == targetGroup.GetFaction();
	}

    //! Broadcasts a complete server-authoritative slot state.
    bool UpdateSlot(GC_Slot slot)
    {
        if (!Replication.IsServer() || !slot || !m_Roster.GetSlots().Contains(slot))
            return false;

        Rpc(RpcDo_UpdateSlot, slot);
        return true;
    }

    [RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
    protected void RpcDo_UpdateSlot(GC_Slot updateSlot)
    {
        if (Replication.IsServer() || !updateSlot)
            return;

        int slotId = updateSlot.GetID();
        GC_Slot slot = GetSlot(slotId);
        if (!slot)
        {
            slot = new GC_Slot();
            slot.SetID(slotId);
            m_Roster.AddSlot(slot);
            SubscribeToSlotEvents(slot);
        }

        slot.CopyFrom(updateSlot);
		RplId groupId = slot.GetGroupRplId();
		if (groupId != RplId.Invalid())
		{
			if (!slot.GetGroup() || !m_Roster.ContainsGroup(slot.GetGroup()))
			{
				m_Roster.QueueJipGroup(groupId);
				ResolvePendingJipReferences();
			}
			NotifyGroupFactionUpdated(slot.GetGroup());
		}
    }

	//------------------------------------------------------------------------------------------------
	//! POSTGAME still serves roster and briefing views. Only world termination
	//! releases their data; the base OnGameModeEnd callback is a phase event.
	override void OnGameEnd()
	{
		Shutdown();
		super.OnGameEnd();
	}

	protected void Shutdown()
	{
		if (m_bShutdown)
			return;

		m_bShutdown = true;
		GC_LobbyManager.Cast(this).GC_CloseRoleGear();
		GC_LobbyManager.Cast(this).GC_StopCrew();
		if (Replication.IsServer())
			SCR_VoNComponent.GetOnVoNUsed().Remove(ObserveLobbyVoiceTransmission);
		GC_LobbyManager.Cast(this).GC_EndVisits();
		GetGame().GetCallqueue().Remove(FinishReadyCountdown);
		m_bStartGamePending = false;
		GC_LobbyManager.Cast(this).GC_CancelRespawnWaves();
		GC_LobbyManager.Cast(this).GC_CancelAuthoredRespawns();
		GetGame().GetCallqueue().Remove(CompleteLobbyGameStart);
		StopMissionRules();
		GC_LobbyGameMode gameMode = GC_LobbyGameMode.Cast(GetOwner());
		if (gameMode)
			gameMode.StopLocalPhaseAudio();
		if (m_SlotLotteries)
		{
			m_SlotLotteries.Stop();
			m_SlotLotteries.m_OnChanged.Remove(PublishSlotLottery);
			m_SlotLotteries.m_OnAnnouncement.Remove(AnnounceSlotLottery);
		}
		m_mFactionReadiness.Clear();
		m_aFactionUnlockedIdentities.Clear();
		GetGame().GetCallqueue().Remove(ExpirePriorityVoice);
		m_mPriorityVoiceExpiry.Clear();
		GC_LobbyPlayerController localController = GC_LobbyPlayerController.Cast(GetGame().GetPlayerController());
		// Authoritative remote controllers also own subscriptions and queued work.
		if (Replication.IsServer())
		{
			PlayerManager players = GetGame().GetPlayerManager();
			array<int> connectedPlayers = {};
			players.GetPlayers(connectedPlayers);
			foreach (int playerId : connectedPlayers)
			{
				GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(players.GetPlayerController(playerId));
				if (controller && controller != localController)
					controller.ShutdownLobbyPresentation();
			}
		}
		if (localController)
			localController.ShutdownLobbyPresentation();
		GetGame().GetCallqueue().Remove(ReconcilePendingPlayerRoles);
		GetGame().GetCallqueue().Remove(FlushAffiliationPresentation);
		GetGame().GetCallqueue().Remove(ResolvePendingJipReferences);
		GetGame().GetCallqueue().Remove(ProcessBriefingSlotSpawns);
		GetGame().GetCallqueue().Remove(ProcessPlayerCatchUps);
		GetGame().GetCallqueue().Remove(RetireSpectatorBody);
		m_aPendingBriefingSpawns.Clear();
		m_aPendingPlayerCatchUps.Clear();
		m_aRetryPlayerCatchUps.Clear();
		m_mPlayerCatchUpAttempts.Clear();
		m_mPendingRoles.Clear();
		m_mPendingRoleAttempts.Clear();
		m_sPendingAffiliationPlayers.Clear();
		m_sPendingFactionPresentation.Clear();
		m_mLobbySpectators.Clear();
		m_mReservedSpectators.Clear();
		if (m_FormationCatalog)
			m_FormationCatalog.Clear();
		m_aGroupSpawnTransforms.Clear();
        UnsubscribeFromAllGroupEvents();
        UnsubscribeFromAllSlotEvents();
		SCR_GroupsManagerComponent groupsManager = SCR_GroupsManagerComponent.GetInstance();
		if (groupsManager)
		{
			foreach (SCR_AIGroup group : m_NativeGroupRegistrations)
				groupsManager.GC_ReleaseLobbyGroup(group);
		}
		m_NativeGroupRegistrations.Clear();
		m_Roster.Clear();
		m_VoiceState.Clear();
		GetBriefingCatalog().Clear();
		if (m_ParameterCatalog)
			m_ParameterCatalog.Clear();
		Print("GC | Lifecycle | GC Lobby manager shutdown complete");
    }

	//------------------------------------------------------------------------------------------------
	//! Each authoritative phase begins once; menu navigation never resets it.
	protected void StartPhaseClock(SCR_EGameModeState phase)
	{
		if (!GC_LobbyPhase.IsValid(phase) || GC_LobbyPhase.IsAtOrAfter(m_ClockPhase, phase))
			return;
		ChimeraWorld world = GetGame().GetWorld();
		m_ClockPhase = phase;
		m_PhaseStartedAt = world.GetServerTimestamp();
		Rpc(RpcDo_PhaseClockStarted, phase, m_PhaseStartedAt);
	}

	//------------------------------------------------------------------------------------------------
	//! Hide stale timing while the phase and timestamp streams converge.
	int GetPhaseElapsedSeconds()
	{
		float elapsed = GetPhaseElapsedTime();
		return Math.Floor(elapsed);
	}

	//------------------------------------------------------------------------------------------------
	float GetPhaseElapsedTime()
	{
		if (GetManager() != this || m_bShutdown || !GC_LobbyPhase.IsValid(m_ClockPhase) || GetLobbyPhase() != m_ClockPhase)
			return -1;
		ChimeraWorld world = GetGame().GetWorld();
		return Math.Max(0, world.GetServerTimestamp().DiffSeconds(m_PhaseStartedAt));
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_PhaseClockStarted(SCR_EGameModeState phase, WorldTimestamp startedAt)
	{
		if (Replication.IsServer() || GetManager() != this || m_bShutdown || !GC_LobbyPhase.IsValid(phase))
			return;
		if (GC_LobbyPhase.IsAtOrAfter(m_ClockPhase, phase))
			return;
		m_ClockPhase = phase;
		m_PhaseStartedAt = startedAt;
	}

	//------------------------------------------------------------------------------------------------
	//! Command follows the same ordered groups/slots presented by the lobby.
	//! A vacant first slot never promotes an occupied lower slot.
	GC_Slot GetFactionCommanderSlot(FactionKey factionKey)
	{
		return m_Roster.GetFactionCommanderSlot(factionKey);
	}

	//------------------------------------------------------------------------------------------------
	int GetFactionCommanderPlayerId(FactionKey factionKey)
	{
		GC_Slot slot = GetFactionCommanderSlot(factionKey);
		if (!slot || slot.IsKIA() || slot.GetState() == GC_SlotState.DISCONNECTED || slot.GetPlayerId() <= 0)
			return -1;

		int playerId = slot.GetPlayerId();
		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (!playerManager || !playerManager.IsPlayerConnected(playerId))
			return -1;
		Faction faction = GetPlayerFaction(playerId);
		if (!faction || faction.GetFactionKey() != factionKey)
			return -1;
		return playerId;
	}

	//------------------------------------------------------------------------------------------------
	bool IsFactionReady(FactionKey factionKey)
	{
		return m_ClockPhase == GetLobbyPhase() && m_mFactionReadiness.Contains(factionKey);
	}

	//------------------------------------------------------------------------------------------------
	int GetFactionReadinessRevision()
	{
		return m_iFactionReadinessRevision;
	}

	//------------------------------------------------------------------------------------------------
	//! Called only by the owning controller on authority; never trusts a client player ID.
	string SetFactionReady(int requesterId, FactionKey factionKey, int expectedSlotId, int expectedRevision, bool ready,
		SCR_EGameModeState expectedPhase = SCR_EGameModeState.BRIEFING, int clickedAtMs = -1)
	{
		string result;
		if (!Replication.IsServer() || GetManager() != this || m_bShutdown)
			return "Readiness is unavailable.";

		ReconcileFactionReadiness();
		GC_Slot slot = GetFactionCommanderSlot(factionKey);
		if (!IsReadinessPhase() || expectedPhase != GetLobbyPhase() || m_ClockPhase != expectedPhase)
			result = "The lobby phase changed.";
		else if (!slot || requesterId <= 0 || GetFactionCommanderPlayerId(factionKey) != requesterId)
			result = "Only your faction's commanding officer can change readiness.";
		else if (slot.GetID() != expectedSlotId || expectedRevision != m_iFactionReadinessRevision)
			result = "Readiness changed. Review the current state and try again.";
		else if (ready != IsFactionReady(factionKey))
		{
			if (ready)
				PublishFactionReadiness(factionKey, slot.GetID(), requesterId, slot.GetUUID());
			else
				PublishFactionReadiness(factionKey, -1, -1, string.Empty);
		}

		PrintFormat("GC | Readiness | player=%1 faction=%2 ready=%3 revision=%4 accepted=%5 reason=%6",
			requesterId, factionKey, ready, m_iFactionReadinessRevision, result.IsEmpty(), result);
		if (result.IsEmpty() && ready)
			TryStartReadyCountdown(clickedAtMs);
		return result;
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsLobbySetupComplete(SCR_BaseGameMode mode)
	{
		if (!mode)
			return false;
		GC_LobbySetupGateComponent setup = GC_LobbySetupGateComponent.Cast(mode.FindComponent(GC_LobbySetupGateComponent));
		return !setup || setup.IsLobbySetupReady();
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsReadinessPhase()
	{
		SCR_EGameModeState phase = GetLobbyPhase();
		return phase == SCR_EGameModeState.SLOTTING || phase == SCR_EGameModeState.BRIEFING;
	}

	//------------------------------------------------------------------------------------------------
	//! Vacant command slots still count. Topology changes alone never advance the phase.
	protected void TryStartReadyCountdown(int clickedAtMs)
	{
		if (!Replication.IsServer() || GetManager() != this || m_bShutdown || !IsReadinessPhase())
			return;

		if (m_bStartGamePending || m_fReadyDeadline > 0 || !AreCommandersReady())
			return;

		// Use the synchronized phase clock at the final click. Never let a stale or
		// fabricated client timestamp skip the countdown or extend it past ten seconds.
		float now = GetPhaseElapsedTime();
		int delayMs = READY_COUNTDOWN_SECONDS * 1000;
		if (GetLobbyPhase() == SCR_EGameModeState.SLOTTING && clickedAtMs >= 0)
			delayMs -= Math.Clamp(Math.Round(now * 1000) - clickedAtMs, 0, MAX_READY_TRANSIT_MS);

		m_fReadyDeadline = now + delayMs * 0.001;
		GetGame().GetCallqueue().CallLater(FinishReadyCountdown, delayMs);
		WakeReadyCountdown();
		Rpc(RpcDo_ReadyDeadline, m_fReadyDeadline);
	}

	//------------------------------------------------------------------------------------------------
	//! All players, including spectators and late joiners, use the synchronized server timestamp.
	void PublishEndingCountdown(string title, float seconds, int generation)
	{
		if (!Replication.IsServer() || GetManager() != this)
			return;
		ChimeraWorld world = GetGame().GetWorld();
		m_EndingDeadline = world.GetServerTimestamp().PlusSeconds(seconds);
		m_sEndingTitle = title;
		m_iEndingGeneration = generation;
		Rpc(RpcDo_EndingCountdown, title, m_EndingDeadline, generation);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_EndingCountdown(string title, WorldTimestamp deadline, int generation)
	{
		if (Replication.IsServer() || m_bShutdown)
			return;
		m_sEndingTitle = title;
		m_EndingDeadline = deadline;
		m_iEndingGeneration = generation;
	}

	string GetEndingTitle() { return m_sEndingTitle; }
	int GetEndingGeneration() { return m_iEndingGeneration; }

	float GetEndingRemaining()
	{
		if (m_sEndingTitle.IsEmpty() || GetLobbyPhase() != SCR_EGameModeState.GAME)
			return 0;
		ChimeraWorld world = GetGame().GetWorld();
		return Math.Max(0, m_EndingDeadline.DiffSeconds(world.GetServerTimestamp()));
	}

	//------------------------------------------------------------------------------------------------
	int GetReadyCountdownSeconds()
	{
		return Math.Ceil(GetReadyCountdownRemaining());
	}

	float GetReadyCountdownRemaining()
	{
		if (m_fReadyDeadline <= 0 || !IsReadinessPhase())
			return 0;
		float elapsed = GetPhaseElapsedTime();
		if (elapsed < 0)
			return 0;
		return Math.Clamp(m_fReadyDeadline - elapsed, 0, READY_COUNTDOWN_SECONDS);
	}

	bool HasReadyDeadline()
	{
		return m_fReadyDeadline > 0;
	}

	protected void WakeReadyCountdown()
	{
		if (!HasReadyDeadline() || RplSession.Mode() == RplMode.Dedicated)
			return;
		GC_LobbyFreezeComponent freeze = GC_LobbyFreezeComponent.Cast(GetOwner().FindComponent(GC_LobbyFreezeComponent));
		if (freeze)
			freeze.WakeCountdown();
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_ReadyDeadline(float deadline)
	{
		if (!Replication.IsServer() && GetManager() == this && !m_bShutdown)
		{
			m_fReadyDeadline = deadline;
			WakeReadyCountdown();
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void CancelReadyCountdown()
	{
		if (m_fReadyDeadline <= 0)
			return;
		GetGame().GetCallqueue().Remove(FinishReadyCountdown);
		m_fReadyDeadline = 0;
		Rpc(RpcDo_ReadyDeadline, 0.0);
	}

	//------------------------------------------------------------------------------------------------
	protected void FinishReadyCountdown()
	{
		if (!Replication.IsServer() || GetManager() != this || m_fReadyDeadline <= 0)
			return;
		bool ready = !m_bShutdown && IsReadinessPhase() && GetLobbyPhase() == m_ClockPhase && AreCommandersReady();
		if (ready && m_fReadyDeadline > 0)
		{
			if (GetLobbyPhase() == SCR_EGameModeState.SLOTTING)
			{
				SCR_BaseGameMode mode = GetGameMode();
				if (IsLobbySetupComplete(mode))
					mode.GC_SetLobbyState(SCR_EGameModeState.BRIEFING);
			}
			else
				StartLobbyGame(0, true);
		}
		CancelReadyCountdown();
	}

	protected bool AreCommandersReady()
	{
		ReconcileFactionReadiness();
		bool hasCommandSlot;
		foreach (Faction faction : GetRegisteredFactions())
		{
			FactionKey factionKey = faction.GetFactionKey();
			if (!GetFactionCommanderSlot(factionKey))
				continue;

			hasCommandSlot = true;
			if (!IsFactionReady(factionKey))
				return false;
		}

		return hasCommandSlot;
	}

	//------------------------------------------------------------------------------------------------
	//! Revoke acknowledgements when their author no longer occupies command.
	protected void ReconcileFactionReadiness(bool phaseChanged = false)
	{
		if (!Replication.IsServer() || GetManager() != this)
			return;

		array<string> revoked = {};
		foreach (string factionKey, GC_FactionReadiness acknowledgement : m_mFactionReadiness)
		{
			GC_Slot slot = GetFactionCommanderSlot(factionKey);
			if (phaseChanged || !IsReadinessPhase() || !slot
				|| slot.GetID() != acknowledgement.m_iSlotId || slot.GetUUID() != acknowledgement.m_sIdentity
				|| GetFactionCommanderPlayerId(factionKey) != acknowledgement.m_iPlayerId)
				revoked.Insert(factionKey);
		}
		foreach (string factionKey : revoked)
		{
			PublishFactionReadiness(factionKey, -1, -1, string.Empty);
			PrintFormat("GC | Readiness | revoked faction=%1 revision=%2", factionKey, m_iFactionReadinessRevision);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void PublishFactionReadiness(string factionKey, int slotId, int playerId, string identity)
	{
		if (slotId < 0)
		{
			CancelReadyCountdown();
			if (m_bStartGamePending && m_bStartRequiresReadiness)
			{
				m_bStartGamePending = false;
				GetGame().GetCallqueue().Remove(CompleteLobbyGameStart);
			}
		}
		m_iFactionReadinessRevision++;
		ApplyFactionReadiness(factionKey, slotId, playerId, identity);
		Rpc(RpcDo_FactionReadiness, m_iFactionReadinessRevision, factionKey, slotId, playerId, identity);
	}

	//------------------------------------------------------------------------------------------------
	protected void ApplyFactionReadiness(string factionKey, int slotId, int playerId, string identity)
	{
		if (slotId < 0)
			m_mFactionReadiness.Remove(factionKey);
		else
			m_mFactionReadiness.Set(factionKey, new GC_FactionReadiness(slotId, playerId, identity));
		m_OnFactionReadinessChanged.Invoke(m_iFactionReadinessRevision);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_FactionReadiness(int revision, string factionKey, int slotId, int playerId, string identity)
	{
		if (Replication.IsServer() || GetManager() != this || revision <= m_iFactionReadinessRevision)
			return;
		m_iFactionReadinessRevision = revision;
		ApplyFactionReadiness(factionKey, slotId, playerId, identity);
	}

	static GC_LobbyManager GetManager()
	{
		GC_LobbyGameMode lobbyGameMode = GC_LobbyGameMode.GetGameMode();
		if (!lobbyGameMode)
			return null;

		GC_LobbyManager manager = lobbyGameMode.GetLobbyManagerComponent();
		if (!manager || manager.m_bShutdown)
			return null;

		return manager;
	}
}
