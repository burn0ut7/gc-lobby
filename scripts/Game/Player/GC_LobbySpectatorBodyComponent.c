[ComponentEditorProps(category: "GC Lobby/Player", description: "Disables visibility and physics on the dedicated spectator body")]
class GC_LobbySpectatorBodyComponentClass : ScriptComponentClass
{
}

class GC_LobbySpectatorBodyComponent : ScriptComponent
{
	// Owner teleports replicate back later. Keep a second simultaneous jump
	// from choosing the same point before the first body has moved.
	protected vector m_vFollowDestination;
	protected float m_fFollowDestinationExpiry;

	//------------------------------------------------------------------------------------------------
	void ReserveFollowDestination(vector position)
	{
		m_vFollowDestination = position;
		// A dropped unreliable move must not reserve empty space indefinitely.
		m_fFollowDestinationExpiry = GetGame().GetWorld().GetWorldTime() + 1500;
	}

	//------------------------------------------------------------------------------------------------
	bool IsFollowingTo(vector position, float distanceSq)
	{
		return vector.DistanceSq(m_vFollowDestination, position) < distanceSq
			&& GetGame().GetWorld().GetWorldTime() < m_fFollowDestinationExpiry;
	}

	//------------------------------------------------------------------------------------------------
	protected void ConfigureSpectatorBody()
	{
		if (!GC_LobbyManager.GetManager())
			return;
		// Replicated character initialization restores visibility after EOnInit.
		// The call queue also runs for remote proxies without frame callbacks.
		GetOwner().ClearFlags(EntityFlags.VISIBLE, true);
		// Keep native storage and radio processing, but never expose an equipment
		// inventory or drive this invisible body with ordinary character controls.
		SCR_InventoryStorageManagerComponent inventory = SCR_InventoryStorageManagerComponent.Cast(GetOwner().FindComponent(SCR_InventoryStorageManagerComponent));
		if (inventory)
			inventory.AllowInventoryAccess(false);
		DisableCharacterControls();
		OnControlChanged(GetOwner(), true);
		// This dedicated body is a voice listener, never a physical participant.
		CharacterAnimationComponent animation = CharacterAnimationComponent.Cast(GetOwner().FindComponent(CharacterAnimationComponent));
		if (animation)
			animation.PhysicsEnableGravity(false);
		Physics physics = GetOwner().GetPhysics();
		if (physics)
		{
			physics.SetVelocity(vector.Zero);
			physics.SetAngularVelocity(vector.Zero);
			physics.EnableGravity(false);
			physics.ChangeSimulationState(SimulationState.NONE);
			physics.SetActive(ActiveState.INACTIVE);
			physics.SetInteractionLayer(0);
			for (int i; i < physics.GetNumGeoms(); i++)
				physics.SetGeomInteractionLayer(i, 0);
		}
		SCR_CharacterDamageManagerComponent damage = SCR_CharacterDamageManagerComponent.Cast(GetOwner().FindComponent(SCR_CharacterDamageManagerComponent));
		if (damage && Replication.IsServer())
			damage.EnableDamageHandling(false);
	}

	//------------------------------------------------------------------------------------------------
	//! Reapply when native phase/menu handling changes the local control flags.
	void DisableCharacterControls()
	{
		if (!GC_LobbyManager.GetManager())
			return;
		CharacterControllerComponent controller = CharacterControllerComponent.Cast(GetOwner().FindComponent(CharacterControllerComponent));
		if (!controller)
			return;
		controller.SetDisableMovementControls(true);
		controller.SetDisableWeaponControls(true);
		controller.SetDisableViewControls(true);
	}

	//------------------------------------------------------------------------------------------------
	//! The character registers this separate shortcut immediately before firing its possession invoker.
	protected void OnControlChanged(IEntity owner, bool controlled)
	{
		if (!controlled || owner != SCR_PlayerController.GetLocalControlledEntity() || !GC_LobbyManager.GetManager())
			return;

		SCR_CharacterControllerComponent controller = SCR_CharacterControllerComponent.Cast(owner.FindComponent(SCR_CharacterControllerComponent));
		if (controller)
			GetGame().GetInputManager().RemoveActionListener("CharacterNextWeapon", EActionTrigger.DOWN, controller.ActionNextWeapon);

		GC_LobbyWeaponSwitchingUI slots = GC_LobbyWeaponSwitchingUI.Cast(SCR_WeaponSwitchingBaseUI.GetWeaponSwitchingBaseUI());
		if (slots)
			slots.CancelForSpectator();
	}

	//------------------------------------------------------------------------------------------------
	override protected void EOnInit(IEntity owner)
	{
		SCR_CharacterControllerComponent controller = SCR_CharacterControllerComponent.Cast(owner.FindComponent(SCR_CharacterControllerComponent));
		if (controller)
			controller.m_OnControlledByPlayer.Insert(OnControlChanged);
		GetGame().GetCallqueue().CallLater(ConfigureSpectatorBody, 0);
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnDelete(IEntity owner)
	{
		SCR_CharacterControllerComponent controller = SCR_CharacterControllerComponent.Cast(owner.FindComponent(SCR_CharacterControllerComponent));
		if (controller)
			controller.m_OnControlledByPlayer.Remove(OnControlChanged);
		if (GetGame())
		{
			GetGame().GetCallqueue().Remove(ConfigureSpectatorBody);
		}
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		SetEventMask(owner, EntityEvent.INIT);
	}
}
