[ComponentEditorProps(category: "Game Mode Component", description: "")]
class CRF_FrontlineGamemodeManagerClass: SCR_BaseGameModeComponentClass
{
	
}

class CRF_FrontlineGamemodeManager: SCR_BaseGameModeComponent
{
	[Attribute("US", "auto", "The side designated as blufor, this faction will have control of the beginning half of the total zones at game start. \n\n In Example: If the total zones were [A, B, C, D, E] this faction would have control of [A, B] at game start", category: "Frontline Faction Settings")]
	FactionKey m_BluforSide;
	
	[Attribute("USA", "auto", "Nickname for the side designated as blufor", category: "Frontline Faction Settings")]
	string m_sBluforSideNickname;
	
	[Attribute("USSR", "auto", "The side designated as opfor, this faction will have control of the last half of the total zones at game start. \n\n In Example: If the total zones were [A, B, C, D, E] this faction would have control of [D, E] at game start", category: "Frontline Faction Settings")]
	FactionKey m_OpforSide;
	
	[Attribute("USSR", "auto", "Nickname for the side designated as opfor", category: "Frontline Faction Settings")]
	string m_sOpforSideNickname;
	
	[Attribute("", UIWidgets.EditBox, desc: "Array of all zone object names, !MAKE SURE ALL OBJECTS LISTED ARE INVINCIBLE!", category: "Frontline Zone Settings")]
	ref array<string> m_aZoneObjectNames;
	
	[Attribute("30", "auto", "[Seconds] The amount of time it takes to cap a zone", category: "Frontline Zone Settings")]
	int m_iZoneCaptureTime;
	
	[Attribute("600", "auto", "[Seconds] Time until the frontline zones are unlocked after being locked, recommend you stick to on of these: [5 minutes, 10 minutes, 15 minutes, 20 minutes]", category: "Frontline Zone Settings")]
	int m_iZoneUnlockTime;
	
	[Attribute("5", "auto", "Min number of players needed to cap a zone", category: "Frontline Zone Settings")]
	int m_iMinNumberOfPlayersNeeded;
	
	[Attribute("600", "auto", "[Seconds] When all zones are captured by a side, it'll take this set time to declare that side a victor", category: "Frontline Zone Settings")]
	int m_iTimeToWin;
	
	[Attribute("900", "auto", "[Seconds] Time until the middle zone is unlocked", category: "Frontline Zone Settings")]
	int m_iInitialTime;

	// - All players within a zones range
	ref array<SCR_ChimeraCharacter> m_aAllPlayersWithinZoneRange = new array<SCR_ChimeraCharacter>;
	
	// Cache of zone name -> entity, populated once at init to avoid FindEntityByName every tick
	protected ref map<string, IEntity> m_mZoneEntityCache = new map<string, IEntity>();
	
	// RPC-based state management - no more BumpMe needed
	protected string m_sHudMessage;
	protected string m_sRadioSoundString;
	protected string m_sAlertSoundString;
	protected ref array<string> m_aZonesStatus = new array<string>;
	
	[RplProp()]
	bool m_bGameStarted = false;
	
	bool m_bAnyZonesBeingCaptured = false;
	int m_iWhichZoneCaptureIsInProgress = -1;
	int m_iZoneUnlockTimeIteratorInt;
	int m_iTimeToWinIteratorInt;
	int m_iInitialTimeIteratorInt;
	bool m_bVictoryDeclared = false;

	bool m_bStartGame = false;
	bool m_bInitialMarkerCheck = false;
	bool m_bZoneUpdateChecks = false;
	int m_iZoneIndex;
	int m_iZoneIndex2;
	
	//------------------------------------------------------------------------------------------------

	// override/static functions

	//------------------------------------------------------------------------------------------------

	// Instance of this component (this method only works if you KNOW there will only ever be one instance of this component) 
	protected static CRF_FrontlineGamemodeManager s_Instance;
	
	//------------------------------------------------------------------------------------------------
	void CRF_FrontlineGamemodeManager(IEntityComponentSource src, IEntity ent, IEntity parent)
	{
		if (!s_Instance)
			s_Instance = this;
	}

	//------------------------------------------------------------------------------------------------
	void ~CRF_FrontlineGamemodeManager()
	{
		if (s_Instance == this)
			s_Instance = null;
	}

	//------------------------------------------------------------------------------------------------
	static CRF_FrontlineGamemodeManager GetInstance()
	{
		return s_Instance;
	}
	
	//------------------------------------------------------------------------------------------------
	// Public getters for protected variables
	//------------------------------------------------------------------------------------------------
	
	//------------------------------------------------------------------------------------------------
	string GetHudMessage()
	{
		return m_sHudMessage;
	}
	
	//------------------------------------------------------------------------------------------------
	array<string> GetZonesStatus()
	{
		return m_aZonesStatus;
	}

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		SetEventMask(owner, EntityEvent.INIT | EntityEvent.FIXEDFRAME);
	}
	
	//------------------------------------------------------------------------------------------------
	override void EOnInit(IEntity owner)
	{
		super.EOnInit(owner);

		// Initialize from attribute values now that prefab attributes are loaded
		m_iZoneUnlockTimeIteratorInt = m_iZoneUnlockTime + 1;
		m_iTimeToWinIteratorInt      = m_iTimeToWin;
		m_iInitialTimeIteratorInt    = m_iInitialTime;

		// Initialize the array on all machines (needed for RPC updates to work)
		SetupZoneStatus();
		
		// Server-only initialization
		if (RplSession.Mode() == RplMode.Client)
			return;
		
		CacheZoneEntities(owner);
	}
	
	float m_fUpdateBuffer = 0;
	override void EOnFixedFrame(IEntity owner, float timeSlice)
	{
		super.EOnFixedFrame(owner, timeSlice);
		if (m_fUpdateBuffer >= 1)
		{
			m_fUpdateBuffer = 0;
			
			if (!m_bInitialMarkerCheck)
				CheckAddInitialMarkers();
			if (RplSession.Mode() == RplMode.Client)
				return;
			UpdateZones(owner);
			if (!m_bStartGame)
				StartGame();
			if (m_bZoneUpdateChecks)
				UnlockZone(m_iZoneIndex, m_iZoneIndex2);
			SyncTasks(owner);
		}
		m_fUpdateBuffer += timeSlice;
		
	}
	
	//------------------------------------------------------------------------------------------------
	// RPC Methods for efficient network updates
	//------------------------------------------------------------------------------------------------
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_UpdateHudMessage(string message)
	{
		m_sHudMessage = message;
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_UpdateZoneStatus(int index, string status)
	{
		if (index < 0 || index >= m_aZonesStatus.Count())
			return;
			
		m_aZonesStatus.Set(index, status);
		UpdateClients();
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_UpdateMultipleZones(array<int> indices, array<string> statuses)
	{
		if (indices.Count() != statuses.Count())
			return;
			
		for (int i = 0; i < indices.Count(); i++)
		{
			int index = indices[i];
			if (index >= 0 && index < m_aZonesStatus.Count())
				m_aZonesStatus.Set(index, statuses[i]);
		}
		UpdateClients();
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_PlayRadioSound(string message)
	{
		m_sHudMessage = message;
		PlayRadioSound();
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_PlayAlertSound(string message)
	{
		m_sHudMessage = message;
		PlayAlertSound();
	}
	
	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_ClearMessages()
	{
		m_sHudMessage = "";
		m_sAlertSoundString = "";
	}

	//------------------------------------------------------------------------------------------------

	// Frontline functions

	//------------------------------------------------------------------------------------------------
	
	//------------------------------------------------------------------------------------------------
	// GetGame().GetWorld() is not assigned yet while entities are still running their INIT event,
	// so resolve through the owner entity's own world instead.
	protected void CacheZoneEntities(IEntity owner)
	{
		m_mZoneEntityCache.Clear();

		if (!owner || !m_aZoneObjectNames)
			return;

		BaseWorld world = owner.GetWorld();
		if (!world)
			return;

		foreach (string zoneName : m_aZoneObjectNames)
		{
			IEntity zone = world.FindEntityByName(zoneName);
			if (zone)
				m_mZoneEntityCache.Insert(zoneName, zone);
		}
	}

	//------------------------------------------------------------------------------------------------
	// Cache lookup that falls back to a world query for zones that were not yet spawned at init time
	protected IEntity GetZoneEntity(IEntity owner, string zoneName)
	{
		IEntity zone = m_mZoneEntityCache.Get(zoneName);
		if (zone)
			return zone;

		BaseWorld world;
		if (owner)
			world = owner.GetWorld();

		if (!world)
			return null;

		zone = world.FindEntityByName(zoneName);
		if (zone)
			m_mZoneEntityCache.Set(zoneName, zone);

		return zone;
	}

	//------------------------------------------------------------------------------------------------
	void CheckAddInitialMarkers()
	{
		// Create markers on each bomb site
		COA_PlayerScriptedMarkerManager playerScriptedMarkerManager = COA_PlayerScriptedMarkerManager.GetInstance();
		if (!playerScriptedMarkerManager) 
			return;
		
		UpdateMapMarkers(m_aZonesStatus, m_aZoneObjectNames, m_BluforSide, m_OpforSide);
		
		m_bInitialMarkerCheck = true;
	}
	
	//------------------------------------------------------------------------------------------------
	void SetupZoneStatus()
	{
		int totalZones = m_aZoneObjectNames.Count() - 1;
		
		foreach(int index, string names : m_aZoneObjectNames)
		{
			string faction = "N/A";
			
			if (index < (totalZones/2))
				faction = m_BluforSide;
			
			if (index > (totalZones/2))
				faction = m_OpforSide;
		
			m_aZonesStatus.Insert(string.Format("%1:%2:%3", faction, "Locked", faction));
		}
	}
	
	//------------------------------------------------------------------------------------------------
	// True once safestart has ended (or the mission has none). Not !GetSafestartStatus(): safestart is
	// briefly off when the mission starts, before it turns on.
	protected bool IsRoundLive()
	{
		COA_SafestartManager safestartManager = COA_SafestartManager.GetInstance();
		return !safestartManager || safestartManager.IsRoundLive();
	}

	//------------------------------------------------------------------------------------------------
	void StartGame()
	{
		if(!IsRoundLive() || !SCR_BaseGameMode.Cast(GetGame().GetGameMode()).IsRunning())
			return;
		
		int zoneIndex = ((m_aZonesStatus.Count()-1)/2);
		string zoneText = ConvertIndexToZoneString(zoneIndex);
		
		if(m_iInitialTimeIteratorInt != 0)
		{
			m_aZonesStatus.Set(zoneIndex, string.Format("%1:%2:%3", "N/A", m_iInitialTimeIteratorInt, "N/A"));
			string message = string.Format("%1 Unlocks In: %2", zoneText, SCR_FormatHelper.FormatTime(m_iInitialTimeIteratorInt));
			m_iInitialTimeIteratorInt = m_iInitialTimeIteratorInt - 1;
			
			Rpc(RpcDo_UpdateZoneStatus, zoneIndex, string.Format("%1:%2:%3", "N/A", m_iInitialTimeIteratorInt, "N/A"));
			Rpc(RpcDo_UpdateHudMessage, message);
			return;
		};
		
		m_aZonesStatus.Set(zoneIndex, string.Format("%1:%2:%3", "N/A", "Unlocked", "N/A"));
		string unlockMessage = string.Format("%1 Unlocked!", zoneText);
		m_bGameStarted = true;
		
		Rpc(RpcDo_UpdateZoneStatus, zoneIndex, string.Format("%1:%2:%3", "N/A", "Unlocked", "N/A"));
		Rpc(RpcDo_PlayRadioSound, unlockMessage);
		Replication.BumpMe(); // Only for m_bGameStarted flag
		
		GetGame().GetCallqueue().CallLater(ResetMessage, 10000);
		
		m_bStartGame = true;
	}
	
	//------------------------------------------------------------------------------------------------
	protected void UpdateZones(IEntity owner)
	{
		if(!IsRoundLive() || !SCR_BaseGameMode.Cast(GetGame().GetGameMode()).IsRunning() || !m_bGameStarted)
			return;
		
		int zonesCapturedBlufor;
		int zonesCapturedOpfor;
		int zonesFullyCapturedBlufor;
		int zonesFullyCapturedOpfor;
		
		m_bAnyZonesBeingCaptured = false;
		
		foreach(int index, string zoneName : m_aZoneObjectNames)
		{
			m_aAllPlayersWithinZoneRange.Clear();
			
			IEntity zone = GetZoneEntity(owner, zoneName);

			if(!zone)
				continue;
			
			GetGame().GetWorld().QueryEntitiesBySphere(zone.GetOrigin(), 75, ProcessEntity, null, EQueryEntitiesFlags.DYNAMIC | EQueryEntitiesFlags.WITH_OBJECT); // get all entitys within a 150m radius around the zone
			
			float bluforInZone = 0;
			float opforInZone = 0;
			
			foreach(SCR_ChimeraCharacter player : m_aAllPlayersWithinZoneRange) 
			{
				if(player.GetFactionKey() == m_BluforSide)
					bluforInZone = bluforInZone + 1;
				
				if(player.GetFactionKey() == m_OpforSide)
					opforInZone = opforInZone + 1;
			}
			
			string status = m_aZonesStatus[index];
			
			array<string> zoneStatusArray = {};
			status.Split(":", zoneStatusArray, false);
			
			FactionKey zoneFaction = zoneStatusArray[0];
			string zoneState = zoneStatusArray[1];
			FactionKey zoneFactionStored = zoneStatusArray[2];
			
			if(zoneFaction == m_BluforSide)
				zonesCapturedBlufor = zonesCapturedBlufor + 1;
			
			if(zoneFaction == m_OpforSide)
				zonesCapturedOpfor = zonesCapturedOpfor + 1;
			
			if(zoneFactionStored == m_BluforSide)
				zonesFullyCapturedBlufor = zonesFullyCapturedBlufor + 1;
		
			if(zoneFactionStored == m_OpforSide)
				zonesFullyCapturedOpfor = zonesFullyCapturedOpfor + 1;
			
			if (bluforInZone >= m_iMinNumberOfPlayersNeeded && opforInZone < (bluforInZone/2))
			{
				CheckStartCaptureZone(index, m_BluforSide, zoneFaction, zoneState, zoneFactionStored);
				continue;
			};
			
			if (opforInZone >= m_iMinNumberOfPlayersNeeded && bluforInZone < (opforInZone/2)) 
			{
				CheckStartCaptureZone(index, m_OpforSide, zoneFaction, zoneState, zoneFactionStored);
				continue;
			};
			
			if(zoneState.ToInt() != 0)  
			{
				m_aZonesStatus.Set(index, string.Format("%1:%2:%3", zoneFactionStored, "Unlocked", zoneFactionStored));
				Rpc(RpcDo_UpdateZoneStatus, index, string.Format("%1:%2:%3", zoneFactionStored, "Unlocked", zoneFactionStored));
			};
		}
		
		if(!m_bAnyZonesBeingCaptured)
			m_iWhichZoneCaptureIsInProgress = -1;
		
		if (m_bVictoryDeclared)
		{
			array<int> indices = {};
			array<string> statuses = {};
			
			foreach(int index, string zoneName : m_aZoneObjectNames)
			{
				string status = m_aZonesStatus[index];
			
				array<string> zoneStatusArray = {};
				status.Split(":", zoneStatusArray, false);
		
				m_aZonesStatus.Set(index, string.Format("%1:%2:%3", zoneStatusArray[0], "Locked", zoneStatusArray[0]));
				indices.Insert(index);
				statuses.Insert(string.Format("%1:%2:%3", zoneStatusArray[0], "Locked", zoneStatusArray[0]));
			}
			
			Rpc(RpcDo_UpdateMultipleZones, indices, statuses);
			return;
		}
		
		
		if(zonesCapturedBlufor == m_aZoneObjectNames.Count() && zonesFullyCapturedBlufor == m_aZoneObjectNames.Count())
		{
			m_iTimeToWinIteratorInt = m_iTimeToWinIteratorInt - 1;
			
			string victoryMessage;
			if(m_iTimeToWinIteratorInt <= 0)
			{
				m_bVictoryDeclared = true;
				victoryMessage = string.Format("%1 Victory!", m_sBluforSideNickname);
				m_sHudMessage = victoryMessage;
				Rpc(RpcDo_PlayRadioSound, victoryMessage);
			} else {
				victoryMessage = string.Format("%1 Victory In: %2", m_sBluforSideNickname, SCR_FormatHelper.FormatTime(m_iTimeToWinIteratorInt));
				m_sHudMessage = victoryMessage;
				Rpc(RpcDo_UpdateHudMessage, victoryMessage);
			};

			return;
		};
		
		if(zonesCapturedOpfor == m_aZoneObjectNames.Count() && zonesFullyCapturedOpfor == m_aZoneObjectNames.Count())
		{
			m_iTimeToWinIteratorInt = m_iTimeToWinIteratorInt - 1;

			string victoryMessage;
			if(m_iTimeToWinIteratorInt <= 0)
			{
				m_bVictoryDeclared = true;
				victoryMessage = string.Format("%1 Victory!", m_sOpforSideNickname);
				m_sHudMessage = victoryMessage;
				Rpc(RpcDo_PlayRadioSound, victoryMessage);
			} else {
				victoryMessage = string.Format("%1 Victory In: %2", m_sOpforSideNickname, SCR_FormatHelper.FormatTime(m_iTimeToWinIteratorInt));
				m_sHudMessage = victoryMessage;
				Rpc(RpcDo_UpdateHudMessage, victoryMessage);
			};

			return;
		};
		
		if(zonesFullyCapturedBlufor != m_aZoneObjectNames.Count() && zonesFullyCapturedOpfor != m_aZoneObjectNames.Count())
			m_iTimeToWinIteratorInt = m_iTimeToWin;
	};
	
	//------------------------------------------------------------------------------------------------
	protected bool ProcessEntity(IEntity processEntity)
	{
		SCR_ChimeraCharacter playerCharacter = SCR_ChimeraCharacter.Cast(processEntity);
		if (!playerCharacter) 
			return true;

		int processEntityID = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(playerCharacter);
		if (!processEntityID) 
			return true;

		m_aAllPlayersWithinZoneRange.Insert(playerCharacter);
		return true;
	}
	
	//------------------------------------------------------------------------------------------------
	protected void CheckStartCaptureZone(int zoneIndex, FactionKey side, FactionKey zoneFaction, string zoneState, FactionKey zoneFactionStored)
	{	
		if (zoneState == "Locked" || (zoneFaction == side && zoneState == "Unlocked") || ((m_iWhichZoneCaptureIsInProgress != zoneIndex) && (m_iWhichZoneCaptureIsInProgress != -1))) 
			return;
		
		m_bAnyZonesBeingCaptured = true;
		
		if(zoneState.ToInt() >= m_iZoneCaptureTime) // Zone officially captured
		{
			ZoneCaptured(zoneIndex, side);
			m_iWhichZoneCaptureIsInProgress = -1;
			return;
		};
		
		if (zoneState.ToInt() == 1)
		{
			string nickname;
			switch(side)
			{
				case m_BluforSide : { nickname = m_sBluforSideNickname; break;}; //Blufor
				case m_OpforSide  : { nickname = m_sOpforSideNickname;  break;}; //Opfor
			}
			
			string alertMessage = nickname + " Is Capturing " + ConvertIndexToZoneString(zoneIndex) + "!";
			m_sHudMessage = alertMessage;
			Rpc(RpcDo_PlayAlertSound, alertMessage);
			
			GetGame().GetCallqueue().CallLater(ResetMessage, 8500);
		};
		 
		m_iWhichZoneCaptureIsInProgress = zoneIndex;
		m_aZonesStatus.Set(zoneIndex, string.Format("%1:%2:%3", side, zoneState.ToInt() + 1, zoneFactionStored));
		
		Rpc(RpcDo_UpdateZoneStatus, zoneIndex, string.Format("%1:%2:%3", side, zoneState.ToInt() + 1, zoneFactionStored));
	};
	
	//------------------------------------------------------------------------------------------------
	void ZoneCaptured(int zoneIndex, FactionKey side)
	{
		ResolveZoneTasks(zoneIndex, side);

		string zoneText = ConvertIndexToZoneString(zoneIndex);
		string nickname;
		int zoneIndexToChange;
		int zoneIndexBehind;
			
		switch(side)
		{
			case m_BluforSide : { nickname = m_sBluforSideNickname; zoneIndexToChange = zoneIndex + 1; zoneIndexBehind = zoneIndex - 1; break;}; //Blufor
			case m_OpforSide  : { nickname = m_sOpforSideNickname;  zoneIndexToChange = zoneIndex - 1; zoneIndexBehind = zoneIndex + 1; break;}; //Opfor
		}
		
		m_sHudMessage = string.Format("%1 Captured %2!", nickname, zoneText);
		m_sRadioSoundString = m_sHudMessage;
		
		GetGame().GetCallqueue().CallLater(ResetMessage, 7250);
		
		// Respawn all players when zone is captured
		COA_RespawnManager respawnManager = COA_RespawnManager.GetInstance();
		if (respawnManager)
			CRF_LeaderRespawnWaveComponent.AutoRespawnAllSides();
		
		if((zoneIndex == (m_aZoneObjectNames.Count() - 1) && side == m_BluforSide) || (zoneIndex == 0 && side == m_OpforSide))
			m_aZonesStatus.Set(zoneIndex, string.Format("%1:%2:%3", side, "Unlocked", side));
		else
			m_aZonesStatus.Set(zoneIndex, string.Format("%1:%2:%3", side, "Locked", side));
		
		if(zoneIndexBehind <= (m_aZoneObjectNames.Count() - 1) && zoneIndexBehind >= 0)
		{
			string zoneBehindToChange = m_aZonesStatus.Get(zoneIndexBehind);
		
			array<string> zoneStatusBehindArray = {};
			zoneBehindToChange.Split(":", zoneStatusBehindArray, false);
		
			m_aZonesStatus.Set(zoneIndexBehind, string.Format("%1:%2:%3", zoneStatusBehindArray[0], "Locked", zoneStatusBehindArray[2]));
		};
		
		if(zoneIndexToChange > (m_aZoneObjectNames.Count() - 1) || zoneIndexToChange < 0)
			return;
		
		string zoneStatusToChange = m_aZonesStatus.Get(zoneIndexToChange);
		
		array<string> zoneStatusToChangeArray = {};
		zoneStatusToChange.Split(":", zoneStatusToChangeArray, false);
		
		m_aZonesStatus.Set(zoneIndexToChange, string.Format("%1:%2:%3", zoneStatusToChangeArray[0], "Locked", zoneStatusToChangeArray[2]));
		
		// Batch update all zone changes
		array<int> indices = {zoneIndex, zoneIndexToChange};
		
		string capturedZoneStatus;
		if ((zoneIndex == (m_aZoneObjectNames.Count() - 1) && side == m_BluforSide) || (zoneIndex == 0 && side == m_OpforSide))
			capturedZoneStatus = "Unlocked";
		else
			capturedZoneStatus = "Locked";
		
		array<string> statuses = {
			string.Format("%1:%2:%3", side, capturedZoneStatus, side),
			string.Format("%1:%2:%3", zoneStatusToChangeArray[0], "Locked", zoneStatusToChangeArray[2])
		};
		
		if(zoneIndexBehind <= (m_aZoneObjectNames.Count() - 1) && zoneIndexBehind >= 0)
		{
			indices.Insert(zoneIndexBehind);
			string zoneBehindToChange = m_aZonesStatus.Get(zoneIndexBehind);
			array<string> zoneStatusBehindArray = {};
			zoneBehindToChange.Split(":", zoneStatusBehindArray, false);
			statuses.Insert(string.Format("%1:%2:%3", zoneStatusBehindArray[0], "Locked", zoneStatusBehindArray[2]));
			m_aZonesStatus.Set(zoneIndexBehind, string.Format("%1:%2:%3", zoneStatusBehindArray[0], "Locked", zoneStatusBehindArray[2]));
		};
		
		Rpc(RpcDo_UpdateMultipleZones, indices, statuses);
		
		GetGame().GetCallqueue().CallLater(UnlockZoneDelay, 7650, false, zoneIndex, zoneIndexToChange); // need to allow players to read m_sHudMessage
	}
	
	//------------------------------------------------------------------------------------------------
	void UnlockZoneDelay(int zoneIndex, int zoneIndexTwo)
	{	
		m_iZoneIndex = zoneIndex;
		m_iZoneIndex2 = zoneIndexTwo;
		m_bZoneUpdateChecks = true;
	};
	
	//------------------------------------------------------------------------------------------------
	void UnlockZone(int zoneIndex, int zoneIndexTwo)
	{	
		if (m_iZoneUnlockTimeIteratorInt > 0) 
			m_iZoneUnlockTimeIteratorInt = m_iZoneUnlockTimeIteratorInt - 1;

		array<string> checkIfTimerArray = {};
		m_sHudMessage.Split(":", checkIfTimerArray, true);
		
		string zoneText = ConvertIndexToZoneString(zoneIndex);
		string zoneTextTwo = ConvertIndexToZoneString(zoneIndexTwo);
		
		if(m_iZoneUnlockTimeIteratorInt <= 0)
		{
			m_iZoneUnlockTimeIteratorInt = m_iZoneUnlockTime + 1;
			
			string status = m_aZonesStatus[zoneIndex];
			array<string> zoneStatusArray = {};
			status.Split(":", zoneStatusArray, false);
		
			m_aZonesStatus.Set(zoneIndex, string.Format("%1:%2:%3", zoneStatusArray[2], "Unlocked", zoneStatusArray[2]));
		
			string statusTwo = m_aZonesStatus[zoneIndexTwo];
			array<string> zoneStatusTwoArray = {};
			statusTwo.Split(":", zoneStatusTwoArray, false);
		
			m_aZonesStatus.Set(zoneIndexTwo, string.Format("%1:%2:%3", zoneStatusTwoArray[2], "Unlocked", zoneStatusTwoArray[2]));
			 
			if (checkIfTimerArray.Count() <= 3)
			{
				string unlockMessage;
				if(zoneText != zoneTextTwo)
					unlockMessage = zoneText + " & " + zoneTextTwo + " Are Now Unlocked!";
				else
					unlockMessage = zoneText + " Is Now Unlocked!";
			
				m_sHudMessage = unlockMessage;
				Rpc(RpcDo_PlayRadioSound, unlockMessage);
				GetGame().GetCallqueue().CallLater(ResetMessage, 10000);
			};
			
			// Update both zones
			array<int> indices = {zoneIndex, zoneIndexTwo};
			array<string> statuses = {
				string.Format("%1:%2:%3", zoneStatusArray[2], "Unlocked", zoneStatusArray[2]),
				string.Format("%1:%2:%3", zoneStatusTwoArray[2], "Unlocked", zoneStatusTwoArray[2])
			};
			Rpc(RpcDo_UpdateMultipleZones, indices, statuses);
			
			m_bZoneUpdateChecks = false;
			return;
		};

		if (checkIfTimerArray.Count() <= 3)
		{
			string timerMessage;
			switch (m_iZoneUnlockTimeIteratorInt)
			{
				case 1200: {
					if(zoneText != zoneTextTwo)
						timerMessage = zoneText + " & " + zoneTextTwo + " Unlock In 20 Minute(s)";
					else
						timerMessage = zoneText + " Unlocks In 20 Minute(s)";
					GetGame().GetCallqueue().CallLater(ResetMessage, 10000);
					m_sHudMessage = timerMessage;
					Rpc(RpcDo_PlayRadioSound, timerMessage);
					break;
				};
				case 900: {
				if(zoneText != zoneTextTwo)
						timerMessage = zoneText + " & " + zoneTextTwo + " Unlock In 15 Minute(s)";
					else
						timerMessage = zoneText + " Unlocks In 15 Minute(s)";
					GetGame().GetCallqueue().CallLater(ResetMessage, 10000);
					m_sHudMessage = timerMessage;
					Rpc(RpcDo_PlayRadioSound, timerMessage);
					break;
				};
				case 600: {
					if(zoneText != zoneTextTwo)
						timerMessage = zoneText + " & " + zoneTextTwo + " Unlock In 10 Minute(s)";
					else
						timerMessage = zoneText + " Unlocks In 10 Minute(s)";
					GetGame().GetCallqueue().CallLater(ResetMessage, 10000);
					m_sHudMessage = timerMessage;
					Rpc(RpcDo_PlayRadioSound, timerMessage);
					break;
				};
				case 300: {
					if(zoneText != zoneTextTwo)
						timerMessage = zoneText + " & " + zoneTextTwo + " Unlock In 5 Minute(s)";
					else
						timerMessage = zoneText + " Unlocks In 5 Minute(s)";
					GetGame().GetCallqueue().CallLater(ResetMessage, 10000);
					m_sHudMessage = timerMessage;
					Rpc(RpcDo_PlayRadioSound, timerMessage);
					break;
				}
				case 60: {
					if(zoneText != zoneTextTwo)
						timerMessage = zoneText + " & " + zoneTextTwo + " Unlock In 1 Minute!";
					else
						timerMessage = zoneText + " Unlocks In 1 Minute";
					GetGame().GetCallqueue().CallLater(ResetMessage, 10000);
					m_sHudMessage = timerMessage;
					Rpc(RpcDo_PlayRadioSound, timerMessage);
					break;
				}
				case 15: {
					if(zoneText != zoneTextTwo)
						timerMessage = zoneText + " & " + zoneTextTwo + " Unlock In 15 seconds!";
					else
						timerMessage = zoneText + " Unlocks In 15 Seconds!";
					GetGame().GetCallqueue().CallLater(ResetMessage, 10000);
					m_sHudMessage = timerMessage;
					Rpc(RpcDo_PlayRadioSound, timerMessage);
					break;
				}
			}
		};
	}
	
	//------------------------------------------------------------------------------------------------
	string ConvertIndexToZoneString(int index)
	{
		string zoneText;
		switch(index)
		{
			case 0  : {zoneText = "Zone A"; break;};
			case 1  : {zoneText = "Zone B"; break;};
			case 2  : {zoneText = "Zone C"; break;};
			case 3  : {zoneText = "Zone D"; break;};
			case 4  : {zoneText = "Zone E"; break;};
			case 5  : {zoneText = "Zone F"; break;};
			case 6  : {zoneText = "Zone G"; break;};
			case 7  : {zoneText = "Zone H"; break;};
			case 8  : {zoneText = "Zone I"; break;};
			case 9  : {zoneText = "Zone J"; break;};
			case 10 : {zoneText = "Zone K"; break;};
			case 11 : {zoneText = "Zone L"; break;};
			case 12 : {zoneText = "Zone M"; break;};
			case 13 : {zoneText = "Zone N"; break;};
			case 14 : {zoneText = "Zone O"; break;};
			case 15 : {zoneText = "Zone P"; break;};
			case 16 : {zoneText = "Zone Q"; break;};
			case 17 : {zoneText = "Zone R"; break;};
			case 18 : {zoneText = "Zone S"; break;};
			case 19 : {zoneText = "Zone T"; break;};
			case 20 : {zoneText = "Zone U"; break;};
			case 21 : {zoneText = "Zone V"; break;};
			case 22 : {zoneText = "Zone W"; break;};
			case 23 : {zoneText = "Zone X"; break;};
			case 24 : {zoneText = "Zone Y"; break;};
			case 25 : {zoneText = "Zone Z"; break;};
		}
		return zoneText;
	}
	
	//------------------------------------------------------------------------------------------------
	void ResetMessage()
	{
		array<string> checkIfTimerArray = {};
		m_sHudMessage.Split(":", checkIfTimerArray, true);
		
		if (checkIfTimerArray.Count() <= 3)
		{
			Rpc(RpcDo_ClearMessages);
		};
	}
	
	//------------------------------------------------------------------------------------------------
	void UpdateClients()
	{
		COA_PlayerScriptedMarkerManager instance = COA_PlayerScriptedMarkerManager.GetInstance();
		if (!instance)
		{
			Print("[CRF_Frontline] WARNING: COA_PlayerScriptedMarkerManager instance not found, skipping UpdateMapMarkers", LogLevel.WARNING);
			return;
		}
		
		UpdateMapMarkers(m_aZonesStatus, m_aZoneObjectNames, m_BluforSide, m_OpforSide);
	}
	
	//------------------------------------------------------------------------------------------------
	void UpdateMapMarkers(array<string> zoneStatus, array<string> zoneObjectNames, FactionKey bluforSide, FactionKey opforSide)
	{
		COA_PlayerScriptedMarkerManager instance = COA_PlayerScriptedMarkerManager.GetInstance();
		if (!instance)
		{
			Print("[CRF_Frontline] WARNING: COA_PlayerScriptedMarkerManager instance not found, skipping UpdateMapMarkers", LogLevel.WARNING);
			return;
		}
		
		instance.RemoveALLScriptedMarkers();

		foreach (int i, string zoneName : zoneObjectNames)
		{
			string status = zoneStatus[i];
			string imageTexture;
			int imageColor;

			// Parse zone status
			array<string> zoneStatusArray = {};
			status.Split(":", zoneStatusArray, false);

			string zoneLocked = zoneStatusArray[1];
			FactionKey zoneFactionStored = zoneStatusArray[2];

			// Select image based on zone index
			switch (i)
			{
				case 0: {imageTexture = "{21A2A457BD0E42C1}UI\Objectives\A.edds"; break; };
				case 1: {imageTexture = "{7F4A8D140283CCCE}UI\Objectives\B.edds"; break; };
				case 2: {imageTexture = "{8B42CA8C0F5EA4BA}UI\Objectives\C.edds"; break; };
				case 3: {imageTexture = "{C29ADF937D98D0D0}UI\Objectives\D.edds"; break; };
				case 4: {imageTexture = "{3692980B7045B8A4}UI\Objectives\E.edds"; break; };
			}

			// Add lock marker if zone is locked
			if (zoneLocked == "Locked")
				instance.AddScriptedMarker(zoneName, "0 0 0", 0, "", "{91427B7866707601}UI\Objectives\lock.edds", 50, ARGB(255, 142, 142, 142));

			// Set color based on controlling faction
			switch (zoneFactionStored)
			{
				case bluforSide: {imageColor = ARGB(255, 0, 25, 225); break; }; // Blufor
				case opforSide: {imageColor = ARGB(255, 225, 25, 0); break; }; // Opfor
				default: {imageColor = ARGB(255, 225, 225, 225); break; }; // Uncaptured
			}

			// Add zone marker
			instance.AddScriptedMarker(zoneName, "0 0 0", 0, "", imageTexture, 45, imageColor);
		}
	}
	
	//------------------------------------------------------------------------------------------------
	void PlayRadioSound()
	{
		AudioSystem.PlaySound("{E23715DAF7FE2E8A}Sounds/Items/Equipment/Radios/Samples/Items_Radio_Turn_On.wav");
	};
	
	//------------------------------------------------------------------------------------------------
	void PlayAlertSound()
	{
		AudioSystem.PlaySound("{6A5000BE907EFD34}Sounds/Vehicles/Helicopters/Mi-8MT/Samples/WarningVoiceLines/Vehicles_Mi-8MT_WarningBeep_LP.wav");
	};

	//------------------------------------------------------------------------------------------------
	// Vanilla tasks (CRF_ObjectiveTasks), derived from m_aZonesStatus once a second (server):
	//  - an unlocked zone: its owner gets "Defend", the other side "Capture" (both "Capture" while
	//    neutral), with the capture progress
	//  - captured: the capturer's task completes and the other side's fails (ResolveZoneTasks)
	//  - locked without a capture: the open tasks go; they come back when it unlocks
	//  - "Take every zone" per side, resolved at victory
	//------------------------------------------------------------------------------------------------
	protected ref map<string, string> m_mOverallTaskIds = new map<string, string>();
	protected bool m_bTasksStarted;
	protected bool m_bTaskVictoryResolved;

	//------------------------------------------------------------------------------------------------
	protected string GetZoneTaskId(int zoneIndex, bool capture, FactionKey side)
	{
		if (capture)
			return CRF_ObjectiveTasks.MakeId("Frontline", "Capture" + zoneIndex, side);

		return CRF_ObjectiveTasks.MakeId("Frontline", "Defend" + zoneIndex, side);
	}

	//------------------------------------------------------------------------------------------------
	protected void SyncTasks(IEntity owner)
	{
		if (!m_bGameStarted || m_aZonesStatus.Count() != m_aZoneObjectNames.Count())
			return;

		array<FactionKey> sides = {m_BluforSide, m_OpforSide};

		if (!m_bTasksStarted)
		{
			m_bTasksStarted = true;
			string overallDescription = string.Format("Capture every zone along the front line, then hold them all for %1.", SCR_FormatHelper.FormatTime(m_iTimeToWin));
			foreach (FactionKey overallSide : sides)
			{
				string overallId = CRF_ObjectiveTasks.MakeId("Frontline", "AllZones", overallSide);
				if (CRF_ObjectiveTasks.Create(overallId, overallSide, "Take every zone", overallDescription, CRF_ObjectiveTasks.ICON_SEIZE, SCR_ETaskState.FAILED))
					m_mOverallTaskIds.Set(overallSide, overallId);
			}
		}

		if (m_bVictoryDeclared && !m_bTaskVictoryResolved)
		{
			// Every zone belongs to the winner by now
			m_bTaskVictoryResolved = true;
			array<string> firstZone = {};
			m_aZonesStatus[0].Split(":", firstZone, false);
			if (firstZone.Count() == 3)
				CRF_ObjectiveTasks.Resolve(m_mOverallTaskIds, firstZone[2]);
		}

		foreach (int index, string zoneName : m_aZoneObjectNames)
		{
			array<string> zoneStatusArray = {};
			m_aZonesStatus[index].Split(":", zoneStatusArray, false);
			if (zoneStatusArray.Count() != 3)
				continue;

			FactionKey zoneFaction = zoneStatusArray[0];
			string zoneState = zoneStatusArray[1];
			FactionKey owningFaction = zoneStatusArray[2];
			bool active = zoneState != "Locked" && !m_bVictoryDeclared;

			// While a side is capturing, the state is its seconds so far
			int captureSeconds = zoneState.ToInt();
			float captureProgress;
			if (captureSeconds > 0 && m_iZoneCaptureTime > 0)
				captureProgress = captureSeconds / (float)m_iZoneCaptureTime;

			string zoneText = ConvertIndexToZoneString(index);
			foreach (FactionKey side : sides)
			{
				string captureId = GetZoneTaskId(index, true, side);
				string defendId = GetZoneTaskId(index, false, side);

				if (!active)
				{
					if (CRF_ObjectiveTasks.IsOpen(captureId))
						CRF_ObjectiveTasks.Remove(captureId);
					if (CRF_ObjectiveTasks.IsOpen(defendId))
						CRF_ObjectiveTasks.Remove(defendId);
					continue;
				}

				bool defending = owningFaction == side;
				string openId = captureId;
				string otherId = defendId;
				if (defending)
				{
					openId = defendId;
					otherId = captureId;
				}

				if (CRF_ObjectiveTasks.IsOpen(otherId))
					CRF_ObjectiveTasks.Remove(otherId);

				if (!CRF_ObjectiveTasks.IsOpen(openId))
				{
					vector position;
					IEntity zone = GetZoneEntity(owner, zoneName);
					if (zone)
						position = zone.GetOrigin();

					if (defending)
					{
						CRF_ObjectiveTasks.Create(openId, side, "Defend " + zoneText,
							string.Format("Hold %1. The enemy takes it by keeping %2+ players inside, with fewer than half as many of yours, for %3 seconds.", zoneText, m_iMinNumberOfPlayersNeeded, m_iZoneCaptureTime),
							CRF_ObjectiveTasks.ICON_DEFEND, SCR_ETaskState.COMPLETED, position);
					}
					else
					{
						CRF_ObjectiveTasks.Create(openId, side, "Capture " + zoneText,
							string.Format("Get %1+ players into %2, with fewer than half as many enemies there, for %3 seconds.", m_iMinNumberOfPlayersNeeded, zoneText, m_iZoneCaptureTime),
							CRF_ObjectiveTasks.ICON_CAPTURE, SCR_ETaskState.FAILED, position);
					}
				}

				// The capturing side's progress shows on its "Capture" task and on the owner's "Defend" task
				if ((!defending && zoneFaction == side) || (defending && zoneFaction != side))
					CRF_ObjectiveTasks.SetProgress(openId, captureProgress);
				else
					CRF_ObjectiveTasks.SetProgress(openId, 0);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Called before ZoneCaptured changes the zone's status
	protected void ResolveZoneTasks(int zoneIndex, FactionKey capturer)
	{
		FactionKey loser = m_BluforSide;
		if (capturer == m_BluforSide)
			loser = m_OpforSide;

		CRF_ObjectiveTasks.SetProgress(GetZoneTaskId(zoneIndex, true, capturer), 1);
		CRF_ObjectiveTasks.Finish(GetZoneTaskId(zoneIndex, true, capturer), SCR_ETaskState.COMPLETED);
		CRF_ObjectiveTasks.Finish(GetZoneTaskId(zoneIndex, false, loser), SCR_ETaskState.FAILED);
		CRF_ObjectiveTasks.Finish(GetZoneTaskId(zoneIndex, true, loser), SCR_ETaskState.FAILED);
	}

	//------------------------------------------------------------------------------------------------
	//! Admin menu, Mission Settings tab (see COA_MissionSettings)
	override void COA_GetMissionSettings(notnull COA_MissionSettings settings)
	{
		super.COA_GetMissionSettings(settings);

		settings.SetGroup("Frontline");
		settings.AddInt("m_iZoneCaptureTime", "Zone capture time", m_iZoneCaptureTime);
		settings.AddInt("m_iMinNumberOfPlayersNeeded", "Players needed to capture", m_iMinNumberOfPlayersNeeded);
		settings.AddInt("m_iZoneUnlockTime", "Zone unlock time", m_iZoneUnlockTime, COA_EMissionSettingLock.NEVER, "Seconds before the next zone unlocks. A running countdown moves with it.");
		settings.AddInt("m_iTimeToWin", "Time to win", m_iTimeToWin, COA_EMissionSettingLock.NEVER, "Seconds a side has to hold every zone. A running countdown moves with it.");
		settings.AddInt("m_iInitialTime", "First unlock time", m_iInitialTime, COA_EMissionSettingLock.NEVER, "Seconds before the first zone unlocks. A running countdown moves with it.");
	}

	//------------------------------------------------------------------------------------------------
	override bool COA_SetMissionSetting(string name, float value)
	{
		switch (name)
		{
			case "m_iZoneCaptureTime": m_iZoneCaptureTime = value; return true;
			case "m_iMinNumberOfPlayersNeeded": m_iMinNumberOfPlayersNeeded = value; return true;

			case "m_iZoneUnlockTime":
			{
				int unlockAdded = value - m_iZoneUnlockTime;
				m_iZoneUnlockTime = value;

				if (Replication.IsServer())
					m_iZoneUnlockTimeIteratorInt = Math.Max(1, m_iZoneUnlockTimeIteratorInt + unlockAdded);

				return true;
			}

			case "m_iTimeToWin":
			{
				int winAdded = value - m_iTimeToWin;
				m_iTimeToWin = value;

				if (Replication.IsServer())
					m_iTimeToWinIteratorInt = Math.Max(1, m_iTimeToWinIteratorInt + winAdded);

				return true;
			}

			case "m_iInitialTime":
			{
				int initialAdded = value - m_iInitialTime;
				m_iInitialTime = value;

				if (Replication.IsServer() && m_iInitialTimeIteratorInt > 0)
					m_iInitialTimeIteratorInt = Math.Max(0, m_iInitialTimeIteratorInt + initialAdded);

				return true;
			}
		}

		return super.COA_SetMissionSetting(name, value);
	}
};
