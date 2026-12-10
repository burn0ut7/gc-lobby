//! Native editor lifecycle, placement and movement observations for one connected editor owner.
class GC_GameMasterAudit
{
	protected GC_LobbyManager m_Lobby;
	protected SCR_TransformingEditorComponent m_Transforming;
	protected SCR_EditorManagerEntity m_Editor;
	protected SCR_EditorModeEntity m_Mode;
	protected SCR_PossessingManagerComponent m_Possessing;
	protected SCR_PlacingEditorComponent m_Placing;
	protected bool m_bEntered;

	void Start(GC_LobbyManager lobby, SCR_EditorManagerEntity editor)
	{
		m_Lobby = lobby;
		m_Editor = editor;
		m_Editor.GetOnOpenedServer().Insert(QueueEntry);
		m_Editor.GetOnOpenedServerCallback().Insert(QueueEntry);
		m_Editor.GetOnClosedServer().Insert(ResetEntry);
		m_Editor.GetOnModeAdd().Insert(OnModeAdded);
		m_Editor.GetOnModeRemove().Insert(OnModeRemoved);
		OnModeAdded(m_Editor.FindModeEntity(EEditorMode.EDIT));
		CheckEntry();
	}

	void Stop()
	{
		GetGame().GetCallqueue().Remove(CheckEntry);
		UnbindMode();
		if (!m_Editor)
			return;
		m_Editor.GetOnOpenedServer().Remove(QueueEntry);
		m_Editor.GetOnOpenedServerCallback().Remove(QueueEntry);
		m_Editor.GetOnClosedServer().Remove(ResetEntry);
		m_Editor.GetOnModeAdd().Remove(OnModeAdded);
		m_Editor.GetOnModeRemove().Remove(OnModeRemoved);
		m_Editor = null;
	}

	protected void OnModeAdded(SCR_EditorModeEntity mode)
	{
		if (!mode || mode != m_Editor.FindModeEntity(EEditorMode.EDIT) || mode == m_Mode)
			return;
		UnbindMode();
		m_Mode = mode;
		m_Possessing = SCR_PossessingManagerComponent.GetInstance();
		if (m_Possessing)
			m_Possessing.GetOnPossessed().Insert(OnPossessed);
		m_Mode.GetOnActivateServer().Insert(QueueEntry);
		m_Mode.GetOnDeactivateServer().Insert(ResetEntry);
		m_Placing = SCR_PlacingEditorComponent.Cast(m_Mode.FindComponent(SCR_PlacingEditorComponent));
		if (m_Placing)
			m_Placing.GetOnPlaceEntityServer().Insert(OnPlaced);
		m_Transforming = SCR_TransformingEditorComponent.Cast(m_Mode.FindComponent(SCR_TransformingEditorComponent));
		if (m_Transforming)
			m_Transforming.GetOnTransformationConfirmServer().Insert(OnTransformed);
	}

	protected void OnModeRemoved(SCR_EditorModeEntity mode)
	{
		if (mode == m_Mode)
			UnbindMode();
	}

	protected void UnbindMode()
	{
		if (m_Possessing)
			m_Possessing.GetOnPossessed().Remove(OnPossessed);
		m_Possessing = null;
		GetGame().GetCallqueue().Remove(AuditMoved);
		if (m_Placing)
			m_Placing.GetOnPlaceEntityServer().Remove(OnPlaced);
		m_Placing = null;
		if (m_Transforming)
			m_Transforming.GetOnTransformationConfirmServer().Remove(OnTransformed);
		m_Transforming = null;
		if (m_Mode)
		{
			m_Mode.GetOnActivateServer().Remove(QueueEntry);
			m_Mode.GetOnDeactivateServer().Remove(ResetEntry);
		}
		m_Mode = null;
		ResetEntry();
	}

	protected void QueueEntry()
	{
		GetGame().GetCallqueue().Remove(CheckEntry);
		// The server toggle precedes the owner's asynchronous opening/mode transition.
		GetGame().GetCallqueue().CallLater(CheckEntry, 0, false, 20);
	}

	protected void ResetEntry()
	{
		GetGame().GetCallqueue().Remove(CheckEntry);
		m_bEntered = false;
	}

	protected void CheckEntry(int attempts = 0)
	{
		if (m_bEntered || GC_LobbyManager.GetManager() != m_Lobby)
			return;
		SCR_PlayerController controller = GetOwner(m_Editor);
		if (!controller)
		{
			if (attempts > 0)
				GetGame().GetCallqueue().CallLater(CheckEntry, 100, false, attempts - 1);
			return;
		}
		m_bEntered = true;
		int playerId = controller.GetPlayerId();
		GC_AdminActionLogger.Log(playerId, "gm-enter", "mode=EDIT", "applied", playerId);
	}

	protected void OnPlaced(int prefabId, SCR_EditableEntityComponent editable, int playerId)
	{
		SCR_PlayerController controller = GetOwner(m_Editor);
		if (!controller || playerId != controller.GetPlayerId() || GC_LobbyManager.GetManager() != m_Lobby || !editable)
			return;
		IEntity entity = editable.GetOwner();
		if (!entity || entity.IsDeleted())
			return;
		GC_AdminActionLogger.Log(playerId, "gm-spawn", "entity=" + GC_AdminGearAudit.Entity(entity), "applied",
			targetLabel: TargetLabel(entity));
	}

	protected void OnTransformed(set<SCR_EditableEntityComponent> edited, map<SCR_EditableEntityComponent, vector> startingPositions)
	{
		SCR_PlayerController controller = GetOwner(m_Editor);
		if (!controller || GC_LobbyManager.GetManager() != m_Lobby || !edited || !startingPositions)
			return;
		array<ref GC_GameMasterMovedTarget> targets = {};
		bool waitForOwner;
		foreach (SCR_EditableEntityComponent editable : edited)
		{
			vector origin;
			vector current;
			if (!editable || !startingPositions.Find(editable, origin) || !editable.GetPos(current))
				continue;
			GC_GameMasterMovedTarget target = new GC_GameMasterMovedTarget();
			target.m_Editable = editable;
			target.m_vOrigin = origin;
			target.m_vConfirmed = current;
			IEntity entity = editable.GetOwner();
			target.m_bOwnerCanMove = ChimeraCharacter.Cast(entity) && entity.GetRootParent() == entity
				&& vector.Distance(origin, current) < 0.05;
			waitForOwner = waitForOwner || target.m_bOwnerCanMove;
			targets.Insert(target);
		}
		if (waitForOwner)
			GetGame().GetCallqueue().CallLater(AuditMoved, 150, false, controller, targets);
		else
			AuditMoved(controller, targets);
	}

	protected void AuditMoved(SCR_PlayerController controller, array<ref GC_GameMasterMovedTarget> targets)
	{
		if (!controller || GetOwner(m_Editor) != controller || GC_LobbyManager.GetManager() != m_Lobby)
			return;
		string detail;
		string label;
		int changed;
		IEntity controlled = controller.GetControlledEntity();
		IEntity controlledRoot;
		if (controlled)
			controlledRoot = controlled.GetRootParent();
		foreach (GC_GameMasterMovedTarget target : targets)
		{
			if (!target.m_Editable)
				continue;
			vector current = target.m_vConfirmed;
			if (target.m_bOwnerCanMove)
			{
				// Native movement for owned characters can arrive after the server's confirmation.
				// Require a clear displacement before attributing a delayed position update.
				if (!target.m_Editable.GetPos(current) || vector.Distance(target.m_vConfirmed, current) < 2)
					continue;
			}
			IEntity entity = target.m_Editable.GetOwner();
			if (!entity || entity.IsDeleted() || vector.Distance(target.m_vOrigin, current) < 0.05)
				continue;
			if (!changed)
				label = TargetLabel(entity);
			bool self = entity == controlled || entity == controlledRoot;
			detail += string.Format(" self=%1 from=%2 to=%3 entity=%4", self, target.m_vOrigin, current, GC_AdminGearAudit.Entity(entity));
			changed++;
		}
		if (!changed)
			return;
		if (changed > 1)
			label += string.Format(" (+%1 more)", changed - 1);
		GC_AdminActionLogger.Log(controller.GetPlayerId(), "gm-move", string.Format("count=%1%2", changed, detail), "applied",
			targetLabel: label);
	}

	static SCR_PlayerController GetOwner(SCR_EditorManagerEntity editor)
	{
		if (!Replication.IsServer() || !GC_LobbyManager.GetManager() || !editor
			|| !editor.IsOpened() || editor.GetCurrentMode() != EEditorMode.EDIT)
			return null;
		int playerId = editor.GetPlayerID();
		PlayerManager players = GetGame().GetPlayerManager();
		if (playerId <= 0 || !players.IsPlayerConnected(playerId))
			return null;
		return SCR_PlayerController.Cast(players.GetPlayerController(playerId));
	}

	static string TargetLabel(IEntity entity)
	{
		GC_LobbyManager lobby = GC_LobbyManager.GetManager();
		if (entity && lobby)
		{
			PlayerManager players = GetGame().GetPlayerManager();
			int playerId = players.GetPlayerIdFromControlledEntity(entity);
			if (playerId > 0)
				return players.GetPlayerName(playerId);
			GC_Slot slot = lobby.GetSlotByEntity(entity);
			if (slot)
				return SlotLabel(slot);
		}
		return UnitLabel(entity);
	}

	static string SlotLabel(GC_Slot slot)
	{
		if (slot.HasClaim() && !slot.GetCachedPlayerName().IsEmpty())
			return slot.GetCachedPlayerName();
		SCR_UIInfo role = GC_Slot.GetPrefabRoleInfo(slot.GetAuthoredPrefab());
		if (role && !role.GetName().IsEmpty())
			return WidgetManager.Translate(role.GetName());
		return FilePath.StripExtension(FilePath.StripPath(slot.GetAuthoredPrefab()));
	}

	protected void OnPossessed(int playerId, IEntity controlled, IEntity mainEntity, bool possessing)
	{
		if (!possessing || !m_Editor || m_Editor.GetPlayerID() != playerId || !ChimeraCharacter.Cast(controlled)
			|| !m_Lobby || GC_LobbyManager.GetManager() != m_Lobby || !SCR_Global.IsAdmin(playerId))
			return;
		GC_AdminActionLogger.Log(playerId, "gm-take-control", "unit=" + GC_AdminGearAudit.Entity(controlled), "applied",
			targetLabel: UnitLabel(controlled));
	}

	protected static string UnitLabel(IEntity entity)
	{
		SCR_EditableEntityComponent editable = SCR_EditableEntityComponent.GetEditableEntity(entity);
		if (editable)
		{
			string name = editable.GetDisplayName();
			if (!name.IsEmpty())
				return WidgetManager.Translate(name);
		}
		return FilePath.StripExtension(FilePath.StripPath(SCR_ResourceNameUtils.GetPrefabName(entity)));
	}
}

class GC_GameMasterMovedTarget
{
	SCR_EditableEntityComponent m_Editable;
	vector m_vOrigin;
	vector m_vConfirmed;
	bool m_bOwnerCanMove;
}

modded class GC_LobbyManager
{
	protected SCR_EditorManagerCore m_GC_EditorCore;
	protected ref map<int, ref GC_GameMasterAudit> m_GC_GmAudits = new map<int, ref GC_GameMasterAudit>();

	void GC_StartGameMasterAudit()
	{
		if (!Replication.IsServer() || GetManager() != this || m_GC_EditorCore)
			return;
		m_GC_EditorCore = SCR_EditorManagerCore.Cast(SCR_EditorManagerCore.GetInstance(SCR_EditorManagerCore));
		if (!m_GC_EditorCore)
			return;
		m_GC_EditorCore.Event_OnEditorManagerCreatedServer.Insert(GC_OnEditorCreated);
		m_GC_EditorCore.Event_OnEditorManagerDeletedServer.Insert(GC_OnEditorDeleted);
		array<SCR_EditorManagerEntity> editors = {};
		m_GC_EditorCore.GetEditorEntities(editors);
		foreach (SCR_EditorManagerEntity editor : editors)
			GC_OnEditorCreated(editor);
	}

	protected void GC_OnEditorCreated(SCR_EditorManagerEntity editor)
	{
		if (!editor || GetManager() != this)
			return;
		int playerId = editor.GetPlayerID();
		GC_OnEditorDeleted(editor);
		GC_GameMasterAudit audit = new GC_GameMasterAudit();
		m_GC_GmAudits.Insert(playerId, audit);
		audit.Start(this, editor);
	}

	protected void GC_OnEditorDeleted(SCR_EditorManagerEntity editor)
	{
		int playerId = editor.GetPlayerID();
		GC_GameMasterAudit audit = m_GC_GmAudits.Get(playerId);
		if (audit)
			audit.Stop();
		m_GC_GmAudits.Remove(playerId);
	}

	void GC_StopGameMasterAudits()
	{
		if (m_GC_EditorCore)
		{
			m_GC_EditorCore.Event_OnEditorManagerCreatedServer.Remove(GC_OnEditorCreated);
			m_GC_EditorCore.Event_OnEditorManagerDeletedServer.Remove(GC_OnEditorDeleted);
			m_GC_EditorCore = null;
		}
		foreach (GC_GameMasterAudit audit : m_GC_GmAudits)
			audit.Stop();
		m_GC_GmAudits.Clear();
	}
}
