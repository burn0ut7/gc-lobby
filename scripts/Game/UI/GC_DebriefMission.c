//! Client-side projection of the sealed report. Keep the tagged wire format out of widget handlers.
class GC_DebriefAmmo
{
	string m_sName;
	int m_iRounds;

	void GC_DebriefAmmo(string name, int rounds)
	{
		m_sName = name;
		m_iRounds = rounds;
	}
}

class GC_DebriefSide
{
	string m_sKey;
	GC_EOutcome m_eOutcome;
	GC_EOutcomeModifier m_eModifier;
	string m_sBasis;
	int m_iCompleted;
	int m_iObjectives;
	int m_iLost;
	int m_iStarting;
	GC_ELossBasis m_ePopulation;
	int m_iPlayerDeaths;
	int m_iAIDeaths;
	ref GC_DebriefTotals m_Match;
	int m_iPlayers;
	int m_iAI;
	ref array<ref GC_DebriefAmmo> m_aAmmunition = {};

	//------------------------------------------------------------------------------------------------
	void GC_DebriefSide(array<string> fields)
	{
		m_sKey = fields[1];
		m_eOutcome = fields[2].ToInt();
		m_eModifier = fields[3].ToInt();
		m_sBasis = fields[4];
		m_iCompleted = fields[5].ToInt();
		m_iObjectives = fields[6].ToInt();
		m_iLost = fields[7].ToInt();
		m_iStarting = fields[8].ToInt();
		m_ePopulation = fields[9].ToInt();
		m_iPlayerDeaths = fields[10].ToInt();
		m_iAIDeaths = fields[11].ToInt();
		m_iPlayers = fields[12].ToInt();
		m_iAI = fields[13].ToInt();
	}

	//------------------------------------------------------------------------------------------------
	string Verdict()
	{
		if (m_eOutcome == GC_EOutcome.VICTORY)
		{
			if (m_eModifier == GC_EOutcomeModifier.PYRRHIC)
				return "#GC-Report_PyrrhicVictory";
			if (m_eModifier == GC_EOutcomeModifier.MAJOR)
				return "#GC-Report_MajorVictory";
			return "#GC-Report_Victory";
		}
		if (m_eOutcome == GC_EOutcome.DEFEAT)
		{
			if (m_eModifier == GC_EOutcomeModifier.PYRRHIC)
				return "#GC-Report_PyrrhicDefeat";
			if (m_eModifier == GC_EOutcomeModifier.MAJOR)
				return "#GC-Report_MajorDefeat";
			return "#GC-Report_Defeat";
		}
		if (m_eOutcome == GC_EOutcome.DRAW)
		{
			if (m_eModifier == GC_EOutcomeModifier.COSTLY)
				return "#GC-Report_CostlyDraw";
			return "#GC-Report_Draw";
		}
		return "—";
	}

	//------------------------------------------------------------------------------------------------
	bool HasSummary()
	{
		return m_eOutcome != GC_EOutcome.UNDECIDED || m_iStarting > 0 || m_iObjectives > 0 || (m_Match && (m_Match.m_iProjectiles > 0 || m_Match.Kills() > 0)) || m_iPlayers > 0 || m_iAI > 0 || m_iPlayerDeaths > 0 || m_iAIDeaths > 0;
	}

	//------------------------------------------------------------------------------------------------
	bool IsAIOnly()
	{
		return m_iPlayers == 0 && m_iAI > 0;
	}

	//------------------------------------------------------------------------------------------------
	void AddProjectile(string name, int count)
	{
		// Maintain a stable most-used-first list across page boundaries.
		int low;
		int high = m_aAmmunition.Count();
		while (low < high)
		{
			int mid = (low + high) / 2;
			GC_DebriefAmmo current = m_aAmmunition[mid];
			if (current.m_iRounds > count || (current.m_iRounds == count && current.m_sName.Compare(name) <= 0))
				low = mid + 1;
			else
				high = mid;
		}
		GC_DebriefAmmo type = new GC_DebriefAmmo(name, count);
		if (low == m_aAmmunition.Count())
			m_aAmmunition.Insert(type);
		else
			m_aAmmunition.InsertAt(type, low);
	}

	//------------------------------------------------------------------------------------------------
	string Losses()
	{
		if (m_iStarting <= 0)
			return "";
		string unit = "#GC-Report_PlayersLost";
		if (m_ePopulation == GC_ELossBasis.AI)
			unit = "#GC-Report_AILost";
		else if (m_ePopulation == GC_ELossBasis.COMBINED)
			unit = "#GC-Report_CombinedLost";
		if (m_ePopulation == GC_ELossBasis.PLAYERS && m_iStarting == 1)
		{
			if (m_iLost == 1)
				return "#GC-Report_OneLost";
			return "#GC-Report_NoneLost";
		}
		return string.Format(WidgetManager.Translate(unit), m_iLost, m_iStarting);
	}
}

class GC_DebriefObjective
{
	string m_sFaction;
	string m_sTitle;
	string m_sStatus;
	int m_iSteps;
	int m_iTarget;
	int m_iResolvedAt;
	bool m_bRequired;

	//------------------------------------------------------------------------------------------------
	void GC_DebriefObjective(array<string> fields)
	{
		m_sFaction = fields[1];
		m_sTitle = fields[2];
		m_sStatus = fields[3];
		m_iSteps = fields[4].ToInt();
		m_iTarget = fields[5].ToInt();
		m_iResolvedAt = fields[6].ToInt();
		m_bRequired = fields[7] == "1";
	}
}

class GC_DebriefMission
{
	string m_sTitle;
	int m_iSeconds = -1;
	int m_iPlayers = -1;
	int m_iNext;
	string m_sStatus = "#GC-Report_Loading";
	ref array<ref GC_DebriefSide> m_aSides = {};
	ref array<ref GC_DebriefObjective> m_aObjectives = {};

	//------------------------------------------------------------------------------------------------
	void Append(GC_DebriefPage page)
	{
		m_iNext = page.m_iNext;
		if (m_iNext < 0)
			m_sStatus = page.m_sStatus;
		foreach (string row : page.m_aRows)
		{
			array<string> fields = {};
			row.Split("\n", fields, false);
			if (fields.Count() == 4 && fields[0] == "M")
			{
				m_sTitle = fields[1];
				m_iSeconds = fields[2].ToInt();
				m_iPlayers = fields[3].ToInt();
			}
			else if (fields.Count() == 14 && fields[0] == "F")
				m_aSides.Insert(new GC_DebriefSide(fields));
			else if (fields.Count() == 8 && fields[0] == "O")
				m_aObjectives.Insert(new GC_DebriefObjective(fields));
			else if (fields.Count() >= 2 && fields[0] == "A")
			{
				GC_DebriefSide side = Side(fields[1]);
				if (side)
					side.m_Match = GC_DebriefTotals.Decode(fields);
			}
			else if (fields.Count() == 4 && fields[0] == "P")
			{
				GC_DebriefSide team = Side(fields[1]);
				if (team)
					team.AddProjectile(fields[3], fields[2].ToInt());
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	//! The same frozen GAME interval is shown on the ballot and every report tab.
	void ShowClock(Widget root)
	{
		if (m_iSeconds >= 0)
			TextWidget.Cast(root.FindAnyWidget("MatchDuration")).SetText(GC_SessionLogComponent.FormatEventTime(m_iSeconds, false));
		root.FindAnyWidget("PlayerCount").SetVisible(m_iPlayers >= 0);
		if (m_iPlayers >= 0)
			TextWidget.Cast(root.FindAnyWidget("PlayerCountText")).SetText(m_iPlayers.ToString());
	}

	//------------------------------------------------------------------------------------------------
	string Headline(GC_LobbyPlayerController controller)
	{
		string title = m_sTitle;
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager && controller)
		{
			Faction faction = manager.GetPlayerFaction(controller.GetPlayerId());
			if (faction)
			{
				GC_DebriefSide own = Side(faction.GetFactionKey());
				if (own && own.m_eOutcome != GC_EOutcome.UNDECIDED)
					title = WidgetManager.Translate(faction.GetFactionName()) + "    ·    " + WidgetManager.Translate(own.Verdict());
			}
		}
		return title;
	}

	//------------------------------------------------------------------------------------------------
	GC_DebriefSide Side(string key)
	{
		foreach (GC_DebriefSide side : m_aSides)
		{
			if (side.m_sKey == key)
				return side;
		}
		return null;
	}
}
