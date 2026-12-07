[ComponentEditorProps(category: "GC Lobby/Mission", description: "Passive map outline or filled polygon using a shape's control points.")]
class GC_MapShapeComponentClass : ScriptComponentClass
{
}

class GC_MapShapeComponent : ScriptComponent
{
	[Attribute("1", UIWidgets.CheckBox, "Show this shape on maps. Independent of AO enforcement.", category: "Map shape")]
	protected bool m_bEnabled;
	[Attribute("0", UIWidgets.CheckBox, "Frame this visible polygon when the map opens in lobby or briefing, with a margin around all opted-in shapes. Also frame once on the first map opening during play; later openings preserve manual pan and zoom.", category: "Map shape")]
	protected bool m_bAutoFrameMap;
	[Attribute("", UIWidgets.Auto, "Empty shows everyone; otherwise only these native faction keys can see the shape.", category: "Map shape")]
	protected ref array<FactionKey> m_aFactionKeys;
	[Attribute("0", UIWidgets.CheckBox, "Also show a faction-filtered shape to viewers with no faction.", category: "Map shape")]
	protected bool m_bVisibleWithoutFaction;
	[Attribute("0", UIWidgets.CheckBox, "Require faction assignment even when the faction list is empty.", category: "Map shape")]
	protected bool m_bRequireFaction;
	[Attribute("0.2 0.5 1 1", UIWidgets.ColorPicker, "Outline color and opacity. Set opacity to zero to hide the outline.", category: "Outline")]
	protected ref Color m_LineColor;
	[Attribute("3", UIWidgets.EditBox, "Line width in UI pixels or world metres when World Line Width is enabled.", category: "Outline")]
	protected float m_fLineWidth;
	[Attribute("0", UIWidgets.CheckBox, "Measure line width in metres so it scales with map zoom.", category: "Outline")]
	protected bool m_bWorldLineWidth;
	[Attribute("0", UIWidgets.CheckBox, "Use the outline faction color. No matching faction uses Outline Color.", category: "Outline")]
	protected bool m_bFactionColor;
	[Attribute("", UIWidgets.Auto, "Optional faction key for outline tint, independent of visibility. Empty uses the first listed visibility faction.", category: "Outline")]
	protected FactionKey m_sOutlineFactionKey;
	[Attribute("1", UIWidgets.CheckBox, "Draw a uniform solid fill. Disable for outline only.", category: "Fill")]
	protected bool m_bFillEnabled;
	[Attribute("0", UIWidgets.CheckBox, "Fill the polygon while keeping its authored outline open.", category: "Fill")]
	protected bool m_bFillOpenShape;
	[Attribute("0", UIWidgets.CheckBox, "Fill outside the polygon instead of inside. The interior remains clear.", category: "Fill")]
	protected bool m_bInvertFill;
	[Attribute("0", UIWidgets.Hidden)]
	protected bool m_bAllowAuthoredCrossings;
	[Attribute("0.2 0.5 1 0.2", UIWidgets.ColorPicker, "Solid fill color and opacity. Low opacity keeps terrain and grid readable.", category: "Fill")]
	protected ref Color m_FillColor;
	protected ShapeEntity m_Shape;
	protected GC_AOLimitEntity m_AO;
	protected GC_MapShapeSystem m_System;
	protected ref array<vector> m_aRuntimePoints;
	protected ref array<vector> m_aCheckedPoints;
	protected bool m_bCheckedPolygonValid;
	protected ref array<vector> m_aRecordedSourcePoints;
	protected int m_iRecordedOutlineColor;
	protected bool m_bRecordedClosed;

	//------------------------------------------------------------------------------------------------
	//! Style and audience setters already advance the system revision. Native
	//! control points, transforms and faction colors can change independently.
	bool ObserveRecordingInputs()
	{
		if (!m_bEnabled || !m_Shape)
			return false;
		int color = GetOutlineColor().PackToInt();
		bool closed = true;
		array<vector> points = {};
		if (m_AO)
			m_AO.GetMapPolygon(points);
		else if (!m_aRuntimePoints)
		{
			closed = m_Shape.IsClosed();
			m_Shape.GetPointsPositions(points);
			if (points.Count() > 128)
				points.Clear();
			else
			{
				for (int i; i < points.Count(); i++)
					points[i] = m_Shape.CoordToParent(points[i]);
			}
		}
		if (m_aRecordedSourcePoints && color == m_iRecordedOutlineColor && closed == m_bRecordedClosed
			&& GC_MapPolygon.SamePoints(points, m_aRecordedSourcePoints))
			return false;
		m_iRecordedOutlineColor = color;
		m_bRecordedClosed = closed;
		m_aRecordedSourcePoints = points;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Trusted server API; existing and joining map viewers receive current state.
	bool SetEnabled(bool enabled)
	{
		if (!Replication.IsServer() || !m_System)
			return false;
		m_bEnabled = enabled;
		m_System.Changed();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	bool SetFactionKeys(array<string> factions)
	{
		if (!Replication.IsServer() || !m_System)
			return false;
		m_aFactionKeys = {};
		if (factions)
			m_aFactionKeys.Copy(GC_FactionKeys.FromStrings(factions));
		m_System.Changed();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	bool SetAutoFrameMap(bool enabled)
	{
		if (!Replication.IsServer() || !m_System)
			return false;
		m_bAutoFrameMap = enabled;
		m_System.Changed();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	bool SetStyle(int lineColor, float width, bool factionColor, bool fillEnabled, int fillColor)
	{
		if (!Replication.IsServer() || !m_System || width < 1 || width > 20)
			return false;
		m_LineColor = Color.FromInt(lineColor);
		m_fLineWidth = width;
		m_bFactionColor = factionColor;
		m_bFillEnabled = fillEnabled;
		m_FillColor = Color.FromInt(fillColor);
		m_System.Changed();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	bool SetInvertFill(bool inverted)
	{
		if (!Replication.IsServer() || !m_System)
			return false;
		m_bInvertFill = inverted;
		m_System.Changed();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Standalone runtime geometry is copied in world coordinates. On an AO, use
	//! GC_AOLimitEntity.SetPolygon so enforcement and drawing share one polygon.
	bool SetPolygon(array<vector> points)
	{
		if (!Replication.IsServer() || !m_System || m_AO || !GC_MapPolygon.IsValid(points))
			return false;
		m_aRuntimePoints = {};
		m_aRuntimePoints.Copy(points);
		m_System.Changed();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected bool ValidSnapshotPolygon(array<vector> points)
	{
		// Snapshots own their projected point array. Compare the current world
		// coordinates so moving the shape or changing its geometry revalidates it.
		if (!m_aCheckedPoints || !GC_MapPolygon.SamePoints(points, m_aCheckedPoints))
		{
			m_bCheckedPolygonValid = GC_MapPolygon.IsValid(points);
			m_aCheckedPoints = points;
		}
		return m_bCheckedPolygonValid;
	}

	//------------------------------------------------------------------------------------------------
	//! Recipient filtering happens on authority, before geometry is sent.
	void AppendSnapshot(int playerId, array<int> counts, array<int> colors, array<int> fills, array<bool> inverted, array<float> widths, array<vector> points, array<vector> frameBounds = null, array<int> openLines = null, array<int> worldWidthLines = null)
	{
		AppendFactionSnapshot(GC_LobbyManager.GetManager().GetPlayerFaction(playerId), counts, colors, fills, inverted, widths, points, frameBounds, openLines, worldWidthLines);
	}

	//------------------------------------------------------------------------------------------------
	//! Same presentation rules for recorded faction perspectives, without a connected player.
	void AppendFactionSnapshot(Faction faction, array<int> counts, array<int> colors, array<int> fills, array<bool> inverted, array<float> widths, array<vector> points, array<vector> frameBounds = null, array<int> openLines = null, array<int> worldWidthLines = null)
	{
		if (!m_bEnabled || !m_Shape)
			return;
		if (!faction && m_bRequireFaction)
			return;
		if (m_aFactionKeys && !m_aFactionKeys.IsEmpty())
		{
			if (faction && !m_aFactionKeys.Contains(faction.GetFactionKey()))
				return;
			if (!faction && !m_bVisibleWithoutFaction)
				return;
		}
		array<vector> polygon = {};
		bool closed = true;
		bool splineOutline = false;
		if (m_AO)
			m_AO.GetMapPolygon(polygon);
		else if (m_aRuntimePoints)
			polygon.Copy(m_aRuntimePoints);
		else
		{
			closed = m_Shape.IsClosed();
			if (!closed && (!openLines || (m_bFillEnabled && (!m_bFillOpenShape || m_bInvertFill))))
				return;
			splineOutline = !m_bFillEnabled && !m_bInvertFill && SplineShapeEntity.Cast(m_Shape);
			m_Shape.GetPointsPositions(polygon);
			// Apply the map snapshot point limit before projecting authored points.
			if (polygon.Count() > 128)
				return;
			if (splineOutline && polygon.Count() == 2)
			{
				if (!openLines)
					return;
				closed = false;
			}
			for (int i; i < polygon.Count(); i++)
				polygon[i] = m_Shape.CoordToParent(polygon[i]);
		}
		// Spline outlines can cross themselves because they never need triangulation.
		// Reviewed decorative fills pass their exact point order to the canvas polygon command.
		bool authoredCrossings = m_bAllowAuthoredCrossings && closed && m_bFillEnabled && !m_bInvertFill
			&& !m_bAutoFrameMap && !m_AO && !m_aRuntimePoints && PolylineShapeEntity.Cast(m_Shape);
		bool aoCrossings = m_AO && m_AO.AllowsAuthoredCrossings();
		if (polygon.Count() < 2 || (authoredCrossings && polygon.Count() < 3)
			|| ((closed || m_bFillEnabled) && !splineOutline && !authoredCrossings && !aoCrossings && !ValidSnapshotPolygon(polygon)))
			return;
		if (aoCrossings && m_bFillEnabled && m_bInvertFill)
		{
			array<vector> splitPoints = {};
			if (!GC_MapPolygon.SplitCrossingEdges(polygon, splitPoints))
				return;
			polygon = splitPoints;
		}
		if (m_bAutoFrameMap && frameBounds)
		{
			if (frameBounds.IsEmpty())
			{
				frameBounds.Insert(polygon[0]);
				frameBounds.Insert(polygon[0]);
			}
			vector minimum = frameBounds[0];
			vector maximum = frameBounds[1];
			foreach (vector point : polygon)
			{
				minimum[0] = Math.Min(minimum[0], point[0]);
				minimum[2] = Math.Min(minimum[2], point[2]);
				maximum[0] = Math.Max(maximum[0], point[0]);
				maximum[2] = Math.Max(maximum[2], point[2]);
			}
			frameBounds[0] = minimum;
			frameBounds[1] = maximum;
		}
		Color lineColor = GetOutlineColor();
		int fill;
		if (m_bFillEnabled)
			fill = m_FillColor.PackToInt();
		if (!closed)
			openLines.Insert(counts.Count());
		bool worldWidth = m_bWorldLineWidth && worldWidthLines;
		if (worldWidth)
			worldWidthLines.Insert(counts.Count());
		counts.Insert(polygon.Count());
		colors.Insert(lineColor.PackToInt());
		fills.Insert(fill);
		inverted.Insert(closed && m_bInvertFill);
		if (worldWidth)
			widths.Insert(Math.Max(1, m_fLineWidth));
		else
			widths.Insert(Math.Clamp(m_fLineWidth, 1, 20));
		points.InsertAll(polygon);
	}

	//------------------------------------------------------------------------------------------------
	protected Color GetOutlineColor()
	{
		Color lineColor = m_LineColor;
		if (m_bFactionColor)
		{
			string key = m_sOutlineFactionKey;
			if (key.IsEmpty() && m_aFactionKeys && !m_aFactionKeys.IsEmpty())
				key = m_aFactionKeys[0];
			Faction colorFaction;
			FactionManager factions = GetGame().GetFactionManager();
			if (factions)
				colorFaction = factions.GetFactionByKey(key);
			if (colorFaction)
				lineColor = colorFaction.GetFactionColor();
		}
		return lineColor;
	}

	//------------------------------------------------------------------------------------------------
	protected void RegisterShape()
	{
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!mode || !Replication.IsServer())
			return;
		m_Shape = ShapeEntity.Cast(GetOwner());
		m_AO = GC_AOLimitEntity.Cast(GetOwner());
		m_System = mode.GetMapShapes();
		if (m_Shape && m_System)
			m_System.Register(this);
		else
			Print("GC | Map shape | Requires a ShapeEntity and active GC Lobby map system", LogLevel.ERROR);
	}

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
#ifdef WORKBENCH
		if (!SCR_Global.IsEditMode())
			m_EditorPreview = null;
#endif
		if (!SCR_Global.IsEditMode() && Replication.IsServer())
			GetGame().GetCallqueue().CallLater(RegisterShape, 0);
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
#ifdef WORKBENCH
		m_EditorPreview = null;
#endif
		if (GetGame())
			GetGame().GetCallqueue().Remove(RegisterShape);
		if (m_System)
			m_System.Unregister(this);
		super.OnDelete(owner);
	}

#ifdef WORKBENCH
	protected ref GC_MapShapePreview m_EditorPreview;

	//------------------------------------------------------------------------------------------------
	override int _WB_GetAfterWorldUpdateSpecs(IEntity owner, IEntitySource src)
	{
		return EEntityFrameUpdateSpecs.CALL_ALWAYS;
	}

	//------------------------------------------------------------------------------------------------
	override void _WB_AfterWorldUpdate(IEntity owner, float timeSlice)
	{
		ShapeEntity shape = ShapeEntity.Cast(owner);
		if (!m_bEnabled || !GC_MapShapePreview.IsSelected(shape))
		{
			m_EditorPreview = null;
			return;
		}
		// Enabled authoring previews show the configured style regardless of audience.
		if (!m_EditorPreview)
			m_EditorPreview = new GC_MapShapePreview();
		int fill;
		if (m_bFillEnabled && m_FillColor)
			fill = m_FillColor.PackToInt();
		Color lineColor = GetOutlineColor();
		m_EditorPreview.Update(shape, lineColor.PackToInt(), m_fLineWidth, fill, m_bInvertFill);
	}
#endif
}
