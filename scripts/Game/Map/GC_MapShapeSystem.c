//! Authority owns geometry revisions. Clients retain their latest permitted snapshot.
class GC_MapShapeSystem
{
	protected ref array<GC_MapShapeComponent> m_aShapes = {};
	protected int m_iRevision;
	protected int m_iRecordingRevision;

	//------------------------------------------------------------------------------------------------
	void Changed()
	{
		m_iRevision++;
	}

	//------------------------------------------------------------------------------------------------
	int GetRevision()
	{
		return m_iRevision;
	}

	//------------------------------------------------------------------------------------------------
	void Register(GC_MapShapeComponent shape)
	{
		if (Replication.IsServer() && !m_aShapes.Contains(shape))
		{
			m_aShapes.Insert(shape);
			Changed();
		}
	}

	//------------------------------------------------------------------------------------------------
	void Unregister(GC_MapShapeComponent shape)
	{
		m_aShapes.RemoveItem(shape);
		Changed();
	}

	//------------------------------------------------------------------------------------------------
	void GetSnapshot(int playerId, array<int> counts, array<int> colors, array<int> fills, array<bool> inverted, array<float> widths, array<vector> points, array<string> names = null, array<vector> frameBounds = null, array<int> openLines = null, array<int> worldWidthLines = null)
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!Replication.IsServer() || !mode || mode.GetMapShapes() != this || !GC_LobbyManager.GetManager())
			return;
		foreach (GC_MapShapeComponent shape : m_aShapes)
		{
			if (shape)
				shape.AppendSnapshot(playerId, counts, colors, fills, inverted, widths, points, frameBounds, openLines, worldWidthLines);
		}
		if (names)
		{
			while (names.Count() < counts.Count())
				names.Insert("");
			mode.GetBoundaryAdmin().AppendMap(playerId, counts, colors, fills, inverted, widths, points, names);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Trusted recorder read. Administrative boundary hints are not player map content.
	void GetFactionSnapshot(Faction faction, array<int> counts, array<int> colors, array<int> fills, array<bool> inverted, array<float> widths, array<vector> points, int firstShape = 0, int maximumShapes = -1, array<int> openLines = null, array<int> worldWidthLines = null)
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!Replication.IsServer() || !mode || mode.GetMapShapes() != this)
			return;
		int end = m_aShapes.Count();
		if (maximumShapes >= 0)
			end = Math.Min(end, firstShape + maximumShapes);
		for (int index = Math.Max(0, firstShape); index < end; index++)
		{
			GC_MapShapeComponent shape = m_aShapes[index];
			if (shape)
				shape.AppendFactionSnapshot(faction, counts, colors, fills, inverted, widths, points, null, openLines, worldWidthLines);
		}
	}

	int GetShapeCount()
	{
		return m_aShapes.Count();
	}

	void ObserveRecordingInputs(int index)
	{
		GC_MapShapeComponent shape = m_aShapes[index];
		if (shape && shape.ObserveRecordingInputs())
			m_iRecordingRevision++;
	}

	int GetRecordingRevision()
	{
		return m_iRecordingRevision;
	}

	//------------------------------------------------------------------------------------------------
	void Stop()
	{
		m_aShapes.Clear();
	}
}
