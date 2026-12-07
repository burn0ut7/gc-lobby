//! Recorded map presentation. Geometry is world X/Z; native colors are packed ARGB.
class GC_TelemetryMapShape
{
	ref array<float> m_aPoints = {};
	int m_iLineColor;
	int m_iFillColor;
	float m_fWidth;
	bool m_bInverted;
	bool m_bClosed = true;
	bool m_bWorldWidth;
	bool m_bDrawing;

	void Write(JsonSaveContext context)
	{
		context.WriteValue("points", m_aPoints);
		context.WriteValue("lineColor", m_iLineColor);
		context.WriteValue("fillColor", m_iFillColor);
		context.WriteValue("width", m_fWidth);
		context.WriteValue("inverted", m_bInverted);
		context.WriteValue("closed", m_bClosed);
		context.WriteValue("worldWidth", m_bWorldWidth);
		if (m_bDrawing)
			context.WriteValue("source", "tilw");
	}
}

class GC_TelemetryMapMarker
{
	vector m_vPosition;
	string m_sLabel;
	ResourceName m_sIcon;
	string m_sQuad;
	int m_iColor = Color.WHITE;
	float m_fRotation;
	float m_fSize = 32;
	float m_fMinSize;
	bool m_bWorldScale;
	int m_iNativeType = -1;
	int m_iNativeConfig = -1;
	int m_iNativeFlags;
	int m_iMilitaryIdentity = -1;
	int m_iMilitaryDimension = -1;

	void Write(JsonSaveContext context)
	{
		GC_TelemetryRecorder.WriteVector(context, "position", m_vPosition);
		context.WriteValue("label", m_sLabel);
		context.WriteValue("iconResource", m_sIcon);
		context.WriteValue("iconName", m_sQuad);
		context.WriteValue("color", m_iColor);
		context.WriteValue("rotation", m_fRotation);
		context.WriteValue("size", m_fSize);
		context.WriteValue("minSize", m_fMinSize);
		context.WriteValue("worldScale", m_bWorldScale);
		context.WriteValue("nativeType", m_iNativeType);
		context.WriteValue("nativeConfig", m_iNativeConfig);
		context.WriteValue("nativeFlags", m_iNativeFlags);
		context.WriteValue("militaryIdentity", m_iMilitaryIdentity);
		context.WriteValue("militaryDimension", m_iMilitaryDimension);
	}
}

//! Complete replacement snapshots make deletion and backward seeking unambiguous.
class GC_TelemetryMapSnapshot
{
	string m_sFaction;
	bool m_bMarkersAvailable;
	bool m_bDrawingsAvailable;
	ref array<ref GC_TelemetryMapShape> m_aShapes = {};
	ref array<ref GC_TelemetryMapMarker> m_aMarkers = {};

	void Write(JsonSaveContext context)
	{
		context.WriteValue("faction", m_sFaction);
		context.WriteValue("markersAvailable", m_bMarkersAvailable);
		context.WriteValue("drawingsAvailable", m_bDrawingsAvailable);
		int count = m_aShapes.Count();
		context.StartArray("shapes", count);
		foreach (GC_TelemetryMapShape shape : m_aShapes)
		{
			context.StartObject();
			shape.Write(context);
			context.EndObject();
		}
		context.EndArray();
		count = m_aMarkers.Count();
		context.StartArray("markers", count);
		foreach (GC_TelemetryMapMarker marker : m_aMarkers)
		{
			context.StartObject();
			marker.Write(context);
			context.EndObject();
		}
		context.EndArray();
	}
}

//! Read-only adapter; map systems retain all geometry and visibility ownership.
class GC_TelemetryMap
{
	protected ref map<string, string> m_mPrevious = new map<string, string>();
	protected ref GC_TelemetryDrawings m_Drawings = new GC_TelemetryDrawings();
	protected ref array<ref array<int>> m_aDrawingRows;
	protected vector m_vDrawingMapSize;
	protected vector m_vDrawingMapOffset;
	protected int m_iFaction = -1;
	protected float m_fNextCycle;
	protected ref GC_TelemetryMapSnapshot m_Snapshot;
	protected ref JsonSaveContext m_Encoding;
	protected ref array<SCR_MapMarkerBase> m_aNativeMarkers;
	protected int m_iStage;
	protected int m_iIndex;
	protected int m_iShapeRevision;
	protected int m_iCountedShapes;
	protected int m_iCountedMarkers;
	protected int m_iMinimumBytes;
	protected GC_MapPlans m_Plans;
	protected Faction m_Faction;
	protected int m_iPlanRevision;
	protected int m_iMarkerRevision;
	protected SCR_EGameModeState m_ePhase;
	protected ref map<string, ref array<ref GC_TelemetryMapMarker>> m_mBriefingMarkers = new map<string, ref array<ref GC_TelemetryMapMarker>>();
	protected bool m_bCaptureBriefingMarkers;
	protected bool m_bCheckCycle = true;
	protected bool m_bCycleChanged = true;
	protected int m_iObservedShape;
	protected int m_iCycleShapeRevision = -1;
	protected int m_iCycleNativeShapeRevision;
	protected int m_iCycleMarkerRevision = -1;
	protected SCR_EGameModeState m_eCyclePhase = -1;
	protected ref array<string> m_aCycleFactions = {};
	protected bool m_bHadNativeContent;
	protected bool m_bHadMarkerConfig;
	protected bool m_bHadDrawings;

	//------------------------------------------------------------------------------------------------
	//! Native markers and drawing rows can change in place. Keep sampling their
	//! full payload while present, including one final pass when they disappear.
	protected bool NeedsFactionCapture(GC_LobbyGameMode mode, GC_LobbyManager manager, FactionManager factions)
	{
		int revision = mode.GetMapShapes().GetRevision();
		int nativeRevision = mode.GetMapShapes().GetRecordingRevision();
		int markers = manager.GetBriefingMarkerRevision();
		SCR_EGameModeState phase = manager.GetLobbyPhase();
		bool changed = m_bCycleChanged || revision != m_iCycleShapeRevision || nativeRevision != m_iCycleNativeShapeRevision
			|| markers != m_iCycleMarkerRevision || phase != m_eCyclePhase;
		m_iCycleShapeRevision = revision;
		m_iCycleNativeShapeRevision = nativeRevision;
		m_iCycleMarkerRevision = markers;
		m_eCyclePhase = phase;
		int count = factions.GetFactionsCount();
		if (m_aCycleFactions.Count() != count)
		{
			m_aCycleFactions.Resize(count);
			changed = true;
		}
		for (int index; index < count; index++)
		{
			Faction faction = factions.GetFactionByIndex(index);
			string key;
			if (faction)
				key = faction.GetFactionKey();
			if (m_aCycleFactions[index] != key)
			{
				m_aCycleFactions[index] = key;
				changed = true;
			}
		}
		SCR_MapMarkerManagerComponent markerManager = SCR_MapMarkerManagerComponent.GetInstance();
		bool available = markerManager && markerManager.GetMarkerConfig();
		bool nativeContent = available && (!markerManager.GetStaticMarkers().IsEmpty() || !markerManager.GetDisabledMarkers().IsEmpty());
		array<ref array<int>> rows;
		bool drawings = m_Drawings.Read(rows);
		nativeContent = nativeContent || (drawings && !rows.IsEmpty());
		changed = changed || nativeContent || m_bHadNativeContent || available != m_bHadMarkerConfig || drawings != m_bHadDrawings;
		m_bHadNativeContent = nativeContent;
		m_bHadMarkerConfig = available;
		m_bHadDrawings = drawings;
		return changed;
	}

	float NextSampleTime()
	{
		return m_fNextCycle;
	}

	//------------------------------------------------------------------------------------------------
	void Sample(GC_TelemetryRecorder recorder, float now, int started)
	{
		if (now < m_fNextCycle)
			return;
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		FactionManager factions = GetGame().GetFactionManager();
		if (!Replication.IsServer() || !mode || !manager || !factions)
			return;
		if (factions.GetFactionsCount() > 64)
		{
			recorder.Stop("overflow");
			return;
		}
		if (m_bCheckCycle)
		{
			GC_MapShapeSystem system = mode.GetMapShapes();
			int checked;
			while (m_iObservedShape < system.GetShapeCount() && checked++ < 32 && System.GetTickCount(started) < GC_TelemetryRecorder.TICK_BUDGET_MS)
			{
				system.ObserveRecordingInputs(m_iObservedShape++);
			}
			if (m_iObservedShape < system.GetShapeCount())
				return;
			bool changed = NeedsFactionCapture(mode, manager, factions);
			m_iObservedShape = 0;
			m_bCycleChanged = false;
			if (!changed)
			{
				m_fNextCycle = now + 1000;
				return;
			}
			m_bCheckCycle = false;
		}
		Faction faction;
		if (m_iFaction >= 0)
			faction = factions.GetFactionByIndex(m_iFaction);
		GC_MapPlans plans = GC_MapPlans.GetInstance();
		int planRevision;
		if (plans)
			planRevision = plans.GetContentRevision();
		if (m_Snapshot && (m_iShapeRevision != mode.GetMapShapes().GetRevision()
			|| m_iMarkerRevision != manager.GetBriefingMarkerRevision() || m_Plans != plans
			|| m_iPlanRevision != planRevision || m_Faction != faction || m_ePhase != manager.GetLobbyPhase()))
		{
			ResetCapture();
			return;
		}
		if (!m_Snapshot)
		{
			int markerRevision = manager.GetBriefingMarkerRevision();
			SCR_EGameModeState phase = manager.GetLobbyPhase();
			if (markerRevision != m_iMarkerRevision || phase != m_ePhase)
				m_mBriefingMarkers.Clear();
			m_Snapshot = new GC_TelemetryMapSnapshot();
			if (faction)
				m_Snapshot.m_sFaction = faction.GetFactionKey();
			array<ref GC_TelemetryMapMarker> cached = m_mBriefingMarkers.Get(m_Snapshot.m_sFaction);
			m_bCaptureBriefingMarkers = !cached;
			if (cached)
			{
				foreach (GC_TelemetryMapMarker previous : cached)
					m_Snapshot.m_aMarkers.Insert(previous);
			}
			m_iShapeRevision = mode.GetMapShapes().GetRevision();
			m_iMarkerRevision = markerRevision;
			m_iPlanRevision = planRevision;
			m_Plans = plans;
			m_Faction = faction;
			m_ePhase = phase;
		}
		// Each unit visits one source/encoded item. Share the recorder deadline;
		// retaining cursors avoids restarting expensive collections next frame.
		GC_MapShapeSystem shapes = mode.GetMapShapes();
		array<ref GC_BriefingMarker> markers;
		int markerCountToCapture;
		if (m_iStage == 0 && m_bCaptureBriefingMarkers)
		{
			markers = manager.GetBriefingMarkers();
			markerCountToCapture = markers.Count();
		}
		int sourceShapeCount = shapes.GetShapeCount();
		for (int unit; unit < 32 && recorder.IsRunning() && System.GetTickCount(started) < GC_TelemetryRecorder.TICK_BUDGET_MS; unit++)
		{
			if (m_iStage == 0)
			{
				if (m_iIndex < Math.Max(sourceShapeCount, markerCountToCapture))
				{
					if (m_iIndex < sourceShapeCount)
						CaptureShape(shapes, faction, m_iIndex);
					if (m_iIndex < markerCountToCapture)
						CaptureMarker(markers[m_iIndex], faction);
					m_iIndex++;
				}
				else
				{
					if (m_bCaptureBriefingMarkers)
					{
						array<ref GC_TelemetryMapMarker> authored = {};
						foreach (GC_TelemetryMapMarker marker : m_Snapshot.m_aMarkers)
							authored.Insert(marker);
						m_mBriefingMarkers.Set(m_Snapshot.m_sFaction, authored);
					}
					m_aNativeMarkers = {};
					SCR_MapMarkerManagerComponent nativeMarkers = SCR_MapMarkerManagerComponent.GetInstance();
					if (nativeMarkers && nativeMarkers.GetMarkerConfig())
					{
						m_Snapshot.m_bMarkersAvailable = true;
						m_aNativeMarkers.InsertAll(nativeMarkers.GetStaticMarkers());
						m_aNativeMarkers.InsertAll(nativeMarkers.GetDisabledMarkers());
					}
					if (!m_aNativeMarkers.IsEmpty() || m_Snapshot.m_bMarkersAvailable != m_bHadMarkerConfig)
						m_bCycleChanged = true;
					NextStage();
				}
			}
			else if (m_iStage == 1)
			{
				if (m_iIndex < m_aNativeMarkers.Count())
					CaptureSharedMarker(m_Snapshot, m_iFaction, m_aNativeMarkers[m_iIndex++]);
				else
				{
					PrepareDrawings(recorder);
					if (m_aDrawingRows || m_Snapshot.m_bDrawingsAvailable != m_bHadDrawings)
						m_bCycleChanged = true;
					NextStage();
				}
			}
			else if (m_iStage == 2)
			{
				if (!CaptureDrawing(recorder, m_Snapshot, m_iFaction, m_iIndex++))
				{
					m_Encoding = new JsonSaveContext();
					m_Encoding.SetMaxDecimalPlaces(6);
					m_Encoding.WriteValue("faction", m_Snapshot.m_sFaction);
					m_Encoding.WriteValue("markersAvailable", m_Snapshot.m_bMarkersAvailable);
					m_Encoding.WriteValue("drawingsAvailable", m_Snapshot.m_bDrawingsAvailable);
					int shapeCount = m_Snapshot.m_aShapes.Count();
					m_Encoding.StartArray("shapes", shapeCount);
					NextStage();
				}
			}
			else if (m_iStage == 3)
			{
				if (m_iIndex < m_Snapshot.m_aShapes.Count())
				{
					m_Encoding.StartObject();
					m_Snapshot.m_aShapes[m_iIndex++].Write(m_Encoding);
					m_Encoding.EndObject();
				}
				else
				{
					m_Encoding.EndArray();
					int markerCount = m_Snapshot.m_aMarkers.Count();
					m_Encoding.StartArray("markers", markerCount);
					NextStage();
				}
			}
			else if (m_iStage == 4)
			{
				if (m_iIndex < m_Snapshot.m_aMarkers.Count())
				{
					m_Encoding.StartObject();
					m_Snapshot.m_aMarkers[m_iIndex++].Write(m_Encoding);
					m_Encoding.EndObject();
				}
				else
				{
					m_Encoding.EndArray();
					NextStage();
				}
			}
			else
			{
				string encoded = m_Encoding.SaveToString();
				if (!m_Encoding.IsValid() || encoded.Length() > 65536)
					recorder.Stop("overflow");
				else if (!m_mPrevious.Contains(m_Snapshot.m_sFaction) || m_mPrevious.Get(m_Snapshot.m_sFaction) != encoded)
				{
					if (recorder.CommitMapSnapshot(encoded) > 0)
						m_mPrevious.Set(m_Snapshot.m_sFaction, encoded);
				}
				ResetCapture();
				if (++m_iFaction >= factions.GetFactionsCount())
				{
					m_iFaction = -1;
					m_bCheckCycle = true;
					m_fNextCycle = now + 1000;
				}
				return;
			}
			if (!WithinLimits())
				recorder.Stop("overflow");
		}
	}

	//! Account only newly appended items. Reject certainly oversized payloads
	//! before native JSON serialization; the exact encoded size is checked too.
	protected bool WithinLimits()
	{
		if (m_Snapshot.m_aShapes.Count() > 384 || m_Snapshot.m_aMarkers.Count() > 512)
			return false;
		while (m_iCountedShapes < m_Snapshot.m_aShapes.Count())
			m_iMinimumBytes += m_Snapshot.m_aShapes[m_iCountedShapes++].m_aPoints.Count() * 2;
		while (m_iCountedMarkers < m_Snapshot.m_aMarkers.Count())
		{
			GC_TelemetryMapMarker marker = m_Snapshot.m_aMarkers[m_iCountedMarkers++];
			m_iMinimumBytes += marker.m_sLabel.Length() + marker.m_sIcon.Length() + marker.m_sQuad.Length();
		}
		return m_iMinimumBytes <= 65536;
	}

	protected void NextStage()
	{
		m_iStage++;
		m_iIndex = 0;
	}

	protected void ResetCapture()
	{
		m_Snapshot = null;
		m_Encoding = null;
		m_aNativeMarkers = null;
		m_aDrawingRows = null;
		m_iStage = 0;
		m_iIndex = 0;
		m_iCountedShapes = 0;
		m_iCountedMarkers = 0;
		m_iMinimumBytes = 0;
		m_Plans = null;
		m_Faction = null;
	}

	//------------------------------------------------------------------------------------------------
	protected void CaptureShape(GC_MapShapeSystem shapes, Faction faction, int sourceIndex)
	{
		shapes.ObserveRecordingInputs(sourceIndex);
		array<int> counts = {}, colors = {}, fills = {};
		array<bool> inverted = {};
		array<float> widths = {};
		array<vector> points = {};
		array<int> openLines = {}, worldWidthLines = {};
		shapes.GetFactionSnapshot(faction, counts, colors, fills, inverted, widths, points, sourceIndex, 1, openLines, worldWidthLines);
		int cursor;
		foreach (int index, int count : counts)
		{
			GC_TelemetryMapShape shape = new GC_TelemetryMapShape();
			shape.m_iLineColor = colors[index];
			shape.m_iFillColor = fills[index];
			shape.m_fWidth = widths[index];
			shape.m_bInverted = inverted[index];
			shape.m_bClosed = !openLines.Contains(index);
			shape.m_bWorldWidth = worldWidthLines.Contains(index);
			for (int i; i < count; i++)
			{
				shape.m_aPoints.Insert(points[cursor][0]);
				shape.m_aPoints.Insert(points[cursor++][2]);
			}
			m_Snapshot.m_aShapes.Insert(shape);
		}
	}

	protected void CaptureMarker(GC_BriefingMarker authored, Faction faction)
	{
		if (!authored.IsVisibleToFaction(faction, m_ePhase))
			return;
		GC_TelemetryMapMarker marker = new GC_TelemetryMapMarker();
		marker.m_vPosition = authored.GetWorldPosition();
		marker.m_sLabel = authored.GetDescription();
		marker.m_sIcon = authored.GetImage();
		marker.m_sQuad = authored.GetQuadName();
		marker.m_iColor = authored.GetColor();
		marker.m_fRotation = authored.GetRotation();
		marker.m_fSize = authored.GetSize();
		marker.m_fMinSize = authored.GetMinSize();
		marker.m_bWorldScale = authored.IsWorldScale();
		m_Snapshot.m_aMarkers.Insert(marker);
	}

	//------------------------------------------------------------------------------------------------
	protected void CaptureSharedMarker(GC_TelemetryMapSnapshot result, int factionIndex, SCR_MapMarkerBase sourceMarker)
	{
		SCR_MapMarkerManagerComponent manager = SCR_MapMarkerManagerComponent.GetInstance();
		if (!sourceMarker || !manager || !manager.GetMarkerConfig())
			return;
		if (sourceMarker.GetMarkerID() < 0)
			return;
		if (sourceMarker.GetType() != SCR_EMapMarkerType.PLACED_CUSTOM && sourceMarker.GetType() != SCR_EMapMarkerType.PLACED_MILITARY)
			return;
		if (sourceMarker.GetMarkerFactionFlags() != 0 && (factionIndex < 0 || !sourceMarker.IsFaction(factionIndex)))
			return;
		GC_TelemetryMapMarker marker = new GC_TelemetryMapMarker();
		int xy[2];
		sourceMarker.GetWorldPos(xy);
		marker.m_vPosition = Vector(xy[0], 0, xy[1]);
		marker.m_sLabel = sourceMarker.GetCustomText();
		marker.m_fRotation = sourceMarker.GetRotation();
		marker.m_iNativeType = sourceMarker.GetType();
		marker.m_iNativeConfig = sourceMarker.GetMarkerConfigID();
		marker.m_iNativeFlags = sourceMarker.GetFlags();
		SCR_MapMarkerEntryPlaced config = SCR_MapMarkerEntryPlaced.Cast(manager.GetMarkerConfig().GetMarkerEntryConfigByType(sourceMarker.GetType()));
		if (config)
		{
			ResourceName glow;
			config.GetIconEntry(sourceMarker.GetIconEntry(), marker.m_sIcon, glow, marker.m_sQuad);
			marker.m_iColor = config.GetColorEntry(sourceMarker.GetColorEntry()).PackToInt();
		}
		SCR_MapMarkerEntryMilitary military = SCR_MapMarkerEntryMilitary.Cast(manager.GetMarkerConfig().GetMarkerEntryConfigByType(sourceMarker.GetType()));
		if (military)
		{
			SCR_MarkerMilitaryFactionEntry identity = military.GetFactionEntry(marker.m_iNativeConfig % 100);
			SCR_MarkerMilitaryDimension dimension = military.GetDimensionEntry(marker.m_iNativeConfig / 100);
			if (identity)
			{
				marker.m_iMilitaryIdentity = identity.GetFactionIdentity();
				marker.m_iColor = identity.GetColor().PackToInt();
			}
			if (dimension)
				marker.m_iMilitaryDimension = dimension.GetDimension();
		}
		result.m_aMarkers.Insert(marker);
	}

	//------------------------------------------------------------------------------------------------
	protected void PrepareDrawings(GC_TelemetryRecorder recorder)
	{
		array<ref array<int>> rows;
		if (!m_Drawings.Read(rows))
			return;
		if (rows.IsEmpty())
		{
			m_Snapshot.m_bDrawingsAvailable = true;
			return;
		}
		SCR_MapEntity mapEntity = SCR_MapEntity.Cast(GetGame().GetMapManager());
		if (!mapEntity)
			return;
		m_vDrawingMapSize = mapEntity.Size();
		if (m_vDrawingMapSize[0] <= 0 || m_vDrawingMapSize[2] <= 0)
			return;
		if (rows.Count() > 4096)
		{
			recorder.Stop("overflow");
			return;
		}
		m_vDrawingMapOffset = mapEntity.Offset();
		// The native cache appends and removes immutable rows. Copy the references
		// once so a snapshot remains coherent across recorder frames.
		m_aDrawingRows = {};
		foreach (array<int> row : rows)
			m_aDrawingRows.Insert(row);
		m_Snapshot.m_bDrawingsAvailable = true;
	}

	//------------------------------------------------------------------------------------------------
	protected bool CaptureDrawing(GC_TelemetryRecorder recorder, GC_TelemetryMapSnapshot result, int factionIndex, int index)
	{
		if (!m_aDrawingRows || index >= m_aDrawingRows.Count())
			return false;
		array<int> row = m_aDrawingRows[index];
		if (row && row.Count() > 257)
		{
			recorder.Stop("overflow");
			return true;
		}
		if (!row || row.Count() < 4 || (row[row.Count() - 1] & 65535) == 0)
			return true;
		int properties = row[row.Count() - 2];
		int visibility = (properties >> 10) & 63;
		if (visibility != 63 && visibility != factionIndex)
			return true;
		int width = (properties >> 1) & 15;
		int opacity = (properties >> 5) & 3;
		int color = (properties >> 7) & 7;
		GC_TelemetryMapShape shape = new GC_TelemetryMapShape();
		int packed = Color.FromRGBA(191 * ((color >> 2) & 1), 191 * ((color >> 1) & 1), 191 * (color & 1), 64 * (opacity + 1) - 1).PackToInt();
		shape.m_fWidth = 0.5 * width * width;
		shape.m_bClosed = width == 0;
		shape.m_bWorldWidth = true;
		shape.m_bDrawing = true;
		if (shape.m_bClosed)
			shape.m_iFillColor = packed;
		else
			shape.m_iLineColor = packed;
		for (int i; i < row.Count() - 2; i++)
		{
			int pointData = row[i];
			int pointX = (pointData >> 16) & 65535;
			int pointZ = pointData & 65535;
			shape.m_aPoints.Insert(pointX / 65535.0 * m_vDrawingMapSize[0] - m_vDrawingMapOffset[0]);
			shape.m_aPoints.Insert(pointZ / 65535.0 * m_vDrawingMapSize[2] - m_vDrawingMapOffset[2]);
		}
		result.m_aShapes.Insert(shape);
		return true;
	}
}
