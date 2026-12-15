modded class COA_GamemodeManager
{
	//! Slot ID each player last got a default color for; the default applies once per slot, so a color picked in CSI survives respawns and re-initialization
	protected ref map<int, int> m_mCSIColorTeamAssignedSlot = new map<int, int>();
	protected ref set<int> m_CRFAutoTeamLeaders = new set<int>();	//!< Players whose CSI team leader flag was set from their slot

	override protected void AssignPlayerToGroup(int playerId)
	{
		super.AssignPlayerToGroup(playerId);
		AssignCSIColorTeam(playerId);
	}

	override void OnPlayerDisconnected(int playerId, KickCauseCode cause, int timeout)
	{
		super.OnPlayerDisconnected(playerId, cause, timeout);

		// Player IDs are recycled
		m_mCSIColorTeamAssignedSlot.Remove(playerId);
		m_CRFAutoTeamLeaders.RemoveItem(playerId);
	}

	//! Applies the slot's default color even if this slot already got it once
	//! \param[in] playerId
	void ApplyDefaultColorTeam(int playerId)
	{
		m_mCSIColorTeamAssignedSlot.Remove(playerId);
		AssignCSIColorTeam(playerId);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: sets CSI's team leader flag for a Team Leader slot holder, and clears a flag set that way once they no longer hold one; flags set by hand in CSI stay
	//! \param[in] playerId
	void CRF_SyncTeamLeaderFlag(int playerId)
	{
		CSI_RplBroadcastManager csiBroadcastManager = CSI_RplBroadcastManager.GetInstance();
		if (!csiBroadcastManager || playerId <= 0 || !Replication.IsServer())
			return;

		COA_SlotData slotData = m_SlottingManager.GetPlayerSlotData(playerId);
		if (slotData && slotData.GetSlotRole() == COA_EGearRole.TEAM_LEAD)
		{
			csiBroadcastManager.UpdatePlayerTeamLeader(playerId, true);
			m_CRFAutoTeamLeaders.Insert(playerId);
			return;
		}

		if (!m_CRFAutoTeamLeaders.Contains(playerId))
			return;

		csiBroadcastManager.UpdatePlayerTeamLeader(playerId, false);
		m_CRFAutoTeamLeaders.RemoveItem(playerId);
	}

	protected void AssignCSIColorTeam(int playerId, int retryCount = 0)
	{
		CSI_RplBroadcastManager csiBroadcastManager = CSI_RplBroadcastManager.GetInstance();
		if (!csiBroadcastManager)
			return;

		COA_SlotData slotData = m_SlottingManager.GetPlayerSlotData(playerId);
		if (!slotData)
			return;

		// Re-initializing into the same slot keeps a color picked by hand
		int slotId = slotData.GetSlotId();
		int assignedSlotId;
		if (m_mCSIColorTeamAssignedSlot.Find(playerId, assignedSlotId) && assignedSlotId == slotId)
			return;

		// CSI registers player data asynchronously after connection; retry until it is ready
		CSI_PlayerDataManager playerDataManager = CSI_PlayerDataManager.GetInstance();
		if (!playerDataManager || !playerDataManager.GetPlayerData(playerId))
		{
			if (retryCount < 20)
				GetGame().GetCallqueue().CallLater(AssignCSIColorTeam, 500, false, playerId, retryCount + 1);
			return;
		}

		m_mCSIColorTeamAssignedSlot.Set(playerId, slotId);

		CSI_EColorTeam colorTeam = DetermineCSIColorTeam(slotData);
		csiBroadcastManager.UpdatePlayerColorTeam(playerId, colorTeam);
		CRF_SyncTeamLeaderFlag(playerId);
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] slotData
	//! \return the slot's color team: its override if set, else its default
	static CSI_EColorTeam DetermineCSIColorTeam(COA_SlotData slotData)
	{
		int colorOverride = slotData.GetColorOverride();
		if (colorOverride >= 0)
			return ToCSIColorTeam(colorOverride);

		array<int> roles = {};
		int index = -1;
		RplId groupRplId = slotData.GetSlotCurrentGroup();
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (slottingManager && groupRplId != RplId.Invalid())
		{
			foreach (int slotId : slottingManager.GetAllSlotIDsForGroup(groupRplId))
			{
				COA_SlotData groupSlot = slottingManager.GetSlotData(slotId);
				if (!groupSlot)
					continue;

				if (slotId == slotData.GetSlotId())
					index = roles.Count();

				roles.Insert(groupSlot.GetSlotRole());
			}
		}

		if (index < 0)
		{
			roles = {slotData.GetSlotRole()};
			index = 0;
		}

		return GetDefaultColorTeam(roles, index);
	}

	//------------------------------------------------------------------------------------------------
	//! Default color team by slot order: each Team Leader starts the next team (Red, Green, Blue, Yellow, then none) and the squad roles below it join that team.
	//! A squad without a Team Leader colors AR and AAR red and its other squad roles green. Every other role gets none.
	//! \param[in] roles COA_EGearRole of each slot of the squad, top first
	//! \param[in] index
	//! \return
	static CSI_EColorTeam GetDefaultColorTeam(notnull array<int> roles, int index)
	{
		if (!roles.IsIndexValid(index))
			return CSI_EColorTeam.NONE;

		COA_EGearRole role = roles[index];
		if (role != COA_EGearRole.TEAM_LEAD && !IsColorTeamRole(role))
			return CSI_EColorTeam.NONE;

		if (!roles.Contains(COA_EGearRole.TEAM_LEAD))
		{
			if (role == COA_EGearRole.AUTOMATIC_RIFLEMAN || role == COA_EGearRole.ASSISTANT_AUTOMATIC_RIFLEMAN)
				return CSI_EColorTeam.RED;

			return CSI_EColorTeam.GREEN;
		}

		int team;
		bool seenTeamLead;
		for (int i = 0; i <= index; i++)
		{
			if (roles[i] != COA_EGearRole.TEAM_LEAD)
				continue;

			if (seenTeamLead)
				team++;

			seenTeamLead = true;
		}

		switch (team)
		{
			case 0: return CSI_EColorTeam.RED;
			case 1: return CSI_EColorTeam.GREEN;
			case 2: return CSI_EColorTeam.BLUE;
			case 3: return CSI_EColorTeam.YELLOW;
		}

		return CSI_EColorTeam.NONE;
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] role
	//! \return true for the squad roles that join a color team
	static bool IsColorTeamRole(COA_EGearRole role)
	{
		switch (role)
		{
			case COA_EGearRole.AUTOMATIC_RIFLEMAN:
			case COA_EGearRole.ASSISTANT_AUTOMATIC_RIFLEMAN:
			case COA_EGearRole.GRENADIER:
			case COA_EGearRole.RIFLEMAN:
			case COA_EGearRole.RIFLEMAN_ANTITANK:
			case COA_EGearRole.RIFLEMAN_DEMO:
				return true;
		}

		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] colorTeam COA_EColorTeam
	//! \return
	static CSI_EColorTeam ToCSIColorTeam(int colorTeam)
	{
		switch (colorTeam)
		{
			case COA_EColorTeam.RED: return CSI_EColorTeam.RED;
			case COA_EColorTeam.GREEN: return CSI_EColorTeam.GREEN;
			case COA_EColorTeam.BLUE: return CSI_EColorTeam.BLUE;
			case COA_EColorTeam.YELLOW: return CSI_EColorTeam.YELLOW;
		}

		return CSI_EColorTeam.NONE;
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] colorTeam
	//! \return the matching COA_EColorTeam
	static int ToCOAColorTeam(CSI_EColorTeam colorTeam)
	{
		switch (colorTeam)
		{
			case CSI_EColorTeam.RED: return COA_EColorTeam.RED;
			case CSI_EColorTeam.GREEN: return COA_EColorTeam.GREEN;
			case CSI_EColorTeam.BLUE: return COA_EColorTeam.BLUE;
			case CSI_EColorTeam.YELLOW: return COA_EColorTeam.YELLOW;
		}

		return COA_EColorTeam.NONE;
	}

	//! Colors a slot row's icon with the slot's color team
	//! \param[in] listbox
	//! \param[in] index
	//! \param[in] slotId
	static void ApplySlotIconColor(COA_ListboxComponent listbox, int index, int slotId)
	{
		COA_SlotData slotData = COA_SlottingManager.GetInstance().GetSlotData(slotId);
		if (!slotData)
			return;

		COA_ListBoxElementComponent comp = listbox.GetCRFElementComponent(index);
		if (!comp)
			return;

		CSI_EColorTeam colorTeam = DetermineCSIColorTeam(slotData);
		comp.SetRoleIconColor(CSI_UIHelper.ConvertColorTeamToColor(colorTeam));
	}
}

//! Team leader flags follow Team Leader slots; a squad's players get its default colors again when its slots change
modded class COA_SlottingManager
{
	override void UpdateSlotPlayerID(int slotId, int playerId = -1)
	{
		COA_SlotData slotData = GetSlotData(slotId);
		int oldPlayerId;
		if (slotData)
			oldPlayerId = slotData.GetSlotCurrentPlayerId();

		super.UpdateSlotPlayerID(slotId, playerId);
		CRF_SyncTeamLeaderFlags(slotData, oldPlayerId);
	}

	override void ForceUpdateSlotPlayerID(int slotId, int newPlayerId)
	{
		COA_SlotData slotData = GetSlotData(slotId);
		int oldPlayerId;
		if (slotData)
			oldPlayerId = slotData.GetSlotCurrentPlayerId();

		super.ForceUpdateSlotPlayerID(slotId, newPlayerId);
		CRF_SyncTeamLeaderFlags(slotData, oldPlayerId);
	}

	//------------------------------------------------------------------------------------------------
	protected void CRF_SyncTeamLeaderFlags(COA_SlotData slotData, int oldPlayerId)
	{
		COA_GamemodeManager gamemodeManager = COA_GamemodeManager.GetInstance();
		if (!slotData || !gamemodeManager || !Replication.IsServer())
			return;

		int newPlayerId = slotData.GetSlotCurrentPlayerId();
		if (newPlayerId == oldPlayerId)
			return;

		gamemodeManager.CRF_SyncTeamLeaderFlag(oldPlayerId);
		gamemodeManager.CRF_SyncTeamLeaderFlag(newPlayerId);
	}

	override protected void OnSquadSlotsChanged(int groupId)
	{
		super.OnSquadSlotsChanged(groupId);

		COA_GamemodeManager gamemodeManager = COA_GamemodeManager.GetInstance();
		SCR_GroupsManagerComponent groupsManager = SCR_GroupsManagerComponent.GetInstance();
		if (!gamemodeManager || !groupsManager)
			return;

		RplId groupRplId;
		if (!COA_ReplicationHelper.GetRplId(groupsManager.FindGroup(groupId), groupRplId))
			return;

		foreach (int slotId : GetAllSlotIDsForGroup(groupRplId))
		{
			COA_SlotData slotData = GetSlotData(slotId);
			if (!slotData || slotData.GetSlotCurrentPlayerId() <= 0)
				continue;

			gamemodeManager.CRF_SyncTeamLeaderFlag(slotData.GetSlotCurrentPlayerId());
			gamemodeManager.ApplyDefaultColorTeam(slotData.GetSlotCurrentPlayerId());
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Color picks reach the players already in those slots; other members keep their colors
	//! \param[in] slotIds
	override protected void OnSlotColorsChanged(notnull array<int> slotIds)
	{
		super.OnSlotColorsChanged(slotIds);

		COA_GamemodeManager gamemodeManager = COA_GamemodeManager.GetInstance();
		if (!gamemodeManager)
			return;

		foreach (int slotId : slotIds)
		{
			COA_SlotData slotData = GetSlotData(slotId);
			if (slotData && slotData.GetSlotCurrentPlayerId() > 0)
				gamemodeManager.ApplyDefaultColorTeam(slotData.GetSlotCurrentPlayerId());
		}
	}
}

//! The popup shows CRF's default color teams for the pending slot order
modded class COA_SquadSettingsDialog
{
	override protected int GetDefaultColor(int index)
	{
		return COA_GamemodeManager.ToCOAColorTeam(COA_GamemodeManager.GetDefaultColorTeam(m_aRoles, index));
	}
}

//! A slotted player's color, icon and TL flag reset only when they join a different slot squad.
//! Groups joined on the way (while dead or respawning) don't count.
modded class CSI_PlayerDataManager
{
	override protected void OnGroupPlayerAdded(SCR_AIGroup group, PlayerId playerID)
	{
		if (!Replication.IsServer())
			return;

		// Decide once Lobby has moved the player's slot to its new squad
		GetGame().GetCallqueue().CallLater(CRF_CheckGroupChange, 0, false, group.GetGroupID(), playerID);
	}

	//------------------------------------------------------------------------------------------------
	protected void CRF_CheckGroupChange(int groupID, PlayerId playerID)
	{
		int slotGroupID = -1;
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (slottingManager)
		{
			SCR_AIGroup slotGroup = slottingManager.GetPlayerSlotGroup(playerID);
			if (slotGroup)
				slotGroupID = slotGroup.GetGroupID();
		}

		if (slotGroupID != -1 && groupID != slotGroupID)
			return;

		int lastGroupID;
		bool changed = m_mLastGroupIDs.Find(playerID, lastGroupID) && lastGroupID != groupID;
		m_mLastGroupIDs.Set(playerID, groupID);
		if (!changed)
			return;

		ClearGroupSpecificData(playerID);

		// The new squad's default color for the player's slot
		COA_GamemodeManager gamemodeManager = COA_GamemodeManager.GetInstance();
		if (slotGroupID != -1 && gamemodeManager)
			gamemodeManager.ApplyDefaultColorTeam(playerID);
	}
}
