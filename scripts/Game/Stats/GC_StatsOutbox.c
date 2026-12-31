enum GC_EStatsPublication
{
	FAILED,
	PENDING,
	PUBLISHED
}

//! One immutable payload per pending revision. Keep the string and its byte
//! length here so scheduled steps never pass the entire roster back and forth.
class GC_StatsOutbox
{
	protected string m_sPayload;
	protected int m_iBytes;
	protected bool m_bWritten;
	protected bool m_bYielded;
	protected ref FileHandle m_Readback;

	//------------------------------------------------------------------------------------------------
	static GC_StatsOutbox Freeze(notnull JsonSaveContext context)
	{
		if (!context.IsValid())
			return null;
		GC_StatsOutbox batch = new GC_StatsOutbox();
		batch.m_sPayload = context.SaveToString();
		batch.m_iBytes = batch.m_sPayload.Length();
		if (batch.m_iBytes <= 2)
			return null;
		return batch;
	}

	//------------------------------------------------------------------------------------------------
	static bool WriteReady(string path)
	{
		FileHandle marker = FileIO.OpenFile(path, FileMode.WRITE);
		if (!marker)
			return false;
		int written = marker.Write("ready");
		marker.Close();
		// Once the marker is closed the uploader may consume it immediately; do not read it back.
		return written == 5;
	}

	//------------------------------------------------------------------------------------------------
	//! Standalone identity files use verification without a publication marker.
	static bool WriteVerified(string path, string value)
	{
		GC_StatsOutbox file = new GC_StatsOutbox();
		file.m_sPayload = value;
		file.m_iBytes = value.Length();
		return file.WritePayload(path) && file.VerifyAndClose(FileIO.OpenFile(path, FileMode.READ));
	}

	//------------------------------------------------------------------------------------------------
	//! Write, reopen, then compare and publish. Isolating the native reopen
	//! keeps its latency off the compare frame. Shutdown resumes in place.
	GC_EStatsPublication PublishPending(string path, bool staged)
	{
		if (staged)
		{
			GC_SessionLogComponent logs = GC_SessionLogComponent.GetInstance();
			if (logs && !logs.ReservePublicationFrame(m_bYielded))
			{
				m_bYielded = true;
				return GC_EStatsPublication.PENDING;
			}
		}
		m_bYielded = false;
		if (!m_bWritten)
		{
			if (!WritePayload(path))
				return GC_EStatsPublication.FAILED;
			m_bWritten = true;
			if (staged)
				return GC_EStatsPublication.PENDING;
		}
		if (!m_Readback)
		{
			m_Readback = FileIO.OpenFile(path, FileMode.READ);
			if (!m_Readback)
			{
				m_bWritten = false;
				return GC_EStatsPublication.FAILED;
			}
			if (staged)
				return GC_EStatsPublication.PENDING;
		}
		bool verified = VerifyAndClose(m_Readback);
		m_Readback = null;
		m_bWritten = false;
		if (!verified || !WriteReady(path + ".ready"))
			return GC_EStatsPublication.FAILED;
		return GC_EStatsPublication.PUBLISHED;
	}

	//------------------------------------------------------------------------------------------------
	protected bool WritePayload(string path)
	{
		FileHandle file = FileIO.OpenFile(path, FileMode.WRITE);
		if (!file)
			return false;
		int written = file.Write(m_sPayload);
		file.Close();
		return written == m_iBytes;
	}

	//------------------------------------------------------------------------------------------------
	protected bool VerifyAndClose(FileHandle file)
	{
		if (!file)
			return false;
		string actual;
		int read = -1;
		if (file.GetLength() == m_iBytes)
			read = file.Read(actual, m_iBytes);
		file.Close();
		return read == m_iBytes && actual == m_sPayload;
	}

	//------------------------------------------------------------------------------------------------
	void ~GC_StatsOutbox()
	{
		if (m_Readback)
			m_Readback.Close();
	}
}
