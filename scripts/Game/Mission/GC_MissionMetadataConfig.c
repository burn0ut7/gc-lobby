#ifdef WORKBENCH
//! Shared by Create Mission Data and the lobby during World Editor Play.
class GC_MissionMetadataConfig
{
	static const string HEADER_FOLDER = "Missions";
	static const string LEGACY_HEADER_FOLDER = "Configs/Missions";

	protected ref array<ResourceName> m_aHeaders = {};

	//------------------------------------------------------------------------------------------------
	//! Direct Play starts a world without necessarily starting its scenario.
	static SCR_MissionHeader ReadEditorHeader()
	{
		string world = GetGame().GetWorldFile();
		string absolute;
		if (!world.StartsWith("$") || !Workbench.GetAbsolutePath(world, absolute))
			return null;

		ResourceManager manager = Workbench.GetModule(ResourceManager);
		if (!manager)
			return null;

		MetaFile meta = manager.GetMetaFile(absolute);
		if (!meta)
			return null;

		GC_MissionMetadataConfig metadata = new GC_MissionMetadataConfig();
		ResourceName name;
		string error;
		if (!metadata.FindHeader(world, meta.GetResourceID(), name, error))
			return null;

		return SCR_MissionHeader.Cast(MissionHeader.ReadMissionHeader(name));
	}

	//------------------------------------------------------------------------------------------------
	Resource FindHeader(string worldPath, ResourceName world, out ResourceName name, out string error, bool allowMissing = false)
	{
		error = string.Empty;
		m_aHeaders.Clear();
		name = string.Empty;
		int mountEnd = worldPath.IndexOf(":");
		if (mountEnd < 2 || !worldPath.StartsWith("$"))
		{
			error = "Select a saved mission world in a local addon.";
			return null;
		}
		string mount = worldPath.Substring(0, mountEnd + 1);
		// An empty legacy directory can exist on disk with no resource database node.
		// Search the owning mount once and keep only registered mission headers.
		SearchResourcesFilter filter = new SearchResourcesFilter();
		filter.rootPath = mount;
		filter.fileExtensions = {"conf"};
		if (!ResourceDatabase.SearchResources(filter, OnHeader))
		{
			error = "Could not search the mission headers in " + mount;
			return null;
		}
		Resource selected;
		foreach (ResourceName candidate : m_aHeaders)
		{
			Resource resource = BaseContainerTools.LoadContainer(candidate);
			if (!resource || !resource.IsValid())
			{
				error = "Could not read mission header: " + candidate;
				return null;
			}
			BaseContainer header = resource.GetResource().ToBaseContainer();
			ResourceName headerWorld;
			if (!header || !header.Get("World", headerWorld) || headerWorld != world)
				continue;
			if (selected)
			{
				error = "Multiple mission headers reference this world. Keep one header before refreshing or submitting.";
				return null;
			}
			selected = resource;
			name = candidate;
		}
		if (!selected && !allowMissing)
			error = "No registered mission header references this world. Create Mission Data first.";
		return selected;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnHeader(ResourceName name, string exactPath)
	{
		string path = name.GetPath();
		if (!path.StartsWith(HEADER_FOLDER + "/") && !path.StartsWith(LEGACY_HEADER_FOLDER + "/"))
			return;
		if (!m_aHeaders.Contains(name))
			m_aHeaders.Insert(name);
	}

	//------------------------------------------------------------------------------------------------
	bool Apply(BaseContainer header, GC_MissionMetadataExport exporter, ResourceName world, out string error, array<string> runtimeRoots)
	{
		typename type;
		if (header)
			type = header.GetClassName().ToType();
		if (!type || (!type.IsInherited(GC_MissionHeader) && !type.IsInherited(GC_ScenarioFrameworkMissionHeader)))
		{
			error = "This mission needs a GC mission header to store generated metadata.";
			return false;
		}
		GC_GeneratedMissionMetadata snapshot = exporter.CreateSnapshot(world, runtimeRoots);
		if (!snapshot)
		{
			error = "Metadata collection did not complete.";
			return false;
		}
		Resource data = BaseContainerTools.CreateContainerFromInstance(snapshot);
		if (!data || !data.IsValid() || !header.SetObject("m_GC_GeneratedMetadata", data.GetResource().ToBaseContainer()))
		{
			error = "Could not prepare native mission metadata.";
			return false;
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	bool Save(Resource resource, ResourceName name, string mount, GC_MissionMetadataExport exporter, ResourceName world, out string error)
	{
		if (!resource || !resource.IsValid())
			return false;
		BaseContainer header = resource.GetResource().ToBaseContainer();
		array<string> runtimeRoots = {};
		header.Get("m_aRuntimeAddonIds", runtimeRoots);
		// A migrated header keeps its website summary beside the registered resource.
		string absolute;
		bool externalCatalog;
		header.Get("m_bExternalCatalog", externalCatalog);
		if (externalCatalog)
		{
			if (!Workbench.GetAbsolutePath(mount + name.GetPath(), absolute))
			{
				error = "Could not locate the catalogue header.";
				return false;
			}
			Resource summary = BaseContainerTools.CreateContainer("GC_MissionHeader");
			if (!summary || !summary.IsValid() || !Apply(summary.GetResource().ToBaseContainer(), exporter, world, error, runtimeRoots))
				return false;
			if (!BaseContainerTools.SaveContainer(summary.GetResource().ToBaseContainer(), "", absolute + ".catalog"))
			{
				error = "Could not save the mission catalogue summary.";
				return false;
			}
			if (!BaseContainerTools.SaveContainer(header, name))
			{
				error = "Could not save runtime addons in " + name;
				return false;
			}
			return true;
		}
		if (!Apply(header, exporter, world, error, runtimeRoots))
			return false;
		if (!BaseContainerTools.SaveContainer(header, name))
		{
			error = "Could not save the mission header: " + name;
			return false;
		}
		return true;
	}
}
#endif
