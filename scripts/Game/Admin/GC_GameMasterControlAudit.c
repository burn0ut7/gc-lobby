//! The stock action component provides no result invoker. Only observe native actions
//! executed for a connected GC Lobby Game Master and leave the inherited dispatch intact.
modded class SCR_ContextActionsEditorComponent
{
	override protected void ActionPerform(SCR_BaseEditorAction action, SCR_EditableEntityComponent hoveredEntityComponent,
		set<SCR_EditableEntityComponent> selectedEntityComponents, vector cursorWorldPosition, int flags, int param)
	{
		SCR_PlayerController controller = GC_GameMasterAudit.GetOwner(GetManager());
		if (!controller)
		{
			super.ActionPerform(action, hoveredEntityComponent, selectedEntityComponents, cursorWorldPosition, flags, param);
			return;
		}
		bool possess = SCR_TakeControlContextAction.Cast(action) != null;
		bool heal = SCR_HealEntitiesContextAction.Cast(action) != null;
		bool remove = SCR_DeleteSelectedContextAction.Cast(action) != null;
		bool resupply = SCR_ResupplyContextAction.Cast(action) != null;
		IEntity previous;
		array<ref GC_GameMasterActionTarget> targets;
		GC_GameMasterResupplyAudit supply;
		if (possess && param == controller.GetPlayerId())
			previous = controller.GetControlledEntity();
		if ((heal || remove) && selectedEntityComponents)
		{
			targets = {};
			SCR_SelectedEntitiesContextAction selectedAction = SCR_SelectedEntitiesContextAction.Cast(action);
			foreach (SCR_EditableEntityComponent editable : selectedEntityComponents)
			{
				if (editable && editable.GetOwner() && selectedAction.CanBePerformed(editable, cursorWorldPosition, 0))
					targets.Insert(new GC_GameMasterActionTarget(editable.GetOwner()));
			}
		}
		if (resupply)
			supply = new GC_GameMasterResupplyAudit(GetManager(), controller);

		GC_GameMasterResupplyAudit enclosing = GC_GameMasterResupplyAudit.s_Dispatch;
		if (supply)
			GC_GameMasterResupplyAudit.s_Dispatch = supply;
		super.ActionPerform(action, hoveredEntityComponent, selectedEntityComponents, cursorWorldPosition, flags, param);
		GC_GameMasterResupplyAudit.s_Dispatch = enclosing;

		if (!controller || GC_GameMasterAudit.GetOwner(GetManager()) != controller)
			return;
		int playerId = controller.GetPlayerId();
		if (possess && param == playerId)
		{
			IEntity controlled = controller.GetControlledEntity();
			if (ChimeraCharacter.Cast(controlled) && !controlled.IsDeleted() && controlled != previous && controller.IsPossessing())
				GC_AdminActionLogger.Log(playerId, "gm-take-control", "unit=" + GC_AdminGearAudit.Entity(controlled), "applied",
					targetLabel: GC_GameMasterAudit.TargetLabel(controlled));
		}
		if (!targets)
			return;
		GC_LobbyManager lobby = GC_LobbyManager.GetManager();
		if (remove)
			GetGame().GetCallqueue().CallLater(GC_AuditSelectionEffect, 100, false, lobby, controller, targets, true);
		else
			GC_AuditSelectionEffect(lobby, controller, targets, false);
	}

	protected void GC_AuditSelectionEffect(GC_LobbyManager lobby, SCR_PlayerController controller,
		array<ref GC_GameMasterActionTarget> targets, bool remove)
	{
		if (!lobby || lobby != GC_LobbyManager.GetManager() || !controller)
			return;
		int playerId = controller.GetPlayerId();
		PlayerManager players = GetGame().GetPlayerManager();
		if (!players.IsPlayerConnected(playerId) || players.GetPlayerController(playerId) != controller)
			return;
		string detail;
		string firstLabel;
		int changed;
		foreach (GC_GameMasterActionTarget target : targets)
		{
			if ((remove && (!target.m_Entity || target.m_Entity.IsDeleted())) || (!remove && target.IsHealed()))
			{
				if (!changed)
					firstLabel = target.m_sLabel;
				detail += " entity=" + target.m_sDetail;
				changed++;
			}
		}
		if (!changed)
			return;
		if (changed > 1)
			firstLabel += string.Format(" (+%1 more)", changed - 1);
		string eventAction = "gm-heal";
		if (remove)
			eventAction = "gm-delete";
		GC_AdminActionLogger.Log(playerId, eventAction, string.Format("count=%1%2", changed, detail), "applied", targetLabel: firstLabel);
	}
}

class GC_GameMasterActionTarget
{
	IEntity m_Entity;
	string m_sLabel;
	string m_sDetail;

	void GC_GameMasterActionTarget(IEntity entity)
	{
		m_Entity = entity;
		m_sLabel = GC_GameMasterAudit.TargetLabel(entity);
		m_sDetail = GC_AdminGearAudit.Entity(entity);
	}

	bool IsHealed()
	{
		if (!m_Entity || m_Entity.IsDeleted())
			return false;
		SCR_DamageManagerComponent damage = SCR_DamageManagerComponent.Cast(m_Entity.FindComponent(SCR_DamageManagerComponent));
		return damage && damage.GetState() != EDamageState.DESTROYED && !damage.CanBeHealed();
	}
}
