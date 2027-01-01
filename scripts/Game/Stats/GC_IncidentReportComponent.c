//! One row per pair of human players. Repeated hits share a row.
class GC_IncidentEntry
{
	string m_sActor;
	string m_sName;
	string m_sFaction;
	string m_sVictim;
	int m_iTeamKills;
	int m_iCivilians;
	int m_iUntreated;
	float m_fDamage;

	//------------------------------------------------------------------------------------------------
	bool Before(GC_IncidentEntry other)
	{
		int kills = m_iTeamKills + m_iCivilians;
		int theirKills = other.m_iTeamKills + other.m_iCivilians;
		if (kills != theirKills)
			return kills > theirKills;
		if (m_iUntreated != other.m_iUntreated)
			return m_iUntreated > other.m_iUntreated;
		return m_fDamage > other.m_fDamage;
	}
}

[ComponentEditorProps(category: "GC Lobby/Mission", description: "Debrief player-to-player team kills, friendly damage, untreated casualties and civilian deaths.")]
class GC_IncidentReportComponentClass : SCR_BaseGameModeComponentClass
{
}

//! Match-only evidence included in the shared POSTGAME snapshot.
class GC_IncidentReportComponent : SCR_BaseGameModeComponent
{
	[Attribute("", UIWidgets.EditBox, "Custom page title. Leave empty for Shame.")]
	protected string m_sTitle;

	[Attribute("CIV", UIWidgets.EditBox, "Faction whose human players count as civilians. Leave empty to omit civilian deaths.")]
	protected FactionKey m_sCivilianFaction;

	protected ref map<string, ref GC_IncidentEntry> m_mEntries = new map<string, ref GC_IncidentEntry>();
	protected ref map<string, ref GC_UntreatedCasualty> m_mPatients = new map<string, ref GC_UntreatedCasualty>();
	protected GC_SessionLogComponent m_Logs;

	//------------------------------------------------------------------------------------------------
	static GC_IncidentReportComponent GetInstance()
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!mode)
			return null;
		return GC_IncidentReportComponent.Cast(mode.FindComponent(GC_IncidentReportComponent));
	}

	//------------------------------------------------------------------------------------------------
	string GetTitle()
	{
		if (m_sTitle.IsEmpty())
			return "#GC-Report_Shame";
		return m_sTitle;
	}

	//------------------------------------------------------------------------------------------------
	override void OnWorldPostProcess(World world)
	{
		super.OnWorldPostProcess(world);
		if (SCR_Global.IsEditMode() || !Replication.IsServer() || GetInstance() != this)
			return;
		m_Logs = GC_SessionLogComponent.GetInstance();
		if (m_Logs)
			m_Logs.m_OnDeathRecorded.Insert(OnDeathRecorded);
	}

	//------------------------------------------------------------------------------------------------
	protected bool PlayerPair(GC_SessionEvent incident)
	{
		return incident.m_sActorKind == "player" && incident.m_sTargetKind == "player"
			&& !incident.m_sActor.IsEmpty() && !incident.m_sTarget.IsEmpty() && incident.m_sActor != incident.m_sTarget;
	}

	//------------------------------------------------------------------------------------------------
	protected GC_IncidentEntry Entry(string actor, string name, string faction, GC_SessionEvent incident)
	{
		string key = actor + "\n" + faction + "\n" + incident.m_sTarget;
		GC_IncidentEntry entry = m_mEntries.Get(key);
		if (!entry)
		{
			entry = new GC_IncidentEntry();
			entry.m_sActor = actor;
			entry.m_sFaction = faction;
			entry.m_sVictim = GC_DebriefText.Short(incident.m_sTargetName, 40);
			m_mEntries.Set(key, entry);
		}
		if (!name.IsEmpty())
			entry.m_sName = GC_DebriefText.Short(name, 40);
		return entry;
	}

	//------------------------------------------------------------------------------------------------
	void Down(IEntity victim)
	{
		int id = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(victim);
		SCR_ChimeraCharacter patient = SCR_ChimeraCharacter.Cast(victim);
		if (!m_Logs || !patient || id <= 0 || patient.FindComponent(GC_LobbySpectatorBodyComponent))
			return;
		m_mPatients.Set(victim.GetID().ToString(), new GC_UntreatedCasualty(patient, id));
	}

	//------------------------------------------------------------------------------------------------
	void Cancel(IEntity victim)
	{
		if (victim && !m_mPatients.IsEmpty())
			m_mPatients.Remove(victim.GetID().ToString());
	}

	//------------------------------------------------------------------------------------------------
	//! ForceDeath can clear the bleeding state. Verify the existing watch before it runs.
	void CheckBeforeRespawn(IEntity victim, float now)
	{
		GC_UntreatedCasualty patient = m_mPatients.Get(victim.GetID().ToString());
		if (patient && !patient.Sample(now))
			Cancel(victim);
	}

	//------------------------------------------------------------------------------------------------
	void Sample(float now)
	{
		for (int i = m_mPatients.Count() - 1; i >= 0; i--)
		{
			if (!m_mPatients.GetElement(i).Sample(now))
				m_mPatients.Remove(m_mPatients.GetKey(i));
		}
	}

	//------------------------------------------------------------------------------------------------
	//! RecordImpact already excludes self damage from friendly credit, bleeding ticks and forced deaths.
	void Impact(GC_SessionEvent hit, bool friendly)
	{
		GC_UntreatedCasualty patient = m_mPatients.Get(hit.m_sTargetEntity);
		if (patient && patient.m_iDownFrame != GetGame().GetWorld().GetFrameNumber())
			m_mPatients.Remove(hit.m_sTargetEntity);
		if (!friendly || !PlayerPair(hit) || hit.m_sActorFaction.IsEmpty() || hit.m_sTargetFaction.IsEmpty())
			return;
		GC_IncidentEntry row = Entry(hit.m_sActor, hit.m_sActorName, hit.m_sActorFaction, hit);
		row.m_fDamage += hit.m_fDamage;
	}

	//------------------------------------------------------------------------------------------------
	void LeftUntreated(GC_StatsPlayer player, string faction, GC_SessionEvent death)
	{
		GC_IncidentEntry row = Entry(player.m_sIdentity, player.m_sName, faction, death);
		row.m_iUntreated++;
	}

	//------------------------------------------------------------------------------------------------
	//! Lobby has settled kill credit. Resolve aid independently of the credited attacker.
	protected void OnDeathRecorded(GC_SessionEvent death)
	{
		if (!death || !Replication.IsServer() || GetInstance() != this || m_pGameMode.GetState() != SCR_EGameModeState.GAME)
			return;
		GC_UntreatedCasualty patient = m_mPatients.Get(death.m_sTargetEntity);
		if (patient)
		{
			GC_MissionStatsComponent stats = GC_MissionStatsComponent.GetInstance();
			if (stats && stats.InMatch())
				patient.Resolve(this, death, stats);
			m_mPatients.Remove(death.m_sTargetEntity);
		}
		if (!PlayerPair(death))
			return;
		string faction = death.m_sActorFaction;
		if (faction.IsEmpty() && death.m_LastDamage && death.m_LastDamage.m_sActor == death.m_sActor)
			faction = death.m_LastDamage.m_sActorFaction;
		if (faction.IsEmpty() || death.m_sTargetFaction.IsEmpty())
			return;
		bool civilian = death.m_sTargetFaction == m_sCivilianFaction && faction != m_sCivilianFaction;
		if (!civilian && !IsTeamKill(death, faction))
			return;
		GC_IncidentEntry row = Entry(death.m_sActor, death.m_sActorName, faction, death);
		if (civilian)
			row.m_iCivilians++;
		else
			row.m_iTeamKills++;
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsTeamKill(GC_SessionEvent death, string faction)
	{
		if (faction == death.m_sTargetFaction || (death.m_iRelation & SCR_ECharacterDeathStatusRelations.KILLED_BY_FRIENDLY_PLAYER))
			return true;

		// Delayed credit follows the alliance at the hit, even if the attacker has since switched sides.
		if (death.m_sCreditSource == "lastDamage" && death.m_LastDamage)
			return death.m_LastDamage.m_bFriendly;

		FactionManager factions = GetGame().GetFactionManager();
		Faction source = factions.GetFactionByKey(faction);
		Faction target = factions.GetFactionByKey(death.m_sTargetFaction);
		return source && target && source.IsFactionFriendly(target);
	}

	//------------------------------------------------------------------------------------------------
	//! Only display names and sealed player ordinals leave the server.
	string AppendIncidents(GC_DebriefStream stream, GC_MissionStatsComponent stats)
	{
		if (!Replication.IsServer() || GetInstance() != this || !m_Logs || GC_MissionStatsComponent.GetReportSource() != stats)
			return "#GC-Report_NoStats";
		array<GC_IncidentEntry> ranked = Rank();
		foreach (GC_IncidentEntry entry : ranked)
		{
			string amount = (Math.Round(entry.m_fDamage * 10) * 0.1).ToString();
			if (entry.m_fDamage > 0 && entry.m_fDamage < 0.1)
				amount = "<0.1";
			string subject;
			int ordinal = stats.ReportOrdinal(entry.m_sActor);
			if (ordinal >= 0)
				subject = ordinal.ToString();
			stream.Add(string.Join("\n", {"I", entry.m_sName, GC_DebriefText.Short(entry.m_sFaction), entry.m_sVictim,
				entry.m_iTeamKills.ToString(), amount, entry.m_iUntreated.ToString(), entry.m_iCivilians.ToString(), subject}, false));
		}
		if (!stats.IsHistoryComplete())
			return "#GC-Report_Partial";
		return "";
	}

	//------------------------------------------------------------------------------------------------
	protected array<GC_IncidentEntry> Rank()
	{
		array<GC_IncidentEntry> ranked = {};
		foreach (string key, GC_IncidentEntry entry : m_mEntries)
		{
			int low;
			int high = ranked.Count();
			while (low < high)
			{
				int mid = (low + high) / 2;
				if (entry.Before(ranked[mid]))
					high = mid;
				else
					low = mid + 1;
			}
			if (low == ranked.Count())
				ranked.Insert(entry);
			else
				ranked.InsertAt(entry, low);
		}
		return ranked;
	}

	//------------------------------------------------------------------------------------------------
	override void OnGameModeEnd(SCR_GameModeEndData data)
	{
		m_mPatients.Clear();
		super.OnGameModeEnd(data);
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		if (m_Logs)
			m_Logs.m_OnDeathRecorded.Remove(OnDeathRecorded);
		super.OnDelete(owner);
	}
}
