//------------------------------------------------------------------------------------
// VC travel network, local action and arrival guard. The server assigns travel points;
// the owner moves. Named landings take priority over terrain-snapped fallback points.
//------------------------------------------------------------------------------------

//------------------------------------------------------------------------------------
//! Where the tunnel code looks up named entities. The world is used in game, a fixed table in
//! the self-check.
class UTR_TunnelSpotSource
{
	//------------------------------------------------------------------------------------------------
	//! \param[in] entityName Name of the entity
	//! \param[out] position World position when found
	//! \param[out] yaw Heading in degrees when found
	//! \return True when found
	bool Find(string entityName, out vector position, out float yaw)
	{
		return false;
	}

	void BuildRadiusLandings(vector hatch, array<vector> landings)
	{
		for (int i = 0; i < UTR_TunnelRules.RIVER_RING_COUNT; i++)
		{
			vector raw = UTR_TunnelRules.RiverRingPoint(hatch, i);
			vector point;
			if (SnapRiverPoint(raw, point) && UTR_TunnelRules.IsValidRadiusSnap(hatch, raw, point, UTR_TunnelRules.RIVER_ARRIVAL_RADIUS) && UTR_TunnelRules.KeepFallbackPoint(hatch, point, landings))
				landings.Insert(point);
		}
		if (landings.IsEmpty())
			landings.Insert(hatch);
	}

	bool SnapRiverPoint(vector raw, out vector point)
	{
		point = raw;
		return true;
	}

	bool FindFallbackPoint(vector hatch, int index, out vector point)
	{
		point = UTR_TunnelRules.FallbackRingPoint(hatch, index);
		return true;
	}
}

//------------------------------------------------------------------------------------
//! Looks the names up in the loaded world
class UTR_TunnelWorldSpots : UTR_TunnelSpotSource
{
	//------------------------------------------------------------------------------------------------
	override bool Find(string entityName, out vector position, out float yaw)
	{
		BaseWorld world = GetGame().GetWorld();
		if (!world)
			return false;

		IEntity entity = world.FindEntityByName(entityName);
		if (!entity)
			return false;

		position = entity.GetOrigin();
		yaw = entity.GetYawPitchRoll()[0];
		return true;
	}

	override void BuildRadiusLandings(vector hatch, array<vector> landings)
	{
		// Clients need the site for action labels, not the server's terrain search.
		if (!Replication.IsServer())
			return;

		super.BuildRadiusLandings(hatch, landings);
		if (landings.Count() == 1 && landings[0] == hatch)
			Print("[UTR_Travel] SETUP: utr_tun_9 has no clear arrival points; using the hatch.", LogLevel.WARNING);
	}

	override bool SnapRiverPoint(vector raw, out vector point)
	{
		// Trace from above the marked floor, not from the terrain below it.
		raw[1] = raw[1] + 1;
		return SCR_WorldTools.FindEmptyTerrainPosition(point, raw, 0.5);
	}

	override bool FindFallbackPoint(vector hatch, int index, out vector point)
	{
		if (!Replication.IsServer())
			return false;

		vector raw = UTR_TunnelRules.FallbackRingPoint(hatch, index);
		raw[1] = GetGame().GetWorld().GetSurfaceY(raw[0], raw[2]);
		return SCR_WorldTools.FindEmptyTerrainPosition(point, raw, 0.5) && UTR_TunnelRules.IsValidRadiusSnap(hatch, raw, point);
	}
}

//------------------------------------------------------------------------------------
//! One tunnel site as read from the named entities
class UTR_TunnelSite
{
	int m_iNumber;
	bool m_bHasObject;							//!< utr_tun_<n> exists
	vector m_vObjectPosition;
	bool m_bHasObjectB;
	vector m_vObjectPositionB;
	bool m_bHasLanding1;						//!< utr_tun_<n>_land_1 exists: the site is a destination
	int m_iNamedLandings;
	ref array<vector> m_aLandings = {};			//!< Landing spots that exist, in order
	ref array<float> m_aLandingYaws = {};
	bool m_bHasExit;							//!< utr_tun_<n>_exit_1 exists
	vector m_vExit;
	float m_fExitYaw;

	bool HasDeparture()
	{
		return m_bHasObject || m_bHasObjectB;
	}

	//------------------------------------------------------------------------------------------------
	//! \return True when players can be sent here
	bool IsDestination()
	{
		if (UTR_TunnelRules.IsRadiusSite(m_iNumber))
			return m_bHasObject;

		return m_bHasLanding1 && !m_aLandings.IsEmpty();
	}
}

//------------------------------------------------------------------------------------
//! Pure rules of the tunnel network. No world, no player.
class UTR_TunnelRules
{
	static const int MAX_SITES						= 9;
	static const int MAX_LANDINGS					= 5;
	static const int MAX_NAMED_LANDINGS				= 15;

	static const float ARRIVAL_RADIUS				= 4;
	static const int FALLBACK_RING_COUNT = 8;
	static const float FALLBACK_RING_RADIUS = 3;
	static const int RIVER_RING_COUNT = 8;
	static const float RIVER_RING_RADIUS = 3.5;
	static const float RIVER_ARRIVAL_RADIUS = 5;
	static const int RESCUE_EXIT					= -1;		//!< ChooseRescue: go to the site's exit
	static const float FALL_TOLERANCE				= 1.5;		//!< Metres below the landing spot before the guard moves a player
	static const int GUARD_STAGE_1_MS				= 1500;
	static const float BLOCK_RADIUS					= 0.6;		//!< Flat distance at which another character blocks a spot
	static const float BLOCK_BELOW					= 0.5;		//!< Another character this far below the spot's origin still blocks it
	static const float BLOCK_ABOVE					= 1.8;		//!< and this far above (a standing character)
	static const string REASON_VEHICLE				= "Leave the vehicle first";

	// Retired on 2026-12-03. Keep the number free so site 8 keeps its entity names.
	static bool IsRemovedSite(int site)
	{
		return site == 7;
	}

	static bool IsRadiusSite(int site)
	{
		return site == 9;
	}

	static vector RiverRingPoint(vector hatch, int index)
	{
		float angle = Math.PI2 * index / RIVER_RING_COUNT;
		return hatch + Vector(Math.Cos(angle) * RIVER_RING_RADIUS, 0, Math.Sin(angle) * RIVER_RING_RADIUS);
	}

	static vector RingPoint(vector hatch, int index)
	{
		float angle = Math.PI2 * index / MAX_LANDINGS;
		return hatch + Vector(Math.Cos(angle) * 2.5, 0, Math.Sin(angle) * 2.5);
	}

	// Prison camp arrivals use marked spots first, then points within 4 m (2026-12-03).
	static bool HasRingFallback(int site)
	{
		return site == 2;
	}

	static vector FallbackRingPoint(vector hatch, int index)
	{
		float angle = Math.PI2 * index / FALLBACK_RING_COUNT;
		return hatch + Vector(Math.Cos(angle) * FALLBACK_RING_RADIUS, 0, Math.Sin(angle) * FALLBACK_RING_RADIUS);
	}

	static bool KeepFallbackPoint(vector hatch, vector point, array<vector> existing)
	{
		if (Math.AbsFloat(point[1] - hatch[1]) > 1.5)
			return false;

		foreach (vector other : existing)
		{
			other[1] = point[1];
			if (vector.DistanceSq(other, point) < 1)
				return false;
		}
		return true;
	}

	static bool ValidCoordinateList(int count, int index)
	{
		return count > 0 && count <= Math.Max(MAX_NAMED_LANDINGS, MAX_LANDINGS + FALLBACK_RING_COUNT) * 3 && count % 3 == 0 && index >= 0 && index < count / 3;
	}

	static bool IsInArrivalRing(vector hatch, vector point, float radius = ARRIVAL_RADIUS)
	{
		hatch[1] = point[1];
		float distanceSq = vector.DistanceSq(hatch, point);
		return distanceSq >= 1 && distanceSq <= radius * radius;
	}

	static bool IsValidRadiusSnap(vector hatch, vector raw, vector snapped, float radius = ARRIVAL_RADIUS)
	{
		// Limit the horizontal shift so two neighbouring points cannot snap together.
		raw[1] = snapped[1];
		return vector.DistanceSq(raw, snapped) <= 0.25 && IsInArrivalRing(hatch, snapped, radius);
	}

	static string LandingWarning(array<vector> points, int count = -1)
	{
		if (count < 0)
			count = points.Count();
		string warning;
		if (count < 3)
			warning = "fewer than 3 arrival points";

		for (int i = 0; i < count; i++)
		{
			for (int j = i + 1; j < count; j++)
			{
				if (vector.DistanceSq(points[i], points[j]) >= 1)
					continue;

				if (!warning.IsEmpty())
					warning += "; ";
				return warning + "arrival points less than 1 m apart";
			}
		}

		return warning;
	}

	//------------------------------------------------------------------------------------------------
	static string ObjectName(int site)
	{
		return string.Format("utr_tun_%1", site);
	}

	static string ObjectNameB(int site)
	{
		return ObjectName(site) + "_b";
	}

	//------------------------------------------------------------------------------------------------
	static string LandingName(int site, int landing)
	{
		return string.Format("utr_tun_%1_land_%2", site, landing);
	}

	//------------------------------------------------------------------------------------------------
	static string ExitName(int site, int exitNumber)
	{
		return string.Format("utr_tun_%1_exit_%2", site, exitNumber);
	}

	//------------------------------------------------------------------------------------------------
	//! \return Site number 1 to MAX_SITES of the object with this entity name, or -1
	static int SiteOfObject(string entityName)
	{
		for (int site = 1; site <= MAX_SITES; site++)
		{
			if (IsRemovedSite(site))
				continue;

			if (entityName == ObjectName(site) || entityName == ObjectNameB(site))
				return site;
		}

		return -1;
	}

	//------------------------------------------------------------------------------------------------
	//! Who sees and uses the tunnel actions
	//! \param[in] userFaction Faction key of the user's character
	//! \param[in] defendingSide The Cache Hunt defending side (VC)
	//! \param[in] roundLive True once safe start is over
	static bool ShouldShow(FactionKey userFaction, FactionKey defendingSide, bool roundLive)
	{
		if (!roundLive || defendingSide.IsEmpty())
			return false;

		return userFaction == defendingSide;
	}

	//------------------------------------------------------------------------------------------------
	static string DefaultLabel(int site)
	{
		switch (site)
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

		return string.Format("Site %1", site);
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] site Site number
	//! \param[in] labels The manager's label list (entry n-1 is site n); an empty entry or a short list uses the default
	static string GetLabel(int site, array<string> labels)
	{
		if (labels && site >= 1 && site <= labels.Count() && !labels[site - 1].IsEmpty())
			return labels[site - 1];

		return DefaultLabel(site);
	}

	static string ActionLabel(int site, array<string> labels)
	{
		if (site < 1)
			return "Travel";

		return "Travel to " + GetLabel(site, labels);
	}

	//------------------------------------------------------------------------------------------------
	//! Destination sites an object offers, in site order.
	//! A site that has no object offers nothing (it is a destination only).
	static array<int> GetDestinations(notnull UTR_TunnelNetwork network, int ownerSite)
	{
		array<int> destinations = {};

		UTR_TunnelSite owner = network.FindSite(ownerSite);
		if (!owner || !owner.HasDeparture())
			return destinations;

		foreach (UTR_TunnelSite site : network.m_aSites)
		{
			if (site.m_iNumber != ownerSite && site.IsDestination())
				destinations.Insert(site.m_iNumber);
		}

		return destinations;
	}

	//------------------------------------------------------------------------------------------------
	//! \return The site number the given action slot goes to, or -1 when the slot is unused
	static int GetSlotDestination(notnull UTR_TunnelNetwork network, int ownerSite, int slot)
	{
		array<int> destinations = GetDestinations(network, ownerSite);
		if (slot < 1 || slot > destinations.Count())
			return -1;

		return destinations[slot - 1];
	}

	//------------------------------------------------------------------------------------------------
	//! \return True when a character standing at "other" blocks a landing spot at "spot" (both are feet positions)
	static bool IsBlocking(vector spot, vector other)
	{
		float dx = other[0] - spot[0];
		float dz = other[2] - spot[2];
		if (dx * dx + dz * dz > BLOCK_RADIUS * BLOCK_RADIUS)
			return false;

		float dy = other[1] - spot[1];
		return dy >= -BLOCK_BELOW && dy <= BLOCK_ABOVE;
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] blocked One flag per landing spot, in order
	//! \return Index of the first free landing spot, or -1 when all are blocked
	static int FirstFree(notnull array<bool> blocked)
	{
		foreach (int i, bool isBlocked : blocked)
		{
			if (!isBlocked)
				return i;
		}

		return -1;
	}

	//------------------------------------------------------------------------------------------------
	//! Where the fall guard sends a player. First rescue: the next free landing spot after the
	//! current one (wrapping round). Any later rescue, or no free spot: the exit.
	//! \param[in] spotCount Landing spots of the site
	//! \param[in] currentIndex Landing spot the player was sent to (0-based)
	//! \param[in] blocked One flag per landing spot
	//! \param[in] rescuesDone Rescues already done for this trip
	//! \return A 0-based landing index, or RESCUE_EXIT
	static int ChooseRescue(int spotCount, int currentIndex, notnull array<bool> blocked, int rescuesDone)
	{
		if (rescuesDone > 0 || spotCount < 2 || blocked.Count() != spotCount)
			return RESCUE_EXIT;

		for (int step = 1; step < spotCount; step++)
		{
			int index = (currentIndex + step) % spotCount;
			if (!blocked[index])
				return index;
		}

		return RESCUE_EXIT;
	}

	//------------------------------------------------------------------------------------------------
	//! \return True when the guard must move the player
	static bool NeedsRescue(float targetY, float currentY, bool falling, bool onAnotherCharacter)
	{
		return onAnotherCharacter || falling || targetY - currentY > FALL_TOLERANCE;
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] hasShared A shared network was built before
	//! \param[in] sameWorld The world it was built for is still the loaded world
	//! \return True when the shared network must be built again
	static bool NeedsRebuild(bool hasShared, bool sameWorld)
	{
		return !hasShared || !sameWorld;
	}
}

//------------------------------------------------------------------------------------
//! The tunnel network read from the named entities
class UTR_TunnelNetwork
{
	protected static ref UTR_TunnelNetwork s_Shared;
	protected static World s_SharedWorld;	//!< World the shared network was built for (a plain pointer, so it can match a later world at the same address; ClearShared drops it at game start)

	ref array<ref UTR_TunnelSite> m_aSites = {};	//!< Sites that have an object, a landing spot or an exit, ascending
	ref array<string> m_aMissingNames = {};			//!< Names that break a site (one warning in game)

	//------------------------------------------------------------------------------------------------
	//! \return The site with this number, or null
	UTR_TunnelSite FindSite(int number)
	{
		foreach (UTR_TunnelSite site : m_aSites)
		{
			if (site.m_iNumber == number)
				return site;
		}

		return null;
	}

	//------------------------------------------------------------------------------------------------
	//! Reads sites 1 to MAX_SITES. A missing name never stops the rest.
	static void Build(notnull UTR_TunnelSpotSource source, notnull UTR_TunnelNetwork network)
	{
		for (int number = 1; number <= UTR_TunnelRules.MAX_SITES; number++)
		{
			if (UTR_TunnelRules.IsRemovedSite(number))
				continue;

			UTR_TunnelSite site = new UTR_TunnelSite();
			site.m_iNumber = number;

			vector position;
			float yaw;
			site.m_bHasObject = source.Find(UTR_TunnelRules.ObjectName(number), position, yaw);
			site.m_vObjectPosition = position;
			float hatchYaw = yaw;
			vector positionB;
			float yawB;
			site.m_bHasObjectB = source.Find(UTR_TunnelRules.ObjectNameB(number), positionB, yawB);
			site.m_vObjectPositionB = positionB;

			if (UTR_TunnelRules.IsRadiusSite(number))
			{
				if (!site.HasDeparture())
					continue;

				if (site.m_bHasObject)
				{
					source.BuildRadiusLandings(position, site.m_aLandings);
					foreach (vector point : site.m_aLandings)
					{
						float landingYaw = hatchYaw;
						if (point != position)
							landingYaw = Math.Atan2(point[0] - position[0], point[2] - position[2]) * Math.RAD2DEG;
						site.m_aLandingYaws.Insert(landingYaw);
					}
				}
				network.m_aSites.Insert(site);
				continue;
			}

			int highestFound = 0;
			array<int> missing = {};
			for (int landing = 1; landing <= UTR_TunnelRules.MAX_NAMED_LANDINGS; landing++)
			{
				if (source.Find(UTR_TunnelRules.LandingName(number, landing), position, yaw))
				{
					site.m_aLandings.Insert(position);
					site.m_aLandingYaws.Insert(yaw);
					highestFound = landing;
					if (landing == 1)
						site.m_bHasLanding1 = true;
				}
				else
				{
					missing.Insert(landing);
				}
			}

			site.m_iNamedLandings = site.m_aLandings.Count();
			if (site.m_bHasObject && site.m_bHasLanding1 && UTR_TunnelRules.HasRingFallback(number))
			{
				for (int ring = 0; ring < UTR_TunnelRules.FALLBACK_RING_COUNT; ring++)
				{
					vector candidate;
					if (source.FindFallbackPoint(site.m_vObjectPosition, ring, candidate) && UTR_TunnelRules.KeepFallbackPoint(site.m_vObjectPosition, candidate, site.m_aLandings))
					{
						site.m_aLandings.Insert(candidate);
						site.m_aLandingYaws.Insert(hatchYaw);
					}
				}
			}

			site.m_bHasExit = source.Find(UTR_TunnelRules.ExitName(number, 1), position, yaw);
			if (site.m_bHasExit)
			{
				site.m_vExit = position;
				site.m_fExitYaw = yaw;
			}

			if (!site.HasDeparture() && highestFound == 0 && !site.m_bHasExit)
				continue;

			network.m_aSites.Insert(site);

			// Landing spots that were read but cannot be used, or a hole in the numbering
			foreach (int missingLanding : missing)
			{
				if (missingLanding < highestFound || missingLanding == 1)
					network.m_aMissingNames.Insert(UTR_TunnelRules.LandingName(number, missingLanding));
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Drops the shared network so the next GetShared builds it again. The mission's game mode
	//! manager calls this at game start, because the World pointer kept beside the network does
	//! not tell a new world at the same address from the old one.
	static void ClearShared()
	{
		s_Shared = null;
		s_SharedWorld = null;
	}

	//------------------------------------------------------------------------------------------------
	//! The network of the loaded world, built on first use and again when the world changes
	//! (a new Workbench play session keeps static data). One warning lists every missing name.
	static UTR_TunnelNetwork GetShared()
	{
		World world = GetGame().GetWorld();
		if (!world)
			return null;

		if (!UTR_TunnelRules.NeedsRebuild(s_Shared != null, s_SharedWorld == world))
			return s_Shared;

		UTR_TunnelNetwork network = new UTR_TunnelNetwork();
		Build(new UTR_TunnelWorldSpots(), network);
		s_Shared = network;
		s_SharedWorld = world;

		if (Replication.IsServer())
		{
			foreach (UTR_TunnelSite site : network.m_aSites)
			{
				if (!site.IsDestination() || UTR_TunnelRules.IsRadiusSite(site.m_iNumber))
					continue;

				string warning = UTR_TunnelRules.LandingWarning(site.m_aLandings, site.m_iNamedLandings);
				if (!warning.IsEmpty())
					Print(string.Format("[UTR_Travel] Site %1: %2.", site.m_iNumber, warning), LogLevel.WARNING);
			}
		}

		if (!network.m_aMissingNames.IsEmpty())
		{
			string joined;
			foreach (int i, string missingName : network.m_aMissingNames)
			{
				if (i > 0)
					joined += ", ";
				joined += missingName;
			}

			Print("[UTR_Tunnel] Tunnel network is missing: " + joined, LogLevel.WARNING);
		}

		if (network.m_aSites.IsEmpty())
			Print("[UTR_Tunnel] No tunnel site found (utr_tun_<n>, utr_tun_<n>_land_1).", LogLevel.WARNING);

		return network;
	}
}

//------------------------------------------------------------------------------------
//! Finds out whether another living character stands on a landing spot
class UTR_TunnelCharacterProbe
{
	protected IEntity m_Ignore;
	protected vector m_vSpot;
	protected bool m_bBlocked;

	//------------------------------------------------------------------------------------------------
	//! Callback of the sphere query. Returns true to carry on, false to stop.
	bool OnEntity(IEntity entity)
	{
		if (!entity || entity == m_Ignore)
			return true;

		ChimeraCharacter character = ChimeraCharacter.Cast(entity);
		if (!character)
			return true;

		CharacterControllerComponent controller = character.GetCharacterController();
		if (!controller || controller.IsDead())
			return true;

		if (UTR_TunnelRules.IsBlocking(m_vSpot, entity.GetOrigin()))
		{
			m_bBlocked = true;
			return false;
		}

		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] spot Feet position to check
	//! \param[in] ignore The player's own character
	//! \return True when another living character is on the spot (as far as this client can see)
	static bool IsSpotBlocked(vector spot, IEntity ignore)
	{
		BaseWorld world = GetGame().GetWorld();
		if (!world)
			return false;

		UTR_TunnelCharacterProbe probe = new UTR_TunnelCharacterProbe();
		probe.m_Ignore = ignore;
		probe.m_vSpot = spot;

		vector centre = spot;
		centre[1] = centre[1] + 0.9;
		world.QueryEntitiesBySphere(centre, 1.5, probe.OnEntity, null);
		return probe.m_bBlocked;
	}

	//------------------------------------------------------------------------------------------------
	//! \return One flag per landing spot of the site, true where another character stands
	static array<bool> GetBlockedFlags(notnull UTR_TunnelSite site, IEntity ignore)
	{
		array<bool> blocked = {};
		foreach (vector landing : site.m_aLandings)
		{
			blocked.Insert(IsSpotBlocked(landing, ignore));
		}

		return blocked;
	}
}

//------------------------------------------------------------------------------------
//! Moves the local player to an exact spot
class UTR_TunnelMover
{
	//------------------------------------------------------------------------------------------------
	//! \return True when the local character was moved
	static bool MoveLocalPlayer(vector position, float yaw)
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(SCR_PlayerController.GetLocalControlledEntity());
		if (!character)
			return false;

		vector transform[4];
		character.GetWorldTransform(transform);

		vector rotation[3];
		Math3D.AnglesToMatrix(Vector(yaw, 0, 0), rotation);
		transform[0] = rotation[0];
		transform[1] = rotation[1];
		transform[2] = rotation[2];
		transform[3] = position;

		character.Teleport(transform);

		Physics physics = character.GetPhysics();
		if (physics)
		{
			physics.SetVelocity(vector.Zero);
			physics.SetAngularVelocity(vector.Zero);
		}

		return true;
	}
}

//------------------------------------------------------------------------------------
//! Checks the local player once after a tunnel arrival for falls or shared spots.
class UTR_TunnelArrivalGuard
{
	protected static ref UTR_TunnelArrivalGuard s_Active;

	protected int m_iSite;
	protected int m_iSpot;			//!< Landing index the player is on, -1 at the exit
	protected vector m_vTarget;		//!< Where the player should be standing
	protected IEntity m_Character;
	protected ref array<vector> m_aRadiusLandings;

	//------------------------------------------------------------------------------------------------
	//! Starts watching a player who just landed on landing spot "spotIndex" of the site. A new trip
	//! replaces the watch of an earlier one.
	static void Begin(int site, int spotIndex, array<vector> radiusLandings = null)
	{
		array<vector> landings = radiusLandings;
		if (!radiusLandings)
		{
			UTR_TunnelNetwork network = UTR_TunnelNetwork.GetShared();
			if (!network)
				return;

			UTR_TunnelSite siteData = network.FindSite(site);
			if (!siteData)
				return;
			landings = siteData.m_aLandings;
		}
		if (spotIndex < 0 || spotIndex >= landings.Count())
			return;

		if (s_Active)
			GetGame().GetCallqueue().Remove(s_Active.OnStage);

		UTR_TunnelArrivalGuard guard = new UTR_TunnelArrivalGuard();
		guard.m_iSite = site;
		guard.m_iSpot = spotIndex;
		guard.m_vTarget = landings[spotIndex];
		guard.m_Character = SCR_PlayerController.GetLocalControlledEntity();
		guard.m_aRadiusLandings = radiusLandings;
		s_Active = guard;

		GetGame().GetCallqueue().CallLater(guard.OnStage, UTR_TunnelRules.GUARD_STAGE_1_MS);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnStage()
	{
		if (s_Active != this)
			return;

		CheckArrival();
		s_Active = null;
	}

	protected void CheckArrival()
	{
		IEntity player = SCR_PlayerController.GetLocalControlledEntity();
		ChimeraCharacter character = ChimeraCharacter.Cast(player);
		if (!character || player != m_Character)
			return;

		CharacterControllerComponent controller = character.GetCharacterController();
		if (!controller || controller.IsDead())
			return;

		vector position = player.GetOrigin();
		bool onAnotherCharacter = UTR_TunnelCharacterProbe.IsSpotBlocked(position, player);
		if (m_aRadiusLandings)
		{
			if (!onAnotherCharacter || vector.DistanceSq(position, m_vTarget) > UTR_TravelRules.ARRIVAL_DISTANCE_SQ)
				return;

			for (int step = 1; step < m_aRadiusLandings.Count(); step++)
			{
				int next = (m_iSpot + step) % m_aRadiusLandings.Count();
				vector candidate = m_aRadiusLandings[next];
				if (!UTR_TunnelCharacterProbe.IsSpotBlocked(candidate, player))
				{
					UTR_TunnelMover.MoveLocalPlayer(candidate, player.GetYawPitchRoll()[0]);
					return;
				}
			}
			return;
		}

		UTR_TunnelNetwork network = UTR_TunnelNetwork.GetShared();
		if (!network)
			return;

		UTR_TunnelSite site = network.FindSite(m_iSite);
		if (!site)
			return;

		bool falling = controller.IsFalling();
		if (!UTR_TunnelRules.NeedsRescue(m_vTarget[1], position[1], falling, onAnotherCharacter))
			return;

		array<bool> blocked = UTR_TunnelCharacterProbe.GetBlockedFlags(site, player);
		int choice = UTR_TunnelRules.ChooseRescue(site.m_aLandings.Count(), m_iSpot, blocked, 0);

		vector targetPosition;
		float targetYaw;
		if (choice >= 0)
		{
			targetPosition = site.m_aLandings[choice];
			targetYaw = site.m_aLandingYaws[choice];
			m_iSpot = choice;
		}
		else if (site.m_bHasExit)
		{
			targetPosition = site.m_vExit;
			targetYaw = site.m_fExitYaw;
			m_iSpot = -1;
		}
		else
		{
			targetPosition = site.m_aLandings[0];
			targetYaw = site.m_aLandingYaws[0];
			m_iSpot = 0;
		}

		Print(string.Format("[UTR_Tunnel] Arrival check: player at y %1, spot y %2, falling %3, shared %4; moved to site %5 spot %6.",
			position[1], m_vTarget[1], falling, onAnotherCharacter, m_iSite, m_iSpot), LogLevel.WARNING);

		UTR_TunnelMover.MoveLocalPlayer(targetPosition, targetYaw);
	}
}

//------------------------------------------------------------------------------------
//! Slot k goes to the k-th other destination, in site order.
class UTR_TunnelAction : CRF_TeleportPlayerAction
{
	[Attribute("1", UIWidgets.Slider, "The k-th other destination, in site order. Unused slots are hidden.", params: "1 9 1", category: "UTR Tunnel")]
	int m_iSlot;

	//------------------------------------------------------------------------------------------------
	//! Read at use time: the owner's name may not be set when the action initialises
	//! \return Site number of the object carrying this action, or -1
	protected int GetOwnerSite()
	{
		IEntity owner = GetOwner();
		if (!owner)
			return -1;

		return UTR_TunnelRules.SiteOfObject(owner.GetName());
	}

	//------------------------------------------------------------------------------------------------
	//! \return The site this slot goes to, or -1
	protected int GetDestinationSite()
	{
		int ownerSite = GetOwnerSite();
		if (ownerSite < 0)
			return -1;

		UTR_TunnelNetwork network = UTR_TunnelNetwork.GetShared();
		if (!network)
			return -1;

		return UTR_TunnelRules.GetSlotDestination(network, ownerSite, m_iSlot);
	}

	//------------------------------------------------------------------------------------------------
	static bool IsRoundLive()
	{
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		COA_SafestartManager safestartManager = COA_SafestartManager.GetInstance();
		return gamemode && gamemode.m_GamemodeState == COA_EGamemodeState.GAME && (!safestartManager || (safestartManager.IsRoundLive() && !safestartManager.GetSafestartStatus()));
	}

	//------------------------------------------------------------------------------------------------
	//! \return True when this player is a defender and the round is live
	protected static bool MayUse(IEntity user)
	{
		CRF_CacheHuntGamemodeManager manager = CRF_CacheHuntGamemodeManager.GetInstance();
		if (!manager)
			return false;

		return UTR_TunnelRules.ShouldShow(CRF_CacheHuntGamemodeManager.GetEntityFactionKey(user), manager.m_DefendingSide, IsRoundLive());
	}

	//------------------------------------------------------------------------------------------------
	static array<string> GetLabelList()
	{
		CRF_UpTheRiverGamemodeManager manager = CRF_UpTheRiverGamemodeManager.Cast(CRF_CacheHuntGamemodeManager.GetInstance());
		if (manager)
			return manager.m_aTunnelSiteLabels;

		return null;
	}

	//------------------------------------------------------------------------------------------------
	static bool IsInVehicle(IEntity user)
	{
		if (!user)
			return false;

		CompartmentAccessComponent access = CompartmentAccessComponent.Cast(user.FindComponent(CompartmentAccessComponent));
		return access && access.IsInCompartment();
	}

	//------------------------------------------------------------------------------------------------
	override bool GetActionNameScript(out string outName)
	{
		outName = UTR_TunnelRules.ActionLabel(GetDestinationSite(), GetLabelList());
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBeShownScript(IEntity user)
	{
		if (!GetGame().InPlayMode() || !MayUse(user))
			return false;

		return GetDestinationSite() > 0;
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBePerformedScript(IEntity user)
	{
		return MayUse(user) && GetDestinationSite() > 0;
	}

	//------------------------------------------------------------------------------------------------
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		SCR_PlayerController controller = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		if (controller && pUserEntity && pUserEntity == controller.GetControlledEntity())
			controller.UTR_RequestTravel(GetOwnerSite(), m_iSlot);
	}
}
