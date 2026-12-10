//! Live gear requests run on the owning controller; caller identity is never supplied by the client.
modded class GC_LobbyPlayerController
{
	protected bool m_bGC_GearPending;
	protected bool m_bGC_GearServerBusy;
	protected int m_iGC_GearRequestRevision;
	protected RplId m_GC_GearCrate;
	protected IEntity m_GC_NearestCrate;
	protected float m_fGC_NearestDistance;
	protected int m_iGC_GearAuditRequest;
	protected bool m_bGC_GearAuditOpen;
	protected ResourceName m_sGC_GearAmountPrefab;
	protected int m_iGC_GearAmount;
	protected int m_iGC_GearAdded;
	protected int m_iGC_AuditAdded;
	protected string m_sGC_AuditItem;
	protected string m_sGC_AuditActor;
	protected SCR_InventoryStorageManagerComponent m_GC_GearAuditInventory;
	protected GC_LobbyGameMode m_GC_GearAuditMode;

	//------------------------------------------------------------------------------------------------
	override protected void OnInit(IEntity owner)
	{
		super.OnInit(owner);
		GC_BindGearAudit();
	}

	//------------------------------------------------------------------------------------------------
	override void OnControlledEntityChanged(IEntity from, IEntity to)
	{
		GC_UnbindGearAudit();
		super.OnControlledEntityChanged(from, to);
		GC_BindGearAudit();
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_BindGearAudit()
	{
		GC_UnbindGearAudit();
		IEntity body = GetControlledEntity();
		if (!Replication.IsServer() || !GC_LobbyManager.GetManager() || !body)
			return;
		m_GC_GearAuditInventory = SCR_InventoryStorageManagerComponent.Cast(body.FindComponent(SCR_InventoryStorageManagerComponent));
		if (!m_GC_GearAuditInventory)
			return;
		m_GC_GearAuditMode = GC_LobbyGameMode.GetGameMode();
		m_GC_GearAuditInventory.m_OnItemAddedInvoker.Insert(GC_OnGearItemAdded);
		m_GC_GearAuditInventory.m_OnItemRemovedInvoker.Insert(GC_OnGearItemRemoved);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_UnbindGearAudit()
	{
		if (m_GC_GearAuditInventory)
		{
			m_GC_GearAuditInventory.m_OnItemAddedInvoker.Remove(GC_OnGearItemAdded);
			m_GC_GearAuditInventory.m_OnItemRemovedInvoker.Remove(GC_OnGearItemRemoved);
		}
		m_GC_GearAuditInventory = null;
		m_GC_GearAuditMode = null;
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_OnGearItemAdded(IEntity item, BaseInventoryStorageComponent storage)
	{
		GC_RecordGearInventoryChange(item, storage, true);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_OnGearItemRemoved(IEntity item, BaseInventoryStorageComponent storage)
	{
		GC_RecordGearInventoryChange(item, storage, false);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_RecordGearInventoryChange(IEntity item, BaseInventoryStorageComponent storage, bool added)
	{
		if (!m_GC_GearAuditInventory || !m_GC_GearAuditMode || m_GC_GearAuditMode != GC_LobbyGameMode.GetGameMode()
			|| m_GC_GearAuditInventory.GetOwner() != GetControlledEntity())
			return;
		// Authority and current authenticated-admin status are checked by the audit owner.
		GC_AdminGearAudit.InventoryChange(GetControlledEntity(), storage, item, added);
	}

	//------------------------------------------------------------------------------------------------
	static RplId GC_GearEntityId(IEntity entity)
	{
		if (!entity)
			return RplId.Invalid();
		RplComponent replication = RplComponent.Cast(entity.FindComponent(RplComponent));
		if (!replication)
			return RplId.Invalid();
		return replication.Id();
	}

	//------------------------------------------------------------------------------------------------
	static IEntity GC_GearEntity(RplId id)
	{
		RplComponent replication = RplComponent.Cast(Replication.FindItem(id));
		if (!replication)
			return null;
		return replication.GetEntity();
	}

	//------------------------------------------------------------------------------------------------
	void GC_RequestGearOpen()
	{
		if (GetGame().GetPlayerController() == this)
			Rpc(GC_RpcAskGearOpen);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	//------------------------------------------------------------------------------------------------
	protected void GC_RpcAskGearOpen()
	{
		string context = "character=" + GC_AdminGearAudit.Entity(GetControlledEntity());
		if (!GC_AuthorizeGear("gear-open", context))
		{
			Rpc(GC_RpcDoGearOpen, false);
			return;
		}
		IEntity owner = GetControlledEntity();
		bool valid = owner && owner.FindComponent(SCR_InventoryStorageManagerComponent);
		string outcome = "rejected-no-character-inventory";
		if (valid)
		{
			outcome = "authorized; display-request-sent";
			m_bGC_GearAuditOpen = true;
		}
		GC_AdminActionLogger.Log(GetPlayerId(), "gear-open", context, outcome);
		Rpc(GC_RpcDoGearOpen, valid);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	//------------------------------------------------------------------------------------------------
	protected void GC_RpcDoGearOpen(bool valid)
	{
		if (!valid || !GC_GearSession.Open())
			GC_AdminToolsComponent.GearUnavailable();
	}

	//------------------------------------------------------------------------------------------------
	void GC_RequestGearClosed()
	{
		if (GetGame().GetPlayerController() == this)
			Rpc(GC_RpcAskGearClosed);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcAskGearClosed()
	{
		if (!m_bGC_GearAuditOpen)
			return;
		m_bGC_GearAuditOpen = false;
		GC_AdminActionLogger.Log(GetPlayerId(), "gear-close", "character=" + GC_AdminGearAudit.Entity(GetControlledEntity()), "client-reported-close");
	}

	//------------------------------------------------------------------------------------------------
	protected bool GC_AuthorizeGear(string action, string target)
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager)
			return manager.AuthorizeAdminAction(GetPlayerId(), action, target);
		GC_AdminActionLogger.Log(GetPlayerId(), action, target, "rejected-inactive-mode");
		return false;
	}

	//------------------------------------------------------------------------------------------------
	bool GC_RequestVehicle(ResourceName prefab)
	{
		if (prefab.IsEmpty() || GC_IsGearPending() || !GC_GearSession.IsAdmin(GetControlledEntity()))
			return false;
		m_bGC_GearPending = true;
		m_iGC_GearRequestRevision = GC_GearSession.GetRevision();
		Rpc(GC_RpcAskVehicle, prefab, GC_GearEntityId(GetControlledEntity()));
		return true;
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcAskVehicle(ResourceName prefab, RplId character)
	{
		string context = "prefab=" + prefab + " character=" + character;
		if (!GC_AuthorizeGear("vehicle-spawn", context))
		{
			Rpc(GC_RpcDoVehicle, "#GC-Vehicle_Denied");
			return;
		}

		IEntity owner = GetControlledEntity();
		string message = "#GC-Vehicle_Unavailable";
		if (m_bGC_GearAuditOpen && owner && character.IsValid() && GC_GearEntityId(owner) == character && prefab.GetPath().EndsWith(".et"))
		{
			Resource resource = Resource.Load(prefab);
			if (resource && resource.IsValid() && GC_VehicleCatalogueEntry.Read(prefab, resource, SCR_BaseContainerTools.FindEntitySource(resource)))
			{
				EntitySpawnParams spawn = new EntitySpawnParams();
				message = "#GC-Vehicle_NoSpace";
				if (GC_VehicleSpawnPlacement.Find(owner, resource, spawn))
				{
					IEntity vehicle = GetGame().SpawnEntityPrefab(resource, owner.GetWorld(), spawn);
					message = "#GC-Vehicle_Unavailable";
					if (vehicle && GC_GearEntityId(vehicle).IsValid())
					{
						context += " entity=" + GC_AdminGearAudit.Entity(vehicle) + " position=" + spawn.Transform[3];
						message = "#GC-Vehicle_Spawned";
					}
					else if (vehicle)
						SCR_EntityHelper.DeleteEntityAndChildren(vehicle);
				}
			}
		}
		GC_AdminActionLogger.Log(GetPlayerId(), "vehicle-spawn", context, message);
		Rpc(GC_RpcDoVehicle, message);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void GC_RpcDoVehicle(string message)
	{
		m_bGC_GearPending = false;
		if (!GC_GearSession.IsAdmin(GetControlledEntity()) || m_iGC_GearRequestRevision != GC_GearSession.GetRevision())
			return;
		SCR_InventoryMenuUI menu = SCR_InventoryMenuUI.GetInventoryMenu();
		if (menu)
			menu.GC_GearMessage(message);
	}

	//------------------------------------------------------------------------------------------------
	bool GC_RequestGearItem(ResourceName prefab, BaseInventoryStorageComponent target, int slot, bool automatic)
	{
		if (GC_IsGearPending() || !GC_GearSession.IsAdmin(GetControlledEntity()))
			return false;
		RplId targetId;
		if (target)
			targetId = Replication.FindItemId(target);
		if (!automatic && !targetId.IsValid())
			return false;
		m_bGC_GearPending = true;
		m_iGC_GearRequestRevision = GC_GearSession.GetRevision();
		Rpc(GC_RpcAskGearItem, prefab, GC_GearEntityId(GetControlledEntity()), targetId, slot, automatic, GC_GearSession.s_bCrate, m_GC_GearCrate);
		return true;
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	//------------------------------------------------------------------------------------------------
	protected void GC_RpcAskGearItem(ResourceName prefab, RplId characterId, RplId storageId, int slot, bool automatic, bool toCrate, RplId crateId)
	{
		GC_InsertGearItem(prefab, characterId, storageId, slot, automatic, toCrate, crateId);
	}

	//------------------------------------------------------------------------------------------------
	//! Quantity requests use storage capacity, never replacement of equipped items.
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void GC_RpcAskGearAmountItem(ResourceName prefab, RplId characterId, bool toCrate, RplId crateId, bool first, bool last)
	{
		if (first)
			GC_FlushGearCount();
		GC_InsertGearItem(prefab, characterId, RplId.Invalid(), -1, true, toCrate, crateId, true, last);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_InsertGearItem(ResourceName prefab, RplId characterId, RplId storageId, int slot, bool automatic, bool toCrate, RplId crateId, bool depositOnly = false, bool last = false)
	{
		m_iGC_GearAuditRequest++;
		string context = string.Format("request=%1 prefab=%2 quantity=1 requested-character=%3 requested-storage=%4 requested-slot=%5 automatic=%6 to-crate=%7 requested-crate=%8",
			m_iGC_GearAuditRequest, prefab, characterId, storageId, slot, automatic, toCrate, crateId);
		context += " character=" + GC_AdminGearAudit.Entity(GetControlledEntity());
		if (!GC_AuthorizeGear("gear-spawn", context))
		{
			Rpc(GC_RpcDoGearResult, false, "Admin login required.");
			return;
		}
		IEntity owner = GetControlledEntity();
		if (m_bGC_GearServerBusy)
		{
			GC_AdminActionLogger.Log(GetPlayerId(), "gear-spawn", context, "rejected-busy");
			Rpc(GC_RpcDoGearResult, false, "Inventory busy.");
			return;
		}
		if (!owner || !characterId.IsValid() || GC_GearEntityId(owner) != characterId)
		{
			GC_FinishGear(false, context, "Character changed or inventory busy.");
			return;
		}
		SCR_InventoryStorageManagerComponent manager = SCR_InventoryStorageManagerComponent.Cast(owner.FindComponent(SCR_InventoryStorageManagerComponent));
		GC_ItemCatalogueEntry entry = GC_ItemCatalogue.ReadResource(prefab);
		if (entry)
			context += " item-name=" + entry.m_sName;
		if (!manager || manager.IsInventoryLocked() || !entry || !entry.m_bPortable)
		{
			GC_FinishGear(false, context, "Item cannot be placed.");
			return;
		}
		BaseInventoryStorageComponent target;
		if (toCrate)
		{
			IEntity crate = GC_GearEntity(crateId);
			target = GC_GetGearCrateStorage(crate);
			slot = -1;
			automatic = false;
			if (!target || vector.Distance(owner.GetOrigin(), crate.GetOrigin()) > 5)
			{
				GC_FinishGear(false, context, "Select a crate within 5 m.");
				return;
			}
		}
		else if (!automatic)
		{
			target = BaseInventoryStorageComponent.Cast(Replication.FindItem(storageId));
			array<BaseInventoryStorageComponent> ownedStorages = {};
			manager.GetStorages(ownedStorages);
			if (!target || !ownedStorages.Contains(target))
			{
				GC_FinishGear(false, context, "That slot is no longer available.");
				return;
			}
		}
		// A real authority-owned item supplies native compatibility checks, including replacements.
		EntitySpawnParams spawn = new EntitySpawnParams();
		spawn.TransformMode = ETransformMode.WORLD;
		spawn.Transform[3] = owner.GetOrigin();
		IEntity item = GetGame().SpawnEntityPrefab(Resource.Load(prefab), GetGame().GetWorld(), spawn);
		if (!item)
		{
			GC_FinishGear(false, context, "Item could not be created.");
			return;
		}
		bool valid = true;
		RplComponent replication = RplComponent.Cast(item.FindComponent(RplComponent));
		if (replication && !replication.Id().IsValid())
		{
			SCR_EntityHelper.DeleteEntityAndChildren(item);
			GC_FinishGear(false, context, "Item is not available in this session.");
			return;
		}
		if (automatic && depositOnly)
		{
			target = manager.FindStorageForItem(item, EStoragePurpose.PURPOSE_DEPOSIT);
			slot = -1;
			valid = target != null;
		}
		else if (automatic)
			valid = GC_CatalogueTransfer.FindSlot(entry, manager, item, target, slot);
		// Resolve pockets only within the validated destination, never another garment.
		if (valid && target && slot == -1 && !toCrate)
			target = manager.FindActualStorageForItemResource(prefab, target);
		valid = valid && target && slot >= -1 && slot < target.GetSlotsCount();
		bool replace = valid && slot >= 0 && target.GetSlot(slot).GetAttachedEntity();
		SCR_CharacterInventoryStorageComponent clothing = SCR_CharacterInventoryStorageComponent.Cast(target);
		if (replace && clothing && clothing.GC_IsClothingLocked(target.GetSlot(slot).GetAttachedEntity()))
		{
			SCR_EntityHelper.DeleteEntityAndChildren(item);
			GC_FinishGear(false, context, "Allow clothing changes in Forced Clothing first.");
			return;
		}
		if (valid && replace)
			valid = manager.CanReplaceItem(item, target, slot);
		else if (valid)
			valid = manager.CanInsertItemInStorage(item, target, slot);
		if (!valid)
		{
			SCR_EntityHelper.DeleteEntityAndChildren(item);
			GC_FinishGear(false, context, "Item does not fit.");
			return;
		}
		GC_AdminGearInsertCallback callback = new GC_AdminGearInsertCallback();
		context += " item=" + GC_AdminGearAudit.Entity(item) + " destination=" + GC_AdminGearAudit.Storage(target) + " resolved-slot=" + slot;
		if (replace)
			context += " replaces=" + GC_AdminGearAudit.Entity(target.GetSlot(slot).GetAttachedEntity());
		GC_AdminActionLogger.Log(GetPlayerId(), "gear-spawn", context, "accepted; insertion-pending");
		callback.m_Controller = this;
		callback.m_Item = item;
		callback.m_sContext = context;
		callback.m_iActorId = GetPlayerId();
		callback.m_sActorIdentity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(GetPlayerId());
		if (depositOnly)
		{
			callback.m_sCountedItem = WidgetManager.Translate(entry.m_sName);
			if (callback.m_sCountedItem.IsEmpty())
				callback.m_sCountedItem = FilePath.StripExtension(FilePath.StripPath(prefab));
			callback.m_bLast = last;
		}
		m_bGC_GearServerBusy = true;
		bool accepted;
		if (replace)
			accepted = manager.TryReplaceItem(item, target, slot, callback);
		else
			accepted = manager.TryInsertItemInStorage(item, target, slot, callback);
		if (!accepted)
			callback.OnFailed();
	}

	//------------------------------------------------------------------------------------------------
	void GC_FinishGear(bool success, string context, string message, bool logResult = true)
	{
		m_bGC_GearServerBusy = false;
		string outcome = "failed: " + message;
		if (success)
			outcome = "completed: " + message;
		if (logResult)
			GC_AdminActionLogger.Log(GetPlayerId(), "gear-spawn", context, outcome);
		Rpc(GC_RpcDoGearResult, success, message);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	//------------------------------------------------------------------------------------------------
	protected void GC_RpcDoGearResult(bool success, string message)
	{
		m_bGC_GearPending = false;
		if (!GC_GearSession.IsAdmin(GetControlledEntity()) || m_iGC_GearRequestRevision != GC_GearSession.GetRevision())
		{
			GC_CancelGearAmount();
			return;
		}
		if (m_iGC_GearAmount > 0)
		{
			if (success)
				m_iGC_GearAdded++;
			string progress = string.Format(WidgetManager.Translate("#GC-Gear_Added"), m_iGC_GearAdded, m_iGC_GearAmount);
			if (success && m_iGC_GearAdded < m_iGC_GearAmount)
				GetGame().GetCallqueue().CallLater(GC_ContinueGearAmount, 1);
			else
				GC_CancelGearAmount();
			if (success)
				message = progress;
			else
				message = progress + " " + message;
		}
		SCR_InventoryMenuUI menu = SCR_InventoryMenuUI.GetInventoryMenu();
		if (menu)
		{
			menu.GC_CatalogueTransferResult(success);
			menu.GC_GearMessage(message);
		}
	}

	//------------------------------------------------------------------------------------------------
	void GC_RequestGearCrate(bool create)
	{
		if (!GC_IsGearPending() && GC_GearSession.IsAdmin(GetControlledEntity()))
		{
			m_bGC_GearPending = true;
			m_iGC_GearRequestRevision = GC_GearSession.GetRevision();
			Rpc(GC_RpcAskGearCrate, create);
		}
	}

	//------------------------------------------------------------------------------------------------
	bool GC_IsGearPending()
	{
		return m_bGC_GearPending || m_iGC_GearAmount > 0;
	}

	//------------------------------------------------------------------------------------------------
	bool GC_RequestGearAmount(ResourceName prefab, int amount)
	{
		if (amount < 1 || GC_IsGearPending() || !GC_GearSession.IsAdmin(GetControlledEntity()))
			return false;
		m_sGC_GearAmountPrefab = prefab;
		m_iGC_GearAmount = amount;
		m_iGC_GearAdded = 0;
		m_iGC_GearRequestRevision = GC_GearSession.GetRevision();
		GC_ContinueGearAmount();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ContinueGearAmount()
	{
		if (m_iGC_GearAmount < 1 || !GC_GearSession.IsAdmin(GetControlledEntity()) || m_iGC_GearRequestRevision != GC_GearSession.GetRevision())
		{
			GC_CancelGearAmount();
			return;
		}
		m_bGC_GearPending = true;
		Rpc(GC_RpcAskGearAmountItem, m_sGC_GearAmountPrefab, GC_GearEntityId(GetControlledEntity()), GC_GearSession.s_bCrate, m_GC_GearCrate,
			m_iGC_GearAdded == 0, m_iGC_GearAdded + 1 == m_iGC_GearAmount);
	}

	void GC_CountGearInsertion(string item, string identity, bool last)
	{
		if (item != m_sGC_AuditItem || identity != m_sGC_AuditActor)
			GC_FlushGearCount();
		m_sGC_AuditItem = item;
		m_sGC_AuditActor = identity;
		m_iGC_AuditAdded++;
		GetGame().GetCallqueue().Remove(GC_FlushGearCount);
		if (last)
			GC_FlushGearCount();
		else
			GetGame().GetCallqueue().CallLater(GC_FlushGearCount, 10000);
	}

	protected void GC_FlushGearCount()
	{
		GetGame().GetCallqueue().Remove(GC_FlushGearCount);
		if (!m_iGC_AuditAdded)
			return;
		int actor = GetPlayerId();
		if (SCR_PlayerIdentityUtils.GetPlayerIdentityId(actor) != m_sGC_AuditActor)
			actor = 0;
		string label = string.Format("%1 × %2", m_iGC_AuditAdded, m_sGC_AuditItem);
		GC_AdminActionLogger.Log(actor, "gear-spawn-batch", label, "completed", targetLabel: label);
		m_iGC_AuditAdded = 0;
	}

	//------------------------------------------------------------------------------------------------
	void GC_CancelGearAmount()
	{
		GetGame().GetCallqueue().Remove(GC_ContinueGearAmount);
		m_iGC_GearAmount = 0;
		m_sGC_GearAmountPrefab = string.Empty;
	}

	//------------------------------------------------------------------------------------------------
	BaseInventoryStorageComponent GC_GetSelectedGearCrate()
	{
		return GC_GetGearCrateStorage(GC_GearEntity(m_GC_GearCrate));
	}

	//------------------------------------------------------------------------------------------------
	protected BaseInventoryStorageComponent GC_GetGearCrateStorage(IEntity crate)
	{
		if (!crate || ChimeraCharacter.Cast(crate) || Vehicle.Cast(crate) || crate.GetParent())
			return null;
		SCR_UniversalInventoryStorageComponent storage = SCR_UniversalInventoryStorageComponent.Cast(crate.FindComponent(SCR_UniversalInventoryStorageComponent));
		if (!storage || storage.GetParentSlot())
			return null;
		return storage;
	}

	//------------------------------------------------------------------------------------------------
	protected bool GC_CollectGearCrate(IEntity candidate)
	{
		candidate = candidate.GetRootParent();
		if (!GC_GetGearCrateStorage(candidate) || !GC_GearEntityId(candidate).IsValid())
			return false;
		float distance = vector.Distance(GetControlledEntity().GetOrigin(), candidate.GetOrigin());
		if (distance <= m_fGC_NearestDistance)
		{
			m_fGC_NearestDistance = distance;
			m_GC_NearestCrate = candidate;
		}
		return false;
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	//------------------------------------------------------------------------------------------------
	protected void GC_RpcAskGearCrate(bool create)
	{
		string action = "gear-select-crate";
		string context = "character=" + GC_AdminGearAudit.Entity(GetControlledEntity()) + " radius=5";
		if (!GC_AuthorizeGear(action, context))
		{
			Rpc(GC_RpcDoGearResult, false, "Admin login required.");
			return;
		}
		IEntity owner = GetControlledEntity();
		IEntity crate;
		if (owner)
		{
			m_GC_NearestCrate = null;
			m_fGC_NearestDistance = 5;
			TraceBox nearby = new TraceBox();
			nearby.Start = owner.GetOrigin();
			nearby.Mins = "-5 -5 -5";
			nearby.Maxs = "5 5 5";
			nearby.Exclude = owner;
			nearby.Flags = TraceFlags.ENTS;
			nearby.LayerMask = EPhysicsLayerDefs.Projectile;
			// Reject every trace hit to visit all physical crate candidates, then select by distance.
			GetGame().GetWorld().TracePosition(nearby, GC_CollectGearCrate);
			crate = m_GC_NearestCrate;
			m_GC_NearestCrate = null;
		}
		bool created;
		if (owner && !crate && create)
		{
			action = "gear-create-crate";
			EntitySpawnParams spawn = new EntitySpawnParams();
			spawn.TransformMode = ETransformMode.WORLD;
			owner.GetWorldTransform(spawn.Transform);
			spawn.Transform[3] = owner.GetOrigin() + owner.GetWorldTransformAxis(2) * 1.5;
			// Trace nearby ground/floors, rather than placing beneath buildings at terrain height.
			TraceParam trace = new TraceParam();
			trace.Flags = TraceFlags.ENTS | TraceFlags.WORLD;
			trace.LayerMask = EPhysicsLayerDefs.Projectile;
			trace.Exclude = owner;
			trace.Start = spawn.Transform[3] + "0 0.5 0";
			trace.End = spawn.Transform[3] - "0 2 0";
			float fraction = GetGame().GetWorld().TraceMove(trace, null);
			if (fraction >= 1)
			{
				GC_AdminActionLogger.Log(GetPlayerId(), action, context, "rejected-no-ground");
				Rpc(GC_RpcDoGearResult, false, "No suitable ground nearby.");
				return;
			}
			spawn.Transform[3] = trace.Start + (trace.End - trace.Start) * fraction;
			crate = GetGame().SpawnEntityPrefab(Resource.Load("{EBBC859CCD94D96D}Prefabs/Props/EmptyStorages/USSR_AmmoBox_empty.et"), GetGame().GetWorld(), spawn);
			created = crate != null;
		}
		RplId id;
		if (GC_GetGearCrateStorage(crate))
			id = GC_GearEntityId(crate);
		context += " crate=" + GC_AdminGearAudit.Entity(crate) + " created=" + created;
		if (created && !id.IsValid())
			SCR_EntityHelper.DeleteEntityAndChildren(crate);
		string outcome = "failed-no-usable-crate";
		if (id.IsValid())
		{
			GC_LobbyManager.GetManager().GC_EnableGearCrateCapacity(SCR_UniversalInventoryStorageComponent.Cast(GC_GetGearCrateStorage(crate)));
			outcome = "completed";
		}
		GC_AdminActionLogger.Log(GetPlayerId(), action, context, outcome);
		Rpc(GC_RpcDoGearCrate, id);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	//------------------------------------------------------------------------------------------------
	protected void GC_RpcDoGearCrate(RplId id)
	{
		m_bGC_GearPending = false;
		if (!GC_GearSession.IsAdmin(GetControlledEntity()) || m_iGC_GearRequestRevision != GC_GearSession.GetRevision())
			return;
		m_GC_GearCrate = id;
		GC_GearSession.s_bCrate = id.IsValid();
		string message = "No crate within 5 m.";
		if (id.IsValid())
			message = "Spawning into nearby crate.";
		SCR_InventoryMenuUI menu = SCR_InventoryMenuUI.GetInventoryMenu();
		if (menu)
			menu.GC_GearMessage(message);
	}

	//------------------------------------------------------------------------------------------------
	override void ShutdownLobbyPresentation()
	{
		GC_FlushGearCount();
		GC_UnbindGearAudit();
		if (Replication.IsServer() && m_bGC_GearAuditOpen)
		{
			m_bGC_GearAuditOpen = false;
			GC_AdminActionLogger.Log(GetPlayerId(), "gear-close", "character=" + GC_AdminGearAudit.Entity(GetControlledEntity()), "controller-shutdown");
		}
		m_bGC_GearPending = false;
		if (GetGame().GetPlayerController() == this)
			GC_GearSession.Close();
		super.ShutdownLobbyPresentation();
	}
}

class GC_AdminGearInsertCallback : ScriptedInventoryOperationCallback
{
	GC_LobbyPlayerController m_Controller;
	IEntity m_Item;
	string m_sContext;
	int m_iActorId;
	string m_sActorIdentity;
	string m_sCountedItem;
	bool m_bLast;
	protected bool m_bFinished;

	//------------------------------------------------------------------------------------------------
	override void OnComplete()
	{
		if (m_bFinished)
			return;
		m_bFinished = true;
		bool counted = m_Controller && !m_sCountedItem.IsEmpty();
		GC_AdminGearAudit.Completion(m_iActorId, m_sActorIdentity, m_sContext, true, "Item added.", counted);
		if (counted)
			m_Controller.GC_CountGearInsertion(m_sCountedItem, m_sActorIdentity, m_bLast);
		if (m_Controller)
			m_Controller.GC_FinishGear(true, m_sContext, "Item added.", false);
	}

	//------------------------------------------------------------------------------------------------
	override void OnFailed()
	{
		if (m_bFinished)
			return;
		m_bFinished = true;
		if (m_Item)
			SCR_EntityHelper.DeleteEntityAndChildren(m_Item);
		GC_AdminGearAudit.Completion(m_iActorId, m_sActorIdentity, m_sContext, false, "Item could not be placed.");
		if (m_Controller)
			m_Controller.GC_FinishGear(false, m_sContext, "Item could not be placed.", false);
	}
}
