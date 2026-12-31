class GC_EventMapSymbol
{
	ref array<float> position;
	string label;
	float rotation;
	float size;
	float minSize;
	bool worldScale;
	int color;
	ResourceName iconResource;
	string iconName;

	bool SerializationLoad(LoadContext context)
	{
		if (!context.ReadValue("position", position) || !context.ReadValue("label", label) || !context.ReadValue("rotation", rotation))
			return false;
		if (!context.ReadValue("size", size) || !context.ReadValue("minSize", minSize) || !context.ReadValue("worldScale", worldScale))
			return false;
		if (!context.ReadValue("color", color) || !context.ReadValue("iconResource", iconResource) || !context.ReadValue("iconName", iconName))
			return false;
		return GC_EventMapBoard.ValidPosition(position)
			&& size >= 1 && size <= 2048 && minSize >= 0 && minSize <= 512
			&& rotation >= -360 && rotation <= 360 && label.Length() <= 640
			&& iconResource.Length() <= 512 && (iconResource.EndsWith(".edds") || (iconResource.EndsWith(".imageset") && !iconName.IsEmpty()));
	}

	bool SerializationSave(SaveContext context)
	{
		context.WriteValue("position", position);
		context.WriteValue("label", label);
		context.WriteValue("rotation", rotation);
		context.WriteValue("size", size);
		context.WriteValue("minSize", minSize);
		context.WriteValue("worldScale", worldScale);
		context.WriteValue("color", color);
		context.WriteValue("iconResource", iconResource);
		context.WriteValue("iconName", iconName);
		return true;
	}

	GC_BriefingMarker Create(string name, GC_BriefingMarker seed = null)
	{
		GC_BriefingMarker result = new GC_BriefingMarker();
		result.Set(name, iconResource, "", iconName, Vector(position[0], position[1], position[2]), rotation, worldScale, size, minSize, label, null, SCR_EGameModeState.PREGAME, false, true, color);
		if (seed)
			result.SetDrawOrder(seed.GetZOrder(), seed.GetHoverZOrder());
		result.SetTextColor(color);
		return result;
	}
}

class GC_EventMapEdit
{
	string sourceName;
	ref array<float> originalPosition;
	ref GC_EventMapSymbol marker;

	bool SerializationLoad(LoadContext context)
	{
		return context.ReadValue("sourceName", sourceName)
			&& context.ReadValue("originalPosition", originalPosition)
			&& context.ReadValue("marker", marker) && marker && GC_EventMapBoard.ValidPosition(originalPosition);
	}

	bool SerializationSave(SaveContext context)
	{
		context.WriteValue("sourceName", sourceName);
		context.WriteValue("originalPosition", originalPosition);
		context.WriteValue("marker", marker);
		return true;
	}
}

class GC_EventMapStroke
{
	ref array<float> points;
	float width;
	bool worldWidth;
	bool closed;
	bool inverted;
	int lineColor;
	int fillColor;

	bool SerializationLoad(LoadContext context)
	{
		return context.ReadValue("points", points)
			&& context.ReadValue("width", width)
			&& context.ReadValue("worldWidth", worldWidth)
			&& context.ReadValue("closed", closed)
			&& context.ReadValue("inverted", inverted)
			&& context.ReadValue("lineColor", lineColor)
			&& context.ReadValue("fillColor", fillColor) && Valid();
	}

	bool SerializationSave(SaveContext context)
	{
		context.WriteValue("points", points);
		context.WriteValue("width", width);
		context.WriteValue("worldWidth", worldWidth);
		context.WriteValue("closed", closed);
		context.WriteValue("inverted", inverted);
		context.WriteValue("lineColor", lineColor);
		context.WriteValue("fillColor", fillColor);
		return true;
	}

	protected bool Valid()
	{
		if (!points || points.Count() < 4 || points.Count() > 8192 || points.Count() % 2 != 0 || width < 0 || width > 112.5)
			return false;
		if ((closed && points.Count() < 6) || (!closed && inverted))
			return false;
		foreach (float coordinate : points)
		{
			if (Math.AbsFloat(coordinate) > 1000000)
				return false;
		}
		return true;
	}
}

//! A CO's plain-text overlay. Never write these pages into the replicated mission catalog.
class GC_EventPage
{
	int order;
	string title;
	string content;

	//------------------------------------------------------------------------------------------------
	bool SerializationLoad(LoadContext context)
	{
		if (!context.ReadValue("order", order) || order < 0 || (order > 32 && order < 100) || order > 107)
			return false;
		if (!context.ReadValue("title", title) || title.Trim().IsEmpty() || title.Length() > 128 || title.Contains("\n"))
			return false;
		if (!context.ReadValue("content", content) || content.Trim().IsEmpty() || content.Length() > 16384)
			return false;
		return !title.Contains("<") && !title.Contains(">") && !content.Contains("<") && !content.Contains(">");
	}

	//------------------------------------------------------------------------------------------------
	bool SerializationSave(SaveContext context)
	{
		return context.WriteValue("order", order) && context.WriteValue("title", title) && context.WriteValue("content", content);
	}
}

class GC_EventMapBoard
{
	string faction;
	ref array<ref GC_EventMapSymbol> markers;
	ref array<ref GC_EventMapStroke> shapes;
	ref array<ref GC_EventMapEdit> markerEdits;
	ref array<ref GC_EventPage> pages = {};

	bool SerializationLoad(LoadContext context)
	{
		if (!context.ReadValue("faction", faction) || faction.IsEmpty() || faction.Length() > 128)
			return false;
		if (!context.ReadValue("markers", markers) || !markers || markers.Count() > 512 || markers.Contains(null))
			return false;
		if (!context.ReadValue("shapes", shapes) || !shapes || shapes.Count() > 384 || shapes.Contains(null))
			return false;
		if (context.DoesKeyExist("pages"))
		{
			if (!context.ReadValue("pages", pages) || !pages || pages.Count() > 41)
				return false;
			array<int> orders = {};
			int bytes;
			foreach (GC_EventPage page : pages)
			{
				if (!page || orders.Contains(page.order))
					return false;
				bytes += page.content.Length();
				if (bytes > 65536)
					return false;
				orders.Insert(page.order);
			}
		}
		return context.ReadValue("markerEdits", markerEdits) && markerEdits && markerEdits.Count() <= 512 && !markerEdits.Contains(null);
	}

	bool SerializationSave(SaveContext context)
	{
		context.WriteValue("faction", faction);
		context.WriteValue("markers", markers);
		context.WriteValue("shapes", shapes);
		context.WriteValue("markerEdits", markerEdits);
		context.WriteValue("pages", pages);
		return true;
	}

	static bool ValidPosition(array<float> xyz)
	{
		return xyz && xyz.Count() == 3 && Math.AbsFloat(xyz[0]) <= 1000000 && Math.AbsFloat(xyz[1]) <= 1000000 && Math.AbsFloat(xyz[2]) <= 1000000;
	}

	//------------------------------------------------------------------------------------------------
	//! Only replace a currently visible authored page. Private messages and runtime gates win.
	void ApplyPages(GC_LobbyManager manager, array<ref GC_Briefing> visible)
	{
		array<string> team = {faction};
		foreach (GC_EventPage page : pages)
		{
			GC_Briefing seed = manager.GetBriefing(page.order);
			int index = -1;
			if (page.order < 100)
			{
				if (!seed || seed.GetShowAtGameModeState() != SCR_EGameModeState.PREGAME || seed.IsGameModeStateInverted())
					continue;
				index = visible.Find(seed);
				if (index < 0)
					continue;
			}
			else if (seed)
				continue;

			GC_Briefing overlay = new GC_Briefing();
			if (index >= 0)
			{
				overlay.Set(page.order, page.title, page.content, team, SCR_EGameModeState.PREGAME, false, true, GC_EBriefingAudience.DEFAULT, seed.GetIcon(), seed.GetIconName());
				visible[index] = overlay;
			}
			else
			{
				overlay.Set(page.order, page.title, page.content, team, SCR_EGameModeState.PREGAME);
				visible.Insert(overlay);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	void ApplyMarkers(array<ref GC_BriefingMarker> visible)
	{
		// Match edits against the original visible seeds before adding event-only symbols.
		map<int, ref GC_BriefingMarker> replacements = new map<int, ref GC_BriefingMarker>();
		foreach (GC_EventMapEdit edit : markerEdits)
		{
			int match = -1;
			vector original = Vector(edit.originalPosition[0], edit.originalPosition[1], edit.originalPosition[2]);
			foreach (int index, GC_BriefingMarker seed : visible)
			{
				if (!edit.sourceName.IsEmpty())
				{
					if (seed.GetName() != edit.sourceName)
						continue;
				}
				else if (vector.DistanceSq(seed.GetWorldPosition(), original) > 0.01)
					continue;
				if (match >= 0)
				{
					match = -1;
					break;
				}
				match = index;
			}
			if (match >= 0)
				replacements.Set(match, edit.marker.Create(visible[match].GetName(), visible[match]));
		}
		foreach (int index, GC_BriefingMarker replacement : replacements)
			visible[index] = replacement;
		foreach (int index, GC_EventMapSymbol symbol : markers)
			visible.Insert(symbol.Create(string.Format("GC_Event/%1/%2", faction, index)));
	}

	void AppendShapes(array<int> counts, array<int> colors, array<int> fills, array<bool> invertedFlags, array<float> widths, array<vector> vertices, array<int> openLines, array<int> worldWidths)
	{
		foreach (GC_EventMapStroke stroke : shapes)
		{
			if (!stroke.closed)
				openLines.Insert(counts.Count());
			if (stroke.worldWidth)
				worldWidths.Insert(counts.Count());
			counts.Insert(stroke.points.Count() / 2);
			int outline = stroke.lineColor;
			if (stroke.width == 0)
				outline = 0;
			colors.Insert(outline);
			int fill;
			if (stroke.closed)
				fill = stroke.fillColor;
			fills.Insert(fill);
			invertedFlags.Insert(stroke.inverted);
			widths.Insert(stroke.width);
			for (int i = 0; i < stroke.points.Count(); i += 2)
				vertices.Insert(Vector(stroke.points[i], 0, stroke.points[i + 1]));
		}
	}
}
