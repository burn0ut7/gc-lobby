//! Bounded references to canonical session events in arrival order.
class GC_SessionEventRing
{
	protected ref array<ref GC_SessionEvent> m_aEvents = {};
	protected int m_iCapacity;
	protected int m_iCursor;
	protected bool m_bTruncated;

	//------------------------------------------------------------------------------------------------
	void GC_SessionEventRing(int capacity)
	{
		m_iCapacity = capacity;
	}

	//------------------------------------------------------------------------------------------------
	void Insert(GC_SessionEvent entry)
	{
		if (m_aEvents.Count() < m_iCapacity)
			m_aEvents.Insert(entry);
		else
		{
			m_bTruncated = true;
			m_aEvents[m_iCursor] = entry;
			m_iCursor = (m_iCursor + 1) % m_iCapacity;
		}
	}

	//------------------------------------------------------------------------------------------------
	int Count()
	{
		return m_aEvents.Count();
	}

	//------------------------------------------------------------------------------------------------
	bool WasTruncated()
	{
		return m_bTruncated;
	}

	//------------------------------------------------------------------------------------------------
	GC_SessionEvent GetNewest(int offset)
	{
		int count = Count();
		int start = count - 1;
		if (count == m_iCapacity)
			start = (m_iCursor + count - 1) % count;
		return m_aEvents[(start - offset + count) % count];
	}
}
