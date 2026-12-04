//------------------------------------------------------------------------------------------------
//! Up The River: the THUNDER pole action. The quay pole sends the artillery crew to the firebase
//! pole with CRF's landing. The firebase pole sends them back to the exact named spot, with no
//! terrain finder, because the quay and the deck are not open ground.
//! Shown only to living BLUFOR players in an INDIRECT_LEAD, INDIRECT_GUNNER or INDIRECT_LOADER slot
//! (every BLUFOR player when the open attribute is on), both ways, the whole mission.
class UTR_ThunderTeleportAction : CRF_TeleportPlayerAction
{
	protected static const string BLUFOR_KEY = "BLUFOR";
	protected static const string NOT_ALIVE_REASON = "Not available";
	protected static const string NO_DESTINATION_REASON = "No landing spot";

	// Off: only the artillery crew roles. On: every BLUFOR player
	[Attribute("0", UIWidgets.CheckBox, "Open the poles to every BLUFOR player. Off = only the three THUNDER roles.", category: "UTR Thunder")]
	bool m_bAllBluforAllowed;

	// Entity name of the firebase pole: the pole carrying this name makes the return trip
	[Attribute("utr_thunder_pole_firebase", "auto", "Name of the pole that sends players back to the ship", category: "UTR Thunder")]
	string m_sReturnPoleName;

	// Entity name of the exact landing spot of the return trip
	[Attribute("utr_thunder_land_ship", "auto", "Exact landing spot of the return trip (no terrain finder)", category: "UTR Thunder")]
	string m_sReturnLandingName;

	//------------------------------------------------------------------------------------------------
	//! \return True for the roles of the artillery crew
	static bool IsThunderRole(COA_EGearRole role)
	{
		return role == COA_EGearRole.INDIRECT_LEAD || role == COA_EGearRole.INDIRECT_GUNNER || role == COA_EGearRole.INDIRECT_LOADER;
	}

	//------------------------------------------------------------------------------------------------
	//! \return True for the faction the poles serve
	static bool IsThunderFaction(FactionKey factionKey)
	{
		return factionKey == BLUFOR_KEY;
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] allBluforAllowed The open attribute: every BLUFOR player, not only the THUNDER roles
	//! \param[in] isAlive False for a dead or spectating player
	//! \return True when the action is offered to this slot
	static bool ShouldShow(FactionKey factionKey, COA_EGearRole role, bool allBluforAllowed, bool isAlive)
	{
		if (!isAlive || !IsThunderFaction(factionKey))
			return false;

		return allBluforAllowed || IsThunderRole(role);
	}

	//------------------------------------------------------------------------------------------------
	//! \return True when the pole with this entity name is the firebase pole
	static bool IsReturnTrip(string ownerName, string returnPoleName)
	{
		return !returnPoleName.IsEmpty() && ownerName == returnPoleName;
	}

	//------------------------------------------------------------------------------------------------
	//! \return True for a CRF teleport action with no target and no gearscript: it would do nothing
	static bool IsBlankAction(string targetName, ResourceName gearscript)
	{
		return targetName.IsEmpty() && gearscript.IsEmpty();
	}

	//------------------------------------------------------------------------------------------------
	//! \return True when the local player is in a living slot with a living character that is not a spectator entity
	protected static bool IsLocalPlayerAlive(COA_SlottingManager slottingManager, IEntity user)
	{
		if (!slottingManager || !user)
			return false;

		if (COA_EntityHelper.IsSpectator(user))
			return false;

		if (slottingManager.IsPlayerConsideredDead(SCR_PlayerController.GetLocalPlayerId()))
			return false;

		SCR_DamageManagerComponent damageManager = SCR_DamageManagerComponent.Cast(user.FindComponent(SCR_DamageManagerComponent));
		return !damageManager || damageManager.GetState() != EDamageState.DESTROYED;
	}

	//------------------------------------------------------------------------------------------------
	//! Read at use time: the pole's entity name is not guaranteed to be set when the action initialises
	//! \return True when the pole carrying this action is the firebase pole
	protected bool IsReturnPole(IEntity owner)
	{
		if (!owner)
			return false;

		return IsReturnTrip(owner.GetName(), m_sReturnPoleName);
	}

	//------------------------------------------------------------------------------------------------
	override bool GetActionNameScript(out string outName)
	{
		if (IsReturnPole(GetOwner()))
			outName = "Return to the ship";
		else
			outName = "Teleport to the firebase";

		return true;
	}

	//------------------------------------------------------------------------------------------------
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!IsReturnPole(pOwnerEntity))
		{
			// Outward trip: CRF's own landing next to the firebase pole
			super.PerformAction(pOwnerEntity, pUserEntity);
			return;
		}

		if (!pOwnerEntity || !pUserEntity)
			return;

		IEntity landing = GetGame().GetWorld().FindEntityByName(m_sReturnLandingName);
		if (!landing)
		{
			Print("UTR_ThunderTeleportAction: landing spot not found: " + m_sReturnLandingName, LogLevel.ERROR);
			return;
		}

		// Exact transform of the named spot
		SCR_Global.TeleportLocalPlayer(landing.GetOrigin(), SCR_EPlayerTeleportedReason.FAST_TRAVEL);

		IEntity localEntity = SCR_PlayerController.GetLocalControlledEntity();
		if (localEntity)
			localEntity.SetYawPitchRoll(landing.GetYawPitchRoll());

		if (!m_sGearscriptToSet.IsEmpty())
		{
			int localPlayerId = SCR_PlayerController.GetLocalPlayerId();
			COA_PlayerRplToAuthorityManager.GetInstance().ResetGear(localPlayerId, m_sGearscriptToSet, false);
		}
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBeShownScript(IEntity user)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return false;

		COA_SlotData slotData = slottingManager.GetPlayerSlotData(SCR_PlayerController.GetLocalPlayerId());
		if (!slotData)
			return false;

		return ShouldShow(slotData.GetSlotFactionKey(), slotData.GetSlotRole(), m_bAllBluforAllowed, IsLocalPlayerAlive(slottingManager, user));
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBePerformedScript(IEntity user)
	{
		if (!IsLocalPlayerAlive(COA_SlottingManager.GetInstance(), user))
		{
			SetCannotPerformReason(NOT_ALIVE_REASON);
			return false;
		}

		string destination = m_sObjectNameToTeleportTo;
		if (IsReturnPole(GetOwner()))
			destination = m_sReturnLandingName;

		if (destination.IsEmpty() || !GetGame().GetWorld().FindEntityByName(destination))
		{
			SetCannotPerformReason(NO_DESTINATION_REASON);
			return false;
		}

		return true;
	}
}

//------------------------------------------------------------------------------------------------
//! Up The River only: the Thunder pole is a child of CRF's Teleporter, which carries a CRF teleport
//! action that a child prefab cannot remove. The pole blanks that action's target, and this hides
//! the blank action so the pole shows the Thunder action alone. Every other mission falls through.
modded class CRF_TeleportPlayerAction
{
	//------------------------------------------------------------------------------------------------
	override bool CanBeShownScript(IEntity user)
	{
		if (CRF_UpTheRiverColorTeams.IsUpTheRiverActive() && UTR_ThunderTeleportAction.IsBlankAction(m_sObjectNameToTeleportTo, m_sGearscriptToSet))
			return false;

		return super.CanBeShownScript(user);
	}
}
