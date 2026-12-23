//! Read-only access to Map Drawing's server-side join-in-progress cache.
class GC_TelemetryDrawings
{
	protected typename m_SyncType;
	protected int m_iCacheField = -1;

	//------------------------------------------------------------------------------------------------
	void GC_TelemetryDrawings()
	{
		m_SyncType = "TILW_DrawingSyncComponent".ToType();
		if (!m_SyncType)
			return;
		for (int i; i < m_SyncType.GetVariableCount(); i++)
		{
			if (m_SyncType.GetVariableName(i) == "m_aDrawingsCache"
				&& m_SyncType.GetVariableType(i).ToString() == "array<@array<int>>")
			{
				m_iCacheField = i;
				return;
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Map size and offset from the terrain itself. MapEntity knows them only after AbsorbData(),
	//! which a dedicated server never needs otherwise and which does not finish on some terrains.
	static bool GetMapExtents(out vector size, out vector offset)
	{
		GenericWorldEntity worldEntity = GetGame().GetWorldEntity();
		if (!worldEntity)
			return false;
		GenericTerrainEntity terrain = worldEntity.GetTerrain(0, 0);
		if (!terrain)
			return false;
		vector mins, maxs;
		terrain.GetTerrainBoundBox(mins, maxs);
		size = maxs - mins;
		offset = mins;
		return size[0] > 0 && size[2] > 0;
	}

	//------------------------------------------------------------------------------------------------
	bool Read(out array<ref array<int>> rows)
	{
		if (!m_SyncType)
		{
			rows = {};
			return true;
		}
		BaseGameMode mode = GetGame().GetGameMode();
		if (!mode || m_iCacheField < 0)
			return false;
		ScriptComponent sync = ScriptComponent.Cast(mode.FindComponent(m_SyncType));
		if (!sync)
			return false;
		return m_SyncType.GetVariableValue(sync, m_iCacheField, rows) && rows != null;
	}
}
