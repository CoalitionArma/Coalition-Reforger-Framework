//------------------------------------------------------------------------------------
// CRF_UpTheRiverGamemodeManager: Up The River (Cache Hunt variant, Vin Drin Dop).
//
// BLUFOR (attackers) destroy 3 VC caches in a fixed order. Only the current cache can be
// damaged or destroyed, and BLUFOR see a search circle around the current cache only.
// Respawn is off in the Lobby settings: the only respawns are the waves this script calls
// after each cache. After the last cache BLUFOR exfil to the ship. Wins are server
// messages only; the gamemode state is never changed and admins end the mission.
// Mortar crates are stocked on the server from attribute arrays.
//
// Started from the reviewed Blue Dawn I manager (BD-5, 3c7b1716). Prison respawn (UTR-6)
// and tunnels (UTR-7, UTR-8) are not part of this file yet.
//------------------------------------------------------------------------------------

//! A placed crate the mission fills on the server (layer crate inventories come up empty)
[BaseContainerProps()]
class CRF_UpTheRiverCrateStock
{
	[Attribute("", UIWidgets.EditBox, "Name of the placed crate to fill. Its inventory manager should be an SCR_VehicleInventoryStorageManagerComponent.")]
	string m_sCrateName;

	[Attribute("", UIWidgets.ResourceNamePicker, "Item prefabs to put in the crate.", params: "et")]
	ref array<ResourceName> m_aPrefabs;

	[Attribute("", UIWidgets.Auto, "How many of each item, in the same order as the prefabs. Missing entries count as 1.")]
	ref array<int> m_aCounts;
}

//------------------------------------------------------------------------------------
//! Where a wave lands. Each value maps to one wave point name attribute.
enum CRF_UpTheRiverWavePoint
{
	NONE,
	ATTACKER_CACHE1,	//!< BLUFOR medical tents after cache 1
	ATTACKER_CACHE2,	//!< BLUFOR medical tents after cache 2
	DEFENDER_MAIN,		//!< VC main spawn (spawn bunker)
	DEFENDER_PRISON		//!< VC prison camp spawn
}

//------------------------------------------------------------------------------------
[ComponentEditorProps(category: "Game Mode Component", description: "Up The River: Cache Hunt with ordered caches, scripted respawn waves, an exfil win message, a time-out win message and stocked mortar crates")]
class CRF_UpTheRiverGamemodeManagerClass : CRF_CacheHuntGamemodeManagerClass {}

class CRF_UpTheRiverGamemodeManager : CRF_CacheHuntGamemodeManager
{
	//===================================================================================
	// ATTRIBUTES
	//===================================================================================

	[Attribute("utr_spawn_blufor_start", UIWidgets.EditBox, "Name of the attacking side's (BLUFOR) static spawn point flagged Is Default Spawn. A wave moves it to the wave point, respawns the side and moves it back. Keep it the only default spawn of that side.", category: "Up The River - Spawns")]
	string m_sAttackerDefaultSpawnName;

	[Attribute("utr_spawn_vc_start", UIWidgets.EditBox, "Name of the defending side's (VC) static spawn point flagged Is Default Spawn. A wave moves it to the wave point, respawns the side and moves it back. Keep it the only default spawn of that side.", category: "Up The River - Spawns")]
	string m_sDefenderDefaultSpawnName;

	[Attribute("utr_wave_blufor_tents_1", UIWidgets.EditBox, "Entity where the BLUFOR wave after cache 1 lands (medical tents). Empty = the BLUFOR default spawn where it stands.", category: "Up The River - Spawns")]
	string m_sWaveAttackerCache1Name;

	[Attribute("utr_wave_blufor_tents_2", UIWidgets.EditBox, "Entity where the BLUFOR wave after cache 2 lands (medical tents). Empty = the BLUFOR default spawn where it stands.", category: "Up The River - Spawns")]
	string m_sWaveAttackerCache2Name;

	[Attribute("utr_wave_vc_main", UIWidgets.EditBox, "Entity where the VC waves after cache 1 and cache 3 land (main spawn, spawn bunker). Empty = the VC default spawn where it stands.", category: "Up The River - Spawns")]
	string m_sWaveDefenderMainName;

	[Attribute("utr_wave_vc_prison", UIWidgets.EditBox, "Entity where the VC wave after cache 2 lands (prison camp). Empty = the VC default spawn where it stands.", category: "Up The River - Spawns")]
	string m_sWaveDefenderPrisonName;

	[Attribute("0", UIWidgets.Slider, "Seconds between a cache going down and its respawn wave.", params: "0 120 1", category: "Up The River - Spawns")]
	int m_iWaveDelaySeconds;

	[Attribute("utr_exfil_ship", UIWidgets.EditBox, "Name of the entity at the centre of the exfil area (the battleship).", category: "Up The River - Exfil")]
	string m_sExfilCentreName;

	[Attribute("300", UIWidgets.Slider, "Exfil radius around the exfil centre, in metres (measured flat, height ignored).", params: "10 2000 10", category: "Up The River - Exfil")]
	float m_fExfilRadius;

	[Attribute("Locked: destroy cache %1 first", UIWidgets.EditBox, "Shown on the Destroy Cache action of a cache that is not the current one. %1 is the number of the current cache.", category: "Up The River - Messages")]
	string m_sCacheLockedReason;

	[Attribute("", UIWidgets.EditBoxMultiline, "Server message after cache 1 goes. Empty = none (the stock cache pop-up still shows).", category: "Up The River - Messages")]
	string m_sCache1Message;

	[Attribute("", UIWidgets.EditBoxMultiline, "Server message after cache 2 goes. Empty = none (the stock cache pop-up still shows).", category: "Up The River - Messages")]
	string m_sCache2Message;

	[Attribute("All caches destroyed. BLUFOR, get back to the ship.", UIWidgets.EditBoxMultiline, "Server message after the last cache goes (the stock win pop-up is suppressed). Placeholder text, Don sets it.", category: "Up The River - Messages")]
	string m_sLastCacheMessage;

	[Attribute("BLUFOR wins. The patrol made it back to the ship.", UIWidgets.EditBoxMultiline, "Server message when enough BLUFOR reach the exfil area after the last cache. Sent once. Placeholder text, Don sets it.", category: "Up The River - Messages")]
	string m_sExfilWinMessage;

	[Attribute("The Viet Cong win. Time is up and BLUFOR did not get out.", UIWidgets.EditBoxMultiline, "Server message at the mission time limit when the exfil message has not been sent. Sent once. Placeholder text, Don sets it.", category: "Up The River - Messages")]
	string m_sTimeLimitWinMessage;

	[Attribute(desc: "Placed crates the mission fills on the server a few seconds after the mission starts.", category: "Up The River - Crates")]
	ref array<ref CRF_UpTheRiverCrateStock> m_aCrateStocks;

	//===================================================================================
	// RUNTIME STATE
	//===================================================================================

	//! 0-based index of the cache that may be destroyed now; the cache count once all are down;
	//! -1 before the caches exist. Replicated for the Destroy Cache refusal and the search circle.
	[RplProp(onRplName: "OnCurrentCacheReplicated")]
	protected int m_iCurrentCacheIndex = -1;

	//! Server only
	protected bool m_bStartCountRecorded;
	protected int m_iStartingAttackers;
	protected bool m_bExfilCheckRunning;
	protected bool m_bExfilMessageSent;
	protected bool m_bTimeLimitMessageSent;
	protected float m_fNextMessageTime;
	protected ref array<string> m_aWarnedNames = {};

	//===================================================================================
	// LIFECYCLE
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		SetEventMask(owner, EntityEvent.INIT);
	}

	//------------------------------------------------------------------------------------------------
	//! Armed from EOnInit like Blue Dawn I and Boat Patrol
	override void EOnInit(IEntity owner)
	{
		super.EOnInit(owner);

		if (SCR_Global.IsEditMode() || !Replication.IsServer())
			return;

		CRF_UpTheRiverSelfCheck.Run();

		if (m_bRespawnOnCacheDestroyed)
			Print(string.Format("%1 'Respawn On Cache Destroyed' is on; Up The River ignores it and runs its own waves. Set it to 0.", LOG), LogLevel.WARNING);

		if (m_bEnableTeleportFlags)
			Print(string.Format("%1 'Enable Teleport Flags' is on; Up The River expects it off.", LOG), LogLevel.WARNING);

		GetGame().GetCallqueue().CallLater(ServerPoll, POLL_INTERVAL_MS, true);
		GetGame().GetCallqueue().CallLater(StockCrates, m_iInitDelayMs + CRATE_STOCK_EXTRA_DELAY_MS, false);
		GetGame().GetCallqueue().CallLater(CheckWorldSetup, m_iInitDelayMs + SETUP_CHECK_EXTRA_DELAY_MS, false);
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		if (GetGame())
		{
			GetGame().GetCallqueue().Remove(ServerPoll);
			GetGame().GetCallqueue().Remove(StockCrates);
			GetGame().GetCallqueue().Remove(CheckWorldSetup);
			GetGame().GetCallqueue().Remove(ExfilCheck);
			GetGame().GetCallqueue().Remove(RunWave);
			GetGame().GetCallqueue().Remove(BroadcastMessage);
		}

		super.OnDelete(owner);
	}

	//===================================================================================
	// PURE RULES (static, checked by CRF_UpTheRiverSelfCheck)
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! \param[in] destroyedByIndex Destroyed flag per 0-based cache index
	//! \return The first cache still standing, or the cache count when all are down
	static int FindCurrentCache(notnull array<bool> destroyedByIndex)
	{
		foreach (int i, bool destroyed : destroyedByIndex)
		{
			if (!destroyed)
				return i;
		}

		return destroyedByIndex.Count();
	}

	//------------------------------------------------------------------------------------------------
	//! Only the current cache may be destroyed
	static bool CanDestroyCache(int cacheIndex, int currentIndex)
	{
		return cacheIndex >= 0 && cacheIndex == currentIndex;
	}

	//------------------------------------------------------------------------------------------------
	//! Damage is on for the current cache only, and only once safestart is over
	static bool IsCacheDamageAllowed(int cacheIndex, int currentIndex, bool roundLive)
	{
		return roundLive && CanDestroyCache(cacheIndex, currentIndex);
	}

	//------------------------------------------------------------------------------------------------
	//! \return ceil(startCount / 2), at least 1
	static int GetExfilThreshold(int startCount)
	{
		int threshold = (startCount + 1) / 2;
		if (threshold < 1)
			threshold = 1;

		return threshold;
	}

	//------------------------------------------------------------------------------------------------
	//! The first win message stands: the exfil message is never sent after the time-out one
	static bool ShouldSendExfilMessage(bool allCachesDown, int attackersAtExfil, int threshold, bool exfilSent, bool timeLimitSent)
	{
		return allCachesDown && !exfilSent && !timeLimitSent && attackersAtExfil >= threshold;
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] timerRunning The mission clock is set (m_iTimeMissionEnds > 0) and a time limit exists
	static bool ShouldSendTimeLimitMessage(bool timerRunning, int timeLeftMs, bool exfilSent, bool timeLimitSent)
	{
		return timerRunning && timeLeftMs <= 0 && !exfilSent && !timeLimitSent;
	}

	//------------------------------------------------------------------------------------------------
	//! Wave plan per number of caches down
	//! \param[in] cachesDown 1 after cache 1, 2 after cache 2, 3 after cache 3
	static void GetWaveSchedule(int cachesDown, out CRF_UpTheRiverWavePoint attackerPoint, out CRF_UpTheRiverWavePoint defenderPoint)
	{
		attackerPoint = CRF_UpTheRiverWavePoint.NONE;
		defenderPoint = CRF_UpTheRiverWavePoint.NONE;

		switch (cachesDown)
		{
			case 1:
				attackerPoint = CRF_UpTheRiverWavePoint.ATTACKER_CACHE1;
				defenderPoint = CRF_UpTheRiverWavePoint.DEFENDER_MAIN;
				break;
			case 2:
				attackerPoint = CRF_UpTheRiverWavePoint.ATTACKER_CACHE2;
				defenderPoint = CRF_UpTheRiverWavePoint.DEFENDER_PRISON;
				break;
			case 3:
				defenderPoint = CRF_UpTheRiverWavePoint.DEFENDER_MAIN;
				break;
		}
	}

	//===================================================================================
	// CACHE ORDER (SERVER)
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	override protected void InitialiseCaches()
	{
		super.InitialiseCaches();

		UpdateCurrentCache();
		ApplyCacheDamage();
	}

	//------------------------------------------------------------------------------------------------
	//! The base turns damage on for every cache; here only the current one
	override protected void OnRoundLive()
	{
		RecordStartingAttackers();
		UpdateCurrentCache();
		ApplyCacheDamage();
	}

	//------------------------------------------------------------------------------------------------
	protected void ServerPoll()
	{
		if (IsRoundLive())
			RecordStartingAttackers();

		UpdateCurrentCache();

		// Re-applied every poll so it also covers anything that turned damage back on
		ApplyCacheDamage();

		CheckTimeLimit();
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateCurrentCache()
	{
		if (m_aCaches.IsEmpty())
			return;

		array<bool> destroyedByIndex = {};
		for (int i = 0; i < m_aCaches.Count(); i++)
			destroyedByIndex.Insert(false);

		foreach (CRF_CacheHuntCacheData cache : m_aCaches)
		{
			if (cache && destroyedByIndex.IsIndexValid(cache.m_iIndex))
				destroyedByIndex[cache.m_iIndex] = cache.m_bDestroyed;
		}

		int current = FindCurrentCache(destroyedByIndex);
		if (current == m_iCurrentCacheIndex)
			return;

		m_iCurrentCacheIndex = current;
		Replication.BumpMe();
		Print(string.Format("%1 Current cache is now %2 of %3.", LOG, m_iCurrentCacheIndex + 1, m_aCaches.Count()), LogLevel.NORMAL);
	}

	//------------------------------------------------------------------------------------------------
	protected void ApplyCacheDamage()
	{
		bool roundLive = IsRoundLive();

		foreach (CRF_CacheHuntCacheData cache : m_aCaches)
		{
			if (cache && !cache.m_bDestroyed)
				cache.SetDamageEnabled(IsCacheDamageAllowed(cache.m_iIndex, m_iCurrentCacheIndex, roundLive));
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Server check behind the client refusal: a request for a later cache is dropped
	override void RequestDestroyCache(IEntity cache, int playerId)
	{
		if (Replication.IsServer() && cache)
		{
			CRF_CacheHuntCacheData data = GetCacheDataForEntity(cache);
			if (data && !CanDestroyCache(data.m_iIndex, m_iCurrentCacheIndex))
			{
				Print(string.Format("%1 Rejected a Destroy Cache request from player %2 for cache %3: cache %4 is current.", LOG, playerId, data.m_iIndex + 1, m_iCurrentCacheIndex + 1), LogLevel.NORMAL);
				return;
			}
		}

		super.RequestDestroyCache(cache, playerId);
	}

	//------------------------------------------------------------------------------------------------
	//! Any machine, replicated state only. Used by the Destroy Cache action refusal.
	//! \param[in] cacheId RplId of the cache entity
	//! \param[out] currentNumber 1-based number of the current cache
	//! \return True when this cache is standing and is not the current one
	bool IsCacheLocked(RplId cacheId, out int currentNumber)
	{
		currentNumber = m_iCurrentCacheIndex + 1;

		if (m_iCurrentCacheIndex < 0)
			return false;

		foreach (int slot, RplId activeId : m_aActiveCacheRplIds)
		{
			if (activeId != cacheId || !m_aActiveCacheIndices.IsIndexValid(slot))
				continue;

			return !CanDestroyCache(m_aActiveCacheIndices[slot], m_iCurrentCacheIndex);
		}

		return false;
	}

	//------------------------------------------------------------------------------------------------
	override void OnCacheDestroyed(int index)
	{
		CRF_CacheHuntCacheData data;
		if (Replication.IsServer())
			data = GetCacheData(index);

		if (!data || data.m_bDestroyed)
		{
			super.OnCacheDestroyed(index);
			return;
		}

		if (index != m_iCurrentCacheIndex)
			Print(string.Format("%1 Cache %2 went down out of order (current was %3).", LOG, index + 1, m_iCurrentCacheIndex + 1), LogLevel.WARNING);

		// The base shows "All caches destroyed! ... wins the cache hunt" only while this is false
		if (m_iCachesDestroyed + 1 >= m_iCacheTotal)
			m_bAllCachesDestroyed = true;

		super.OnCacheDestroyed(index);

		UpdateCurrentCache();
		ApplyCacheDamage();

		int cachesDown = m_iCachesDestroyed;
		SendServerMessage(GetCacheMessage(cachesDown));

		int waveDelayMs = 0;
		if (m_iWaveDelaySeconds > 0)
			waveDelayMs = m_iWaveDelaySeconds * 1000;

		GetGame().GetCallqueue().CallLater(RunWave, waveDelayMs, false, cachesDown);

		if (cachesDown >= m_iCacheTotal && !m_bExfilCheckRunning)
		{
			m_bExfilCheckRunning = true;
			GetGame().GetCallqueue().CallLater(ExfilCheck, EXFIL_CHECK_INTERVAL_MS, true);
			Print(string.Format("%1 All %2 caches down. Exfil check every %3 s, %4 of %5 starting BLUFOR needed within %6 m of '%7'.",
				LOG, m_iCacheTotal, EXFIL_CHECK_INTERVAL_MS / 1000, GetExfilThreshold(m_iStartingAttackers), m_iStartingAttackers, m_fExfilRadius, m_sExfilCentreName), LogLevel.NORMAL);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected string GetCacheMessage(int cachesDown)
	{
		if (cachesDown >= m_iCacheTotal)
			return m_sLastCacheMessage;

		switch (cachesDown)
		{
			case 1: return m_sCache1Message;
			case 2: return m_sCache2Message;
		}

		return "";
	}

	//===================================================================================
	// RESPAWN WAVES (SERVER)
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! Up The River runs its own waves; the stock wave on every cache is never used
	override protected void RespawnBothSides()
	{
		Print(string.Format("%1 Stock Cache Hunt wave skipped; Up The River calls its own waves.", LOG), LogLevel.NORMAL);
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] cachesDown How many caches are down (an int: CallLater can't carry entity ids)
	protected void RunWave(int cachesDown)
	{
		CRF_UpTheRiverWavePoint attackerPoint, defenderPoint;
		GetWaveSchedule(cachesDown, attackerPoint, defenderPoint);

		if (attackerPoint != CRF_UpTheRiverWavePoint.NONE)
			RespawnSideAt(m_AttackingSide, m_sAttackerDefaultSpawnName, GetWavePointName(attackerPoint));
		else
			Print(string.Format("%1 No %2 wave after cache %3.", LOG, m_AttackingSide, cachesDown), LogLevel.NORMAL);

		if (defenderPoint != CRF_UpTheRiverWavePoint.NONE)
			RespawnSideAt(m_DefendingSide, m_sDefenderDefaultSpawnName, GetWavePointName(defenderPoint));
		else
			Print(string.Format("%1 No %2 wave after cache %3.", LOG, m_DefendingSide, cachesDown), LogLevel.NORMAL);
	}

	//------------------------------------------------------------------------------------------------
	protected string GetWavePointName(CRF_UpTheRiverWavePoint point)
	{
		switch (point)
		{
			case CRF_UpTheRiverWavePoint.ATTACKER_CACHE1: return m_sWaveAttackerCache1Name;
			case CRF_UpTheRiverWavePoint.ATTACKER_CACHE2: return m_sWaveAttackerCache2Name;
			case CRF_UpTheRiverWavePoint.DEFENDER_MAIN: return m_sWaveDefenderMainName;
			case CRF_UpTheRiverWavePoint.DEFENDER_PRISON: return m_sWaveDefenderPrisonName;
		}

		return "";
	}

	//------------------------------------------------------------------------------------------------
	//! RespawnSide sends every dead slotted player of the side to the side's default static
	//! spawn (MIS-0005). So the default spawn is moved onto the wave point with MoveTo_S, the
	//! side is respawned, and the spawn is moved straight back, all in the same call: the
	//! Lobby spawns the characters synchronously and reads the spawn's position as it does.
	//! The spawn is never switched off, so the side always keeps its active default spawn,
	//! and late joiners land on it where it normally stands.
	protected void RespawnSideAt(FactionKey side, string defaultSpawnName, string wavePointName)
	{
		COA_RespawnManager respawnManager = GetRespawnManager();
		if (!respawnManager)
		{
			Print(string.Format("%1 No respawn manager; %2 wave not run.", LOG, side), LogLevel.WARNING);
			return;
		}

		COA_StaticSpawnPoint defaultSpawn = COA_StaticSpawnPoint.Cast(FindNamedEntity(defaultSpawnName, string.Format("%1 default static spawn", side)));

		IEntity wavePoint;
		if (!wavePointName.IsEmpty())
			wavePoint = FindNamedEntity(wavePointName, "wave point");

		bool moved = false;
		vector homeTransform[4];

		if (defaultSpawn && wavePoint && wavePoint != defaultSpawn)
		{
			vector waveTransform[4];
			defaultSpawn.GetWorldTransform(homeTransform);
			wavePoint.GetWorldTransform(waveTransform);
			defaultSpawn.MoveTo_S(waveTransform);
			moved = true;
		}

		Print(string.Format("%1 %2 wave at '%3' (default spawn moved: %4).", LOG, side, wavePointName, moved), LogLevel.NORMAL);
		respawnManager.RespawnSide(side);

		if (moved)
			defaultSpawn.MoveTo_S(homeTransform);
	}

	//===================================================================================
	// WIN MESSAGES (SERVER)
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! N = BLUFOR players alive in a slot when the round goes live. Fixed from then on.
	protected void RecordStartingAttackers()
	{
		if (m_bStartCountRecorded)
			return;

		m_bStartCountRecorded = true;
		m_iStartingAttackers = CountLivingAttackers(vector.Zero, -1);

		Print(string.Format("%1 Round live: %2 %3 players spawned. Exfil needs %4.", LOG, m_iStartingAttackers, m_AttackingSide, GetExfilThreshold(m_iStartingAttackers)), LogLevel.NORMAL);
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] radius Flat radius around centre in metres; below 0 counts everywhere
	protected int CountLivingAttackers(vector centre, float radius)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (!slottingManager || !playerManager)
			return 0;

		int count;
		array<int> players = {};
		playerManager.GetAllPlayers(players);

		foreach (int playerId : players)
		{
			if (!slottingManager.IsPlayerInASlot(playerId) || slottingManager.IsPlayerConsideredDead(playerId))
				continue;

			Faction faction = slottingManager.GetPlayerSlotFaction(playerId, true);
			if (!faction || faction.GetFactionKey() != m_AttackingSide)
				continue;

			IEntity character = playerManager.GetPlayerControlledEntity(playerId);
			if (!character)
				continue;

			SCR_DamageManagerComponent damageManager = SCR_DamageManagerComponent.Cast(character.FindComponent(SCR_DamageManagerComponent));
			if (damageManager && damageManager.GetState() == EDamageState.DESTROYED)
				continue;

			if (radius >= 0 && vector.DistanceXZ(character.GetOrigin(), centre) > radius)
				continue;

			count++;
		}

		return count;
	}

	//------------------------------------------------------------------------------------------------
	//! UTR-6 hook: living prisoners within the exfil area. No prisoners exist yet, so 0.
	protected int CountLivingPrisonersAtExfil(vector centre, float radius)
	{
		return 0;
	}

	//------------------------------------------------------------------------------------------------
	protected void ExfilCheck()
	{
		if (m_bExfilMessageSent || m_bTimeLimitMessageSent)
		{
			GetGame().GetCallqueue().Remove(ExfilCheck);
			return;
		}

		IEntity centre = FindNamedEntity(m_sExfilCentreName, "exfil centre");
		if (!centre)
			return;

		vector origin = centre.GetOrigin();
		int atExfil = CountLivingAttackers(origin, m_fExfilRadius) + CountLivingPrisonersAtExfil(origin, m_fExfilRadius);
		int threshold = GetExfilThreshold(m_iStartingAttackers);

		if (!ShouldSendExfilMessage(m_iCachesDestroyed >= m_iCacheTotal, atExfil, threshold, m_bExfilMessageSent, m_bTimeLimitMessageSent))
			return;

		m_bExfilMessageSent = true;
		GetGame().GetCallqueue().Remove(ExfilCheck);
		Print(string.Format("%1 Exfil reached: %2 at the ship, %3 needed (N = %4).", LOG, atExfil, threshold, m_iStartingAttackers), LogLevel.NORMAL);
		SendServerMessage(m_sExfilWinMessage);
	}

	//------------------------------------------------------------------------------------------------
	//! The Lobby never ends the mission at the limit (MIS-0026), so the limit is read here on
	//! every poll. Admins can move the end time, so it is never cached.
	protected void CheckTimeLimit()
	{
		if (m_bTimeLimitMessageSent || m_bExfilMessageSent)
			return;

		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		COA_GameTimerManager timerManager = COA_GameTimerManager.GetInstance();

		bool timerRunning = gamemode && timerManager && gamemode.m_iTimeLimitMinutes > 0 && timerManager.m_iTimeMissionEnds > 0;
		int timeLeftMs = 0;
		if (timerRunning)
			timeLeftMs = timerManager.m_iTimeMissionEnds - (int)GetGame().GetWorld().GetWorldTime();

		if (!ShouldSendTimeLimitMessage(timerRunning, timeLeftMs, m_bExfilMessageSent, m_bTimeLimitMessageSent))
			return;

		m_bTimeLimitMessageSent = true;
		Print(string.Format("%1 Mission time limit reached without exfil.", LOG), LogLevel.NORMAL);
		SendServerMessage(m_sTimeLimitWinMessage);
	}

	//===================================================================================
	// SERVER MESSAGES
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! A new hint replaces the one on screen (MIS-0012), so messages are spaced out
	protected void SendServerMessage(string text)
	{
		if (text.IsEmpty())
			return;

		float now = GetGame().GetWorld().GetWorldTime();
		float delay = Math.Max(m_fNextMessageTime - now, 0);
		m_fNextMessageTime = now + delay + MESSAGE_SPACING_MS;

		GetGame().GetCallqueue().CallLater(BroadcastMessage, (int)delay, false, text);
	}

	//------------------------------------------------------------------------------------------------
	protected void BroadcastMessage(string text)
	{
		Print(string.Format("%1 Server message: %2", LOG, text), LogLevel.NORMAL);

		COA_RplBroadcastManager broadcastManager = GetBroadcastManager();
		if (broadcastManager)
			broadcastManager.SendHint(text);
	}

	//===================================================================================
	// CRATES AND SETUP CHECKS (SERVER)
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	protected void StockCrates()
	{
		if (!m_aCrateStocks)
			return;

		foreach (CRF_UpTheRiverCrateStock stock : m_aCrateStocks)
		{
			if (!stock || !stock.m_aPrefabs)
				continue;

			IEntity crate = FindNamedEntity(stock.m_sCrateName, "crate");
			if (!crate)
				continue;

			InventoryStorageManagerComponent manager = InventoryStorageManagerComponent.Cast(crate.FindComponent(InventoryStorageManagerComponent));
			BaseInventoryStorageComponent storage = BaseInventoryStorageComponent.Cast(crate.FindComponent(SCR_UniversalInventoryStorageComponent));
			if (!manager || !storage)
			{
				Print(string.Format("%1 Crate '%2' has no inventory to stock.", LOG, stock.m_sCrateName), LogLevel.WARNING);
				continue;
			}

			int added, failed;
			foreach (int i, ResourceName prefab : stock.m_aPrefabs)
			{
				int count = 1;
				if (stock.m_aCounts && stock.m_aCounts.IsIndexValid(i))
					count = stock.m_aCounts[i];

				for (int n = 0; n < count; n++)
				{
					if (manager.TrySpawnPrefabToStorage(prefab, storage))
						added++;
					else
						failed++;
				}
			}

			Print(string.Format("%1 Stocked '%2': %3 items in, %4 didn't fit.", LOG, stock.m_sCrateName, added, failed), LogLevel.NORMAL);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! One warning per missing name or setup problem; the mission keeps running
	protected void CheckWorldSetup()
	{
		CheckDefaultSpawn(m_AttackingSide, m_sAttackerDefaultSpawnName);
		CheckDefaultSpawn(m_DefendingSide, m_sDefenderDefaultSpawnName);

		array<string> pointNames = {m_sWaveAttackerCache1Name, m_sWaveAttackerCache2Name, m_sWaveDefenderMainName, m_sWaveDefenderPrisonName};
		foreach (string pointName : pointNames)
		{
			if (!pointName.IsEmpty())
				FindNamedEntity(pointName, "wave point");
		}

		FindNamedEntity(m_sExfilCentreName, "exfil centre");
	}

	//------------------------------------------------------------------------------------------------
	protected void CheckDefaultSpawn(FactionKey side, string spawnName)
	{
		IEntity entity = FindNamedEntity(spawnName, string.Format("%1 default static spawn", side));
		if (entity)
		{
			COA_StaticSpawnPoint spawn = COA_StaticSpawnPoint.Cast(entity);
			if (!spawn)
				Print(string.Format("%1 '%2' is not a COA_StaticSpawnPoint; %3 waves land on the side's default spawn where it stands.", LOG, spawnName, side), LogLevel.WARNING);
			else if (!spawn.m_bIsDefaultSpawn || !spawn.m_SpawnPointSettings || !spawn.m_SpawnPointSettings.GetIsActiveSpawnPoint())
				Print(string.Format("%1 '%2' must be active and flagged Is Default Spawn.", LOG, spawnName), LogLevel.WARNING);
		}

		COA_RespawnManager respawnManager = GetRespawnManager();
		if (!respawnManager)
			return;

		int defaults;
		foreach (COA_SpawnPointData data : respawnManager.GetFactionSpawnpoints(side))
		{
			if (data && respawnManager.IsDefaultSpawn(data))
				defaults++;
		}

		if (defaults != 1)
			Print(string.Format("%1 %2 has %3 active default spawns; Up The River needs exactly 1 (the Lobby loops with none, and a wave moves only the named one).", LOG, side, defaults), LogLevel.WARNING);
	}

	//------------------------------------------------------------------------------------------------
	//! \return The named entity, or null with one warning per missing name
	protected IEntity FindNamedEntity(string entityName, string what)
	{
		IEntity entity;
		if (!entityName.IsEmpty())
			entity = GetGame().GetWorld().FindEntityByName(entityName);

		if (!entity && !m_aWarnedNames.Contains(what + "|" + entityName))
		{
			m_aWarnedNames.Insert(what + "|" + entityName);
			Print(string.Format("%1 No %2 named '%3' in the world.", LOG, what, entityName), LogLevel.WARNING);
		}

		return entity;
	}

	//===================================================================================
	// SEARCH CIRCLES (CLIENT)
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	protected void OnCurrentCacheReplicated()
	{
		UpdateLocalMarkers();
	}

	//------------------------------------------------------------------------------------------------
	//! \return True when this search circle centre belongs to the current cache
	protected bool IsCurrentSearchPosition(vector position)
	{
		int slot = m_aSearchMarkerPositions.Find(position);
		return slot != -1 && m_aActiveCacheIndices.IsIndexValid(slot) && m_aActiveCacheIndices[slot] == m_iCurrentCacheIndex;
	}

	//------------------------------------------------------------------------------------------------
	//! Only the current cache gets a circle. Returning null makes the base skip it and retry
	//! on its next poll, so the next circle appears once its cache becomes current.
	//! The defenders' exact cache markers are left alone: VC still see every standing cache.
	override protected IEntity SpawnLocalSearchMarker(vector position)
	{
		if (!IsCurrentSearchPosition(position))
			return null;

		return super.SpawnLocalSearchMarker(position);
	}

	//------------------------------------------------------------------------------------------------
	//! Drops a circle whose cache stopped being current while still standing
	override protected void UpdateSearchMarkers()
	{
		for (int i = m_aLocalSearchMarkerPositions.Count() - 1; i >= 0; i--)
		{
			if (IsCurrentSearchPosition(m_aLocalSearchMarkerPositions[i]))
				continue;

			if (m_aLocalSearchMarkers.IsIndexValid(i))
			{
				IEntity marker = m_aLocalSearchMarkers[i];
				if (marker)
					SCR_EntityHelper.DeleteEntityAndChildren(marker);

				m_aLocalSearchMarkers.Remove(i);
			}

			m_aLocalSearchMarkerPositions.Remove(i);
		}

		super.UpdateSearchMarkers();
	}

	//===================================================================================
	// CONSTANTS
	//===================================================================================

	protected static const string LOG						= "[CRF_UpTheRiver]";
	protected static const int POLL_INTERVAL_MS				= 2000;
	protected static const int EXFIL_CHECK_INTERVAL_MS		= 5000;
	protected static const int CRATE_STOCK_EXTRA_DELAY_MS	= 3000;
	protected static const int SETUP_CHECK_EXTRA_DELAY_MS	= 4000;
	protected static const float MESSAGE_SPACING_MS			= 9000;
}

//------------------------------------------------------------------------------------
//! Up The River only: a cache that is not the current one says which cache comes first.
//! Reads replicated state only. Every other mission falls through to the stock action.
modded class CRF_CacheHunt_DestroyAction
{
	//------------------------------------------------------------------------------------------------
	override bool CanBePerformedScript(IEntity user)
	{
		CRF_UpTheRiverGamemodeManager upTheRiver = CRF_UpTheRiverGamemodeManager.Cast(CRF_CacheHuntGamemodeManager.GetInstance());
		if (upTheRiver && upTheRiver.IsRoundLive())
		{
			int currentNumber;
			if (upTheRiver.IsCacheLocked(GetCacheRplId(), currentNumber))
			{
				SetCannotPerformReason(string.Format(upTheRiver.m_sCacheLockedReason, currentNumber));
				return false;
			}
		}

		return super.CanBePerformedScript(user);
	}
}
