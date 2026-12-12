//! Authority-only snapshot. Readers never see a partially downloaded revision.
class GC_MissionCatalog
{
	protected GC_LobbyManager m_Manager;
	protected RestContext m_Context;
	protected ref GC_WebsiteRoutes m_Routes = new GC_WebsiteRoutes();
	protected ref RestCallback m_Callback;
	protected ref array<string> m_Rows = {};
	protected ref array<string> m_Search = {};
	protected ref map<string, string> m_Details = new map<string, string>();
	protected ref array<string> m_Ballots = {};
	protected string m_sRevision;
	protected int m_iPages;
	protected int m_iBytes;
	protected int m_iRetries;
	protected bool m_bReady;
	protected bool m_bLoading;
	protected float m_fLegacyWindow;
	protected int m_iLegacyReads;

	void GC_MissionCatalog(GC_LobbyManager manager)
	{
		m_Manager = manager;
		string status;
		m_Context = GC_MissionServerConnection.Open(status, m_Routes);
		if (!m_Context)
			return;
		m_bLoading = true;
		GetGame().GetCallqueue().CallLater(Fetch, 0);
		GetGame().GetCallqueue().CallLater(ExpireWarmup, 90000);
	}

	protected void ExpireWarmup()
	{
		if (IsLoading())
			Fail("warmup timed out");
	}

	protected bool IsCurrent()
	{
		return m_Manager && Replication.IsServer() && GC_LobbyManager.GetManager() == m_Manager
			&& m_Manager.GC_GetMissionCatalog() == this;
	}

	bool IsLoading()
	{
		return m_bLoading && IsCurrent();
	}

	bool IsReady()
	{
		return m_bReady && IsCurrent();
	}

	protected void Fetch()
	{
		if (!IsLoading() || m_Callback)
			return;
		string path = m_Routes.m_sSnapshot + "?offset=" + m_Rows.Count();
		if (!m_sRevision.IsEmpty())
			path += "&revision=" + m_sRevision;
		m_Callback = new RestCallback();
		m_Callback.SetOnSuccess(OnPage);
		m_Callback.SetOnError(OnError);
		m_Context.GET(m_Callback, path);
	}

	protected void Clear()
	{
		m_sRevision = "";
		m_iPages = 0;
		m_iBytes = 0;
		m_Rows.Clear();
		m_Search.Clear();
		m_Details.Clear();
		m_Ballots.Clear();
	}

	protected void Fail(string reason)
	{
		m_bLoading = false;
		GetGame().GetCallqueue().Remove(ExpireWarmup);
		GetGame().GetCallqueue().Remove(Fetch);
		m_Callback = null;
		PrintFormat("GC | Mission catalog | snapshot unavailable at offset=%1 (%2), using legacy reads", m_Rows.Count(), reason, level: LogLevel.WARNING);
		Clear();
	}

	protected void OnError(RestCallback callback)
	{
		if (!IsLoading() || callback != m_Callback)
			return;
		m_Callback = null;
		int code = callback.GetHttpCode();
		if (m_iRetries < 2 && (code <= 0 || code == 408 || code == 409 || code == 429 || code >= 500))
		{
			if (code == 409)
				Clear();
			m_iRetries++;
			GetGame().GetCallqueue().CallLater(Fetch, 2000 * m_iRetries);
			return;
		}
		Fail("http=" + code);
	}

	protected bool ValidRevision(string revision)
	{
		if (revision.Length() != 32)
			return false;
		for (int i; i < 32; i++)
		{
			if (!"0123456789abcdef".Contains(revision.Substring(i, 1)))
				return false;
		}
		return m_sRevision.IsEmpty() || revision == m_sRevision;
	}

	protected bool Matches(string value, string id)
	{
		JsonLoadContext json = new JsonLoadContext(false);
		string actual;
		return json.LoadFromString(value) && json.ReadValue("id", actual) && actual == id;
	}

	protected bool Add(string row, string detail, string ballot)
	{
		JsonLoadContext json = new JsonLoadContext(false);
		string id, name, tags;
		int minimum, maximum;
		if (!json.LoadFromString(row) || !json.ReadValue("id", id) || !GC_MissionServerConnection.IsRequestId(id)
			|| !json.ReadValue("name", name) || !Matches(detail, id) || ballot.Length() > 3800
			|| (!ballot.IsEmpty() && !Matches(ballot, id)))
			return false;
		id.ToLower();
		if (m_Details.Contains(id))
			return false;
		json.ReadValue("tags", tags);
		json.ReadValue("maxPlayers", maximum);
		json.ReadValue("minPlayers", minimum);
		tags.Replace(" · ", " ");
		string search = name + " " + tags;
		if (maximum > 0)
			search += " " + maximum;
		if (minimum > 0)
			search += " " + minimum;
		search.ToLower();
		m_Search.Insert(search);
		m_Rows.Insert(row);
		m_Details.Insert(id, detail);
		if (!ballot.IsEmpty())
			m_Ballots.Insert(ballot);
		return true;
	}

	protected void OnPage(RestCallback callback)
	{
		if (!IsLoading() || callback != m_Callback)
			return;
		m_Callback = null;
		string data = callback.GetData();
		m_iPages++;
		m_iBytes += data.Length();
		JsonLoadContext json = new JsonLoadContext(false);
		array<string> rows = {};
		array<string> details = {};
		array<string> ballots = {};
		int version, next;
		string revision;
		if (data.Length() > 524288 || m_iBytes > 33554432 || m_iPages > 512
			|| !json.LoadFromString(data) || !json.ReadValue("version", version) || version != 1
			|| !json.ReadValue("revision", revision) || !ValidRevision(revision)
			|| !json.ReadValue("rows", rows) || rows.Count() > 100
			|| !json.ReadValue("details", details) || details.Count() != rows.Count()
			|| !json.ReadValue("ballots", ballots) || ballots.Count() != rows.Count()
			|| !json.ReadValue("nextOffset", next)
			|| (next != -1 && (rows.IsEmpty() || next != m_Rows.Count() + rows.Count())))
		{
			Fail("invalid page or snapshot limit");
			return;
		}
		m_sRevision = revision;
		foreach (int index, string row : rows)
		{
			if (!Add(row, details[index], ballots[index]))
			{
				Fail("invalid mission");
				return;
			}
		}
		if (next != -1)
		{
			GetGame().GetCallqueue().CallLater(Fetch, 0);
			return;
		}
		m_bLoading = false;
		m_bReady = true;
		GetGame().GetCallqueue().Remove(ExpireWarmup);
		PrintFormat("GC | Mission catalog | ready missions=%1 eligible=%2 pages=%3 bytes=%4", m_Rows.Count(), m_Ballots.Count(), m_iPages, m_iBytes);
	}

	string Query(string search, int offset)
	{
		if (!IsReady())
			return "";
		search.TrimInPlace();
		search.ToLower();
		array<string> page = {};
		int next = -1;
		int skipped;
		foreach (int i, string key : m_Search)
		{
			if (!search.IsEmpty() && !key.Contains(search))
				continue;
			if (skipped < offset)
			{
				skipped++;
				continue;
			}
			if (page.Count() == 25)
			{
				next = offset + 25;
				break;
			}
			page.Insert(m_Rows[i]);
		}
		JsonSaveContext json = new JsonSaveContext();
		json.WriteValue("rows", page);
		json.WriteValue("nextOffset", next);
		return json.SaveToString();
	}

	string Detail(string id)
	{
		if (!IsReady())
			return "";
		id.ToLower();
		return m_Details.Get(id);
	}

	bool CopyBallots(array<string> destination)
	{
		if (!IsReady())
			return false;
		destination.Copy(m_Ballots);
		return true;
	}

	//! Rate-limit legacy reads across controllers when the snapshot API is unavailable.
	bool AllowLegacyRead()
	{
		if (!IsCurrent() || m_bReady || m_bLoading)
			return false;
		float now = GetGame().GetWorld().GetWorldTime();
		if (now >= m_fLegacyWindow)
		{
			m_fLegacyWindow = now + 1000;
			m_iLegacyReads = 0;
		}
		if (m_iLegacyReads >= 4)
			return false;
		m_iLegacyReads++;
		return true;
	}

	void Stop()
	{
		m_bLoading = false;
		m_bReady = false;
		GetGame().GetCallqueue().Remove(Fetch);
		GetGame().GetCallqueue().Remove(ExpireWarmup);
		m_Callback = null;
		m_Manager = null;
		Clear();
	}
}
