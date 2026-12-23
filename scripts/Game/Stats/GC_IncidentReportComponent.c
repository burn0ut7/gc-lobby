//! One player's kills of teammates and civilians.
class GC_IncidentEntry
{
	string m_sName;
	string m_sFaction;
	int m_iTeamKills;
	int m_iCivilians;
	int m_iAITeammates;
	int m_iAICivilians;
	ref array<string> m_aVictims = {};
	ref array<int> m_aVictimCounts = {};

	//------------------------------------------------------------------------------------------------
	void AddVictim(string name)
	{
		int index = m_aVictims.Find(name);
		if (index < 0)
		{
			m_aVictims.Insert(name);
			m_aVictimCounts.Insert(1);
			return;
		}
		m_aVictimCounts[index] = m_aVictimCounts[index] + 1;
	}

	//------------------------------------------------------------------------------------------------
	//! Names players and only counts AI, for example "Smith x2, Jones, 3 AI teammates".
	string VictimText(int limit)
	{
		array<string> parts = {};
		int unnamed;
		foreach (int i, string name : m_aVictims)
		{
			if (i >= limit)
			{
				unnamed++;
				continue;
			}
			if (m_aVictimCounts[i] > 1)
				name += " x" + m_aVictimCounts[i].ToString();
			parts.Insert(name);
		}
		if (unnamed == 1)
			parts.Insert("1 more player");
		else if (unnamed > 1)
			parts.Insert(string.Format("%1 more players", unnamed));
		if (m_iAITeammates == 1)
			parts.Insert("1 AI teammate");
		else if (m_iAITeammates > 1)
			parts.Insert(string.Format("%1 AI teammates", m_iAITeammates));
		if (m_iAICivilians == 1)
			parts.Insert("1 AI civilian");
		else if (m_iAICivilians > 1)
			parts.Insert(string.Format("%1 AI civilians", m_iAICivilians));

		string text;
		foreach (int j, string part : parts)
		{
			if (j > 0)
				text += ", ";
			text += part;
		}
		return text;
	}
}

[ComponentEditorProps(category: "GC Lobby/Mission", description: "Optional debrief page. Lists the players who killed teammates or civilians.")]
class GC_IncidentReportComponentClass : SCR_BaseGameModeComponentClass
{
}

//! Opt-in: the debrief has no incident page unless a mission adds this to its GC_LobbyGameMode.
//! The server tallies Lobby's recorded deaths during Match; clients read the result through the debrief reports.
class GC_IncidentReportComponent : SCR_BaseGameModeComponent
{
	[Attribute("Incident report", UIWidgets.EditBox, "Name of the debrief page.")]
	protected string m_sTitle;

	[Attribute("CIV", UIWidgets.EditBox, "Faction whose members count as civilians.")]
	protected FactionKey m_sCivilianFaction;

	protected ref map<string, ref GC_IncidentEntry> m_mEntries = new map<string, ref GC_IncidentEntry>();
	protected ref array<GC_IncidentEntry> m_aRanked;
	protected GC_SessionLogComponent m_Logs;

	protected static const int MAX_VICTIMS = 12;
	protected static const int NAME_LENGTH = 40;
	protected static const int PAGE_PAYLOAD = 3200;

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
		return m_sTitle;
	}

	//------------------------------------------------------------------------------------------------
	override void OnWorldPostProcess(World world)
	{
		super.OnWorldPostProcess(world);
		if (SCR_Global.IsEditMode() || !Replication.IsServer() || GetInstance() != this)
			return;
		// Null when the server has turned statistics off.
		m_Logs = GC_SessionLogComponent.GetInstance();
		if (m_Logs)
			m_Logs.m_OnDeathRecorded.Insert(OnDeathRecorded);
	}

	//------------------------------------------------------------------------------------------------
	//! Lobby has already settled who gets the credit, including bleeding out and disconnected attackers.
	protected void OnDeathRecorded(GC_SessionEvent death)
	{
		if (!death || m_pGameMode.GetState() != SCR_EGameModeState.GAME)
			return;
		if (death.m_sActorKind != "player" || death.m_sActor.IsEmpty() || death.m_sActor == death.m_sTarget)
			return;
		string killerFaction = death.m_sActorFaction;
		// The killer's body can be gone, for example when a grenade outlives its thrower.
		if (killerFaction.IsEmpty() && death.m_LastDamage && death.m_LastDamage.m_sActor == death.m_sActor)
			killerFaction = death.m_LastDamage.m_sActorFaction;
		if (killerFaction.IsEmpty() || death.m_sTargetFaction.IsEmpty())
			return;
		bool civilian = death.m_sTargetFaction == m_sCivilianFaction;
		// Civilian players fighting each other are not listed; mission rules can allow it.
		if (killerFaction == m_sCivilianFaction || (!civilian && killerFaction != death.m_sTargetFaction))
			return;

		GC_IncidentEntry entry = m_mEntries.Get(death.m_sActor);
		if (!entry)
		{
			entry = new GC_IncidentEntry();
			m_mEntries.Set(death.m_sActor, entry);
		}
		entry.m_sFaction = killerFaction;
		if (!death.m_sActorName.IsEmpty())
			entry.m_sName = GC_DebriefText.Short(death.m_sActorName, NAME_LENGTH);

		bool named = death.m_sTargetKind == "player" && !death.m_sTargetName.IsEmpty();
		string victim = GC_DebriefText.Short(death.m_sTargetName, NAME_LENGTH);
		if (civilian)
		{
			entry.m_iCivilians++;
			if (named)
				entry.AddVictim(victim + " (civilian)");
			else
				entry.m_iAICivilians++;
			return;
		}
		entry.m_iTeamKills++;
		if (named)
			entry.AddVictim(victim);
		else
			entry.m_iAITeammates++;
	}

	//------------------------------------------------------------------------------------------------
	//! Five fields per player: name, faction, team kills, civilians killed and victims.
	void ReadIncidents(int cursor, notnull array<string> rows, out int next, out string status)
	{
		next = -1;
		status = string.Empty;
		if (!m_Logs)
		{
			status = "Unavailable";
			return;
		}
		// Match is over, so the order can no longer change.
		if (!m_aRanked)
			m_aRanked = Rank();
		int payload;
		for (int i = cursor; i < m_aRanked.Count(); i++)
		{
			GC_IncidentEntry entry = m_aRanked[i];
			string victims = entry.VictimText(MAX_VICTIMS);
			int size = entry.m_sName.Length() + entry.m_sFaction.Length() + victims.Length() + 60;
			if (i > cursor && payload + size > PAGE_PAYLOAD)
			{
				next = i;
				return;
			}
			payload += size;
			rows.Insert(entry.m_sName);
			rows.Insert(entry.m_sFaction);
			rows.Insert(entry.m_iTeamKills.ToString());
			rows.Insert(entry.m_iCivilians.ToString());
			rows.Insert(victims);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Most kills first.
	protected array<GC_IncidentEntry> Rank()
	{
		array<GC_IncidentEntry> ranked = {};
		foreach (string identity, GC_IncidentEntry entry : m_mEntries)
		{
			int total = entry.m_iTeamKills + entry.m_iCivilians;
			int index;
			while (index < ranked.Count() && ranked[index].m_iTeamKills + ranked[index].m_iCivilians >= total)
				index++;
			if (index == ranked.Count())
				ranked.Insert(entry);
			else
				ranked.InsertAt(entry, index);
		}
		return ranked;
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		if (m_Logs)
			m_Logs.m_OnDeathRecorded.Remove(OnDeathRecorded);
		super.OnDelete(owner);
	}
}
