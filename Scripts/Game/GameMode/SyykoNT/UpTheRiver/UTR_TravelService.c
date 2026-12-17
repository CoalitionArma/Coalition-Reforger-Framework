enum UTR_TravelClaimState
{
	KEEP,
	ARRIVED,
	RELEASE,
	NO_ARRIVAL
}

class UTR_TravelRules
{
	static const int COUNTDOWN_MS = 5000;
	static const int WAIT_MS = 20000;
	static const int STAGGER_MS = 2000;
	static const int CLAIM_MS = 5000;
	static const float ARRIVAL_DISTANCE_SQ = 2.25;
	static const float ARRIVAL_SWEEP_M = 7.5;
	static const int QUEUE_WAIT = -1;
	static const int QUEUE_EXPIRED = -2;
	static const int RESCUE_LAST_SAFE = -3;
	static const int RESCUE_DROP = 0;
	static const int RESCUE_DEFER = 1;
	static const int RESCUE_IGNORE = 2;
	static const int RESCUE_CANCEL_THEN_START = 3;
	static const int RESCUE_START = 4;
	static const float SAFE_CLAIM_RADIUS = 1.0;

	static bool MovedTooFar(vector start, vector current)
	{
		return vector.DistanceSq(start, current) > 4;
	}

	// Returns 1 for A, 2 for B, or 0 when neither exists. Ties keep A.
	static int PickOrigin(bool hasA, float distanceSqA, bool hasB, float distanceSqB)
	{
		if (hasB && (!hasA || distanceSqB < distanceSqA))
			return 2;
		if (hasA)
			return 1;
		return 0;
	}

	static bool MatchesTrip(int openId, int incomingId)
	{
		return openId > 0 && openId == incomingId;
	}

	static int DirectClaim(int waitingCount, array<bool> blocked)
	{
		if (waitingCount > 0)
			return -1;
		return UTR_TunnelRules.FirstFree(blocked);
	}

	static int RescueInsertIndex(array<bool> waitingIsRescue)
	{
		foreach (int index, bool rescue : waitingIsRescue)
		{
			if (!rescue)
				return index;
		}
		return waitingIsRescue.Count();
	}

	static int RescueTarget(bool lastSafeFree, int earlierRescues, array<bool> blocked)
	{
		if (lastSafeFree)
			return RESCUE_LAST_SAFE;
		return DirectClaim(earlierRescues, blocked);
	}

	static int RescueRequestAction(bool usable, bool inVehicle, bool hasOpenRescue, bool hasOpenOrdinary)
	{
		if (!usable)
			return RESCUE_DROP;
		if (inVehicle)
			return RESCUE_DEFER;
		if (hasOpenRescue)
			return RESCUE_IGNORE;
		if (hasOpenOrdinary)
			return RESCUE_CANCEL_THEN_START;
		return RESCUE_START;
	}

	static bool NearSpot(vector p, array<vector> spots, float radius)
	{
		foreach (vector spot : spots)
		{
			if (UTR_FallRules.WithinFlatRadius(p, spot, radius))
				return true;
		}
		return false;
	}

	static void MarkSafeClaimBlocked(vector safeSpot, array<vector> landings, array<bool> blocked)
	{
		if (blocked.IsEmpty())
			return;

		array<vector> spots = {safeSpot};
		for (int i = 0; i < blocked.Count(); i++)
		{
			if (NearSpot(landings[i], spots, SAFE_CLAIM_RADIUS))
				blocked[i] = true;
		}
	}

	static void PlanQueue(array<bool> blocked, array<int> elapsedMs, array<int> assignments, array<bool> waitingIsRescue = null, array<bool> held = null)
	{
		int index = UTR_TunnelRules.FirstFree(blocked);
		foreach (int slot, int elapsed : elapsedMs)
		{
			if (held && held[slot])
				assignments.Insert(QUEUE_WAIT);
			else if (index >= 0)
			{
				blocked[index] = true;
				assignments.Insert(index);
				index = UTR_TunnelRules.FirstFree(blocked);
			}
			else if (elapsed >= WAIT_MS && (!waitingIsRescue || !waitingIsRescue[slot]))
				assignments.Insert(QUEUE_EXPIRED);
			else
				assignments.Insert(QUEUE_WAIT);
		}
	}

	static UTR_TravelClaimState LastSafeStep(int elapsedMs)
	{
		if (elapsedMs >= CLAIM_MS)
			return UTR_TravelClaimState.NO_ARRIVAL;
		return UTR_TravelClaimState.KEEP;
	}

	static bool MatchesArrival(vector position, vector landing, vector moveOrigin)
	{
		if (UTR_FallRules.WithinFlatRadius(moveOrigin, landing, 1.5))
			return vector.DistanceSq(position, landing) <= ARRIVAL_DISTANCE_SQ;

		if (UTR_FallRules.WithinFlatRadius(position, landing, 1.5))
			return true;

		return UTR_FallRules.WithinFlatRadius(position, landing, ARRIVAL_SWEEP_M)
			&& !UTR_FallRules.WithinFlatRadius(moveOrigin, landing, ARRIVAL_SWEEP_M);
	}

	static UTR_TravelClaimState ClaimStep(bool arrived, vector position, vector landing, vector moveOrigin, int elapsedMs)
	{
		if (arrived)
		{
			if (vector.DistanceSq(position, landing) > ARRIVAL_DISTANCE_SQ || elapsedMs >= CLAIM_MS)
				return UTR_TravelClaimState.RELEASE;
		}
		else
		{
			if (elapsedMs <= CLAIM_MS && MatchesArrival(position, landing, moveOrigin))
				return UTR_TravelClaimState.ARRIVED;
			if (elapsedMs >= CLAIM_MS)
				return UTR_TravelClaimState.NO_ARRIVAL;
		}
		return UTR_TravelClaimState.KEEP;
	}

	static bool CanClaim(bool claimed, bool occupied, bool sentBefore, int sinceMoveMs)
	{
		return !claimed && !occupied && (!sentBefore || sinceMoveMs >= STAGGER_MS);
	}

	static string CharacterRefusal(IEntity entity)
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(entity);
		if (!character)
			return "You must have a living character to travel";

		CharacterControllerComponent controller = character.GetCharacterController();
		if (!controller || controller.IsDead())
			return "You must be alive to travel";
		if (controller.IsUnconscious())
			return "You are unable to travel when unconscious";
		if (UTR_TunnelAction.IsInVehicle(entity))
			return UTR_TunnelRules.REASON_VEHICLE;

		return "";
	}
}

class UTR_TravelPoint
{
	int m_iClaim;
	bool m_bSent;
	int m_iLastMoveMs;
}

class UTR_TravelDestination
{
	UTR_TravelService m_Service;
	UTR_TunnelSite m_Site;
	ref array<ref UTR_TravelPoint> m_aPoints = {};
	ref array<int> m_aWaiting = {};
	ref map<int, vector> m_mSafeClaims = new map<int, vector>();

	bool HasWaiting()
	{
		return !m_aWaiting.IsEmpty();
	}

	void Enqueue(int playerId)
	{
		m_aWaiting.Insert(playerId);
	}

	void RemoveWaiting(int playerId)
	{
		int index = m_aWaiting.Find(playerId);
		if (index >= 0)
			m_aWaiting.RemoveOrdered(index);
	}

	void Tick()
	{
		m_Service.ServeQueue(this);
	}

	void ReadSafeClaims(array<vector> spots, int exceptTripId = 0)
	{
		foreach (int tripId, vector spot : m_mSafeClaims)
		{
			if (tripId != exceptTripId)
				spots.Insert(spot);
		}
	}

	// A queue tick probes each eligible point once, even if it serves several players.
	void ReadBlocked(int now, array<bool> blocked)
	{
		array<vector> safeClaims = {};
		ReadSafeClaims(safeClaims);
		foreach (int index, UTR_TravelPoint point : m_aPoints)
		{
			bool unavailable = !UTR_TravelRules.CanClaim(point.m_iClaim != 0, false, point.m_bSent, now - point.m_iLastMoveMs);
			vector landing = m_Site.m_aLandings[index];
			blocked.Insert(unavailable || UTR_TravelRules.NearSpot(landing, safeClaims, UTR_TravelRules.SAFE_CLAIM_RADIUS) || UTR_LandingOccupancy.IsSpotBlocked(landing, null));
		}
	}
}

class UTR_TravelTrip
{
	UTR_TravelService m_Service;
	UTR_TravelDestination m_Destination;
	SCR_PlayerController m_Controller;
	IEntity m_Character;
	IEntity m_Origin;
	vector m_vStart;
	int m_iId;
	int m_iPlayerId;
	int m_iSource;
	int m_iSlot;
	string m_sLabel;
	int m_iStartMs;
	int m_iQueuedMs;
	int m_iClaimIndex = -1;
	int m_iMoveMs;
	vector m_vMoveOrigin;
	int m_iArrivalMs;
	bool m_bArrived;
	bool m_bRescue;
	bool m_bHasSafe;
	vector m_vSafe;
	int m_iSafeMs;

	void Due()
	{
		m_Service.Dispatch(this);
	}

	void CheckClaim()
	{
		m_Service.CheckClaim(this);
	}
}

class UTR_TravelRescueSink : UTR_FallRescueSink
{
	UTR_TravelService m_Service;

	override void RequestRescue(int playerId, int site, bool hasSafe, vector safe, int safeMs)
	{
		m_Service.RequestRescue(playerId, site, hasSafe, safe, safeMs);
	}

	override void CancelRescue(int playerId, bool recovered = false)
	{
		m_Service.CancelRescue(playerId, recovered);
	}

	override void ObserveLastSafe(int playerId, vector position)
	{
		m_Service.ObserveLastSafe(playerId, position);
	}
}

// Server only. The mission manager owns this service and stops it at round end.
class UTR_TravelService
{
	protected static int s_iLastTrip;
	protected ref UTR_TunnelNetwork m_Network;
	protected ref map<int, ref UTR_TravelDestination> m_mDestinations = new map<int, ref UTR_TravelDestination>();
	protected ref map<int, ref UTR_TravelTrip> m_mTrips = new map<int, ref UTR_TravelTrip>();
	protected ref map<int, ref UTR_TravelTrip> m_mArrivedClaims = new map<int, ref UTR_TravelTrip>();
	protected ref UTR_FallCatcher m_Catcher;

	void UTR_TravelService()
	{
		UTR_TravelRescueSink sink = new UTR_TravelRescueSink();
		sink.m_Service = this;
		m_Catcher = new UTR_FallCatcher(new UTR_FallWorldBodies(), sink);
		m_Network = UTR_TunnelNetwork.GetShared();
		if (!m_Network)
			return;

		foreach (UTR_TunnelSite site : m_Network.m_aSites)
		{
			if (!site.IsDestination() || site.m_aLandings.IsEmpty())
				continue;

			UTR_TravelDestination destination = new UTR_TravelDestination();
			destination.m_Service = this;
			destination.m_Site = site;
			foreach (vector landing : site.m_aLandings)
				destination.m_aPoints.Insert(new UTR_TravelPoint());

			m_mDestinations.Insert(site.m_iNumber, destination);
		}
	}

	protected bool IsConnected(int playerId, SCR_PlayerController controller)
	{
		PlayerManager players = GetGame().GetPlayerManager();
		return controller && players && players.IsPlayerConnected(playerId) && players.GetPlayerController(playerId) == controller;
	}

	protected string Eligibility(IEntity character)
	{
		if (!UTR_TunnelAction.IsTravelOpen())
			return "Travel is not available yet";

		string reason = UTR_TravelRules.CharacterRefusal(character);
		if (!reason.IsEmpty())
			return reason;

		CRF_CacheHuntGamemodeManager manager = CRF_CacheHuntGamemodeManager.GetInstance();
		if (!manager || !UTR_TunnelRules.ShouldShow(CRF_CacheHuntGamemodeManager.GetEntityFactionKey(character), manager.m_DefendingSide, true))
			return "Only the Viet Cong can travel through these tunnels";

		return "";
	}

	void Request(SCR_PlayerController controller, int source, int slot)
	{
		if (!controller)
			return;

		int playerId = controller.GetPlayerId();
		if (!IsConnected(playerId, controller))
		{
			controller.UTR_SendTravelNotice(0, false, "You disconnected");
			return;
		}

		IEntity character = controller.GetControlledEntity();
		string reason = Eligibility(character);
		int site = -1;
		if (m_Network)
			site = UTR_TunnelRules.GetSlotDestination(m_Network, source, slot);

		UTR_TravelDestination destination = m_mDestinations.Get(site);
		if (reason.IsEmpty() && !destination)
			reason = "That destination is unavailable";

		IEntity origin;
		if (reason.IsEmpty())
		{
			UTR_TravelTrip open = m_mTrips.Get(playerId);
			BaseWorld world = GetGame().GetWorld();
			IEntity originA = world.FindEntityByName(UTR_TunnelRules.ObjectName(source));
			IEntity originB = world.FindEntityByName(UTR_TunnelRules.ObjectNameB(source));
			vector start = character.GetOrigin();
			float distanceSqA = 0;
			float distanceSqB = 0;
			if (originA)
				distanceSqA = vector.DistanceSq(start, originA.GetOrigin());
			if (originB)
				distanceSqB = vector.DistanceSq(start, originB.GetOrigin());

			int pick = UTR_TravelRules.PickOrigin(originA != null, distanceSqA, originB != null, distanceSqB);
			if (pick == 1)
				origin = originA;
			else if (pick == 2)
				origin = originB;

			// Both action volumes are 2.5 m with an offset of at most 1 m.
			if (!origin || (pick == 1 && distanceSqA > 16) || (pick == 2 && distanceSqB > 16))
				reason = "Move closer to the travel point";
			else if (open && open.m_bRescue)
				reason = "Travel is not available right now";
			else if (open)
				reason = "You already have a trip in progress";
		}

		if (!reason.IsEmpty())
		{
			controller.UTR_SendTravelNotice(0, false, reason);
			return;
		}

		UTR_TravelTrip trip = new UTR_TravelTrip();
		s_iLastTrip++;
		trip.m_iId = s_iLastTrip;
		trip.m_iPlayerId = playerId;
		trip.m_Controller = controller;
		trip.m_Character = character;
		trip.m_Origin = origin;
		trip.m_vStart = character.GetOrigin();
		trip.m_iSource = source;
		trip.m_iSlot = slot;
		trip.m_Destination = destination;
		trip.m_Service = this;
		trip.m_sLabel = UTR_TunnelRules.GetLabel(site, UTR_TunnelAction.GetLabelList());
		trip.m_iStartMs = System.GetTickCount();
		m_mTrips.Insert(playerId, trip);
		GetGame().GetCallqueue().CallLater(trip.Due, UTR_TravelRules.COUNTDOWN_MS);
		controller.UTR_SendTravelStart(trip.m_iId, trip.m_sLabel, trip.m_vStart);
	}

	protected string TripBodyRefusal(UTR_TravelTrip trip)
	{
		if (!IsConnected(trip.m_iPlayerId, trip.m_Controller))
			return "You disconnected";
		if (!trip.m_Character || trip.m_Controller.GetControlledEntity() != trip.m_Character)
			return "Your character changed, try again";
		if (trip.m_bRescue && !IsLivingCharacter(trip.m_Character))
			return "Player died, travel cancelled";
		return "";
	}

	protected string TripRefusal(UTR_TravelTrip trip)
	{
		string reason = TripBodyRefusal(trip);
		if (!reason.IsEmpty())
			return reason;
		if (trip.m_bRescue)
		{
			if (UTR_TunnelAction.IsInVehicle(trip.m_Character))
				return UTR_TunnelRules.REASON_VEHICLE;
			return "";
		}

		reason = Eligibility(trip.m_Character);
		if (!reason.IsEmpty())
			return reason;
		if (UTR_TravelRules.MovedTooFar(trip.m_vStart, trip.m_Character.GetOrigin()))
			return "You moved too far, try again";
		UTR_TunnelSite site = trip.m_Destination.m_Site;
		if (!trip.m_Origin || UTR_TunnelRules.GetSlotDestination(m_Network, trip.m_iSource, trip.m_iSlot) != site.m_iNumber)
			return "That destination is unavailable";
		if (UTR_TunnelRules.IsRadiusSite(site.m_iNumber) && (site.m_aLandings.IsEmpty() || site.m_aLandings.Count() > UTR_TunnelRules.RIVER_RING_COUNT))
			return "That destination is unavailable";

		return "";
	}

	protected bool IsLivingCharacter(IEntity entity)
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(entity);
		if (!character)
			return false;

		CharacterControllerComponent controller = character.GetCharacterController();
		return controller && !controller.IsDead();
	}

	void RequestRescue(int playerId, int site, bool hasSafe, vector safe, int safeMs)
	{
		PlayerManager players = GetGame().GetPlayerManager();
		SCR_PlayerController controller;
		if (players)
			controller = SCR_PlayerController.Cast(players.GetPlayerController(playerId));
		IEntity character;
		if (controller)
			character = controller.GetControlledEntity();
		UTR_TravelDestination destination = m_mDestinations.Get(site);
		bool usable = destination && IsConnected(playerId, controller) && IsLivingCharacter(character);
		bool inVehicle = usable && UTR_TunnelAction.IsInVehicle(character);
		UTR_TravelTrip open = m_mTrips.Get(playerId);
		int action = UTR_TravelRules.RescueRequestAction(usable, inVehicle, open && open.m_bRescue, open && !open.m_bRescue);
		switch (action)
		{
			case UTR_TravelRules.RESCUE_DROP:
				m_Catcher.Untrack(playerId);
				return;
			case UTR_TravelRules.RESCUE_DEFER:
				m_Catcher.RescueDone(playerId);
				return;
			case UTR_TravelRules.RESCUE_IGNORE:
				return;
			case UTR_TravelRules.RESCUE_CANCEL_THEN_START:
				Finish(open, "Travel cancelled");
				break;
			case UTR_TravelRules.RESCUE_START:
				break;
		}

		UTR_TravelTrip trip = new UTR_TravelTrip();
		s_iLastTrip++;
		trip.m_iId = s_iLastTrip;
		trip.m_iPlayerId = playerId;
		trip.m_Controller = controller;
		trip.m_Character = character;
		trip.m_Destination = destination;
		trip.m_Service = this;
		trip.m_bRescue = true;
		trip.m_bHasSafe = hasSafe;
		trip.m_vSafe = safe;
		trip.m_iSafeMs = safeMs;
		m_mTrips.Insert(playerId, trip);

		string reason = TripRefusal(trip);
		if (!reason.IsEmpty())
		{
			Finish(trip, reason);
			return;
		}

		array<bool> waitingIsRescue = {};
		int i = 0;
		while (i < destination.m_aWaiting.Count())
		{
			int waitingId = destination.m_aWaiting[i];
			UTR_TravelTrip waitingTrip = m_mTrips.Get(waitingId);
			if (!waitingTrip)
			{
				RemoveWaiting(destination, waitingId);
				continue;
			}
			waitingIsRescue.Insert(waitingTrip.m_bRescue);
			i++;
		}

		int index = UTR_TravelRules.RescueInsertIndex(waitingIsRescue);
		int now = System.GetTickCount();
		array<bool> blocked = {};
		if (TryRescueMove(trip, now, blocked, index))
			return;

		trip.m_iQueuedMs = now;
		destination.m_aWaiting.InsertAt(playerId, index);
		if (waitingIsRescue.IsEmpty())
			GetGame().GetCallqueue().CallLater(destination.Tick, 1000, true);
	}

	protected bool TryRescueMove(UTR_TravelTrip trip, int now, array<bool> blocked, int earlierRescues = 0)
	{
		UTR_TravelDestination destination = trip.m_Destination;
		bool lastSafeFree = CanUseLastSafe(trip, now);
		if (!lastSafeFree && earlierRescues == 0 && blocked.IsEmpty())
			destination.ReadBlocked(now, blocked);

		int index = UTR_TravelRules.RescueTarget(lastSafeFree, earlierRescues, blocked);
		if (index == UTR_TravelRules.RESCUE_LAST_SAFE)
		{
			RemoveWaiting(destination, trip.m_iPlayerId);
			trip.m_iMoveMs = now;
			destination.m_mSafeClaims.Insert(trip.m_iId, trip.m_vSafe);
			// A prior head may already have populated the point snapshot for this queue tick.
			UTR_TravelRules.MarkSafeClaimBlocked(trip.m_vSafe, destination.m_Site.m_aLandings, blocked);
			m_Catcher.RescueSent(trip.m_iPlayerId, true);
			GetGame().GetCallqueue().CallLater(trip.CheckClaim, UTR_TravelRules.CLAIM_MS);
			vector angles = trip.m_Character.GetYawPitchRoll();
			trip.m_Controller.UTR_SendRescueMove(trip.m_iId, trip.m_vSafe, angles[0]);
			return true;
		}

		if (index < 0)
			return false;

		blocked[index] = true;
		RemoveWaiting(destination, trip.m_iPlayerId);
		Move(trip, index);
		return true;
	}

	protected bool CanUseLastSafe(UTR_TravelTrip trip, int now)
	{
		if (!UTR_FallRules.IsLastSafeFresh(trip.m_bHasSafe, now - trip.m_iSafeMs))
			return false;

		UTR_TravelDestination destination = trip.m_Destination;
		array<vector> reserved = {};
		destination.ReadSafeClaims(reserved, trip.m_iId);
		foreach (int index, UTR_TravelPoint point : destination.m_aPoints)
		{
			bool unavailable = !UTR_TravelRules.CanClaim(point.m_iClaim != 0, false, point.m_bSent, now - point.m_iLastMoveMs);
			if (unavailable)
				reserved.Insert(destination.m_Site.m_aLandings[index]);
		}
		return !UTR_TravelRules.NearSpot(trip.m_vSafe, reserved, UTR_TravelRules.SAFE_CLAIM_RADIUS) && !UTR_LandingOccupancy.IsSpotBlocked(trip.m_vSafe, trip.m_Character);
	}

	void CancelRescue(int playerId, bool recovered = false)
	{
		UTR_TravelTrip trip = m_mTrips.Get(playerId);
		if (!trip || !trip.m_bRescue)
			return;

		Finish(trip, "");
	}

	void ObserveLastSafe(int playerId, vector position)
	{
		UTR_TravelTrip trip = m_mTrips.Get(playerId);
		if (!trip || !trip.m_bRescue || trip.m_iClaimIndex >= 0)
			return;

		Finish(trip, "");
	}


	void Dispatch(UTR_TravelTrip trip)
	{
		int now = System.GetTickCount();
		int remaining = UTR_TravelRules.COUNTDOWN_MS - (now - trip.m_iStartMs);
		if (remaining > 0)
		{
			GetGame().GetCallqueue().CallLater(trip.Due, remaining);
			return;
		}

		string reason = TripRefusal(trip);
		if (!reason.IsEmpty())
		{
			Finish(trip, reason);
			return;
		}

		UTR_TravelDestination destination = trip.m_Destination;
		int waitingCount = destination.m_aWaiting.Count();
		array<bool> blocked = {};
		if (waitingCount == 0)
			destination.ReadBlocked(now, blocked);

		int index = UTR_TravelRules.DirectClaim(waitingCount, blocked);
		if (index >= 0)
		{
			Move(trip, index);
			return;
		}

		trip.m_iQueuedMs = now;
		destination.Enqueue(trip.m_iPlayerId);
		if (waitingCount == 0)
			GetGame().GetCallqueue().CallLater(destination.Tick, 1000, true);
		trip.m_Controller.UTR_SendTravelNotice(trip.m_iId, true, string.Format("Your destination is crowded. Waiting for room at %1 before traveling.", trip.m_sLabel));
	}

	void ServeQueue(UTR_TravelDestination destination)
	{
		int now = System.GetTickCount();
		array<int> elapsedMs = {};
		array<bool> waitingIsRescue = {};
		array<bool> held = {};
		array<bool> blocked = {};
		bool anyReady = false;
		int i = 0;
		while (i < destination.m_aWaiting.Count())
		{
			UTR_TravelTrip trip = m_mTrips.Get(destination.m_aWaiting[i]);
			if (!trip)
			{
				RemoveWaiting(destination, destination.m_aWaiting[i]);
				continue;
			}
			string reason;
			if (trip.m_bRescue)
				reason = TripBodyRefusal(trip);
			else
				reason = TripRefusal(trip);
			if (!reason.IsEmpty())
			{
				Finish(trip, reason);
				continue;
			}
			bool hold = trip.m_bRescue && UTR_TunnelAction.IsInVehicle(trip.m_Character);
			// Only the head retries last safe within SAFE_MAX_AGE_MS; others already tried on request and wait for a point.
			if (i == 0 && trip.m_bRescue && !hold && TryRescueMove(trip, now, blocked))
				continue;

			elapsedMs.Insert(now - trip.m_iQueuedMs);
			waitingIsRescue.Insert(trip.m_bRescue);
			held.Insert(hold);
			anyReady = anyReady || !hold;
			i++;
		}

		if (!anyReady)
			return;

		if (blocked.IsEmpty())
			destination.ReadBlocked(now, blocked);
		array<int> assignments = {};
		UTR_TravelRules.PlanQueue(blocked, elapsedMs, assignments, waitingIsRescue, held);
		i = 0;
		foreach (int index : assignments)
		{
			if (index == UTR_TravelRules.QUEUE_WAIT)
			{
				i++;
				continue;
			}

			UTR_TravelTrip waitingTrip = m_mTrips.Get(destination.m_aWaiting[i]);
			if (index >= 0)
			{
				RemoveWaiting(destination, waitingTrip.m_iPlayerId);
				Move(waitingTrip, index);
			}
			else
				Finish(waitingTrip, waitingTrip.m_sLabel + " is full, try again");
		}
	}

	protected void RemoveWaiting(UTR_TravelDestination destination, int playerId)
	{
		if (!destination.HasWaiting())
			return;

		destination.RemoveWaiting(playerId);
		if (!destination.HasWaiting())
			GetGame().GetCallqueue().Remove(destination.Tick);
	}

	protected void Move(UTR_TravelTrip trip, int index)
	{
		UTR_TravelDestination destination = trip.m_Destination;
		UTR_TravelPoint point = destination.m_aPoints[index];
		trip.m_iClaimIndex = index;
		trip.m_vMoveOrigin = trip.m_Character.GetOrigin();
		trip.m_iMoveMs = System.GetTickCount();
		point.m_iClaim = trip.m_iId;
		point.m_iLastMoveMs = trip.m_iMoveMs;
		point.m_bSent = true;

		GetGame().GetCallqueue().CallLater(trip.CheckClaim, 1000, true);
		if (trip.m_bRescue)
		{
			m_Catcher.RescueSent(trip.m_iPlayerId, false);
			trip.m_Controller.UTR_SendRescueMove(trip.m_iId, destination.m_Site.m_aLandings[index], destination.m_Site.m_aLandingYaws[index]);
		}
		else
		{
			m_Catcher.Untrack(trip.m_iPlayerId);
			trip.m_Controller.UTR_SendTravelMove(trip.m_iId, destination.m_Site, index);
		}
	}

	void CheckClaim(UTR_TravelTrip trip)
	{
		if (!TripBodyRefusal(trip).IsEmpty())
		{
			Finish(trip, "");
			return;
		}

		int now = System.GetTickCount();
		int elapsedMs = now - trip.m_iMoveMs;
		if (trip.m_iClaimIndex < 0)
		{
			if (UTR_TravelRules.LastSafeStep(elapsedMs) == UTR_TravelClaimState.KEEP)
				GetGame().GetCallqueue().CallLater(trip.CheckClaim, UTR_TravelRules.CLAIM_MS - elapsedMs);
			else
			{
				Finish(trip, "");
			}
			return;
		}

		UTR_TunnelSite site = trip.m_Destination.m_Site;
		vector position = trip.m_Character.GetOrigin();
		if (trip.m_bArrived)
			elapsedMs = now - trip.m_iArrivalMs;

		UTR_TravelClaimState state = UTR_TravelRules.ClaimStep(trip.m_bArrived, position, site.m_aLandings[trip.m_iClaimIndex], trip.m_vMoveOrigin, elapsedMs);
		if (state == UTR_TravelClaimState.ARRIVED)
		{
			trip.m_bArrived = true;
			trip.m_iArrivalMs = now;
			m_mArrivedClaims.Insert(trip.m_iId, trip);
			m_mTrips.Remove(trip.m_iPlayerId);
			if (trip.m_bRescue)
			{
				m_Catcher.RescueDone(trip.m_iPlayerId);
			}
			else
				m_Catcher.Track(trip.m_iPlayerId, site.m_iNumber, site.m_aLandings, trip.m_Character);
		}
		else if (state != UTR_TravelClaimState.KEEP)
		{
			Finish(trip, "");
		}
	}

	void Cancel(SCR_PlayerController controller, int tripId)
	{
		UTR_TravelTrip trip = m_mTrips.Get(controller.GetPlayerId());
		if (trip && !trip.m_bRescue && trip.m_Controller == controller && UTR_TravelRules.MatchesTrip(trip.m_iId, tripId))
			Finish(trip, "");
	}

	protected void Finish(UTR_TravelTrip trip, string reason)
	{
		GetGame().GetCallqueue().Remove(trip.Due);
		GetGame().GetCallqueue().Remove(trip.CheckClaim);
		UTR_TravelDestination destination = trip.m_Destination;
		destination.m_mSafeClaims.Remove(trip.m_iId);
		if (trip.m_iClaimIndex >= 0)
		{
			UTR_TravelPoint point = destination.m_aPoints[trip.m_iClaimIndex];
			point.m_iClaim = 0;
		}
		else
		{
			RemoveWaiting(destination, trip.m_iPlayerId);
			if (!trip.m_bRescue && !reason.IsEmpty() && IsConnected(trip.m_iPlayerId, trip.m_Controller))
				trip.m_Controller.UTR_SendTravelNotice(trip.m_iId, false, reason);
		}

		if (trip.m_bArrived)
			m_mArrivedClaims.Remove(trip.m_iId);
		else
			m_mTrips.Remove(trip.m_iPlayerId);

		if (!TripBodyRefusal(trip).IsEmpty())
			m_Catcher.UntrackCharacter(trip.m_iPlayerId, trip.m_Character);
		else if (trip.m_bRescue && !trip.m_bArrived)
			m_Catcher.RescueDone(trip.m_iPlayerId);
	}

	void Stop()
	{
		m_Catcher.Stop();
		if (!GetGame())
			return;

		while (!m_mTrips.IsEmpty())
			Finish(m_mTrips.GetElement(0), "The round ended");
		while (!m_mArrivedClaims.IsEmpty())
			Finish(m_mArrivedClaims.GetElement(0), "");
	}
}
