class GC_StatsRadioReporterComponentClass : ScriptComponentClass
{
}

//! Radio capture is local engine state. Report it in batches and label it client-reported.
class GC_StatsRadioReporterComponent : ScriptComponent
{
	protected float m_fLastSample;
	protected float m_fReportElapsed;
	protected float m_fRadioSeconds;
	protected float m_fServerReported;
	protected float m_fServerReceivedAt;
	protected bool m_bSentFinal;
	protected SCR_VoNComponent m_Capture;
	protected IEntity m_CaptureBody;
	protected float m_fLocalUntil;
	protected float m_fRadioUntil;
	protected float m_fVoiceReportAt = -1000;
	protected float m_fVoiceReceivedAt = -1000;
	protected int m_iVoiceMask;
	protected SCR_PlayerController m_LocalController;
	protected GC_LobbyManager m_Manager;
	protected bool m_bVoiceUpdateScheduled;
	protected bool m_bSampling;

	//------------------------------------------------------------------------------------------------
	//! Observe capture only; never change voice routing or record audio.
	protected void OnVoiceCapture(BaseTransceiver transmitter)
	{
		if (!m_CaptureBody || !m_LocalController || m_LocalController.GetControlledEntity() != m_CaptureBody)
			return;
		float now = GetGame().GetWorld().GetWorldTime();
		bool newChannel;
		if (transmitter)
		{
			newChannel = m_fRadioUntil <= now;
			m_fRadioUntil = now + 500;
		}
		else
		{
			newChannel = m_fLocalUntil <= now;
			m_fLocalUntil = now + 500;
		}
		if (newChannel || !m_bVoiceUpdateScheduled)
		{
			if (m_bVoiceUpdateScheduled)
				GetGame().GetCallqueue().Remove(ReportVoice);
			ReportVoice();
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void BindVoice(IEntity body, bool playback)
	{
		if (body && body.FindComponent(GC_LobbySpectatorBodyComponent))
			body = null;
		if (body != m_CaptureBody)
		{
			if (m_Capture)
				m_Capture.m_OnCaptureVON.Remove(OnVoiceCapture);
			GetGame().GetCallqueue().Remove(ReportVoice);
			m_bVoiceUpdateScheduled = false;
			m_Capture = null;
			m_CaptureBody = body;
			m_fLocalUntil = 0;
			m_fRadioUntil = 0;
			m_iVoiceMask = 0;
			if (body)
				m_Capture = SCR_VoNComponent.Cast(body.FindComponent(SCR_VoNComponent));
			if (m_Capture && playback)
				m_Capture.m_OnCaptureVON.Insert(OnVoiceCapture);
		}
	}

	protected void ReportVoice()
	{
		m_bVoiceUpdateScheduled = false;
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!mode || !mode.IsPlaybackTelemetryEnabled() || mode.GetState() != SCR_EGameModeState.GAME
			|| !m_LocalController || m_LocalController != GetGame().GetPlayerController()
			|| !m_CaptureBody || m_CaptureBody != m_LocalController.GetControlledEntity())
			return;
		float now = GetGame().GetWorld().GetWorldTime();
		int mask;
		if (now < m_fLocalUntil)
			mask |= 1;
		if (now < m_fRadioUntil)
			mask |= 2;
		if ((mask != m_iVoiceMask || (mask && now - m_fVoiceReportAt >= 500)) && now - m_fVoiceReportAt >= 75)
		{
			m_iVoiceMask = mask;
			m_fVoiceReportAt = now;
			Rpc(RpcAsk_Voice, Replication.FindItemId(m_CaptureBody), mask);
		}
		if (mask || m_iVoiceMask)
		{
			float next = m_fVoiceReportAt + 500;
			if (now < m_fLocalUntil)
				next = Math.Min(next, m_fLocalUntil);
			if (now < m_fRadioUntil)
				next = Math.Min(next, m_fRadioUntil);
			if (mask != m_iVoiceMask)
				next = m_fVoiceReportAt + 75;
			m_bVoiceUpdateScheduled = true;
			GetGame().GetCallqueue().CallLater(ReportVoice, Math.Max(1, Math.Ceil(next - now)));
		}
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_Voice(RplId bodyId, int mask)
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		PlayerController controller = PlayerController.Cast(GetOwner());
		if (!Replication.IsServer() || !mode || !mode.IsPlaybackTelemetryEnabled() || mode.GetState() != SCR_EGameModeState.GAME || !controller || mask < 0 || mask > 3)
			return;
		IEntity body = controller.GetControlledEntity();
		if (!body || bodyId == RplId.Invalid() || Replication.FindItemId(body) != bodyId)
			return;
		float now = GetGame().GetWorld().GetWorldTime();
		if (now - m_fVoiceReceivedAt < 50)
			return;
		m_fVoiceReceivedAt = now;
		GC_SessionLogComponent logs = GC_SessionLogComponent.GetInstance();
		if (logs)
			logs.ObserveVoice(controller.GetPlayerId(), body, mask);
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		if (GetGame())
		{
			GetGame().GetCallqueue().Remove(BindLocal);
			GetGame().GetCallqueue().Remove(SampleRadio);
			GetGame().GetCallqueue().Remove(ReportVoice);
		}
		if (m_LocalController)
			m_LocalController.m_OnControlledEntityChanged.Remove(OnBodyChanged);
		if (m_Manager)
			m_Manager.m_OnLobbyPhaseChanged.Remove(OnPhaseChanged);
		if (m_Capture)
			m_Capture.m_OnCaptureVON.Remove(OnVoiceCapture);
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (SCR_Global.IsEditMode())
			return;
		m_fServerReceivedAt = GetGame().GetWorld().GetWorldTime() * 0.001;
		if (RplSession.Mode() != RplMode.Dedicated)
			GetGame().GetCallqueue().CallLater(BindLocal, 1);
	}

	//------------------------------------------------------------------------------------------------
	protected void BindLocal()
	{
		PlayerController local = GetGame().GetPlayerController();
		if (local && local != GetOwner())
			return;
		m_Manager = GC_LobbyManager.GetManager();
		if (!local || !m_Manager)
		{
			GetGame().GetCallqueue().CallLater(BindLocal, 250);
			return;
		}
		m_LocalController = SCR_PlayerController.Cast(local);
		if (!m_LocalController)
			return;
		m_LocalController.m_OnControlledEntityChanged.Insert(OnBodyChanged);
		m_Manager.m_OnLobbyPhaseChanged.Insert(OnPhaseChanged);
		OnPhaseChanged(m_Manager.GetLobbyPhase());
	}

	protected void OnBodyChanged(IEntity from, IEntity to)
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!m_bSampling || !mode || m_LocalController != GetGame().GetPlayerController())
			to = null;
		BindVoice(to, mode && mode.IsPlaybackTelemetryEnabled());
	}

	protected void OnPhaseChanged(SCR_EGameModeState phase)
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		GC_SessionLogComponent logs = GC_SessionLogComponent.GetInstance();
		bool expired = logs && logs.IsDetailExpired();
		bool sampling = mode && mode.IsCollectionEnabled() && !expired && phase == SCR_EGameModeState.GAME;
		if (sampling != m_bSampling)
		{
			m_bSampling = sampling;
			if (sampling)
			{
				m_fLastSample = GetGame().GetWorld().GetWorldTime();
				GetGame().GetCallqueue().CallLater(SampleRadio, 250, true);
			}
			else
				GetGame().GetCallqueue().Remove(SampleRadio);
			OnBodyChanged(null, m_LocalController.GetControlledEntity());
		}
		if (!mode || !mode.IsCollectionEnabled() || expired)
			return;
		if (phase == SCR_EGameModeState.POSTGAME && !m_bSentFinal)
		{
			m_bSentFinal = true;
			Rpc(RpcAsk_RadioSeconds, m_fRadioSeconds);
		}
	}

	protected void SampleRadio()
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!mode || !mode.IsCollectionEnabled() || mode.GetState() != SCR_EGameModeState.GAME
			|| !m_LocalController || m_LocalController != GetGame().GetPlayerController())
			return;
		float now = GetGame().GetWorld().GetWorldTime();
		GC_SessionLogComponent logs = GC_SessionLogComponent.GetInstance();
		if (logs && logs.IsDetailExpired())
		{
			OnPhaseChanged(mode.GetState());
			return;
		}
		float elapsed = (now - m_fLastSample) * 0.001;
		m_fLastSample = now;
		m_fReportElapsed += elapsed;
		if (m_Capture && m_CaptureBody == m_LocalController.GetControlledEntity() && m_Capture.IsTransmitingRadio())
			m_fRadioSeconds += Math.Min(elapsed, 0.5);
		if (m_fReportElapsed >= 10)
		{
			m_fReportElapsed = 0;
			Rpc(RpcAsk_RadioSeconds, m_fRadioSeconds);
		}
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RadioSeconds(float cumulativeSeconds)
	{
		GC_MissionStatsComponent stats = GC_MissionStatsComponent.GetInstance();
		PlayerController controller = PlayerController.Cast(GetOwner());
		if (!Replication.IsServer() || !stats || !stats.AcceptsRadioReport() || !controller)
			return;
		float now = GetGame().GetWorld().GetWorldTime() * 0.001;
		float elapsed = Math.Max(0, now - m_fServerReceivedAt);
		float delta = cumulativeSeconds - m_fServerReported;
		if (!(delta >= 0 && delta <= 86400))
			return;
		GC_StatsPlayer record = stats.GetRecordedPlayer(controller.GetPlayerId());
		if (!record)
			return;
		float remaining = Math.Max(0, stats.GetDuration() - record.m_fRadioSecondsReported);
		stats.CreditRadio(record, Math.Min(delta, Math.Min(elapsed, remaining)), m_fServerReceivedAt, now);
		m_fServerReceivedAt = now;
		m_fServerReported = cumulativeSeconds;
	}
}
