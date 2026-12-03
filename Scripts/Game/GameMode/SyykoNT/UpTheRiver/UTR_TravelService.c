class UTR_TravelRules
{
	static const int COUNTDOWN_MS = 5000;
	static const int WAIT_MS = 20000;
	static const int STAGGER_MS = 2000;
	static const int CLAIM_MS = 5000;
	static const float ARRIVAL_DISTANCE_SQ = 2.25;

	static bool MovedTooFar(vector start, vector current)
	{
		return vector.DistanceSq(start, current) > 4;
	}

	static bool MatchesTrip(int openId, int incomingId)
	{
		return openId > 0 && openId == incomingId;
	}

	static bool WaitExpired(int elapsedMs)
	{
		return elapsedMs >= WAIT_MS;
	}

	static bool CanClaim(bool claimed, bool occupied, bool sentBefore, int sinceMoveMs)
	{
		return !claimed && !occupied && (!sentBefore || sinceMoveMs >= STAGGER_MS);
	}

	static string CharacterRefusal(IEntity entity)
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(entity);
		if (!character)
			return "You must have a living character";

		CharacterControllerComponent controller = character.GetCharacterController();
		if (!controller || controller.IsDead())
			return "You must be alive to travel";
		if (controller.IsUnconscious())
			return "You are unconscious";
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

	bool HasWaiting()
	{
		return !m_aWaiting.IsEmpty();
	}

	int FirstWaiting()
	{
		if (!HasWaiting())
			return -1;
		return m_aWaiting[0];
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

	// A queue tick probes each eligible point once, even if it serves several players.
	void ReadBlocked(int now, array<bool> blocked)
	{
		foreach (int index, UTR_TravelPoint point : m_aPoints)
		{
			bool unavailable = !UTR_TravelRules.CanClaim(point.m_iClaim != 0, false, point.m_bSent, now - point.m_iLastMoveMs);
			blocked.Insert(unavailable || UTR_TunnelCharacterProbe.IsSpotBlocked(m_Site.m_aLandings[index], null));
		}
	}
}

class UTR_TravelTrip
{
	UTR_TravelService m_Service;
	UTR_TravelDestination m_Destination;
	SCR_PlayerController m_Controller;
	IEntity m_Character;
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
	int m_iArrivalMs;
	bool m_bArrived;

	void Due()
	{
		m_Service.Dispatch(this);
	}

	void CheckClaim()
	{
		m_Service.CheckClaim(this);
	}
}

// Server only. The mission manager owns this service and stops it at round end.
class UTR_TravelService
{
	protected static int s_iLastTrip;
	protected ref UTR_TunnelNetwork m_Network;
	protected ref map<int, ref UTR_TravelDestination> m_mDestinations = new map<int, ref UTR_TravelDestination>();
	protected ref map<int, ref UTR_TravelTrip> m_mTrips = new map<int, ref UTR_TravelTrip>();

	void UTR_TravelService()
	{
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
		if (!UTR_TunnelAction.IsRoundLive())
			return "Travel is only available during the live round";

		string reason = UTR_TravelRules.CharacterRefusal(character);
		if (!reason.IsEmpty())
			return reason;

		CRF_CacheHuntGamemodeManager manager = CRF_CacheHuntGamemodeManager.GetInstance();
		if (!manager || !UTR_TunnelRules.ShouldShow(CRF_CacheHuntGamemodeManager.GetEntityFactionKey(character), manager.m_DefendingSide, true))
			return "Only the defenders can travel";

		return "";
	}

	void Request(SCR_PlayerController controller, int source, int slot)
	{
		int playerId = controller.GetPlayerId();
		if (!IsConnected(playerId, controller))
			return;

		IEntity character = controller.GetControlledEntity();
		string reason = Eligibility(character);
		int site = -1;
		if (m_Network)
			site = UTR_TunnelRules.GetSlotDestination(m_Network, source, slot);

		UTR_TravelDestination destination = m_mDestinations.Get(site);
		if (reason.IsEmpty() && !destination)
			reason = "That destination is unavailable";

		if (reason.IsEmpty())
		{
			UTR_TunnelSite origin = m_Network.FindSite(source);
			// Both action volumes are 2.5 m with an offset of at most 1 m.
			if (vector.DistanceSq(character.GetOrigin(), origin.m_vObjectPosition) > 16)
				reason = "Move closer to the travel point";
			else if (m_mTrips.Contains(playerId))
				reason = "You already have a trip";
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

	protected string TripRefusal(UTR_TravelTrip trip)
	{
		if (!IsConnected(trip.m_iPlayerId, trip.m_Controller))
			return "You disconnected";
		if (!trip.m_Character || trip.m_Controller.GetControlledEntity() != trip.m_Character)
			return "Your character changed";

		string reason = Eligibility(trip.m_Character);
		if (!reason.IsEmpty())
			return reason;
		if (UTR_TravelRules.MovedTooFar(trip.m_vStart, trip.m_Character.GetOrigin()))
			return "You moved too far";
		if (UTR_TunnelRules.GetSlotDestination(m_Network, trip.m_iSource, trip.m_iSlot) != trip.m_Destination.m_Site.m_iNumber)
			return "That destination is unavailable";

		return "";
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
		if (!destination.HasWaiting())
		{
			array<bool> blocked = {};
			destination.ReadBlocked(now, blocked);
			int index = UTR_TunnelRules.FirstFree(blocked);
			if (index >= 0)
			{
				Move(trip, index);
				return;
			}

			GetGame().GetCallqueue().CallLater(destination.Tick, 1000, true);
		}

		trip.m_iQueuedMs = now;
		destination.Enqueue(trip.m_iPlayerId);
		trip.m_Controller.UTR_SendTravelNotice(trip.m_iId, true, "Waiting for room at " + trip.m_sLabel);
	}

	void ServeQueue(UTR_TravelDestination destination)
	{
		int now = System.GetTickCount();
		int i = 0;
		while (i < destination.m_aWaiting.Count())
		{
			UTR_TravelTrip trip = m_mTrips.Get(destination.m_aWaiting[i]);
			string reason = TripRefusal(trip);
			if (reason.IsEmpty() && UTR_TravelRules.WaitExpired(now - trip.m_iQueuedMs))
				reason = trip.m_sLabel + " is full, try again";
			if (!reason.IsEmpty())
				Finish(trip, reason);
			else
				i++;
		}

		if (!destination.HasWaiting())
			return;

		array<bool> blocked = {};
		destination.ReadBlocked(now, blocked);
		while (destination.HasWaiting())
		{
			int index = UTR_TunnelRules.FirstFree(blocked);
			if (index < 0)
				return;

			int playerId = destination.FirstWaiting();
			RemoveWaiting(destination, playerId);
			blocked[index] = true;
			Move(m_mTrips.Get(playerId), index);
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
		trip.m_iMoveMs = System.GetTickCount();
		point.m_iClaim = trip.m_iId;
		point.m_iLastMoveMs = trip.m_iMoveMs;
		point.m_bSent = true;

		UTR_TunnelSite site = destination.m_Site;
		array<vector> radiusLandings = {};
		if (UTR_TunnelRules.IsRadiusSite(site.m_iNumber))
			radiusLandings = site.m_aLandings;
		GetGame().GetCallqueue().CallLater(trip.CheckClaim, 500, true);
		trip.m_Controller.UTR_SendTravelMove(trip.m_iId, site.m_aLandings[index], site.m_aLandingYaws[index], site.m_iNumber, index, radiusLandings);
	}

	void CheckClaim(UTR_TravelTrip trip)
	{
		if (!IsConnected(trip.m_iPlayerId, trip.m_Controller) || !trip.m_Character || trip.m_Controller.GetControlledEntity() != trip.m_Character)
		{
			Finish(trip, "");
			return;
		}

		int now = System.GetTickCount();
		vector position = trip.m_Destination.m_Site.m_aLandings[trip.m_iClaimIndex];
		bool atPoint = vector.DistanceSq(trip.m_Character.GetOrigin(), position) <= UTR_TravelRules.ARRIVAL_DISTANCE_SQ;
		if (trip.m_bArrived)
		{
			if (!atPoint || now - trip.m_iArrivalMs >= UTR_TravelRules.CLAIM_MS)
				Finish(trip, "");
		}
		else if (atPoint)
		{
			trip.m_bArrived = true;
			trip.m_iArrivalMs = now;
		}
		else if (now - trip.m_iMoveMs >= UTR_TravelRules.CLAIM_MS)
		{
			Print(string.Format("[UTR_Travel] Trip %1: no arrival observed at site %2, point %3.", trip.m_iId, trip.m_Destination.m_Site.m_iNumber, trip.m_iClaimIndex + 1), LogLevel.WARNING);
			Finish(trip, "");
		}
	}

	void Cancel(SCR_PlayerController controller, int tripId)
	{
		UTR_TravelTrip trip = m_mTrips.Get(controller.GetPlayerId());
		if (trip && trip.m_Controller == controller && UTR_TravelRules.MatchesTrip(trip.m_iId, tripId))
			Finish(trip, "");
	}

	protected void Finish(UTR_TravelTrip trip, string reason)
	{
		GetGame().GetCallqueue().Remove(trip.Due);
		GetGame().GetCallqueue().Remove(trip.CheckClaim);
		UTR_TravelDestination destination = trip.m_Destination;
		if (trip.m_iClaimIndex >= 0)
		{
			UTR_TravelPoint point = destination.m_aPoints[trip.m_iClaimIndex];
			point.m_iClaim = 0;
		}
		else
		{
			RemoveWaiting(destination, trip.m_iPlayerId);
			if (!reason.IsEmpty() && IsConnected(trip.m_iPlayerId, trip.m_Controller))
				trip.m_Controller.UTR_SendTravelNotice(trip.m_iId, false, reason);
		}

		m_mTrips.Remove(trip.m_iPlayerId);
	}

	void Stop()
	{
		if (!GetGame())
			return;

		while (!m_mTrips.IsEmpty())
			Finish(m_mTrips.GetElement(0), "The round ended");
	}
}
