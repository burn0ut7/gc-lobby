[ComponentEditorProps(category: "GC Lobby/Mission", description: "Authoritative mission staging countdown and boundaries")]
class GC_LobbyFreezeComponentClass : ScriptComponentClass
{
}

//! Installed only on the GC Lobby game mode. Base-game possession and faction
//! remain authoritative; cached positions are only safe boundary return points.
class GC_LobbyFreezeComponent : ScriptComponent
{
	[Attribute("", UIWidgets.Object, "Staging areas; author a safe center and radius for every participating faction")]
	protected ref array<ref GC_LobbyStagingArea> m_aAreas;
	[Attribute("0", UIWidgets.SpinBox, "Optional match-start staging countdown in seconds. This displays time without enforcing staging boundaries.", "0 3600 1")]
	protected int m_iAuthoredCountdownSeconds;
	[Attribute("0", UIWidgets.SpinBox, "Optional authored countdown with fractional seconds. Positive values take precedence over the whole-second countdown.", "0 3600 0.001")]
	protected float m_fAuthoredCountdownSeconds;
	[Attribute("0", UIWidgets.CheckBox, "Close and lock the limited editor when authored staging ends.")]
	protected bool m_bLockLimitedEditorAfterStaging;
	[Attribute("0", UIWidgets.CheckBox, "Suppress effective damage and restrict player combat and vehicle controls until authored staging ends.")]
	protected bool m_bRestrictAuthoredStagingCombat;
	[RplProp(onRplName: "OnStateChanged")]
	protected int m_iConfiguredSeconds;
	[RplProp(onRplName: "OnStateChanged")]
	protected int m_iRemainingSeconds;
	[RplProp(onRplName: "OnStateChanged")]
	protected int m_iRevision;
	[RplProp()]
	protected bool m_bSelectedPlayersOnly;
	[RplProp()]
	protected ref array<int> m_aSelectedPlayers = {};
	[RplProp()]
	protected ref array<string> m_aSelectedIdentities = {};
	ref ScriptInvoker m_OnChanged = new ScriptInvoker();
	protected float m_fSecondElapsed;
	protected float m_fBoundaryElapsed;
	protected bool m_bShutdown;
	protected bool m_bClosedStagingEditors;
	protected ref map<IEntity, vector> m_mSafePositions = new map<IEntity, vector>();
	protected ref GC_CountdownAudio m_CountdownAudio = new GC_CountdownAudio();
	protected int m_iDisplayedFreezeRevision = -1;
	protected Widget m_wCountdown;
	protected TextWidget m_wCountdownTime;
	protected bool m_bShowingReadyCountdown;
	protected float m_fNextReadySoundTimeMs;
	protected int m_iDisplayedSeconds = -1;
	protected bool m_bCountdownCreationFailed;
	protected static const ResourceName COUNTDOWN_LAYOUT = "{79C8E2442DF142AB}UI/layouts/Mission/Lobby_StagingCountdown.layout";

	//------------------------------------------------------------------------------------------------
	static GC_LobbyFreezeComponent GetInstance()
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager)
			return null;
		GC_LobbyFreezeComponent component = GC_LobbyFreezeComponent.Cast(manager.GetOwner().FindComponent(GC_LobbyFreezeComponent));
		if (!component || component.m_bShutdown)
			return null;
		return component;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnStateChanged()
	{
		WakeCountdown();
		m_OnChanged.Invoke();
	}

	//------------------------------------------------------------------------------------------------
	int GetRevision()
	{
		return m_iRevision;
	}

	//------------------------------------------------------------------------------------------------
	int GetConfiguredSeconds()
	{
		return m_iConfiguredSeconds;
	}

	//------------------------------------------------------------------------------------------------
	int GetRemainingSeconds()
	{
		return m_iRemainingSeconds;
	}

	//------------------------------------------------------------------------------------------------
	bool IsFreezeActive()
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		return !m_bShutdown && mode && mode == GetOwner() && mode.GetState() == SCR_EGameModeState.GAME && m_iRemainingSeconds > 0;
	}

	//------------------------------------------------------------------------------------------------
	//! Configuration never substitutes for an authenticated execution request.
	string ExecuteAdminAction(int requesterId, int expectedRevision, string action, int seconds, array<int> selectedPlayers = null, array<string> selectedIdentities = null)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		string context = string.Format("%1 seconds=%2 revision=%3", action, seconds, expectedRevision);
		if (!manager || !manager.AuthorizeAdminAction(requesterId, "mission-freeze", context))
			return "rejected-not-logged-in";
		if ((action == "configure" || action == "start") && selectedPlayers)
		{
			if (selectedPlayers.IsEmpty() || selectedPlayers.Count() > 128 || !selectedIdentities || selectedIdentities.Count() != selectedPlayers.Count())
			{
				GC_AdminActionLogger.Log(requesterId, "mission-freeze", context, "rejected-selection");
				return "rejected-selection";
			}
			foreach (int index, int playerId : selectedPlayers)
			{
				if (!GetGame().GetPlayerManager().IsPlayerConnected(playerId) || selectedIdentities[index].IsEmpty()
					|| manager.GetPlayerVoiceIdentity(playerId) != selectedIdentities[index])
				{
					GC_AdminActionLogger.Log(requesterId, "mission-freeze", context, "rejected-stale-selection");
					return "rejected-stale-selection";
				}
			}
		}
		string outcome = ApplyAdminAction(expectedRevision, action, seconds);
		if (outcome == "applied" && (action == "configure" || action == "start"))
		{
			m_bSelectedPlayersOnly = selectedPlayers != null;
			m_aSelectedPlayers.Clear();
			m_aSelectedIdentities.Clear();
			if (selectedPlayers)
			{
				m_aSelectedPlayers.Copy(selectedPlayers);
				m_aSelectedIdentities.Copy(selectedIdentities);
			}
			Replication.BumpMe();
		}
		if (outcome == "applied" && GC_LobbyGameMode.GetGameMode().GetBoundaries())
			GC_LobbyGameMode.GetGameMode().GetBoundaries().Changed();
		context += string.Format(" selectedOnly=%1 players=%2", m_bSelectedPlayersOnly, m_aSelectedPlayers);
		GC_AdminActionLogger.Log(requesterId, "mission-freeze", context, outcome);
		return outcome;
	}

	//------------------------------------------------------------------------------------------------
	protected string ApplyAdminAction(int expectedRevision, string action, int seconds)
	{
		if (GetInstance() != this || expectedRevision != m_iRevision)
			return "rejected-stale-freeze";
		if (seconds < 0 || seconds > 3600)
			return "rejected-freeze-duration";
		SCR_EGameModeState phase = GC_LobbyGameMode.GetGameMode().GetState();
		if (phase == SCR_EGameModeState.POSTGAME)
			return "rejected-mission-ended";
		if (action == "configure")
		{
			if (phase == SCR_EGameModeState.GAME)
				return "rejected-mission-started";
			if (seconds > 0 && !HasStagingAreas())
				return "rejected-staging-areas-missing";
			m_iConfiguredSeconds = seconds;
		}
		else if (action == "start")
		{
			if (phase != SCR_EGameModeState.GAME || IsFreezeActive() || seconds == 0)
				return "rejected-freeze-state";
			if (!HasStagingAreas())
				return "rejected-staging-areas-missing";
			m_iRemainingSeconds = seconds;
			m_fSecondElapsed = 0;
		}
		else if (action == "extend")
		{
			if (!IsFreezeActive() || seconds == 0 || m_iRemainingSeconds + seconds > 3600)
				return "rejected-freeze-state";
			m_iRemainingSeconds += seconds;
		}
		else if (action == "end")
		{
			if (!IsFreezeActive() || seconds != 0)
				return "rejected-freeze-state";
			m_iRemainingSeconds = 0;
			m_mSafePositions.Clear();
		}
		else
			return "rejected-freeze-action";
		m_iRevision++;
		Replication.BumpMe();
		OnStateChanged();
		return "applied";
	}

	//------------------------------------------------------------------------------------------------
	bool HasStagingAreas()
	{
		if (!m_aAreas || m_aAreas.IsEmpty())
			return false;
		foreach (GC_LobbyStagingArea area : m_aAreas)
		{
			if (!area || !area.IsValid())
				return false;
		}
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager)
			return false;
		foreach (Faction faction : manager.GetRegisteredFactions())
		{
			bool covered;
			foreach (GC_LobbyStagingArea factionArea : m_aAreas)
			{
				if (factionArea.AllowsFaction(faction))
					covered = true;
			}
			if (!covered)
				return false;
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Called from the owning game-mode transition, including native mission end.
	void OnPhaseChanged()
	{
		WakeCountdown();
		if (GetInstance() != this || !Replication.IsServer())
			return;
		m_mSafePositions.Clear();
		m_fSecondElapsed = 0;
		m_iRemainingSeconds = 0;
		m_bClosedStagingEditors = false;
		if (m_iConfiguredSeconds > 0 && GC_LobbyGameMode.GetGameMode().GetState() == SCR_EGameModeState.GAME && HasStagingAreas())
			m_iRemainingSeconds = m_iConfiguredSeconds;
		m_iRevision++;
		Replication.BumpMe();
		OnStateChanged();
	}

	//------------------------------------------------------------------------------------------------
	//! Admin scope is independent of setup-zone enrollment.
	bool AffectsPlayer(int playerId)
	{
		if (m_iRemainingSeconds <= 0 || GetInstance() != this || !IsFreezeActive())
			return false;
		if (!m_bSelectedPlayersOnly)
			return true;
		int index = m_aSelectedPlayers.Find(playerId);
		if (index < 0 || !m_aSelectedIdentities.IsIndexValid(index))
			return false;
		return GetGame().GetPlayerManager().IsPlayerConnected(playerId)
			&& GC_LobbyManager.GetManager().GetPlayerVoiceIdentity(playerId) == m_aSelectedIdentities[index];
	}

	//------------------------------------------------------------------------------------------------
	protected void EnforceBoundaries()
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		array<int> players = {};
		GetGame().GetPlayerManager().GetPlayers(players);
		map<IEntity, vector> currentPositions = new map<IEntity, vector>();
		foreach (int playerId : players)
		{
			if (!AffectsPlayer(playerId))
				continue;
			GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
			if (!controller || controller.GetLobbyPlayerState() != GC_ELobbyPlayerState.PLAYING)
				continue;
			// Setup owns its enrolled player's boundary until release. Do not
			// issue competing returns to an unrelated admin staging area.
			if (controller.GC_SetupActive())
				continue;
			IEntity character = controller.GetControlledEntity();
			if (!character)
				continue;
			Faction faction = manager.GetPlayerFaction(playerId);
			GC_LobbyStagingArea nearest;
			float nearestDistance = float.MAX;
			bool inside;
			foreach (GC_LobbyStagingArea area : m_aAreas)
			{
				if (!area.AllowsFaction(faction))
					continue;
				float distance = vector.DistanceSqXZ(character.GetOrigin(), area.m_vCenter);
				if (distance < nearestDistance)
				{
					nearest = area;
					nearestDistance = distance;
				}
				if (area.Contains(character.GetOrigin()))
					inside = true;
			}
			if (!nearest)
				continue;
			if (inside)
			{
				currentPositions.Set(character, character.GetOrigin());
				continue;
			}
			vector safePosition;
			if (!m_mSafePositions.Find(character, safePosition) || !nearest.Contains(safePosition))
				safePosition = nearest.m_vCenter;
			controller.ApplyFreezeBoundary(safePosition);
			currentPositions.Set(character, safePosition);
		}
		m_mSafePositions = currentPositions;
	}

	//------------------------------------------------------------------------------------------------
	//! Presentation reads the replicated seconds; it never advances a local clock.
	protected void UpdateCountdownPresentation()
	{
		PlayerController player = GetGame().GetPlayerController();
		GC_LobbyPlayerController lobbyPlayer = GC_LobbyPlayerController.Cast(player);
		float secondsLeft;
		bool readyCountdown;
		if (RplSession.Mode() != RplMode.Dedicated && player)
		{
			GC_LobbyManager manager = GC_LobbyManager.GetManager();
			if (manager)
				secondsLeft = manager.GetReadyCountdownRemaining();
			readyCountdown = secondsLeft > 0;
			if (!readyCountdown && (!lobbyPlayer || !lobbyPlayer.GC_SetupActive()))
				secondsLeft = GetPresentationTime(player.GetPlayerId());
		}
		// Replicated freeze seconds can reach zero before a full second has elapsed on this peer.
		// Manual end and phase transitions both change the authority revision.
		if (m_iDisplayedFreezeRevision >= 0 && m_iRemainingSeconds == 0 && m_iDisplayedFreezeRevision == m_iRevision)
			m_CountdownAudio.Update(m_wCountdownTime, 0);
		m_iDisplayedFreezeRevision = -1;
		if (player && !readyCountdown && secondsLeft > 0 && AffectsPlayer(player.GetPlayerId()))
			m_iDisplayedFreezeRevision = m_iRevision;
		int remaining = Math.Ceil(secondsLeft);
		if (remaining <= 0)
		{
			if (!m_bShowingReadyCountdown)
				m_CountdownAudio.Close(m_wCountdownTime);
			CloseCountdownPresentation();
			return;
		}
		if (m_bCountdownCreationFailed)
			return;
		if (m_wCountdown && readyCountdown != m_bShowingReadyCountdown)
			CloseCountdownPresentation();
		if (!m_wCountdown)
		{
			m_wCountdown = GetGame().GetWorkspace().CreateWidgets(COUNTDOWN_LAYOUT);
			if (m_wCountdown)
				m_wCountdownTime = TextWidget.Cast(m_wCountdown.FindAnyWidget("StagingCountdownTime"));
			if (!m_wCountdownTime)
			{
				CloseCountdownPresentation();
				m_bCountdownCreationFailed = true;
				Print("GC | Staging countdown layout unavailable", LogLevel.ERROR);
				return;
			}
		}
		if (m_iDisplayedSeconds < 0 || readyCountdown != m_bShowingReadyCountdown)
		{
			m_bShowingReadyCountdown = readyCountdown;
			TextWidget title = TextWidget.Cast(m_wCountdown.FindAnyWidget("StagingCountdownTitle"));
			if (readyCountdown)
			{
				float now = GetGame().GetWorld().GetWorldTime();
				if (now >= m_fNextReadySoundTimeMs)
				{
					GC_AdminMessagePopupComponent.PlayNotificationSound("{45FEB35624750192}Sounds/UI/Samples/Editor/UI_E_Take_over_AI.wav", 0.05);
					m_fNextReadySoundTimeMs = now + 10000;
				}
				title.SetText("MATCH STARTS IN");
				Widget card = m_wCountdown.FindAnyWidget("StagingCountdownCard");
				FrameSlot.SetAnchorMin(card, 0.5, 1);
				FrameSlot.SetAnchorMax(card, 0.5, 1);
				FrameSlot.SetAlignment(card, 0.5, 1);
			}
			else
			{
				GC_AdminMessagePopupComponent.PlayNotificationSound();
				title.SetText("STAGING");
			}
		}
		if (!readyCountdown)
			m_CountdownAudio.Update(m_wCountdownTime, secondsLeft);
		if (m_iDisplayedSeconds == remaining)
			return;
		m_iDisplayedSeconds = remaining;
		if (readyCountdown)
			PositionReadyCountdown();
		int minutes = remaining / 60;
		int seconds = remaining % 60;
		string minuteText = minutes.ToString();
		string secondText = seconds.ToString();
		if (minutes < 10)
			minuteText = "0" + minuteText;
		if (seconds < 10)
			secondText = "0" + secondText;
		m_wCountdownTime.SetText(minuteText + ":" + secondText);
		GC_CountdownHud.Fit(m_wCountdown, m_wCountdownTime);
	}

	//------------------------------------------------------------------------------------------------
	protected void PositionReadyCountdown()
	{
		// When another menu covers briefing, keep the same bottom-center position.
		float inset = 16 + 82; // Briefing's bottom margin and one row of approval tiles.
		MenuBase briefing = GetGame().GetMenuManager().FindMenuByPreset(ChimeraMenuPreset.GC_Lobby_BriefingMenu);
		if (briefing && briefing.GetRootWidget())
		{
			Widget approvals = briefing.GetRootWidget().FindAnyWidget("FactionReadiness");
			if (approvals && approvals.IsVisible())
			{
				float x, top, width, height;
				approvals.GetScreenPos(x, top);
				GetGame().GetWorkspace().GetScreenSize(width, height);
				if (top > 0 && top < height)
					inset = GetGame().GetWorkspace().DPIUnscale(height - top);
			}
		}
		FrameSlot.SetPos(m_wCountdown.FindAnyWidget("StagingCountdownCard"), 0, -inset - 8);
	}

	//------------------------------------------------------------------------------------------------
	int GetPresentedSeconds(int playerId)
	{
		return Math.Ceil(GetPresentationTime(playerId));
	}

	protected float GetPresentationTime(int playerId)
	{
		if (AffectsPlayer(playerId))
			return m_iRemainingSeconds;
		if ((m_iAuthoredCountdownSeconds <= 0 && m_fAuthoredCountdownSeconds <= 0) || GetInstance() != this)
			return 0;
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager || manager.GetLobbyPhase() != SCR_EGameModeState.GAME)
			return 0;
		float elapsed = manager.GetPhaseElapsedTime();
		if (elapsed < 0)
			return 0;
		return Math.Max(0, GetAuthoredDuration() - elapsed);
	}

	//------------------------------------------------------------------------------------------------
	bool IsAuthoredStagingCombatRestricted()
	{
		if (!HasAuthoredStagingCombatRestrictions())
			return false;

		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		SCR_EGameModeState phase = manager.GetLobbyPhase();
		if (phase == SCR_EGameModeState.POSTGAME)
			return false;
		return phase != SCR_EGameModeState.GAME || manager.GetPhaseElapsedTime() < GetAuthoredDuration();
	}

	//------------------------------------------------------------------------------------------------
	bool HasAuthoredStagingCombatRestrictions()
	{
		return m_bRestrictAuthoredStagingCombat && GetInstance() == this && GetAuthoredDuration() > 0;
	}

	//------------------------------------------------------------------------------------------------
	protected float GetAuthoredDuration()
	{
		if (m_fAuthoredCountdownSeconds > 0)
			return Math.Min(3600, m_fAuthoredCountdownSeconds);
		return Math.Min(3600, m_iAuthoredCountdownSeconds);
	}

	//------------------------------------------------------------------------------------------------
	bool IsLimitedEditorLocked()
	{
		if (!m_bLockLimitedEditorAfterStaging || GetInstance() != this)
			return false;
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		return manager && manager.GetLobbyPhase() == SCR_EGameModeState.GAME
			&& manager.GetPhaseElapsedTime() >= Math.Max(0, GetAuthoredDuration());
	}

	//------------------------------------------------------------------------------------------------
	protected void CloseStagingEditors()
	{
		SCR_EditorManagerCore core = SCR_EditorManagerCore.Cast(SCR_EditorManagerCore.GetInstance(SCR_EditorManagerCore));
		if (!core)
			return;
		m_bClosedStagingEditors = true;
		array<int> players = {};
		GetGame().GetPlayerManager().GetPlayers(players);
		foreach (int playerId : players)
		{
			GC_EditorManagerStagedAccess editor = GC_EditorManagerStagedAccess.Cast(core.GetEditorManager(playerId));
			if (editor)
				editor.CloseAtStagingEnd();
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void CloseCountdownPresentation()
	{
		m_CountdownAudio.Reset();
		if (m_wCountdown)
			m_wCountdown.RemoveFromHierarchy();
		m_wCountdown = null;
		m_wCountdownTime = null;
		m_bShowingReadyCountdown = false;
		m_iDisplayedSeconds = -1;
	}

	//------------------------------------------------------------------------------------------------
	override protected void EOnFrame(IEntity owner, float timeSlice)
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		bool active;
		if (mode == owner && manager)
		{
			SCR_EGameModeState phase = mode.GetState();
			if (phase == SCR_EGameModeState.BRIEFING)
				active = RplSession.Mode() != RplMode.Dedicated && manager.HasReadyDeadline();
			else if (phase == SCR_EGameModeState.GAME)
			{
				active = m_iRemainingSeconds > 0 || (Replication.IsServer() && m_bLockLimitedEditorAfterStaging && !m_bClosedStagingEditors);
				if (!active && RplSession.Mode() != RplMode.Dedicated && GetAuthoredDuration() > 0)
					active = manager.GetPhaseElapsedTime() < GetAuthoredDuration();
			}
		}
		if (RplSession.Mode() != RplMode.Dedicated && (active || m_wCountdown || m_iDisplayedFreezeRevision >= 0))
			UpdateCountdownPresentation();
		if (!active)
		{
			ClearEventMask(owner, EntityEvent.FRAME);
			return;
		}
		if (Replication.IsServer() && !m_bClosedStagingEditors && IsLimitedEditorLocked())
			CloseStagingEditors();
		if (!Replication.IsServer() || !IsFreezeActive())
			return;
		m_fBoundaryElapsed += timeSlice;
		if (m_fBoundaryElapsed >= 0.1)
		{
			m_fBoundaryElapsed = 0;
			EnforceBoundaries();
		}
		m_fSecondElapsed += timeSlice;
		if (m_fSecondElapsed < 1)
			return;
		int elapsed = Math.Floor(m_fSecondElapsed);
		m_fSecondElapsed -= elapsed;
		m_iRemainingSeconds = Math.Max(0, m_iRemainingSeconds - elapsed);
		if (m_iRemainingSeconds == 0)
		{
			m_mSafePositions.Clear();
			GC_AdminActionLogger.Log(0, "mission-freeze", "countdown", "expired");
			if (GC_LobbyGameMode.GetGameMode().GetBoundaries())
				GC_LobbyGameMode.GetGameMode().GetBoundaries().Changed();
		}
		Replication.BumpMe();
		OnStateChanged();
	}

	//------------------------------------------------------------------------------------------------
	void WakeCountdown()
	{
		if (!m_bShutdown && !SCR_Global.IsEditMode() && !IsCountdownScheduled())
			SetEventMask(GetOwner(), EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	bool IsCountdownScheduled()
	{
		return SCR_Enum.HasPartialFlag(GetEventMask(), EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		WakeCountdown();
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		m_bShutdown = true;
		CloseCountdownPresentation();
		m_mSafePositions.Clear();
		super.OnDelete(owner);
	}
}
