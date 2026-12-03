//------------------------------------------------------------------------------------
// CRF_UpTheRiverGamemodeManager: Up The River (Cache Hunt variant, Vin Drin Dop).
//
// BLUFOR (attackers) destroy 4 VC caches (A to D, D the prison camp) in a fixed order. Only
// the current cache can be damaged or destroyed, and BLUFOR see a search circle around the
// current cache only. Respawn is off in the Lobby settings: the only respawns are the waves
// this script calls after each cache (both sides after every cache). After the last cache
// BLUFOR exfil to the ship. Wins are server messages only; the gamemode state is never
// changed and admins end the mission.
// Crates (prison arsenal) are stocked on the server from attribute arrays. The THUNDER howitzer
// ammo crate is filled to its caps at round start and topped back up each time a cache falls
// (UTR_ThunderAmmo.c).
//
// Prison phase: from the BLUFOR tent wave after cache C until the last cache goes, a BLUFOR
// player who dies has the slot moved to the prison faction (CIV) and is respawned once in a
// prison cell, 30 s later, by a direct RespawnPlayer call (Boat Patrol SendToJail without its
// CanPlayerRespawn gate). Prisoners are freed by the map's own cage gates. The prison lists
// are keyed by slot id, so a reconnect with a new player id keeps its place.
//
// After the last cache no wave runs for either side in the shipped setup (the after-last BLUFOR
// point is empty, the VC switch is off, prisoners are not returned), so anyone who dies then
// stays in spectator to the end. With the BLUFOR point named, dead prisoner slots can go back
// to BLUFOR for that wave (role and group restored, m_bReturnPrisonersAfterLast).
//
// Tunnel map: on machines that render, this component starts CRF_UpTheRiverTunnelMap
// (CRF_UpTheRiverTunnelMap.c) and gives it a POSTFRAME event while its overlay is on the map.
// The tunnel teleport actions (UTR_TunnelAction.c) are separate from this file; this file only
// clears their shared site table at game start.
//
// Started from the Blue Dawn I manager.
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

	[Attribute("0", UIWidgets.CheckBox, "Top up this crate when the prison phase starts.")]
	bool m_bTopUpWhenPrisonOpens;
}

//------------------------------------------------------------------------------------
//! Where a side's default spawn normally stands, recorded once at setup
class CRF_UpTheRiverSpawnHome
{
	bool m_bRecorded;
	vector m_mTransform[4];
}

//------------------------------------------------------------------------------------
//! A prisoner's slot as it was before the prison step moved it, so the after-last-cache wave can restore it
class CRF_UpTheRiverPrisonerRecord
{
	int m_iSlotId;
	COA_EGearRole m_eRole;
	RplId m_GroupRplId;

	//------------------------------------------------------------------------------------------------
	//! \return The record of a slot, or null
	static CRF_UpTheRiverPrisonerRecord Find(notnull array<ref CRF_UpTheRiverPrisonerRecord> records, int slotId)
	{
		foreach (CRF_UpTheRiverPrisonerRecord record : records)
		{
			if (record && record.m_iSlotId == slotId)
				return record;
		}

		return null;
	}

	//------------------------------------------------------------------------------------------------
	//! Keeps the first original of a slot; a later call for the same slot changes nothing
	//! \return The stored record
	static CRF_UpTheRiverPrisonerRecord Store(notnull array<ref CRF_UpTheRiverPrisonerRecord> records, int slotId, COA_EGearRole role, RplId groupRplId)
	{
		CRF_UpTheRiverPrisonerRecord record = Find(records, slotId);
		if (record)
			return record;

		record = new CRF_UpTheRiverPrisonerRecord();
		record.m_iSlotId = slotId;
		record.m_eRole = role;
		record.m_GroupRplId = groupRplId;
		records.Insert(record);
		return record;
	}
}

//------------------------------------------------------------------------------------
//! Where a wave lands. Each value maps to one wave point name attribute.
enum CRF_UpTheRiverWavePoint
{
	NONE,
	ATTACKER_TENTS,			//!< BLUFOR medical tents after cache A, B and C
	ATTACKER_AFTER_LAST,	//!< BLUFOR wave after the last cache (exfil point), only when its attribute is set
	DEFENDER_MAIN,			//!< VC main spawn (spawn bunker)
	DEFENDER_PRISON			//!< VC prison camp spawn
}

//------------------------------------------------------------------------------------
[ComponentEditorProps(category: "Game Mode Component", description: "Up The River: Cache Hunt with ordered caches, scripted respawn waves, a one-time prison respawn, an exfil win message, a time-out win message and stocked crates")]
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

	[Attribute("utr_wave_blufor_tents", UIWidgets.EditBox, "Entity where the BLUFOR waves after cache A, B and C land (the medical tents). Empty = the BLUFOR default spawn where it stands.", category: "Up The River - Spawns")]
	string m_sWaveAttackerTentsName;

	[Attribute("", UIWidgets.EditBox, "Entity where a BLUFOR wave after the last cache lands (exfil point). Empty = no BLUFOR wave after the last cache (the shipped setup: BLUFOR who die after the last cache stay in spectator).", category: "Up The River - Spawns")]
	string m_sWavePointBluforAfterD;

	[Attribute("0", UIWidgets.CheckBox, "Only with a BLUFOR wave after the last cache: dead prisoner slots go back to BLUFOR (original role and group, BLUFOR gear) so they respawn too. Off = they stay in spectator.", category: "Up The River - Spawns")]
	bool m_bReturnPrisonersAfterLast;

	[Attribute("0", UIWidgets.CheckBox, "On = the VC get a wave at the main spawn after the last cache too. Off = no VC wave after the last cache (the shipped setup: VC who die after the last cache stay in spectator).", category: "Up The River - Spawns")]
	bool m_bDefenderWaveAfterLast;

	[Attribute("utr_wave_vc_main", UIWidgets.EditBox, "Entity where the VC waves after cache A and B land, and after the last cache with Defender Wave After Last on (main spawn, spawn bunker). Empty = the VC default spawn where it stands.", category: "Up The River - Spawns")]
	string m_sWaveDefenderMainName;

	[Attribute("utr_wave_vc_prison", UIWidgets.EditBox, "Entity where the VC wave after cache C lands (prison camp). Empty = the VC default spawn where it stands.", category: "Up The River - Spawns")]
	string m_sWaveDefenderPrisonName;

	[Attribute("8", UIWidgets.Slider, "Seconds between a cache going down and its respawn wave, so players killed by the cache blast or the fight right after still make the wave.", params: "0 120 1", category: "Up The River - Spawns")]
	int m_iWaveDelaySeconds;

	[Attribute("CIV", UIWidgets.EditBox, "Faction a dead BLUFOR player's slot moves to for the prison respawn. Its gearscript (plugin 3) is the prisoner kit. It needs no slots of its own.", category: "Up The River - Prison")]
	string m_sPrisonFactionKey;

	[Attribute("30", UIWidgets.Slider, "Seconds between a BLUFOR death in the prison phase and the respawn in a cell.", params: "1 300 1", category: "Up The River - Prison")]
	int m_iPrisonRespawnDelaySeconds;

	[Attribute("", UIWidgets.Auto, "Names of the prison cell spawn points (UTR_PrisonCellSpawn.et: prison faction, NOT Is Default Spawn, radius 0), several per cage. Prisoners are spread over them in turn, so they don't stack. Keep them active the whole round.", category: "Up The River - Prison")]
	ref array<string> m_aPrisonCellSpawnNames;

	[Attribute("You were taken prisoner. Only someone outside the cage can open the gate. If you die again, you spectate.", UIWidgets.EditBoxMultiline, "Pop-up a player gets on waking up in a cell. Placeholder text, set before release.", category: "Up The River - Prison")]
	string m_sPrisonerText;

	[Attribute("utr_exfil_ship", UIWidgets.EditBox, "Name of the entity at the centre of the exfil area (the battleship).", category: "Up The River - Exfil")]
	string m_sExfilCentreName;

	[Attribute("300", UIWidgets.Slider, "Exfil radius around the exfil centre, in metres (measured flat, height ignored).", params: "10 2000 10", category: "Up The River - Exfil")]
	float m_fExfilRadius;

	[Attribute("utr_thunder_pole_firebase", UIWidgets.EditBox, "Name of the entity at the centre of the second exfil area (the firebase). Empty = no second area.", category: "Up The River - Exfil")]
	string m_sExfilFirebaseName;

	[Attribute("50", UIWidgets.Slider, "Radius of the firebase exfil area, in metres (measured flat, height ignored). Standing inside it counts like standing at the ship.", params: "10 500 5", category: "Up The River - Exfil")]
	float m_fExfilFirebaseRadius;

	[Attribute("Locked: destroy %1 first", UIWidgets.EditBox, "Shown on the Destroy Cache action of a cache that is not the current one. %1 is the current cache's name as the stock pop-ups and VC markers show it (Cache A, Cache B, Cache C, Cache D).", category: "Up The River - Messages")]
	string m_sCacheLockedReason;

	[Attribute("", UIWidgets.EditBoxMultiline, "Server message after cache A (the first) goes. Empty = none (the stock cache pop-up still shows).", category: "Up The River - Messages")]
	string m_sCache1Message;

	[Attribute("", UIWidgets.EditBoxMultiline, "Server message after cache B (the second) goes. Empty = none (the stock cache pop-up still shows).", category: "Up The River - Messages")]
	string m_sCache2Message;

	[Attribute("", UIWidgets.EditBoxMultiline, "Server message after cache C (the third) goes. Empty = none (the stock cache pop-up still shows).", category: "Up The River - Messages")]
	string m_sCache3Message;

	[Attribute("All caches destroyed. BLUFOR, get back to the ship.", UIWidgets.EditBoxMultiline, "Server message after the last cache goes (the stock win pop-up is suppressed). Placeholder text, set before release.", category: "Up The River - Messages")]
	string m_sLastCacheMessage;

	[Attribute("BLUFOR wins. The patrol made it back to the ship.", UIWidgets.EditBoxMultiline, "Server message when enough BLUFOR reach the exfil area after the last cache. Sent once. Placeholder text, set before release.", category: "Up The River - Messages")]
	string m_sExfilWinMessage;

	[Attribute("The Viet Cong win. Time is up and BLUFOR did not get out.", UIWidgets.EditBoxMultiline, "Server message at the mission time limit when the exfil message has not been sent. Sent once. Placeholder text, set before release.", category: "Up The River - Messages")]
	string m_sTimeLimitWinMessage;

	[Attribute(desc: "Placed crates the mission fills on the server a few seconds after the mission starts (prison arsenal crate).", category: "Up The River - Crates")]
	ref array<ref CRF_UpTheRiverCrateStock> m_aCrateStocks;

	[Attribute(desc: "Respawn gear crates, one entry per crate: its name, the wave point it belongs to, the item prefabs and how many of each. Filled when the mission starts, then topped back up to the list on every wave called at that wave point (UTR_RespawnCrates.c). Nothing is ever removed.", category: "Up The River - Crates")]
	ref array<ref CRF_UpTheRiverRespawnCrate> m_aRespawnCrates;

	[Attribute("utr_thunder_ammo_crate", UIWidgets.EditBox, "Name of the placed THUNDER howitzer ammo crate (UTR_ThunderAmmoCrate.et). It is filled to the caps a few seconds after the mission starts and topped back up to the caps each time a cache is destroyed.", category: "Up The River - Artillery")]
	string m_sThunderAmmoCrateName;

	[Attribute("", UIWidgets.ResourceNamePicker, "Howitzer round prefabs the crate holds.", params: "et", category: "Up The River - Artillery")]
	ref array<ResourceName> m_aThunderAmmoPrefabs;

	[Attribute("", UIWidgets.Auto, "Cap per round type, in the same order as the prefabs. A top-up adds rounds until the crate holds this many of that type (rounds put back count) and never goes above it. A missing entry counts as 0.", category: "Up The River - Artillery")]
	ref array<int> m_aThunderAmmoCaps;

	[Attribute("", UIWidgets.Auto, "Names shown on the tunnel teleport actions, entry 1 for tunnel site 1 and so on (utr_tun_<n>). An empty or missing entry uses the default: HQ bunker, Prison camp, Bone cave, Cache A Tunnels, Cache B Tunnels, Hill House, (entry 7 unused, site removed), Cache C Tunnels, River Village, then Site <n>.", category: "Up The River - Tunnels")]
	ref array<string> m_aTunnelSiteLabels;

	[Attribute("30", UIWidgets.EditBox, "Minutes after safe start ends before the weather turns to a heavy thunderstorm. 0 or less turns it off.", category: "UTR Weather")]
	protected int m_iStormDelayMinutes;

	//===================================================================================
	// RUNTIME STATE
	//===================================================================================

	//! 0-based index of the cache that may be destroyed now; the cache count once all are down;
	//! -1 before the caches exist. Replicated for the Destroy Cache refusal and the search circle.
	[RplProp(onRplName: "OnCurrentCacheReplicated")]
	protected int m_iCurrentCacheIndex = -1;

	//! Server only
	protected ref UTR_Storm m_Storm;
	protected bool m_bStartCountRecorded;
	protected int m_iStartingAttackers;
	protected bool m_bExfilCheckRunning;
	protected bool m_bExfilMessageSent;
	protected bool m_bTimeLimitMessageSent;
	protected float m_fNextMessageTime;
	protected ref array<string> m_aWarnedNames = {};
	protected ref CRF_UpTheRiverSpawnHome m_AttackerHome = new CRF_UpTheRiverSpawnHome();
	protected ref CRF_UpTheRiverSpawnHome m_DefenderHome = new CRF_UpTheRiverSpawnHome();

	//! Server only: prison phase
	protected bool m_bPrisonPhaseStarted;
	protected int m_iNextCellIndex;
	protected ref array<int> m_aPrisonUsedSlotIds = {};			//!< Slots that had their one prison respawn (slot id, not player id)
	protected ref array<int> m_aPrisonPendingSlotIds = {};		//!< Dead slots waiting for the cell respawn
	protected ref array<ref CRF_UpTheRiverPrisonerRecord> m_aPrisonerRecords = {};	//!< Role and group each prisoner slot had before the move
	protected ref array<SCR_AIGroup> m_aPrisonGroups = {};

	//! Server only: fills each boat's tanks to 100 percent when its spawner puts a new vehicle out
	protected ref UTR_BoatFuel m_BoatFuel = new UTR_BoatFuel();

	//! Client only (any machine that renders): the tunnel map overlay
	protected ref CRF_UpTheRiverTunnelMap m_TunnelMap;
	protected ref UTR_TravelService m_TravelService;
	protected COA_Gamemode m_TravelGamemode;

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

		// A tunnel site table left from an earlier world in this process must not be reused
		UTR_TunnelNetwork.ClearShared();

		// Tunnel map overlay: only where a map can be shown (a dedicated server renders nothing)
		if (!SCR_Global.IsEditMode() && !System.IsConsoleApp())
			m_TunnelMap = new CRF_UpTheRiverTunnelMap(this);

		if (SCR_Global.IsEditMode() || !Replication.IsServer())
			return;

		m_Storm = new UTR_Storm(m_iStormDelayMinutes);
		m_TravelGamemode = COA_Gamemode.GetInstance();
		if (m_TravelGamemode)
		{
			m_TravelGamemode.GetOnPlayerSpawned().Insert(OnTunnelMapSpawn);
			m_TravelGamemode.GetOnStateChanged().Insert(OnTravelGamemodeStateChanged);
			OnTravelGamemodeStateChanged();
		}

		CRF_UpTheRiverSelfCheck.Run(m_fDestroyFuseSeconds, true);

		if (m_bRespawnOnCacheDestroyed)
			Print(string.Format("%1 'Respawn On Cache Destroyed' is on; Up The River ignores it and runs its own waves. Set it to 0.", LOG), LogLevel.WARNING);

		GetGame().GetCallqueue().CallLater(ServerPoll, POLL_INTERVAL_MS, true);
		GetGame().GetCallqueue().CallLater(BoatFuelPoll, BOAT_FUEL_POLL_MS, true);
		GetGame().GetCallqueue().CallLater(StockCrates, m_iInitDelayMs + CRATE_STOCK_EXTRA_DELAY_MS, false);
		GetGame().GetCallqueue().CallLater(CheckWorldSetup, m_iInitDelayMs + SETUP_CHECK_EXTRA_DELAY_MS, false);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnTunnelMapSpawn(int playerId, IEntity character)
	{
		GetGame().GetCallqueue().CallLater(CRF_UpTheRiverTunnelMap.EnsureItem, 2000, false, playerId, character, m_DefendingSide);
	}

	override void OnDelete(IEntity owner)
	{
		if (m_TravelGamemode)
		{
			m_TravelGamemode.GetOnPlayerSpawned().Remove(OnTunnelMapSpawn);
			m_TravelGamemode.GetOnStateChanged().Remove(OnTravelGamemodeStateChanged);
		}
		StopTravelService();

		if (GetGame())
		{
			GetGame().GetCallqueue().Remove(ServerPoll);
			GetGame().GetCallqueue().Remove(CRF_UpTheRiverTunnelMap.EnsureItem);
			GetGame().GetCallqueue().Remove(BoatFuelPoll);
			GetGame().GetCallqueue().Remove(StockCrates);
			GetGame().GetCallqueue().Remove(CheckWorldSetup);
			GetGame().GetCallqueue().Remove(ExfilCheck);
			GetGame().GetCallqueue().Remove(RunWave);
			GetGame().GetCallqueue().Remove(RestoreDefaultSpawnHome);
			GetGame().GetCallqueue().Remove(BroadcastMessage);
			GetGame().GetCallqueue().Remove(SendToPrison);
			GetGame().GetCallqueue().Remove(CheckPrisonerSpawned);
		}

		if (m_TunnelMap)
		{
			m_TunnelMap.Stop();
			m_TunnelMap = null;
		}

		super.OnDelete(owner);
	}

	protected void OnTravelGamemodeStateChanged()
	{
		if (m_TravelGamemode.m_GamemodeState != COA_EGamemodeState.GAME)
			StopTravelService();
		else if (!m_TravelService)
			m_TravelService = new UTR_TravelService();
	}

	protected void StopTravelService()
	{
		if (!m_TravelService)
			return;

		m_TravelService.Stop();
		m_TravelService = null;
	}

	static UTR_TravelService GetTravelService()
	{
		CRF_UpTheRiverGamemodeManager manager = CRF_UpTheRiverGamemodeManager.Cast(CRF_CacheHuntGamemodeManager.GetInstance());
		if (Replication.IsServer() && manager)
			return manager.m_TravelService;

		return null;
	}

	//------------------------------------------------------------------------------------------------
	//! Per-frame redraw of the tunnel map overlay (the COA_BorderBase pattern); on only while it is shown
	override protected void EOnPostFrame(IEntity owner, float timeSlice)
	{
		if (m_TunnelMap)
			m_TunnelMap.Update();
	}

	//------------------------------------------------------------------------------------------------
	//! Called by CRF_UpTheRiverTunnelMap when its overlay is added to or removed from the map
	void SetTunnelMapFrameUpdates(bool enable)
	{
		IEntity owner = GetOwner();
		if (!owner)
			return;

		if (enable)
			SetEventMask(owner, EntityEvent.POSTFRAME);
		else
			ClearEventMask(owner, EntityEvent.POSTFRAME);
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
	//! Wave plan per number of caches down. Both sides get a wave after cache A, B and C: VC at the
	//! main spawn after A and B and at the prison camp after C; BLUFOR at the tents after A, B and C.
	//! Once every cache that really spawned is down, a side gets a wave only when its switch is on
	//! (BLUFOR: the after-last point is named; VC: the defender attribute), so a missing cache name
	//! never brings a tent wave after the last cache and the shipped setup has no wave after it.
	//! \param[in] cachesDown 1 after cache A, 2 after B, 3 after C, 4 after D
	//! \param[in] cacheTotal Caches that spawned (4 when every name resolves)
	//! \param[in] bluforWaveAfterLast The after-last BLUFOR wave point attribute is not empty
	//! \param[in] defenderWaveAfterLast The VC wave after the last cache is switched on
	static void GetWaveSchedule(int cachesDown, int cacheTotal, bool bluforWaveAfterLast, bool defenderWaveAfterLast, out CRF_UpTheRiverWavePoint attackerPoint, out CRF_UpTheRiverWavePoint defenderPoint)
	{
		attackerPoint = CRF_UpTheRiverWavePoint.NONE;
		defenderPoint = CRF_UpTheRiverWavePoint.NONE;

		if (cachesDown <= 0 || cacheTotal <= 0)
			return;

		if (cachesDown >= cacheTotal)
		{
			if (defenderWaveAfterLast)
				defenderPoint = CRF_UpTheRiverWavePoint.DEFENDER_MAIN;

			if (bluforWaveAfterLast)
				attackerPoint = CRF_UpTheRiverWavePoint.ATTACKER_AFTER_LAST;

			return;
		}

		attackerPoint = CRF_UpTheRiverWavePoint.ATTACKER_TENTS;
		defenderPoint = CRF_UpTheRiverWavePoint.DEFENDER_MAIN;

		if (cachesDown == PRISON_OPENS_AFTER_CACHES)
			defenderPoint = CRF_UpTheRiverWavePoint.DEFENDER_PRISON;
	}

	//------------------------------------------------------------------------------------------------
	//! \return Empty when the cache total is right, else the setup problem to log
	static string GetCacheTotalProblem(int cacheTotal)
	{
		if (cacheTotal == EXPECTED_CACHE_TOTAL)
			return "";

		return string.Format("SETUP PROBLEM: %1 cache(s) spawned, Up The River needs %2 (check the Cache Spawn Point Names and the utr_cache_ entities). Waves follow the caches that exist; the prison window opens with the BLUFOR tent wave after cache %3, so with fewer than %2 caches it never starts.", cacheTotal, EXPECTED_CACHE_TOTAL, PRISON_OPENS_AFTER_CACHES);
	}

	//------------------------------------------------------------------------------------------------
	//! The refusal on a locked cache names the current cache the way players see it ("Cache A")
	static string FormatLockedReason(string format, int currentIndex)
	{
		return string.Format(format, GetCacheDisplayName(currentIndex));
	}

	//------------------------------------------------------------------------------------------------
	//! A side's default spawn is away from its stored home (the safety move-back is needed)
	static bool NeedsMoveBack(vector current, vector home)
	{
		return vector.DistanceSq(current, home) > HOME_TOLERANCE_SQ;
	}

	//------------------------------------------------------------------------------------------------
	//! The prison window opens with the BLUFOR tent wave after cache C (the third)
	static bool StartsPrisonPhase(int cachesDown, CRF_UpTheRiverWavePoint attackerPoint)
	{
		return cachesDown == PRISON_OPENS_AFTER_CACHES && attackerPoint == CRF_UpTheRiverWavePoint.ATTACKER_TENTS;
	}

	//------------------------------------------------------------------------------------------------
	//! Runs from the BLUFOR tent wave after cache C until the last cache (D) is down
	static bool IsPrisonPhaseRunning(bool phaseStarted, bool allCachesDown)
	{
		return phaseStarted && !allCachesDown;
	}

	//------------------------------------------------------------------------------------------------
	//! Checked at the death and again at the respawn 30 s later
	//! \param[in] slotIsAttacker The dead player's slot is still on the attacking side (BLUFOR); a prisoner's slot is not
	//! \param[in] alreadyUsed The player already had the one prison respawn
	static bool IsPrisonRespawnAllowed(bool phaseRunning, bool slotIsAttacker, bool alreadyUsed)
	{
		return phaseRunning && slotIsAttacker && !alreadyUsed;
	}

	//------------------------------------------------------------------------------------------------
	//! Round-robin over all cell points, skipping any that can't be used
	//! \param[in] nextIndex The cell after the one used last
	//! \return The cell to use, or -1 when none can be used
	static int PickCellIndex(int nextIndex, notnull array<bool> usable)
	{
		int count = usable.Count();
		if (count == 0)
			return -1;

		if (nextIndex < 0)
			nextIndex = 0;

		for (int step = 0; step < count; step++)
		{
			int index = (nextIndex + step) % count;
			if (usable[index])
				return index;
		}

		return -1;
	}

	//------------------------------------------------------------------------------------------------
	//! In the BLUFOR wave after the last cache, a prisoner slot goes back to BLUFOR when it is dead
	//! and still on the prison faction (a freed prisoner who is alive stays as he is).
	static bool ShouldReturnPrisoner(bool returnEnabled, CRF_UpTheRiverWavePoint attackerPoint, bool slotIsDead, bool slotOnPrisonFaction, bool hasRecord)
	{
		return returnEnabled && attackerPoint == CRF_UpTheRiverWavePoint.ATTACKER_AFTER_LAST && slotIsDead && slotOnPrisonFaction && hasRecord;
	}

	//------------------------------------------------------------------------------------------------
	//! Living BLUFOR players plus living prisoners in the exfil area
	static int GetExfilCount(int attackersNear, int prisonersNear)
	{
		return attackersNear + prisonersNear;
	}

	//------------------------------------------------------------------------------------------------
	//! A position is in the exfil area when it is inside the ship circle or, when the firebase centre
	//! exists, inside the firebase circle. Both are measured flat, height ignored.
	static bool IsInExfilZones(vector position, vector shipCentre, float shipRadius, bool hasFirebase, vector firebaseCentre, float firebaseRadius)
	{
		if (shipRadius >= 0 && UTR_FallRules.WithinFlatRadius(position, shipCentre, shipRadius))
			return true;

		return hasFirebase && firebaseRadius >= 0 && UTR_FallRules.WithinFlatRadius(position, firebaseCentre, firebaseRadius);
	}

	//------------------------------------------------------------------------------------------------
	//! The exfil areas as the server log names them: the ship, then the firebase or "firebase off"
	//! when its name is empty or no entity with that name was found. Radii print in whole metres.
	static string DescribeExfilZones(string shipName, float shipRadius, string firebaseName, float firebaseRadius, bool firebaseFound)
	{
		string ship = string.Format("ship '%1' %2 m", shipName, (int)shipRadius);
		if (firebaseName.IsEmpty() || !firebaseFound)
			return ship + ", firebase off";

		return ship + string.Format(", firebase '%1' %2 m", firebaseName, (int)firebaseRadius);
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
		m_Storm.Tick(IsRoundLive());
		if (IsRoundLive())
			RecordStartingAttackers();

		UpdateCurrentCache();

		// Re-applied every poll so it also covers anything that turned damage back on
		ApplyCacheDamage();

		CheckTimeLimit();
	}

	//------------------------------------------------------------------------------------------------
	//! Tops up the tanks of any boat the spawners put out since the last pass (first spawn and respawns)
	protected void BoatFuelPoll()
	{
		if (m_BoatFuel)
			m_BoatFuel.Poll();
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
		CRF_CacheHuntCacheData data;
		bool wasReady;
		if (Replication.IsServer() && cache)
		{
			data = GetCacheDataForEntity(cache);
			if (data && !CanDestroyCache(data.m_iIndex, m_iCurrentCacheIndex))
			{
				Print(string.Format("%1 Rejected a Destroy Cache request from player %2 for %3: %4 is current.", LOG, playerId, GetCacheDisplayName(data.m_iIndex), GetCacheDisplayName(m_iCurrentCacheIndex)), LogLevel.NORMAL);
				return;
			}
			wasReady = data && !data.m_bDestroyed && !data.m_bDetonating;
		}

		super.RequestDestroyCache(cache, playerId);

		if (!wasReady || !data || data.m_bDestroyed || !data.m_bDetonating)
			return;

		int durationMs = UTR_CacheFuseWarning.FuseMilliseconds(m_fDestroyFuseSeconds);
		if (durationMs > 0)
			UTR_CacheFuseWarning.WarnRecipients(playerId, cache.GetOrigin(), GetCacheDisplayName(data.m_iIndex), durationMs);
	}

	//------------------------------------------------------------------------------------------------
	//! Any machine, replicated state only. Used by the Destroy Cache action refusal.
	//! \param[in] cacheId RplId of the cache entity
	//! \param[out] currentIndex 0-based index of the current cache
	//! \return True when this cache is standing and is not the current one
	bool IsCacheLocked(RplId cacheId, out int currentIndex)
	{
		currentIndex = m_iCurrentCacheIndex;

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
			Print(string.Format("%1 %2 went down out of order (current was %3).", LOG, GetCacheDisplayName(index), GetCacheDisplayName(m_iCurrentCacheIndex)), LogLevel.WARNING);

		// The base shows "All caches destroyed! ... wins the cache hunt" only while this is false
		if (m_iCachesDestroyed + 1 >= m_iCacheTotal)
			m_bAllCachesDestroyed = true;

		super.OnCacheDestroyed(index);

		UpdateCurrentCache();
		ApplyCacheDamage();

		TopUpThunderAmmo(string.Format("%1 destroyed", GetCacheDisplayName(index)));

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
			bool firebaseFound = false;
			if (!m_sExfilFirebaseName.IsEmpty())
				firebaseFound = FindNamedEntity(m_sExfilFirebaseName, "firebase exfil centre") != null;

			Print(string.Format("%1 All %2 caches down. Exfil check every %3 s, %4 of %5 starting BLUFOR needed in the exfil area (%6).",
				LOG, m_iCacheTotal, EXFIL_CHECK_INTERVAL_MS / 1000, GetExfilThreshold(m_iStartingAttackers), m_iStartingAttackers,
				DescribeExfilZones(m_sExfilCentreName, m_fExfilRadius, m_sExfilFirebaseName, m_fExfilFirebaseRadius, firebaseFound)), LogLevel.NORMAL);

			if (m_bPrisonPhaseStarted)
				Print(string.Format("%1 Prison phase over: a %2 death now goes to spectator (%3 prison respawns used, %4 still pending are dropped).", LOG, m_AttackingSide, m_aPrisonUsedSlotIds.Count(), m_aPrisonPendingSlotIds.Count()), LogLevel.NORMAL);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected bool AreAllCachesDown()
	{
		return m_iCacheTotal > 0 && m_iCachesDestroyed >= m_iCacheTotal;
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
			case 3: return m_sCache3Message;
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
		GetWaveSchedule(cachesDown, m_iCacheTotal, !m_sWavePointBluforAfterD.IsEmpty(), m_bDefenderWaveAfterLast, attackerPoint, defenderPoint);

		if (attackerPoint != CRF_UpTheRiverWavePoint.NONE)
		{
			// Set before the wave call, so a script error inside the Lobby's spawn chain can't
			// leave the prison phase off. Players still dead at this point are in this wave
			// (back at the medical tents as BLUFOR); only deaths after it go to the prison.
			if (StartsPrisonPhase(cachesDown, attackerPoint) && !m_bPrisonPhaseStarted && !AreAllCachesDown())
				StartPrisonPhase();

			// Dead prisoners come back as BLUFOR before the wave, so RespawnSide picks them up
			if (attackerPoint == CRF_UpTheRiverWavePoint.ATTACKER_AFTER_LAST)
				ReturnDeadPrisonersToAttackers(attackerPoint);

			RespawnSideAt(m_AttackingSide, SIDE_ATTACKER, m_sAttackerDefaultSpawnName, GetWavePointName(attackerPoint));
		}
		else
		{
			Print(string.Format("%1 No %2 wave after %3 of %4 caches.", LOG, m_AttackingSide, cachesDown, m_iCacheTotal), LogLevel.NORMAL);
		}

		if (defenderPoint != CRF_UpTheRiverWavePoint.NONE)
			RespawnSideAt(m_DefendingSide, SIDE_DEFENDER, m_sDefenderDefaultSpawnName, GetWavePointName(defenderPoint));
		else
			Print(string.Format("%1 No %2 wave after %3 of %4 caches.", LOG, m_DefendingSide, cachesDown, m_iCacheTotal), LogLevel.NORMAL);
	}

	//------------------------------------------------------------------------------------------------
	protected string GetWavePointName(CRF_UpTheRiverWavePoint point)
	{
		switch (point)
		{
			case CRF_UpTheRiverWavePoint.ATTACKER_TENTS: return m_sWaveAttackerTentsName;
			case CRF_UpTheRiverWavePoint.ATTACKER_AFTER_LAST: return m_sWavePointBluforAfterD;
			case CRF_UpTheRiverWavePoint.DEFENDER_MAIN: return m_sWaveDefenderMainName;
			case CRF_UpTheRiverWavePoint.DEFENDER_PRISON: return m_sWaveDefenderPrisonName;
		}

		return "";
	}

	//------------------------------------------------------------------------------------------------
	//! RespawnSide sends every dead slotted player of the side to the side's default static
	//! spawn. So the default spawn is moved onto the wave point with MoveTo_S, the
	//! side is respawned, and the spawn is moved straight back, all in the same call: the
	//! Lobby spawns the characters synchronously and reads the spawn's position as it does.
	//! The spawn is never switched off, so the side always keeps its active default spawn,
	//! and late joiners land on it where it normally stands.
	//! The move back always goes to the home transform recorded once at setup (never the spawn's
	//! position at wave time), and a safety move-back queued before the move runs on the next
	//! frame, so a script error inside the Lobby's spawn chain can't leave the spawn at the wave point.
	//! \param[in] sideCode SIDE_ATTACKER or SIDE_DEFENDER (an int: CallLater can't carry entity ids)
	protected void RespawnSideAt(FactionKey side, int sideCode, string defaultSpawnName, string wavePointName)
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

		if (defaultSpawn && wavePoint && wavePoint != defaultSpawn)
		{
			CRF_UpTheRiverSpawnHome home = GetSpawnHome(sideCode);
			if (!home.m_bRecorded)
			{
				// Setup never saw this spawn; it has not been moved by a wave yet, so where it stands is home
				RecordSpawnHome(sideCode, defaultSpawn);
				Print(string.Format("%1 %2 default spawn home recorded at wave time, not at setup.", LOG, side), LogLevel.WARNING);
			}

			GetGame().GetCallqueue().CallLater(RestoreDefaultSpawnHome, 0, false, sideCode);

			vector waveTransform[4];
			wavePoint.GetWorldTransform(waveTransform);
			defaultSpawn.MoveTo_S(waveTransform);
			moved = true;
		}

		Print(string.Format("%1 %2 wave at '%3' (default spawn moved: %4).", LOG, side, wavePointName, moved), LogLevel.NORMAL);
		respawnManager.RespawnSide(side);
		UTR_RespawnCrates.TopUpWave(m_aRespawnCrates, wavePointName);

		if (moved)
			defaultSpawn.MoveTo_S(GetSpawnHome(sideCode).m_mTransform);
	}

	//------------------------------------------------------------------------------------------------
	protected CRF_UpTheRiverSpawnHome GetSpawnHome(int sideCode)
	{
		if (sideCode == SIDE_ATTACKER)
			return m_AttackerHome;

		return m_DefenderHome;
	}

	//------------------------------------------------------------------------------------------------
	protected string GetDefaultSpawnName(int sideCode)
	{
		if (sideCode == SIDE_ATTACKER)
			return m_sAttackerDefaultSpawnName;

		return m_sDefenderDefaultSpawnName;
	}

	//------------------------------------------------------------------------------------------------
	protected void RecordSpawnHome(int sideCode, notnull IEntity defaultSpawn)
	{
		CRF_UpTheRiverSpawnHome home = GetSpawnHome(sideCode);
		defaultSpawn.GetWorldTransform(home.m_mTransform);
		home.m_bRecorded = true;
	}

	//------------------------------------------------------------------------------------------------
	//! Setup: the default spawn's home, recorded once before any wave can move it
	protected void RecordDefaultSpawnHome(int sideCode)
	{
		if (GetSpawnHome(sideCode).m_bRecorded)
			return;

		IEntity defaultSpawn = GetGame().GetWorld().FindEntityByName(GetDefaultSpawnName(sideCode));
		if (!defaultSpawn)
			return;

		RecordSpawnHome(sideCode, defaultSpawn);
		Print(string.Format("%1 Default spawn '%2' home recorded at %3.", LOG, GetDefaultSpawnName(sideCode), GetSpawnHome(sideCode).m_mTransform[3]), LogLevel.NORMAL);
	}

	//------------------------------------------------------------------------------------------------
	//! Safety move-back, one frame after a wave: does nothing when the wave already moved the spawn home
	protected void RestoreDefaultSpawnHome(int sideCode)
	{
		CRF_UpTheRiverSpawnHome home = GetSpawnHome(sideCode);
		if (!home.m_bRecorded)
			return;

		COA_StaticSpawnPoint defaultSpawn = COA_StaticSpawnPoint.Cast(GetGame().GetWorld().FindEntityByName(GetDefaultSpawnName(sideCode)));
		if (!defaultSpawn || !NeedsMoveBack(defaultSpawn.GetOrigin(), home.m_mTransform[3]))
			return;

		Print(string.Format("%1 Safety move-back: default spawn '%2' was still away from home after the wave (the wave call was cut short).", LOG, GetDefaultSpawnName(sideCode)), LogLevel.WARNING);
		defaultSpawn.MoveTo_S(home.m_mTransform);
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
	protected int CountLivingAttackers(vector centre, float radius, bool hasFirebase = false, vector firebaseCentre = vector.Zero, float firebaseRadius = 0)
	{
		return CountLivingSlotPlayers(m_AttackingSide, centre, radius, false, hasFirebase, firebaseCentre, firebaseRadius);
	}

	//------------------------------------------------------------------------------------------------
	//! Living prisoners (slots this script sent to a cell, still alive in a prison faction slot)
	//! within the exfil area. A freed prisoner who dies is dead in the slot and no longer counts.
	protected int CountLivingPrisonersAtExfil(vector centre, float radius, bool hasFirebase = false, vector firebaseCentre = vector.Zero, float firebaseRadius = 0)
	{
		if (m_aPrisonUsedSlotIds.IsEmpty())
			return 0;

		return CountLivingSlotPlayers(m_sPrisonFactionKey, centre, radius, true, hasFirebase, firebaseCentre, firebaseRadius);
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] side Slot faction to count
	//! \param[in] radius Flat radius around centre in metres; below 0 counts everywhere
	//! \param[in] prisonersOnly Only slots that had the prison respawn (by slot id)
	//! \param[in] hasFirebase True when the firebase circle counts as well
	protected int CountLivingSlotPlayers(FactionKey side, vector centre, float radius, bool prisonersOnly, bool hasFirebase = false, vector firebaseCentre = vector.Zero, float firebaseRadius = 0)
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

			if (prisonersOnly && !m_aPrisonUsedSlotIds.Contains(slottingManager.GetPlayerSlotID(playerId)))
				continue;

			Faction faction = slottingManager.GetPlayerSlotFaction(playerId, true);
			if (!faction || faction.GetFactionKey() != side)
				continue;

			IEntity character = playerManager.GetPlayerControlledEntity(playerId);
			if (!character)
				continue;

			SCR_DamageManagerComponent damageManager = SCR_DamageManagerComponent.Cast(character.FindComponent(SCR_DamageManagerComponent));
			if (damageManager && damageManager.GetState() == EDamageState.DESTROYED)
				continue;

			if (radius >= 0 && !IsInExfilZones(character.GetOrigin(), centre, radius, hasFirebase, firebaseCentre, firebaseRadius))
				continue;

			count++;
		}

		return count;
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

		// The firebase circle is optional: a missing centre logs one warning and only the ship counts
		IEntity firebase;
		if (!m_sExfilFirebaseName.IsEmpty())
			firebase = FindNamedEntity(m_sExfilFirebaseName, "firebase exfil centre");

		bool hasFirebase = firebase != null;
		vector firebaseOrigin = vector.Zero;
		if (hasFirebase)
			firebaseOrigin = firebase.GetOrigin();

		int attackersNear = CountLivingAttackers(origin, m_fExfilRadius, hasFirebase, firebaseOrigin, m_fExfilFirebaseRadius);
		int prisonersNear = CountLivingPrisonersAtExfil(origin, m_fExfilRadius, hasFirebase, firebaseOrigin, m_fExfilFirebaseRadius);
		int atExfil = GetExfilCount(attackersNear, prisonersNear);
		int threshold = GetExfilThreshold(m_iStartingAttackers);

		if (!ShouldSendExfilMessage(m_iCachesDestroyed >= m_iCacheTotal, atExfil, threshold, m_bExfilMessageSent, m_bTimeLimitMessageSent))
			return;

		m_bExfilMessageSent = true;
		GetGame().GetCallqueue().Remove(ExfilCheck);
		Print(string.Format("%1 Exfil reached: %2 at the ship or firebase (%3 %4, %5 prisoners), %6 needed (N = %7).", LOG, atExfil, attackersNear, m_AttackingSide, prisonersNear, threshold, m_iStartingAttackers), LogLevel.NORMAL);
		SendServerMessage(m_sExfilWinMessage);
	}

	//------------------------------------------------------------------------------------------------
	//! The Lobby never ends the mission at the limit, so the limit is read here on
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
	// PRISON (SERVER)
	//
	// When it runs: from the BLUFOR tent wave after cache C (RunWave) until the last cache (D) is down.
	// A BLUFOR player still dead when that wave fires is in the wave (medical tents, as BLUFOR);
	// only deaths after it lead to the cell. Each slot gets it once (the lists are keyed by slot id,
	// so a player who reconnects with a new player id keeps his place).
	//
	// The prisoner slot is found Boat Patrol's way: the dead player's own slot
	// (COA_SlottingManager.GetPlayerSlotID) moves to the prison faction (CIV) with role RIFLEMAN,
	// into a CIV playable group this script makes. The Lobby then gives the CIV gearscript.
	// The slot's role and group before the move are stored (the move overwrites them), and the
	// BLUFOR wave after the last cache (only when its point is named) puts dead prisoner slots back with them (ReturnDeadPrisonersToAttackers).
	//
	// CIV spawns and the Lobby's null spawn loop: the cell points are active CIV static
	// spawns for the whole round, never flagged Is Default Spawn and never switched off by this
	// script. Only this script spawns CIV: there are no CIV slots, respawn is off (no respawn screen,
	// no CIV wave), so before the prison phase nothing can spawn as CIV, and during and after it
	// a CIV slot (a prisoner reconnecting, an admin respawn) always finds an active CIV spawn: the
	// Lobby falls back to the first active one (a cell) when none is a default spawn.
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	protected bool IsPrisonPhaseOn()
	{
		return IsPrisonPhaseRunning(m_bPrisonPhaseStarted, AreAllCachesDown());
	}

	//------------------------------------------------------------------------------------------------
	protected void StartPrisonPhase()
	{
		m_bPrisonPhaseStarted = true;
		int active = EnsurePrisonCellsActive();
		Print(string.Format("%1 Prison phase on: a %2 player who dies now comes back once as a prisoner ('%3') in a cell after %4 s. %5 cell spawn(s) usable.", LOG, m_AttackingSide, m_sPrisonFactionKey, m_iPrisonRespawnDelaySeconds, active), LogLevel.NORMAL);

		if (active == 0)
			Print(string.Format("%1 SETUP PROBLEM: no usable prison cell spawn; a %2 death in the prison phase stays in spectator.", LOG, m_AttackingSide), LogLevel.WARNING);

		if (!Replication.IsServer() || !m_aCrateStocks)
			return;

		foreach (CRF_UpTheRiverCrateStock stock : m_aCrateStocks)
		{
			if (UTR_RespawnCrates.TopsUpWhenPrisonOpens(stock))
				UTR_RespawnCrates.TopUpCrate(stock, "prison opening", true);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Runs before the Lobby's own death handling (which marks the slot dead), so the move to the
	//! prison waits (Boat Patrol and CRF The Turn do the same)
	override void OnPlayerKilled(notnull SCR_InstigatorContextData instigatorContextData)
	{
		super.OnPlayerKilled(instigatorContextData);

		if (!Replication.IsServer())
			return;

		int playerId = instigatorContextData.GetVictimPlayerID();
		if (playerId <= 0)
			return;

		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager || !slottingManager.IsPlayerInASlot(playerId))
			return;

		int slotId = slottingManager.GetPlayerSlotID(playerId);
		Faction faction = slottingManager.GetPlayerSlotFaction(playerId, true);
		bool slotIsAttacker = faction && faction.GetFactionKey() == m_AttackingSide;
		bool alreadyUsed = m_aPrisonUsedSlotIds.Contains(slotId);
		string playerName = GetGame().GetPlayerManager().GetPlayerName(playerId);

		if (!slotIsAttacker)
		{
			if (alreadyUsed)
				Print(string.Format("%1 Prisoner %2 died again: stays in spectator.", LOG, playerName), LogLevel.NORMAL);

			return;
		}

		if (!IsPrisonRespawnAllowed(IsPrisonPhaseOn(), slotIsAttacker, alreadyUsed))
		{
			if (alreadyUsed)
				Print(string.Format("%1 %2 died and already had the prison respawn: stays in spectator.", LOG, playerName), LogLevel.NORMAL);
			else if (m_bPrisonPhaseStarted)
				Print(string.Format("%1 %2 died after the last cache: stays in spectator.", LOG, playerName), LogLevel.NORMAL);

			return;
		}

		if (m_aPrisonPendingSlotIds.Contains(slotId))
			return;

		m_aPrisonPendingSlotIds.Insert(slotId);
		Print(string.Format("%1 %2 died in the prison phase: prison cell in %3 s.", LOG, playerName, m_iPrisonRespawnDelaySeconds), LogLevel.NORMAL);
		int delayMs = 1000;
		if (m_iPrisonRespawnDelaySeconds > 1)
			delayMs = m_iPrisonRespawnDelaySeconds * 1000;

		GetGame().GetCallqueue().CallLater(SendToPrison, delayMs, false, slotId);
	}

	//------------------------------------------------------------------------------------------------
	//! Moves the dead slot to the prison faction and spawns its player in the next cell,
	//! with a direct RespawnPlayer: no CanPlayerRespawn gate, no ticket, no respawn screen.
	//! \param[in] slotId An int: CallLater can't carry entity ids. The player is whoever holds the slot now.
	protected void SendToPrison(int slotId)
	{
		m_aPrisonPendingSlotIds.RemoveItem(slotId);

		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		COA_RespawnManager respawnManager = GetRespawnManager();
		COA_RplBroadcastManager broadcastManager = GetBroadcastManager();
		if (!slottingManager || !respawnManager || !broadcastManager)
		{
			Print(string.Format("%1 Slot %2 can't go to the prison: Lobby managers missing.", LOG, slotId), LogLevel.WARNING);
			return;
		}

		COA_SlotData slotData = slottingManager.GetSlotData(slotId);

		// Still a dead BLUFOR slot (not revived or moved by an admin meanwhile)
		if (!slotData || !slotData.GetIsDeadSlot())
		{
			Print(string.Format("%1 Slot %2 isn't going to the prison: it is no longer dead.", LOG, slotId), LogLevel.NORMAL);
			return;
		}

		PlayerManager playerManager = GetGame().GetPlayerManager();
		int playerId = slotData.GetSlotCurrentPlayerId();
		string playerName = playerManager.GetPlayerName(playerId);
		if (playerId <= 0 || !playerManager.IsPlayerConnected(playerId))
		{
			Print(string.Format("%1 Slot %2 (player %3) has nobody connected for the prison respawn.", LOG, slotId, playerId), LogLevel.NORMAL);
			return;
		}

		bool slotIsAttacker = slotData.GetSlotFactionKey() == m_AttackingSide;
		bool alreadyUsed = m_aPrisonUsedSlotIds.Contains(slotId);
		if (!IsPrisonRespawnAllowed(IsPrisonPhaseOn(), slotIsAttacker, alreadyUsed))
		{
			Print(string.Format("%1 %2 isn't going to the prison (phase on %3, slot on '%4', already used %5): stays in spectator.", LOG, playerName, IsPrisonPhaseOn(), slotData.GetSlotFactionKey(), alreadyUsed), LogLevel.NORMAL);
			return;
		}

		int cellSpawnId = PickPrisonCell(respawnManager);
		if (cellSpawnId <= 0)
		{
			Print(string.Format("%1 %2 can't go to the prison: no usable cell spawn point. Stays in spectator.", LOG, playerName), LogLevel.WARNING);
			return;
		}

		SCR_AIGroup group = GetPrisonGroup();
		RplComponent groupRpl;
		if (group)
			groupRpl = RplComponent.Cast(group.FindComponent(RplComponent));

		if (!groupRpl)
		{
			Print(string.Format("%1 %2 can't go to the prison: no '%3' group with an RplComponent.", LOG, playerName, m_sPrisonFactionKey), LogLevel.WARNING);
			return;
		}

		m_aPrisonUsedSlotIds.Insert(slotId);

		// The move overwrites role and group; keep them for the wave after the last cache
		CRF_UpTheRiverPrisonerRecord.Store(m_aPrisonerRecords, slotId, slotData.GetSlotRole(), slotData.GetSlotCurrentGroup());

		slotData.SetSlotFactionKey(m_sPrisonFactionKey);
		slotData.SetSlotCurrentGroup(groupRpl.Id());
		broadcastManager.UpdateSlotData(slotData);

		// Role isn't part of the full slot update; every prisoner gets the prisoner gearscript's one role
		slottingManager.UpdateSlotRole(slotId, PRISONER_ROLE);

		// Marks the slot alive and spawns the prison faction's gear at the chosen cell
		respawnManager.RespawnPlayer(playerId, cellSpawnId);

		if (!m_sPrisonerText.IsEmpty())
			CRF_RadioTransmissionEvents.PopupToPlayer(playerId, "Captured", m_sPrisonerText, 12);

		Print(string.Format("%1 %2 sent to the prison (slot %3, group %4, cell spawn id %5).", LOG, playerName, slotId, group.GetGroupID(), cellSpawnId), LogLevel.NORMAL);

		// RespawnPlayer gives up silently when a spawn fails, so check they really got a body
		GetGame().GetCallqueue().CallLater(CheckPrisonerSpawned, PRISONER_CHECK_DELAY_MS, false, playerId);
	}

	//------------------------------------------------------------------------------------------------
	//! In the BLUFOR wave after the last cache: a prisoner slot that is dead and still on the prison
	//! faction goes back to BLUFOR with the role and group it had before, so the wave's RespawnSide
	//! spawns it in BLUFOR gear. Alive prisoners stay as they are. Off with m_bReturnPrisonersAfterLast.
	protected void ReturnDeadPrisonersToAttackers(CRF_UpTheRiverWavePoint attackerPoint)
	{
		if (!m_bReturnPrisonersAfterLast || m_aPrisonerRecords.IsEmpty())
			return;

		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		COA_RplBroadcastManager broadcastManager = GetBroadcastManager();
		if (!slottingManager || !broadcastManager)
		{
			Print(string.Format("%1 Dead prisoners can't go back to %2: Lobby managers missing.", LOG, m_AttackingSide), LogLevel.WARNING);
			return;
		}

		int returned;
		foreach (CRF_UpTheRiverPrisonerRecord record : m_aPrisonerRecords)
		{
			COA_SlotData slotData = slottingManager.GetSlotData(record.m_iSlotId);
			if (!slotData)
				continue;

			bool onPrisonFaction = slotData.GetSlotFactionKey() == m_sPrisonFactionKey;
			if (!ShouldReturnPrisoner(m_bReturnPrisonersAfterLast, attackerPoint, slotData.GetIsDeadSlot(), onPrisonFaction, true))
				continue;

			slotData.SetSlotFactionKey(m_AttackingSide);
			slotData.SetSlotCurrentGroup(record.m_GroupRplId);
			broadcastManager.UpdateSlotData(slotData);
			slottingManager.UpdateSlotRole(record.m_iSlotId, record.m_eRole);
			returned++;
		}

		Print(string.Format("%1 %2 dead prisoner slot(s) of %3 went back to %4 for the wave after the last cache.", LOG, returned, m_aPrisonerRecords.Count(), m_AttackingSide), LogLevel.NORMAL);
	}

	//------------------------------------------------------------------------------------------------
	protected void CheckPrisonerSpawned(int playerId)
	{
		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (!playerManager.IsPlayerConnected(playerId))
			return;

		IEntity controlled = playerManager.GetPlayerControlledEntity(playerId);
		bool spectator = controlled != null && COA_EntityHelper.IsSpectator(controlled);

		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		bool dead = slottingManager && slottingManager.IsPlayerConsideredDead(playerId);

		if (controlled && !spectator && !dead)
			return;

		Print(string.Format("%1 %2 did NOT spawn in a cell: controls %3 (spectator %4), slot dead %5.", LOG, playerManager.GetPlayerName(playerId), controlled, spectator, dead), LogLevel.WARNING);
	}

	//------------------------------------------------------------------------------------------------
	//! \return The Lobby spawn point id of the next usable cell (round-robin), or -1
	protected int PickPrisonCell(notnull COA_RespawnManager respawnManager)
	{
		array<bool> usable = {};
		array<int> spawnIds = {};
		CollectPrisonCells(respawnManager, usable, spawnIds, false);

		int index = PickCellIndex(m_iNextCellIndex, usable);
		if (index < 0)
			return -1;

		m_iNextCellIndex = index + 1;
		return spawnIds[index];
	}

	//------------------------------------------------------------------------------------------------
	//! Fills one entry per cell name, in the attribute's order
	//! \param[in] activate Switch an inactive cell back on (the prison phase needs every cell active)
	protected void CollectPrisonCells(notnull COA_RespawnManager respawnManager, notnull array<bool> usable, notnull array<int> spawnIds, bool activate)
	{
		if (!m_aPrisonCellSpawnNames)
			return;

		COA_RplBroadcastManager broadcastManager = GetBroadcastManager();

		foreach (string cellName : m_aPrisonCellSpawnNames)
		{
			int spawnId = -1;
			bool ok = false;

			COA_StaticSpawnPoint cell = COA_StaticSpawnPoint.Cast(GetGame().GetWorld().FindEntityByName(cellName));
			if (cell)
				spawnId = cell.GetLocalSpawnPointId();

			COA_SpawnPointData data;
			if (spawnId > 0)
				data = respawnManager.GetSpawnPoint(spawnId);

			if (data && SCR_Enum.GetEnumName(COA_EFactions, data.GetSpawnPointFaction()) == m_sPrisonFactionKey)
			{
				if (!data.GetIsActiveSpawnPoint() && activate && broadcastManager)
				{
					data.SetSpawnPointActive(true);
					broadcastManager.UpdateSpawnPointData(data);
					Print(string.Format("%1 Prison cell spawn '%2' was inactive; switched on.", LOG, cellName), LogLevel.WARNING);
				}

				ok = data.GetIsActiveSpawnPoint();
			}

			usable.Insert(ok);
			spawnIds.Insert(spawnId);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! \return How many cells are usable
	protected int EnsurePrisonCellsActive()
	{
		COA_RespawnManager respawnManager = GetRespawnManager();
		if (!respawnManager)
			return 0;

		array<bool> usable = {};
		array<int> spawnIds = {};
		CollectPrisonCells(respawnManager, usable, spawnIds, true);

		int count;
		foreach (bool ok : usable)
		{
			if (ok)
				count++;
		}

		return count;
	}

	//------------------------------------------------------------------------------------------------
	//! A prison faction playable group with room, made when they're all full (CRF The Turn's way)
	protected SCR_AIGroup GetPrisonGroup()
	{
		foreach (SCR_AIGroup group : m_aPrisonGroups)
		{
			if (group && group.GetPlayerCount() < PRISONERS_PER_GROUP)
				return group;
		}

		SCR_Faction faction = SCR_Faction.Cast(GetGame().GetFactionManager().GetFactionByKey(m_sPrisonFactionKey));
		SCR_GroupsManagerComponent groupsManager = SCR_GroupsManagerComponent.GetInstance();
		if (!faction || !groupsManager)
		{
			Print(string.Format("%1 No faction '%2' or groups manager: prisoners can't be made.", LOG, m_sPrisonFactionKey), LogLevel.WARNING);
			return null;
		}

		SCR_AIGroup group = groupsManager.CreateNewPlayableGroup(faction);
		if (!group)
			return null;

		group.SetCanDeleteIfNoPlayer(false);
		group.SetDeleteWhenEmpty(false);
		group.SetMaxMembers(PRISONERS_PER_GROUP);
		group.SetCustomName("Prisoners", 0);
		m_aPrisonGroups.Insert(group);
		return group;
	}

	//------------------------------------------------------------------------------------------------
	//! Setup check: every cell named, a CIV static spawn, active, not a default spawn
	protected void CheckPrisonCells()
	{
		if (!m_aPrisonCellSpawnNames || m_aPrisonCellSpawnNames.IsEmpty())
		{
			Print(string.Format("%1 SETUP PROBLEM: no prison cell spawn names; a %2 death in the prison phase stays in spectator.", LOG, m_AttackingSide), LogLevel.WARNING);
			return;
		}

		COA_RespawnManager respawnManager = GetRespawnManager();

		foreach (string cellName : m_aPrisonCellSpawnNames)
		{
			IEntity entity = FindNamedEntity(cellName, "prison cell spawn");
			if (!entity)
				continue;

			COA_StaticSpawnPoint cell = COA_StaticSpawnPoint.Cast(entity);
			if (!cell || !cell.m_SpawnPointSettings)
			{
				Print(string.Format("%1 Prison cell '%2' is not a COA_StaticSpawnPoint.", LOG, cellName), LogLevel.WARNING);
				continue;
			}

			if (cell.m_bIsDefaultSpawn)
				Print(string.Format("%1 Prison cell '%2' is flagged Is Default Spawn; it should not be.", LOG, cellName), LogLevel.WARNING);

			if (SCR_Enum.GetEnumName(COA_EFactions, cell.m_SpawnPointSettings.GetSpawnPointFaction()) != m_sPrisonFactionKey || !cell.m_SpawnPointSettings.GetIsActiveSpawnPoint())
				Print(string.Format("%1 Prison cell '%2' must be an active '%3' spawn.", LOG, cellName, m_sPrisonFactionKey), LogLevel.WARNING);
		}

		if (respawnManager && respawnManager.GetFactionSpawnpoints(m_sPrisonFactionKey).IsEmpty())
			Print(string.Format("%1 SETUP PROBLEM: '%2' has no active spawn; a '%2' slot would hit the Lobby's null spawn loop.", LOG, m_sPrisonFactionKey), LogLevel.WARNING);
	}

	//===================================================================================
	// SERVER MESSAGES
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! A new hint replaces the one on screen, so messages are spaced out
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
	//! Fills the THUNDER ammo crate to its caps (round start) or tops it back up (a cache fell).
	//! A missing crate name logs one warning and nothing else happens.
	protected void TopUpThunderAmmo(string reason)
	{
		IEntity crate = FindNamedEntity(m_sThunderAmmoCrateName, "THUNDER ammo crate");
		if (!crate)
			return;

		if (!m_aThunderAmmoPrefabs || m_aThunderAmmoPrefabs.IsEmpty() || !m_aThunderAmmoCaps)
		{
			if (!m_aWarnedNames.Contains("THUNDER ammo list"))
			{
				m_aWarnedNames.Insert("THUNDER ammo list");
				Print(string.Format("%1 The THUNDER ammo crate '%2' has no round prefabs or caps set; nothing to fill.", LOG, m_sThunderAmmoCrateName), LogLevel.WARNING);
			}

			return;
		}

		UTR_ThunderAmmo.TopUp(crate, m_sThunderAmmoCrateName, m_aThunderAmmoPrefabs, m_aThunderAmmoCaps, reason);
	}

	//------------------------------------------------------------------------------------------------
	protected void StockCrates()
	{
		TopUpThunderAmmo("round start");
		UTR_RespawnCrates.FillAll(m_aRespawnCrates);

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
			BaseInventoryStorageComponent storage = UTR_ThunderAmmo.FindMainStorage(crate);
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
		string cacheProblem = GetCacheTotalProblem(m_iCacheTotal);
		if (!cacheProblem.IsEmpty())
			Print(string.Format("%1 %2", LOG, cacheProblem), LogLevel.WARNING);

		CheckDefaultSpawn(m_AttackingSide, m_sAttackerDefaultSpawnName);
		CheckDefaultSpawn(m_DefendingSide, m_sDefenderDefaultSpawnName);

		// Before any wave can move them
		RecordDefaultSpawnHome(SIDE_ATTACKER);
		RecordDefaultSpawnHome(SIDE_DEFENDER);

		CheckPrisonCells();

		array<string> pointNames = {m_sWaveAttackerTentsName, m_sWavePointBluforAfterD, m_sWaveDefenderMainName, m_sWaveDefenderPrisonName};
		foreach (string pointName : pointNames)
		{
			if (!pointName.IsEmpty())
				FindNamedEntity(pointName, "wave point");
		}

		FindNamedEntity(m_sExfilCentreName, "exfil centre");
		if (!m_sExfilFirebaseName.IsEmpty())
			FindNamedEntity(m_sExfilFirebaseName, "firebase exfil centre");
		CRF_UpTheRiverTunnelMap.RunServerProbe(m_DefendingSide);
		CRF_UpTheRiverTunnelMap.RunRoleProbe(m_DefendingSide, m_DefenderHome);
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
	protected static const int BOAT_FUEL_POLL_MS			= 1000;
	protected static const int EXFIL_CHECK_INTERVAL_MS		= 5000;
	protected static const int CRATE_STOCK_EXTRA_DELAY_MS	= 3000;
	protected static const int SETUP_CHECK_EXTRA_DELAY_MS	= 4000;
	protected static const float MESSAGE_SPACING_MS			= 9000;
	protected static const int EXPECTED_CACHE_TOTAL			= 4;
	protected static const int PRISON_OPENS_AFTER_CACHES	= 3;
	protected static const float HOME_TOLERANCE_SQ			= 0.01;
	protected static const int SIDE_ATTACKER				= 0;
	protected static const int SIDE_DEFENDER				= 1;
	protected static const COA_EGearRole PRISONER_ROLE		= COA_EGearRole.RIFLEMAN;
	protected static const int PRISONERS_PER_GROUP			= 16;
	protected static const int PRISONER_CHECK_DELAY_MS		= 3000;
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
			int currentIndex;
			if (upTheRiver.IsCacheLocked(GetCacheRplId(), currentIndex))
			{
				SetCannotPerformReason(CRF_UpTheRiverGamemodeManager.FormatLockedReason(upTheRiver.m_sCacheLockedReason, currentIndex));
				return false;
			}
		}

		return super.CanBePerformedScript(user);
	}
}
