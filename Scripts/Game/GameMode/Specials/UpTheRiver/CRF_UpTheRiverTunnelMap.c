//------------------------------------------------------------------------------------
// CRF_UpTheRiverTunnelMap: the VC tunnel map item (UTR-8).
//
// Client side only. When the 2D map opens, a living player of the defending side (VC,
// OPFOR) who carries UTR_TunnelMap.et anywhere in the inventory sees the tunnel network on
// the map: a red diamond at each teleport point, a yellow triangle at its surface entrance
// or exit and a red line along each tunnel route. Nobody else sees anything, even with the
// item. The check runs again on every map open (the item may have been dropped or picked up).
//
// The faction is the local character's own faction (its FactionAffiliationComponent, read
// with CRF_CacheHuntGamemodeManager.GetEntityFactionKey, as Cache Hunt does). It is on every
// client with the character, it follows the Lobby slot (a prisoner on the CIV slot is CIV),
// and a dead or spectating player has no character, so nothing is drawn for them.
//
// The overlay draws on its own CanvasWidget made from the Lobby's full-size canvas layout
// (the COA_BorderBase pattern) and never calls SetDrawCommands on a canvas it does not own.
// Screen positions are worked out again every frame with SCR_MapEntity.WorldToScreen, from
// the manager's POSTFRAME event, so the drawing stays in place while the map is panned and
// zoomed. When the map closes, the canvas and the frame event are removed.
//
// Named entities (placed in UTR-9), with n = 1, 2, ... and k = 1, 2, ...:
//   utr_tun_<n>            teleport point n
//   utr_tun_<n>_exit       surface entrance or exit of point n
//   utr_tun_<n>_route_<k>  route points, in order, of the tunnel from point n to the next
//                          point (the next higher n that exists). The line runs point n,
//                          route 1, route 2, ..., next point. No route points: no line for
//                          that pair. The last point's route ends at its last route point.
// Each list (points, route points of one point) ends at the first run of 3 missing numbers.
// A single missing number inside a list is skipped. Missing names are logged once as one
// warning; whatever exists is drawn.
//------------------------------------------------------------------------------------

//! Where the tunnel map looks up named entities. The world lookup is used in game, a fixed
//! table in the self-check.
class CRF_UpTheRiverTunnelNameSource
{
	//------------------------------------------------------------------------------------------------
	//! \param[in] entityName Name of the entity
	//! \param[out] position Its world position when found
	//! \return True when found
	bool FindPosition(string entityName, out vector position)
	{
		return false;
	}
}

//------------------------------------------------------------------------------------
//! Looks names up in the loaded world. A name found once keeps its last position, so a
//! replicated point that is streamed out later still draws.
class CRF_UpTheRiverTunnelWorldNames : CRF_UpTheRiverTunnelNameSource
{
	protected ref map<string, vector> m_mLastSeen = new map<string, vector>();

	//------------------------------------------------------------------------------------------------
	override bool FindPosition(string entityName, out vector position)
	{
		IEntity entity;
		BaseWorld world = GetGame().GetWorld();
		if (world)
			entity = world.FindEntityByName(entityName);

		if (entity)
		{
			position = entity.GetOrigin();
			m_mLastSeen.Set(entityName, position);
			return true;
		}

		return m_mLastSeen.Find(entityName, position);
	}
}

//------------------------------------------------------------------------------------
//! The tunnel network read from the named entities
class CRF_UpTheRiverTunnelNetwork
{
	ref array<int> m_aPointNumbers = {};			//!< n of each teleport point found, ascending
	ref array<vector> m_aPointPositions = {};
	ref array<bool> m_aHasExit = {};
	ref array<vector> m_aExitPositions = {};
	ref array<int> m_aRouteFrom = {};				//!< Point n each route starts at
	ref array<int> m_aRouteTo = {};				//!< Next point n the route ends at; -1 when it ends open
	ref array<ref array<vector>> m_aRouteLines = {};	//!< World polyline of each route
	ref array<string> m_aMissingNames = {};
}

//------------------------------------------------------------------------------------
//! Draws the tunnel network on the 2D map for a VC player carrying the tunnel map item.
//! Created by CRF_UpTheRiverGamemodeManager on machines that render (never on a dedicated server).
class CRF_UpTheRiverTunnelMap
{
	//! The tunnel map item (Prefabs/SyykoNT/UpTheRiver/UTR_TunnelMap.et)
	static const ResourceName ITEM_PREFAB				= "{A4109BDDE279A70B}Prefabs/SyykoNT/UpTheRiver/UTR_TunnelMap.et";

	//! Lobby's full-size CanvasWidget layout, the one COA_BorderBase creates its own canvas from
	protected static const ResourceName CANVAS_LAYOUT	= "{B8793707B56B2F9F}UI/Map/PolyMapMarkerBase.layout";

	protected static const string LOG					= "[CRF_UpTheRiver]";
	protected static const int MAX_POINTS				= 32;
	protected static const int MAX_ROUTE_POINTS			= 64;
	protected static const int GAP_LIMIT				= 3;	//!< Missing numbers in a row that end a list
	protected static const float ROUTE_WIDTH			= 4;
	protected static const float OUTLINE_WIDTH			= 2;
	protected static const float POINT_HALF_SIZE		= 9;
	protected static const float EXIT_HALF_SIZE			= 8;

	protected CRF_UpTheRiverGamemodeManager m_Manager;
	protected ref CRF_UpTheRiverTunnelWorldNames m_Names = new CRF_UpTheRiverTunnelWorldNames();
	protected ref CRF_UpTheRiverTunnelNetwork m_Network;
	protected bool m_bWarned;

	//! Own canvas and its commands; all of it exists only while the map is open and drawn
	protected CanvasWidget m_wCanvas;
	protected ref array<ref CanvasWidgetCommand> m_aCommands = {};
	protected ref array<ref LineDrawCommand> m_aRouteCommands = {};
	protected ref array<ref PolygonDrawCommand> m_aIconFills = {};
	protected ref array<ref LineDrawCommand> m_aIconOutlines = {};
	protected ref array<vector> m_aIconPositions = {};
	protected ref array<bool> m_aIconIsExit = {};

	//===================================================================================
	// PURE RULES (static, checked by CRF_UpTheRiverSelfCheck)
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! \return True when the local player gets the tunnel overlay
	static bool ShouldDraw(FactionKey playerFaction, FactionKey vcFaction, bool alive, bool hasItem)
	{
		if (!alive || !hasItem || vcFaction.IsEmpty())
			return false;

		return playerFaction == vcFaction;
	}

	//------------------------------------------------------------------------------------------------
	static string PointName(int n)
	{
		return string.Format("utr_tun_%1", n);
	}

	//------------------------------------------------------------------------------------------------
	static string ExitName(int n)
	{
		return string.Format("utr_tun_%1_exit", n);
	}

	//------------------------------------------------------------------------------------------------
	static string RouteName(int n, int k)
	{
		return string.Format("utr_tun_%1_route_%2", n, k);
	}

	//------------------------------------------------------------------------------------------------
	//! Reads the points, exits and routes from the named entities into network
	static void BuildNetwork(notnull CRF_UpTheRiverTunnelNameSource names, notnull CRF_UpTheRiverTunnelNetwork network)
	{
		array<int> pending = {};	// missing numbers, reported only if a later number is found
		int misses = 0;

		for (int n = 1; n <= MAX_POINTS && misses < GAP_LIMIT; n++)
		{
			vector position = vector.Zero;
			if (!names.FindPosition(PointName(n), position))
			{
				misses++;
				pending.Insert(n);
				continue;
			}

			foreach (int gap : pending)
			{
				network.m_aMissingNames.Insert(PointName(gap));
			}

			pending.Clear();
			misses = 0;

			network.m_aPointNumbers.Insert(n);
			network.m_aPointPositions.Insert(position);

			vector exitPosition = vector.Zero;
			bool hasExit = names.FindPosition(ExitName(n), exitPosition);
			network.m_aHasExit.Insert(hasExit);
			network.m_aExitPositions.Insert(exitPosition);
			if (!hasExit)
				network.m_aMissingNames.Insert(ExitName(n));
		}

		int pointCount = network.m_aPointNumbers.Count();
		for (int i = 0; i < pointCount; i++)
		{
			int fromNumber = network.m_aPointNumbers[i];
			array<vector> routePoints = new array<vector>();
			CollectRoutePoints(names, fromNumber, routePoints, network.m_aMissingNames);
			if (routePoints.IsEmpty())
				continue;

			array<vector> line = new array<vector>();
			line.Insert(network.m_aPointPositions[i]);
			line.InsertAll(routePoints);

			int toNumber = -1;
			if (i + 1 < pointCount)
			{
				toNumber = network.m_aPointNumbers[i + 1];
				line.Insert(network.m_aPointPositions[i + 1]);
			}

			network.m_aRouteFrom.Insert(fromNumber);
			network.m_aRouteTo.Insert(toNumber);
			network.m_aRouteLines.Insert(line);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected static void CollectRoutePoints(notnull CRF_UpTheRiverTunnelNameSource names, int n, notnull array<vector> routePoints, notnull array<string> missingNames)
	{
		array<int> pending = {};
		int misses = 0;

		for (int k = 1; k <= MAX_ROUTE_POINTS && misses < GAP_LIMIT; k++)
		{
			vector position = vector.Zero;
			if (!names.FindPosition(RouteName(n, k), position))
			{
				misses++;
				pending.Insert(k);
				continue;
			}

			foreach (int gap : pending)
			{
				missingNames.Insert(RouteName(n, gap));
			}

			pending.Clear();
			misses = 0;
			routePoints.Insert(position);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! \return The setup warning to log once, or empty when every expected name exists
	static string GetSetupWarning(notnull CRF_UpTheRiverTunnelNetwork network)
	{
		if (network.m_aPointNumbers.IsEmpty())
			return "Tunnel map: no tunnel points found (expected utr_tun_1, utr_tun_2, ...), nothing is drawn.";

		if (network.m_aMissingNames.IsEmpty())
			return string.Empty;

		string text = "Tunnel map: these named entities are missing, the map is drawn without them:";
		foreach (string missingName : network.m_aMissingNames)
		{
			text += " " + missingName;
		}

		return text;
	}

	//------------------------------------------------------------------------------------------------
	//! Diamond around a screen point (teleport point icon), 4 corners
	static void GetDiamond(float x, float y, float halfSize, notnull array<float> vertices)
	{
		vertices.Clear();
		vertices.Insert(x);
		vertices.Insert(y - halfSize);
		vertices.Insert(x + halfSize);
		vertices.Insert(y);
		vertices.Insert(x);
		vertices.Insert(y + halfSize);
		vertices.Insert(x - halfSize);
		vertices.Insert(y);
	}

	//------------------------------------------------------------------------------------------------
	//! Upward triangle around a screen point (entrance or exit icon), 3 corners
	static void GetTriangle(float x, float y, float halfSize, notnull array<float> vertices)
	{
		vertices.Clear();
		vertices.Insert(x);
		vertices.Insert(y - halfSize);
		vertices.Insert(x + halfSize);
		vertices.Insert(y + halfSize);
		vertices.Insert(x - halfSize);
		vertices.Insert(y + halfSize);
	}

	//===================================================================================
	// LIFECYCLE
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	void CRF_UpTheRiverTunnelMap(CRF_UpTheRiverGamemodeManager manager)
	{
		m_Manager = manager;
		SCR_MapEntity.GetOnMapOpen().Insert(OnMapOpen);
		SCR_MapEntity.GetOnMapClose().Insert(OnMapClose);
	}

	//------------------------------------------------------------------------------------------------
	//! Unhooks the map events and removes the overlay (the manager is being deleted)
	void Stop()
	{
		SCR_MapEntity.GetOnMapOpen().Remove(OnMapOpen);
		SCR_MapEntity.GetOnMapClose().Remove(OnMapClose);
		RemoveOverlay();
		m_Manager = null;
	}

	//===================================================================================
	// MAP EVENTS
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	protected void OnMapOpen(MapConfiguration config)
	{
		// A close that never arrived must not leave an old canvas behind
		RemoveOverlay();

		if (!m_Manager)
			return;

		IEntity player = SCR_PlayerController.GetLocalControlledEntity();
		bool alive = IsAlive(player);
		bool hasItem = alive && CarriesItem(player);
		FactionKey faction = CRF_CacheHuntGamemodeManager.GetEntityFactionKey(player);
		if (!ShouldDraw(faction, m_Manager.m_DefendingSide, alive, hasItem))
			return;

		SCR_MapEntity mapEntity = SCR_MapEntity.GetMapInstance();
		if (!mapEntity)
			return;

		Widget mapRoot = mapEntity.GetMapMenuRoot();
		if (!mapRoot)
			return;

		Widget mapFrame = mapRoot.FindAnyWidget(SCR_MapConstants.MAP_FRAME_NAME);
		if (!mapFrame)
			mapFrame = mapRoot;

		m_Network = new CRF_UpTheRiverTunnelNetwork();
		BuildNetwork(m_Names, m_Network);
		LogSetupWarningOnce();

		if (m_Network.m_aPointNumbers.IsEmpty())
		{
			m_Network = null;
			return;
		}

		m_wCanvas = CanvasWidget.Cast(GetGame().GetWorkspace().CreateWidgets(CANVAS_LAYOUT, mapFrame));
		if (!m_wCanvas)
		{
			Print(string.Format("%1 Tunnel map: could not create the overlay canvas.", LOG), LogLevel.WARNING);
			m_Network = null;
			return;
		}

		BuildCommands();
		m_wCanvas.SetDrawCommands(m_aCommands);
		Update();
		m_Manager.SetTunnelMapFrameUpdates(true);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnMapClose(MapConfiguration config)
	{
		RemoveOverlay();
	}

	//------------------------------------------------------------------------------------------------
	//! Removes the canvas, its commands and the frame event; safe to call at any time
	protected void RemoveOverlay()
	{
		if (m_Manager)
			m_Manager.SetTunnelMapFrameUpdates(false);

		if (m_wCanvas)
			m_wCanvas.RemoveFromHierarchy();

		m_wCanvas = null;
		m_aCommands.Clear();
		m_aRouteCommands.Clear();
		m_aIconFills.Clear();
		m_aIconOutlines.Clear();
		m_aIconPositions.Clear();
		m_aIconIsExit.Clear();
		m_Network = null;
	}

	//===================================================================================
	// DRAWING
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! Called every frame by the manager while the overlay is shown
	void Update()
	{
		if (!m_wCanvas || !m_Network)
			return;

		SCR_MapEntity mapEntity = SCR_MapEntity.GetMapInstance();
		if (!mapEntity || !mapEntity.IsOpen())
			return;

		int screenX, screenY;
		foreach (int i, LineDrawCommand route : m_aRouteCommands)
		{
			array<float> vertices = route.m_Vertices;
			vertices.Clear();
			foreach (vector worldPosition : m_Network.m_aRouteLines[i])
			{
				mapEntity.WorldToScreen(worldPosition[0], worldPosition[2], screenX, screenY, true);
				vertices.Insert(screenX);
				vertices.Insert(screenY);
			}
		}

		foreach (int j, vector iconPosition : m_aIconPositions)
		{
			mapEntity.WorldToScreen(iconPosition[0], iconPosition[2], screenX, screenY, true);
			if (m_aIconIsExit[j])
			{
				GetTriangle(screenX, screenY, EXIT_HALF_SIZE, m_aIconFills[j].m_Vertices);
				GetTriangle(screenX, screenY, EXIT_HALF_SIZE, m_aIconOutlines[j].m_Vertices);
			}
			else
			{
				GetDiamond(screenX, screenY, POINT_HALF_SIZE, m_aIconFills[j].m_Vertices);
				GetDiamond(screenX, screenY, POINT_HALF_SIZE, m_aIconOutlines[j].m_Vertices);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	//! One line per route under the icons; one filled shape plus a dark outline per icon
	protected void BuildCommands()
	{
		int routeCount = m_Network.m_aRouteLines.Count();
		for (int r = 0; r < routeCount; r++)
		{
			LineDrawCommand route = new LineDrawCommand();
			route.m_Vertices = new array<float>();
			route.m_iColor = ARGB(230, 190, 30, 30);
			route.m_fWidth = ROUTE_WIDTH;
			route.m_bShouldEnclose = false;
			m_aRouteCommands.Insert(route);
			m_aCommands.Insert(route);
		}

		foreach (int i, vector pointPosition : m_Network.m_aPointPositions)
		{
			AddIcon(pointPosition, false);
			if (m_Network.m_aHasExit[i])
				AddIcon(m_Network.m_aExitPositions[i], true);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void AddIcon(vector worldPosition, bool isExit)
	{
		PolygonDrawCommand fill = new PolygonDrawCommand();
		fill.m_Vertices = new array<float>();
		if (isExit)
			fill.m_iColor = ARGB(255, 240, 200, 40);
		else
			fill.m_iColor = ARGB(255, 200, 30, 30);

		LineDrawCommand outline = new LineDrawCommand();
		outline.m_Vertices = new array<float>();
		outline.m_iColor = ARGB(255, 20, 20, 20);
		outline.m_fWidth = OUTLINE_WIDTH;
		outline.m_bShouldEnclose = true;

		m_aIconFills.Insert(fill);
		m_aIconOutlines.Insert(outline);
		m_aIconPositions.Insert(worldPosition);
		m_aIconIsExit.Insert(isExit);
		m_aCommands.Insert(fill);
		m_aCommands.Insert(outline);
	}

	//===================================================================================
	// CHECKS ON THE LOCAL PLAYER
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	protected bool IsAlive(IEntity player)
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(player);
		if (!character)
			return false;

		CharacterControllerComponent controller = character.GetCharacterController();
		return controller && !controller.IsDead();
	}

	//------------------------------------------------------------------------------------------------
	//! \return True when the tunnel map item is anywhere in the player's inventory
	protected bool CarriesItem(IEntity player)
	{
		InventoryStorageManagerComponent inventory = InventoryStorageManagerComponent.Cast(player.FindComponent(InventoryStorageManagerComponent));
		if (!inventory)
			return false;

		array<IEntity> items = {};
		inventory.GetItems(items, EStoragePurpose.PURPOSE_ANY);
		foreach (IEntity item : items)
		{
			if (!item)
				continue;

			EntityPrefabData prefabData = item.GetPrefabData();
			if (prefabData && prefabData.GetPrefabName() == ITEM_PREFAB)
				return true;
		}

		return false;
	}

	//------------------------------------------------------------------------------------------------
	protected void LogSetupWarningOnce()
	{
		if (m_bWarned)
			return;

		string warning = GetSetupWarning(m_Network);
		if (warning.IsEmpty())
			return;

		m_bWarned = true;
		Print(string.Format("%1 %2", LOG, warning), LogLevel.WARNING);
	}
}
