enum UTR_ThunderTravelOutcome
{
	TRAVEL,
	NOT_BLUFOR,
	REFUSED
}

//------------------------------------------------------------------------------------------------
//! One THUNDER pole trip to a named landing. The ship needs its exact spot because the quay
//! and deck are not open ground; the other destinations use CRF's terrain finder.
class UTR_ThunderTeleportAction : CRF_TeleportPlayerAction
{
	protected static const string BLUFOR_KEY = "BLUFOR";
	protected static const string NOT_AVAILABLE_REASON = "Not available";
	protected static const string NO_DESTINATION_REASON = "No landing spot";
	static const string NOT_BLUFOR_NOTICE = "Only BLUFOR can use this travel point";
	protected IEntity m_DamageUser;
	protected SCR_DamageManagerComponent m_UserDamage;
	protected IEntity m_Destination;
	protected static const string SHIP_LANDING = "utr_thunder_land_ship";

	[Attribute("0", UIWidgets.EditBox, "Caches that must be destroyed before this trip opens", category: "THUNDER Travel")]
	int m_iRequiredCachesDown;

	static bool MeetsCacheRequirement(int cachesDown, int requiredCachesDown)
	{
		return cachesDown >= requiredCachesDown;
	}

	protected bool IsTripUnlocked(CRF_CacheHuntGamemodeManager manager)
	{
		if (m_iRequiredCachesDown == 0)
			return true;

		return manager && MeetsCacheRequirement(manager.GetCachesDestroyed(), m_iRequiredCachesDown);
	}

	//------------------------------------------------------------------------------------------------
	//! \return True for the roles of the artillery crew
	static bool IsThunderRole(COA_EGearRole role)
	{
		return role == COA_EGearRole.INDIRECT_LEAD || role == COA_EGearRole.INDIRECT_GUNNER || role == COA_EGearRole.INDIRECT_LOADER;
	}

	//------------------------------------------------------------------------------------------------
	static UTR_ThunderTravelOutcome GetTravelOutcome(FactionKey factionKey, COA_EGearRole role, bool allBluforAllowed, bool isDeadSlot)
	{
		if (isDeadSlot)
			return UTR_ThunderTravelOutcome.REFUSED;

		if (factionKey != BLUFOR_KEY)
			return UTR_ThunderTravelOutcome.NOT_BLUFOR;

		if (allBluforAllowed || IsThunderRole(role))
			return UTR_ThunderTravelOutcome.TRAVEL;

		return UTR_ThunderTravelOutcome.REFUSED;
	}

	//------------------------------------------------------------------------------------------------
	//! \return True when the configured trip leads to the ship landing
	static bool IsReturnTrip(string destinationName, string shipLandingName)
	{
		return !shipLandingName.IsEmpty() && destinationName == shipLandingName;
	}

	//------------------------------------------------------------------------------------------------
	//! \return True for a non-spectator character that has not been destroyed
	protected bool IsLocalPlayerAlive(IEntity user)
	{
		if (!user)
			return false;

		if (COA_EntityHelper.IsSpectator(user))
			return false;

		if (m_DamageUser != user)
		{
			m_DamageUser = user;
			m_UserDamage = SCR_DamageManagerComponent.Cast(user.FindComponent(SCR_DamageManagerComponent));
		}
		return !m_UserDamage || m_UserDamage.GetState() != EDamageState.DESTROYED;
	}

	protected IEntity ResolveDestination()
	{
		if ((!m_Destination || m_Destination.IsDeleted()) && !m_sObjectNameToTeleportTo.IsEmpty())
			m_Destination = GetGame().GetWorld().FindEntityByName(m_sObjectNameToTeleportTo);
		return m_Destination;
	}

	//------------------------------------------------------------------------------------------------
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!pOwnerEntity || !CanBeShownScript(pUserEntity))
			return;

		int localPlayerId = SCR_PlayerController.GetLocalPlayerId();
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		COA_SlotData slotData = null;
		if (slottingManager)
			slotData = slottingManager.GetPlayerSlotData(localPlayerId);

		FactionKey factionKey = "";
		COA_EGearRole role = COA_EGearRole.UNARMED;
		bool isDeadSlot = false;
		if (slotData)
		{
			factionKey = slotData.GetSlotFactionKey();
			role = slotData.GetSlotRole();
			isDeadSlot = slotData.GetIsDeadSlot();
		}

		CRF_UpTheRiverGamemodeManager manager = CRF_UpTheRiverGamemodeManager.Cast(CRF_CacheHuntGamemodeManager.GetInstance());
		UTR_ThunderTravelOutcome outcome = GetTravelOutcome(factionKey, role, manager && manager.m_bAllBluforAllowed, isDeadSlot);
		if (outcome == UTR_ThunderTravelOutcome.NOT_BLUFOR)
			SCR_HintManagerComponent.ShowCustomHint(NOT_BLUFOR_NOTICE, "", 3, true);

		if (outcome != UTR_ThunderTravelOutcome.TRAVEL)
			return;

		IEntity landing = ResolveDestination();
		if (!landing)
			return;

		vector position = landing.GetOrigin();
		if (!IsReturnTrip(m_sObjectNameToTeleportTo, SHIP_LANDING) && !SCR_WorldTools.FindEmptyTerrainPosition(position, landing.GetOrigin(), 3))
			return;

		SCR_Global.TeleportLocalPlayer(position, SCR_EPlayerTeleportedReason.FAST_TRAVEL);

		IEntity localEntity = SCR_PlayerController.GetLocalControlledEntity();
		if (localEntity)
			localEntity.SetYawPitchRoll(landing.GetYawPitchRoll());

		if (!m_sGearscriptToSet.IsEmpty())
			COA_PlayerRplToAuthorityManager.GetInstance().ResetGear(localPlayerId, m_sGearscriptToSet, false);
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBeShownScript(IEntity user)
	{
		return IsTripUnlocked(CRF_CacheHuntGamemodeManager.GetInstance()) && IsLocalPlayerAlive(user);
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBePerformedScript(IEntity user)
	{
		if (!CanBeShownScript(user))
		{
			SetCannotPerformReason(NOT_AVAILABLE_REASON);
			return false;
		}

		if (!ResolveDestination())
		{
			SetCannotPerformReason(NO_DESTINATION_REASON);
			return false;
		}

		return true;
	}
}
