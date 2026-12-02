//------------------------------------------------------------------------------------------------
//! A stretch of front between the two sides, in grid corners, and the line that draws it
class CRF_CampaignFrontEdge
{
	int m_iX0;
	int m_iZ0;
	int m_iX1;
	int m_iZ1;
	ref LineDrawCommand m_Line;
}

//------------------------------------------------------------------------------------------------
//! Everything one side holds as one mesh: two triangles per row of squares. m_aGrid holds the mesh's
//! corners in grid units, in the same order as the command's screen vertices.
class CRF_CampaignSideFill
{
	ref array<float> m_aGrid = {};
	ref TriMeshDrawCommand m_Mesh;
}

//------------------------------------------------------------------------------------------------
//! An enemy reported behind our lines (CRF_CampaignBehindLines), roughly here
class CRF_CampaignMapPing
{
	vector m_vPosition;
	int m_iSide;
	float m_fStart;		// world time [ms]
	float m_fEnd;
}

//------------------------------------------------------------------------------------------------
//! Draws the campaign territory (CRF_CampaignFrontline) on every map: each side's squares tinted in its
//! colour and a heavy line where the two sides meet (the front). Ported from Coalition Conflict's
//! COA_AAS_FrontlineMap. A canvas in the map's drawing container - under the icons, like map drawings.
//!
//! Nothing here runs every frame. The shapes are built once when the territory changes; when the map
//! pans or zooms (the map's own events) their screen positions are overwritten in place; pings are
//! refreshed on a slow timer that only runs while one is showing.
class CRF_CampaignFrontlineMap
{
	// The Lobby's bare map canvas (COA_BorderBase uses the same one for game borders)
	protected static const ResourceName CANVAS_LAYOUT = "{B8793707B56B2F9F}UI/Map/PolyMapMarkerBase.layout";
	protected static const float FILL_ALPHA = 0.28;
	protected static const float FRONT_WIDTH = 4;
	protected static const int FRONT_COLOR = 0xE0101010;
	protected static const float PING_RADIUS = 120;		// [m] - the ping is only rough
	protected static const float PING_FILL_ALPHA = 0.35;
	protected static const float PING_RING_WIDTH = 2;
	protected static const int PING_SEGMENTS = 24;
	protected static const int PING_REFRESH_MS = 250;

	protected FactionKey m_sBluforKey;
	protected FactionKey m_sOpforKey;

	protected ref CRF_CampaignTerritory m_Territory = new CRF_CampaignTerritory();
	protected bool m_bHasTerritory;
	protected ref array<ref CRF_CampaignSideFill> m_aFills = {};
	protected ref array<ref CRF_CampaignFrontEdge> m_aEdges = {};
	protected ref array<ref CRF_CampaignMapPing> m_aPings = {};

	protected CanvasWidget m_wCanvas;
	protected ref array<ref CanvasWidgetCommand> m_aTerritoryCommands = {};	// fills, then front lines
	protected ref array<ref CanvasWidgetCommand> m_aCommands = {};			// what the canvas shows: territory + pings
	protected bool m_bPingTimer;

	//------------------------------------------------------------------------------------------------
	void CRF_CampaignFrontlineMap(FactionKey bluforKey, FactionKey opforKey)
	{
		m_sBluforKey = bluforKey;
		m_sOpforKey = opforKey;
		SCR_MapEntity.GetOnMapOpen().Insert(OnMapOpen);
		SCR_MapEntity.GetOnMapClose().Insert(OnMapClose);
	}

	//------------------------------------------------------------------------------------------------
	void ~CRF_CampaignFrontlineMap()
	{
		SCR_MapEntity.GetOnMapOpen().Remove(OnMapOpen);
		SCR_MapEntity.GetOnMapClose().Remove(OnMapClose);
		SCR_MapEntity.GetOnMapPan().Remove(OnMapPan);
		SCR_MapEntity.GetOnMapZoom().Remove(OnMapZoom);
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(RefreshPings);

		RemoveCanvas();
	}

	//------------------------------------------------------------------------------------------------
	//! New territory from the server (CRF_CampaignComponent.m_sTerritory)
	void SetTerritory(string data)
	{
		m_bHasTerritory = !data.IsEmpty() && m_Territory.Decode(data);
		BuildShapes();
		Redraw();
	}

	//------------------------------------------------------------------------------------------------
	//! An enemy of the side is behind our lines, roughly here - shown for duration seconds, fading out
	void AddPing(vector position, int side, float duration)
	{
		CRF_CampaignMapPing ping = new CRF_CampaignMapPing();
		ping.m_vPosition = position;
		ping.m_iSide = side;
		ping.m_fStart = GetGame().GetWorld().GetWorldTime();
		ping.m_fEnd = ping.m_fStart + duration * 1000;
		m_aPings.Insert(ping);

		if (m_wCanvas)
		{
			StartPingTimer();
			Redraw();
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void OnMapOpen(MapConfiguration config)
	{
		RemoveCanvas();
		SCR_MapEntity mapEntity = SCR_MapEntity.GetMapInstance();
		if (!mapEntity || !mapEntity.GetMapMenuRoot())
			return;

		Widget parent = mapEntity.GetMapMenuRoot().FindAnyWidget(SCR_MapConstants.DRAWING_CONTAINER_WIDGET_NAME);
		if (!parent)
			parent = mapEntity.GetMapMenuRoot().FindAnyWidget(SCR_MapConstants.MAP_FRAME_NAME);
		if (!parent)
			return;

		m_wCanvas = CanvasWidget.Cast(GetGame().GetWorkspace().CreateWidgets(CANVAS_LAYOUT, parent));
		if (!m_wCanvas)
			return;

		// Fill the container, under anything drawn on the map, and never in the cursor's way
		FrameSlot.SetAnchorMin(m_wCanvas, 0, 0);
		FrameSlot.SetAnchorMax(m_wCanvas, 1, 1);
		FrameSlot.SetOffsets(m_wCanvas, 0, 0, 0, 0);
		m_wCanvas.SetZOrder(-100);
		m_wCanvas.SetFlags(WidgetFlags.IGNORE_CURSOR);

		// Only while the map is open - taken out first so a second open can't double them
		SCR_MapEntity.GetOnMapPan().Remove(OnMapPan);
		SCR_MapEntity.GetOnMapZoom().Remove(OnMapZoom);
		SCR_MapEntity.GetOnMapPan().Insert(OnMapPan);
		SCR_MapEntity.GetOnMapZoom().Insert(OnMapZoom);

		if (!m_aPings.IsEmpty())
			StartPingTimer();

		// The map lays itself out over its first frames: draw now, and once more when it has settled
		Redraw();
		GetGame().GetCallqueue().CallLater(Redraw, 250, false);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnMapClose(MapConfiguration config)
	{
		SCR_MapEntity.GetOnMapPan().Remove(OnMapPan);
		SCR_MapEntity.GetOnMapZoom().Remove(OnMapZoom);
		GetGame().GetCallqueue().Remove(Redraw);
		StopPingTimer();
		RemoveCanvas();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnMapPan(float x, float y, bool adjustedPan)
	{
		Redraw();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnMapZoom(float pixelPerUnit)
	{
		Redraw();
	}

	//------------------------------------------------------------------------------------------------
	protected void RemoveCanvas()
	{
		if (m_wCanvas)
			m_wCanvas.RemoveFromHierarchy();

		m_wCanvas = null;
	}

	// ── Shapes (rebuilt only when the territory changes) ───────────────────────────────────────────
	//------------------------------------------------------------------------------------------------
	protected void BuildShapes()
	{
		m_aFills.Clear();
		m_aEdges.Clear();
		m_aTerritoryCommands.Clear();
		if (!m_bHasTerritory)
			return;

		int width = m_Territory.m_iWidth;
		int height = m_Territory.m_iHeight;

		// One mesh per side: every row of squares it holds is one rectangle
		for (int side = CRF_ECampaignOwner.BLUFOR; side <= CRF_ECampaignOwner.OPFOR; side++)
		{
			CRF_CampaignSideFill fill = new CRF_CampaignSideFill();
			array<int> indices = {};
			for (int z = 0; z < height; z++)
			{
				int x = 0;
				while (x < width)
				{
					if (m_Territory.OwnerAt(x, z) != side)
					{
						x++;
						continue;
					}

					int end = x;
					while (end + 1 < width && m_Territory.OwnerAt(end + 1, z) == side)
					{
						end++;
					}

					int first = fill.m_aGrid.Count() / 2;
					fill.m_aGrid.Insert(x);
					fill.m_aGrid.Insert(z);
					fill.m_aGrid.Insert(end + 1);
					fill.m_aGrid.Insert(z);
					fill.m_aGrid.Insert(end + 1);
					fill.m_aGrid.Insert(z + 1);
					fill.m_aGrid.Insert(x);
					fill.m_aGrid.Insert(z + 1);

					indices.Insert(first);
					indices.Insert(first + 1);
					indices.Insert(first + 2);
					indices.Insert(first);
					indices.Insert(first + 2);
					indices.Insert(first + 3);

					x = end + 1;
				}
			}

			if (indices.IsEmpty())
				continue;

			fill.m_Mesh = new TriMeshDrawCommand();
			fill.m_Mesh.m_iColor = FillColor(side);
			fill.m_Mesh.m_Indices = indices;
			array<float> screen = {};
			screen.Resize(fill.m_aGrid.Count());
			fill.m_Mesh.m_Vertices = screen;
			m_aFills.Insert(fill);
			m_aTerritoryCommands.Insert(fill.m_Mesh);
		}

		// The front: horizontal stretches between row z - 1 and row z, along the corner line z
		for (int lineZ = 1; lineZ < height; lineZ++)
		{
			int startX = -1;
			for (int edgeX = 0; edgeX <= width; edgeX++)
			{
				bool front = edgeX < width && IsFront(m_Territory.OwnerAt(edgeX, lineZ - 1), m_Territory.OwnerAt(edgeX, lineZ));
				if (front && startX < 0)
					startX = edgeX;

				if (!front && startX >= 0)
				{
					AddEdge(startX, lineZ, edgeX, lineZ);
					startX = -1;
				}
			}
		}

		// Vertical stretches between column x - 1 and column x, along the corner line x
		for (int lineX = 1; lineX < width; lineX++)
		{
			int startZ = -1;
			for (int edgeZ = 0; edgeZ <= height; edgeZ++)
			{
				bool frontZ = edgeZ < height && IsFront(m_Territory.OwnerAt(lineX - 1, edgeZ), m_Territory.OwnerAt(lineX, edgeZ));
				if (frontZ && startZ < 0)
					startZ = edgeZ;

				if (!frontZ && startZ >= 0)
				{
					AddEdge(lineX, startZ, lineX, edgeZ);
					startZ = -1;
				}
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Two different sides meet here (the coast and the edge of the grid are not drawn)
	protected bool IsFront(int a, int b)
	{
		return a != b && a != CRF_ECampaignOwner.NONE && b != CRF_ECampaignOwner.NONE;
	}

	//------------------------------------------------------------------------------------------------
	protected void AddEdge(int x0, int z0, int x1, int z1)
	{
		CRF_CampaignFrontEdge edge = new CRF_CampaignFrontEdge();
		edge.m_iX0 = x0;
		edge.m_iZ0 = z0;
		edge.m_iX1 = x1;
		edge.m_iZ1 = z1;
		edge.m_Line = new LineDrawCommand();
		edge.m_Line.m_iColor = FRONT_COLOR;
		edge.m_Line.m_fWidth = FRONT_WIDTH;
		array<float> ends = {};
		ends.Resize(4);
		edge.m_Line.m_Vertices = ends;
		m_aEdges.Insert(edge);
		m_aTerritoryCommands.Insert(edge.m_Line);
	}

	// ── Drawing (when the view, the territory or a ping changes) ───────────────────────────────────
	//------------------------------------------------------------------------------------------------
	//! Puts every shape where the map now shows its ground. The shapes themselves are reused.
	protected void Redraw()
	{
		SCR_MapEntity mapEntity = SCR_MapEntity.GetMapInstance();
		if (!m_wCanvas || !mapEntity || !mapEntity.IsOpen())
			return;

		m_aCommands.Clear();
		if (!m_bHasTerritory)
		{
			m_wCanvas.SetDrawCommands(m_aCommands);
			return;
		}

		// The map isn't rotated: a grid corner's screen position is origin + corner * scale
		float canvasX, canvasY;
		m_wCanvas.GetScreenPos(canvasX, canvasY);
		int originX, originY, farX, farY;
		float span = 1000;
		mapEntity.WorldToScreen(m_Territory.m_fOriginX, m_Territory.m_fOriginZ, originX, originY, true);
		mapEntity.WorldToScreen(m_Territory.m_fOriginX + span, m_Territory.m_fOriginZ + span, farX, farY, true);

		float baseX = originX - canvasX;
		float baseY = originY - canvasY;
		float scaleX = (farX - originX) / span * m_Territory.m_fCell;
		float scaleY = (farY - originY) / span * m_Territory.m_fCell;

		foreach (CRF_CampaignSideFill fill : m_aFills)
		{
			array<float> grid = fill.m_aGrid;
			array<float> screen = fill.m_Mesh.m_Vertices;
			for (int i = 0, count = grid.Count(); i < count; i += 2)
			{
				screen[i] = baseX + grid[i] * scaleX;
				screen[i + 1] = baseY + grid[i + 1] * scaleY;
			}
		}

		foreach (CRF_CampaignFrontEdge edge : m_aEdges)
		{
			array<float> line = edge.m_Line.m_Vertices;
			line[0] = baseX + edge.m_iX0 * scaleX;
			line[1] = baseY + edge.m_iZ0 * scaleY;
			line[2] = baseX + edge.m_iX1 * scaleX;
			line[3] = baseY + edge.m_iZ1 * scaleY;
		}

		foreach (CanvasWidgetCommand command : m_aTerritoryCommands)
		{
			m_aCommands.Insert(command);
		}

		AddPingCommands(baseX, baseY, scaleX, scaleY);
		m_wCanvas.SetDrawCommands(m_aCommands);
	}

	//------------------------------------------------------------------------------------------------
	protected void StartPingTimer()
	{
		if (m_bPingTimer)
			return;

		m_bPingTimer = true;
		GetGame().GetCallqueue().CallLater(RefreshPings, PING_REFRESH_MS, true);
	}

	//------------------------------------------------------------------------------------------------
	protected void StopPingTimer()
	{
		if (!m_bPingTimer)
			return;

		m_bPingTimer = false;
		GetGame().GetCallqueue().Remove(RefreshPings);
	}

	//------------------------------------------------------------------------------------------------
	//! While a ping shows on an open map: fade it, and stop when the last one is gone
	protected void RefreshPings()
	{
		Redraw();
		if (m_aPings.IsEmpty())
			StopPingTimer();
	}

	//------------------------------------------------------------------------------------------------
	//! Every live ping: a disc in the side's colour with a ring round it, fading out over its life
	protected void AddPingCommands(float baseX, float baseY, float scaleX, float scaleY)
	{
		float now = GetGame().GetWorld().GetWorldTime();
		for (int i = m_aPings.Count() - 1; i >= 0; i--)
		{
			if (now >= m_aPings[i].m_fEnd)
				m_aPings.Remove(i);
		}

		// Metres to screen units (grid scale is per cell)
		float perMetreX = scaleX / m_Territory.m_fCell;
		float perMetreY = scaleY / m_Territory.m_fCell;
		foreach (CRF_CampaignMapPing ping : m_aPings)
		{
			float centreX = baseX + (ping.m_vPosition[0] - m_Territory.m_fOriginX) * perMetreX;
			float centreY = baseY + (ping.m_vPosition[2] - m_Territory.m_fOriginZ) * perMetreY;
			float life = 1 - (now - ping.m_fStart) / (ping.m_fEnd - ping.m_fStart);

			Color color = Color.FromInt(FillColor(ping.m_iSide));
			color.SetA(PING_FILL_ALPHA * life);
			PolygonDrawCommand disc = new PolygonDrawCommand();
			disc.m_iColor = color.PackToInt();
			disc.m_Vertices = Circle(centreX, centreY, PING_RADIUS * perMetreX, PING_RADIUS * perMetreY);
			m_aCommands.Insert(disc);

			color.SetA(life);
			LineDrawCommand ring = new LineDrawCommand();
			ring.m_iColor = color.PackToInt();
			ring.m_fWidth = PING_RING_WIDTH;
			ring.m_bShouldEnclose = true;
			ring.m_Vertices = Circle(centreX, centreY, PING_RADIUS * perMetreX, PING_RADIUS * perMetreY);
			m_aCommands.Insert(ring);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected array<float> Circle(float centreX, float centreY, float radiusX, float radiusY)
	{
		array<float> vertices = {};
		for (int i = 0; i < PING_SEGMENTS; i++)
		{
			float angle = Math.PI2 * i / PING_SEGMENTS;
			vertices.Insert(centreX + Math.Cos(angle) * radiusX);
			vertices.Insert(centreY + Math.Sin(angle) * radiusY);
		}

		return vertices;
	}

	//------------------------------------------------------------------------------------------------
	//! The side's faction colour, see-through
	protected int FillColor(int side)
	{
		FactionKey key = m_sBluforKey;
		if (side == CRF_ECampaignOwner.OPFOR)
			key = m_sOpforKey;

		Color color = Color.FromInt(Color.WHITE);
		FactionManager factionManager = GetGame().GetFactionManager();
		if (factionManager)
		{
			Faction faction = factionManager.GetFactionByKey(key);
			if (faction)
				color = Color.FromInt(faction.GetFactionColor().PackToInt());
		}

		color.SetA(FILL_ALPHA);
		return color.PackToInt();
	}
}
