//! One inert, local camera for the report and ballot. Never drive the character or the voice proxy.
modded class GC_LobbyPlayerController
{
	protected CameraBase m_GC_DebriefCamera;
	protected IEntity m_GC_LastVehicle;
	protected vector m_aGC_SpectatorView[4];
	protected float m_fGC_SpectatorFOV;

	//------------------------------------------------------------------------------------------------
	void GC_RememberSpectatorView()
	{
		if (!m_SpectatorCamera || GetGame().GetPlayerController() != this || !GC_LobbyGameMode.GetGameMode())
			return;
		m_SpectatorCamera.GetWorldCameraTransform(m_aGC_SpectatorView);
		m_fGC_SpectatorFOV = m_SpectatorCamera.GetVerticalFOV();
	}

	//------------------------------------------------------------------------------------------------
	//! Keep the last seat's hull out of the camera trace even if possession changes first.
	void GC_RememberDebriefSeat(IEntity from, IEntity to)
	{
		if (GetGame().GetPlayerController() != this || !GC_LobbyGameMode.GetGameMode())
			return;
		if (to && !to.FindComponent(GC_LobbySpectatorBodyComponent))
		{
			m_GC_LastVehicle = null;
			m_fGC_SpectatorFOV = 0;
		}
		else if (ChimeraCharacter.Cast(from) && !from.FindComponent(GC_LobbySpectatorBodyComponent))
			m_GC_LastVehicle = CompartmentAccessComponent.GetVehicleIn(from);
	}

	//------------------------------------------------------------------------------------------------
	//! Possession and the phase update can arrive in either order. The previous character's
	//! last position and view direction are already retained for the normal spectator handoff.
	protected void GC_CharacterOverview(GC_LobbyManager manager, out vector view[4])
	{
		vector focus = m_vSpectatorBodyPosition;
		vector heading = m_vLastCharacterViewDirection;
		IEntity vehicle = m_GC_LastVehicle;
		IEntity character = GetControlledEntity();
		if (character && !character.FindComponent(GC_LobbySpectatorBodyComponent))
		{
			focus = character.GetOrigin() + "0 1 0";
			vehicle = CompartmentAccessComponent.GetVehicleIn(character);
			if (!m_bLastCharacterViewValid)
				heading = character.GetTransformAxis(2);
		}
		else if (focus == vector.Zero && m_bLastCharacterViewValid)
			focus = m_vLastCharacterEyePosition;
		if (focus == vector.Zero)
		{
			// A postgame join has no last view.
			Math3D.AnglesToMatrix("0 -55 0", view);
			view[3] = manager.GetSpectatorMapCenter();
			return;
		}

		heading[1] = 0;
		if (heading.LengthSq() < 0.001)
			heading = vector.Forward;
		heading.Normalize();
		TraceSphere trace = new TraceSphere();
		trace.Radius = 0.15;
		trace.Start = focus;
		if (vehicle)
		{
			trace.Exclude = vehicle;
			trace.Start = focus + "0 1.5 0";
		}
		// Frame the player from roughly 60 degrees above the battlefield.
		vector overhead = focus + "0 38 0";
		vector setback = heading * 22;
		trace.End = overhead - setback;
		trace.Flags = TraceFlags.WORLD | TraceFlags.ENTS;
		trace.LayerMask = TRACE_LAYER_CAMERA;
		float fraction = ChimeraCharacter.TraceMoveWithoutCharacters(GetWorld(), trace);
		view[3] = vector.Lerp(trace.Start, trace.End, fraction);
		if (fraction < 1)
		{
			// Prefer the clearer angle near buildings, without looking through a roof.
			trace.End = overhead + setback;
			float opposite = ChimeraCharacter.TraceMoveWithoutCharacters(GetWorld(), trace);
			if (opposite > fraction)
				view[3] = vector.Lerp(trace.Start, trace.End, opposite);
		}
		Math3D.AnglesToMatrix((focus - view[3]).VectorToAngles(), view);
	}

	//------------------------------------------------------------------------------------------------
	void GC_OpenDebriefView()
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		CameraManager cameras = GetGame().GetCameraManager();
		if (!manager || !cameras || GetGame().GetPlayerController() != this || manager.GetLobbyPhase() != SCR_EGameModeState.POSTGAME)
			return;
		if (!m_GC_DebriefCamera)
		{
			if (m_SpectatorCamera)
			{
				GC_RememberSpectatorView();
				m_bSpectatorPresentationRequested = false;
				DestroySpectatorCamera();
			}
			m_GC_DebriefCamera = CameraBase.Cast(GetGame().SpawnEntity(CameraBase));
			if (!m_GC_DebriefCamera)
				return;
			if (m_fGC_SpectatorFOV > 0)
			{
				m_GC_DebriefCamera.SetTransform(m_aGC_SpectatorView);
				m_GC_DebriefCamera.SetVerticalFOV(m_fGC_SpectatorFOV);
			}
			else
			{
				vector view[4];
				GC_CharacterOverview(manager, view);
				m_GC_DebriefCamera.SetTransform(view);
				m_GC_DebriefCamera.SetVerticalFOV(cameras.GetThirdPersonFOV());
			}
		}
		GC_ActivateDebriefView();
		GC_ReconcileDebriefView();
	}

	//------------------------------------------------------------------------------------------------
	//! The native player camera can activate again as a new main entity finishes spawning.
	void GC_ReconcileDebriefView()
	{
		if (!m_GC_DebriefCamera)
			return;
		GetGame().GetCallqueue().Remove(GC_ActivateDebriefView);
		GetGame().GetCallqueue().CallLater(GC_ActivateDebriefView, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ActivateDebriefView()
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!m_GC_DebriefCamera || !mode || mode.GetState() != SCR_EGameModeState.POSTGAME
			|| GetGame().GetPlayerController() != this || m_bEditorOpen)
			return;
		CameraManager cameras = GetGame().GetCameraManager();
		if (cameras && cameras.CurrentCamera() != m_GC_DebriefCamera)
			cameras.SetCamera(m_GC_DebriefCamera);
	}

	//------------------------------------------------------------------------------------------------
	void GC_CloseDebriefView()
	{
		m_fGC_SpectatorFOV = 0;
		m_GC_LastVehicle = null;
		if (!m_GC_DebriefCamera)
			return;
		GetGame().GetCallqueue().Remove(GC_ActivateDebriefView);
		CameraManager cameras = GetGame().GetCameraManager();
		if (cameras && cameras.CurrentCamera() == m_GC_DebriefCamera && GetGame().GetPlayerController() == this && GetPlayerCamera())
			cameras.SetCamera(GetPlayerCamera());
		delete m_GC_DebriefCamera;
	}
}
