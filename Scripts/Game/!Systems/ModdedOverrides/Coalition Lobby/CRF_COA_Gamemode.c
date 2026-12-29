modded class COA_Gamemode
{
//=============================================================================================================================================================================================================================================================================================================================================================
//	 ATTRIBUTES
//=============================================================================================================================================================================================================================================================================================================================================================
	
	// Vehicle Gearscript Enable/Disable per Side
	//------------------------------------------------------------------------------------
	[Attribute("true", UIWidgets.CheckBox, desc: "Enable vehicle gearscript for BLUFOR vehicles", category: "Gearscript Settings - Advanced")]
	bool m_bBLUFORVehicleGearscriptEnabled;

	[Attribute("true", UIWidgets.CheckBox, desc: "Enable vehicle gearscript for OPFOR vehicles", category: "Gearscript Settings - Advanced")]
	bool m_bOPFORVehicleGearscriptEnabled;

	[Attribute("true", UIWidgets.CheckBox, desc: "Enable vehicle gearscript for INDFOR vehicles", category: "Gearscript Settings - Advanced")]
	bool m_bINDFORVehicleGearscriptEnabled;

	[Attribute("true", UIWidgets.CheckBox, desc: "Enable vehicle gearscript for CIV vehicles", category: "Gearscript Settings - Advanced")]
	bool m_bCIVILIANVehicleGearscriptEnabled;

	// AAR recording (CRF_VAAR_GamemodeComponent)
	//------------------------------------------------------------------------------------
	[Attribute("true", UIWidgets.CheckBox, desc: "Record the mission for the AAR (the website's 2D and 3D viewers and in-game replays all play this one recording). Off: nothing is recorded unless an admin starts it from the admin menu", category: "AAR Recording")]
	bool m_bAARRecordingEnabled;

	[Attribute("true", UIWidgets.CheckBox, desc: "Record the 3D data with it - heights, aim pitch, stance, vehicle pitch/roll, unit and vehicle prefabs, weapons in hand. The 3D viewer and in-game replays need it; off, the recording is 2D only (smaller, a little cheaper to write)", category: "AAR Recording")]
	bool m_bAAR3DRecordingEnabled;

	// Helicopter crash survival (CRF_SCR_HelicopterDamageManagerComponent). Read on the server at every crash
	//------------------------------------------------------------------------------------
	[Attribute("true", UIWidgets.CheckBox, desc: "People on board can survive a helicopter crash. Off: a hard impact kills everyone and blows the helicopter up (vanilla)", category: "CRF Helicopter Crashes")]
	bool m_bHeliCrashSurvival;

	[Attribute("20", UIWidgets.EditBox, desc: "Lowest survival chance in percent. Every crash draws a random chance between the lowest and the highest, and each person on board rolls against it", params: "0 100 1", category: "CRF Helicopter Crashes")]
	int m_iHeliCrashMinSurvivalChance;

	[Attribute("60", UIWidgets.EditBox, desc: "Highest survival chance in percent", params: "0 100 1", category: "CRF Helicopter Crashes")]
	int m_iHeliCrashMaxSurvivalChance;

	[Attribute("50", UIWidgets.EditBox, desc: "Chance in percent that a survivor is knocked unconscious", params: "0 100 1", category: "CRF Helicopter Crashes")]
	int m_iHeliCrashKnockoutChance;

	[Attribute("180", UIWidgets.EditBox, desc: "Seconds until a wreck with survivors blows up. It waits while somebody alive is in it or a player is within 40 m. A vehicle spawner only replaces the helicopter after that. 0: the wreck stays", params: "0 3600 1", category: "CRF Helicopter Crashes")]
	int m_iHeliCrashWreckTime;

	// Death sequence (CRF_DeathSequence). Read on the server and on clients
	//------------------------------------------------------------------------------------
	[Attribute("4.5", UIWidgets.EditBox, desc: "Seconds a dead player stays on their body before spectator: they see themselves fall, then their vision fades to black. 0: straight to spectator", params: "0 15 0.5", category: "CRF Death Sequence")]
	float m_fDeathSequenceSeconds;

//=============================================================================================================================================================================================================================================================================================================================================================
//	 RUNTIME VARIABLES
//=============================================================================================================================================================================================================================================================================================================================================================
	
	protected CRF_LoggingManager m_LoggingManager;

	// Server: phase and slots for the COALITION desktop app
	protected ref CRF_LiveMission m_LiveMission;

	// Server: players, chat and tickets for staff who aren't in game
	protected ref CRF_AdminLink m_AdminLink;

	// Server: players who joined in progress and still have their one forward deploy (see
	// NotifyJoinInProgressStatus, CRF_COA_PlayerRplToAuthorityManager.RpcAsk_RequestJIPForwardDeploy)
	protected ref set<int> m_aJIPForwardDeployEligible = new set<int>();

//=============================================================================================================================================================================================================================================================================================================================================================
//	 INITIALIZATION AND SETUP
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	//! Initialize the gamemode and all required manager instances
	//! \param[in] owner The entity that owns this component
	override void EOnInit(IEntity owner)
	{
		super.EOnInit(owner);

		// Load configs on dedicated server
		if (RplSession.Mode() == RplMode.Dedicated) {
			CRF_DonatorConfig.LoadConfig();
			CRF_BugReportConfig.LoadConfig();

			// Initialize sight arsenal registry for optimized RPC
			CRF_SightArsenalRegistry.InitializeRegistry();
		};
		
		m_LoggingManager = CRF_LoggingManager.GetInstance();

		m_LiveMission = new CRF_LiveMission();
		m_LiveMission.Start();

		m_AdminLink = new CRF_AdminLink();
		m_AdminLink.Start();
	}

	//------------------------------------------------------------------------------------------------
	override void OnGameEnd()
	{
		CRF_DeathSequence.Clear();
		super.OnGameEnd();
	}

	//------------------------------------------------------------------------------------------------
	//! Handle gamemode state changes
	//! Triggers UI updates and state-specific logic
	protected override void OnGamemodeStateChanged()
	{
		// Server-side state change handling
		if (Replication.IsServer())
		{
			// Invoke state changed (invoker already initialized in constructor)
			m_OnStateChanged.Invoke();
			
			// Set basic game mode states for basegamemode
			// useful for default components that reference it like datacollector
			switch (m_GamemodeState) {
				case COA_EGamemodeState.SLOTTING: {
					// Clear reconnect tracking — a new game cycle means all previous
					// disconnect records are no longer valid (slots may be reassigned).
					m_mReconnectSlotByGuid.Clear();

					// Reset the stats manager's one-shot mission-end guard so
					// NotifyMissionEnded() actually runs again for this round's AAR.
					// This component is a persistent singleton that outlives many rounds
					// within the same mission load - without this, stats stop flushing
					// and no AAR data is sent after the very first round.
					CRF_ServerStatsManager statsManager = CRF_ServerStatsManager.GetInstance();
					if (statsManager)
						statsManager.ResetForNewRound();

					// Drop last round's AAR state (mission link, marker sends)
					CRF_AARManager.Reset();
					break;
				}
				
				case COA_EGamemodeState.GAME: {
					SetGameState(SCR_EGameModeState.GAME);
					ApplyMissionTimeScale();
					foreach (Vehicle vehicle : CRF_VehicleGearscriptManager.GetInstance().GetSpawnedVehicleArray())
					{
						if (!vehicle)
							continue;
						vehicle.SpawnVehiclePassengers();
					}
					break;
				}
				
				case COA_EGamemodeState.AAR: {
					// Flush all player stats BEFORE SetGameState
					CRF_ServerStatsManager statsManager = CRF_ServerStatsManager.GetInstance();
					if (statsManager)
						statsManager.NotifyMissionEnded();

					SetGameState(SCR_EGameModeState.POSTGAME);

					// Open the outro screen on all clients, passing winning faction so clients can display it
					COA_RplBroadcastManager rplBroadcastManager = COA_RplBroadcastManager.GetInstance();
					if (rplBroadcastManager)
					{
						string winningFaction = "";
						CRF_LoggingManager loggingManager = CRF_LoggingManager.GetInstance();
						if (loggingManager)
							winningFaction = loggingManager.GetWinningFaction();
						rplBroadcastManager.BroadcastOutro(winningFaction);
					}

					// Group voice channels, website link lookup, and all-faction map markers for
					// the AAR screen that follows the outro
					CRF_AARManager.GetInstance().StartAAR();
					break;
				}
			}
		}

		// Runs on every machine - server, listen host, and clients (via the RplProp
		// onRplName callback on m_GamemodeState). Clears last round's frozen AAR display
		// data so the next AAR doesn't show stale numbers before this round's stats arrive.
		// See CRF_AARSessionStats.Reset() and CRF_ServerStatsManager.ResetForNewRound().
		if (m_GamemodeState == COA_EGamemodeState.SLOTTING)
			CRF_AARSessionStats.Reset();

		// The outro and the menus of the next state aren't covered by somebody's death fade
		if (m_GamemodeState != COA_EGamemodeState.GAME)
			CRF_DeathSequence.End();

		COA_PlayerMenuManager playerMenuManager = COA_PlayerMenuManager.GetInstance();
		if (playerMenuManager)
			playerMenuManager.OpenCurrentStateMenu();
	}

	//------------------------------------------------------------------------------------------------
	//! Process player connection after authentication
	//! \param[in] iPlayerID ID of the connecting player
	protected override void OnPlayerAuditSuccess(int iPlayerID)
	{
		// vanilla here is COA_Gamemode's own (pre-CRF) OnPlayerAuditSuccess, which already does the
		// reconnect-GUID restore and QueuePlayerInitialization(iPlayerID) - don't repeat that here,
		// this override only adds CRF-specific privilege checks on top.
		vanilla.OnPlayerAuditSuccess(iPlayerID);

		// Skip processing on client
		if (RplSession.Mode() == RplMode.Client)
			return;

		NotifyJoinInProgressStatus(iPlayerID);

		// Their identity is known from here: look their emblem up, then send it to everyone and everyone's to them
		CRF_EmblemStore.Get().Prefetch();

		// Get player's BI account GUID for privilege checks
		string playerGUID = SCR_PlayerIdentityUtils.GetPlayerIdentityId(iPlayerID);
		
		// Check if player is the mission designer and grant admin chat
		SCR_MissionHeader missionHeader = SCR_MissionHeader.Cast(GetGame().GetMissionHeader());
		
		if (missionHeader && missionHeader.m_sAuthorGUID && !missionHeader.m_sAuthorGUID.IsEmpty() && !playerGUID.IsEmpty())
		{
			// Compare player's BI account GUID with mission author's GUID
			if (playerGUID == missionHeader.m_sAuthorGUID)
			{
				// Grant session admin (admin chat) to mission designer
				GetGame().GetPlayerManager().GivePlayerRole(iPlayerID, EPlayerRole.SESSION_ADMINISTRATOR);
			}
		}

		// Check if player is a moderator/donator and set privileges
		if (!playerGUID.IsEmpty()) {
			if (COA_ModeratorConfig.IsModerator(playerGUID))
				m_PermissionManager.SetPlayerStatus(iPlayerID, "mod");

			if (CRF_DonatorConfig.IsDonator(playerGUID))
				m_PermissionManager.SetPlayerStatus(iPlayerID, "don");
		}
	}

	//------------------------------------------------------------------------------------------------
	//! The only real signal for "this player is joining in progress": their connection is being
	//! audited while the round is already in COA_EGamemodeState.GAME. Every player who was already
	//! slotted before the round started has THIS event happen during SLOTTING, never GAME - so unlike
	//! "has SafeStart ended" (which the JIP menu used to gate on), this can't misfire for everyone at
	//! once at round start, and it isn't retriggered by Zeus possessing an AI unit later, since that
	//! isn't a connect event at all. See COA_PlayerController.SetIsJoinInProgress / OnControlledEntityChanged.
	protected void NotifyJoinInProgressStatus(int playerId)
	{
		if (m_GamemodeState != COA_EGamemodeState.GAME)
			return; // client already defaults to "not JIP" - nothing to tell them.

		PlayerController pc = GetGame().GetPlayerManager().GetPlayerController(playerId);
		if (!pc)
			return;

		// The server's own record - forward deploy is checked against this, not the client's flag
		m_aJIPForwardDeployEligible.Insert(playerId);

		COA_PlayerRplToOwnerManager rplManager = COA_PlayerRplToOwnerManager.Cast(pc.FindComponent(COA_PlayerRplToOwnerManager));
		if (rplManager)
			rplManager.SetJoinInProgress();
	}

	//------------------------------------------------------------------------------------------------
	//! Server: whether this player joined in progress and hasn't used their forward deploy yet
	bool IsJIPForwardDeployEligible(int playerId)
	{
		return m_aJIPForwardDeployEligible.Contains(playerId);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: a JIP player gets one forward deploy - spent once a deploy is accepted
	void ConsumeJIPForwardDeploy(int playerId)
	{
		m_aJIPForwardDeployEligible.RemoveItem(playerId);
	}
	
//=============================================================================================================================================================================================================================================================================================================================================================
//	 GETTERS/UPDATERS
//=============================================================================================================================================================================================================================================================================================================================================================
	
	//------------------------------------------------------------------------------------------------
	//! See CRF_DeathSequence
	override int GetDeathSequenceMs()
	{
		return Math.Round(m_fDeathSequenceSeconds * 1000);
	}

	//------------------------------------------------------------------------------------------------
	bool DoesFactionShareMarker(string factionKey)
	{
		switch (factionKey)
		{
			case "BLUFOR": 	return m_BLUFORGearScriptSettings.m_bEnableShareableMarkers;
			case "OPFOR": 	return m_OPFORGearScriptSettings.m_bEnableShareableMarkers;
			case "INDFOR": 	return m_INDFORGearScriptSettings.m_bEnableShareableMarkers;
			case "CIV": 	return m_CIVILIANGearScriptSettings.m_bEnableShareableMarkers;
		}
		
		return true;
	}
	
	//------------------------------------------------------------------------------------------------
	//! Returns true when the vehicle gearscript system is enabled for the given faction.
	//! Returns true by default for unknown factions.
	//! \param[in] factionKey Faction identifier (BLUFOR, OPFOR, INDFOR, CIV)
	bool IsVehicleGearscriptEnabled(FactionKey factionKey)
	{
		switch (factionKey)
		{
			case "BLUFOR": return m_bBLUFORVehicleGearscriptEnabled;
			case "OPFOR":  return m_bOPFORVehicleGearscriptEnabled;
			case "INDFOR": return m_bINDFORVehicleGearscriptEnabled;
			case "CIV":    return m_bCIVILIANVehicleGearscriptEnabled;
		}
		return true;
	}

//=============================================================================================================================================================================================================================================================================================================================================================================
//	 MISSION SETTINGS (ADMIN MENU)
//=============================================================================================================================================================================================================================================================================================================================================================================

	//------------------------------------------------------------------------------------------------
	override void COA_GetMissionSettings(notnull COA_MissionSettings settings)
	{
		super.COA_GetMissionSettings(settings);

		settings.SetGroup("AAR Recording");
		settings.AddBool("m_bAAR3DRecordingEnabled", "Record 3D data", m_bAAR3DRecordingEnabled, COA_EMissionSettingLock.ROUND_LIVE, "Needed by the 3D viewer and in-game replays. Off: the recording is 2D only. Counts from the next time a recording starts.");

		settings.SetGroup("Helicopter Crashes");
		settings.AddBool("m_bHeliCrashSurvival", "Crashes can be survived", m_bHeliCrashSurvival);
		settings.AddInt("m_iHeliCrashMinSurvivalChance", "Lowest survival chance (%)", m_iHeliCrashMinSurvivalChance);
		settings.AddInt("m_iHeliCrashMaxSurvivalChance", "Highest survival chance (%)", m_iHeliCrashMaxSurvivalChance);
		settings.AddInt("m_iHeliCrashKnockoutChance", "Survivor knocked out (%)", m_iHeliCrashKnockoutChance);
		settings.AddInt("m_iHeliCrashWreckTime", "Wreck blows up after (s)", m_iHeliCrashWreckTime);

		settings.SetGroup("Death Sequence");
		settings.AddFloat("m_fDeathSequenceSeconds", "Time on the body after death (s)", m_fDeathSequenceSeconds);
	}

	//------------------------------------------------------------------------------------------------
	protected override void GetSideMissionSettings(notnull COA_MissionSettings settings, FactionKey side, COA_GearScriptContainer gear)
	{
		super.GetSideMissionSettings(settings, side, gear);

		settings.AddBool(side + ".VehicleGearscript", "Vehicle gearscript", IsVehicleGearscriptEnabled(side), COA_EMissionSettingLock.NEVER, "Fills the side's vehicles with the gearscript's cargo. Applies to vehicles spawned after the change.");

		if (!gear)
			return;

		settings.AddBool(side + ".m_bEnableShareableMarkers", "Shared map markers", gear.m_bEnableShareableMarkers, COA_EMissionSettingLock.NEVER, "Map markers are shared with the whole side.");
		settings.AddBool(side + ".m_bEnableMiniArsenal", "Gear arsenal in the inventory", gear.m_bEnableMiniArsenal, COA_EMissionSettingLock.NEVER, "Players can pick gear from the inventory during safestart.");
		settings.AddBool(side + ".m_bEnableMiniWeaponArsenal", "Weapons in the gear arsenal", gear.m_bEnableMiniWeaponArsenal, COA_EMissionSettingLock.NEVER, "The gear arsenal offers weapons too. The gear arsenal has to be on.");
		settings.AddBool(side + ".m_bEnableSightArsenal", "Sight arsenal", gear.m_bEnableSightArsenal, COA_EMissionSettingLock.NEVER, "Players can change their weapon's sight during safestart.");
		settings.AddBool(side + ".m_bEnableMagnifiedOptics", "Magnified sights", gear.m_bEnableMagnifiedOptics, COA_EMissionSettingLock.NEVER, "The sight arsenal offers magnified sights too.");
	}

	//------------------------------------------------------------------------------------------------
	override bool COA_SetMissionSetting(string name, float value)
	{
		switch (name)
		{
			case "m_bAAR3DRecordingEnabled": m_bAAR3DRecordingEnabled = value != 0; return true;
			case "m_bHeliCrashSurvival": m_bHeliCrashSurvival = value != 0; return true;
			case "m_iHeliCrashMinSurvivalChance": m_iHeliCrashMinSurvivalChance = value; return true;
			case "m_iHeliCrashMaxSurvivalChance": m_iHeliCrashMaxSurvivalChance = value; return true;
			case "m_iHeliCrashKnockoutChance": m_iHeliCrashKnockoutChance = value; return true;
			case "m_iHeliCrashWreckTime": m_iHeliCrashWreckTime = value; return true;
			case "m_fDeathSequenceSeconds": m_fDeathSequenceSeconds = value; return true;
		}

		return super.COA_SetMissionSetting(name, value);
	}

	//------------------------------------------------------------------------------------------------
	protected override bool SetSideMissionSetting(FactionKey side, string name, bool enabled, COA_GearScriptContainer gear)
	{
		if (name == "VehicleGearscript")
		{
			switch (side)
			{
				case "BLUFOR": m_bBLUFORVehicleGearscriptEnabled = enabled; return true;
				case "OPFOR": m_bOPFORVehicleGearscriptEnabled = enabled; return true;
				case "INDFOR": m_bINDFORVehicleGearscriptEnabled = enabled; return true;
				case "CIV": m_bCIVILIANVehicleGearscriptEnabled = enabled; return true;
			}

			return false;
		}

		if (gear)
		{
			switch (name)
			{
				case "m_bEnableShareableMarkers": gear.m_bEnableShareableMarkers = enabled; return true;
				case "m_bEnableMiniArsenal": gear.m_bEnableMiniArsenal = enabled; return true;
				case "m_bEnableMiniWeaponArsenal": gear.m_bEnableMiniWeaponArsenal = enabled; return true;
				case "m_bEnableSightArsenal": gear.m_bEnableSightArsenal = enabled; return true;
				case "m_bEnableMagnifiedOptics": gear.m_bEnableMagnifiedOptics = enabled; return true;
			}
		}

		return super.SetSideMissionSetting(side, name, enabled, gear);
	}
}
