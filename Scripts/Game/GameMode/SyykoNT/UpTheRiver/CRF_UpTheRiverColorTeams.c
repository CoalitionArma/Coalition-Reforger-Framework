//------------------------------------------------------------------------------------
// CRF_UpTheRiverColorTeams: fireteam colours for the SEAL squad (Barracuda).
//
// CRF colours teams by role (CRF_CSI_ColorTeam.c, DetermineCSIColorTeam). The SEAL squad
// uses its own roles so its gear can differ from the Army squads, and CRF leaves most of
// those roles white. In Up The River only, on BLUFOR slots: the Point Man (RIFLEMAN),
// M60 Gunner (MEDIUM_MACHINEGUN) and Assistant Gunner (ASSISTANT_MEDIUM_MACHINEGUN) are
// Red; the Team Leader (SPOTTER) and Automatic Rifleman (RIFLEMAN_DEMO) are Green. Every other case
// goes to the CRF method unchanged, so other missions keep CRF's colours.
//
// The lobby slot icons call the same method (CRF_CSI_ColorTeam.c ApplySlotIconColor), so
// the slotting menu shows the same colours the players get.
//------------------------------------------------------------------------------------
class CRF_UpTheRiverColorTeams
{
	//------------------------------------------------------------------------------------------------
	//! Pure rule, no world needed (used by the self-check).
	//! \param[in] upTheRiverActive True when the Up The River gamemode manager is present
	//! \param[in] factionKey Faction key of the slot
	//! \param[in] role Slot role
	//! \param[out] colorTeam The mission colour, set only when this returns true
	//! \return True if Up The River sets this slot's colour, false to leave it to CRF
	static bool TryGetMissionColorTeam(bool upTheRiverActive, FactionKey factionKey, COA_EGearRole role, out CSI_EColorTeam colorTeam)
	{
		if (!upTheRiverActive || factionKey != "BLUFOR")
			return false;

		switch (role)
		{
			case COA_EGearRole.RIFLEMAN:
			case COA_EGearRole.MEDIUM_MACHINEGUN:
			case COA_EGearRole.ASSISTANT_MEDIUM_MACHINEGUN:
			{
				colorTeam = CSI_EColorTeam.RED;
				return true;
			}

			case COA_EGearRole.SPOTTER:
			case COA_EGearRole.RIFLEMAN_DEMO:
			{
				colorTeam = CSI_EColorTeam.GREEN;
				return true;
			}
		}

		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! \return True when this mission's gamemode manager exists on this machine
	static bool IsUpTheRiverActive()
	{
		return CRF_UpTheRiverGamemodeManager.Cast(CRF_CacheHuntGamemodeManager.GetInstance()) != null;
	}
}

//------------------------------------------------------------------------------------
//! Up The River only: SEAL fireteam colours. Every other mission falls through to CRF.
modded class COA_GamemodeManager
{
	//------------------------------------------------------------------------------------------------
	override static CSI_EColorTeam DetermineCSIColorTeam(COA_SlotData slotData)
	{
		if (slotData)
		{
			CSI_EColorTeam missionColor;
			if (CRF_UpTheRiverColorTeams.TryGetMissionColorTeam(CRF_UpTheRiverColorTeams.IsUpTheRiverActive(), slotData.GetSlotFactionKey(), slotData.GetSlotRole(), missionColor))
				return missionColor;
		}

		return super.DetermineCSIColorTeam(slotData);
	}
}
