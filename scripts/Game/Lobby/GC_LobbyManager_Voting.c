modded class GC_LobbyManager
{
	protected ref GC_MissionVote m_GC_MissionVote;
	protected ref GC_MissionCatalog m_GC_MissionCatalog;

	GC_MissionCatalog GC_GetMissionCatalog()
	{
		return m_GC_MissionCatalog;
	}

	//------------------------------------------------------------------------------------------------
	GC_MissionVote GC_GetMissionVote()
	{
		return m_GC_MissionVote;
	}

	//------------------------------------------------------------------------------------------------
	override void OnWorldPostProcess(World world)
	{
		super.OnWorldPostProcess(world);
		if (Replication.IsServer() && GetManager() == this && !SCR_Global.IsEditMode() && !m_GC_MissionCatalog)
		{
			m_GC_MissionCatalog = new GC_MissionCatalog(this);
			m_GC_MissionVote = new GC_MissionVote(this);
		}
	}

	//------------------------------------------------------------------------------------------------
	override void OnGameStateChanged(SCR_EGameModeState state)
	{
		super.OnGameStateChanged(state);
		if (state == SCR_EGameModeState.POSTGAME && m_GC_MissionVote)
			m_GC_MissionVote.Start();
	}

	//------------------------------------------------------------------------------------------------
	override void OnGameEnd()
	{
		if (m_GC_MissionVote)
			m_GC_MissionVote.Stop();
		if (m_GC_MissionCatalog)
			m_GC_MissionCatalog.Stop();
		m_GC_MissionCatalog = null;
		m_GC_MissionVote = null;
		super.OnGameEnd();
	}
}
