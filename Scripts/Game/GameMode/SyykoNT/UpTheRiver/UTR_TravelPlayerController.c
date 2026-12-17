modded class SCR_PlayerController
{
	static const string UTR_TRAVEL_HEADING = "VC Tunnel Travel";

	protected int m_iUTRTrip;
	protected int m_iUTRLastTrip;
	protected int m_iUTRSeconds;
	protected bool m_bUTRRequestPending;
	protected IEntity m_UTRCharacter;
	protected vector m_vUTRStart;
	protected string m_sUTRLabel;
	protected ref SCR_HintUIInfo m_UTRHint;

	void UTR_RequestTravel(int site, int slot)
	{
		if (m_iUTRTrip || m_bUTRRequestPending)
		{
			SCR_HintManagerComponent.ShowCustomHint("You already have a trip in progress", UTR_TRAVEL_HEADING, 1, true);
			return;
		}

		m_bUTRRequestPending = true;
		m_UTRCharacter = GetControlledEntity();
		Rpc(RpcAsk_UTR_TravelRequest, site, slot);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_UTR_TravelRequest(int site, int slot)
	{
		UTR_TravelService service = CRF_UpTheRiverGamemodeManager.GetTravelService();
		if (service)
			service.Request(this, site, slot);
		else
			UTR_SendTravelNotice(0, false, "Travel is not available yet");
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_UTR_TravelCancel(int tripId, string reason)
	{
		// The owner displays its reason locally; cancellation is keyed only by trip id.
		UTR_TravelService service = CRF_UpTheRiverGamemodeManager.GetTravelService();
		if (service)
			service.Cancel(this, tripId);
	}

	void UTR_SendTravelStart(int tripId, string label, vector start)
	{
		Rpc(RpcDo_UTR_TravelStart, tripId, label, start);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_UTR_TravelStart(int tripId, string label, vector start)
	{
		if (this != GetGame().GetPlayerController() || !m_bUTRRequestPending || tripId <= m_iUTRLastTrip)
			return;

		m_bUTRRequestPending = false;
		m_iUTRLastTrip = tripId;
		m_iUTRTrip = tripId;
		m_vUTRStart = start;
		m_sUTRLabel = label;
		m_iUTRSeconds = 5;
		UTR_CountdownTick();
		if (m_iUTRTrip)
			GetGame().GetCallqueue().CallLater(UTR_CountdownTick, 1000, true);
	}

	void UTR_SendTravelNotice(int tripId, bool waiting, string reason)
	{
		Rpc(RpcDo_UTR_TravelNotice, tripId, waiting, reason);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_UTR_TravelNotice(int tripId, bool waiting, string reason)
	{
		if (this != GetGame().GetPlayerController())
			return;

		if (!tripId)
		{
			m_bUTRRequestPending = false;
			SCR_HintManagerComponent.ShowCustomHint(reason, UTR_TRAVEL_HEADING, 2, true);
			return;
		}

		if (!UTR_TravelRules.MatchesTrip(m_iUTRTrip, tripId))
			return;

		if (waiting)
		{
			m_iUTRSeconds = 0;
			UTR_ShowTripHint(reason, -1);
		}
		else
		{
			UTR_StopTrip();
			SCR_HintManagerComponent.ShowCustomHint(reason, UTR_TRAVEL_HEADING, 3, true);
		}
	}

	void UTR_SendTravelMove(int tripId, UTR_TunnelSite site, int index)
	{
		array<float> radiusCoordinates = {};
		if (UTR_TunnelRules.IsRadiusSite(site.m_iNumber) || (UTR_TunnelRules.HasRingFallback(site.m_iNumber) && index >= site.m_iNamedLandings))
		{
			foreach (vector point : site.m_aLandings)
			{
				radiusCoordinates.Insert(point[0]);
				radiusCoordinates.Insert(point[1]);
				radiusCoordinates.Insert(point[2]);
			}
		}
		Rpc(RpcDo_UTR_TravelMove, tripId, site.m_aLandings[index], site.m_aLandingYaws[index], site.m_iNumber, index, radiusCoordinates);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_UTR_TravelMove(int tripId, vector position, float yaw, int site, int index, array<float> radiusCoordinates)
	{
		if (this != GetGame().GetPlayerController() || !UTR_TravelRules.MatchesTrip(m_iUTRTrip, tripId) || UTR_CancelIfInvalid())
			return;

		bool useCoordinates = UTR_TunnelRules.IsRadiusSite(site);
		if (UTR_TunnelRules.HasRingFallback(site))
		{
			UTR_TunnelNetwork network = UTR_TunnelNetwork.GetShared();
			UTR_TunnelSite destination;
			if (network)
				destination = network.FindSite(site);
			if (!destination || index < 0)
			{
				UTR_CancelTrip("That destination is unavailable");
				return;
			}
			useCoordinates = index >= destination.m_iNamedLandings;
		}
		int count;
		if (radiusCoordinates)
			count = radiusCoordinates.Count();
		if ((useCoordinates && !UTR_TunnelRules.ValidCoordinateList(count, index)) || (!useCoordinates && count != 0))
		{
			UTR_CancelTrip("That destination is unavailable");
			return;
		}

		UTR_StopTrip();
		if (!UTR_TunnelMover.MoveLocalPlayer(position, yaw))
			return;

		if (useCoordinates)
		{
			array<vector> radiusLandings = {};
			for (int coord = 0; coord < radiusCoordinates.Count(); coord += 3)
				radiusLandings.Insert(Vector(radiusCoordinates[coord], radiusCoordinates[coord + 1], radiusCoordinates[coord + 2]));

			UTR_TunnelArrivalGuard.Begin(site, index, radiusLandings);
		}
		else
			UTR_TunnelArrivalGuard.Begin(site, index);
	}

	protected void UTR_ShowTripHint(string text, float duration)
	{
		m_UTRHint = SCR_HintUIInfo.CreateInfo(text, UTR_TRAVEL_HEADING, duration, EHint.UNDEFINED, EFieldManualEntryId.NONE, false);
		SCR_HintManagerComponent.ShowHint(m_UTRHint, true);
	}

	protected void UTR_CountdownTick()
	{
		if (UTR_CancelIfInvalid() || m_iUTRSeconds <= 0)
			return;

		UTR_ShowTripHint(string.Format("Travelling to %1 in %2", m_sUTRLabel, m_iUTRSeconds), 1);
		m_iUTRSeconds--;
	}

	protected bool UTR_CancelIfInvalid()
	{
		IEntity character = GetControlledEntity();
		string reason;
		if (!character || character != m_UTRCharacter)
			reason = "Your character changed, try again";
		else
			reason = UTR_TravelRules.CharacterRefusal(character);

		if (reason.IsEmpty() && UTR_TravelRules.MovedTooFar(m_vUTRStart, character.GetOrigin()))
			reason = "You moved too far, try again";
		if (reason.IsEmpty())
			return false;

		UTR_CancelTrip(reason);
		return true;
	}

	protected void UTR_CancelTrip(string reason)
	{
		int tripId = m_iUTRTrip;
		UTR_StopTrip();
		Rpc(RpcAsk_UTR_TravelCancel, tripId, reason);
		SCR_HintManagerComponent.ShowCustomHint(reason, UTR_TRAVEL_HEADING, 3, true);
	}

	protected void UTR_StopTrip()
	{
		GetGame().GetCallqueue().Remove(UTR_CountdownTick);
		if (m_UTRHint)
			SCR_HintManagerComponent.HideHint(m_UTRHint);

		m_UTRHint = null;
		m_UTRCharacter = null;
		m_iUTRTrip = 0;
	}

	protected int m_iUTRLastRescue;

	void UTR_SendRescueMove(int rescueId, vector position, float yaw)
	{
		if (!Replication.IsServer())
			return;

		IEntity character = GetControlledEntity();
		if (this == GetGame().GetPlayerController())
		{
			UTR_ApplyRescueMove(rescueId, character, position, yaw);
			return;
		}

		if (!character)
			return;
		RplComponent replication = RplComponent.Cast(character.FindComponent(RplComponent));
		if (replication)
			Rpc(RpcDo_UTR_RescueMove, rescueId, replication.Id(), position, yaw);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_UTR_RescueMove(int rescueId, RplId characterId, vector position, float yaw)
	{
		RplComponent replication = RplComponent.Cast(Replication.FindItem(characterId));
		if (replication)
			UTR_ApplyRescueMove(rescueId, replication.GetEntity(), position, yaw);
	}

	protected void UTR_ApplyRescueMove(int rescueId, IEntity target, vector position, float yaw)
	{
		if (this != GetGame().GetPlayerController() || rescueId <= m_iUTRLastRescue)
			return;

		ChimeraCharacter character = ChimeraCharacter.Cast(target);
		if (!character || character != GetControlledEntity())
			return;
		CharacterControllerComponent controller = character.GetCharacterController();
		if (!controller || controller.IsDead())
			return;

		m_iUTRLastRescue = rescueId;
		UTR_TunnelMover.MoveLocalPlayer(position, yaw);
	}
}
