//------------------------------------------------------------------------------------------------
// Data structure for batched slot updates to reduce network traffic
// Using individual parameters instead of complex serialization to match Enfusion's simpler RPC pattern
//------------------------------------------------------------------------------------------------

modded class COA_PlayerRplToAuthorityManager : ScriptComponent
{	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 RUNTIME VARIABLES
//=============================================================================================================================================================================================================================================================================================================================================================
	
	// Manager references
	protected SCR_MapMarkerManagerComponent m_MapMarkerManager;
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 MANAGER INITIALIZATION
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	//! Initializes all manager references needed by this component
	override protected void InitializeManagerReferences()
	{
		super.InitializeManagerReferences();
		
		m_MapMarkerManager = SCR_MapMarkerManagerComponent.GetInstance();
	}
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 CLIENT REPLICATION ACCESSORS
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	void ToggleBombPlanted(string sitePlanted, bool togglePlanted)
	{
		Rpc(RpcAsk_ToggleBombPlanted, sitePlanted, togglePlanted); 
	}
	
	//------------------------------------------------------------------------------------------------
	void ToggleRushMCOMPlanted(string mcomIdentifier, bool togglePlanted)
	{
		Print("[COA_PlayerRplToAuthorityManager] ToggleRushMCOMPlanted() called on client: " + mcomIdentifier + ", planted: " + togglePlanted + " - sending RPC");
		Rpc(RpcAsk_ToggleRushMCOMPlanted, mcomIdentifier, togglePlanted); 
	}
	
	//------------------------------------------------------------------------------------------------
	void StartRushPlantingSound()
	{
		Print("[COA_PlayerRplToAuthorityManager] StartRushPlantingSound() called on client - sending RPC");
		Rpc(RpcAsk_StartRushPlantingSound); 
	}
	
	//------------------------------------------------------------------------------------------------
	void StopRushPlantingSound()
	{
		Rpc(RpcAsk_StopRushPlantingSound); 
	}
	
	//------------------------------------------------------------------------------------------------
	void StartRushDefuseSound()
	{
		Rpc(RpcAsk_StartRushDefuseSound); 
	}
	
	//------------------------------------------------------------------------------------------------
	void StopRushDefuseSound()
	{
		Rpc(RpcAsk_StopRushDefuseSound); 
	}
	
	//------------------------------------------------------------------------------------------------
	void StopRushBombTickingSound()
	{
		Print("[COA_PlayerRplToAuthorityManager] StopRushBombTickingSound() called on client - sending RPC");
		Rpc(RpcAsk_StopRushBombTickingSound); 
	}

	//------------------------------------------------------------------------------------------------
	// Multi-use: true = plant/arm the bomb, false = defuse it.
	// Hold sounds use the generic RequestPlayPositionalSound/RequestStopPositionalSound RPCs.
	void RequestRadioExtractionSetPlanted(bool planted)
	{
		Rpc(RpcAsk_RequestRadioExtractionSetPlanted, planted);
	}

	//------------------------------------------------------------------------------------------------
	void RequestRadioExtractionSendMessage()
	{
		Rpc(RpcAsk_RequestRadioExtractionSendMessage);
	}

	//------------------------------------------------------------------------------------------------
	//! Infection special: inject an antidote dose at the crate at cratePos (CRF_InfectionAntidoteAction)
	void RequestInfectionAntidote(vector cratePos)
	{
		Rpc(RpcAsk_RequestInfectionAntidote, cratePos);
	}
	
	//------------------------------------------------------------------------------------------------
	// Broken in 1.7. Check CRF_PersistanceManager for update.
	/*
	void RequestMissionSave(string saveName)
	{
		if (SCR_Global.IsAdmin())
			Rpc(RpcAsk_RequestMissionSave, saveName);
	}
	*/
	
	//------------------------------------------------------------------------------------------------
	void ReportBug(string data, int playerID)
	{
		Rpc(RpcAsk_ReportBug, data, playerID);
	}
	
	//------------------------------------------------------------------------------------------------
	void ReportSettingsViolation(int playerId, string violationType)
	{
		Rpc(RpcAsk_ReportSettingsViolation, playerId, violationType);
	}

	//------------------------------------------------------------------------------------------------
	void RequestVehicleDepotInteraction(int playerId, int vehicleIndex, RplId depotRplId)
	{
		Rpc(RpcAsk_RequestVehicleDepotInteraction, playerId, vehicleIndex, depotRplId);
	}
	
	//------------------------------------------------------------------------------------------------
	void RemoveItem(int playerId, RplId entityID, bool logAction)
	{
		Rpc(RpcAsk_RemoveItem, playerId, entityID, logAction);
	}

	//------------------------------------------------------------------------------------------------
	//! Atomically swap a world entity the player is standing next to for a different prefab in
	//! their inventory (e.g. CRF_ToggleSatchelType). Unlike calling AddItem+RemoveItem separately,
	//! this only removes oldEntityId once the new item is confirmed inserted, and re-checks that
	//! oldEntityId still exists before doing anything - closes both an item-loss bug (inventory
	//! full -> new item discarded but old one still removed) and a duplication exploit (multiple
	//! players triggering a conversion on the same entity each getting their own copy).
	void ConvertItem(int playerId, RplId oldEntityId, string newPrefab, bool logAction)
	{
		Rpc(RpcAsk_ConvertItem, playerId, oldEntityId, newPrefab, logAction);
	}
	
	//------------------------------------------------------------------------------------------------
	void MiniArsenalRequestNewItem(int playerId, string resourceName, int slotId)
	{
		Rpc(RpcAsk_MiniArsenalRequestNewItem, playerId, resourceName, slotId);
	}
	
	//------------------------------------------------------------------------------------------------
	void MiniArsenalRequestNewWeapon(int playerId, string weapon, array<ResourceName> attachments, array<ResourceName> magazines, array<int> magazineCounts, bool isPistol)
	{
		Rpc(RpcAsk_MiniArsenalRequestNewWeapon, playerId, weapon, attachments, magazines, magazineCounts, isPistol);
	}
	
	//------------------------------------------------------------------------------------------------
	void SightArsenalRequestNewSight(int playerId, string resourceName, string type)
	{
		// Convert to indices before sending for bandwidth optimization
		int sightIndex = CRF_SightArsenalRegistry.GetSightIndex(resourceName);
		if (sightIndex < 0)
		{
			// Fallback to old method for unknown sights (mod compatibility)
			Print(string.Format("[CRF] Warning: Sight not in registry, using fallback: %1", resourceName), LogLevel.WARNING);
			Rpc(RpcAsk_SightArsenalRequestNewSight_Fallback, playerId, resourceName, type);
			return;
		}
		
		// Determine sight type from index (more reliable than type string)
		CRF_ESightType sightType = CRF_SightArsenalRegistry.GetSightTypeFromIndex(sightIndex);
		Rpc(RpcAsk_SightArsenalRequestNewSight_Optimized, playerId, sightIndex, sightType);
	}
	
	//------------------------------------------------------------------------------------------------
	void ToggleVAARRecording()
	{
		Rpc(RpcAsk_ToggleVAARRecording);
	}
	
	//------------------------------------------------------------------------------------------------
	void AddItemToTruck(RplId truckId, ResourceName resource, int amount, array<RplId> supplyItems, array<int> supplyCounts, RplId supplyArsenalId)
	{
		Rpc(RpcAsk_AddItemToTruck, truckId, resource, amount, supplyItems, supplyCounts, supplyArsenalId);
	}
	
	//------------------------------------------------------------------------------------------------
	void UpdateSupplyArsneal(RplId supplyArsnealId)
	{
		Rpc(RpcAsk_UpdateSupplyArsneal, supplyArsnealId);
	}
	
	//------------------------------------------------------------------------------------------------
	void CreateCache(RplId truckId, RplId playerId)
	{
		Rpc(RpcAsk_CreateCache, truckId, playerId);
	}
	
	//------------------------------------------------------------------------------------------------
	void RequestVehicleSupplies(RplId truckId)
	{
		Rpc(RpcAsk_RequestVehicleSupplies, truckId);
	}
	
	//------------------------------------------------------------------------------------------------
	void RearmVehicle(RplId truckId, array<RplId> supplyItems, array<int> supplyCounts, RplId rearmTruckId)
	{
		Rpc(RpcAsk_RearmVehicle, truckId, supplyItems, supplyCounts, rearmTruckId);
	}

	//------------------------------------------------------------------------------------------------
	//! Asks the server to destroy a Cache Hunt cache. The server re-checks the requesting
	//! player's faction and distance, so this is only ever a request.
	//! \param[in] cacheId RplId of the cache entity
	//! \param[in] playerId Player making the request
	void CacheHuntDestroyCache(RplId cacheId, int playerId)
	{
		Rpc(RpcAsk_CacheHuntDestroyCache, cacheId, playerId);
	}

	//------------------------------------------------------------------------------------------------
	//! Requests a JIP (Join In Progress) forward deploy to the live position of the given friendly group.
	void RequestJIPForwardDeploy(RplId groupId, int playerId)
	{
		Rpc(RpcAsk_RequestJIPForwardDeploy, groupId, playerId);
	}

	//------------------------------------------------------------------------------------------------
	void SharerMapMarkerGlobal(int markerUID, int playerId)
	{
		Faction playerFaction = SCR_FactionManager.SGetLocalPlayerFaction();
		if (!playerFaction)
			return;
		
		Rpc(RpcAsk_ShareMapMarkerGlobal, markerUID, playerFaction.GetFactionKey(), playerId);
	}
	
	//------------------------------------------------------------------------------------------------
	void ShareMapMarkers()
	{
		if (!m_MapMarkerManager)
			m_MapMarkerManager = SCR_MapMarkerManagerComponent.GetInstance();
		
		if (!m_MapMarkerManager)
			return;
		
		array<int> markerUIDs = {};
		foreach (SCR_MapMarkerBase marker: m_MapMarkerManager.GetStaticMarkers())
		{
			if (marker.m_bIsShared)
				markerUIDs.Insert(marker.GetMarkerID());
		}
		
		Rpc(RpcAsk_ShareMapMarkers,markerUIDs, SCR_PlayerController.GetLocalPlayerId());
	}
	
	//------------------------------------------------------------------------------------------------
	void RequestGlobalMarkerRefresh()
	{
		Rpc(RpcAsk_RequestGlobalMarkerRefresh, SCR_PlayerController.GetLocalPlayerId());
	}

	//------------------------------------------------------------------------------------------------
	//! Sent when the AAR screen opens: the server replies with the website mission link and every
	//! map marker of every faction (see CRF_AARManager.SendAARDataToPlayer)
	void RequestAARData()
	{
		Rpc(RpcAsk_RequestAARData);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestAARData()
	{
		LogTelemetry("RpcAsk_RequestAARData", 0);

		// Only once the round is actually over - this reveals every faction's map markers
		if (!m_Gamemode || m_Gamemode.m_GamemodeState != COA_EGamemodeState.AAR)
			return;

		CRF_AARManager.GetInstance().SendAARDataToPlayer(GetCallerPlayerId());
	}

	//------------------------------------------------------------------------------------------------
	//! Admin only (checked on the server). See CRF_SlotBalancer.
	//! \param reset reopen what the balancer locked instead of balancing
	void RequestBalanceSlots(bool reset)
	{
		Rpc(RpcAsk_RequestBalanceSlots, reset);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestBalanceSlots(bool reset)
	{
		LogTelemetry("RpcAsk_RequestBalanceSlots", COA_BandwidthTelemetryManager.EstimateSize_Bool());

		if (!IsCallerAdmin() || !m_Gamemode)
			return;

		int callerId = GetCallerPlayerId();
		string message;
		if (reset)
		{
			int reopened = CRF_SlotBalancer.GetInstance().Reset();
			message = string.Format("%1 reset slot balancing - %2 slots reopened", GetCallerName(), reopened);
		}
		else
		{
			string summary;
			if (!CRF_SlotBalancer.GetInstance().Balance(summary))
			{
				if (m_RplBroadcastManager)
					m_RplBroadcastManager.SendHint("Slots can't be balanced: the mission has no slot ratio, or the round has started.", callerId);

				return;
			}

			message = string.Format("%1 balanced slots: %2", GetCallerName(), summary);
		}

		if (!m_RplBroadcastManager)
			return;

		m_RplBroadcastManager.SendHint(message, callerId);
		m_RplBroadcastManager.LogAdminAction(message, callerId, false, COA_EAdminLogLevel.Medium);
	}

	//------------------------------------------------------------------------------------------------
	//! AAR screen: join (recreating if needed) the caller's group voice channel
	void RequestGroupVoiceChannel()
	{
		Rpc(RpcAsk_RequestGroupVoiceChannel);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestGroupVoiceChannel()
	{
		LogTelemetry("RpcAsk_RequestGroupVoiceChannel", 0);

		if (!m_Gamemode || m_Gamemode.m_GamemodeState != COA_EGamemodeState.AAR)
			return;

		CRF_AARManager.GetInstance().OpenGroupChannel(GetCallerPlayerId());
	}

	//------------------------------------------------------------------------------------------------
	//! AAR form: ask for this player's saved review and the leaders they can rate
	void RequestAARReviewForm()
	{
		Rpc(RpcAsk_RequestAARReviewForm);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestAARReviewForm()
	{
		LogTelemetry("RpcAsk_RequestAARReviewForm", 0);

		if (!m_Gamemode || m_Gamemode.m_GamemodeState != COA_EGamemodeState.AAR)
			return;

		CRF_AARManager.GetInstance().LoadReviewForm(GetCallerPlayerId());
	}

	//------------------------------------------------------------------------------------------------
	//! AAR form: the player's written review (packed by CRF_AARReviewData.Pack), posted to the website
	void SubmitAARReview(array<string> strings, array<int> ints)
	{
		Rpc(RpcAsk_SubmitAARReview, strings, ints);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_SubmitAARReview(array<string> strings, array<int> ints)
	{
		LogTelemetry("RpcAsk_SubmitAARReview", COA_BandwidthTelemetryManager.EstimateSize_StringArray(strings) + COA_BandwidthTelemetryManager.EstimateSize_IntArray(ints));

		if (!m_Gamemode || m_Gamemode.m_GamemodeState != COA_EGamemodeState.AAR)
			return;

		CRF_AARManager.GetInstance().SubmitReview(GetCallerPlayerId(), CRF_AARReviewData.Unpack(strings, ints));
	}

	//------------------------------------------------------------------------------------------------
	//! AAR screen: the local player's 1-5 rating of the round, forwarded to the website
	void SubmitMissionRating(int rating)
	{
		Rpc(RpcAsk_SubmitMissionRating, rating);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_SubmitMissionRating(int rating)
	{
		LogTelemetry("RpcAsk_SubmitMissionRating", COA_BandwidthTelemetryManager.EstimateSize_Int());

		if (!m_Gamemode || m_Gamemode.m_GamemodeState != COA_EGamemodeState.AAR)
			return;

		CRF_AARManager.GetInstance().SubmitRating(GetCallerPlayerId(), rating);
	}

	//------------------------------------------------------------------------------------------------
	//! Game Master player list: move the caller's editor camera to a player the caller's client has
	//! not streamed in (see CRF_ZeusPlayerList.FocusCameraOnPlayer)
	void RequestZeusCameraToPlayer(int targetPlayerId)
	{
		Rpc(RpcAsk_RequestZeusCameraToPlayer, targetPlayerId);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestZeusCameraToPlayer(int targetPlayerId)
	{
		LogTelemetry("RpcAsk_RequestZeusCameraToPlayer", 4);

		// This reveals where any player is
		SCR_EditorModeEntity modeEntity = GetCallerZeusMode();
		if (!modeEntity)
			return;

		IEntity target = GetGame().GetPlayerManager().GetPlayerControlledEntity(targetPlayerId);
		if (!target)
			return;

		SCR_CameraEditorComponent cameraManager = SCR_CameraEditorComponent.Cast(modeEntity.FindComponent(SCR_CameraEditorComponent));
		if (cameraManager)
			cameraManager.TeleportEditorCamera(target.GetOrigin());
	}

	//------------------------------------------------------------------------------------------------
	//! Game Master player list: which players have an open admin ticket, so their names can be
	//! highlighted. Only the player IDs are sent - never the ticket messages.
	void RequestZeusTicketHolders()
	{
		Rpc(RpcAsk_RequestZeusTicketHolders);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestZeusTicketHolders()
	{
		LogTelemetry("RpcAsk_RequestZeusTicketHolders", 0);

		if (!GetCallerZeusMode())
			return;

		COA_AdminMenuManager adminMenuManager = COA_AdminMenuManager.GetInstance();
		COA_PlayerRplToOwnerManager ownerManager = COA_PlayerRplToOwnerManager.GetForPlayer(GetCallerPlayerId());
		if (!adminMenuManager || !ownerManager)
			return;

		ownerManager.ReceiveZeusTicketHolders(adminMenuManager.GetOpenTickets());
	}

	//------------------------------------------------------------------------------------------------
	//! Game Master player list quick action: move a player to the Game Master's camera position
	void RequestZeusTeleportPlayer(int targetPlayerId, vector position)
	{
		Rpc(RpcAsk_RequestZeusTeleportPlayer, targetPlayerId, position);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestZeusTeleportPlayer(int targetPlayerId, vector position)
	{
		LogTelemetry("RpcAsk_RequestZeusTeleportPlayer", COA_BandwidthTelemetryManager.EstimateSize_Int() + COA_BandwidthTelemetryManager.EstimateSize_Vector());

		if (!GetCallerZeusMode() || !SCR_Global.IsPositionWithinTerrainBounds(position))
			return;

		IEntity target = GetGame().GetPlayerManager().GetPlayerControlledEntity(targetPlayerId);
		if (!target || COA_EntityHelper.IsSpectator(target))
			return;

		// In a vehicle the whole vehicle moves, which only the server can do; on foot the player's
		// own client moves the character (same split as the vanilla editor's player teleport)
		if (target.GetRootParent() != target)
			SCR_Global.TeleportPlayer(targetPlayerId, position, SCR_EPlayerTeleportedReason.FAST_TRAVEL);
		else
			m_RplBroadcastManager.TeleportPlayerToPosition(targetPlayerId, position);

		LogZeusAction(string.Format("%1 teleported %2 to their camera", GetCallerName(), GetGame().GetPlayerManager().GetPlayerName(targetPlayerId)), targetPlayerId);
	}

	//------------------------------------------------------------------------------------------------
	//! Game Master player list quick action: fully heal a player
	void RequestZeusHeal(int targetPlayerId)
	{
		Rpc(RpcAsk_RequestZeusHeal, targetPlayerId);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestZeusHeal(int targetPlayerId)
	{
		LogTelemetry("RpcAsk_RequestZeusHeal", COA_BandwidthTelemetryManager.EstimateSize_Int());

		if (!GetCallerZeusMode())
			return;

		IEntity target = GetGame().GetPlayerManager().GetPlayerControlledEntity(targetPlayerId);
		if (!target)
			return;

		SCR_DamageManagerComponent damageComponent = SCR_DamageManagerComponent.Cast(target.FindComponent(SCR_DamageManagerComponent));
		if (!damageComponent)
			return;

		damageComponent.FullHeal();
		damageComponent.SetHealthScaled(1);

		LogZeusAction(string.Format("%1 healed %2", GetCallerName(), GetGame().GetPlayerManager().GetPlayerName(targetPlayerId)), targetPlayerId);
	}

	//------------------------------------------------------------------------------------------------
	//! Game Master player list quick action: take a player out of their slot and put them in
	//! spectator. Their body is removed and the slot opens up again.
	void RequestZeusSendToSpectator(int targetPlayerId)
	{
		Rpc(RpcAsk_RequestZeusSendToSpectator, targetPlayerId);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestZeusSendToSpectator(int targetPlayerId)
	{
		LogTelemetry("RpcAsk_RequestZeusSendToSpectator", COA_BandwidthTelemetryManager.EstimateSize_Int());

		if (!GetCallerZeusMode() || !m_SlottingManager || !m_Gamemode)
			return;

		// Not for other Game Masters / admins
		if (SCR_Global.IsAdmin(targetPlayerId))
			return;

		int slotId = m_SlottingManager.GetPlayerSlotID(targetPlayerId);
		if (slotId < 0)
			return;

		// Vacating the slot deletes its character (COA_SlotData.SetSlotCurrentPlayerId -> CleanupCharacterFromSlot)
		m_SlottingManager.UpdateSlotPlayerID(slotId, 0);
		m_Gamemode.QueuePlayerInitialization(targetPlayerId, false);

		m_RplBroadcastManager.SendHint("A Game Master has moved you to spectator.", targetPlayerId);
		LogZeusAction(string.Format("%1 sent %2 to spectator", GetCallerName(), GetGame().GetPlayerManager().GetPlayerName(targetPlayerId)), targetPlayerId);
	}

	//------------------------------------------------------------------------------------------------
	protected string GetCallerName()
	{
		return GetGame().GetPlayerManager().GetPlayerName(GetCallerPlayerId());
	}

	//------------------------------------------------------------------------------------------------
	protected void LogZeusAction(string message, int targetPlayerId)
	{
		if (m_RplBroadcastManager)
			m_RplBroadcastManager.LogAdminAction(message, targetPlayerId, false, COA_EAdminLogLevel.Medium);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: the caller's current editor mode, if they have the editor open in Game Master (EDIT)
	//! or admin mode - the permission check for the Game Master player list's requests
	protected SCR_EditorModeEntity GetCallerZeusMode()
	{
		SCR_EditorManagerCore core = SCR_EditorManagerCore.Cast(SCR_EditorManagerCore.GetInstance(SCR_EditorManagerCore));
		if (!core)
			return null;

		SCR_EditorManagerEntity editorManager = core.GetEditorManager(GetCallerPlayerId());
		if (!editorManager || !editorManager.IsOpened())
			return null;

		SCR_EditorModeEntity modeEntity = editorManager.GetCurrentModeEntity();
		if (!modeEntity || !modeEntity.IsOpened())
			return null;

		EEditorMode mode = modeEntity.GetModeType();
		if (mode != EEditorMode.EDIT && mode != EEditorMode.ADMIN)
			return null;

		return modeEntity;
	}

	//------------------------------------------------------------------------------------------------
	void RequestSupplyUpdate(RplId supplyArsenalId)
	{
		Rpc(RpcDo_RequestSupplyUpdate, supplyArsenalId);
	}
	
	//------------------------------------------------------------------------------------------------
	void RegisterPlayerForLottery(int playerId, string factionKey, string squadFilter)
	{
		Rpc(RpcAsk_RegisterPlayerForLottery, playerId, factionKey, squadFilter);
	}

	
	//------------------------------------------------------------------------------------------------
	void RunSlotLottery(int requestingPlayerId)
	{
		Rpc(RpcAsk_RunSlotLottery, requestingPlayerId);
	}
	
	//------------------------------------------------------------------------------------------------
	void ClearSlotLottery(int requestingPlayerId)
	{
		Rpc(RpcAsk_ClearSlotLottery, requestingPlayerId);
	}

	//------------------------------------------------------------------------------------------------
	void RequestObjectiveTaskComplete(int taskIndex, int completingSide = 0)
	{
		Rpc(RpcAsk_RequestObjectiveTaskComplete, taskIndex, completingSide);
	}

	//------------------------------------------------------------------------------------------------
	// Tells the server to set the per-object state on the task at taskIndex.
	// The server calls SetTaskObjectState() which replicates to all clients and
	// fires the handler's OnObjectStateChangedServer (for countdowns and sounds).
	void RequestTaskObjectSetState(int taskIndex, int newState, int planterSide = 0)
	{
		Rpc(RpcAsk_RequestTaskObjectSetState, taskIndex, newState, planterSide);
	}

	//------------------------------------------------------------------------------------------------
	// Tells the server to broadcast a 3D positional sound to all clients at the given world position.
	// Position is read by the caller from the relevant entity — no task index needed.
	void RequestPlayPositionalSound(string soundResource, string soundEvent, vector position)
	{
		Rpc(RpcAsk_RequestPlayPositionalSound, soundResource, soundEvent, position);
	}

	//------------------------------------------------------------------------------------------------
	// Tells the server to stop a previously broadcast positional sound on all clients.
	void RequestStopPositionalSound(string soundEvent)
	{
		Rpc(RpcAsk_RequestStopPositionalSound, soundEvent);
	}

	//------------------------------------------------------------------------------------------------
	//! Asks the server to pick up a Capture The Flag flag on behalf of playerId. The server
	//! re-validates ownership/faction rules in CRF_CTFGamemodeManager.TryPickUpFlag(), so this
	//! is only ever a request.
	void RequestCTFFlagPickup(int playerId, RplId flagRplId)
	{
		Rpc(RpcAsk_RequestCTFFlagPickup, playerId, flagRplId);
	}

	//------------------------------------------------------------------------------------------------
	//! Rally garage: repaint the car the caller is driving. The server checks they're at its wheel
	//! and it is still held at the start (CRF_RallyStageGamemodeComponent.RequestPaint)
	void RequestRallyPaint(RplId carId, int paint)
	{
		Rpc(RpcAsk_RequestRallyPaint, carId, paint);
	}

	//------------------------------------------------------------------------------------------------
	//! Tank Battle: the caller wants this tank (index in their side's list). The server checks the
	//! limit and that they're alive on foot (CRF_TankBattleGamemodeComponent.RequestTank)
	void RequestTankBattleTank(int option)
	{
		Rpc(RpcAsk_RequestTankBattleTank, option);
	}

//=============================================================================================================================================================================================================================================================================================================================================================
//	 REPLICATION METHODS
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	//! Match slots to the event: a player claiming a slot for themselves is checked against the
	//! website event's roster first. Admins, and anyone leaving a slot, go straight through.
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected override void RpcAsk_UpdateSlotPlayerID(int slotId, int playerId)
	{
		int callerId = GetCallerPlayerId();
		CRF_EventRoster eventRoster = CRF_EventRoster.GetInstance();
		if (eventRoster && m_Gamemode && m_Gamemode.m_bMatchSlotsToEvent && callerId > 0 && playerId == callerId && !IsCallerAdmin())
		{
			COA_SlotData slotData = m_SlottingManager.GetSlotData(slotId);
			string refusal;
			if (slotData && !eventRoster.CanTakeSlot(callerId, slotData, m_SlottingManager, refusal))
			{
				m_RplBroadcastManager.SendHint(refusal, callerId);
				return;
			}
		}

		super.RpcAsk_UpdateSlotPlayerID(slotId, playerId);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected override void RpcAsk_RequestAdvanceGamemodeState(bool overriden, string winningFaction)
	{
		if (!IsCallerAdmin())
			return;

		// Telemetry: bool
		LogTelemetry("RpcAsk_RequestAdvanceGamemodeState", COA_BandwidthTelemetryManager.EstimateSize_Bool());
		
		// Set winning faction on the server where the log file handle exists
		if (winningFaction != "")
		{
			CRF_LoggingManager loggingManager = CRF_LoggingManager.GetInstance();
			if (loggingManager)
				loggingManager.SetWinningFaction(winningFaction, "manual");
		}
		
		m_Gamemode.AdvanceGamemodeState(overriden);
	}

	//------------------------------------------------------------------------------------------------
	//! Admin menu > End with result: log the winner (or DRAW) the same way /aar does, before the AAR
	//! transition flushes the stats (winner flag/XP bonus) and broadcasts the outro. The admin's result
	//! line, when given, replaces "manual" as the logged reason, so the website shows e.g.
	//! "BLUFOR win (Survivors extracted)" / "Draw (Time ran out)".
	override protected void RecordMissionResult(string outcome, string resultNote)
	{
		super.RecordMissionResult(outcome, resultNote);

		CRF_LoggingManager loggingManager = CRF_LoggingManager.GetInstance();
		if (!loggingManager)
			return;

		string method = "manual";
		if (!resultNote.IsEmpty())
			method = resultNote;

		loggingManager.SetWinningFaction(outcome, method);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_ToggleBombPlanted(string sitePlanted, bool togglePlanted)
	{
		// Telemetry: string + bool
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_String(sitePlanted);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
		LogTelemetry("RpcAsk_ToggleBombPlanted", bytes);
		
		CRF_SearchAndDestroyGamemodeManager.Cast(GetGame().GetGameMode().FindComponent(CRF_SearchAndDestroyGamemodeManager)).ToggleBombPlanted(sitePlanted, togglePlanted);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_ToggleRushMCOMPlanted(string mcomIdentifier, bool togglePlanted)
	{
		// Telemetry: string + bool
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_String(mcomIdentifier);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
		LogTelemetry("RpcAsk_ToggleRushMCOMPlanted", bytes);
		
		Print("[COA_PlayerRplToAuthorityManager] RpcAsk_ToggleRushMCOMPlanted received: " + mcomIdentifier + ", planted: " + togglePlanted);
		CRF_RushGamemodeManager rushGamemode = CRF_RushGamemodeManager.Cast(GetGame().GetGameMode().FindComponent(CRF_RushGamemodeManager));
		if (rushGamemode)
			rushGamemode.ToggleMCOMPlanted(mcomIdentifier, togglePlanted);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_StartRushPlantingSound()
	{
		// Telemetry: no parameters
		LogTelemetry("RpcAsk_StartRushPlantingSound", 0);
		
		Print("[COA_PlayerRplToAuthorityManager] RpcAsk_StartRushPlantingSound received on server");
		CRF_RushGamemodeManager rushGamemode = CRF_RushGamemodeManager.Cast(GetGame().GetGameMode().FindComponent(CRF_RushGamemodeManager));
		if (rushGamemode)
			rushGamemode.PlayPlantingSound();
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_StopRushPlantingSound()
	{
		// Telemetry: no parameters
		LogTelemetry("RpcAsk_StopRushPlantingSound", 0);
		
		CRF_RushGamemodeManager rushGamemode = CRF_RushGamemodeManager.Cast(GetGame().GetGameMode().FindComponent(CRF_RushGamemodeManager));
		if (rushGamemode)
		{
			rushGamemode.StopPlantingSound();
		}
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_StartRushDefuseSound()
	{
		// Telemetry: no parameters
		LogTelemetry("RpcAsk_StartRushDefuseSound", 0);
		
		CRF_RushGamemodeManager rushGamemode = CRF_RushGamemodeManager.Cast(GetGame().GetGameMode().FindComponent(CRF_RushGamemodeManager));
		if (rushGamemode)
		{
			rushGamemode.PlayDefuseSound();
		}
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_StopRushDefuseSound()
	{
		// Telemetry: no parameters
		LogTelemetry("RpcAsk_StopRushDefuseSound", 0);
		
		CRF_RushGamemodeManager rushGamemode = CRF_RushGamemodeManager.Cast(GetGame().GetGameMode().FindComponent(CRF_RushGamemodeManager));
		if (rushGamemode)
		{
			rushGamemode.StopDefuseSound();
		}
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_StopRushBombTickingSound()
	{
		// Telemetry: no parameters
		LogTelemetry("RpcAsk_StopRushBombTickingSound", 0);
		
		Print("[COA_PlayerRplToAuthorityManager] RpcAsk_StopRushBombTickingSound received on server");
		CRF_RushGamemodeManager rushGamemode = CRF_RushGamemodeManager.Cast(GetGame().GetGameMode().FindComponent(CRF_RushGamemodeManager));
		if (rushGamemode)
		{
			Print("[COA_PlayerRplToAuthorityManager] Calling rushGamemode.StopBombTickingSound()");
			rushGamemode.StopBombTickingSound();
		}
		else
		{
			Print("[COA_PlayerRplToAuthorityManager] Rush gamemode manager not found!");
		}
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestRadioExtractionSetPlanted(bool planted)
	{
		// Telemetry: bool
		LogTelemetry("RpcAsk_RequestRadioExtractionSetPlanted", COA_BandwidthTelemetryManager.EstimateSize_Bool());

		CRF_RadioExtraction radioExtraction = CRF_RadioExtraction.GetInstance();
		if (!radioExtraction)
			return;

		if (planted)
			radioExtraction.PlantBomb();
		else
			radioExtraction.DefuseBomb();
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestRadioExtractionSendMessage()
	{
		// Telemetry: no parameters
		LogTelemetry("RpcAsk_RequestRadioExtractionSendMessage", 0);

		CRF_RadioExtraction radioExtraction = CRF_RadioExtraction.GetInstance();
		if (radioExtraction)
			radioExtraction.SendExtractionMessage();
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestInfectionAntidote(vector cratePos)
	{
		LogTelemetry("RpcAsk_RequestInfectionAntidote", COA_BandwidthTelemetryManager.EstimateSize_Vector());

		// The caller comes from this controller, never from the client; the component checks they're at a crate
		CRF_InfectionGamemodeComponent infection = CRF_InfectionGamemodeComponent.GetInstance();
		if (infection)
			infection.UseAntidote(GetCallerPlayerId(), cratePos);
	}
	
	//------------------------------------------------------------------------------------------------
	// Broken in 1.7. Check CRF_PersistanceManager for update.
	/*
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestMissionSave(string saveName)
	{
		// Telemetry: string
		LogTelemetry("RpcAsk_RequestMissionSave", COA_BandwidthTelemetryManager.EstimateSize_String(saveName));
		
		// Get persistence manager and trigger save
		CRF_PersistenceManager persistenceManager = CRF_PersistenceManager.GetInstance();
		if (persistenceManager)
		{
			persistenceManager.TriggerManualSave(saveName);
		}
		else
		{
			Print("[COA_PlayerRplToAuthorityManager] Persistence manager not available", LogLevel.ERROR);
		}
	}
	*/
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_ReportBug(string data, int playerID)
	{
		playerID = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		// Telemetry: string + int
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_String(data);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Int();
		LogTelemetry("RpcAsk_SendAdminMessage", bytes);
		
		string playerName = GetGame().GetPlayerManager().GetPlayerName(playerID);

		// Setup rest call
		RestApi rest = GetGame().GetRestApi();
		if (!rest)
			return;
	
		RestContext restContext = rest.GetContext("https://api.github.com/");
		string token = CRF_BugReportConfig.GetToken();
		string repo = CRF_BugReportConfig.GetRepo();
		
		// Setup headers
		restContext.SetHeaders(string.Format("Authorization, Bearer %1,Accept,application/vnd.github+json,Content-Type,application/json", token));
		
		// Collect mission details
		string missionName = "Unknown Mission";
		string missionAuthor = "Unknown";
		string time = COA_AdminMenuManager.GetFormattedTimestamp();
		SCR_MissionHeader header = SCR_MissionHeader.Cast(GetGame().GetMissionHeader());
		if (header)
			missionAuthor = header.m_sAuthor;
		if (GetGame().GetMissionName())
			missionName = GetGame().GetMissionName();
		
		// Collect gearset details
		COA_EGearRole gearSet = COA_RoleHelper.ResourceToRole(COA_SlottingManager.GetInstance().GetPlayerSlotResource(playerID));
		string gearSetName = SCR_Enum.GetEnumName(COA_EGearRole, gearSet);
		
		// Collect slot info
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		
		FactionKey faction = slottingManager.GetPlayerSlotFaction(playerID).GetFactionKey();
		int slotID = slottingManager.GetPlayerSlotID(playerID);
		string slotGroup = slottingManager.GetPlayerSlotGroup(playerID).GetCustomNameWithOriginal();
		
		// Set title and body
		string title = string.Format("[CRF General Bug] During %1 by %2", missionName, playerName);
		string body = string.Format("%1 \\n\\n Reported by %2 at %3 \\n\\n Role: %4 \\n Group: %5 | %6 \\n Mission: %7 by %8", data, playerName, time, gearSetName, slotGroup, faction, missionName, missionAuthor);
		
		// UP!
		string payload = string.Format("{\"title\": \"%1\", \"body\": \"%2\"}", title, body);
		
		// SEND IT!
		restContext.POST(null, repo, payload);
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestVehicleDepotInteraction(int playerId, int vehicleIndex, RplId depotRplId)
	{
		// Telemetry: 2 ints + RplId
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int() * 2;
		bytes += COA_BandwidthTelemetryManager.EstimateSize_RplId();
		LogTelemetry("RpcAsk_RequestVehicleDepotInteraction", bytes);
		
		RplComponent rplComponent = RplComponent.Cast(Replication.FindItem(depotRplId));
		if (!rplComponent)
			return;
		
		IEntity depotEntity = rplComponent.GetEntity();
		if (!depotEntity)
			return;
		
		CRF_VehicleDepot depotComponent = CRF_VehicleDepot.Cast(depotEntity.FindComponent(CRF_VehicleDepot));
		if (!depotComponent)
			return;
		
		// Check if viewing/supply update (special values)
		if (playerId == -1 || vehicleIndex == -1)
		{
			// Only refresh supplies for viewing notifications - spawning handles supply updates automatically
			depotComponent.NotifyPlayerViewing();
			return;
		}
		
		// If not viewing/supply update, is spawnvehicle request - always for the sender,
		// never a client-supplied player ID
		depotComponent.SpawnVehicle(GetCallerPlayerId(), vehicleIndex);
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RemoveItem(int playerId, RplId entityID, bool logAction)
	{
		if (!IsCallerSelfOrStaff(playerId))
			return;

		// Telemetry: int + RplId + bool
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_RplId();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
		LogTelemetry("RpcAsk_RemoveItem", bytes);
		
		if (playerId == 0)
			return;
		
		RplComponent rplComp = RplComponent.Cast(Replication.FindItem(entityID));
		if (!rplComp)
			return;
			
		IEntity entity = rplComp.GetEntity();
		if (!entity)
			return;
		
		ResourceName prefab = entity.GetPrefabData().GetPrefabName();

		if (logAction && !prefab.IsEmpty())
		{
			string itemName = prefab.Substring(prefab.LastIndexOf("/") + 1, prefab.LastIndexOf(".") - prefab.LastIndexOf("/") - 1);
			string playerName = GetGame().GetPlayerManager().GetPlayerName(playerId);
			string logMessage = string.Format("%2 was added to %1's inventory", playerName, itemName);
			m_RplBroadcastManager.LogAdminAction(logMessage, playerId, true, COA_EAdminLogLevel.Medium);
		}

		SCR_EntityHelper.DeleteEntityAndChildren(entity);
	}

	//------------------------------------------------------------------------------------------------
	protected const float CONVERT_ITEM_MAX_DISTANCE_M = 5.0;

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_ConvertItem(int playerId, RplId oldEntityId, string newPrefab, bool logAction)
	{
		playerId = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		// Telemetry: int + RplId + string + bool
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_RplId();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_String(newPrefab);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
		LogTelemetry("RpcAsk_ConvertItem", bytes);

		if (playerId == 0 || newPrefab.IsEmpty())
			return;

		// If another request already converted/removed this entity (e.g. a second player
		// triggering the same conversion, or a stale/duplicate request), there is nothing left
		// to convert - bail instead of spawning a duplicate item.
		RplComponent oldRplComp = RplComponent.Cast(Replication.FindItem(oldEntityId));
		if (!oldRplComp)
			return;

		IEntity oldEntity = oldRplComp.GetEntity();
		if (!oldEntity)
			return;

		IEntity entity = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
		if (!entity)
			return;

		if (vector.DistanceSq(entity.GetOrigin(), oldEntity.GetOrigin()) > CONVERT_ITEM_MAX_DISTANCE_M * CONVERT_ITEM_MAX_DISTANCE_M)
			return;

		SCR_InventoryStorageManagerComponent entityInventoryManager = SCR_InventoryStorageManagerComponent.Cast(entity.FindComponent(SCR_InventoryStorageManagerComponent));
		if (!entityInventoryManager)
			return;

		EntitySpawnParams spawnParams = new EntitySpawnParams();
		spawnParams.TransformMode = ETransformMode.WORLD;
		spawnParams.Transform[3] = entity.GetOrigin();

		Resource resource = Resource.Load(newPrefab);
		IEntity resourceSpawned = GetGame().SpawnEntityPrefab(resource, GetGame().GetWorld(), spawnParams);
		if (!resourceSpawned)
			return;

		if (!entityInventoryManager.TryInsertItem(resourceSpawned))
		{
			// No room for the new item - bail WITHOUT touching oldEntity, so the player keeps
			// what they already had instead of losing it.
			SCR_EntityHelper.DeleteEntityAndChildren(resourceSpawned);
			return;
		}

		if (logAction)
		{
			ResourceName oldPrefab = oldEntity.GetPrefabData().GetPrefabName();
			if (!oldPrefab.IsEmpty())
			{
				string itemName = oldPrefab.Substring(oldPrefab.LastIndexOf("/") + 1, oldPrefab.LastIndexOf(".") - oldPrefab.LastIndexOf("/") - 1);
				string playerName = GetGame().GetPlayerManager().GetPlayerName(playerId);
				string logMessage = string.Format("%2 was converted in %1's inventory", playerName, itemName);
				m_RplBroadcastManager.LogAdminAction(logMessage, playerId, true, COA_EAdminLogLevel.Medium);
			}
		}

		// Only remove the original now that the new item is confirmed in the player's inventory.
		// Deleting it synchronously here (rather than via a separate RPC) closes the duplication
		// window: a racing RpcAsk_ConvertItem for the same oldEntityId will find it already gone
		// via the Replication.FindItem check above.
		SCR_EntityHelper.DeleteEntityAndChildren(oldEntity);
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_ReportSettingsViolation(int playerId, string violationType)
	{
		playerId = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		// Telemetry: int + string
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_String(violationType);
		LogTelemetry("RpcAsk_ReportSettingsViolation", bytes);
		
		// Get player name on server
		string playerName = GetGame().GetPlayerManager().GetPlayerName(playerId);
		
		// Create violation message
		string message = string.Format("[SETTINGS VIOLATION] Player: %1 (ID: %2) attempted to modify display settings - %3", 
			playerName, playerId, violationType);
		
		// Log to admin action logs
		LogAdminAction(message, playerId, false, COA_EAdminLogLevel.High);

		// Also log to server console
		Print(message, LogLevel.WARNING);
	}

	//------------------------------------------------------------------------------------------------
	// Mini arsenal request validation (see CRF_MiniArsenalCatalog). The client lists are only a
	// convenience: the server checks the request against the faction gear script for the caller role,
	// that the arsenal is open (safe start or respawn grace period), and a per-player cooldown.
	protected float m_fMiniArsenalNextRequest;

	//------------------------------------------------------------------------------------------------
	//! \return the caller gear script if they may use the mini arsenal right now, else null
	protected COA_GearScriptConfig GetMiniArsenalConfig(int playerId, bool forWeapon, out COA_EGearRole role)
	{
		IEntity player = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
		Faction faction = SCR_FactionManager.SGetPlayerFaction(playerId);
		if (!player || !player.GetPrefabData() || !faction || !m_Gamemode)
			return null;

		COA_GearScriptContainer container = m_Gamemode.GetGearScriptSettings(faction.GetFactionKey());
		if (!container || !container.m_bEnableMiniArsenal || (forWeapon && !container.m_bEnableMiniWeaponArsenal))
			return null;

		COA_SafestartManager safestart = COA_SafestartManager.GetInstance();
		bool open = (safestart && safestart.GetSafestartStatus()) || !COA_PlayerController.IsGracePeriodOverForPlayer(playerId);
		if (!open)
		{
			if (m_RplBroadcastManager)
				m_RplBroadcastManager.SendHint("The mini arsenal is only available during safe start.", playerId);
			return null;
		}

		float now = GetGame().GetWorld().GetWorldTime();
		if (now < m_fMiniArsenalNextRequest)
			return null;
		m_fMiniArsenalNextRequest = now + CRF_MiniArsenalCatalog.REQUEST_COOLDOWN_MS;

		role = COA_RoleHelper.ResourceToRole(player.GetPrefabData().GetPrefabName());
		return CRF_MiniArsenalCatalog.GetConfig(faction.GetFactionKey());
	}

	//------------------------------------------------------------------------------------------------
	protected void ReportMiniArsenalViolation(int playerId, string what)
	{
		string message = string.Format("%1 requested %2 from the mini arsenal, which is not in the gear list for their role - request ignored",
			GetGame().GetPlayerManager().GetPlayerName(playerId), what);
		Print("[CRF] " + message, LogLevel.WARNING);
		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (broadcastManager)
			broadcastManager.LogAdminAction(message, playerId, false, COA_EAdminLogLevel.High);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_MiniArsenalRequestNewItem(int playerId, string newResource, int slotId)
	{
		playerId = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		// Telemetry: 2 ints + string
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int() * 2;
		bytes += COA_BandwidthTelemetryManager.EstimateSize_String(newResource);
		LogTelemetry("RpcAsk_MiniArsenalRequestNewItem", bytes);

		COA_EGearRole arsenalRole;
		COA_GearScriptConfig arsenalConfig = GetMiniArsenalConfig(playerId, false, arsenalRole);
		if (!arsenalConfig)
			return;

		if (!CRF_MiniArsenalCatalog.IsClothingAllowed(arsenalConfig, arsenalRole, slotId, newResource))
		{
			ReportMiniArsenalViolation(playerId, newResource);
			return;
		}
		
		IEntity player = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
		if (!player)
			return;
		
		Resource itemResource = Resource.Load(newResource);
		if (!itemResource || !itemResource.IsValid())
			return;

		EntitySpawnParams params = new EntitySpawnParams();
		player.GetTransform(params.Transform);
		
		SCR_InventoryStorageManagerComponent invManager = SCR_InventoryStorageManagerComponent.Cast(player.FindComponent(SCR_InventoryStorageManagerComponent));
		BaseInventoryStorageComponent invComponent = BaseInventoryStorageComponent.Cast(player.FindComponent(BaseInventoryStorageComponent));
		if (!invManager || !invComponent)
			return;

		IEntity newItem = GetGame().SpawnEntityPrefab(itemResource, null, params);
		if (!newItem)
			return;

		if (slotId < 0)
		{
			SCR_EntityHelper.DeleteEntityAndChildren(newItem);
			return;
		}

		IEntity oldItem = invComponent.Get(slotId);
		if (!oldItem)
		{
			if (!invManager.TryInsertItem(newItem))
				SCR_EntityHelper.DeleteEntityAndChildren(newItem);
			return;
		}
		BaseInventoryStorageComponent oldStorageComp = BaseInventoryStorageComponent.Cast(oldItem.FindComponent(BaseInventoryStorageComponent));
		ref array<IEntity> pouches = {};
		if (oldStorageComp)
			oldStorageComp.GetAll(pouches);
		ref array<ResourceName> items = {};
		//Wow I hate this, gotta scan through all the pouchs cause GetAll, in fact, does not get all :O
		foreach (IEntity pouch: pouches)
		{
			if (!pouch || !pouch.GetPrefabData())
				continue;

			if (!pouch.FindComponent(BaseInventoryStorageComponent))
			{
				items.Insert(pouch.GetPrefabData().GetPrefabName());
				continue;
			}
			
			ref array<IEntity> tempItems = {};
			BaseInventoryStorageComponent.Cast(pouch.FindComponent(BaseInventoryStorageComponent)).GetAll(tempItems);
			foreach (IEntity tempItem: tempItems)
			{
				if (tempItem && tempItem.GetPrefabData())
					items.Insert(tempItem.GetPrefabData().GetPrefabName());
			}
		}
		if (!invManager.CanReplaceItem(newItem, invComponent, slotId))
		{
			SCR_EntityHelper.DeleteEntityAndChildren(newItem);
			return;
		}
		InventoryItemComponent oldItemComp = InventoryItemComponent.Cast(oldItem.FindComponent(InventoryItemComponent));
		InventoryItemComponent newItemComp = InventoryItemComponent.Cast(newItem.FindComponent(InventoryItemComponent));
		if (oldItemComp && newItemComp && oldItemComp.GetUIInfo() && newItemComp.GetUIInfo())
		{
			string oldItemName = oldItemComp.GetUIInfo().GetName();
			string newItemName = newItemComp.GetUIInfo().GetName();
			COA_RplBroadcastManager.GetInstance().LogAdminAction(GetGame().GetPlayerManager().GetPlayerName(playerId) + " has replaced " + oldItemName + " with " + 
			newItemName, playerId, false, COA_EAdminLogLevel.Medium);
		}
		
		// This instance was only needed for compatibility validation. Recreate it
		// after the delay so the call queue retains value data rather than entities
		// or native inventory components.
		SCR_EntityHelper.DeleteEntityAndChildren(newItem);
		SCR_EntityHelper.DeleteEntityAndChildren(oldItem);
		GetGame().GetCallqueue().CallLater(AddVestDelay, 250, false, playerId, newResource, slotId, items);
	}
	
	//------------------------------------------------------------------------------------------------
	protected void AddVestDelay(int playerId, ResourceName newResource, int slotId, array<ResourceName> items)
	{
		IEntity player = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
		if (!player)
			return;

		SCR_InventoryStorageManagerComponent invManager = SCR_InventoryStorageManagerComponent.Cast(player.FindComponent(SCR_InventoryStorageManagerComponent));
		BaseInventoryStorageComponent invComponent = BaseInventoryStorageComponent.Cast(player.FindComponent(BaseInventoryStorageComponent));
		Resource itemResource = Resource.Load(newResource);
		if (!invManager || !invComponent || slotId < 0 || !itemResource || !itemResource.IsValid())
			return;

		EntitySpawnParams params = new EntitySpawnParams();
		player.GetTransform(params.Transform);
		IEntity newItem = GetGame().SpawnEntityPrefab(itemResource, null, params);
		if (!newItem)
			return;

		if (!invManager.TryReplaceItem(newItem, invComponent, slotId))
		{
			SCR_EntityHelper.DeleteEntityAndChildren(newItem);
			return;
		}

		GetGame().GetCallqueue().CallLater(AddItemDelay, 275, false, playerId, slotId, items);
	}
	
	//------------------------------------------------------------------------------------------------
	protected void AddItemDelay(int playerId, int slotId, array<ResourceName> items)
	{
		IEntity player = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
		if (!player || !items)
			return;

		SCR_InventoryStorageManagerComponent invManager = SCR_InventoryStorageManagerComponent.Cast(player.FindComponent(SCR_InventoryStorageManagerComponent));
		BaseInventoryStorageComponent invComponent = BaseInventoryStorageComponent.Cast(player.FindComponent(BaseInventoryStorageComponent));
		if (!invManager || !invComponent || slotId < 0)
			return;

		IEntity newItem = invComponent.Get(slotId);
		if (!newItem)
			return;

		BaseInventoryStorageComponent newStorageComp = BaseInventoryStorageComponent.Cast(newItem.FindComponent(BaseInventoryStorageComponent));
		if (!newStorageComp)
			return;

		for (int i = 0; i < items.Count(); i++)
		{
			if(!invManager.TrySpawnPrefabToStorage(items[i], newStorageComp))
			{
				ref array<IEntity> newPouches = {};
				newStorageComp.GetAll(newPouches);
				
				bool itemInserted = false;
				foreach (IEntity pouch: newPouches)
				{
					if (!pouch.FindComponent(BaseInventoryStorageComponent))
						continue;
					
					BaseInventoryStorageComponent pouchStorage = BaseInventoryStorageComponent.Cast(pouch.FindComponent(BaseInventoryStorageComponent));
					if(invManager.TrySpawnPrefabToStorage(items[i], pouchStorage))
					{
						itemInserted = true;
						break;
					}
				}
				if (!itemInserted)
					invManager.TrySpawnPrefabToStorage(items[i]);
			}
		}
		GetGame().GetCallqueue().CallLater(InitializePlayerRadiosDelayed, 500, false, playerId);

		COA_PlayerRplToOwnerManager ownerManager = COA_PlayerRplToOwnerManager.GetForPlayer(playerId);
		if (ownerManager)
			ownerManager.InitializeRadioFromServer();
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_MiniArsenalRequestNewWeapon(int playerId, string newWeaponResource, array<ResourceName> attachments, array<ResourceName> magazines, array<int> magazineCounts, bool isPistol)
	{
		playerId = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		if (!attachments || !magazines || !magazineCounts || magazines.Count() != magazineCounts.Count())
			return;

		// Telemetry: 2 ints + string + 2 ResourceName arrays + int array + bool
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int() * 2;
		bytes += COA_BandwidthTelemetryManager.EstimateSize_String(newWeaponResource);
		
		// Manually calculate ResourceName array sizes
		bytes += 4; // Array length for attachments
		foreach (ResourceName attachment : attachments)
			bytes += COA_BandwidthTelemetryManager.EstimateSize_ResourceName(attachment);
		
		bytes += 4; // Array length for magazines
		foreach (ResourceName magazine : magazines)
			bytes += COA_BandwidthTelemetryManager.EstimateSize_ResourceName(magazine);
		
		bytes += COA_BandwidthTelemetryManager.EstimateSize_IntArray(magazineCounts);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Bool();
		LogTelemetry("RpcAsk_MiniArsenalRequestNewWeapon", bytes);

		COA_EGearRole arsenalRole;
		COA_GearScriptConfig arsenalConfig = GetMiniArsenalConfig(playerId, true, arsenalRole);
		if (!arsenalConfig)
			return;

		// The weapon must be in the role list; attachments, magazines and the slot come from the gear
		// script entry, never from the client
		COA_Weapon_Class allowedWeapon = CRF_MiniArsenalCatalog.FindAllowedWeapon(arsenalConfig, arsenalRole, newWeaponResource, isPistol);
		if (!allowedWeapon)
		{
			ReportMiniArsenalViolation(playerId, newWeaponResource);
			return;
		}

		// Refill the received arrays in place (parameters aren't strong refs, so they can't be reassigned)
		attachments.Clear();
		if (allowedWeapon.m_Attachments)
		{
			foreach (ResourceName allowedAttachment : allowedWeapon.m_Attachments)
				attachments.Insert(allowedAttachment);
		}

		magazines.Clear();
		magazineCounts.Clear();
		if (allowedWeapon.m_MagazineArray)
		{
			foreach (COA_Magazine_Class allowedMagazine : allowedWeapon.m_MagazineArray)
			{
				magazines.Insert(allowedMagazine.m_Magazine);
				magazineCounts.Insert(allowedMagazine.m_MagazineCount);
			}
		}
		
		IEntity player = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
		if (!player || !player.GetPrefabData())
			return;
		
		COA_EGearRole role = COA_RoleHelper.ResourceToRole(player.GetPrefabData().GetPrefabName());
		
		EntitySpawnParams params = new EntitySpawnParams();
		player.GetTransform(params.Transform);
		
		Resource weaponResource = Resource.Load(newWeaponResource);
		if (!weaponResource || !weaponResource.IsValid())
			return;

		IEntity newWeapon = GetGame().SpawnEntityPrefab(weaponResource, null, params);
		if (!newWeapon)
			return;
		
		SCR_InventoryStorageManagerComponent storageMan = SCR_InventoryStorageManagerComponent.Cast(player.FindComponent(SCR_InventoryStorageManagerComponent));
		SCR_CharacterInventoryStorageComponent storageComp = SCR_CharacterInventoryStorageComponent.Cast(player.FindComponent(SCR_CharacterInventoryStorageComponent));
		SCR_CharacterControllerComponent charController = SCR_CharacterControllerComponent.Cast(player.FindComponent(SCR_CharacterControllerComponent));
		if (!storageMan || !storageComp || !charController || !charController.GetWeaponManagerComponent())
		{
			SCR_EntityHelper.DeleteEntityAndChildren(newWeapon);
			return;
		}
		
		array<IEntity> items = {};
		storageMan.GetItems(items);
		
		array<WeaponSlotComponent> weaponSlots = {};
		charController.GetWeaponManagerComponent().GetWeaponsSlots(weaponSlots);
		int weaponSlotIndex = 2;
		if (isPistol)
			weaponSlotIndex = 4;

		if (!weaponSlots.IsIndexValid(weaponSlotIndex) || !weaponSlots[weaponSlotIndex])
		{
			SCR_EntityHelper.DeleteEntityAndChildren(newWeapon);
			return;
		}

		IEntity weapon;
		weapon = weaponSlots[weaponSlotIndex].GetWeaponEntity();
		
		if (!weapon)
		{
			SCR_EntityHelper.DeleteEntityAndChildren(newWeapon);
			return;
		}
		
		WeaponComponent weaponComp = WeaponComponent.Cast(weapon.FindComponent(WeaponComponent));
		if (!weaponComp)
		{
			SCR_EntityHelper.DeleteEntityAndChildren(newWeapon);
			return;
		}

		array<BaseMuzzleComponent> muzzles = {};
		weaponComp.GetMuzzlesList(muzzles);
		
		array<BaseMagazineWell> magazineWells = {};
		foreach (BaseMuzzleComponent muzzle: muzzles)
		{
			if (muzzle && muzzle.GetMagazineWell())
				magazineWells.Insert(muzzle.GetMagazineWell());
		}
		//Delete all magazines related to the old weapon.
		foreach (IEntity item: items)
		{
			if (!item.FindComponent(MagazineComponent))
				continue;
			MagazineComponent magComp = MagazineComponent.Cast(item.FindComponent(MagazineComponent));
			if (!magComp.GetMagazineWell())
				continue;
			foreach (BaseMagazineWell magazineWell: magazineWells)
			{
				if (magComp.GetMagazineWell().Type() == magazineWell.Type())
				{
					SCR_EntityHelper.DeleteEntityAndChildren(item);
					break;
				}
			}
		}
		
		InventoryItemComponent oldItemComp = InventoryItemComponent.Cast(weapon.FindComponent(InventoryItemComponent));
		InventoryItemComponent newItemComp = InventoryItemComponent.Cast(newWeapon.FindComponent(InventoryItemComponent));
		if (oldItemComp && newItemComp && oldItemComp.GetUIInfo() && newItemComp.GetUIInfo())
		{
			string oldItemName = oldItemComp.GetUIInfo().GetName();
			string newItemName = newItemComp.GetUIInfo().GetName();
			COA_RplBroadcastManager.GetInstance().LogAdminAction(GetGame().GetPlayerManager().GetPlayerName(playerId) + " has replaced " + oldItemName + " with " + 
			newItemName, playerId, false, COA_EAdminLogLevel.Medium);
		}
		
		// Recreate the requested weapon after the delay. This avoids retaining
		// entities and native inventory components in ScriptCallQueue arguments.
		SCR_EntityHelper.DeleteEntityAndChildren(newWeapon);
		SCR_EntityHelper.DeleteEntityAndChildren(weapon);
		GetGame().GetCallqueue().CallLater(MiniArsenalRequestNewWeaponDelay, 500, false, playerId, newWeaponResource, attachments, magazines, magazineCounts, role);
	}
	
	//------------------------------------------------------------------------------------------------
	protected void MiniArsenalRequestNewWeaponDelay(int playerId, ResourceName newWeaponResource, array<ResourceName> attachments, array<ResourceName> magazines, array<int> magazineCounts, COA_EGearRole role)
	{
		if (!attachments || !magazines || !magazineCounts || magazines.Count() != magazineCounts.Count())
			return;

		IEntity player = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
		if (!player)
			return;

		SCR_InventoryStorageManagerComponent storageMan = SCR_InventoryStorageManagerComponent.Cast(player.FindComponent(SCR_InventoryStorageManagerComponent));
		SCR_CharacterInventoryStorageComponent storageComp = SCR_CharacterInventoryStorageComponent.Cast(player.FindComponent(SCR_CharacterInventoryStorageComponent));
		Resource weaponResource = Resource.Load(newWeaponResource);
		if (!storageMan || !storageComp || !weaponResource || !weaponResource.IsValid())
			return;

		EntitySpawnParams params = new EntitySpawnParams();
		player.GetTransform(params.Transform);
		IEntity newWeapon = GetGame().SpawnEntityPrefab(weaponResource, null, params);
		if (!newWeapon)
			return;

		if (!storageMan.TryInsertItem(newWeapon))
		{
			SCR_EntityHelper.DeleteEntityAndChildren(newWeapon);
			return;
		}

		int currentMagazine = 0;
		foreach (int magazineCount: magazineCounts)
		{
			if (!magazines.IsIndexValid(currentMagazine))
				break;

			for (int i = 0; i < magazineCount; i++)
			{
				COA_GearscriptManager gearscriptManager = COA_GearscriptManager.GetInstance();
				if (gearscriptManager)
					gearscriptManager.AddInventoryItem(magazines[currentMagazine], 1, params, storageComp, storageMan, role);
			}
			
			currentMagazine++;
		}
		
		BaseInventoryStorageComponent weaponStorageComp = BaseInventoryStorageComponent.Cast(newWeapon.FindComponent(BaseInventoryStorageComponent));
		BaseWeaponComponent newWeaponComp = BaseWeaponComponent.Cast(newWeapon.FindComponent(BaseWeaponComponent));
		if (!weaponStorageComp || !newWeaponComp)
			return;

		array<AttachmentSlotComponent> attachmentSlots = {};
		newWeaponComp.GetAttachments(attachmentSlots);

		foreach (ResourceName attachment: attachments)
		{
			Resource attachmentResource = Resource.Load(attachment);
			if (!attachmentResource || !attachmentResource.IsValid())
				continue;

			IEntity attachmentSpawned = GetGame().SpawnEntityPrefab(attachmentResource, GetGame().GetWorld(), params);
			if (!attachmentSpawned)
				continue;
			
			bool attached = false;
			foreach (AttachmentSlotComponent attachmentSlot : attachmentSlots)
			{
				if (attachmentSlot && attachmentSlot.CanSetAttachment(attachmentSpawned))
				{
					IEntity oldSight = attachmentSlot.GetAttachedEntity();
					if (oldSight)
						SCR_EntityHelper.DeleteEntityAndChildren(oldSight);
				
					storageMan.TryInsertItemInStorage(attachmentSpawned, weaponStorageComp);
					attached = true;
					break;
				}
			}

			if (!attached)
				SCR_EntityHelper.DeleteEntityAndChildren(attachmentSpawned);
		}
	}
	
	//------------------------------------------------------------------------------------------------
	// Optimized RPC using index-based lookup (6 bytes vs 134 bytes)
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_SightArsenalRequestNewSight_Optimized(int playerId, int sightIndex, CRF_ESightType sightType)
	{
		playerId = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		// Telemetry: int (4) + int as byte (1) + enum as byte (1) = ~6 bytes
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int();
		bytes += 2; // sightIndex + sightType as bytes
		LogTelemetry("RpcAsk_SightArsenalRequestNewSight_Optimized", bytes);
		
		// Convert index back to resource
		ResourceName newResource = CRF_SightArsenalRegistry.GetSightResource(sightIndex);
		if (newResource == "")
		{
			Print(string.Format("[CRF] Error: Invalid sight index received: %1", sightIndex), LogLevel.ERROR);
			return;
		}
		
		// Use shared implementation
		ProcessSightChange(playerId, newResource, sightType);
	}
	
	//------------------------------------------------------------------------------------------------
	// Fallback RPC for unknown sights (mod compatibility)
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_SightArsenalRequestNewSight_Fallback(int playerId, string newResource, string type)
	{
		playerId = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		// Telemetry: int + 2 strings (original bandwidth)
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_String(newResource);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_String(type);
		LogTelemetry("RpcAsk_SightArsenalRequestNewSight_Fallback", bytes);
		
		CRF_ESightType sightType = CRF_SightArsenalRegistry.GetSightTypeFromString(type);
		ProcessSightChange(playerId, newResource, sightType);
	}
	
	//------------------------------------------------------------------------------------------------
	// Legacy RPC - deprecated but kept for backwards compatibility
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_SightArsenalRequestNewSight(int playerId, string newResource, string type)
	{
		playerId = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		// Telemetry: int + 2 strings
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_String(newResource);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_String(type);
		LogTelemetry("RpcAsk_SightArsenalRequestNewSight_Legacy", bytes);
		
		CRF_ESightType sightType = CRF_SightArsenalRegistry.GetSightTypeFromString(type);
		ProcessSightChange(playerId, newResource, sightType);
	}
	
	//------------------------------------------------------------------------------------------------
	// Get attachment type from sight prefab
	protected BaseAttachmentType GetSightAttachmentType(ResourceName sightResource)
	{
		Resource loadedSight = Resource.Load(sightResource);
		if (!loadedSight)
			return null;
			
		IEntitySource entitySource = SCR_BaseContainerTools.FindEntitySource(loadedSight);
		if (!entitySource)
			return null;
		
		for (int nComponent = 0, componentCount = entitySource.GetComponentCount(); nComponent < componentCount; nComponent++)
		{
			IEntityComponentSource componentSource = entitySource.GetComponent(nComponent);
			if (componentSource.GetClassName().ToType().IsInherited(InventoryItemComponent))
			{
				BaseContainer attributesContainer = componentSource.GetObject("Attributes");
				if (!attributesContainer)
					continue;
					
				BaseContainerList itemAttributes = attributesContainer.GetObjectArray("CustomAttributes");
				if (!itemAttributes)
					continue;
					
				for (int i = 0; i < itemAttributes.Count(); i++)
				{
					BaseContainer attributeContainer = itemAttributes.Get(i);
					if (attributeContainer.GetClassName().ToType().IsInherited(WeaponAttachmentAttributes))
					{
						BaseAttachmentType attachmentType;
						attributeContainer.Get("AttachmentType", attachmentType);
						if (attachmentType)
							return attachmentType;
					}
				}
			}
		}
		
		return null;
	}
	
	//------------------------------------------------------------------------------------------------
	// Shared sight change implementation
	protected void ProcessSightChange(int playerId, ResourceName newResource, CRF_ESightType sightType)
	{
		IEntity player = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
		if (!player)
			return;
			
		EntitySpawnParams params = new EntitySpawnParams();
		player.GetTransform(params.Transform);
		
		IEntity newSight = GetGame().SpawnEntityPrefab(Resource.Load(newResource), null, params);
		if (!newSight)
		{
			Print(string.Format("[CRF] Error: Failed to spawn sight: %1", newResource), LogLevel.ERROR);
			return;
		}
		
		SCR_CharacterControllerComponent charController = SCR_CharacterControllerComponent.Cast(player.FindComponent(SCR_CharacterControllerComponent));
		if (!charController)
		{
			Print("[CRF] Error: Failed to get character controller for sight change", LogLevel.ERROR);
			delete newSight;
			return;
		}
		
		BaseWeaponComponent currentWeapon = charController.GetWeaponManagerComponent().GetCurrentWeapon();
		if (!currentWeapon)
		{
			Print("[CRF] Error: No weapon equipped for sight change", LogLevel.ERROR);
			delete newSight;
			return;
		}
		
		array<AttachmentSlotComponent> attachments = {};
		currentWeapon.GetAttachments(attachments);
		AttachmentSlotComponent sightAttachment;
		SCR_InventoryStorageManagerComponent invManager = SCR_InventoryStorageManagerComponent.Cast(player.FindComponent(SCR_InventoryStorageManagerComponent));
		BaseInventoryStorageComponent weaponInv = BaseInventoryStorageComponent.Cast(currentWeapon.GetOwner().FindComponent(BaseInventoryStorageComponent));
		
		// Get the attachment type from the sight prefab
		BaseAttachmentType sightAttachmentType = GetSightAttachmentType(newResource);
		if (!sightAttachmentType)
		{
			Print(string.Format("[CRF] Error: Could not determine attachment type for sight: %1", newResource), LogLevel.ERROR);
			delete newSight;
			return;
		}
		
		// Find matching attachment slot
		foreach (AttachmentSlotComponent attachment: attachments)
		{
			if (!attachment.GetAttachmentSlotType())
				continue;
				
			if (sightAttachmentType.Type().IsInherited(attachment.GetAttachmentSlotType().Type()))
			{
				sightAttachment = attachment;
				break;
			}
		}
		
		if (!sightAttachment)
		{
			Print(string.Format("[CRF] Error: No matching sight attachment slot found for type: %1", sightAttachmentType.Type()), LogLevel.ERROR);
			delete newSight;
			return;
		}
		
		IEntity oldSight = sightAttachment.GetAttachedEntity();
		if (sightAttachment.CanSetAttachment(newSight))
		{
			if (oldSight)
				delete oldSight;
			
			invManager.TryInsertItemInStorage(newSight, weaponInv);
		}
		else
		{
			Print("[CRF] Error: Cannot attach sight to slot", LogLevel.ERROR);
			delete newSight;
			return;
		}
		
		InventoryItemComponent itemComp = InventoryItemComponent.Cast(newSight.FindComponent(InventoryItemComponent));
		if (itemComp && itemComp.GetUIInfo())
		{
			COA_RplBroadcastManager.GetInstance().LogAdminAction(
				GetGame().GetPlayerManager().GetPlayerName(playerId) + " has replaced their sight with " + 
				itemComp.GetUIInfo().GetName(), playerId, false, COA_EAdminLogLevel.Medium);
		}
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_ToggleVAARRecording()
	{
		if (!IsCallerStaff())
			return;

		// Telemetry: no parameters
		LogTelemetry("RpcAsk_ToggleVAARRecording", 0);
		
		CRF_VAAR_GamemodeComponent.GetInstance().ToggleRecording();
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AddItemToTruck(RplId truckId, ResourceName item, int amount, array<RplId> supplyItems, array<int> supplyCounts, RplId supplyArsenalId)
	{
		if (!supplyItems || !supplyCounts || supplyItems.Count() != supplyCounts.Count())
			return;

		// Telemetry: 3 RplIds + ResourceName + int + RplId array + int array
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_RplId() * 3;
		bytes += COA_BandwidthTelemetryManager.EstimateSize_ResourceName(item);
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Int();
		bytes += 4 + (supplyItems.Count() * COA_BandwidthTelemetryManager.EstimateSize_RplId()); // Array length + items
		bytes += COA_BandwidthTelemetryManager.EstimateSize_IntArray(supplyCounts);
		LogTelemetry("RpcAsk_AddItemToTruck", bytes);
		
		for (int i = 0; i < supplyItems.Count(); i++)
		{
			IEntity supplyDepot = COA_EntityHelper.GetEntityFromRplId(supplyItems[i]);
			if (!supplyDepot)
				continue;

			SCR_ResourceComponent resourceComponent = SCR_ResourceComponent.Cast(supplyDepot.FindComponent(SCR_ResourceComponent));
            if (!resourceComponent)
                continue;
                
            SCR_ResourceConsumer consumer = resourceComponent.GetConsumer(EResourceGeneratorID.DEFAULT_STORAGE, EResourceType.SUPPLIES);
			
			if (!consumer)
				consumer = resourceComponent.GetConsumer(EResourceGeneratorID.DEFAULT, EResourceType.SUPPLIES);
			
			if (!consumer)
				return;

           	consumer.RequestConsumtion(supplyCounts[i]);
		}
		
		IEntity truck = COA_EntityHelper.GetEntityFromRplId(truckId);
		if (!truck)
			return;

		IEntity supplyArsenal = COA_EntityHelper.GetEntityFromRplId(supplyArsenalId);
		if (!supplyArsenal)
			return;

		CRF_SupplyArsenalComponent supplyComp = CRF_SupplyArsenalComponent.Cast(supplyArsenal.FindComponent(CRF_SupplyArsenalComponent));
		if (supplyComp)
			supplyComp.UpdateCurrentSupply();

		SCR_VehicleInventoryStorageManagerComponent vehInventory = SCR_VehicleInventoryStorageManagerComponent.Cast(truck.FindComponent(SCR_VehicleInventoryStorageManagerComponent));
		if (!vehInventory)
			return;

		for (int i = 0; i < amount; i++)
		{
			vehInventory.TrySpawnPrefabToStorage(item);
		}
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_UpdateSupplyArsneal(RplId supplyArsenalId)
	{
		// Telemetry: RplId
		LogTelemetry("RpcAsk_UpdateSupplyArsneal", COA_BandwidthTelemetryManager.EstimateSize_RplId());
		
		IEntity supplyArsenal = COA_EntityHelper.GetEntityFromRplId(supplyArsenalId);
		if (!supplyArsenal)
			return;

		CRF_SupplyArsenalComponent supplyComp = CRF_SupplyArsenalComponent.Cast(supplyArsenal.FindComponent(CRF_SupplyArsenalComponent));
		if (supplyComp)
			supplyComp.UpdateCurrentSupply();
	}	
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_CreateCache(RplId truckId, RplId playerId)
	{
		// Telemetry: 2 RplIds
		LogTelemetry("RpcAsk_CreateCache", COA_BandwidthTelemetryManager.EstimateSize_RplId() * 2);
		
		IEntity truck = COA_EntityHelper.GetEntityFromRplId(truckId);
		IEntity player = COA_EntityHelper.GetEntityFromRplId(playerId);
		if (!truck || !player)
			return;

		truck = truck.GetRootParent();
		if (!truck)
			return;

		SCR_VehicleInventoryStorageManagerComponent vehInventory = SCR_VehicleInventoryStorageManagerComponent.Cast(truck.FindComponent(SCR_VehicleInventoryStorageManagerComponent));
		if (!vehInventory)
			return;

		array<IEntity> items = {};
		vehInventory.GetItems(items);
		if (items.Count() == 0)
			return;
		
		EntitySpawnParams spawnParams = new EntitySpawnParams();
		spawnParams.Transform[3] = GetSpawn(player);
		
		Vehicle vehicle = Vehicle.Cast(truck);
		if (!vehicle)
			return;

		ResourceName prefab;
		if (vehicle.m_sFactionKey == "BLUFOR")
			prefab = "{0E3A25C772CDDC95}Prefabs/Props/Military/AmmoBoxes/EquipmentBoxStack/US/CRF_BLUFOR_Cache.et";
		else
			prefab = "{F636545E6893F50B}Prefabs/Props/Military/AmmoBoxes/EquipmentBoxStack/USSR/CRF_OPFOR_Cache.et";
		
		Resource cacheResource = Resource.Load(prefab);
		if (!cacheResource || !cacheResource.IsValid())
			return;

		IEntity cache = GetGame().SpawnEntityPrefab(cacheResource, GetGame().GetWorld(), spawnParams);
		if (!cache)
			return;

		RplId cacheId = Replication.FindItemId(cache);
		if (cacheId == RplId.Invalid())
		{
			SCR_EntityHelper.DeleteEntityAndChildren(cache);
			return;
		}

		array<ResourceName> itemResources = {};
		foreach (IEntity item : items)
		{
			if (!item || !item.GetPrefabData())
				continue;

			itemResources.Insert(item.GetPrefabData().GetPrefabName());
			SCR_EntityHelper.DeleteEntityAndChildren(item);
		}

		GetGame().GetCallqueue().CallLater(CreateCacheDelay, 100, false, cacheId, itemResources);
	}
	
	//------------------------------------------------------------------------------------------------
	protected vector GetSpawn(IEntity player)
	{
		if (!player)
			return "0 0 0";
	
		// Get player transform (position + orientation)
		vector mat[4];
		player.GetTransform(mat);
	
		// Direction player is facing (normalized forward vector)
		vector forwardDir = mat[2];
	
		// Calculate new position 0.5 meters behind the player
		vector behindPos = mat[3] - (forwardDir * 0.5);
		return behindPos;
	}
	
	//------------------------------------------------------------------------------------------------
	protected void CreateCacheDelay(RplId cacheId, array<ResourceName> itemResources)
	{
		IEntity cache = COA_EntityHelper.GetEntityFromRplId(cacheId);
		if (!cache || !itemResources)
			return;

		SCR_InventoryStorageManagerComponent invComp = SCR_InventoryStorageManagerComponent.Cast(cache.FindComponent(SCR_InventoryStorageManagerComponent));
		if (!invComp)
			return;
		
			
		foreach (ResourceName itemResource : itemResources)
		{
			if (itemResource.IsEmpty())
				continue;

			invComp.TrySpawnPrefabToStorage(itemResource);
		}
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestVehicleSupplies(RplId truckId)
	{
		// Telemetry: RplId
		LogTelemetry("RpcAsk_RequestVehicleSupplies", COA_BandwidthTelemetryManager.EstimateSize_RplId());
		
		if (!Replication.FindItem(truckId))
			return;
		
		IEntity truck = COA_EntityHelper.GetEntityFromRplId(truckId);
		Vehicle vehicle = Vehicle.Cast(truck);
		CRF_VehicleGearscriptManager vehicleGearscriptManager = CRF_VehicleGearscriptManager.GetInstance();
		if (!vehicle || !vehicleGearscriptManager)
			return;

		vehicle.UpdateVehicleSupplies(vehicleGearscriptManager.GetSuppliesInTruck(truck));
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_CacheHuntDestroyCache(RplId cacheId, int playerId)
	{
		playerId = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		// Telemetry: RplId + int
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_RplId();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_Int();
		LogTelemetry("RpcAsk_CacheHuntDestroyCache", bytes);

		CRF_CacheHuntGamemodeManager cacheHunt = CRF_CacheHuntGamemodeManager.GetInstance();
		if (!cacheHunt)
			return;

		IEntity cache = COA_EntityHelper.GetEntityFromRplId(cacheId);
		if (!cache)
			return;

		cacheHunt.RequestDestroyCache(cache, playerId);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestRallyPaint(RplId carId, int paint)
	{
		LogTelemetry("RpcAsk_RequestRallyPaint", COA_BandwidthTelemetryManager.EstimateSize_RplId() + COA_BandwidthTelemetryManager.EstimateSize_Int());

		CRF_RallyStageGamemodeComponent stage = CRF_RallyStageGamemodeComponent.Cast(CRF_RallyGamemodeComponent.GetInstance());
		if (stage)
			stage.RequestPaint(GetCallerPlayerId(), carId, paint);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestTankBattleTank(int option)
	{
		LogTelemetry("RpcAsk_RequestTankBattleTank", COA_BandwidthTelemetryManager.EstimateSize_Int());

		CRF_TankBattleGamemodeComponent tankBattle = CRF_TankBattleGamemodeComponent.GetInstance();
		if (tankBattle)
			tankBattle.RequestTank(GetCallerPlayerId(), option);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestCTFFlagPickup(int playerId, RplId flagRplId)
	{
		playerId = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		// Telemetry: int + RplId
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_Int();
		bytes += COA_BandwidthTelemetryManager.EstimateSize_RplId();
		LogTelemetry("RpcAsk_RequestCTFFlagPickup", bytes);

		//Print(string.Format("[CRF_CTF] RpcAsk_RequestCTFFlagPickup received on server: playerId=%1, flagRplId=%2", playerId, flagRplId), LogLevel.NORMAL);

		CRF_CTFGamemodeManager ctfGamemode = CRF_CTFGamemodeManager.GetInstance();
		if (!ctfGamemode)
		{
			Print("[CRF_CTF] RpcAsk_RequestCTFFlagPickup REJECTED: CRF_CTFGamemodeManager.GetInstance() returned null - is the component actually added to the gamemode entity?", LogLevel.WARNING);
			return;
		}

		IEntity flagEntity = COA_EntityHelper.GetEntityFromRplId(flagRplId);
		if (!flagEntity)
		{
			Print(string.Format("[CRF_CTF] RpcAsk_RequestCTFFlagPickup REJECTED: no entity found for RplId %1 (item not found or not yet streamed to the server).", flagRplId), LogLevel.WARNING);
			return;
		}

		CRF_CTF_FlagComponent flagComponent = CRF_CTF_FlagComponent.Cast(flagEntity.FindComponent(CRF_CTF_FlagComponent));
		if (!flagComponent)
		{
			Print(string.Format("[CRF_CTF] RpcAsk_RequestCTFFlagPickup REJECTED: entity '%1' has no CRF_CTF_FlagComponent.", flagEntity.GetName()), LogLevel.WARNING);
			return;
		}

		ctfGamemode.TryPickUpFlag(playerId, flagComponent);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RearmVehicle(RplId truckId, array<RplId> supplyItems, array<int> supplyCounts, RplId rearmTruckId)
	{
		if (!supplyItems || !supplyCounts || supplyItems.Count() != supplyCounts.Count())
			return;

		// Telemetry: 2 RplIds + RplId array + int array
		int bytes = COA_BandwidthTelemetryManager.EstimateSize_RplId() * 2;
		bytes += 4 + (supplyItems.Count() * COA_BandwidthTelemetryManager.EstimateSize_RplId()); // Array length + items
		bytes += COA_BandwidthTelemetryManager.EstimateSize_IntArray(supplyCounts);
		LogTelemetry("RpcAsk_RearmVehicle", bytes);
		
		if (!Replication.FindItem(truckId))
			return;
		
		IEntity truck = COA_EntityHelper.GetEntityFromRplId(truckId);
		Vehicle vehicle = Vehicle.Cast(truck);
		CRF_VehicleGearscriptManager vehicleGearscriptManager = CRF_VehicleGearscriptManager.GetInstance();
		if (!vehicle || !vehicleGearscriptManager)
			return;

		vehicleGearscriptManager.SetVehicleGear(truck, vehicle.m_sFactionKey);
		for (int i = 0; i < supplyItems.Count(); i++)
		{
			IEntity supplyDepot = COA_EntityHelper.GetEntityFromRplId(supplyItems[i]);
			if (!supplyDepot)
				continue;

			SCR_ResourceComponent resourceComponent = SCR_ResourceComponent.Cast(supplyDepot.FindComponent(SCR_ResourceComponent));
            if (!resourceComponent)
                continue;
                
            SCR_ResourceConsumer consumer = resourceComponent.GetConsumer(EResourceGeneratorID.DEFAULT_STORAGE, EResourceType.SUPPLIES);
			
			if (!consumer)
				consumer = resourceComponent.GetConsumer(EResourceGeneratorID.DEFAULT, EResourceType.SUPPLIES);
			
			if (!consumer)
				return;

           	consumer.RequestConsumtion(supplyCounts[i]);
		}
		
		IEntity rearmTruck = COA_EntityHelper.GetEntityFromRplId(rearmTruckId);
		if (!rearmTruck)
			return;

		CRF_SupplyArsenalComponent supplyComp = CRF_SupplyArsenalComponent.Cast(rearmTruck.FindComponent(CRF_SupplyArsenalComponent));
		if (supplyComp)
			supplyComp.UpdateCurrentSupply();

		vehicle.UpdateVehicleSupplies(vehicleGearscriptManager.GetSuppliesInTruck(truck));
	}

	//------------------------------------------------------------------------------------------------
	//! Handles a JIP (Join In Progress) forward deploy request: teleports the requesting player to the
	//! selected friendly group's current live position, unless that unit is in/near contact with the enemy.
	//! Each player who joined in progress gets one accepted deploy (CRF_COA_Gamemode keeps the record),
	//! while JIP is enabled (Disable JIP off) and the round is live. Every request is answered (see
	//! ReplyJIPForwardDeploy) so the menu can show the outcome and let the player pick again.
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestJIPForwardDeploy(RplId groupId, int playerId)
	{
		playerId = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		LogTelemetry("RpcAsk_RequestJIPForwardDeploy", COA_BandwidthTelemetryManager.EstimateSize_Int() * 2);

		if (!m_Gamemode || m_Gamemode.m_bLockUnusedSlots || !m_SafestartManager || !m_SafestartManager.IsRoundLive() || !m_SlottingManager)
		{
			ReplyJIPForwardDeploy(playerId, false, "Forward deploy isn't available right now.");
			return;
		}

		if (!m_Gamemode.IsJIPForwardDeployEligible(playerId))
		{
			ReplyJIPForwardDeploy(playerId, false, "Forward deploy is only for players who join in progress, and only once.");
			return;
		}

		Faction requesterFaction = m_SlottingManager.GetPlayerSlotFaction(playerId, true);
		if (!requesterFaction)
		{
			ReplyJIPForwardDeploy(playerId, false, "You need a slot to forward deploy.");
			return;
		}

		SCR_AIGroup targetGroup = COA_EntityHelper.GetGroupFromRplId(groupId);
		if (!targetGroup || !targetGroup.GetFaction() || targetGroup.GetFaction().GetFactionKey() != requesterFaction.GetFactionKey())
		{
			ReplyJIPForwardDeploy(playerId, false, "That unit isn't on your side.");
			return;
		}

		vector targetPosition;
		if (!COA_EntityHelper.GetGroupOrigin(targetGroup, targetPosition))
		{
			ReplyJIPForwardDeploy(playerId, false, string.Format("%1 has nobody alive to deploy to.", targetGroup.GetCustomNameWithOriginal()));
			return;
		}

		COA_ForwardDeployManager forwardDeployManager = COA_ForwardDeployManager.GetInstance();
		if (!forwardDeployManager)
		{
			ReplyJIPForwardDeploy(playerId, false, "Forward deploy isn't available right now.");
			return;
		}

		if (forwardDeployManager.IsPositionNearEnemy(targetPosition, requesterFaction))
		{
			ReplyJIPForwardDeploy(playerId, false, string.Format("%1 is in contact with the enemy. Pick another unit or try again shortly.", targetGroup.GetCustomNameWithOriginal()));
			return;
		}

		m_Gamemode.ConsumeJIPForwardDeploy(playerId);
		forwardDeployManager.CreateForwardDeployRequest(playerId, targetPosition);
		ReplyJIPForwardDeploy(playerId, true, string.Format("Deploying to %1.", targetGroup.GetCustomNameWithOriginal()));
	}

	//------------------------------------------------------------------------------------------------
	//! Server: tell the requesting player how their forward deploy went
	protected void ReplyJIPForwardDeploy(int playerId, bool accepted, string message)
	{
		COA_PlayerRplToOwnerManager ownerManager = COA_PlayerRplToOwnerManager.Cast(GetOwner().FindComponent(COA_PlayerRplToOwnerManager));
		if (!ownerManager)
			return;

		bool stillEligible = m_Gamemode && m_Gamemode.IsJIPForwardDeployEligible(playerId);
		ownerManager.SendJIPForwardDeployResult(accepted, stillEligible, message);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_ShareMapMarkerGlobal(int markerUID, string factionKey, int playerId)
	{
		playerId = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		array<int> playerIds = {};
		PlayerManager pm = GetGame().GetPlayerManager();
		pm.GetPlayers(playerIds);
		SCR_FactionManager factionManager = SCR_FactionManager.Cast(GetGame().GetFactionManager());
		if (!factionManager)
			return;
		
		if (!m_MapMarkerManager)
			m_MapMarkerManager = SCR_MapMarkerManagerComponent.GetInstance();
		
		if (!m_MapMarkerManager)
			return;
		
		Faction localPlayerFaction = factionManager.GetPlayerFaction(playerId);
		
		if (!m_MapMarkerManager.m_aGlobalMarkers.Contains(markerUID) && localPlayerFaction)
			m_MapMarkerManager.m_aGlobalMarkers.Insert(markerUID, localPlayerFaction.GetFactionKey());
		
		foreach (int otherPlayerId: playerIds)
		{
			if (playerId == otherPlayerId)
				continue;
			
			Faction playerFaction = factionManager.GetPlayerFaction(otherPlayerId);
			if (!playerFaction)
				continue;
			
			if (playerFaction.GetFactionKey() != factionKey)
				continue;
			
			PlayerController otherPc = pm.GetPlayerController(otherPlayerId);
			if (!otherPc)
				continue;
			COA_PlayerRplToOwnerManager rplToOwnerManager = COA_PlayerRplToOwnerManager.Cast(otherPc.FindComponent(COA_PlayerRplToOwnerManager));
			if (!rplToOwnerManager)
				continue;
			
			rplToOwnerManager.SharerMarkerGlobal(markerUID);
			array<int> tempMarkerArray = {};
			tempMarkerArray.Insert(markerUID);
			m_MapMarkerManager.UpdateSharedMarkers(tempMarkerArray, otherPlayerId);
		}
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_ShareMapMarkers(array<int> markerUIDs, int playerId)
	{
		playerId = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		PlayerManager pm = GetGame().GetPlayerManager();
		IEntity playerEntity = pm.GetPlayerControlledEntity(playerId);
		if (!playerEntity)
			return;
		
		if (!m_MapMarkerManager)
			m_MapMarkerManager = SCR_MapMarkerManagerComponent.GetInstance();
		
		if (!m_MapMarkerManager)
			return;
		
		// Get the faction of the sharing player
		SCR_FactionManager factionMan = SCR_FactionManager.Cast(GetGame().GetFactionManager());
		if (!factionMan)
			return;
			
		Faction sharingPlayerFaction = factionMan.GetPlayerFaction(playerId);
		if (!sharingPlayerFaction)
			return;
		
		array<int> playerIds = {};
		pm.GetPlayers(playerIds);
		foreach (int otherPlayerId: playerIds)
		{
			if (otherPlayerId == playerId)
				continue;
			
			IEntity entity = pm.GetPlayerControlledEntity(otherPlayerId);
			if (!entity)
				continue;
			
			// Check distance - only share with nearby players
			if (vector.Distance(playerEntity.GetOrigin(), entity.GetOrigin()) > m_MapMarkerManager.MARKER_SHARE_DISTANCE)
				continue;
			
			// Check faction - only share with same faction players
			Faction otherPlayerFaction = factionMan.GetPlayerFaction(otherPlayerId);
			if (!otherPlayerFaction || otherPlayerFaction != sharingPlayerFaction)
				continue;
			
			PlayerController otherPc = pm.GetPlayerController(otherPlayerId);
			if (!otherPc)
				continue;
			COA_PlayerRplToOwnerManager rplToOwnerManager = COA_PlayerRplToOwnerManager.Cast(otherPc.FindComponent(COA_PlayerRplToOwnerManager));
			if (!rplToOwnerManager)
				continue;
				
			rplToOwnerManager.ShareMarker(markerUIDs);
			m_MapMarkerManager.UpdateSharedMarkers(markerUIDs, otherPlayerId);
		}
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestGlobalMarkerRefresh(int playerId)
	{
		playerId = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		int bytes = m_TelemetryManager.EstimateSize_Int();
		LogTelemetry("RpcAsk_RequestGlobalMarkerRefresh", bytes);
		// Get the faction of the sharing player
		SCR_FactionManager factionMan = SCR_FactionManager.Cast(GetGame().GetFactionManager());
		if (!factionMan)
			return;
			
		Faction sharingPlayerFaction = factionMan.GetPlayerFaction(playerId);
		if (!sharingPlayerFaction)
			return;
		
		string playerFactionKey = sharingPlayerFaction.GetFactionKey();
		
		if (!m_MapMarkerManager)
			m_MapMarkerManager = SCR_MapMarkerManagerComponent.GetInstance();
		
		if (!m_MapMarkerManager)
			return;

		array<int> globalMarkers = {};
		foreach (int markerUID, string factionKey: m_MapMarkerManager.m_aGlobalMarkers)
		{
			if (factionKey != playerFactionKey)
				continue;
			
			globalMarkers.Insert(markerUID);
		}
		
		PlayerManager pm = GetGame().GetPlayerManager();
		if (!pm)
			return;
		
		PlayerController pc = pm.GetPlayerController(playerId);
		if (!pc)
			return;
		COA_PlayerRplToOwnerManager rplToOwnerManager = COA_PlayerRplToOwnerManager.Cast(pc.FindComponent(COA_PlayerRplToOwnerManager));
		if (!rplToOwnerManager)
			return;
		
		rplToOwnerManager.RefreshGlobalMarkers(globalMarkers);
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcDo_RequestSupplyUpdate(RplId supplyArsenalId)
	{
		IEntity supplyArsenal = COA_EntityHelper.GetEntityFromRplId(supplyArsenalId);
		if (!supplyArsenal)
			return;

		CRF_SupplyArsenalComponent supplyComp = CRF_SupplyArsenalComponent.Cast(supplyArsenal.FindComponent(CRF_SupplyArsenalComponent));
		if (!supplyComp)
			return;
		supplyComp.UpdateCurrentSupply();
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RegisterPlayerForLottery(int playerId, string factionKey, string squadFilter)
	{
		playerId = GetCallerPlayerId(); // act on the sender, never a client-supplied ID

		CRF_SlotLottery slotLottery = CRF_SlotLottery.GetInstance();
		if (slotLottery)
			slotLottery.RegisterPlayerForLottery_Server(playerId, factionKey, squadFilter);
	}

	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RunSlotLottery(int requestingPlayerId)
	{
		requestingPlayerId = GetCallerPlayerId(); // the admin check downstream must see the real sender

		CRF_SlotLottery slotLottery = CRF_SlotLottery.GetInstance();
		if (slotLottery)
			slotLottery.RunSlotLottery_Server(requestingPlayerId);
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_ClearSlotLottery(int requestingPlayerId)
	{
		requestingPlayerId = GetCallerPlayerId(); // the admin check downstream must see the real sender

		CRF_SlotLottery slotLottery = CRF_SlotLottery.GetInstance();
		if (slotLottery)
			slotLottery.ClearSlotLottery_Server(requestingPlayerId);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestObjectiveTaskComplete(int taskIndex, int completingSide)
	{
		// Telemetry: int x2
		LogTelemetry("RpcAsk_RequestObjectiveTaskComplete", COA_BandwidthTelemetryManager.EstimateSize_Int() * 2);

		CRF_TaskCreatorComponent taskComp = CRF_TaskCreatorComponent.Cast(GetGame().GetGameMode().FindComponent(CRF_TaskCreatorComponent));
		if (taskComp)
			taskComp.MarkTaskComplete(taskIndex, completingSide);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestTaskObjectSetState(int taskIndex, int newState, int planterSide)
	{
		LogTelemetry("RpcAsk_RequestTaskObjectSetState", COA_BandwidthTelemetryManager.EstimateSize_Int() * 3);

		CRF_TaskCreatorComponent taskComp = CRF_TaskCreatorComponent.GetInstance();
		if (!taskComp)
			return;

		IEntity taskObject = taskComp.GetSpawnedTaskObject(taskIndex);
		if (!taskObject)
			return;

		CRF_TaskCreatorObjectComponent objComp = CRF_TaskCreatorObjectComponent.Cast(taskObject.FindComponent(CRF_TaskCreatorObjectComponent));
		if (objComp)
		{
			// Set planter side if transitioning to a planted state (newState == 1 for PLANTED in bomb tasks)
			if (planterSide > 0 && newState == 1)
				objComp.SetPlanterSide(planterSide);
			objComp.SetTaskObjectState(newState);
		}
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestPlayPositionalSound(string soundResource, string soundEvent, vector position)
	{
		LogTelemetry("RpcAsk_RequestPlayPositionalSound",
			COA_BandwidthTelemetryManager.EstimateSize_String(soundResource)
			+ COA_BandwidthTelemetryManager.EstimateSize_String(soundEvent)
			+ COA_BandwidthTelemetryManager.EstimateSize_Vector());

		COA_RplBroadcastManager broadcast = COA_RplBroadcastManager.GetInstance();
		if (broadcast)
			broadcast.PlayPositionalSound(soundResource, soundEvent, position);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_RequestStopPositionalSound(string soundEvent)
	{
		LogTelemetry("RpcAsk_RequestStopPositionalSound",
			COA_BandwidthTelemetryManager.EstimateSize_String(soundEvent));

		COA_RplBroadcastManager broadcast = COA_RplBroadcastManager.GetInstance();
		if (broadcast)
			broadcast.StopPositionalSound(soundEvent);
	}
};
