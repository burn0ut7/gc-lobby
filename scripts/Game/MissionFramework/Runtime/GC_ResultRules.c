enum GC_ELossBasis
{
	PLAYERS_OR_AI,
	PLAYERS,
	AI,
	COMBINED
}

enum GC_EOutcome
{
	UNDECIDED,
	VICTORY,
	DEFEAT,
	DRAW
}

enum GC_EOutcomeModifier
{
	NONE,
	MAJOR,
	PYRRHIC,
	COSTLY
}

//! Grading is for the debrief alone and never changes a declared result or ends a mission.
[BaseContainerProps()]
class GC_ResultRules
{
	[Attribute("10", UIWidgets.EditBox, "A lead of this many percentage points or less is a draw. A side without a scored opponent measures its objectives against 50%.", "0 49 1")]
	int m_iDrawMargin;

	[Attribute("50", UIWidgets.EditBox, "Minimum lead in percentage points for a major result. Must exceed the draw margin.", "1 100 1")]
	int m_iMajorMargin;

	[Attribute("25", UIWidgets.EditBox, "Maximum percentage of the winning starting force lost for a major result. Heavy losses can downgrade a win without changing its winner.", "0 100 1")]
	int m_iMajorMaxLoss;

	[Attribute("70", UIWidgets.EditBox, "Losing this percentage of the starting force makes a win Pyrrhic or a draw costly. The opposing defeat is Pyrrhic too. Zero disables cost modifiers.", "0 100 1")]
	int m_iPyrrhicLoss;

	[Attribute("3", UIWidgets.ComboBox, "Starting force for the loss rate. Combined counts players and AI. Players or AI uses players when present and AI otherwise. Reinforcements and respawns never enlarge the denominator.", enumType: GC_ELossBasis)]
	GC_ELossBasis m_eLossBasis;

	[Attribute("1", UIWidgets.CheckBox, "Estimate neutral results from starting loss rates only when two opposing sides have no scored tasks, both starting strengths are known and someone was lost.")]
	bool m_bEstimateFromLosses;

	//------------------------------------------------------------------------------------------------
	static GC_ResultRules Defaults()
	{
		GC_ResultRules rules = new GC_ResultRules();
		rules.m_eLossBasis = GC_ELossBasis.COMBINED;
		rules.m_iDrawMargin = 10;
		rules.m_iMajorMargin = 50;
		rules.m_iMajorMaxLoss = 25;
		rules.m_iPyrrhicLoss = 70;
		rules.m_bEstimateFromLosses = true;
		return rules;
	}

	//------------------------------------------------------------------------------------------------
	void Validate()
	{
		if (m_iDrawMargin < 0 || m_iDrawMargin >= 50 || m_iMajorMargin <= m_iDrawMargin || m_iMajorMargin > 100
			|| m_iMajorMaxLoss < 0 || m_iMajorMaxLoss > 100 || m_iPyrrhicLoss < 0 || m_iPyrrhicLoss > 100 || m_eLossBasis < GC_ELossBasis.PLAYERS_OR_AI || m_eLossBasis > GC_ELossBasis.COMBINED)
		{
			Print("GC | Invalid result thresholds or population. Using default grading thresholds and population.", LogLevel.WARNING);
			GC_ResultRules defaults = Defaults();
			m_iDrawMargin = defaults.m_iDrawMargin;
			m_iMajorMargin = defaults.m_iMajorMargin;
			m_iMajorMaxLoss = defaults.m_iMajorMaxLoss;
			m_iPyrrhicLoss = defaults.m_iPyrrhicLoss;
			m_eLossBasis = defaults.m_eLossBasis;
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Score both sides before applying modifiers. A Pyrrhic defeat requires an actual opposing winner.
	void Decide(GC_FactionResult side, GC_FactionResult opponent, GC_EOutcome declared, bool neutral)
	{
		float ours = side.Score();
		float theirs = -1;
		if (opponent)
			theirs = opponent.Score();
		if (ours >= 0 || theirs >= 0)
		{
			side.m_sBasis = "#GC-Report_ObjectiveScore";
			side.m_fMargin = Math.Max(0, ours) - Math.Max(0, theirs);
			if (theirs < 0)
				side.m_fMargin = ours - 50;
			else if (ours < 0)
				side.m_fMargin = 50 - theirs;
		}
		else if (opponent && side.m_iStarting > 0 && opponent.m_iStarting > 0)
		{
			// A declared result can still be graded when neutral casualty rulings are disabled.
			side.m_fMargin = opponent.LossRate() - side.LossRate();
			if (m_bEstimateFromLosses && (side.m_iLost > 0 || opponent.m_iLost > 0))
				side.m_sBasis = "#GC-Report_LossEstimate";
		}
		else if (side.m_iStarting > 0 && declared == GC_EOutcome.VICTORY)
		{
			// An explicit, unpaired win has no opposing denominator. Grade force preservation.
			side.m_fMargin = 100 - side.LossRate();
		}

		if (declared != GC_EOutcome.UNDECIDED)
		{
			side.m_eOutcome = declared;
			side.m_sBasis = "#GC-Report_MissionRuling";
		}
		else if (neutral && (side.m_iRequired > 0 || (opponent && opponent.m_iRequired > 0)))
		{
			// A named win condition takes priority over points, force size and casualties.
			bool met = side.m_iRequired > 0 && side.m_iAchieved == side.m_iRequired;
			bool opposed = opponent && opponent.m_iRequired > 0;
			bool enemyMet = opposed && opponent.m_iAchieved == opponent.m_iRequired;
			side.m_sBasis = "#GC-Report_RequiredGoals";
			if (side.m_iRequired > 0 && opposed && met == enemyMet)
				side.m_eOutcome = GC_EOutcome.DRAW;
			else if (met || (side.m_iRequired == 0 && !enemyMet))
				side.m_eOutcome = GC_EOutcome.VICTORY;
			else
				side.m_eOutcome = GC_EOutcome.DEFEAT;
		}
		else if (neutral && !side.m_sBasis.IsEmpty())
		{
			if (Math.AbsFloat(side.m_fMargin) <= m_iDrawMargin + 0.0001)
				side.m_eOutcome = GC_EOutcome.DRAW;
			else if (side.m_fMargin > 0)
				side.m_eOutcome = GC_EOutcome.VICTORY;
			else
				side.m_eOutcome = GC_EOutcome.DEFEAT;
		}
		else
			side.m_sBasis = "";
	}

	//------------------------------------------------------------------------------------------------
	protected bool MajorWin(GC_FactionResult winner)
	{
		// A large score gap alone cannot turn a costly victory into a major one.
		return winner.m_iStarting > 0 && winner.m_fMargin + 0.0001 >= m_iMajorMargin
			&& winner.LossRate() <= m_iMajorMaxLoss + 0.0001;
	}

	//------------------------------------------------------------------------------------------------
	void Qualify(GC_FactionResult side, GC_FactionResult opponent)
	{
		bool costly = m_iPyrrhicLoss > 0 && side.LossRate() >= m_iPyrrhicLoss;
		if (side.m_eOutcome == GC_EOutcome.DRAW && costly)
			side.m_eModifier = GC_EOutcomeModifier.COSTLY;
		else if (side.m_eOutcome == GC_EOutcome.VICTORY)
		{
			if (costly)
				side.m_eModifier = GC_EOutcomeModifier.PYRRHIC;
			else if (MajorWin(side))
				side.m_eModifier = GC_EOutcomeModifier.MAJOR;
		}
		else if (side.m_eOutcome == GC_EOutcome.DEFEAT)
		{
			if (opponent && opponent.m_eOutcome == GC_EOutcome.VICTORY)
			{
				if (m_iPyrrhicLoss > 0 && opponent.LossRate() >= m_iPyrrhicLoss)
					side.m_eModifier = GC_EOutcomeModifier.PYRRHIC;
				else if (MajorWin(opponent))
					side.m_eModifier = GC_EOutcomeModifier.MAJOR;
			}
			else if (-side.m_fMargin + 0.0001 >= m_iMajorMargin)
				side.m_eModifier = GC_EOutcomeModifier.MAJOR;
		}
	}
}

class GC_FactionResult
{
	string m_sFaction;
	GC_FactionResult m_Enemy;
	bool m_bInvolved;
	GC_EOutcome m_eOutcome;
	GC_EOutcomeModifier m_eModifier;
	string m_sBasis;
	float m_fMargin;
	int m_iCompleted;
	int m_iRequired;
	int m_iAchieved;
	int m_iObjectives;
	int m_iPossible;
	float m_fEarned;
	int m_iStarting;
	int m_iLost;
	GC_ELossBasis m_eBasis;
	int m_iPlayers;
	int m_iAI;
	int m_iPlayerDeaths;
	int m_iAIDeaths;

	//------------------------------------------------------------------------------------------------
	void CountForces(GC_CasualtySnapshot snapshot, GC_ELossBasis basis)
	{
		if (!snapshot)
			return;
		GC_CasualtyTotals players;
		GC_CasualtyTotals ai;
		foreach (GC_CasualtyTotals group : snapshot.m_aTotals)
		{
			if (group.m_sFaction != m_sFaction)
				continue;
			if (group.m_iParticipants > 0 || group.m_iStarting > 0 || group.m_iTotalDeaths > 0)
				m_bInvolved = true;
			if (group.m_bPlayers)
			{
				players = group;
				m_iPlayers = Math.Max(group.m_iStarting, group.m_iParticipants);
				m_iPlayerDeaths = group.m_iTotalDeaths;
			}
			else
			{
				ai = group;
				m_iAI = Math.Max(group.m_iStarting, group.m_iParticipants);
				m_iAIDeaths = group.m_iTotalDeaths;
			}
		}
		m_eBasis = basis;
		if (basis == GC_ELossBasis.COMBINED)
		{
			if (!ai || ai.m_iStarting == 0)
				m_eBasis = GC_ELossBasis.PLAYERS;
			else if (!players || players.m_iStarting == 0)
				m_eBasis = GC_ELossBasis.AI;
		}
		else if (basis == GC_ELossBasis.PLAYERS_OR_AI)
		{
			m_eBasis = GC_ELossBasis.AI;
			if (players && players.m_iStarting > 0)
				m_eBasis = GC_ELossBasis.PLAYERS;
		}
		if (players && m_eBasis != GC_ELossBasis.AI)
		{
			m_iStarting += players.m_iStarting;
			m_iLost += players.m_iDeaths;
		}
		if (ai && m_eBasis != GC_ELossBasis.PLAYERS)
		{
			m_iStarting += ai.m_iStarting;
			m_iLost += ai.m_iDeaths;
		}
	}

	//------------------------------------------------------------------------------------------------
	void CountObjective(GC_MissionObjective objective, SCR_ETaskState state, int steps)
	{
		if (state == SCR_ETaskState.CANCELLED)
			return;
		m_iObjectives++;
		if (objective.m_bRequiredForVictory)
		{
			m_iRequired++;
			if (state == SCR_ETaskState.COMPLETED)
				m_iAchieved++;
		}
		m_iPossible += objective.m_iWeight;
		if (state == SCR_ETaskState.COMPLETED)
		{
			m_iCompleted++;
			m_fEarned += objective.m_iWeight;
		}
		else if (objective.m_bPartialCredit && state != SCR_ETaskState.FAILED)
			m_fEarned += (1.0 * steps / objective.m_iTarget) * objective.m_iWeight;
	}

	//------------------------------------------------------------------------------------------------
	float Score()
	{
		if (m_iPossible <= 0)
			return -1;
		return 100.0 * m_fEarned / m_iPossible;
	}

	//------------------------------------------------------------------------------------------------
	float LossRate()
	{
		if (m_iStarting <= 0)
			return -1;
		return 100.0 * m_iLost / m_iStarting;
	}
}
