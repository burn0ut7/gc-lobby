//! References point into the match roster, never to a character or projectile.
class GC_StatsContributor
{
	GC_StatsPlayer m_Player;
	GC_StatsService m_Service;
	float m_fLastHit;
}

//! Created on demand for a damaged body or vehicle. Released on destruction,
//! deletion or match end. Only enemy impacts qualify for shared credit.
class GC_StatsEngagement
{
	protected static const int MAX_HELPERS = 8;
	protected static const float ASSIST_SECONDS = 60;
	protected ref array<ref GC_StatsContributor> m_aHelpers = {};
	protected int m_iLatestFrame = -1;
	protected int m_iDownFrame = -1;
	protected int m_iCreditedFrame = -1;
	protected GC_StatsService m_Attacker;
	int m_iImpactSequence;
	bool m_bDestroyedHead;
	float m_fShotMetres = -1;

	//------------------------------------------------------------------------------------------------
	void RecordContributor(notnull GC_StatsPlayer player, notnull GC_StatsService service, float now, GC_MissionStatsComponent owner)
	{
		GC_StatsContributor helper;
		GC_StatsContributor oldest;
		foreach (GC_StatsContributor candidate : m_aHelpers)
		{
			if (candidate.m_Player == player)
			{
				helper = candidate;
				break;
			}
			if (!oldest || candidate.m_fLastHit < oldest.m_fLastHit)
				oldest = candidate;
		}
		if (!helper)
		{
			if (m_aHelpers.Count() < MAX_HELPERS)
			{
				helper = new GC_StatsContributor();
				m_aHelpers.Insert(helper);
			}
			else
			{
				helper = oldest;
				if (now - helper.m_fLastHit <= ASSIST_SECONDS)
					owner.MarkIncomplete();
			}
		}
		helper.m_Player = player;
		helper.m_Service = service;
		helper.m_fLastHit = now;
	}

	//------------------------------------------------------------------------------------------------
	void RecordImpact(GC_StatsService attacker, int frame, int sequence, bool destroyedHead, bool ai)
	{
		m_iImpactSequence = sequence;
		m_iLatestFrame = frame;
		m_bDestroyedHead = destroyedHead;
		m_Attacker = attacker;
		if (m_iDownFrame == frame)
			RecordDown(frame, ai);
	}

	//------------------------------------------------------------------------------------------------
	//! Either native notification may arrive first. Never reuse an old wound.
	void RecordDown(int frame, bool ai)
	{
		m_iDownFrame = frame;
		if (frame != m_iLatestFrame || !m_Attacker || frame == m_iCreditedFrame)
			return;
		m_iCreditedFrame = frame;
		if (ai)
			m_Attacker.m_iEnemyAIIncapacitations++;
		else
			m_Attacker.m_iEnemyIncapacitations++;
	}

	//------------------------------------------------------------------------------------------------
	bool IsDirectHit(int frame, int sequence)
	{
		return sequence > 0 && m_iLatestFrame == frame && m_iImpactSequence == sequence;
	}

	//------------------------------------------------------------------------------------------------
	void AwardAssists(GC_StatsPlayer killer, float now, bool ai, bool vehicle)
	{
		foreach (GC_StatsContributor helper : m_aHelpers)
		{
			if (!helper.m_Service || helper.m_Player == killer || now - helper.m_fLastHit > ASSIST_SECONDS)
				continue;
			if (vehicle)
				helper.m_Service.m_iVehicleAssists++;
			else if (ai)
				helper.m_Service.m_iAIKillAssists++;
			else
				helper.m_Service.m_iKillAssists++;
		}
	}
}
