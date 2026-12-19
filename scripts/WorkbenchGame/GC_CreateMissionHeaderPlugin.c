#ifdef WORKBENCH
//! One explicit authoring action for a mission header and its saved-world snapshot.
[WorkbenchPluginAttribute(name: "Create Mission Data", description: "Save the active mission, create its header if needed, and refresh world metadata.", wbModules: { "WorldEditor" }, category: "GC", awesomeFontCode: 0xF044)]
class GC_CreateMissionHeaderPlugin : WorkbenchPlugin
{
	//------------------------------------------------------------------------------------------------
	override void Run()
	{
		string message;
		if (SaveMissionData(null, "", "", message))
			Workbench.Dialog("Mission Data Saved", message);
		else if (!message.IsEmpty())
			Workbench.Dialog("Create Mission Data", message);
	}

	//------------------------------------------------------------------------------------------------
	//! A supplied form bypasses the dialog. Pin both resources before any save.
	bool SaveMissionData(GC_MissionHeaderForm form, string expectedWorld, string expectedHeader, out string message)
	{
		message = string.Empty;
		WorldEditor editor = Workbench.GetModule(WorldEditor);
		if (!editor)
		{
			message = "World Editor is unavailable.";
			return false;
		}
		WorldEditorAPI api = editor.GetApi();
		if (!api || !api.IsEditMode() || api.IsGameMode() || api.IsPrefabEditMode() || api.IsDoingEditAction() || !api.GetWorld())
		{
			message = "Open your mission world in edit mode first.";
			return false;
		}
		int subscene = api.GetCurrentSubScene();
		IEntitySource terrain = SCR_WorldEditorToolHelper.GetTerrainEntitySource();
		if (terrain && terrain.GetSubScene() == subscene)
		{
			message = "Select your mission subscene, not the base terrain.";
			return false;
		}
		string world = api.GetWorld().GetSubSceneName(subscene);
		string absoluteWorld;
		if (world.IsEmpty() || !Workbench.GetAbsolutePath(world, absoluteWorld))
		{
			message = "Select a saved mission subscene in your addon.\n" + world;
			return false;
		}
		int mountEnd = world.IndexOf(":");
		if (mountEnd < 2 || world.Substring(0, 1) != "$")
		{
			message = "Select a mission world in a local addon.";
			return false;
		}
		string mount = world.Substring(0, mountEnd + 1);
		string missions = mount + GC_MissionMetadataConfig.HEADER_FOLDER;
		ResourceManager manager = Workbench.GetModule(ResourceManager);
		MetaFile worldMeta;
		if (manager)
			worldMeta = manager.GetMetaFile(absoluteWorld);
		if (!worldMeta)
		{
			message = "The mission world is not registered yet. Save it and try again.";
			return false;
		}
		ResourceName worldResource = worldMeta.GetResourceID();
		bool interactive = !form;
		GC_MissionMetadataConfig metadata = new GC_MissionMetadataConfig();
		ResourceName existingHeader;
		string error;
		Resource resource = metadata.FindHeader(world, worldResource, existingHeader, error, true);
		if (!error.IsEmpty())
		{
			message = error;
			return false;
		}
		if (interactive)
		{
			form = Prompt(absoluteWorld, resource, existingHeader);
			if (!form)
				return false;
		}
		else
		{
			if (expectedWorld.IsEmpty() || worldResource != expectedWorld || world != mount + worldResource.GetPath())
			{
				message = "The selected mission subscene does not match the requested world.";
				return false;
			}
			if (form.m_bMetadataOnly != !expectedHeader.IsEmpty())
			{
				message = "Refresh requires an exact registered header. Creation requires a new header.";
				return false;
			}
			if (!form.m_bMetadataOnly && !ValidateForm(form, message))
				return false;
		}
		string authorDir = missions + "/" + form.m_sAuthor;
		string filename = HeaderFilename(form.m_sName);
		string output = authorDir + "/" + filename;
		string absoluteOutput;
		string foundPath;
		if (!form.m_bMetadataOnly)
		{
			if (resource)
			{
				message = "A header already references this world. Refresh it instead: " + existingHeader;
				return false;
			}
			string legacy = mount + GC_MissionMetadataConfig.LEGACY_HEADER_FOLDER + "/" + form.m_sAuthor + "/" + filename;
			if (Workbench.GetAbsolutePath(output, foundPath) || Workbench.GetAbsolutePath(output + ".meta", foundPath)
				|| Workbench.GetAbsolutePath(legacy, foundPath))
			{
				message = "This header already exists. Edit it in Resource Manager or choose Refresh metadata only.\n" + foundPath;
				return false;
			}
			if (!EnsureDirectory(missions) || !EnsureDirectory(authorDir) || !Workbench.GetAbsolutePath(output, absoluteOutput, false))
			{
				message = "Could not prepare the header folder.\n" + authorDir;
				return false;
			}
			resource = BaseContainerTools.CreateContainer("GC_MissionHeader");
			if (!resource || !resource.IsValid())
			{
				message = "Workbench could not prepare the mission header.";
				return false;
			}
		}

		else
		{
			if (!resource)
			{
				message = "No registered mission header references this world. Create Mission Data first.";
				return false;
			}
			if (!interactive && existingHeader != expectedHeader)
			{
				message = "The registered header does not match the requested resource.";
				return false;
			}
		}

		if (!editor.Save())
		{
			message = "World save failed. Mission data was not exported.";
			return false;
		}
		WBProgressDialog progress;
		if (interactive)
			progress = new WBProgressDialog("Collecting mission data", editor);
		GC_MissionMetadataExport exporter = new GC_MissionMetadataExport();
		bool collected = exporter.Collect(api, subscene, progress);
		progress = null;
		if (!collected)
		{
			message = "World saved. Metadata collection failed: " + exporter.GetError();
			return false;
		}
		if (!form.m_bMetadataOnly)
		{
			if (!form.Create(resource.GetResource().ToBaseContainer(), worldResource, output, error))
			{
				message = "World saved. " + error;
				return false;
			}
			if (!manager.GetMetaFile(absoluteOutput) && !manager.RegisterResourceFile(absoluteOutput, true))
			{
				message = "World and header saved. Header registration failed. Register the saved file in Resource Manager: \n" + output;
				return false;
			}
		}
		if (form.m_bMetadataOnly && !Workbench.GetAbsolutePath(mount + existingHeader.GetPath(), absoluteOutput))
		{
			message = "Could not locate the saved header.";
			return false;
		}
		array<string> roots = {};
		if (interactive)
			progress = new WBProgressDialog("Verifying mission addons", editor);
		bool verified = VerifyAddons(absoluteOutput, roots, error);
		progress = null;
		if (!verified)
		{
			message = "World saved. Runtime addons could not be verified. " + error + "\nAfter correcting this, choose Refresh metadata only.";
			return false;
		}
		BaseContainer header = resource.GetResource().ToBaseContainer();
		if (!header.Set("m_aRuntimeAddonIds", roots))
		{
			message = "Could not set the verified runtime addons.";
			return false;
		}
		if (!form.m_bMetadataOnly && !metadata.Apply(header, exporter, worldResource, error, roots))
		{
			message = error;
			return false;
		}
		if (!form.m_bMetadataOnly && !BaseContainerTools.SaveContainer(header, "", output))
		{
			message = "Could not save runtime addons. Retry with Refresh metadata only.";
			return false;
		}
		if (form.m_bMetadataOnly && !metadata.Save(resource, existingHeader, mount, exporter, worldResource, error))
		{
			message = "World saved. " + error;
			return false;
		}
		message = "Mission saved and metadata refreshed for " + exporter.GetEntityCount().ToString() + " entities.";
		message += "\nVerified runtime addons: " + roots.Count().ToString();
		if (form.m_bMetadataOnly)
			output = mount + existingHeader.GetPath();
		message += "\nHeader: " + output;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected bool VerifyAddons(string header, array<string> roots, out string error)
	{
		string helper, profile;
		error = "Check the GC Lobby tools installation and local addon databases.";
		if (!Workbench.GetAbsolutePath("$GlobalConflictsLobbyDev:external/workbench/GC-MissionRuntime.exe", helper) || !Workbench.GetAbsolutePath("$profile:", profile))
			return false;

		string file = string.Format("GC_Runtime_%1_%2.txt", System.GetUnixTime(), Math.RandomInt(0, 1000000));
		ProcessHandle process = Workbench.RunProcess("\"" + helper + "\"" + GC_ModWorkflow.ProjectArguments() + WorkshopArgument() + " --header \"" + header + "\" --receipt \"" + profile + "/" + file + "\"");
		if (!process)
			return false;

		Workbench.WaitProcess(process);
		Workbench.FinishProcess(process);
		string path = "$profile:" + file;
		FileHandle input = FileIO.OpenFile(path, FileMode.READ);
		if (!input)
			return false;

		string line;
		while (input.ReadLine(line) > 0)
		{
			line.TrimInPlace();
			if (line.StartsWith("ERROR:") || line.Length() != 16)
			{
				error = line;
				roots.Clear();
				break;
			}
			roots.Insert(line);
		}
		input.Close();
		FileIO.DeleteFile(path);
		return !roots.IsEmpty();
	}

	//------------------------------------------------------------------------------------------------
	//! The helper defaults to %USERPROFILE%/Documents, which misses a Documents folder moved elsewhere, such as into OneDrive.
	//! $profile: is <My Games>/ArmaReforgerWorkbench/profile, so the Workshop addons are in <My Games>/ArmaReforger/addons.
	protected string WorkshopArgument()
	{
		string path;
		if (!Workbench.GetAbsolutePath("$profile:", path))
			return string.Empty;

		path.Replace("\\", "/");
		while (path.EndsWith("/"))
			path = path.Substring(0, path.Length() - 1);
		for (int i = 0; i < 2; i++)
		{
			int slash = path.LastIndexOf("/");
			if (slash < 1)
				return string.Empty;
			path = path.Substring(0, slash);
		}
		path += "/ArmaReforger/addons";
		if (!FileIO.FileExists(path))
			return string.Empty;

		return " --workshop \"" + path + "\"";
	}

	//------------------------------------------------------------------------------------------------
	protected bool EnsureDirectory(string path)
	{
		string absolute;
		if (Workbench.GetAbsolutePath(path, absolute))
			return true;
		return Workbench.GetAbsolutePath(path, absolute, false) && FileIO.MakeDirectory(absolute);
	}

	//------------------------------------------------------------------------------------------------
	protected bool ValidPathPart(string name)
	{
		if (name.IsEmpty() || name.Length() > 120 || name.EndsWith(".") || name.EndsWith(" "))
			return false;
		string forbidden = "<>:\"/\\|?*";
		for (int i = 0; i < name.Length(); i++)
		{
			string ch = name.Substring(i, 1);
			if (ch.ToAscii() >= 0 && ch.ToAscii() < 32 || forbidden.Contains(ch))
				return false;
		}
		string deviceName = name;
		int dot = deviceName.IndexOf(".");
		if (dot >= 0)
			deviceName = deviceName.Substring(0, dot);
		deviceName.ToUpper();
		array<string> reserved = {"CON", "PRN", "AUX", "NUL", "CONIN$", "CONOUT$"};
		if (reserved.Contains(deviceName))
			return false;
		if (deviceName.Length() == 4 && (deviceName.StartsWith("COM") || deviceName.StartsWith("LPT")))
			return !"123456789".Contains(deviceName.Substring(3, 1));
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected string HeaderFilename(string missionName)
	{
		missionName.Replace("_", "");
		missionName.Replace(" ", "");
		return missionName + ".conf";
	}

	//------------------------------------------------------------------------------------------------
	protected GC_MissionHeaderForm Prompt(string absoluteWorld, Resource resource, ResourceName existingHeader)
	{
		GC_MissionHeaderForm form = new GC_MissionHeaderForm();
		string description = "World: " + FilePath.StripPath(absoluteWorld);
		if (resource)
		{
			form.LoadHeader(resource.GetResource().ToBaseContainer());
			description += "\nHeader: " + existingHeader.GetPath() + "\nRefresh metadata only keeps the saved fields. Edit them in Resource Manager.";
		}
		else
		{
			form.m_sName = FilePath.StripExtension(FilePath.StripPath(absoluteWorld));
			form.m_sName.Replace("_", " ");
			description += "\nHeader: " + GC_MissionMetadataConfig.HEADER_FOLDER + "/<Author>/<Name>.conf";
		}
		while (Workbench.ScriptDialog("Create Mission Data", description, form))
		{
			if (form.m_bMetadataOnly)
				return form;
			string error;
			if (ValidateForm(form, error))
				return form;
			Workbench.Dialog("Create Mission Data", error);
		}
		return null;
	}

	//------------------------------------------------------------------------------------------------
	protected bool ValidateForm(GC_MissionHeaderForm form, out string error)
	{
		form.m_sAuthor.TrimInPlace();
		form.m_sName.TrimInPlace();
		if (!ValidPathPart(form.m_sAuthor))
		{
			error = "Enter an author name that can be used as one folder name.";
			return false;
		}
		if (form.m_sName.IsEmpty() || !ValidPathPart(FilePath.StripExtension(HeaderFilename(form.m_sName))) || !form.HasValidPlayerRange())
		{
			error = "Enter a mission name suitable for a filename. Minimum Players must be between 1 and Player Count (maximum 10000).";
			return false;
		}
		return true;
	}
}

[BaseContainerProps()]
class GC_MissionHeaderForm
{
	[Attribute("", UIWidgets.EditBox)]
	string m_sName;
	[Attribute("", UIWidgets.EditBox)]
	string m_sAuthor;
	[Attribute("", UIWidgets.EditBox)]
	string m_sDescription;
	[Attribute("1", UIWidgets.EditBox, "Maximum players for the mission.")]
	int m_iPlayerCount = 1;
	[Attribute("1", UIWidgets.EditBox, "Fewest players needed to run the mission.")]
	int m_iMinimumPlayers = 1;
	[Attribute("Other", UIWidgets.ComboBox, "Choose the mission decade.", enums: GC_MissionCatalogChoices.Eras())]
	string m_sEra = "Other";
	[Attribute("Testing", UIWidgets.ComboBox, enums: GC_MissionCatalogChoices.MissionTypes())]
	string m_sMissionType = "Testing";
	[Attribute("0", UIWidgets.Flags, enums: ObjectiveFlags())]
	int m_iObjectives;
	[Attribute("0", UIWidgets.Flags, enums: CompositionFlags())]
	int m_iForceComposition;
	[Attribute("", UIWidgets.ResourcePickerThumbnail, "Loading screen and voting preview. Use a 1920 x 1080 (16:9) EDDS for the full image on every display. Other ratios are center-cropped. Keep the subject clear of the title and tags.", "edds")]
	ResourceName m_sMissionImage;
	bool m_bMetadataOnly;

	//------------------------------------------------------------------------------------------------
	void LoadHeader(BaseContainer header)
	{
		header.Get("m_sName", m_sName);
		header.Get("m_sAuthor", m_sAuthor);
		header.Get("m_sDescription", m_sDescription);
		header.Get("m_iPlayerCount", m_iPlayerCount);
		// The engine supplies a placeholder even when the author chose no image.
		if (header.IsVariableSet("m_sLoadingScreen"))
			header.Get("m_sLoadingScreen", m_sMissionImage);
		if (m_sMissionImage.IsEmpty() && header.IsVariableSet("m_sPreviewImage"))
			header.Get("m_sPreviewImage", m_sMissionImage);

		BaseContainer catalog = header.GetObject("m_GC_Catalog");
		if (!catalog)
			return;

		catalog.Get("m_sEra", m_sEra);
		catalog.Get("m_sMissionType", m_sMissionType);
		catalog.Get("m_iMinPlayers", m_iMinimumPlayers);
		m_iObjectives = ReadFlags(catalog, "m_aObjectives", GC_MissionCatalogChoices.Objectives());
		m_iForceComposition = ReadFlags(catalog, "m_aPlayerAssets", GC_MissionCatalogChoices.ForceComposition());
	}

	//------------------------------------------------------------------------------------------------
	protected int ReadFlags(BaseContainer catalog, string field, ParamEnumArray choices)
	{
		array<string> labels = {};
		if (!catalog.Get(field, labels) || !labels)
			return 0;

		int mask;
		for (int i = 1; i < choices.Count(); i++)
		{
			if (labels.Contains(choices[i].m_Key) || labels.Contains(choices[i].m_Value))
				mask |= 1 << (i - 1);
		}
		return mask;
	}

	//------------------------------------------------------------------------------------------------
	bool HasValidPlayerRange()
	{
		return m_iMinimumPlayers >= 1 && m_iMinimumPlayers <= m_iPlayerCount && m_iPlayerCount <= 10000;
	}

	//------------------------------------------------------------------------------------------------
	static ParamEnumArray ObjectiveFlags()
	{
		return Flags(GC_MissionCatalogChoices.Objectives());
	}

	//------------------------------------------------------------------------------------------------
	static ParamEnumArray CompositionFlags()
	{
		return Flags(GC_MissionCatalogChoices.ForceComposition());
	}

	//------------------------------------------------------------------------------------------------
	// Entry zero is the empty choice. Bit positions exist only while the form is open.
	protected static ParamEnumArray Flags(ParamEnumArray choices)
	{
		ParamEnumArray flags = new ParamEnumArray();
		for (int i = 1; i < choices.Count(); i++)
		{
			int bit = 1 << (i - 1);
			flags.Insert(new ParamEnum(choices[i].m_Key, bit.ToString(), choices[i].m_Desc));
		}
		return flags;
	}

	//------------------------------------------------------------------------------------------------
	protected array<string> SelectedLabels(int mask, ParamEnumArray choices)
	{
		array<string> labels = {};
		for (int i = 1; i < choices.Count(); i++)
		{
			if (mask & (1 << (i - 1)))
				labels.Insert(choices[i].m_Key);
		}
		return labels;
	}

	//------------------------------------------------------------------------------------------------
	bool Create(BaseContainer header, ResourceName world, string output, out string error)
	{
		m_sName.TrimInPlace();
		string foundPath;
		if (Workbench.GetAbsolutePath(output, foundPath) || Workbench.GetAbsolutePath(output + ".meta", foundPath))
		{
			error = "Nothing was replaced: this header already exists.\n" + output;
			return false;
		}
		if (!header || m_sName.IsEmpty() || !HasValidPlayerRange() || world.IsEmpty())
		{
			error = "Enter a mission name and a valid player count.";
			return false;
		}
		Resource catalog = BaseContainerTools.CreateContainer("GC_CatalogMissionMetadata");
		if (!catalog || !catalog.IsValid())
		{
			error = "Could not prepare the mission categories.";
			return false;
		}
		BaseContainer fields = catalog.GetResource().ToBaseContainer();
		if (!fields.Set("m_sEra", m_sEra)
			|| !fields.Set("m_sMissionType", m_sMissionType)
			|| !fields.Set("m_aObjectives", SelectedLabels(m_iObjectives, GC_MissionCatalogChoices.Objectives()))
			|| !fields.Set("m_aPlayerAssets", SelectedLabels(m_iForceComposition, GC_MissionCatalogChoices.ForceComposition()))
			|| !fields.Set("m_iMinPlayers", m_iMinimumPlayers)
			|| !header.Set("World", world)
			|| !header.Set("m_sName", m_sName)
			|| !header.Set("m_sAuthor", m_sAuthor)
			|| !header.Set("m_sDescription", m_sDescription)
			|| !header.Set("m_iPlayerCount", m_iPlayerCount)
			|| !header.SetObject("m_GC_Catalog", fields))
		{
			error = "The mission header could not be prepared. No file was saved.";
			return false;
		}
		if (!m_sMissionImage.IsEmpty() && (!header.Set("m_sLoadingScreen", m_sMissionImage) || !header.Set("m_sPreviewImage", m_sMissionImage)))
		{
			error = "Could not set the loading screen and preview image.";
			return false;
		}
		if (!BaseContainerTools.SaveContainer(header, "", output))
		{
			error = "Header write failed. Check the mission folder and Workbench script-write permissions before retrying.\n" + output;
			return false;
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	[ButtonAttribute("Create mission data")]
	bool CreateHeader()
	{
		return true;
	}

	//------------------------------------------------------------------------------------------------
	[ButtonAttribute("Refresh metadata only")]
	bool RefreshOnly()
	{
		m_bMetadataOnly = true;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	[ButtonAttribute("Cancel")]
	bool Cancel()
	{
		return false;
	}
}

#endif
