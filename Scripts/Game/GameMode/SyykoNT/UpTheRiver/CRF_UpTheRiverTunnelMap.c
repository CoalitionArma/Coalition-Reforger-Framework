//------------------------------------------------------------------------------------
// CRF_UpTheRiverTunnelMap: the VC tunnel map item.
// Keep the parent folder size: the volume override made pocket inserts fail.
// Search managed storages and their nested pockets. After spawn gear settles, the server
// logs the give call for living defenders and checks successful calls again 1.5 s later.
// Clients log inventory once per new character. On a test server, -utrTunnelItemProbe
// compares map, folder and canteen insert callbacks, late inventory counts and nearby drops.
//
// Client overlay. When the 2D map opens, a living player of the defending side (VC,
// OPFOR) who carries UTR_TunnelMap.et anywhere in the inventory sees the tunnel network on
// the map. Each tunnel site is drawn on its own: a red diamond at the site's teleport
// object, a yellow triangle at each of its surface entrances or exits and a red line from the
// object toward each exit. No line ever joins one site to another. Nobody else sees anything,
// even with the item. The check runs again on every map open (the item may have been dropped
// or picked up).
//
// Either the local player's Lobby faction or the character's faction must match. The item
// is identified by its marker component, prefab name or prefab chain. Every open logs
// what was drawn or why nothing was drawn.
//
// Optional departures utr_tun_<n>_b..d add diamonds to the same site, never routes.
// Each named site shows one label beside its first diamond, even if only an extra exists.
//
// The overlay draws on its own CanvasWidget made from the Lobby's full-size canvas layout
// (the COA_BorderBase pattern) and never calls SetDrawCommands on a canvas it does not own.
// Screen positions are worked out again every frame with SCR_MapEntity.WorldToScreen, from
// the manager's POSTFRAME event, so the drawing stays in place while the map is panned and
// zoomed. When the map closes, the canvas and the frame event are removed.
//
// Named entities placed in the world, with site n = 1 to MAX_SITES, exit j = 1 to 6, route point k = 1, 2, ...:
//   utr_tun_<n>                 teleport object of site n (red diamond, start of its routes)
//   utr_tun_<n>_land_1          first landing spot of site n; used as the diamond and the
//                               start of the routes only when the site has no object
//   utr_tun_<n>_exit_<j>        surface entrance or exit j of site n (yellow triangle)
//   utr_tun_<n>_route_<j>_<k>   route points from the object toward exit j, in order. The line
//                               for exit j runs: start, route 1, route 2, ..., exit j. The
//                               list ends at the first missing k. No route points: a straight
//                               line from the start to the exit.
// A route that continues from another exit (S1: radio room to exit 1, then on to exit 2) lists
// the earlier route's points and a point on that exit first, then its own points.
// A site exists when it has an object, a landing spot 1 or any exit. Sites 2 and 6 are
// point-only hatches: no exit is expected, but any placed exits and routes still draw.
// Site 9 uses the hatch itself; named landings, exits and routes are ignored.
// Site 7 is retired (UTR_TunnelRules.IsRemovedSite) and never read; site 8 keeps its number.
// Other missing names that break a site or its routes are logged once as one warning;
// whatever exists is drawn. Unplaced sites are not reported.
//------------------------------------------------------------------------------------

[ComponentEditorProps(category: "SyykoNT/UpTheRiver", description: "Marks the VC tunnel map item")]
class UTR_TunnelMapItemComponentClass : ScriptComponentClass
{
}

class UTR_TunnelMapItemComponent : ScriptComponent
{
}

class CRF_UpTheRiverTunnelInsert : ScriptedInventoryOperationCallback
{
	string prefix;
	string variant;
	ResourceName prefab;
	IEntity spawned;
	bool closed;
	bool reportedStorage;
	int beforeCount;

	void Result(string result)
	{
		RplId id = GetItem();
		RplComponent rpl;
		if (id.IsValid())
			rpl = RplComponent.Cast(Replication.FindItem(id));
		if (rpl)
			spawned = rpl.GetEntity();
		if (!prefix.IsEmpty())
			Print(prefix + " callback=" + result, LogLevel.NORMAL);
		if (variant == "map")
		{
			string storage = "none";
			InventoryItemComponent item;
			if (spawned)
				item = InventoryItemComponent.Cast(spawned.FindComponent(InventoryItemComponent));
			if (item && item.GetParentSlot() && item.GetParentSlot().GetStorage())
				storage = item.GetParentSlot().GetStorage().Type().ToString();
			Print(prefix + " storage=" + storage, LogLevel.NORMAL);
			reportedStorage = true;
		}
		if (closed && spawned)
			SCR_EntityHelper.DeleteEntityAndChildren(spawned);
	}

	override protected void OnComplete()
	{
		Result("complete");
	}

	override protected void OnFailed()
	{
		Result("failed");
	}

	int CountPrefab(array<IEntity> items)
	{
		int count;
		foreach (IEntity item : items)
		{
			if (item && item.GetPrefabData() && item.GetPrefabData().GetPrefabName() == prefab)
				count++;
		}
		return count;
	}
}

class CRF_UpTheRiverTunnelRoleProbe
{
	ref array<COA_EGearRole> roles = {};
	FactionKey side;
	vector position;
	int index;
	int deepBefore;
	int shallowBefore;
	int afterCount;
	int canteenFound;
	int canInsertCount;
	int mapHeld;
	int parentHeld;
	int canteenAdded;
	int mapNearby;
	ref array<ref CRF_UpTheRiverTunnelInsert> inserts = {};
	ref array<IEntity> heldItems = {};
	ref array<IEntity> nearby = {};

	bool CollectNearby(IEntity item)
	{
		InventoryItemComponent component = InventoryItemComponent.Cast(item.FindComponent(InventoryItemComponent));
		if (component && !component.GetParentSlot() && !heldItems.Contains(item) && !nearby.Contains(item))
			nearby.Insert(item);
		return true;
	}
}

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
	ref array<int> m_aSiteNumbers = {};				//!< n of each site found, ascending
	ref array<bool> m_aSiteHasObject = {};			//!< True when utr_tun_<n> exists
	ref array<bool> m_aSiteHasIcon = {};			//!< True when the site shows a diamond (object, else landing spot 1)
	ref array<vector> m_aSiteIconPositions = {};	//!< Where that diamond goes
	ref array<int> m_aExtraIconSites = {};
	ref array<vector> m_aExtraIconPositions = {};
	ref array<int> m_aExitSites = {};				//!< Site n of each entrance or exit
	ref array<int> m_aExitNumbers = {};				//!< j of each entrance or exit
	ref array<vector> m_aExitPositions = {};
	ref array<int> m_aRouteSites = {};				//!< Site n each route lies in
	ref array<int> m_aRouteExits = {};				//!< Exit j each route ends at
	ref array<ref array<vector>> m_aRouteLines = {};	//!< World polyline of each route, never leaving its site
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
	protected static const int MAX_SITES				= UTR_TunnelRules.MAX_SITES;
	protected static const int MAX_EXITS				= 6;	//!< Entrances and exits per site
	protected static const int MAX_ROUTE_POINTS			= 64;
	// OBJECTIVES has eight live sites, with 1/1/4/3/1 exits at sites 1/3/4/5/8 and one route per exit.
	protected static const int PROBE_SITES = 8;
	protected static const int PROBE_EXITS = 10;
	protected static const int PROBE_ROUTES = 10;
	protected static const float ROUTE_WIDTH			= 4;
	protected static const float OUTLINE_WIDTH			= 2;
	protected static const float POINT_HALF_SIZE		= 9;
	protected static const float EXIT_HALF_SIZE			= 8;

	protected CRF_UpTheRiverGamemodeManager m_Manager;
	protected ref CRF_UpTheRiverTunnelWorldNames m_Names = new CRF_UpTheRiverTunnelWorldNames();
	protected ref CRF_UpTheRiverTunnelNetwork m_Network;
	protected bool m_bWarned;
	protected IEntity m_LastCharacter;

	//! Own canvas and its commands; all of it exists only while the map is open and drawn
	protected CanvasWidget m_wCanvas;
	protected ref array<ref CanvasWidgetCommand> m_aCommands = {};
	protected ref array<ref LineDrawCommand> m_aRouteCommands = {};
	protected ref array<ref PolygonDrawCommand> m_aIconFills = {};
	protected ref array<ref LineDrawCommand> m_aIconOutlines = {};
	protected ref array<vector> m_aIconPositions = {};
	protected ref array<bool> m_aIconIsExit = {};
	protected ref map<int, ref TextDrawCommand> m_mIconLabels = new map<int, ref TextDrawCommand>();

	//===================================================================================
	// PURE RULES (static, checked by CRF_UpTheRiverSelfCheck)
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! \return True when the local player gets the tunnel overlay
	static bool ShouldDraw(FactionKey playerFaction, FactionKey characterFaction, FactionKey vcFaction, bool alive, bool hasItem)
	{
		if (!alive || !hasItem || vcFaction.IsEmpty())
			return false;

		return playerFaction == vcFaction || characterFaction == vcFaction;
	}

	//------------------------------------------------------------------------------------------------
	static string PointName(int n)
	{
		return string.Format("utr_tun_%1", n);
	}

	//------------------------------------------------------------------------------------------------
	static string LandName(int n)
	{
		return string.Format("utr_tun_%1_land_1", n);
	}

	static string ExtraPointName(int n, int index)
	{
		string suffixes = "bcd";
		return PointName(n) + "_" + suffixes.Substring(index, 1);
	}

	static string GetSiteLabel(int n)
	{
		switch (n)
		{
			case 1: return "HQ bunker";
			case 2: return "Prison camp";
			case 3: return "Bone cave";
			case 4: return "Cache A Tunnels";
			case 5: return "Cache B Tunnels";
			case 6: return "Hill House";
			case 8: return "Cache C Tunnels";
			case 9: return "River Village";
		}
		return string.Empty;
	}

	//------------------------------------------------------------------------------------------------
	static string ExitName(int n, int j)
	{
		return string.Format("utr_tun_%1_exit_%2", n, j);
	}

	//------------------------------------------------------------------------------------------------
	static string RouteName(int n, int j, int k)
	{
		return string.Format("utr_tun_%1_route_%2_%3", n, j, k);
	}

	//------------------------------------------------------------------------------------------------
	//! Reads every site (1 to MAX_SITES) with its object, exits and routes from the named entities into
	//! network. Each route stays inside its site: it starts at the site's own object (or its
	//! landing spot 1 when there is no object) and ends at one of the site's own exits.
	static void BuildNetwork(notnull CRF_UpTheRiverTunnelNameSource names, notnull CRF_UpTheRiverTunnelNetwork network)
	{
		for (int n = 1; n <= MAX_SITES; n++)
		{
			if (UTR_TunnelRules.IsRemovedSite(n))
				continue;

			ReadSite(names, n, network);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! These hatches need no exit.
	protected static bool IsPointOnlySite(int n)
	{
		return n == 2 || n == 6 || UTR_TunnelRules.IsRadiusSite(n);
	}

	//------------------------------------------------------------------------------------------------
	protected static void ReadSite(notnull CRF_UpTheRiverTunnelNameSource names, int n, notnull CRF_UpTheRiverTunnelNetwork network)
	{
		vector objectPosition = vector.Zero;
		vector landPosition = vector.Zero;
		bool hasObject = names.FindPosition(PointName(n), objectPosition);
		bool radiusSite = UTR_TunnelRules.IsRadiusSite(n);
		if (radiusSite && !hasObject)
			return;
		bool hasLand = !radiusSite && names.FindPosition(LandName(n), landPosition);
		bool hasExtra;
		for (int extra = 0; extra < 3; extra++)
		{
			vector extraPosition;
			if (names.FindPosition(ExtraPointName(n, extra), extraPosition))
			{
				network.m_aExtraIconSites.Insert(n);
				network.m_aExtraIconPositions.Insert(extraPosition);
				hasExtra = true;
			}
		}

		array<int> exitNumbers = {};
		array<vector> exitPositions = {};
		for (int j = 1; !radiusSite && j <= MAX_EXITS; j++)
		{
			vector exitPosition = vector.Zero;
			if (names.FindPosition(ExitName(n, j), exitPosition))
			{
				exitNumbers.Insert(j);
				exitPositions.Insert(exitPosition);
			}
		}

		// A site that has no name at all was not placed
		if (!hasObject && !hasLand && !hasExtra && exitNumbers.IsEmpty())
			return;

		bool hasStart = hasObject || hasLand;
		vector startPosition = landPosition;
		if (hasObject)
			startPosition = objectPosition;

		network.m_aSiteNumbers.Insert(n);
		network.m_aSiteHasObject.Insert(hasObject);
		network.m_aSiteHasIcon.Insert(hasStart);
		network.m_aSiteIconPositions.Insert(startPosition);

		if (exitNumbers.IsEmpty())
		{
			if (IsPointOnlySite(n))
				return;

			AddMissing(network.m_aMissingNames, ExitName(n, 1));
		}

		if (!hasStart)
			AddMissing(network.m_aMissingNames, LandName(n));

		int highestExit = 0;
		if (!exitNumbers.IsEmpty())
			highestExit = exitNumbers[exitNumbers.Count() - 1];

		// A hole in the exit numbers, or route points that name an exit that does not exist
		for (int missingExit = 1; missingExit <= MAX_EXITS; missingExit++)
		{
			if (exitNumbers.Contains(missingExit))
				continue;

			vector firstRoutePoint = vector.Zero;
			if (missingExit < highestExit || names.FindPosition(RouteName(n, missingExit, 1), firstRoutePoint))
				AddMissing(network.m_aMissingNames, ExitName(n, missingExit));
		}

		foreach (int i, int exitNumber : exitNumbers)
		{
			network.m_aExitSites.Insert(n);
			network.m_aExitNumbers.Insert(exitNumber);
			network.m_aExitPositions.Insert(exitPositions[i]);

			array<vector> routePoints = new array<vector>();
			CollectRoutePoints(names, n, exitNumber, routePoints, network.m_aMissingNames);
			if (!hasStart)
				continue;

			array<vector> line = new array<vector>();
			line.Insert(startPosition);
			line.InsertAll(routePoints);
			line.Insert(exitPositions[i]);

			network.m_aRouteSites.Insert(n);
			network.m_aRouteExits.Insert(exitNumber);
			network.m_aRouteLines.Insert(line);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Route points k = 1, 2, ... of exit j of site n, up to the first missing number
	protected static void CollectRoutePoints(notnull CRF_UpTheRiverTunnelNameSource names, int n, int j, notnull array<vector> routePoints, notnull array<string> missingNames)
	{
		for (int k = 1; k <= MAX_ROUTE_POINTS; k++)
		{
			vector position = vector.Zero;
			if (!names.FindPosition(RouteName(n, j, k), position))
			{
				// Points after a hole are not drawn, so say which name to add (a gap of any width)
				for (int next = k + 1; next <= MAX_ROUTE_POINTS; next++)
				{
					vector later = vector.Zero;
					if (names.FindPosition(RouteName(n, j, next), later))
					{
						AddMissing(missingNames, RouteName(n, j, k));
						break;
					}
				}

				return;
			}

			routePoints.Insert(position);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected static void AddMissing(notnull array<string> missingNames, string missingName)
	{
		if (!missingNames.Contains(missingName))
			missingNames.Insert(missingName);
	}

	//------------------------------------------------------------------------------------------------
	//! \return The setup warning to log once, or empty when every expected name exists
	static string GetSetupWarning(notnull CRF_UpTheRiverTunnelNetwork network)
	{
		if (network.m_aSiteNumbers.IsEmpty())
			return string.Format("Tunnel map: no tunnel sites found (expected utr_tun_1 to utr_tun_%1), nothing is drawn.", MAX_SITES);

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
		GetGame().GetCallqueue().CallLater(WatchCharacter, 2000, true);
		SCR_MapEntity.GetOnMapOpen().Insert(OnMapOpen);
		SCR_MapEntity.GetOnMapClose().Insert(OnMapClose);
	}

	//------------------------------------------------------------------------------------------------
	//! Unhooks the map events and removes the overlay (the manager is being deleted)
	void Stop()
	{
		if (GetGame())
		{
			GetGame().GetCallqueue().Remove(WatchCharacter);
			GetGame().GetCallqueue().Remove(LogClientItem);
		}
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

		IEntity player = SCR_PlayerController.GetLocalControlledEntity();
		bool alive = IsAlive(player);
		bool hasItem = player && CarriesItem(player);
		FactionKey characterFaction = CRF_CacheHuntGamemodeManager.GetEntityFactionKey(player);
		FactionKey playerFaction;
		SCR_FactionManager factionManager = SCR_FactionManager.Cast(GetGame().GetFactionManager());
		Faction localFaction;
		if (factionManager)
			localFaction = factionManager.GetLocalPlayerFaction();
		if (localFaction)
			playerFaction = localFaction.GetFactionKey();

		bool hasManager = m_Manager != null;
		FactionKey side;
		if (m_Manager)
			side = m_Manager.m_DefendingSide;
		if (!ShouldDraw(playerFaction, characterFaction, side, alive, hasItem))
		{
			Print(string.Format("%1 Tunnel map: hidden (manager=%2 alive=%3 item=%4 player=%5 character=%6 side=%7)", LOG, hasManager.ToString(true), alive.ToString(true), hasItem.ToString(true), playerFaction, characterFaction, side), LogLevel.NORMAL);
			return;
		}

		SCR_MapEntity mapEntity = SCR_MapEntity.GetMapInstance();
		if (!mapEntity)
		{
			Print(LOG + " Tunnel map: not drawn: no map entity", LogLevel.NORMAL);
			return;
		}

		Widget mapRoot = mapEntity.GetMapMenuRoot();
		if (!mapRoot)
		{
			Print(LOG + " Tunnel map: not drawn: no map root", LogLevel.NORMAL);
			return;
		}

		Widget mapFrame = mapRoot.FindAnyWidget(SCR_MapConstants.MAP_FRAME_NAME);
		if (!mapFrame)
			mapFrame = mapRoot;

		m_Network = new CRF_UpTheRiverTunnelNetwork();
		BuildNetwork(m_Names, m_Network);
		LogSetupWarningOnce();

		if (m_Network.m_aSiteNumbers.IsEmpty())
		{
			Print(LOG + " Tunnel map: not drawn: no sites", LogLevel.NORMAL);
			m_Network = null;
			return;
		}

		m_wCanvas = CanvasWidget.Cast(GetGame().GetWorkspace().CreateWidgets(CANVAS_LAYOUT, mapFrame));
		if (!m_wCanvas)
		{
			Print(LOG + " Tunnel map: not drawn: no canvas", LogLevel.NORMAL);
			m_Network = null;
			return;
		}

		BuildCommands();
		m_wCanvas.SetDrawCommands(m_aCommands);
		Update();
		m_Manager.SetTunnelMapFrameUpdates(true);
		Print(string.Format("%1 Tunnel map: shown sites=%2 exits=%3 routes=%4 icons=%5 labels=%6", LOG, m_Network.m_aSiteNumbers.Count(), m_Network.m_aExitPositions.Count(), m_aRouteCommands.Count(), m_aIconPositions.Count(), m_mIconLabels.Count()), LogLevel.NORMAL);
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
		m_mIconLabels.Clear();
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
				TextDrawCommand label = m_mIconLabels.Get(j);
				if (label)
					label.m_Position = Vector(screenX + POINT_HALF_SIZE + 3, screenY - 7, 0);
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

		array<vector> diamonds = {};
		CollectDiamonds(m_Network, diamonds, m_mIconLabels);
		foreach (vector diamond : diamonds)
			AddIcon(diamond, false);

		foreach (vector exitPosition : m_Network.m_aExitPositions)
		{
			AddIcon(exitPosition, true);
		}

		foreach (int iconIndex, TextDrawCommand label : m_mIconLabels)
			m_aCommands.Insert(label);
	}

	//------------------------------------------------------------------------------------------------
	static void CollectDiamonds(notnull CRF_UpTheRiverTunnelNetwork network, notnull array<vector> diamonds, notnull map<int, ref TextDrawCommand> labels)
	{
		foreach (int i, int site : network.m_aSiteNumbers)
		{
			int first = diamonds.Count();
			if (network.m_aSiteHasIcon[i])
				diamonds.Insert(network.m_aSiteIconPositions[i]);
			foreach (int j, int extraSite : network.m_aExtraIconSites)
			{
				if (extraSite == site)
					diamonds.Insert(network.m_aExtraIconPositions[j]);
			}

			string text = GetSiteLabel(site);
			if (diamonds.Count() == first || text.IsEmpty())
				continue;

			TextDrawCommand label = new TextDrawCommand();
			label.m_sText = text;
			label.m_iColor = ARGB(255, 240, 240, 240);
			label.m_fSize = 14;
			labels.Set(first, label);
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
	protected static bool IsAlive(IEntity player)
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
		return CarriesTunnelMap(player);
	}

	static bool CarriesTunnelMap(IEntity character)
	{
		return FindTunnelMap(character) != null;
	}

	protected static InventoryStorageManagerComponent GetInventory(IEntity character)
	{
		if (!character)
			return null;
		return InventoryStorageManagerComponent.Cast(character.FindComponent(InventoryStorageManagerComponent));
	}

	protected static IEntity FindMarkedMap(InventoryStorageManagerComponent inventory)
	{
		if (!inventory)
			return null;
		array<typename> marker = {UTR_TunnelMapItemComponent};
		return inventory.FindItemWithComponents(marker, EStoragePurpose.PURPOSE_ANY);
	}

	protected static IEntity FindTunnelMap(IEntity character)
	{
		IEntity marked = FindMarkedMap(GetInventory(character));
		if (marked)
			return marked;

		array<IEntity> items = {};
		CollectInventoryItems(character, items);
		foreach (IEntity item : items)
		{
			if (IsTunnelMapItem(item))
				return item;
		}
		return null;
	}

	protected static void CollectInventoryItems(IEntity character, notnull array<IEntity> outItems)
	{
		InventoryStorageManagerComponent inventory = GetInventory(character);
		if (!inventory)
			return;
		array<BaseInventoryStorageComponent> storages = {};
		inventory.GetStorages(storages);
		for (int i = 0; i < storages.Count(); i++)
		{
			BaseInventoryStorageComponent storage = storages[i];
			if (!storage)
				continue;
			array<IEntity> items = {};
			storage.GetAll(items, true);
			foreach (IEntity item : items)
			{
				if (!item || outItems.Contains(item))
					continue;
				outItems.Insert(item);
				BaseInventoryStorageComponent nested = BaseInventoryStorageComponent.Cast(item.FindComponent(BaseInventoryStorageComponent));
				if (nested && !storages.Contains(nested))
					storages.Insert(nested);
			}

			array<BaseInventoryStorageComponent> children = {};
			storage.GetOwnedStorages(children, 1, false);
			foreach (BaseInventoryStorageComponent child : children)
			{
				if (child && !storages.Contains(child))
					storages.Insert(child);
			}
		}
	}

	static bool CarriesItemShallow(IEntity player)
	{
		if (!player)
			return false;
		InventoryStorageManagerComponent inventory = InventoryStorageManagerComponent.Cast(player.FindComponent(InventoryStorageManagerComponent));
		if (!inventory)
			return false;

		array<IEntity> items = {};
		inventory.GetItems(items, EStoragePurpose.PURPOSE_ANY);
		foreach (IEntity item : items)
		{
			if (IsTunnelMapItem(item))
				return true;
		}

		return false;
	}

	//------------------------------------------------------------------------------------------------
	static bool IsTunnelMapItem(IEntity item)
	{
		if (!item)
			return false;
		if (item.FindComponent(UTR_TunnelMapItemComponent))
			return true;

		EntityPrefabData data = item.GetPrefabData();
		if (!data)
			return false;
		if (data.GetPrefabName() == ITEM_PREFAB)
			return true;

		BaseContainer container = data.GetPrefab();
		while (container)
		{
			if (container.GetResourceName() == ITEM_PREFAB)
				return true;
			container = container.GetAncestor();
		}
		return false;
	}

	static bool ShouldGiveItem(FactionKey characterFaction, FactionKey vcFaction, bool alive, bool carries)
	{
		return alive && !vcFaction.IsEmpty() && characterFaction == vcFaction && !carries;
	}

	protected static bool GiveIfMissing(IEntity character, FactionKey vcFaction, bool had, InventoryOperationCallback cb = null)
	{
		if (!character || !ShouldGiveItem(CRF_CacheHuntGamemodeManager.GetEntityFactionKey(character), vcFaction, IsAlive(character), had))
			return false;
		SCR_InventoryStorageManagerComponent inventory = SCR_InventoryStorageManagerComponent.Cast(character.FindComponent(SCR_InventoryStorageManagerComponent));
		return inventory && inventory.TrySpawnPrefabToStorage(ITEM_PREFAB, null, -1, EStoragePurpose.PURPOSE_ANY, cb);
	}

	static void EnsureItem(int playerId, IEntity character, FactionKey vcFaction)
	{
		if (!Replication.IsServer() || !character || GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId) != character)
			return;
		if (vcFaction.IsEmpty() || CRF_CacheHuntGamemodeManager.GetEntityFactionKey(character) != vcFaction)
			return;
		bool had = CarriesTunnelMap(character);
		bool shallow = CarriesItemShallow(character);
		bool given = GiveIfMissing(character, vcFaction, had);
		Print(string.Format("%1 Tunnel map item: player=%2 had=%3 shallow=%4 giveCall=%5", LOG, playerId, had.ToString(true), shallow.ToString(true), given.ToString(true)), LogLevel.NORMAL);
		if (given)
			GetGame().GetCallqueue().CallLater(CheckSpawnGive, 1500, false, playerId, character);
	}

	protected static void CheckSpawnGive(int playerId, IEntity character)
	{
		if (!character || GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId) != character)
			return;
		bool carried = CarriesTunnelMap(character);
		Print(string.Format("%1 Tunnel map item: player=%2 carriedLater=%3", LOG, playerId, carried.ToString(true)), LogLevel.NORMAL);
		if (!carried)
			Print(string.Format("%1 Tunnel map item: player=%2 could not be given (insert failed)", LOG, playerId), LogLevel.WARNING);
	}

	protected void WatchCharacter()
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(SCR_PlayerController.GetLocalControlledEntity());
		if (character == m_LastCharacter)
			return;
		GetGame().GetCallqueue().Remove(LogClientItem);
		m_LastCharacter = character;
		if (character)
			GetGame().GetCallqueue().CallLater(LogClientItem, 4000, false, character);
	}

	protected void LogClientItem(IEntity character)
	{
		if (!character || character != SCR_PlayerController.GetLocalControlledEntity())
			return;
		Print(string.Format("%1 Tunnel map item (client): carried=%2 shallow=%3 alive=%4 character=%5", LOG, CarriesTunnelMap(character).ToString(true), CarriesItemShallow(character).ToString(true), IsAlive(character).ToString(true), CRF_CacheHuntGamemodeManager.GetEntityFactionKey(character)), LogLevel.NORMAL);
	}

	//------------------------------------------------------------------------------------------------
	protected static IEntity SpawnProbeItem(ResourceName name)
	{
		Resource resource = Resource.Load(name);
		if (!resource || !resource.IsValid())
			return null;

		EntitySpawnParams params = new EntitySpawnParams();
		params.TransformMode = ETransformMode.WORLD;
		params.Transform[3] = "0 -1000 0";
		return GetGame().SpawnEntityPrefab(resource, GetGame().GetWorld(), params);
	}

	//------------------------------------------------------------------------------------------------
	//! Returns false when the negative control could not be spawned.
	static bool CheckProbeItems(out ResourceName prefabName, out bool component, out bool recognised, out bool parentRecognised)
	{
		IEntity item = SpawnProbeItem(ITEM_PREFAB);
		IEntity parent = SpawnProbeItem("{6D56FED1E55A8F84}Prefabs/Items/Misc/IntelligenceFolder_E_01/IntelligenceFolder_E_01.et");
		bool parentSpawned = parent != null;
		recognised = IsTunnelMapItem(item);
		parentRecognised = IsTunnelMapItem(parent);
		if (item)
		{
			component = item.FindComponent(UTR_TunnelMapItemComponent) != null;
			EntityPrefabData data = item.GetPrefabData();
			if (data)
				prefabName = data.GetPrefabName();
			SCR_EntityHelper.DeleteEntityAndChildren(item);
		}
		if (parent)
			SCR_EntityHelper.DeleteEntityAndChildren(parent);
		return parentSpawned;
	}

	//------------------------------------------------------------------------------------------------
	static void RunServerProbe(FactionKey vcFaction)
	{
		if (!Replication.IsServer())
			return;

		CRF_UpTheRiverTunnelNetwork network = new CRF_UpTheRiverTunnelNetwork();
		BuildNetwork(new CRF_UpTheRiverTunnelWorldNames(), network);
		int sites = network.m_aSiteNumbers.Count();
		int exits = network.m_aExitPositions.Count();
		int routes = network.m_aRouteLines.Count();
		int icons = exits + network.m_aExtraIconPositions.Count();
		foreach (bool hasIcon : network.m_aSiteHasIcon)
		{
			if (hasIcon)
				icons++;
		}
		Print(string.Format("[UTR_TUNNELMAP_PROBE] world sites=%1 exits=%2 routes=%3 icons=%4 missing=%5", sites, exits, routes, icons, string.Join(" ", network.m_aMissingNames, true)), LogLevel.NORMAL);

		ResourceName prefabName;
		bool component, recognised, parentRecognised;
		bool parentSpawned = CheckProbeItems(prefabName, component, recognised, parentRecognised);
		Print(string.Format("[UTR_TUNNELMAP_PROBE] item prefabName='%1' component=%2 recognised=%3 parentRecognised=%4", prefabName, component.ToString(true), recognised.ToString(true), parentRecognised.ToString(true)), LogLevel.NORMAL);

		bool opfor = ShouldDraw("OPFOR", "OPFOR", vcFaction, true, true);
		bool blufor = ShouldDraw("BLUFOR", "BLUFOR", vcFaction, true, true);
		bool prisoner = ShouldDraw("CIV", "CIV", vcFaction, true, true);
		bool noItem = ShouldDraw("OPFOR", "OPFOR", vcFaction, true, false);
		Print(string.Format("[UTR_TUNNELMAP_PROBE] decision opfor_carrier=%1 blufor_carrier=%2 prisoner_carrier=%3 opfor_no_item=%4", opfor.ToString(true), blufor.ToString(true), prisoner.ToString(true), noItem.ToString(true)), LogLevel.NORMAL);
		bool ok = sites == PROBE_SITES && exits == PROBE_EXITS && routes == PROBE_ROUTES && network.m_aMissingNames.IsEmpty()
			&& recognised && parentSpawned && !parentRecognised && opfor && !blufor && !prisoner && !noItem;
		Print(string.Format("[UTR_TUNNELMAP_PROBE] expect sites=%1 exits=%2 routes=%3 missing=none got sites=%4 exits=%5 routes=%6 missing=%7", PROBE_SITES, PROBE_EXITS, PROBE_ROUTES, sites, exits, routes, network.m_aMissingNames.Count()), LogLevel.NORMAL);
		Print("[UTR_TUNNELMAP_PROBE] DONE ok=" + ok.ToString(true), LogLevel.NORMAL);
	}

	static void RunRoleProbe(FactionKey vcFaction, CRF_UpTheRiverSpawnHome home)
	{
		if (!Replication.IsServer() || !System.IsCLIParam("utrTunnelItemProbe"))
			return;

		CRF_UpTheRiverTunnelRoleProbe probe = new CRF_UpTheRiverTunnelRoleProbe();
		probe.side = vcFaction;
		COA_Gamemode mode = COA_Gamemode.GetInstance();
		if (mode && home && home.m_bRecorded && COA_GearscriptManager.GetRolesConfig() && COA_GearscriptManager.GetInstance())
		{
			probe.position = home.m_mTransform[3] + Vector(0, 30, 0);
			foreach (COA_SlottingGroup group : mode.GetSlots(vcFaction))
			{
				foreach (COA_EGearRole role : group.m_aSlots)
				{
					if (!probe.roles.Contains(role))
						probe.roles.Insert(role);
				}
			}
		}
		ProbeNextRole(probe);
	}

	protected static void ProbeNextRole(CRF_UpTheRiverTunnelRoleProbe probe)
	{
		int count = probe.roles.Count();
		if (probe.index >= count)
		{
			bool ok = count > 0 && probe.afterCount == count;
			string totals = string.Format(" mapHeld=%1 parentHeld=%2 canteenAdded=%3 mapNearby=%4", probe.mapHeld, probe.parentHeld, probe.canteenAdded, probe.mapNearby);
			Print(string.Format("[UTR_TUNNELMAP_ROLE_PROBE] DONE roles=%1 deepBefore=%2 shallowBefore=%3 after=%4 canteenFound=%5 canInsert=%6 ok=%7", count, probe.deepBefore, probe.shallowBefore, probe.afterCount, probe.canteenFound, probe.canInsertCount, ok.ToString(true)) + totals, LogLevel.NORMAL);
			return;
		}

		COA_RoleConfig config = COA_GearscriptManager.GetRolesConfig().FindRoleConfig(probe.roles[probe.index]);
		Faction faction = GetGame().GetFactionManager().GetFactionByKey(probe.side);
		IEntity character;
		if (config && faction)
		{
			Resource resource = Resource.Load(config.m_RoleResource);
			if (resource && resource.IsValid())
			{
				EntitySpawnParams params = new EntitySpawnParams();
				params.TransformMode = ETransformMode.WORLD;
				params.Transform[3] = probe.position;
				character = GetGame().SpawnEntityPrefab(resource, GetGame().GetWorld(), params);
			}
		}
		if (character)
		{
			FactionAffiliationComponent affiliation = FactionAffiliationComponent.Cast(character.FindComponent(FactionAffiliationComponent));
			if (affiliation)
			{
				affiliation.SetAffiliatedFaction(faction);
				COA_GearscriptManager.GetInstance().SetEntityGear(character, config.m_RoleResource);
			}
		}
		GetGame().GetCallqueue().CallLater(CheckProbeRole, 2000, false, probe, character);
	}

	protected static void CheckProbeRole(CRF_UpTheRiverTunnelRoleProbe probe, IEntity character)
	{
		string name = SCR_Enum.GetEnumName(COA_EGearRole, probe.roles[probe.index]);
		array<IEntity> walked = {};
		CollectInventoryItems(character, walked);
		bool canteen;
		foreach (IEntity entry : walked)
		{
			EntityPrefabData data = entry.GetPrefabData();
			if (data && data.GetPrefabName() == "{70BC751317551D9B}Prefabs/Items/Equipment/Canteens/Canteen_Soviet_01.et")
			{
				canteen = true;
				break;
			}
		}
		InventoryStorageManagerComponent inventory = GetInventory(character);
		bool markerFind = FindMarkedMap(inventory) != null;
		bool canInsert = inventory && inventory.CanInsertResource(ITEM_PREFAB, EStoragePurpose.PURPOSE_ANY);
		if (canteen)
			probe.canteenFound++;
		if (canInsert)
			probe.canInsertCount++;
		Print(string.Format("[UTR_TUNNELMAP_ROLE_PROBE] role=%1 walkItems=%2 canteen=%3 markerFind=%4 canInsert=%5", name, walked.Count(), canteen.ToString(true), markerFind.ToString(true), canInsert.ToString(true)), LogLevel.NORMAL);
		IEntity item = FindTunnelMap(character);
		bool deep = item != null;
		bool shallow = CarriesItemShallow(character);
		string storage = "none";
		if (item)
		{
			InventoryItemComponent component = InventoryItemComponent.Cast(item.FindComponent(InventoryItemComponent));
			if (component && component.GetParentSlot() && component.GetParentSlot().GetStorage())
				storage = component.GetParentSlot().GetStorage().Type().ToString();
		}
		Print(string.Format("[UTR_TUNNELMAP_ROLE_PROBE] role=%1 deep=%2 shallow=%3 storage=%4", name, deep.ToString(true), shallow.ToString(true), storage), LogLevel.NORMAL);
		CRF_UpTheRiverTunnelInsert initial = new CRF_UpTheRiverTunnelInsert();
		probe.inserts.Insert(initial);
		bool given = GiveIfMissing(character, probe.side, deep, initial);
		Print(string.Format("[UTR_TUNNELMAP_ROLE_PROBE] role=%1 giveCall=%2", name, given.ToString(true)), LogLevel.NORMAL);
		if (deep)
			probe.deepBefore++;
		if (shallow)
			probe.shallowBefore++;
		GetGame().GetCallqueue().CallLater(FinishProbeRole, 1500, false, probe, character, name);
	}

	protected static void FinishProbeRole(CRF_UpTheRiverTunnelRoleProbe probe, IEntity character, string name)
	{
		bool after = CarriesTunnelMap(character);
		Print(string.Format("[UTR_TUNNELMAP_ROLE_PROBE] role=%1 after=%2", name, after.ToString(true)), LogLevel.NORMAL);
		if (after)
			probe.afterCount++;
		array<IEntity> before = {};
		CollectInventoryItems(character, before);
		array<string> variants = {"map", "parent", "canteen"};
		array<ResourceName> prefabs = {ITEM_PREFAB, "{6D56FED1E55A8F84}Prefabs/Items/Misc/IntelligenceFolder_E_01/IntelligenceFolder_E_01.et", "{70BC751317551D9B}Prefabs/Items/Equipment/Canteens/Canteen_Soviet_01.et"};
		InventoryStorageManagerComponent inventory = GetInventory(character);
		foreach (int i, string variant : variants)
		{
			CRF_UpTheRiverTunnelInsert cb = new CRF_UpTheRiverTunnelInsert();
			cb.variant = variant;
			cb.prefab = prefabs[i];
			cb.prefix = string.Format("[UTR_TUNNELMAP_ROLE_PROBE] role=%1 variant=%2", name, variant);
			cb.beforeCount = cb.CountPrefab(before);
			probe.inserts.Insert(cb);
			bool canInsert = inventory && inventory.CanInsertResource(cb.prefab, EStoragePurpose.PURPOSE_ANY);
			Print(cb.prefix + " canInsert=" + canInsert.ToString(true), LogLevel.NORMAL);
			bool requested = inventory && inventory.TrySpawnPrefabToStorage(cb.prefab, null, -1, EStoragePurpose.PURPOSE_ANY, cb);
			if (!requested)
				Print(cb.prefix + " giveCall=0", LogLevel.NORMAL);
		}
		GetGame().GetCallqueue().CallLater(CheckProbeInserts, 1500, false, probe, character);
	}

	protected static void CheckProbeInserts(CRF_UpTheRiverTunnelRoleProbe probe, IEntity character)
	{
		CollectInventoryItems(character, probe.heldItems);
		if (character)
			GetGame().GetWorld().QueryEntitiesBySphere(character.GetOrigin(), 5, probe.CollectNearby);
		foreach (CRF_UpTheRiverTunnelInsert cb : probe.inserts)
		{
			if (cb.variant.IsEmpty())
				continue;
			int held = cb.CountPrefab(probe.heldItems);
			int nearby = cb.CountPrefab(probe.nearby);
			string counts = string.Format(" held=%1", held);
			if (cb.variant == "canteen")
			{
				int added = held - cb.beforeCount;
				counts += string.Format(" added=%1", added);
				probe.canteenAdded += added;
			}
			else if (cb.variant == "map")
			{
				probe.mapHeld += held;
				probe.mapNearby += nearby;
				if (!cb.reportedStorage)
					Print(cb.prefix + " storage=none", LogLevel.NORMAL);
			}
			else
				probe.parentHeld += held;
			Print(cb.prefix + counts, LogLevel.NORMAL);
			Print(cb.prefix + string.Format(" nearby=%1", nearby), LogLevel.NORMAL);
		}
		// Delete by operation identity, not proximity: an unrelated loose canteen is not ours.
		foreach (CRF_UpTheRiverTunnelInsert insert : probe.inserts)
		{
			insert.closed = true;
			if (insert.spawned)
				SCR_EntityHelper.DeleteEntityAndChildren(insert.spawned);
		}
		probe.inserts.Clear();
		probe.heldItems.Clear();
		probe.nearby.Clear();
		if (character)
			SCR_EntityHelper.DeleteEntityAndChildren(character);
		probe.index++;
		GetGame().GetCallqueue().CallLater(ProbeNextRole, 500, false, probe);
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
