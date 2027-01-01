//! The same GAME-only counters feed the selected player's card and their faction.
class GC_DebriefTotals
{
	int m_iProjectiles;
	int m_iPlayerKills;
	int m_iAIKills;
	int m_iAssists;
	int m_iGrenades;
	int m_iAid;
	int m_iHeadshots;
	int m_iLongest;
	int m_iStreak;
	int m_iUnconsciousAid;
	int m_iCasualtiesLoaded;
	int m_iVehiclesRepaired;
	int m_iExplosives;

	//------------------------------------------------------------------------------------------------
	void Add(GC_StatsAssignment assignment)
	{
		GC_StatsService service = assignment.m_Service;
		m_iPlayerKills += service.m_iEnemyPlayerKills;
		m_iAIKills += service.m_iEnemyAIKills;
		m_iProjectiles += assignment.m_iProjectiles;
		m_iAssists += service.m_iKillAssists + service.m_iAIKillAssists;
		m_iGrenades += service.m_iFragThrows + service.m_iSmokeThrows;
		m_iAid += service.m_iFriendlyBandages + service.m_iFriendlyTourniquets + service.m_iFriendlySaline + service.m_iFriendlyMorphine;
		m_iHeadshots += service.m_iHeadshotKills;
		m_iLongest = Math.Max(m_iLongest, Math.Round(Math.Max(service.m_fLongestPlayerKillMetres, service.m_fLongestAIKillMetres)));
		m_iStreak = Math.Max(m_iStreak, service.m_iLongestKillStreak);
		m_iUnconsciousAid += service.m_iUnconsciousTreatments;
		m_iCasualtiesLoaded += service.m_iCasualtiesLoaded;
		m_iVehiclesRepaired += service.m_iVehiclesRepaired;
		m_iExplosives += service.m_iMinesPlaced + service.m_iChargesPlaced;
	}

	//------------------------------------------------------------------------------------------------
	int Kills()
	{
		return m_iPlayerKills + m_iAIKills;
	}

	//------------------------------------------------------------------------------------------------
	string Encode(string key)
	{
		array<string> fields = {"A", key, m_iProjectiles.ToString(), m_iPlayerKills.ToString(), m_iAIKills.ToString(),
			m_iAssists.ToString(), m_iGrenades.ToString(), m_iAid.ToString(), m_iHeadshots.ToString(), m_iLongest.ToString(),
			m_iStreak.ToString(), m_iUnconsciousAid.ToString(), m_iCasualtiesLoaded.ToString(),
			m_iVehiclesRepaired.ToString(), m_iExplosives.ToString()};
		return string.Join("\n", fields, false);
	}

	//------------------------------------------------------------------------------------------------
	static GC_DebriefTotals Decode(array<string> fields)
	{
		if (fields.Count() != 15)
			return null;
		GC_DebriefTotals totals = new GC_DebriefTotals();
		totals.m_iProjectiles = fields[2].ToInt();
		totals.m_iPlayerKills = fields[3].ToInt();
		totals.m_iAIKills = fields[4].ToInt();
		totals.m_iAssists = fields[5].ToInt();
		totals.m_iGrenades = fields[6].ToInt();
		totals.m_iAid = fields[7].ToInt();
		totals.m_iHeadshots = fields[8].ToInt();
		totals.m_iLongest = fields[9].ToInt();
		totals.m_iStreak = fields[10].ToInt();
		totals.m_iUnconsciousAid = fields[11].ToInt();
		totals.m_iCasualtiesLoaded = fields[12].ToInt();
		totals.m_iVehiclesRepaired = fields[13].ToInt();
		totals.m_iExplosives = fields[14].ToInt();
		return totals;
	}
}

//! Immutable, bounded presentation summaries built once at mission end.
class GC_StatsDebrief
{
	protected ref GC_StatsCounters m_Counters = new GC_StatsCounters();
	protected ref map<string, int> m_mAmmo = new map<string, int>();
	protected ref map<string, int> m_mMatchAmmo;
	protected ref GC_DebriefTotals m_Match = new GC_DebriefTotals();
	protected ref set<string> m_Participants = new set<string>();
	protected string m_sSummary;
	protected string m_sAmmunition;
	protected string m_sPlayerName;
	protected string m_sFactions;
	protected string m_sCard;
	protected string m_sDetails;
	protected ref GC_DebriefHighlight m_Highlight;

	//------------------------------------------------------------------------------------------------
	static bool HasParticipation(GC_StatsPlayer player)
	{
		if (!player.m_aRoles.IsEmpty() || player.m_iShots || player.m_iGrenades || player.m_iDeaths
			|| player.m_iKills || player.m_iAIKills || player.m_iTeamKills || player.m_iBandagesOthers)
			return true;
		foreach (GC_StatsAssignment assignment : player.m_aAssignments)
		{
			if (assignment.m_iSlotId >= 0 || !assignment.m_sFaction.IsEmpty() || assignment.m_Service.m_fAliveSeconds > 0)
				return true;
		}
		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! Only the selected player receives a full breakdown. The roster stays compact.
	void BuildCard(GC_StatsPlayer player, GC_SessionLogComponent events)
	{
		int deaths, downs;
		float alive, unconscious, sprint, riding;
		foreach (GC_StatsAssignment assignment : player.m_aAssignments)
		{
			GC_StatsService service = assignment.m_Service;
			m_Match.Add(assignment);
			deaths += service.m_iMatchDeaths;
			alive += service.m_fAliveSeconds;
			downs += service.m_iIncapacitations;
			unconscious += service.m_fUnconsciousSeconds;
			sprint += service.m_fSprintMetres;
			riding += service.m_fDriverSeconds + service.m_fPilotSeconds + service.m_fGunnerSeconds + service.m_fPassengerSeconds;
		}
		m_sCard = string.Format("%1\n%2\n%3\n%4\n%5\n%6\n%7", m_Match.m_iPlayerKills, m_Match.m_iAIKills, m_Match.m_iAssists, deaths, Math.Floor(alive), m_Match.m_iAid, m_Match.m_iProjectiles);
		m_sDetails = string.Format("\n%1\n%2\n%3\n%4", m_Match.m_iHeadshots, m_Match.m_iLongest, m_Match.m_iStreak, m_Match.m_iGrenades);
		m_sDetails += string.Format("\n%1\n%2\n%3\n%4", m_Match.m_iUnconsciousAid, m_Match.m_iCasualtiesLoaded, m_Match.m_iVehiclesRepaired, m_Match.m_iExplosives);
		m_sDetails += string.Format("\n%1\n%2\n%3\n%4", downs, Math.Floor(unconscious), Math.Round(sprint), Math.Floor(riding));
		m_Highlight = new GC_DebriefHighlight();
		if (events && m_Match.Kills() > 1)
			events.FindDebriefRun(player.m_sIdentity, m_Highlight);
		// One observation per person. A support contribution can take the spot ahead of a long shot.
		if (m_Match.m_iAid >= 3)
			m_Highlight.Consider("#GC-Report_AidMoment", m_Match.m_iAid, 0, 3);
		if (m_Match.m_iVehiclesRepaired >= 2)
			m_Highlight.Consider("#GC-Report_RepairMoment", m_Match.m_iVehiclesRepaired, 0, 3);
		if (m_Match.m_iAssists >= 3)
			m_Highlight.Consider("#GC-Report_AssistMoment", m_Match.m_iAssists, 0, 2);
		if (m_Match.m_iLongest >= 100)
			m_Highlight.Consider("#GC-Report_RangeMoment", m_Match.m_iLongest, 0, 1);
	}

	//------------------------------------------------------------------------------------------------
	string GetCard()
	{
		return m_sCard;
	}

	//------------------------------------------------------------------------------------------------
	string GetDetails()
	{
		return m_sCard + m_sDetails;
	}

	//------------------------------------------------------------------------------------------------
	GC_DebriefHighlight GetHighlight()
	{
		return m_Highlight;
	}

	//------------------------------------------------------------------------------------------------
	void AddAssignment(GC_StatsAssignment assignment, string identity, bool includeCounters, bool includeParticipant = true)
	{
		if (includeCounters)
		{
			m_Counters.Add(assignment);
			m_Match.Add(assignment);
		}
		if (includeParticipant)
			m_Participants.Insert(identity);
		if (!assignment.m_sFaction.IsEmpty())
			m_sFactions = GC_DebriefText.Short(assignment.m_sFaction);
		foreach (GC_StatsAmmo ammo : assignment.m_aAmmo)
			m_mAmmo.Set(ammo.m_sProjectile, m_mAmmo.Get(ammo.m_sProjectile) + ammo.m_iRounds);
		if (!includeCounters || !assignment.m_mProjectiles)
			return;
		if (!m_mMatchAmmo)
			m_mMatchAmmo = new map<string, int>();
		foreach (string type, int amount : assignment.m_mProjectiles)
			m_mMatchAmmo.Set(type, m_mMatchAmmo.Get(type) + amount);
	}

	//------------------------------------------------------------------------------------------------
	//! Separate type records let the existing page budget split a long list at any round.
	void AppendFaction(string key, array<string> rows)
	{
		rows.Insert(m_Match.Encode(key));
		if (!m_mMatchAmmo)
			return;
		foreach (string projectile, int count : m_mMatchAmmo)
			rows.Insert(string.Join("\n", {"P", key, count.ToString(), AmmoName(projectile)}, false));
	}

	//------------------------------------------------------------------------------------------------
	protected string AmmoName(string type)
	{
		array<string> parts = {};
		type.Split("/", parts, false);
		if (parts.IsEmpty() || type.IsEmpty())
			return "#GC-Report_UnknownProjectile";
		string label = parts[parts.Count() - 1];
		label.Replace(".et", "");
		label.Replace("Bullet_", "");
		label.Replace("Projectile_", "");
		label.Replace("Ammo_", "");
		label.Replace("_", " ");
		// Expand the compact calibre prefixes used by Reforger projectile resource names.
		label.Replace("556x45", "5.56×45");
		label.Replace("545x39", "5.45×39");
		label.Replace("762x", "7.62×");
		label.Replace("127x", "12.7×");
		label.Replace("145x114", "14.5×114");
		label.Replace("9x19", "9×19");
		return GC_DebriefText.Short(label);
	}

	//------------------------------------------------------------------------------------------------
	void UsePersonalCounters(GC_StatsPlayer player)
	{
		m_Counters.Add(player);
		m_Participants.Insert(player.m_sIdentity);
		m_sPlayerName = GC_DebriefText.Short(player.m_sName);
		m_Counters.m_iCommanderMissions = player.m_iCommanderMissions;
		m_Counters.m_iLeaderMissions = player.m_iLeaderMissions;
	}

	//------------------------------------------------------------------------------------------------
	void Seal(bool personal)
	{
		m_sSummary = FormatTime(m_Counters.m_fPlaySeconds);
		m_sSummary += "\n" + m_Counters.m_iShots.ToString();
		m_sSummary += "\n" + m_Counters.m_iGrenades.ToString();
		m_sSummary += "\n" + m_Counters.m_iBandagesOthers.ToString();
		m_sSummary += "\n" + m_Counters.m_iKills.ToString();
		m_sSummary += "\n" + m_Counters.m_iAIKills.ToString();
		m_sSummary += "\n" + m_Counters.m_iTeamKills.ToString();
		m_sSummary += "\n" + m_Counters.m_iDeaths.ToString();
		m_sSummary += "\n" + m_Counters.m_iDeathsByPlayers.ToString();
		m_sSummary += "\n" + m_Counters.m_iDeathsByAI.ToString();
		int otherDeaths = m_Counters.m_iDeaths - m_Counters.m_iDeathsByPlayers - m_Counters.m_iDeathsByAI;
		m_sSummary += "\n" + otherDeaths.ToString();
		m_sSummary += string.Format("\n%1 m", Math.Round(m_Counters.m_fWalkMetres));
		m_sSummary += string.Format("\n%1 m / %2 m", Math.Round(m_Counters.m_fDriveMetres), Math.Round(m_Counters.m_fPilotMetres));
		m_sSummary += "\n" + FormatTime(m_Counters.m_fRadioSecondsReported);
		string last = m_Participants.Count().ToString();
		if (personal)
		{
			last = "None";
			if (m_Counters.m_iCommanderMissions > 0)
				last = "CO";
			if (m_Counters.m_iLeaderMissions > 0)
			{
				if (last == "None")
					last = "Squad leader";
				else
					last += " / Squad leader";
			}
		}
		m_sSummary += "\n" + last;
		array<string> types = {};
		foreach (string projectile, int rounds : m_mAmmo)
			types.Insert(projectile);
		types.Sort();
		int displayed;
		foreach (string type : types)
		{
			if (displayed >= 32)
				break;
			m_sAmmunition += string.Format("%1: %2\n", AmmoName(type), m_mAmmo.Get(type));
			displayed++;
		}
		if (types.Count() > displayed)
			m_sAmmunition += string.Format("%1 more ammunition types", types.Count() - displayed);
		if (m_sAmmunition.IsEmpty())
			m_sAmmunition = "No ammunition fired.";
		// No identities or mutable collections are retained in the presentation cache.
		m_Participants.Clear();
		m_mAmmo.Clear();
		m_mMatchAmmo = null;
	}

	//------------------------------------------------------------------------------------------------
	string GetSummary()
	{
		return m_sSummary;
	}

	//------------------------------------------------------------------------------------------------
	string GetAmmunition()
	{
		return m_sAmmunition;
	}

	string GetPlayerName()
	{
		return m_sPlayerName;
	}

	string GetFactions()
	{
		return m_sFactions;
	}

	//------------------------------------------------------------------------------------------------
	protected string FormatTime(float seconds)
	{
		int whole = Math.Floor(seconds);
		return string.Format("%1m %2s", whole / 60, whole % 60);
	}
}

//! A single short, localizable fact, never a ranking or a win condition.
class GC_DebriefHighlight
{
	protected string m_sLabel;
	protected int m_iAmount;
	protected int m_iSeconds;
	protected int m_iPriority;

	//------------------------------------------------------------------------------------------------
	void Consider(string label, int amount, int seconds, int priority)
	{
		if (priority < m_iPriority || (priority == m_iPriority && (amount < m_iAmount || (amount == m_iAmount && seconds >= m_iSeconds))))
			return;
		m_sLabel = label;
		m_iAmount = amount;
		m_iSeconds = seconds;
		m_iPriority = priority;
	}

	//------------------------------------------------------------------------------------------------
	string Encode()
	{
		if (m_sLabel.IsEmpty())
			return "";
		return string.Join("\n", {m_sLabel, m_iAmount.ToString(), m_iSeconds.ToString()}, false);
	}

	//------------------------------------------------------------------------------------------------
	static string Present(string wire)
	{
		array<string> fields = {};
		wire.Split("\n", fields, false);
		if (fields.Count() != 3)
			return "";
		return string.Format(WidgetManager.Translate(fields[0]), fields[1], fields[2]);
	}
}
