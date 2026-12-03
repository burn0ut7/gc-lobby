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
	//! Load native map extents during world startup. A dedicated server never opens the map UI.
	static void InitializeMap()
	{
		typename syncType = "TILW_DrawingSyncComponent".ToType();
		BaseGameMode mode = GetGame().GetGameMode();
		if (!syncType || !mode || !mode.FindComponent(syncType))
			return;
		SCR_MapEntity mapEntity = SCR_MapEntity.Cast(GetGame().GetMapManager());
		if (mapEntity && mapEntity.Size()[0] <= 0)
			mapEntity.AbsorbData();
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
