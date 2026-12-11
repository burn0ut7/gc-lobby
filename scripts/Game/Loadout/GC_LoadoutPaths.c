#ifdef WORKBENCH
//! Shared addon and current-world authoring locations. Folder categories do not change native affiliation.
class GC_LoadoutPaths
{
	static const string CHARACTERS = "Prefabs/Characters/Factions/";
	static const string LEGACY = "Prefabs/Loadouts/";
	static const string ROOT_TEAM = "(Root)";
	static const string DEFAULT_ADDON = "GlobalConflictsUnitsDev";
	static const string WORLD = "World";
	protected static string s_sSharedAddon;
	protected static bool s_bResolved;

	//------------------------------------------------------------------------------------------------
	static string SharedAddon()
	{
		if (s_bResolved)
			return s_sSharedAddon;

		s_bResolved = true;
		string requested;
		if (!System.GetCLIParam("gcLoadoutAddon", requested))
			s_sSharedAddon = DEFAULT_ADDON;
		else
		{
			// Resolve an actual project ID. Never interpret a user-supplied path as a mount.
			array<string> guids = {};
			GameProject.GetLoadedAddons(guids);
			foreach (string guid : guids)
			{
				if (GameProject.GetAddonID(guid) == requested && requested != "ArmaReforger" && requested != "core")
				{
					s_sSharedAddon = requested;
					break;
				}
			}
		}
		return s_sSharedAddon;
	}

	//------------------------------------------------------------------------------------------------
	static string SharedMount()
	{
		if (SharedAddon().IsEmpty())
			return string.Empty;
		return "$" + SharedAddon() + ":";
	}

	//------------------------------------------------------------------------------------------------
	//! Resolve only a saved world on disk. Packed worlds cannot host authored resources.
	static string WorldDirectory(out string mount)
	{
		mount = string.Empty;
		string world = GetGame().GetWorldFile();
		int separator = world.IndexOf(":");
		if (!world.StartsWith("$") || separator < 2 || !world.EndsWith(".ent"))
			return string.Empty;
		string absolute;
		if (!Workbench.GetAbsolutePath(world, absolute) || !FileIO.FileExists(absolute))
			return string.Empty;
		mount = world.Substring(0, separator + 1);
		string relative = world.Substring(separator + 1, world.Length() - separator - 1);
		return FilePath.StripExtension(relative) + "/Loadouts/";
	}

	//------------------------------------------------------------------------------------------------
	static string WorldPrefix(string path, out string mount)
	{
		if (!path.Contains("/Loadouts/"))
			return string.Empty;
		string directory = WorldDirectory(mount);
		if (!directory.IsEmpty() && path.StartsWith(directory))
			return directory;
		return string.Empty;
	}

	//------------------------------------------------------------------------------------------------
	static string MountFor(string relative)
	{
		string mount;
		if (!WorldPrefix(relative, mount).IsEmpty())
			return mount;
		if (relative.StartsWith(CHARACTERS) || relative.StartsWith(LEGACY))
			return SharedMount();
		return string.Empty;
	}

	//------------------------------------------------------------------------------------------------
	static bool Resolve(string relative, out string absolute, bool mustExist = true)
	{
		string mount = MountFor(relative);
		return !mount.IsEmpty() && Workbench.GetAbsolutePath(mount + relative, absolute, mustExist);
	}

	//------------------------------------------------------------------------------------------------
	static bool AllowedFile(string absolute)
	{
		absolute.Replace("\\", "/");
		string mount;
		string world = WorldDirectory(mount);
		string shared = SharedMount();
		array<string> mounts = {};
		if (!shared.IsEmpty())
			mounts.Insert(shared);
		if (!world.IsEmpty() && mount != shared)
			mounts.Insert(mount);
		foreach (string candidate : mounts)
		{
			string root;
			if (!Workbench.GetAbsolutePath(candidate, root))
				continue;
			root.Replace("\\", "/");
			if (!root.EndsWith("/"))
				root += "/";
			if (!absolute.StartsWith(root))
				continue;
			string relative = absolute.Substring(root.Length(), absolute.Length() - root.Length());
			if (MountFor(relative) == candidate && Allowed(relative))
				return true;
		}
		return false;
	}

	//------------------------------------------------------------------------------------------------
	static bool Parts(ResourceName resource, out string faction, out string team)
	{
		string path = resource.GetPath();
		array<string> parts = {};
		path.Split("/", parts, true);
		int first;
		string mount;
		string directory = WorldPrefix(path, mount);
		if (!directory.IsEmpty())
		{
			faction = WORLD;
			parts.Clear();
			path.Substring(directory.Length(), path.Length() - directory.Length()).Split("/", parts, true);
		}
		else if (path.StartsWith(CHARACTERS) && parts.Count() >= 6)
		{
			faction = parts[3] + "/" + parts[4];
			first = 5;
		}
		else if (path.StartsWith(LEGACY) && parts.Count() >= 4)
		{
			faction = "Loadouts/" + parts[2];
			first = 3;
		}
		else
			return false;
		team = string.Empty;
		for (int i = first; i < parts.Count() - 1; i++)
		{
			if (!team.IsEmpty())
				team += "/";
			team += parts[i];
		}
		if (team.IsEmpty())
			team = ROOT_TEAM;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	static bool ValidSegments(string value)
	{
		if (value.IsEmpty() || value.StartsWith("/") || value.EndsWith("/") || value.Contains("//") || value.Contains("\\"))
			return false;
		array<string> parts = {};
		value.Split("/", parts, true);
		foreach (string part : parts)
			if (!GC_LoadoutPrefab.ValidName(part))
				return false;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	static string Directory(string faction, string team)
	{
		if (!ValidSegments(faction) || (team != ROOT_TEAM && !ValidSegments(team)))
			return string.Empty;
		array<string> parts = {};
		faction.Split("/", parts, true);
		string directory;
		if (faction == WORLD)
		{
			string mount;
			directory = WorldDirectory(mount);
			if (directory.IsEmpty())
				return string.Empty;
			if (team == ROOT_TEAM)
				return directory;
			return directory + team + "/";
		}
		if (parts.Count() == 2 && parts[0] == "Loadouts")
			directory = LEGACY + parts[1];
		else if (parts.Count() == 2 && (parts[0] == "BLUFOR" || parts[0] == "OPFOR" || parts[0] == "INDFOR" || parts[0] == "CIV"))
			directory = CHARACTERS + faction;
		else
			return string.Empty;
		if (team != ROOT_TEAM)
			directory += "/" + team;
		return directory + "/";
	}

	//------------------------------------------------------------------------------------------------
	static bool Allowed(string relativePath)
	{
		if (!relativePath.EndsWith(".et"))
			return false;
		string mount;
		string directory = WorldPrefix(relativePath, mount);
		if (!directory.IsEmpty())
			relativePath = relativePath.Substring(directory.Length(), relativePath.Length() - directory.Length());
		else if (!relativePath.StartsWith(CHARACTERS) && !relativePath.StartsWith(LEGACY))
			return false;
		return ValidSegments(FilePath.StripExtension(relativePath));
	}

	//------------------------------------------------------------------------------------------------
	static bool Equipment(string path)
	{
		string mount;
		string world = WorldPrefix(path, mount);
		if (!world.IsEmpty())
			path = path.Substring(world.Length() - 1, path.Length() - world.Length() + 1);
		path.ToLower();
		return path.Contains("/weapons/") || path.Contains("/equipment/");
	}

	//------------------------------------------------------------------------------------------------
	static string EquipmentDirectory(ResourceName resource, bool weapon = false)
	{
		string directory = FilePath.StripFileName(resource.GetPath());
		string mount;
		string world = WorldPrefix(directory, mount);
		string folded = "/" + directory.Substring(world.Length(), directory.Length() - world.Length());
		folded.ToLower();
		int equipment = folded.IndexOf("/equipment/");
		if (equipment < 0)
			equipment = folded.IndexOf("/weapons/");
		if (equipment >= 0)
			directory = directory.Substring(0, world.Length() + equipment);
		if (weapon)
			return directory + "Weapons/";
		return directory + "Equipment/";
	}

	//------------------------------------------------------------------------------------------------
	static bool Template(string path)
	{
		path.ToLower();
		string name = FilePath.StripPath(path);
		return path.Contains("/deprecated/") || name.Contains("_base.") || name.Contains("_base_") || name.Contains("baseloadout");
	}
}
#endif
