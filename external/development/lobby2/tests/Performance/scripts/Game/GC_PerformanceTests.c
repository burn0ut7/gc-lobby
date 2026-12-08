//! Explicit development checks, outside the release addon. No automatic execution.
class GC_PerformanceRecorderProbe : GC_TelemetryRecorder
{
	void Prepare(GC_SessionLogComponent logs)
	{
		m_Logs = logs;
		m_sRecordingId = "performance-test-" + PersistenceIdUtils.Generate();
		m_fByteLimit = 1048576;
		m_fFrom = Now();
		m_fLastFlush = m_fFrom;
		m_bRunning = true;
		FileIO.MakeDirectory(OUTBOX);
	}

	string RunPublicationCase()
	{
		for (int index; index < 3; index++)
		{
			JsonSaveContext record = BeginRecord("test-before");
			record.WriteValue("index", index);
			CommitRecord(record);
		}
		// Exercise both numeric row layouts alongside cold records.
		CommitState(1, vector.Zero, vector.Zero, vector.Zero, null, false, 0);
		GC_SpectatorSample character = new GC_SpectatorSample();
		CommitState(2, vector.Zero, vector.Zero, vector.Zero, character, false, 0);
		int queuedBytes = m_iQueuedBytes;
		Flush();
		if (!m_PendingBinary || m_iQueuedBytes != 0 || m_sPendingRecords.Length() - 2 + m_PendingBinary.GetNumericBytes() != queuedBytes)
			return "FAIL mixed batch byte accounting";
		if (m_sPending.IsEmpty() || m_iRecordCount != 0)
			return "FAIL freeze";
		// Production event callbacks remain accepted while publication is pending.
		for (int next; next < 4; next++)
		{
			JsonSaveContext entry = BeginRecord("test-during");
			entry.WriteValue("index", next);
			CommitRecord(entry);
		}
		CommitMapSnapshot("{\"faction\":\"test\",\"shapes\":[],\"markers\":[]}");
		Close();
		if (!m_bSealed || m_iRevision != 2 || m_iSequence != 10 || m_bPublicationFailed)
			return "FAIL close " + Report();
		return "PASS " + m_sRecordingId + " " + Report();
	}

	string RunFailureCase()
	{
		CommitRecord(BeginRecord("before-failure"));
		Flush();
		string path = string.Format("%1/%2-telemetry-0.l2t", OUTBOX, m_sRecordingId);
		// A directory cannot be opened as the ready-marker file.
		FileIO.MakeDirectory(path + ".ready");
		CommitRecord(BeginRecord("during-failure"));
		Flush(true);
		bool retained = m_bPublicationFailed && !m_bRunning && !m_bSealed && m_iRevision == 0
			&& m_PendingBinary && !m_sPendingRecords.IsEmpty() && m_iRecordCount == 1;
		return string.Format("readyFailureRetained=%1 path=%2", retained, path);
	}
}

modded class GC_LobbyManager
{
	//! Exercise the normal client capture listener and server reporter in local Play.
	bool GC_TestVoiceCapture(bool radio)
	{
		PlayerController player = GetGame().GetPlayerController();
		if (RplSession.Mode() != RplMode.None || !player || !SCR_Global.IsAdmin(player.GetPlayerId()) || GetLobbyPhase() != SCR_EGameModeState.GAME)
			return false;
		IEntity body = player.GetControlledEntity();
		if (!body || body.FindComponent(GC_LobbySpectatorBodyComponent))
			return false;
		SCR_VoNComponent voice = SCR_VoNComponent.Cast(body.FindComponent(SCR_VoNComponent));
		if (!voice)
			return false;
		BaseTransceiver transmitter;
		if (radio)
		{
			array<BaseRadioComponent> radios;
			GC_SpectatorRadio.GetRadios(body, radios);
			foreach (BaseRadioComponent item : radios)
			{
				if (item.TransceiversCount() > 0)
				{
					transmitter = item.GetTransceiver(0);
					break;
				}
			}
			if (!transmitter)
				return false;
		}
		voice.m_OnCaptureVON.Invoke(transmitter);
		return true;
	}

	string GC_TestStatsPublication()
	{
		string directory = "$profile:Lobby2PerformanceTests";
		FileIO.MakeDirectory(directory);
		string path = directory + "/" + PersistenceIdUtils.Generate() + ".json";
		string payload = "{\"revision\":1}";
		bool awaiting;
		if (!GC_StatsOutbox.PublishPending(path, payload, true, awaiting) || !awaiting || FileIO.FileExists(path + ".ready"))
			return "FAIL premature marker or failed write";
		if (!GC_StatsOutbox.WritePayload(path, "{\"revision\":2}"))
			return "FAIL corruption setup";
		if (GC_StatsOutbox.PublishPending(path, payload, false, awaiting) || awaiting || FileIO.FileExists(path + ".ready"))
			return "FAIL corrupt readback published";
		if (!GC_StatsOutbox.PublishPending(path, payload, true, awaiting) || !awaiting)
			return "FAIL retry write";
		if (!GC_StatsOutbox.PublishPending(path, payload, false, awaiting) || awaiting)
			return "FAIL drain during deferred publication";
		if (!GC_StatsOutbox.VerifyPayload(path, payload) || !GC_StatsOutbox.VerifyPayload(path + ".ready", "ready"))
			return "FAIL retry content";
		return "PASS verified retry and drain";
	}

	string GC_TestTelemetryReadyFailure()
	{
		GC_PerformanceRecorderProbe probe = new GC_PerformanceRecorderProbe();
		probe.Prepare(GC_SessionLogComponent.GetInstance());
		return probe.RunFailureCase();
	}

	string GC_TestTelemetryPublication()
	{
		GC_SessionLogComponent logs = GC_SessionLogComponent.GetInstance();
		if (!Replication.IsServer() || !logs)
			return "BLOCKED: authority/session logs required";
		GC_PerformanceRecorderProbe probe = new GC_PerformanceRecorderProbe();
		probe.Prepare(logs);
		return probe.RunPublicationCase();
	}

	string GC_TestTelemetryBinary()
	{
		string directory = "$profile:Lobby2PerformanceTests";
		FileIO.MakeDirectory(directory);
		string path = directory + "/" + PersistenceIdUtils.Generate() + ".l2t";
		GC_TelemetryBinaryBatch batch = new GC_TelemetryBinaryBatch();
		GC_SpectatorSample sample = new GC_SpectatorSample();
		for (int index; index < 512; index++)
			batch.Add(index + 1, index * 200, 1, "1 2 3", "4 5 6", "7 8 9", sample, false, 0);
		int steps;
		int result;
		while (result == 0 && steps < 2048)
		{
			result = batch.SaveVerifiedStep(path, "{}", "[]");
			steps++;
		}
		if (result != 1 || steps <= 19)
			return string.Format("FAIL large batch result=%1 steps=%2", result, steps);
		GC_TelemetryBinaryBatch empty = new GC_TelemetryBinaryBatch();
		if (!empty.SaveVerified(path + ".empty", "{}", "[]"))
			return "FAIL empty tables";
		// No directory exists below this freshly generated filename.
		if (empty.SaveVerifiedStep(path + "/missing/file.l2t", "{}", "[]") != -1)
			return "FAIL write failure not reported";
		if (!empty.SaveVerified(path + ".retry", "{}", "[]"))
			return "FAIL retry after failed open";
		// Even with time remaining, the production slice yields after closing.
		if (empty.SaveVerifiedSlice(path + ".corrupt", "{}", "[]", System.GetTickCount(), 10000) != 0)
			return "FAIL readback did not yield";
		FileHandle corrupt = FileIO.OpenFile(path + ".corrupt", FileMode.WRITE);
		corrupt.Write("bad");
		corrupt.Close();
		if (empty.SaveVerifiedStep(path + ".corrupt", "{}", "[]") != -1)
			return "FAIL corrupt readback accepted";
		return string.Format("PASS steps=%1 bytes=%2 path=%3", steps, batch.GetNumericBytes(), path);
	}
}
