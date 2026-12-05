//! Native self-teleport has no server result invoker. Confirm movement of the
//! same controlled unit/vehicle to the requested destination on authority.
modded class SCR_PlayersManagerEditorComponent
{
	override void RPC_TeleportPlayerToPositionServer(vector position)
	{
		SCR_PlayerController controller = GC_GameMasterAudit.GetOwner(GetManager());
		IEntity entity;
		vector origin;
		if (controller && SCR_Global.IsPositionWithinTerrainBounds(position)
			&& SCR_PossessingManagerComponent.GetPlayerMainEntity(controller.GetPlayerId()))
		{
			entity = GC_TeleportSubject(controller);
			if (entity)
				origin = entity.GetOrigin();
		}
		super.RPC_TeleportPlayerToPositionServer(position);
		if (entity && vector.Distance(origin, position) > 4)
		{
			GetGame().GetCallqueue().Remove(GC_VerifySelfTeleport);
			GC_VerifySelfTeleport(GC_LobbyManager.GetManager(), controller, entity, origin, position, 5);
		}
	}

	protected IEntity GC_TeleportSubject(SCR_PlayerController controller)
	{
		// Use the same controlled entity lookup as SCR_Global.TeleportPlayer.
		IEntity entity = GetGame().GetPlayerManager().GetPlayerControlledEntity(controller.GetPlayerId());
		if (!entity || entity.IsDeleted())
			return null;
		SCR_CompartmentAccessComponent access = SCR_CompartmentAccessComponent.Cast(entity.FindComponent(SCR_CompartmentAccessComponent));
		if (access && access.GetVehicle())
			return access.GetVehicle();
		return entity;
	}

	protected void GC_VerifySelfTeleport(GC_LobbyManager lobby, SCR_PlayerController controller, IEntity entity, vector origin,
		vector destination, int attempts)
	{
		if (!lobby || GC_LobbyManager.GetManager() != lobby || !controller || !entity
			|| GC_GameMasterAudit.GetOwner(GetManager()) != controller || GC_TeleportSubject(controller) != entity)
			return;
		vector current = entity.GetOrigin();
		if (vector.Distance(current, destination) <= 2 && vector.Distance(current, origin) > 2)
		{
			string detail = string.Format("self=1 from=%1 to=%2 entity=%3", origin, current, GC_AdminGearAudit.Entity(entity));
			GC_AdminActionLogger.Log(controller.GetPlayerId(), "gm-teleport", detail, "applied",
				targetLabel: GC_GameMasterAudit.TargetLabel(entity));
			return;
		}
		if (attempts > 0)
			GetGame().GetCallqueue().CallLater(GC_VerifySelfTeleport, 150, false, lobby, controller, entity, origin, destination, attempts - 1);
	}
}
