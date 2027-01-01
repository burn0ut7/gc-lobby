//! GC Lobby integration for the base group type.
//!
//! This is intentionally a guarded modded extension rather than a replacement
//! group class. Every world keeps using the base SCR_AIGroup/prefab resources;
//! the GC Lobby behavior is active only while GC_LobbyGameMode is the active mode.
modded class SCR_AIGroup : ChimeraAIGroup
{
	[Attribute("", UIWidgets.Auto, "Initial radio channels for newly spawned Lobby slots. Use one entry per radio prefab and channel.", category: "GC Lobby")]
	protected ref array<ref GC_GroupRadioPreset> m_aGC_RadioPresets;

	//------------------------------------------------------------------------------------------------
	//! Native group registration queues TuneAgentsRadio. Finish once after it,
	//! using the gadget registry without enumerating inventory or watching pickups.
	void GC_QueueRadioPresets(GC_LobbyManager manager, IEntity body)
	{
		if (m_aGC_RadioPresets && !m_aGC_RadioPresets.IsEmpty())
			GetGame().GetCallqueue().CallLater(GC_ApplyRadioPresets, 1, false, manager, SCR_ChimeraCharacter.Cast(body));
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_ApplyRadioPresets(GC_LobbyManager manager, SCR_ChimeraCharacter body)
	{
		if (!Replication.IsServer() || !manager || manager != GC_LobbyManager.GetManager() || !body || body.IsDeleted())
			return;

		SCR_Faction faction = SCR_Faction.Cast(GetFaction());
		AIControlComponent control = AIControlComponent.Cast(body.FindComponent(AIControlComponent));
		if (!faction || body.GetFaction() != faction || !control || !control.GetAIAgent() || control.GetAIAgent().GetParentGroup() != this)
			return;

		SCR_GadgetManagerComponent gadgets = SCR_GadgetManagerComponent.GetGadgetManager(body);
		if (!gadgets)
			return;

		GC_TuneDevices(gadgets.GetGadgetsByType(EGadgetType.RADIO), faction);
		GC_TuneDevices(gadgets.GetGadgetsByType(EGadgetType.RADIO_BACKPACK), faction);
	}

	//------------------------------------------------------------------------------------------------
	protected void GC_TuneDevices(array<SCR_GadgetComponent> devices, SCR_Faction faction)
	{
		if (!devices)
			return;

		foreach (SCR_GadgetComponent device : devices)
		{
			SCR_RadioComponent gadget = SCR_RadioComponent.Cast(device);
			if (!gadget || !gadget.GetRadioComponent() || !gadget.GetOwner().GetPrefabData())
				continue;

			string guid = SCR_ConfigHelper.GetGUID(gadget.GetOwner().GetPrefabData().GetPrefabName());
			foreach (GC_GroupRadioPreset preset : m_aGC_RadioPresets)
			{
				if (preset && !guid.IsEmpty() && guid == SCR_ConfigHelper.GetGUID(preset.m_sRadio))
					preset.Apply(gadget.GetRadioComponent(), faction, GetRadioFrequency());
			}
		}
	}

	[Attribute("", UIWidgets.EditBox, "Description shown below the group call sign, for example Weapons team.", category: "GC Lobby")]
	protected string m_sGC_Description;

	[Attribute("", UIWidgets.ResourceNamePicker, "Vehicles shown in the squad header. Add one prefab per vehicle. These previews do not spawn or reserve vehicles. Leave empty to show the group's existing Group Vehicles.", "et", category: "GC Lobby")]
	protected ref array<ResourceName> m_aGC_VehiclePreviews;

	[Attribute("", UIWidgets.EditBox, "Display this name instead of the faction call sign. Company, platoon and squad indices still determine roster and spawn order.", category: "GC Lobby")]
	protected string m_sGC_ManualCallsign;

	// Keep the serialized field names so existing authored indices survive.
	// Strings distinguish an empty editor field from the valid index zero.
	[Attribute("", UIWidgets.EditBox, "Company index (0 or higher). Blank uses faction assignment.", category: "GC Lobby")]
	protected string m_iGC_CallsignCompany;

	[Attribute("", UIWidgets.EditBox, "Platoon index (0 or higher). Blank uses faction assignment.", category: "GC Lobby")]
	protected string m_iGC_CallsignPlatoon;

	[Attribute("", UIWidgets.EditBox, "Squad index (0 or higher). Blank uses faction assignment.", category: "GC Lobby")]
	protected string m_iGC_CallsignSquad;

	[RplProp(onRplName: "GC_OnDuplicateReady")]
	protected bool m_bGC_Duplicate;

	[RplProp()]
	protected string m_sGC_DuplicateDescription;
	protected ref array<int> m_aGC_SourceCallsign;

	//------------------------------------------------------------------------------------------------
	protected void GC_OnDuplicateReady()
	{
		if (!m_bGC_Duplicate || !GC_LobbyManager.GetManager())
			return;

		m_bPlayable = true;
		m_bDeleteIfNoPlayer = false;
		m_bDeleteWhenEmpty = false;
	}

	//------------------------------------------------------------------------------------------------
	//! Native callsign initialization runs after SpawnEntityPrefab returns.
	bool GC_TakeDuplicateCallsign(out int company, out int platoon, out int squad)
	{
		if (!m_aGC_SourceCallsign)
			return false;

		company = m_aGC_SourceCallsign[0];
		platoon = m_aGC_SourceCallsign[1];
		squad = m_aGC_SourceCallsign[2];
		m_aGC_SourceCallsign = null;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Only GC Lobby's roster snapshot carries these fields. Preserve blank indices
	//! and authored zeroes without copying the faction's generated callsign.
	void GC_WriteGroupPresentation(ScriptBitWriter writer)
	{
		writer.WriteString(m_sGC_ManualCallsign);
		writer.WriteString(m_sGC_Description);
		writer.WriteString(m_iGC_CallsignCompany);
		writer.WriteString(m_iGC_CallsignPlatoon);
		writer.WriteString(m_iGC_CallsignSquad);
		array<ResourceName> vehicles = GC_GetVehiclePreviews();
		writer.WriteInt(vehicles.Count());
		foreach (ResourceName prefab : vehicles)
			writer.WriteResourceName(prefab);
	}

	void GC_ApplyGroupPresentation(GC_JipGroupPresentation presentation)
	{
		m_sGC_ManualCallsign = presentation.m_sCallsign;
		m_sGC_Description = presentation.m_sDescription;
		m_iGC_CallsignCompany = presentation.m_sCompany;
		m_iGC_CallsignPlatoon = presentation.m_sPlatoon;
		m_iGC_CallsignSquad = presentation.m_sSquad;
		m_aGC_VehiclePreviews = presentation.m_aVehiclePreviews;
	}

	//------------------------------------------------------------------------------------------------
	//! Only the authority can reliably resolve placed vehicles outside the client's streaming range.
	array<ResourceName> GC_GetVehiclePreviews()
	{
		array<ResourceName> vehicles = {};
		if (!GC_LobbyGameMode.GetGameMode() || m_bGC_Duplicate)
			return vehicles;

		if (m_aGC_VehiclePreviews && !m_aGC_VehiclePreviews.IsEmpty())
			return m_aGC_VehiclePreviews;

		if (!Replication.IsServer() || !m_aStaticVehicles || m_aStaticVehicles.IsEmpty())
			return vehicles;

		array<Vehicle> seen = {};
		foreach (string name : m_aStaticVehicles)
		{
			if (name.IsEmpty())
				continue;

			Vehicle vehicle = Vehicle.Cast(GetWorld().FindEntityByName(name));
			if (!vehicle || seen.Contains(vehicle))
				continue;

			seen.Insert(vehicle);
			ResourceName prefab = SCR_ResourceNameUtils.GetPrefabName(vehicle);
			if (!prefab.IsEmpty())
				vehicles.Insert(prefab);
		}
		return vehicles;
	}

	//------------------------------------------------------------------------------------------------
	//! Authored presentation metadata; does not change the native group name or callsign.
	string GC_GetDescription()
	{
		if (!GC_LobbyGameMode.GetGameMode())
			return string.Empty;

		if (m_bGC_Duplicate)
			return m_sGC_DuplicateDescription;

		string description = m_sGC_Description;
		description.TrimInPlace();
		return description;
	}

	//------------------------------------------------------------------------------------------------
	string GC_GetManualCallsign()
	{
		if (!GC_LobbyGameMode.GetGameMode())
			return string.Empty;

		if (m_bGC_Duplicate)
			return string.Empty;

		string name = m_sGC_ManualCallsign;
		name.TrimInPlace();
		return name;
	}

	//------------------------------------------------------------------------------------------------
	//! These are indices into the group's faction data, not faction IDs.
	bool GC_GetAuthoredCallsign(Faction faction, out int company, out int platoon, out int squad)
	{
		if (!GC_LobbyGameMode.GetGameMode() || !GC_GetManualCallsign().IsEmpty())
			return false;

		if (!GC_ReadCallsignIndices(company, platoon, squad))
		{
			PrintFormat("GC | Call sign | invalid indices for %1: %2/%3/%4; using automatic assignment", GetName(), m_iGC_CallsignCompany, m_iGC_CallsignPlatoon, m_iGC_CallsignSquad, level: LogLevel.WARNING);
			return false;
		}

		return company >= 0 || platoon >= 0 || squad >= 0;
	}

	//------------------------------------------------------------------------------------------------
	//! Read the authored hierarchy independently of the manual label and native pool availability.
	bool GC_ReadCallsignIndices(out int company, out int platoon, out int squad)
	{
		return GC_LobbyGameMode.GetGameMode() && !m_bGC_Duplicate
			&& GC_ParseCallsignIndex(m_iGC_CallsignCompany, company)
			&& GC_ParseCallsignIndex(m_iGC_CallsignPlatoon, platoon)
			&& GC_ParseCallsignIndex(m_iGC_CallsignSquad, squad);
	}

	//------------------------------------------------------------------------------------------------
	//! Blank (and legacy -1) means automatic; never turn malformed text into zero.
	static bool GC_ParseCallsignIndex(string value, out int index)
	{
		value.TrimInPlace();
		index = -1;
		if (value.IsEmpty() || value == "-1")
			return true;

		int parsed = 0;
		for (int i = 0; i < value.Length(); i++)
		{
			int digit = "0123456789".IndexOf(value.Substring(i, 1));
			if (digit < 0 || parsed > (int.MAX - digit) / 10)
				return false;
			parsed = parsed * 10 + digit;
		}
		index = parsed;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override string GetCustomName()
	{
		string name = GC_GetManualCallsign();
		if (!name.IsEmpty())
			return name;
		return super.GetCustomName();
	}

	//------------------------------------------------------------------------------------------------
	override string GetCustomNameWithOriginal()
	{
		string name = GC_GetManualCallsign();
		if (!name.IsEmpty())
			return name;
		return super.GetCustomNameWithOriginal();
	}

#ifdef WORKBENCH
	protected static ref GC_PlayerFormationCatalog s_WorkbenchFormationCatalog;
	protected static bool s_bWorkbenchFormationFallbackLogged;
#endif

	//! Exposes the base group's authored member-placement policy to GC Lobby's
	//! guarded spawn path without copying it into separate lobby state.
	bool GC_ShouldSnapMembersToTerrain()
	{
		return m_bSnapToTerrain;
	}

	//------------------------------------------------------------------------------------------------
	//! Native group IDs are snapshot-only. Publish assignment to existing proxies;
	//! proxies streamed later receive the same field through native RplLoad.
	void GC_PublishLobbyGroupID()
	{
		if (Replication.IsServer() && GC_LobbyManager.GetManager() && GetGroupID() >= 0)
			Rpc(GC_RpcDoLobbyGroupID, GetGroupID());
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void GC_RpcDoLobbyGroupID(int groupId)
	{
		if (Replication.IsServer() || !GC_LobbyManager.GetManager() || groupId < 0)
			return;
		SetGroupID(groupId);
	}

	override void EOnInit(IEntity owner)
	{
		// Configure the new group before native initialization can queue AI.
		GC_LobbyManager lobby = GC_LobbyManager.GetManager();
		SCR_AIGroup source;
		if (lobby && Replication.IsServer())
			source = lobby.GetDuplicateSource(this);
		if (source)
		{
			if (GetFaction() != source.GetFaction())
				SetFaction(source.GetFaction());

			m_bGC_Duplicate = true;
			m_sGC_DuplicateDescription = source.GC_GetDescription();
			GC_OnDuplicateReady();
			SCR_CallsignGroupComponent original = SCR_CallsignGroupComponent.Cast(source.FindComponent(SCR_CallsignGroupComponent));
			int company, platoon, squad;
			if (original && original.GetCallsignIndexes(company, platoon, squad))
				m_aGC_SourceCallsign = {company, platoon, squad};

			m_bSnapToTerrain = source.GC_ShouldSnapMembersToTerrain();
			m_iMaxMembers = source.m_iMaxMembers;
			m_eGroupRole = source.GetGroupRole();
			m_iGroupRadioFrequency = 0;
			m_aGC_RadioPresets = source.m_aGC_RadioPresets;
			m_bSpawnImmediately = false;
			Replication.BumpMe();
		}

		super.EOnInit(owner);

		if (!m_bPlayable)
			return;

		if (GC_LobbyGameMode.GetGameMode())
		{
			ChimeraAIWorld aiWorld = ChimeraAIWorld.Cast(GetGame().GetAIWorld());
			if (aiWorld)
				aiWorld.PurgeSpawnRequestsForGroup(this);

			if (Replication.IsServer())
			{
				array<AIAgent> agents = {};
				GetAgents(agents);
				foreach (AIAgent agent : agents)
					GC_DeactivatePlayableAgent(agent);
			}
		}

		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager && !source)
			manager.RegisterGroup(this);
	}

	override void OnAgentAdded(AIAgent child)
	{
		super.OnAgentAdded(child);

		if (!Replication.IsServer() || !m_bPlayable || !GC_LobbyGameMode.GetGameMode())
			return;

		GC_DeactivatePlayableAgent(child);
	}

	protected void GC_DeactivatePlayableAgent(AIAgent agent)
	{
		if (!agent)
			return;

		IEntity entity = agent.GetControlledEntity();
		if (!entity)
			return;

		AIControlComponent aiControl = AIControlComponent.Cast(entity.FindComponent(AIControlComponent));
		if (aiControl)
			aiControl.DeactivateAI();
	}

	void ~SCR_AIGroup()
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (manager)
			manager.UnregisterGroup(this);
	}

	override void RequestSpawn(int slotsWanted = -1, float observerRange = 0)
	{
		if (GC_LobbyGameMode.GetGameMode() && m_bPlayable && !GetWorld().IsEditMode())
			return;

		super.RequestSpawn(slotsWanted, observerRange);
	}

	override bool ExpandOneMember()
	{
		// SCR_AIWorld drains queued startup requests through this method. Guard the
		// dequeue path as well as RequestSpawn so initialization order cannot let a
		// playable GC Lobby group materialize before its claimed slot is staged.
		if (GC_LobbyGameMode.GetGameMode() && m_bPlayable && !GetWorld().IsEditMode())
			return false;

		return super.ExpandOneMember();
	}

	override void OnEmpty()
	{
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		if (!manager || !manager.GetRegisteredGroups().Contains(this))
		{
			super.OnEmpty();
			return;
		}

		// Preserve the native empty event and dormant handling, but prevent its
		// delayed entity deletion while GC Lobby owns this playable respawn group.
		bool deleteWhenEmpty = m_bDeleteWhenEmpty;
		m_bDeleteWhenEmpty = false;
		super.OnEmpty();
		m_bDeleteWhenEmpty = deleteWhenEmpty;
		if (deleteWhenEmpty)
			PrintFormat("GC | Lifecycle | preserved empty playable AI group: group=%1", this);
	}

	override void SpawnUnits()
	{
		// Editor previews opt in through the world's mode too. The runtime lookup
		// deliberately excludes edit mode, so inspect the authored mode directly.
		if (GetWorld().IsEditMode() && m_bPlayable && GC_LobbyGameMode.Cast(GetGame().GetGameMode()))
		{
#ifdef WORKBENCH
			SpawnWorkbenchPreview();
#else
			super.SpawnUnits();
#endif
			return;
		}

		if (GC_LobbyGameMode.GetGameMode() && m_bPlayable && !GetWorld().IsEditMode())
			return;

		super.SpawnUnits();
	}

#ifdef WORKBENCH
	protected GC_PlayerFormationCatalog GetWorkbenchFormationCatalog()
	{
		if (!s_WorkbenchFormationCatalog)
		{
			s_WorkbenchFormationCatalog = new GC_PlayerFormationCatalog();
			s_WorkbenchFormationCatalog.Load(GC_PlayerFormationCatalog.GetDefaultSource());
		}

		return s_WorkbenchFormationCatalog;
	}

	protected string ResolveWorkbenchFormationName()
	{
		string formationName = GC_PlayerFormationCatalog.GetDefaultFormationName();
		string authoredFormationName;
		WorldEditor worldEditor = Workbench.GetModule(WorldEditor);
		WorldEditorAPI worldEditorAPI;
		IEntitySource entitySource;
		if (worldEditor)
			worldEditorAPI = worldEditor.GetApi();

		// Browser previews live in a separate world. EntityToSource can return
		// an invalid native source for entities outside the editor's world.
		if (!worldEditorAPI || worldEditorAPI.GetWorld() != GetWorld())
			return formationName;

		entitySource = worldEditorAPI.EntityToSource(this);
		if (entitySource)
		{
			for (int componentIndex = 0; componentIndex < entitySource.GetComponentCount(); componentIndex++)
			{
				IEntityComponentSource componentSource = entitySource.GetComponent(componentIndex);
				if (!componentSource || componentSource.GetClassName() != "AIFormationComponent")
					continue;

				if (componentSource.Get("DefaultFormation", authoredFormationName) && authoredFormationName != string.Empty)
					return authoredFormationName;
			}
		}

		AIFormationComponent formationComponent = AIFormationComponent.Cast(FindComponent(AIFormationComponent));
		BaseContainer formationSource;
		if (formationComponent)
			formationSource = formationComponent.GetComponentSource(this);
		if (formationSource && formationSource.Get("DefaultFormation", authoredFormationName) && authoredFormationName != string.Empty)
			return authoredFormationName;

		AIFormationDefinition formationDefinition;
		if (formationComponent)
			formationDefinition = formationComponent.GetFormation();
		if (formationDefinition && formationDefinition.GetName() != string.Empty)
			return formationDefinition.GetName();

		return formationName;
	}

	protected vector ResolveWorkbenchFormationOffset(string formationName, int index)
	{
		GC_PlayerFormationCatalog catalog = GetWorkbenchFormationCatalog();
		vector offset;
		if (catalog && catalog.TryGetOffset(formationName, index, offset))
			return offset;
		if (formationName != GC_PlayerFormationCatalog.GetDefaultFormationName() && catalog && catalog.TryGetOffset(GC_PlayerFormationCatalog.GetDefaultFormationName(), index, offset))
			return offset;

		if (!s_bWorkbenchFormationFallbackLogged)
		{
			s_bWorkbenchFormationFallbackLogged = true;
			PrintFormat("GC | Formation | Workbench linear fallback: formation=%1 slot=%2", formationName, index, level: LogLevel.WARNING);
		}

		return Vector(index * 2, 0, 0);
	}

	protected void SpawnWorkbenchPreview()
	{
		DestroyEntities(m_aSceneGroupUnitInstances);
		if (!m_aUnitPrefabSlots || m_aUnitPrefabSlots.IsEmpty())
			return;

		string formationName = ResolveWorkbenchFormationName();
		m_aSceneGroupUnitInstances = new array<IEntity>();
		for (int index = 0; index < m_aUnitPrefabSlots.Count(); index++)
		{
			EntitySpawnParams spawnParams = new EntitySpawnParams();
			spawnParams.TransformMode = ETransformMode.WORLD;
			GetWorldTransform(spawnParams.Transform);
			vector memberPosition = CoordToParent(ResolveWorkbenchFormationOffset(formationName, index));
			if (GC_ShouldSnapMembersToTerrain())
				memberPosition[1] = GetWorld().GetSurfaceY(memberPosition[0], memberPosition[2]);
			spawnParams.Transform[3] = memberPosition;

			IEntity member = GetGame().SpawnEntityPrefabEx(m_aUnitPrefabSlots[index], true, GetWorld(), spawnParams);
			if (!member)
				continue;

			m_aSceneGroupUnitInstances.Insert(member);
			Faction faction = GetFaction();
			if (faction)
			{
				FactionAffiliationComponent affiliation = FactionAffiliationComponent.Cast(member.FindComponent(FactionAffiliationComponent));
				if (affiliation)
					affiliation.SetAffiliatedFactionByKey(faction.GetFactionKey());
			}

			AIControlComponent aiControl = AIControlComponent.Cast(member.FindComponent(AIControlComponent));
			if (aiControl)
				aiControl.DeactivateAI();

		}
	}

	override bool _WB_OnKeyChanged(BaseContainer src, string key, BaseContainerList ownerContainers, IEntity parent)
	{
		if (!GC_LobbyGameMode.Cast(GetGame().GetGameMode()))
			return super._WB_OnKeyChanged(src, key, ownerContainers, parent);

		if (key == "coords" || key == "angles" || key == "m_aUnitPrefabSlots" || key == "m_bSnapToTerrain" || key == "m_bPlayable" || key == "DefaultFormation")
		{
			if (m_bPlayable)
				SpawnWorkbenchPreview();
			else
				DestroyEntities(m_aSceneGroupUnitInstances);

			return false;
		}

		return super._WB_OnKeyChanged(src, key, ownerContainers, parent);
	}
#endif
}
