//------------------------------------------------------------------------------------
// CRF_UpTheRiverTunnelMap: the VC tunnel map item.
// Keep the parent folder size: the volume override made pocket inserts fail.
//
// Client overlay. When the 2D map opens, a living player of the defending side (VC,
// OPFOR) who carries UTR_TunnelMap.et anywhere in the inventory sees the tunnel network on
// the map. Each tunnel site is drawn on its own: a red diamond at the site's teleport
// object, a yellow triangle at each of its surface entrances or exits and a red line from the
// object toward each exit. No line ever joins one site to another. Nobody else sees anything,
// even with the item. Eligibility is checked on open, on carrier changes and before drawing.
//
// The lobby and body must not disagree about eligibility.
//
// Optional departures utr_tun_<n>_b..d add diamonds to the same site, never routes.
// Each named site shows one label beside its first diamond, even if only an extra exists.
//
// The overlay draws on its own CanvasWidget made from the Lobby's full-size canvas layout
// (the COA_BorderBase pattern) and never calls SetDrawCommands on a canvas it does not own.
// The canvas hides during motion and projects the cached network on the settled view.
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
// An incomplete network stays hidden and is looked up again on the next eligible refresh.
//------------------------------------------------------------------------------------

[ComponentEditorProps(category: "SyykoNT/UpTheRiver", description: "Marks the VC tunnel map item")]
class UTR_TunnelMapItemComponentClass : ScriptComponentClass
{
}

class UTR_TunnelMapItemComponent : ScriptComponent
{
}

//! Looks up positions for named tunnel map entities.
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

	protected static const int MAX_SITES				= UTR_TunnelRules.MAX_SITES;
	protected static const int MAX_EXITS				= 6;	//!< Entrances and exits per site
	protected static const int MAX_ROUTE_POINTS			= 64;
	protected static const int SETTLE_DELAY_MS			= 60;
	protected static const float ROUTE_WIDTH			= 4;
	protected static const float OUTLINE_WIDTH			= 2;
	protected static const float POINT_HALF_SIZE		= 9;
	protected static const float EXIT_HALF_SIZE			= 8;

	protected CRF_UpTheRiverGamemodeManager m_Manager;
	protected ref CRF_UpTheRiverTunnelWorldNames m_Names = new CRF_UpTheRiverTunnelWorldNames();
	protected ref CRF_UpTheRiverTunnelNetwork m_Network;
	protected SCR_PlayerController m_PlayerController;
	protected SCR_PlayerFactionAffiliationComponent m_PlayerSide;
	protected SCR_CharacterFactionAffiliationComponent m_BodySide;
	protected SCR_InventoryStorageManagerComponent m_Inventory;
	protected SCR_CharacterControllerComponent m_Life;
	protected bool m_Open, m_SettlePending;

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
	// PURE RULES (static)
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! \return True when the local player gets the tunnel overlay
	static bool ShouldDraw(FactionKey playerFaction, FactionKey characterFaction, FactionKey vcFaction, bool alive, bool hasItem)
	{
		if (!alive || !hasItem || vcFaction.IsEmpty())
			return false;

		// This network belongs only to the VC; a different defending side must not inherit it.
		if (vcFaction != "OPFOR")
			return false;
		if (playerFaction.IsEmpty())
			return characterFaction == vcFaction;
		return playerFaction == vcFaction && (characterFaction == vcFaction || characterFaction == "USSR");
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
			case 10: return "Mountain Tunnels";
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
		OnMapClose(null);
		m_Network = null;
		m_Names = null;
		m_Manager = null;
	}

	//===================================================================================
	// MAP EVENTS
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	protected void OnMapOpen(MapConfiguration config)
	{
		OnMapClose(null);
		m_Open = true;
		SCR_MapEntity.GetOnMapPan().Insert(OnPan);
		SCR_MapEntity.GetOnMapZoom().Insert(OnZoom);
		m_PlayerController = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		if (m_PlayerController)
		{
			m_PlayerController.m_OnControlledEntityChanged.Insert(OnPossession);
			m_PlayerSide = SCR_PlayerFactionAffiliationComponent.Cast(m_PlayerController.FindComponent(SCR_PlayerFactionAffiliationComponent));
			if (m_PlayerSide)
				m_PlayerSide.GetOnPlayerFactionChangedInvoker().Insert(OnPlayerSide);
		}
		OnPossession(null, SCR_PlayerController.GetLocalControlledEntity());
	}

	protected void OnPossession(IEntity from, IEntity to)
	{
		if (m_Open && from != to)
		{
			GetGame().GetCallqueue().Remove(Refresh);
			RemoveOverlay();
		}

		if (m_Inventory)
		{
			m_Inventory.m_OnItemAddedInvoker.Remove(OnInventory);
			m_Inventory.m_OnItemRemovedInvoker.Remove(OnInventory);
		}
		if (m_BodySide)
			m_BodySide.GetOnFactionChanged().Remove(OnBodySide);
		if (m_Life)
			m_Life.GetOnPlayerDeath().Remove(OnDeath);
		m_BodySide = null;
		m_Inventory = null;
		m_Life = null;
		if (to)
		{
			m_Inventory = SCR_InventoryStorageManagerComponent.Cast(GetInventory(to));
			m_BodySide = SCR_CharacterFactionAffiliationComponent.Cast(to.FindComponent(SCR_CharacterFactionAffiliationComponent));
			m_Life = SCR_CharacterControllerComponent.Cast(to.FindComponent(SCR_CharacterControllerComponent));
		}
		if (m_Inventory)
		{
			m_Inventory.m_OnItemAddedInvoker.Insert(OnInventory);
			m_Inventory.m_OnItemRemovedInvoker.Insert(OnInventory);
		}
		if (m_BodySide)
			m_BodySide.GetOnFactionChanged().Insert(OnBodySide);
		if (m_Life)
			m_Life.GetOnPlayerDeath().Insert(OnDeath);
		Refresh();
	}

	protected void OnDeath() { RemoveOverlay(); }

	protected void OnInventory(IEntity item, BaseInventoryStorageComponent storage)
	{
		if (!m_Open)
			return;

		GetGame().GetCallqueue().Remove(Refresh);
		GetGame().GetCallqueue().CallLater(Refresh, 150, false);
	}

	protected void OnPlayerSide(SCR_PlayerFactionAffiliationComponent owner, Faction previous, Faction current) { Refresh(); }
	protected void OnBodySide(FactionAffiliationComponent owner, Faction previous, Faction current) { Refresh(); }

	protected bool Eligible()
	{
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

		FactionKey side;
		if (m_Manager)
			side = m_Manager.m_DefendingSide;
		return ShouldDraw(playerFaction, characterFaction, side, alive, hasItem);
	}

	protected void Refresh()
	{
		if (!m_Open)
			return;
		if (!Eligible())
		{
			RemoveOverlay();
			return;
		}
		if (!m_SettlePending && (!m_wCanvas || !m_wCanvas.IsVisible()))
			QueueSettle();
	}

	protected void Settle()
	{
		if (!m_Open || !m_SettlePending)
			return;
		m_SettlePending = false;
		if (!Eligible())
		{
			RemoveOverlay();
			return;
		}

		SCR_MapEntity mapEntity = SCR_MapEntity.GetMapInstance();
		if (!mapEntity || !mapEntity.IsOpen())
		{
			return;
		}

		if (m_wCanvas)
		{
			Project(mapEntity);
			m_wCanvas.SetVisible(true);
			return;
		}
		Widget mapRoot = mapEntity.GetMapMenuRoot();
		if (!mapRoot)
		{
			return;
		}

		Widget mapFrame = mapRoot.FindAnyWidget(SCR_MapConstants.MAP_FRAME_NAME);
		if (!mapFrame)
			mapFrame = mapRoot;

		if (!m_Network)
		{
			CRF_UpTheRiverTunnelNetwork candidate = new CRF_UpTheRiverTunnelNetwork();
			BuildNetwork(m_Names, candidate);
			if (!Complete(candidate))
				return;
			m_Network = candidate;
		}

		m_wCanvas = CanvasWidget.Cast(GetGame().GetWorkspace().CreateWidgets(CANVAS_LAYOUT, mapFrame));
		if (!m_wCanvas)
		{
			return;
		}

		BuildCommands(mapFrame);
		Project(mapEntity);
		m_wCanvas.SetVisible(true);
	}

	// Update these counts with OBJECTIVES tunnel edits: nine main diamonds, one extra, eleven exits and twenty-three bends.
	protected static bool Complete(notnull CRF_UpTheRiverTunnelNetwork network)
	{
		int vertices;
		foreach (array<vector> line : network.m_aRouteLines)
			vertices += line.Count();
		return network.m_aMissingNames.IsEmpty() && network.m_aSiteNumbers.Count() == 9
			&& !network.m_aSiteHasObject.Contains(false) && network.m_aExtraIconSites.Count() == 1
			&& network.m_aExitSites.Count() == 11 && network.m_aRouteLines.Count() == 11 && vertices == 45;
	}

	protected void Moving()
	{
		if (!m_Open)
			return;
		if (m_wCanvas)
			m_wCanvas.SetVisible(false);
		QueueSettle();
	}

	protected void OnPan(float x, float y, bool adjusted) { Moving(); }
	protected void OnZoom(float zoom) { Moving(); }

	protected void QueueSettle()
	{
		// Instant moves (including the gadget's opening ZoomOut) may never send an End event.
		CancelSettle();
		m_SettlePending = true;
		GetGame().GetCallqueue().CallLater(Settle, SETTLE_DELAY_MS, false);
	}

	protected void CancelSettle()
	{
		if (!m_SettlePending)
			return;
		m_SettlePending = false;
		GetGame().GetCallqueue().Remove(Settle);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnMapClose(MapConfiguration config)
	{
		if (!m_Open)
			return;
		m_Open = false;
		if (GetGame())
			GetGame().GetCallqueue().Remove(Refresh);
		CancelSettle();
		SCR_MapEntity.GetOnMapPan().Remove(OnPan);
		SCR_MapEntity.GetOnMapZoom().Remove(OnZoom);
		if (m_PlayerController)
			m_PlayerController.m_OnControlledEntityChanged.Remove(OnPossession);
		if (m_PlayerSide)
			m_PlayerSide.GetOnPlayerFactionChangedInvoker().Remove(OnPlayerSide);
		m_PlayerController = null;
		m_PlayerSide = null;
		OnPossession(null, null);
		RemoveOverlay();
	}

	//------------------------------------------------------------------------------------------------
	//! Drop only screen data. World geometry survives until Stop.
	protected void RemoveOverlay()
	{
		CancelSettle();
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
	}

	//===================================================================================
	// DRAWING
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	protected void Project(notnull SCR_MapEntity mapEntity)
	{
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
			bool isExit = m_aIconIsExit[j];
			PositionSymbol(screenX, screenY, isExit, m_aIconFills[j], m_aIconOutlines[j]);
			if (!isExit)
			{
				TextDrawCommand label = m_mIconLabels.Get(j);
				if (label)
					label.m_Position = Vector(screenX + POINT_HALF_SIZE + 3, screenY - 7, 0);
			}
		}
		m_wCanvas.SetDrawCommands(m_aCommands);
	}

	//------------------------------------------------------------------------------------------------
	//! One line per route under the icons; one filled shape plus a dark outline per icon
	protected void BuildCommands(notnull Widget mapFrame)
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

		AddLegend(mapFrame);
	}

	protected void AddLegend(notnull Widget mapFrame)
	{
		float width, height;
		mapFrame.GetScreenSize(width, height);
		// Leave the bottom edge clear for the stock map scale.
		float right = width - 24;
		float bottom = height - 80;
		float left = right - 240;
		float top = bottom - 60;

		PolygonDrawCommand panel = new PolygonDrawCommand();
		panel.m_iColor = ARGB(240, 20, 20, 20);
		panel.m_Vertices = {left, top, right, top, right, bottom, left, bottom};
		m_aCommands.Insert(panel);

		AddLegendRow(left + 20, top + 18, false, "Tunnel Travel Points");
		AddLegendRow(left + 20, top + 42, true, "Tunnel Exits");
	}

	protected void AddLegendRow(float x, float y, bool isExit, string text)
	{
		PolygonDrawCommand fill = new PolygonDrawCommand();
		LineDrawCommand outline = new LineDrawCommand();
		AddSymbolCommands(isExit, fill, outline);
		PositionSymbol(x, y, isExit, fill, outline);

		TextDrawCommand label = new TextDrawCommand();
		label.m_sText = text;
		label.m_iColor = ARGB(255, 240, 240, 240);
		label.m_fSize = 16;
		label.m_Position = Vector(x + 18, y - 8, 0);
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
		LineDrawCommand outline = new LineDrawCommand();
		AddSymbolCommands(isExit, fill, outline);
		m_aIconFills.Insert(fill);
		m_aIconOutlines.Insert(outline);
		m_aIconPositions.Insert(worldPosition);
		m_aIconIsExit.Insert(isExit);
	}

	protected void AddSymbolCommands(bool isExit, notnull PolygonDrawCommand fill, notnull LineDrawCommand outline)
	{
		fill.m_Vertices = new array<float>();
		if (isExit)
			fill.m_iColor = ARGB(255, 240, 200, 40);
		else
			fill.m_iColor = ARGB(255, 200, 30, 30);

		outline.m_Vertices = new array<float>();
		outline.m_iColor = ARGB(255, 20, 20, 20);
		outline.m_fWidth = OUTLINE_WIDTH;
		outline.m_bShouldEnclose = true;
		m_aCommands.Insert(fill);
		m_aCommands.Insert(outline);
	}

	protected static void PositionSymbol(float x, float y, bool isExit, notnull PolygonDrawCommand fill, notnull LineDrawCommand outline)
	{
		if (isExit)
		{
			GetTriangle(x, y, EXIT_HALF_SIZE, fill.m_Vertices);
			GetTriangle(x, y, EXIT_HALF_SIZE, outline.m_Vertices);
		}
		else
		{
			GetDiamond(x, y, POINT_HALF_SIZE, fill.m_Vertices);
			GetDiamond(x, y, POINT_HALF_SIZE, outline.m_Vertices);
		}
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
		GiveIfMissing(character, vcFaction, had);
	}
}
