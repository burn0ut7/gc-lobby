//! Private, bounded admin view. Lobby feeds it from its persistent event stream.
//! Other modes keep only the current session and never start Lobby telemetry.
class GC_AdminLog
{
	protected ref GC_SessionEventRing m_RecentEvents = new GC_SessionEventRing(4096);
	protected ref GC_SessionEventRing m_RecentAdmin = new GC_SessionEventRing(4096);
	protected ref GC_SessionEventRing m_RecentAdminActions = new GC_SessionEventRing(4096);
	protected int m_iSequence;

	//------------------------------------------------------------------------------------------------
	static GC_AdminLog Current()
	{
		GC_AdminSession session = GC_AdminSession.GetManager();
		if (!Replication.IsServer() || !session)
			return null;
		return session.GetLog();
	}

	//------------------------------------------------------------------------------------------------
	static GC_SessionEvent CreateEvent(string type, int actorId, int targetId)
	{
		GC_SessionEvent entry = new GC_SessionEvent(type);
		PlayerManager players = GetGame().GetPlayerManager();
		if (actorId > 0 && players.IsPlayerConnected(actorId))
		{
			entry.m_sActor = SCR_PlayerIdentityUtils.GetPlayerIdentityId(actorId);
			entry.m_sActorName = players.GetPlayerName(actorId);
		}
		if (targetId > 0 && players.IsPlayerConnected(targetId))
		{
			entry.m_sTarget = SCR_PlayerIdentityUtils.GetPlayerIdentityId(targetId);
			entry.m_sTargetName = players.GetPlayerName(targetId);
		}
		return entry;
	}

	//------------------------------------------------------------------------------------------------
	void Record(GC_SessionEvent entry)
	{
		if (Current() != this)
			return;
		GC_SessionLogComponent logs = GC_SessionLogComponent.GetInstance();
		if (logs)
		{
			logs.Record(entry);
			return;
		}
		entry.m_iSequence = ++m_iSequence;
		entry.m_fSeconds = GetGame().GetWorld().GetWorldTime() * 0.001;
		Retain(entry);
	}

	//------------------------------------------------------------------------------------------------
	void Retain(GC_SessionEvent entry)
	{
		m_RecentEvents.Insert(entry);
		if (entry.m_sType == "admin")
		{
			m_RecentAdmin.Insert(entry);
			if (!entry.m_sAdminSummary.IsEmpty())
				m_RecentAdminActions.Insert(entry);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Server-filtered bounded page. Cursor excludes that sequence and all newer records.
	void ReadPage(int requester, string query, string type, int before, out array<string> rows, out int next, out string status, bool includePreview = false)
	{
		rows = {};
		next = 0;
		status = "Access denied.";
		if (!Replication.IsServer() || Current() != this || !GC_AdminSession.HasAccess(GetGame().GetPlayerManager().GetPlayerController(requester)))
			return;
		status = "Showing latest events.";
		if (before > 0)
			status = "Showing earlier events.";
		if (query.Length() > 128 || type.Length() > 32 || before < 0)
		{
			status = "Invalid filter.";
			return;
		}
		query.TrimInPlace();
		query.ToLower();
		array<string> identities = {};
		GC_AdminSession.GetManager().GetAdminLogSearchIdentities(query, identities);
		bool searchType = type.StartsWith("~");
		bool focused = type == GC_AdminAuditPresentation.FOCUSED_FILTER;
		string eventQuery;
		if (searchType)
		{
			eventQuery = type.Substring(1, type.Length() - 1);
			eventQuery.ToLower();
		}
		GC_SessionEventRing events = m_RecentEvents;
		if (focused)
			events = m_RecentAdminActions;
		else if (type == "admin")
			events = m_RecentAdmin;
		int count = events.Count();
		int matched;
		bool hasMore;
		for (int offset; offset < count; offset++)
		{
			GC_SessionEvent entry = events.GetNewest(offset);
			if (before > 0 && entry.m_iSequence >= before)
				continue;
			bool death = entry.m_sType == "kill" || entry.m_sType == "aiKill" || entry.m_sType == "teamKill" || entry.m_sType == "death";
			if (!focused && !searchType && !type.IsEmpty() && entry.m_sType != type && !(type == "death" && death))
				continue;
			if (searchType)
			{
				string eventTerms = entry.m_sType;
				if (eventTerms == "kill")
					eventTerms = "kill player kills deaths (all)";
				else if (eventTerms == "teamKill")
					eventTerms = "teamKill team kills deaths (all)";
				else if (eventTerms == "aiKill")
					eventTerms = "aiKill AI kills deaths (all)";
				else if (eventTerms == "death")
					eventTerms = "death deaths (all)";
				else if (eventTerms == "slot")
					eventTerms = "slot slotting";
				else
					eventTerms += "s";
				eventTerms.ToLower();
				if (!eventTerms.Contains(eventQuery))
					continue;
			}
			string detail = entry.m_sDetail;
			if (!entry.m_sWeapon.IsEmpty())
				detail += " " + FilePath.StripExtension(FilePath.StripPath(entry.m_sWeapon));
			if (entry.m_sType == "damage")
				detail += string.Format(" | reported damage %1", entry.m_fDamage);
			if (entry.m_fDistance >= 0)
				detail += string.Format(" | %1 m", Math.Round(entry.m_fDistance));
			string eventName = entry.m_sType;
			if (eventName == "teamKill")
				eventName = "Team kill";
			else if (eventName == "aiKill")
				eventName = "AI kill";
			else if (eventName == "slot")
				eventName = "Slotting";
			string search = GC_SessionLogComponent.FormatEventTime(entry.m_fSeconds) + " " + eventName + " " + entry.m_sType
				+ " " + entry.m_sActor + " " + entry.m_sActorName + " " + entry.m_sTarget + " " + entry.m_sTargetName + " " + detail + " " + entry.m_sAdminSummary;
			search.ToLower();
			if (!query.IsEmpty() && !search.Contains(query)
				&& !identities.Contains(entry.m_sActor) && !identities.Contains(entry.m_sTarget))
				continue;
			if (matched == 20)
			{
				hasMore = true;
				break;
			}
			rows.Insert(entry.m_iSequence.ToString());
			rows.Insert(GC_SessionLogComponent.FormatEventTime(entry.m_fSeconds));
			rows.Insert(entry.m_sType);
			string people = entry.m_sActorName;
			if (!entry.m_sTargetName.IsEmpty())
				people += " > " + entry.m_sTargetName;
			rows.Insert(people);
			rows.Insert(detail);
			if (includePreview)
			{
				string summary = "";
				if (focused)
					summary = entry.m_sAdminSummary;
				rows.Insert(summary);
			}
			next = entry.m_iSequence;
			matched++;
		}
		if (!hasMore)
			next = 0;
		if (matched == 0)
			status = "No matching events.";
		if (events.WasTruncated())
		{
			if (GC_SessionLogComponent.GetInstance())
				status += " Earlier events are in the server archive.";
			else
				status += " Earlier events expired.";
		}
	}
}
