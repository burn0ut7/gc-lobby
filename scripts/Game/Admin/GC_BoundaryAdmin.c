//! Server-authored rows identify native entities; display names are never command targets.
class GC_BoundaryAdminRow
{
	string Key;
	string Name;
	string Kind;
	string Factions;
	string Behavior;
	string State;
	string Details;
	float Remaining;
	bool Enabled;
	bool Valid;
}

//! Mission-owned controls for zones and one countdown, optionally carrying a pending mission result.
class GC_BoundaryAdmin
{
	protected GC_LobbyGameMode m_Mode;
	protected ref array<IEntity> m_aZones = {};
	protected ref map<IEntity, int> m_mDisplayNumbers = new map<IEntity, int>();
	protected int m_iNextDisplayNumber;
	protected string m_sAnnouncement;
	protected ref array<string> m_aAnnouncementFactions = {};
	protected float m_fAnnouncementDeadline;
	protected bool m_bAnnouncing;
	protected ref SCR_GameModeEndData m_PendingEndData;
	protected ref GC_ManualResult m_PendingManual;
	protected string m_sPendingEndMessage;
	protected int m_iEndingRevision;

	//------------------------------------------------------------------------------------------------
	void Start(GC_LobbyGameMode mode)
	{
		m_Mode = mode;
	}

	//------------------------------------------------------------------------------------------------
	void Stop()
	{
		GetGame().GetCallqueue().Remove(UpdateAnnouncement);
		ClearAnnouncement();
		m_aZones.Clear();
		m_mDisplayNumbers.Clear();
		m_Mode = null;
	}

	//------------------------------------------------------------------------------------------------
	bool StartMissionEnding(SCR_GameModeEndData data, string message, bool finishImmediately = false, int seconds = 120, string countdownTitle = "", GC_ManualResult manual = null)
	{
		if (!Replication.IsServer() || !m_Mode || GC_LobbyGameMode.GetGameMode() != m_Mode
			|| m_Mode.GetState() != SCR_EGameModeState.GAME || m_PendingEndData || !GC_LobbyManager.GetManager())
			return false;
		m_PendingEndData = data;
		m_PendingManual = manual;
		if (!m_PendingEndData)
			m_PendingEndData = SCR_GameModeEndData.CreateSimple();
		m_sPendingEndMessage = message;
		m_iEndingRevision++;
		m_sAnnouncement = countdownTitle;
		if (manual)
			m_sAnnouncement = manual.Title();
		if (m_sAnnouncement.IsEmpty())
			m_sAnnouncement = GC_MissionResult.Title(m_PendingEndData);
		m_aAnnouncementFactions.Clear();
		m_fAnnouncementDeadline = 0;
		if (finishImmediately)
			seconds = 0;
		GC_LobbyManager.GetManager().PublishEndingCountdown(m_sAnnouncement, seconds, m_iEndingRevision);
		// Finish the current event's action queue before sealing objectives. A zero
		// deadline still needs the same authority and cancellation checks as a timer.
		if (finishImmediately)
			GetGame().GetCallqueue().CallLater(UpdateAnnouncement, 0);
		else
			UpdateAnnouncement();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Trusted server completion. Admin callers must authorize before reaching this method.
	bool ForceMissionEnd()
	{
		if (!Replication.IsServer() || !m_Mode || GC_LobbyGameMode.GetGameMode() != m_Mode
			|| m_Mode.GetState() != SCR_EGameModeState.GAME)
			return false;
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager)
			return false;
		// Retain the pending result through synchronous phase callbacks and collection finalization.
		ref SCR_GameModeEndData data = m_PendingEndData;
		ref GC_ManualResult manual = m_PendingManual;
		if (manual)
		{
			// Resolve the current roster again after countdown changes and late joins.
			data = manual.Build(manager);
			if (!data)
			{
				ClearAnnouncement();
				return false;
			}
		}
		string message = m_sPendingEndMessage;
		ClearAnnouncement();
		bool ended = manager.CompletePostGame(data, message, manual);
		UpdateAnnouncement();
		return ended;
	}

	//------------------------------------------------------------------------------------------------
	protected void ClearAnnouncement()
	{
		GetGame().GetCallqueue().Remove(UpdateAnnouncement);
		if (m_PendingEndData)
		{
			m_iEndingRevision++;
			GC_LobbyManager manager = GC_LobbyManager.GetManager();
			if (manager)
				manager.PublishEndingCountdown("", 0, m_iEndingRevision);
		}
		m_fAnnouncementDeadline = 0;
		m_sAnnouncement = string.Empty;
		m_aAnnouncementFactions.Clear();
		m_PendingEndData = null;
		m_PendingManual = null;
		m_sPendingEndMessage = string.Empty;
	}

	//------------------------------------------------------------------------------------------------
	void Register(IEntity zone)
	{
		if (Replication.IsServer() && zone && !m_aZones.Contains(zone))
		{
			m_aZones.Insert(zone);
			m_mDisplayNumbers.Set(zone, ++m_iNextDisplayNumber);
			m_Mode.GetMapShapes().Changed();
		}
	}

	//------------------------------------------------------------------------------------------------
	void Unregister(IEntity zone)
	{
		m_aZones.RemoveItem(zone);
		m_mDisplayNumbers.Remove(zone);
		if (m_Mode && m_Mode.GetMapShapes())
			m_Mode.GetMapShapes().Changed();
	}

	//------------------------------------------------------------------------------------------------
	protected bool HasAccess(int playerId)
	{
		return Replication.IsServer() && m_Mode && GC_LobbyGameMode.GetGameMode() == m_Mode
			&& playerId > 0 && GC_AdminSession.HasAccess(GetGame().GetPlayerManager().GetPlayerController(playerId));
	}

	//------------------------------------------------------------------------------------------------
	static string FactionText(array<string> keys)
	{
		if (!keys || keys.IsEmpty())
			return "All factions";
		string text;
		foreach (string key : keys)
		{
			if (!text.IsEmpty())
				text += ", ";
			Faction faction = GetGame().GetFactionManager().GetFactionByKey(key);
			if (faction)
				text += WidgetManager.Translate(faction.GetFactionName()) + " (" + key + ")";
			else
				text += key;
		}
		return text;
	}

	//------------------------------------------------------------------------------------------------
	protected GC_BoundaryAdminRow Describe(IEntity zone)
	{
		GC_BoundaryAdminRow row = new GC_BoundaryAdminRow();
		row.Key = zone.GetID().ToString();
		GC_AOLimitEntity ao = GC_AOLimitEntity.Cast(zone);
		GC_SetupZoneEntity setup = GC_SetupZoneEntity.Cast(zone);
		if (ao)
			ao.GetAdminInfo(row);
		else if (setup)
			setup.GetAdminInfo(row);
		if (row.Name.IsEmpty())
			row.Name = zone.GetName();
		if (row.Name.IsEmpty())
			row.Name = row.Kind + " " + m_mDisplayNumbers.Get(zone).ToString();
		return row;
	}

	//------------------------------------------------------------------------------------------------
	string Snapshot(int playerId)
	{
		if (!HasAccess(playerId))
			return string.Empty;
		array<ref GC_BoundaryAdminRow> rows = {};
		foreach (IEntity zone : m_aZones)
		{
			if (zone)
				rows.Insert(Describe(zone));
		}
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
		JsonSaveContext json = new JsonSaveContext();
		json.WriteValue("zones", rows);
		bool showMap = controller && controller.GC_ShowBoundaryMap();
		json.WriteValue("showMap", showMap);
		json.WriteValue("announcement", m_sAnnouncement);
		json.WriteValue("remaining", GetRemaining());
		json.WriteValue("factions", FactionText(m_aAnnouncementFactions));
		bool ending = m_PendingEndData != null;
		json.WriteValue("ending", ending);
		json.WriteValue("endingRevision", m_iEndingRevision);
		return json.SaveToString();
	}

	//------------------------------------------------------------------------------------------------
	//! The only admin mutation entry point. Authority rechecks the authenticated requester.
	string ExecuteEnding(int playerId, int revision, int result, string faction, string message, int seconds)
	{
		string outcome;
		message.TrimInPlace();
		if (!HasAccess(playerId))
			outcome = "Rejected: administrator access required.";
		else if (m_Mode.GetState() != SCR_EGameModeState.GAME || revision != m_iEndingRevision)
			outcome = "Not applied: the match or ending changed. Refresh and try again.";
		else if (message.Length() > 512 || message.Contains("<") || message.Contains(">") || seconds < 1 || seconds > 3600)
			outcome = "Use 1-3600 seconds and a plain-text message up to 512 characters.";
		else
		{
			ref GC_ManualResult manual;
			ref SCR_GameModeEndData data;
			if (GC_ManualResult.IsManual(result))
			{
				manual = new GC_ManualResult(result, faction);
				data = manual.Build(GC_LobbyManager.GetManager());
			}
			else
			{
				array<string> winners = {};
				if (result > 0 && result < 4)
					winners.Insert(faction);
				data = GC_MissionResult.Build(result, winners);
			}
			if (!data)
				outcome = "Choose a valid result and a current faction.";
			else
			{
				ClearAnnouncement();
				if (StartMissionEnding(data, message, false, seconds, "", manual))
					outcome = "Mission ending scheduled: " + m_sAnnouncement;
				else
					outcome = "Mission ending is unavailable.";
			}
		}
		GC_AdminActionLogger.Log(playerId, "mission-ending", faction + " result=" + result.ToString(), outcome);
		return outcome;
	}

	//------------------------------------------------------------------------------------------------
	//! Existing zone and timer actions share the same authority and pending ending.
	string Execute(int playerId, string action, string key, string title, int seconds, array<string> requestedFactions)
	{
		array<string> factions = {};
		if (requestedFactions)
			factions.Copy(requestedFactions);
		string result;
		if (!HasAccess(playerId))
			result = "Rejected: administrator access required.";
		else if (action == "status")
			return string.Empty;
		else if (action == "panic")
		{
			int disabled, ended;
			foreach (IEntity zone : m_aZones)
			{
				GC_AOLimitEntity ao = GC_AOLimitEntity.Cast(zone);
				GC_SetupZoneEntity setup = GC_SetupZoneEntity.Cast(zone);
				if (ao && ao.SetEnabled(false))
					disabled++;
				if (setup && setup.EndSetup())
					ended++;
			}
			ClearAnnouncement();
			UpdateAnnouncement();
			result = string.Format("Stopped all boundaries: %1 AOs disabled, %2 setups ended.", disabled, ended);
		}
		else if (action == "map-on" || action == "map-off")
		{
			GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
			controller.GC_SetBoundaryMap(action == "map-on");
			result = "Map visibility updated for you only.";
		}
		else if (action.StartsWith("ending-"))
		{
			if (!m_PendingEndData || key != m_iEndingRevision.ToString() || m_Mode.GetState() != SCR_EGameModeState.GAME)
				result = "Not applied: the pending ending changed. Refresh the timer.";
			else if (action == "ending-cancel")
			{
				ClearAnnouncement();
				UpdateAnnouncement();
				result = "Mission ending cancelled. The mission remains active.";
			}
			else if (action == "ending-force")
			{
				if (ForceMissionEnd())
					result = "Mission ended.";
				else
					result = "Mission could not end; the countdown was cancelled.";
			}
			else if ((action != "ending-set" && action != "ending-extend") || seconds < 1 || seconds > 3600)
				result = "Use 1-3600 seconds to set or extend the ending timer.";
			else
			{
				float remaining = GetRemaining();
				if (action == "ending-extend" && remaining + seconds > 3600)
					result = "Not applied: the ending timer cannot exceed 60 minutes.";
				else
				{
					float duration = seconds;
					if (action == "ending-extend")
						duration += remaining;
					GC_LobbyManager.GetManager().PublishEndingCountdown(m_sAnnouncement, duration, m_iEndingRevision);
					UpdateAnnouncement();
					result = "Mission ending timer updated.";
				}
			}
		}
		else if (m_PendingEndData && (action == "announce-stop" || action == "announce-start"))
			result = "A mission ending is pending. Use its Set time, Extend, Cancel ending or End now controls.";
		else if (action == "announce-stop")
		{
			ClearAnnouncement();
			UpdateAnnouncement();
			result = "Announcement timer stopped.";
		}
		else if (action == "announce-start")
		{
			title.TrimInPlace();
			bool valid = m_Mode.GetState() == SCR_EGameModeState.GAME && seconds >= 1 && seconds <= 3600
				&& !title.IsEmpty() && title.Length() <= 32 && !title.Contains("\n") && !title.Contains("\r")
				&& !title.Contains("<") && !title.Contains(">");
			foreach (string factionKey : factions)
				valid = valid && !factionKey.IsEmpty() && GetGame().GetFactionManager().GetFactionByKey(factionKey) != null;
			if (!valid)
				result = "Use 1-3600 seconds, a short heading (1-32 characters), and current factions during GAME.";
			else
			{
				m_sAnnouncement = title;
				m_aAnnouncementFactions.Copy(factions);
				m_fAnnouncementDeadline = GetGame().GetWorld().GetWorldTime() * 0.001 + seconds;
				UpdateAnnouncement();
				result = "Announcement started for " + FactionText(factions) + ".";
			}
		}
		else if (action == "extend" && (seconds < 1 || seconds > 3600))
			result = "Not applied: add between 1 and 3600 seconds.";
		else
		{
			IEntity target;
			foreach (IEntity candidate : m_aZones)
			{
				if (candidate && candidate.GetID().ToString() == key)
					target = candidate;
			}
			GC_AOLimitEntity ao = GC_AOLimitEntity.Cast(target);
			GC_SetupZoneEntity setup = GC_SetupZoneEntity.Cast(target);
			bool applied;
			if (ao && (action == "enable" || action == "disable"))
				applied = ao.SetEnabled(action == "enable");
			else if (setup && action == "end")
				applied = setup.EndSetup();
			else if (setup && action == "extend")
				applied = setup.ExtendSetup(seconds);
			if (applied)
			{
				result = Describe(target).Name + ": " + action + " applied.";
				if (action == "extend")
					result = Describe(target).Name + ": added " + seconds.ToString() + " seconds.";
			}
			else
				result = "Not applied: zone removed, invalid, ended, or action unavailable. Refresh the list.";
		}
		string context = key + " " + title + " " + FactionText(factions);
		if (action == "extend" || action == "ending-extend")
			context = key + " add " + seconds.ToString() + " seconds";
		else if (action == "ending-set")
			context = key + " set " + seconds.ToString() + " seconds";
		GC_AdminActionLogger.Log(playerId, "boundary-" + action, context, result);
		return result;
	}

	//------------------------------------------------------------------------------------------------
	protected float GetRemaining()
	{
		if (m_PendingEndData)
		{
			GC_LobbyManager manager = GC_LobbyManager.GetManager();
			if (manager)
				return manager.GetEndingRemaining();
			return 0;
		}
		return Math.Max(0, m_fAnnouncementDeadline - GetGame().GetWorld().GetWorldTime() * 0.001);
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateAnnouncement()
	{
		if (!Replication.IsServer() || !m_Mode || GC_LobbyGameMode.GetGameMode() != m_Mode)
			return;
		GetGame().GetCallqueue().Remove(UpdateAnnouncement);
		float seconds = GetRemaining();
		if (m_Mode.GetState() != SCR_EGameModeState.GAME)
			seconds = 0;
		else if (m_PendingEndData && seconds <= 0)
		{
			ForceMissionEnd();
			return;
		}
		if (seconds > 0)
			GetGame().GetCallqueue().CallLater(UpdateAnnouncement, Math.Max(1, Math.Ceil(seconds * 1000)));
		else
			ClearAnnouncement();

		// Ending countdowns replicate separately. Clear any previous targeted announcement once.
		bool active = seconds > 0 && !m_PendingEndData;
		if (!active && !m_bAnnouncing)
			return;
		m_bAnnouncing = active;
		array<int> players = {};
		GetGame().GetPlayerManager().GetPlayers(players);
		foreach (int playerId : players)
			RefreshAudience(playerId, true);
	}

	//------------------------------------------------------------------------------------------------
	void OnPhaseChanged()
	{
		if (m_Mode && m_Mode.GetState() != SCR_EGameModeState.GAME && (m_bAnnouncing || m_PendingEndData))
			UpdateAnnouncement();
	}

	//------------------------------------------------------------------------------------------------
	void RefreshAudience(int playerId, bool forceClear = false)
	{
		if (!Replication.IsServer() || (!m_bAnnouncing && !forceClear) || !m_Mode || GC_LobbyGameMode.GetGameMode() != m_Mode)
			return;
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
		if (!controller)
			return;
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		Faction faction;
		if (manager && !m_aAnnouncementFactions.IsEmpty())
			faction = manager.GetPlayerFaction(playerId);
		if (m_bAnnouncing && (m_aAnnouncementFactions.IsEmpty() || (faction && m_aAnnouncementFactions.Contains(faction.GetFactionKey()))))
			controller.GC_SendAnnouncement(m_sAnnouncement, GetRemaining());
		else
			controller.GC_SendAnnouncement("", 0);
	}

	//------------------------------------------------------------------------------------------------
	void AppendMap(int playerId, array<int> counts, array<int> colors, array<int> fills, array<bool> inverted, array<float> widths, array<vector> points, array<string> names)
	{
		if (!HasAccess(playerId))
			return;
		GC_LobbyPlayerController controller = GC_LobbyPlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
		if (!controller || !controller.GC_ShowBoundaryMap())
			return;
		foreach (IEntity zone : m_aZones)
		{
			if (!zone)
				continue;
			array<vector> polygon = {};
			GC_AOLimitEntity ao = GC_AOLimitEntity.Cast(zone);
			GC_SetupZoneEntity setup = GC_SetupZoneEntity.Cast(zone);
			if (ao)
				ao.GetMapPolygon(polygon);
			else if (setup)
				setup.GetBoundaryPolygon(polygon);
			if (polygon.Count() < 3)
				continue;
			GC_BoundaryAdminRow row = Describe(zone);
			int color = 0xFFFFB347;
			if (ao)
				color = 0xFF60BFFF;
			if (!row.Enabled)
				color = 0xFF999999;
			counts.Insert(polygon.Count());
			colors.Insert(color);
			fills.Insert(0);
			inverted.Insert(false);
			widths.Insert(3);
			points.InsertAll(polygon);
			string label = row.Name;
			if (!label.StartsWith(row.Kind + " "))
				label = row.Kind + ": " + label;
			names.Insert(label + " (" + row.State + ")");
		}
	}
}
