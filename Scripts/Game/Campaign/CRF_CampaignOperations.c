//------------------------------------------------------------------------------------------------
//! Server: what a campaign battle adds on top of the ground (CRF_CampaignFrontline), from the force
//! each side committed on the website (contract v2).
//!  - Briefing: every player is sent their own side's force, element assignments and secondary
//!    objectives. It shows in the pause menu's mission info. The other side's never leaves the server.
//!  - Secondary objectives: a vanilla task each (CRF_ObjectiveTasks). The game master marks them done
//!    with /campaign sec, and the count goes into the result.
//!  - Stratagems: the recon flyover runs by itself when the round goes live; the reserve wave and the
//!    off-map fire mission are called by the game master on the commander's word (/campaign reserve,
//!    /campaign fire). Each can be used once, and the ones used go into the result. The time of day
//!    and weather and the forward deployment are set by the game master in the editor before the
//!    round, and are listed in /campaign so they are not forgotten.
//!  - Roster: players are matched to the website's roster by their Arma GUID. Each is told their own
//!    slot and element, the game masters are told when someone slots on the other side, and the
//!    rostered Company Commander can call their own side's stratagems with /campaign.
//!  - Weapon packages: a supply cache at each side's spawn holds the items of the packages it
//!    committed (CRF_CampaignPackageItems on the component).
//!  - Forward deployment and the time and weather are one /campaign line each.
//!  - Vehicles are counted by CRF_CampaignVehicles.
//! Nothing here runs per frame: one timer hands the briefing to players as they slot.
class CRF_CampaignOperations
{
	protected static const string LOG = "[CRF_Campaign]";
	protected static const string TASK_MODE = "Campaign";
	protected static const int BRIEF_TICK_MS = 10000;
	protected static const int POPUP_DURATION = 10;				// [s]
	protected static const int RECON_CELL = 100;				// [m] enemy positions are rounded to this
	protected static const int RECON_MAX_PINGS = 40;
	protected static const float RECON_PING_DURATION = 300;		// [s]
	protected static const int FIRE_ROUNDS = 12;
	protected static const float FIRE_RADIUS = 60;				// [m]
	protected static const float FIRE_DELAY = 1.5;				// [s] between rounds
	protected static const int FIRE_WARNING_MS = 20000;			// time of flight, after the side is told
	protected static const int MAX_SECONDARIES = 2;				// the campaign pays for two a side
	protected static const float FORWARD_DISTANCE = 300;		// [m] the rules' forward deployment
	protected static const float FORWARD_TOLERANCE = 25;		// [m] slack for a grid typed by hand
	protected static const int CACHE_DELAY_MS = 5000;			// spawn points register themselves first
	protected static const int CACHE_FILL_DELAY_MS = 500;		// a spawned crate's storage is ready a moment later
	protected static const float CACHE_OFFSET = 6;				// [m] from the spawn point
	protected static const ResourceName CACHE_BLUFOR = "{0E3A25C772CDDC95}Prefabs/Props/Military/AmmoBoxes/EquipmentBoxStack/US/CRF_BLUFOR_Cache.et";
	protected static const ResourceName CACHE_OPFOR = "{F636545E6893F50B}Prefabs/Props/Military/AmmoBoxes/EquipmentBoxStack/USSR/CRF_OPFOR_Cache.et";

	protected CRF_CampaignComponent m_Campaign;
	protected ref CRF_CampaignBattle m_Battle;
	protected ref CRF_CampaignForce m_ForceBlufor;
	protected ref CRF_CampaignForce m_ForceOpfor;
	protected ref array<string> m_aUsedBlufor = {};			// stratagem keys
	protected ref array<string> m_aUsedOpfor = {};
	protected ref array<bool> m_aSecondariesBlufor = {};
	protected ref array<bool> m_aSecondariesOpfor = {};
	protected ref map<int, int> m_mBriefed = new map<int, int>();	// player id -> side they were briefed for
	protected ref CRF_CampaignRoster m_Roster;
	protected ref set<int> m_sWrongSideTold = new set<int>();		// players the game masters were already told about
	protected IEntity m_CacheBlufor;
	protected IEntity m_CacheOpfor;
	protected ref array<string> m_aManualPackagesBlufor = {};		// package names with no items configured
	protected ref array<string> m_aManualPackagesOpfor = {};
	protected ref array<int> m_aPlayerIds = {};
	protected bool m_bRoundLive;
	protected bool m_bEnded;

	//------------------------------------------------------------------------------------------------
	void CRF_CampaignOperations(CRF_CampaignComponent campaign, CRF_CampaignBattle battle)
	{
		m_Campaign = campaign;
		m_Battle = battle;
		m_ForceBlufor = CRF_CampaignForce.Build(CRF_ECampaignOwner.BLUFOR, battle.m_iTicketsBlufor, battle.m_aHullsBlufor, battle.m_aPackagesBlufor, battle.m_aStratagemsBlufor, battle.m_aAssignmentsBlufor, battle.m_aSecondariesBlufor);
		m_ForceOpfor = CRF_CampaignForce.Build(CRF_ECampaignOwner.OPFOR, battle.m_iTicketsOpfor, battle.m_aHullsOpfor, battle.m_aPackagesOpfor, battle.m_aStratagemsOpfor, battle.m_aAssignmentsOpfor, battle.m_aSecondariesOpfor);
		m_ForceBlufor.m_iFortifyPoints = battle.m_iFortifyBlufor;
		m_ForceOpfor.m_iFortifyPoints = battle.m_iFortifyOpfor;
		m_Roster = new CRF_CampaignRoster(battle.m_aRosterBlufor, battle.m_aRosterOpfor);
	}

	//------------------------------------------------------------------------------------------------
	void ~CRF_CampaignOperations()
	{
		if (GetGame() && GetGame().GetCallqueue())
		{
			GetGame().GetCallqueue().Remove(BriefPlayers);
			GetGame().GetCallqueue().Remove(RunPendingFireMission);
			GetGame().GetCallqueue().Remove(SpawnSupplyCaches);
			GetGame().GetCallqueue().Remove(FillSupplyCaches);
		}
	}

	//------------------------------------------------------------------------------------------------
	CRF_CampaignRoster GetRoster()
	{
		return m_Roster;
	}

	//------------------------------------------------------------------------------------------------
	CRF_CampaignForce GetForce(int side)
	{
		if (side == CRF_ECampaignOwner.BLUFOR)
			return m_ForceBlufor;

		if (side == CRF_ECampaignOwner.OPFOR)
			return m_ForceOpfor;

		return null;
	}

	//------------------------------------------------------------------------------------------------
	//! The battle arrived: the secondary objectives go up as tasks and the briefings start going out
	void Start()
	{
		CreateSecondaryTasks(m_ForceBlufor, m_aSecondariesBlufor);
		CreateSecondaryTasks(m_ForceOpfor, m_aSecondariesOpfor);

		BriefPlayers();
		GetGame().GetCallqueue().CallLater(BriefPlayers, BRIEF_TICK_MS, true);
		GetGame().GetCallqueue().CallLater(SpawnSupplyCaches, CACHE_DELAY_MS, false);
	}

	//------------------------------------------------------------------------------------------------
	void OnRoundLive()
	{
		if (m_bRoundLive)
			return;

		m_bRoundLive = true;

		// The flyover is of the enemy's starting positions, so it runs the moment the round starts
		if (m_ForceBlufor.HasStratagem(CRF_CampaignForce.STRATAGEM_RECON))
			Print(string.Format("%1 %2", LOG, ReconFlyover(CRF_ECampaignOwner.BLUFOR)), LogLevel.NORMAL);

		if (m_ForceOpfor.HasStratagem(CRF_CampaignForce.STRATAGEM_RECON))
			Print(string.Format("%1 %2", LOG, ReconFlyover(CRF_ECampaignOwner.OPFOR)), LogLevel.NORMAL);
	}

	//------------------------------------------------------------------------------------------------
	void OnRoundEnded()
	{
		m_bEnded = true;
		GetGame().GetCallqueue().Remove(BriefPlayers);
		GetGame().GetCallqueue().Remove(RunPendingFireMission);
	}

	//===================================================================================
	// BRIEFING
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! Every player who hasn't had their side's briefing yet gets it (joiners, late slotters, side swaps)
	protected void BriefPlayers()
	{
		if (!m_Campaign)
			return;

		PlayerManager playerManager = GetGame().GetPlayerManager();
		m_aPlayerIds.Clear();
		playerManager.GetPlayers(m_aPlayerIds);
		foreach (int playerId : m_aPlayerIds)
		{
			int side = m_Campaign.GetSideOfKey(CRF_RadioTransmissionEvents.GetPlayerFactionKey(playerId));
			if (m_mBriefed.Get(playerId) == side)
				continue;

			SCR_PlayerController controller = SCR_PlayerController.Cast(playerManager.GetPlayerController(playerId));
			if (!controller)
				continue;

			m_mBriefed.Set(playerId, side);
			CRF_CampaignRosterEntry entry = m_Roster.Find(playerId);
			controller.CRF_SendCampaignBrief(BriefText(side, entry));
			CheckRosterSide(playerId, side, entry);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! A rostered player who slots on the other side is told, and so are the game masters (once a player)
	protected void CheckRosterSide(int playerId, int side, CRF_CampaignRosterEntry entry)
	{
		if (!entry || side == CRF_ECampaignOwner.NONE || entry.m_iSide == side)
			return;

		CRF_RadioTransmissionEvents.PopupToPlayer(playerId, "WRONG SIDE", string.Format("The roster has you with %1 as %2, %3.", SideName(entry.m_iSide), entry.m_sRole, entry.m_sElement), POPUP_DURATION);
		if (m_sWrongSideTold.Contains(playerId))
			return;

		m_sWrongSideTold.Insert(playerId);
		m_Campaign.NotifyGameMasters(string.Format("[Campaign] %1 slotted %2 and is on the roster for %3 (%4, %5).", GetGame().GetPlayerManager().GetPlayerName(playerId), SideName(side), SideName(entry.m_iSide), entry.m_sRole, entry.m_sElement));
	}

	//------------------------------------------------------------------------------------------------
	//! One player's briefing as lines joined by newlines; empty for a player on neither side
	//! \param[in] entry their roster slot, null when they are not on the roster
	protected string BriefText(int side, CRF_CampaignRosterEntry entry)
	{
		CRF_CampaignForce force = GetForce(side);
		if (!force)
			return "";

		array<string> lines = {};
		string ownElement;
		if (entry && entry.m_iSide == side)
		{
			ownElement = entry.m_sElement;
			lines.Insert(string.Format("Your slot: %1, %2", entry.m_sRole, entry.m_sElement));
			if (entry.IsCommander())
				lines.Insert("You command this side. Type /campaign in chat for your stratagems.");
		}

		force.BuildBrief(lines, ownElement);

		IEntity briefCache = m_CacheOpfor;
		if (side == CRF_ECampaignOwner.BLUFOR)
			briefCache = m_CacheBlufor;

		if (briefCache)
			lines.Insert("Weapon package items are in the supply cache at your spawn.");

		string text;
		foreach (string line : lines)
		{
			if (!text.IsEmpty())
				text += "\n";

			text += line;
		}

		return text;
	}

	//===================================================================================
	// SECONDARY OBJECTIVES
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	protected void CreateSecondaryTasks(notnull CRF_CampaignForce force, notnull array<bool> done)
	{
		FactionKey factionKey = m_Campaign.KeyOf(force.m_iSide);
		foreach (int index, string text : force.m_aSecondaries)
		{
			if (index >= MAX_SECONDARIES)
				break;

			done.Insert(false);
			CRF_ObjectiveTasks.Create(SecondaryTaskId(force.m_iSide, index), factionKey, string.Format("Secondary objective %1", index + 1), text, CRF_ObjectiveTasks.ICON_SEIZE, SCR_ETaskState.FAILED);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected string SecondaryTaskId(int side, int index)
	{
		return CRF_ObjectiveTasks.MakeId(TASK_MODE, string.Format("Secondary%1", index + 1), m_Campaign.KeyOf(side));
	}

	//------------------------------------------------------------------------------------------------
	//! Game master: a side achieved one of its secondary objectives
	//! \param[in] number 1 or 2, as the side's briefing numbers them
	//! \return what to tell the game master
	string CompleteSecondary(int side, int number)
	{
		CRF_CampaignForce force = GetForce(side);
		array<bool> done = m_aSecondariesOpfor;
		if (side == CRF_ECampaignOwner.BLUFOR)
			done = m_aSecondariesBlufor;

		if (!force || number < 1 || number > done.Count())
			return string.Format("%1 has no secondary objective %2.", SideName(side), number);

		if (done[number - 1])
			return string.Format("%1 secondary objective %2 was already marked achieved.", SideName(side), number);

		done[number - 1] = true;
		CRF_ObjectiveTasks.Finish(SecondaryTaskId(side, number - 1), SCR_ETaskState.COMPLETED);
		CRF_RadioTransmissionEvents.PopupToFaction(m_Campaign.KeyOf(side), "SECONDARY OBJECTIVE ACHIEVED", force.m_aSecondaries[number - 1], POPUP_DURATION);
		Print(string.Format("%1 %2 secondary objective %3 achieved: %4", LOG, SideName(side), number, force.m_aSecondaries[number - 1]), LogLevel.NORMAL);
		return string.Format("%1 secondary objective %2 marked achieved (%3 of %4).", SideName(side), number, SecondariesDone(side), done.Count());
	}

	//------------------------------------------------------------------------------------------------
	int SecondariesDone(int side)
	{
		array<bool> done = m_aSecondariesOpfor;
		if (side == CRF_ECampaignOwner.BLUFOR)
			done = m_aSecondariesBlufor;

		int count;
		foreach (bool achieved : done)
		{
			if (achieved)
				count++;
		}

		return count;
	}

	//===================================================================================
	// STRATAGEMS
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	protected array<string> UsedOf(int side)
	{
		if (side == CRF_ECampaignOwner.BLUFOR)
			return m_aUsedBlufor;

		return m_aUsedOpfor;
	}

	//------------------------------------------------------------------------------------------------
	//! Empty when the side can use the stratagem now, otherwise why it can't
	protected string StratagemBlocked(int side, string key)
	{
		CRF_CampaignForce force = GetForce(side);
		if (!force)
			return "Name the side: blufor or opfor.";

		if (!force.HasStratagem(key))
			return string.Format("%1 did not commit that stratagem for this battle.", SideName(side));

		if (UsedOf(side).Contains(key))
			return string.Format("%1 has already used its %2.", SideName(side), force.StratagemName(key));

		return "";
	}

	//------------------------------------------------------------------------------------------------
	//! Recon flyover: where the enemy is right now, rounded to 100 m, on the side's map for a few minutes
	//! \return what happened, for the log or the game master
	string ReconFlyover(int side)
	{
		string blocked = StratagemBlocked(side, CRF_CampaignForce.STRATAGEM_RECON);
		if (!blocked.IsEmpty())
			return blocked;

		int enemy = CRF_ECampaignOwner.BLUFOR;
		if (side == CRF_ECampaignOwner.BLUFOR)
			enemy = CRF_ECampaignOwner.OPFOR;

		array<int> enemyIds = {};
		CRF_SpecialsHelper.GetAlivePlayers(m_Campaign.KeyOf(enemy), enemyIds);

		// One ping a 100 m square, however many stand in it
		set<int> cells = new set<int>();
		int pings;
		PlayerManager playerManager = GetGame().GetPlayerManager();
		foreach (int enemyId : enemyIds)
		{
			IEntity entity = playerManager.GetPlayerControlledEntity(enemyId);
			if (!entity)
				continue;

			vector position = entity.GetOrigin();
			int cellX = Math.Floor(position[0] / RECON_CELL);
			int cellZ = Math.Floor(position[2] / RECON_CELL);
			int cell = cellX * 100000 + cellZ;
			if (cells.Contains(cell))
				continue;

			cells.Insert(cell);
			vector centre = Vector((cellX + 0.5) * RECON_CELL, 0, (cellZ + 0.5) * RECON_CELL);
			m_Campaign.SendReconPing(side, centre, RECON_PING_DURATION);
			pings++;
			if (pings >= RECON_MAX_PINGS)
				break;
		}

		UsedOf(side).Insert(CRF_CampaignForce.STRATAGEM_RECON);
		CRF_RadioTransmissionEvents.PopupToFaction(m_Campaign.KeyOf(side), "RECON FLYOVER", "Enemy positions as the aircraft passed are on your map for five minutes.", POPUP_DURATION);
		return string.Format("%1 recon flyover: %2 enemy position(s) marked.", SideName(side), pings);
	}

	//------------------------------------------------------------------------------------------------
	//! Reserve wave: every dead player of the side respawns now, and it costs the side no tickets
	string ReserveWave(int side)
	{
		string blocked = StratagemBlocked(side, CRF_CampaignForce.STRATAGEM_RESERVE);
		if (!blocked.IsEmpty())
			return blocked;

		if (!m_bRoundLive || m_bEnded)
			return "The reserve wave can only be called while the round is live.";

		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		COA_RespawnManager respawnManager = COA_RespawnManager.GetInstance();
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!gamemode || !respawnManager || !slottingManager)
			return "The respawn system isn't available on this mission.";

		// The Lobby's own side names, as the tickets use them
		string lobbySide = SideName(side);
		int dead;
		map<int, ref COA_SlotData> slots = slottingManager.GetSlotMap();
		foreach (int slotId, COA_SlotData slotData : slots)
		{
			if (!slotData || slotData.GetSlotFactionKey() != lobbySide)
				continue;

			int slotPlayerId = slotData.GetSlotCurrentPlayerId();
			if (slotPlayerId > 0 && slottingManager.IsPlayerConsideredDead(slotPlayerId))
				dead++;
		}

		if (dead == 0)
			return string.Format("%1 has nobody waiting to respawn. The reserve wave was not spent.", lobbySide);

		// RespawnSide takes a ticket a player: hand them over first, so the wave is free
		if (gamemode.m_eRespawnMode == COA_ERespawnMode.TEAM && respawnManager.GetFactionTickets(lobbySide) >= 0)
			respawnManager.AddTicket(lobbySide, dead, true);

		respawnManager.RespawnSide(lobbySide);

		UsedOf(side).Insert(CRF_CampaignForce.STRATAGEM_RESERVE);
		CRF_RadioTransmissionEvents.PopupToFaction(m_Campaign.KeyOf(side), "RESERVE WAVE", "Your dead are back in the fight. It cost no tickets.", POPUP_DURATION);
		return string.Format("%1 reserve wave: %2 player(s) respawned for free.", lobbySide, dead);
	}

	//------------------------------------------------------------------------------------------------
	protected vector m_vPendingFire;
	protected bool m_bFirePending;

	//------------------------------------------------------------------------------------------------
	//! Off-map fire mission: one strike of FIRE_ROUNDS rounds around a map position
	string FireMission(int side, vector target)
	{
		string blocked = StratagemBlocked(side, CRF_CampaignForce.STRATAGEM_FIRE);
		if (!blocked.IsEmpty())
			return blocked;

		if (!m_bRoundLive || m_bEnded)
			return "The fire mission can only be called while the round is live.";

		if (m_bFirePending)
			return "A fire mission is already on its way. Wait for it to land.";

		if (!SCR_Global.IsPositionWithinTerrainBounds(target))
			return "That grid is off the map.";

		target[1] = GetGame().GetWorld().GetSurfaceY(target[0], target[2]);
		m_vPendingFire = target;
		m_bFirePending = true;
		UsedOf(side).Insert(CRF_CampaignForce.STRATAGEM_FIRE);

		string grid = CRF_RadioTransmissionEvents.GetGrid100(target);
		CRF_RadioTransmissionEvents.PopupToFaction(m_Campaign.KeyOf(side), "FIRE MISSION", string.Format("Rounds on the way to grid %1. Splash in %2 seconds.", grid, FIRE_WARNING_MS / 1000), POPUP_DURATION);
		GetGame().GetCallqueue().CallLater(RunPendingFireMission, FIRE_WARNING_MS, false);
		Print(string.Format("%1 %2 fire mission at %3 (grid %4)", LOG, SideName(side), target, grid), LogLevel.NORMAL);
		return string.Format("%1 fire mission: %2 rounds on grid %3 in %4 seconds.", SideName(side), FIRE_ROUNDS, grid, FIRE_WARNING_MS / 1000);
	}

	//------------------------------------------------------------------------------------------------
	protected void RunPendingFireMission()
	{
		if (!m_bFirePending)
			return;

		m_bFirePending = false;

		// The controller keeps itself alive until its last round has landed. Its own warning only
		// reaches a listen server's host, so the side was told by popup instead.
		CRF_MortarStrikeController strike = new CRF_MortarStrikeController(FIRE_ROUNDS, FIRE_RADIUS, FIRE_DELAY, 1.0);
		strike.SetPlayWarningSound(false);
		strike.SetShowNotification(false);
		strike.TriggerStrikes(m_vPendingFire);
	}

	//------------------------------------------------------------------------------------------------
	//! Game master: a stratagem the game master applies by hand (weather, forward deployment) was done
	string MarkApplied(int side, string key)
	{
		string blocked = StratagemBlocked(side, key);
		if (!blocked.IsEmpty())
			return blocked;

		UsedOf(side).Insert(key);
		return string.Format("%1 %2 marked as applied.", SideName(side), GetForce(side).StratagemName(key));
	}

	//===================================================================================
	// WEAPON PACKAGES
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! A supply cache beside each side's spawn for the packages that have items configured
	protected void SpawnSupplyCaches()
	{
		m_CacheBlufor = SpawnSupplyCache(m_ForceBlufor, CACHE_BLUFOR, m_aManualPackagesBlufor);
		m_CacheOpfor = SpawnSupplyCache(m_ForceOpfor, CACHE_OPFOR, m_aManualPackagesOpfor);
		if (m_CacheBlufor || m_CacheOpfor)
		{
			GetGame().GetCallqueue().CallLater(FillSupplyCaches, CACHE_FILL_DELAY_MS, false);

			// The briefings went out before the caches stood: send them again with the cache line
			m_mBriefed.Clear();
		}

		if (!m_aManualPackagesBlufor.IsEmpty() || !m_aManualPackagesOpfor.IsEmpty())
			m_Campaign.NotifyGameMasters("[Campaign] Some weapon packages have no items set on this mission and are yours to hand out. Type /campaign for the list.");
	}

	//------------------------------------------------------------------------------------------------
	//! \param[out] manual names of the side's packages nothing is configured for
	protected IEntity SpawnSupplyCache(notnull CRF_CampaignForce force, ResourceName prefab, notnull array<string> manual)
	{
		bool anyItems;
		array<ResourceName> items = {};
		foreach (CRF_CampaignForceItem pack : force.m_aPackages)
		{
			items.Clear();
			m_Campaign.GetPackageItems(pack.m_sKey, force.m_iSide, items);
			if (items.IsEmpty())
				manual.Insert(pack.Text());
			else
				anyItems = true;
		}

		if (!anyItems)
			return null;

		vector spawn;
		IEntity spawnPoint;
		if (!SpawnPosition(force.m_iSide, spawn, spawnPoint))
		{
			Print(string.Format("%1 No spawn point found for %2 - its weapon packages are the game master's to hand out", LOG, SideName(force.m_iSide)), LogLevel.WARNING);
			foreach (CRF_CampaignForceItem missed : force.m_aPackages)
			{
				if (!manual.Contains(missed.Text()))
					manual.Insert(missed.Text());
			}

			return null;
		}

		IEntity cache = CRF_SpecialsHelper.SpawnOnGround(prefab, spawn + Vector(CACHE_OFFSET, 0, 0), 0, 8, 1.5);
		if (cache)
			Print(string.Format("%1 %2 supply cache placed at %3", LOG, SideName(force.m_iSide), cache.GetOrigin()), LogLevel.NORMAL);

		return cache;
	}

	//------------------------------------------------------------------------------------------------
	protected void FillSupplyCaches()
	{
		FillSupplyCache(m_CacheBlufor, m_ForceBlufor);
		FillSupplyCache(m_CacheOpfor, m_ForceOpfor);
	}

	//------------------------------------------------------------------------------------------------
	protected void FillSupplyCache(IEntity cache, notnull CRF_CampaignForce force)
	{
		if (!cache)
			return;

		SCR_InventoryStorageManagerComponent inventory = SCR_InventoryStorageManagerComponent.Cast(cache.FindComponent(SCR_InventoryStorageManagerComponent));
		if (!inventory)
		{
			Print(string.Format("%1 The %2 supply cache has no inventory - nothing was put in it", LOG, SideName(force.m_iSide)), LogLevel.ERROR);
			return;
		}

		int stored;
		int failed;
		array<ResourceName> items = {};
		foreach (CRF_CampaignForceItem pack : force.m_aPackages)
		{
			items.Clear();
			m_Campaign.GetPackageItems(pack.m_sKey, force.m_iSide, items);
			for (int copy = 0; copy < pack.m_iCount; copy++)
			{
				foreach (ResourceName item : items)
				{
					if (item.IsEmpty())
						continue;

					if (inventory.TrySpawnPrefabToStorage(item))
						stored++;
					else
						failed++;
				}
			}
		}

		Print(string.Format("%1 %2 supply cache: %3 item(s) stored, %4 would not fit", LOG, SideName(force.m_iSide), stored, failed), LogLevel.NORMAL);
		if (failed > 0)
			m_Campaign.NotifyGameMasters(string.Format("[Campaign] %1 item(s) did not fit in the %2 supply cache.", failed, SideName(force.m_iSide)));
	}

	//------------------------------------------------------------------------------------------------
	//! Where a side first spawns
	protected bool SpawnPosition(int side, out vector position, out IEntity spawnEntity)
	{
		COA_RespawnManager respawnManager = COA_RespawnManager.GetInstance();
		if (!respawnManager)
			return false;

		COA_SpawnPointData spawnData = respawnManager.FindInitalFactionSpawnpoint(m_Campaign.KeyOf(side));
		if (!spawnData)
			return false;

		spawnEntity = COA_EntityHelper.GetEntityFromRplId(spawnData.GetSpawnPointEntity());
		if (!spawnEntity)
			return false;

		position = spawnEntity.GetOrigin();
		return true;
	}

	//===================================================================================
	// FORWARD DEPLOYMENT, TIME AND WEATHER
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! Forward deployment: before the round is live, the side's spawn point and everyone on the side
	//! move to a position up to FORWARD_DISTANCE from where they started. Vehicles stay where Zeus
	//! put them.
	string ForwardDeploy(int side, vector target)
	{
		string blocked = StratagemBlocked(side, CRF_CampaignForce.STRATAGEM_FORWARD);
		if (!blocked.IsEmpty())
			return blocked;

		if (m_bRoundLive)
			return "Forward deployment happens before the round goes live.";

		if (!SCR_Global.IsPositionWithinTerrainBounds(target))
			return "That grid is off the map.";

		vector spawn;
		IEntity spawnEntity;
		if (!SpawnPosition(side, spawn, spawnEntity))
			return string.Format("%1 has no spawn point to move.", SideName(side));

		float distance = vector.DistanceXZ(spawn, target);
		if (distance > FORWARD_DISTANCE + FORWARD_TOLERANCE)
			return string.Format("That grid is %1 m from the spawn. Forward deployment reaches %2 m.", Math.Round(distance), FORWARD_DISTANCE);

		BaseWorld world = GetGame().GetWorld();
		target[1] = world.GetSurfaceY(target[0], target[2]);
		if (target[1] < world.GetOceanBaseHeight())
			return "That grid is in the water.";

		COA_ForwardDeployManager deployManager = COA_ForwardDeployManager.GetInstance();
		Faction faction = GetGame().GetFactionManager().GetFactionByKey(m_Campaign.KeyOf(side));
		if (!deployManager)
			return "The Lobby's forward deploy manager isn't on this mission.";

		if (deployManager.IsPositionNearEnemy(target, faction))
			return "That grid is within 100 m of the enemy.";

		// The spawn point first, so anyone who dies or joins later arrives forward too
		vector transform[4];
		spawnEntity.GetWorldTransform(transform);
		transform[3] = target;
		COA_StaticSpawnPoint staticSpawn = COA_StaticSpawnPoint.Cast(spawnEntity);
		if (staticSpawn)
		{
			staticSpawn.MoveTo_S(transform);
		}
		else
		{
			spawnEntity.SetWorldTransform(transform);
			spawnEntity.Update();
		}

		// Then everyone on the side who is on foot. The Lobby moves them one by one onto clear ground.
		array<int> playerIds = {};
		CRF_SpecialsHelper.GetAlivePlayers(m_Campaign.KeyOf(side), playerIds);
		int moved;
		PlayerManager playerManager = GetGame().GetPlayerManager();
		foreach (int playerId : playerIds)
		{
			ChimeraCharacter character = ChimeraCharacter.Cast(playerManager.GetPlayerControlledEntity(playerId));
			if (!character || character.IsInVehicle())
				continue;

			deployManager.CreateForwardDeployRequest(playerId, target);
			moved++;
		}

		// The supply cache comes along
		MoveCache(side, target);

		UsedOf(side).Insert(CRF_CampaignForce.STRATAGEM_FORWARD);
		string grid = CRF_RadioTransmissionEvents.GetGrid100(target);
		CRF_RadioTransmissionEvents.PopupToFaction(m_Campaign.KeyOf(side), "FORWARD DEPLOYMENT", string.Format("Your side now starts at grid %1.", grid), POPUP_DURATION);
		Print(string.Format("%1 %2 forward deployed to %3 (grid %4), %5 player(s) moved", LOG, SideName(side), target, grid, moved), LogLevel.NORMAL);
		return string.Format("%1 forward deployed %2 m to grid %3. %4 player(s) moved. Vehicles stay where they are.", SideName(side), Math.Round(distance), grid, moved);
	}

	//------------------------------------------------------------------------------------------------
	//! The side's supply cache goes to a new spawn position
	protected void MoveCache(int side, vector target)
	{
		IEntity cache = m_CacheOpfor;
		if (side == CRF_ECampaignOwner.BLUFOR)
			cache = m_CacheBlufor;

		if (!cache)
			return;

		// Moved the way Zeus moves a prop, so every client sees it go
		vector cacheTransform[4];
		cache.GetWorldTransform(cacheTransform);
		vector cachePosition = target + Vector(CACHE_OFFSET, 0, 0);
		cachePosition[1] = GetGame().GetWorld().GetSurfaceY(cachePosition[0], cachePosition[2]);
		cacheTransform[3] = cachePosition;
		SCR_EditableEntityComponent editableCache = SCR_EditableEntityComponent.GetEditableEntity(cache);
		if (editableCache)
		{
			editableCache.SetTransform(cacheTransform);
			return;
		}

		cache.SetWorldTransform(cacheTransform);
		cache.Update();
	}

	//------------------------------------------------------------------------------------------------
	//! The side that bought the choice sets the time of day and the weather for the battle
	//! \param[in] time "0530" or "530": hours and minutes
	//! \param[in] weather a weather state of this terrain, any letter case: clear, cloudy, overcast, rainy
	string SetTimeAndWeather(int side, string time, string weather)
	{
		string blocked = StratagemBlocked(side, CRF_CampaignForce.STRATAGEM_WEATHER);
		if (!blocked.IsEmpty())
			return blocked;

		if (m_bRoundLive)
			return "The time and weather are chosen before the round goes live.";

		int clock = time.ToInt();
		int hours = clock / 100;
		int minutes = clock % 100;
		if (time.Length() < 3 || time.Length() > 4 || hours < 0 || hours > 23 || minutes < 0 || minutes > 59)
			return "Give the time as hours and minutes, like 0530 or 1845.";

		TimeAndWeatherManagerEntity weatherManager = FindWeatherManager();
		if (!weatherManager)
			return "This world has no time and weather manager.";

		// The terrain's own name for the state, whatever case was typed
		weather.ToLower();
		array<ref WeatherState> states = {};
		weatherManager.GetWeatherStatesList(states);
		string stateName;
		string known;
		foreach (WeatherState state : states)
		{
			string name = state.GetStateName();
			string lower = name;
			lower.ToLower();
			if (lower == weather)
				stateName = name;

			if (!known.IsEmpty())
				known += ", ";

			known += lower;
		}

		if (stateName.IsEmpty())
			return string.Format("Unknown weather. This terrain has: %1.", known);

		weatherManager.SetHoursMinutesSeconds(hours, minutes, 0, true);
		weatherManager.ForceWeatherTo(true, stateName, 0, 0.001);

		UsedOf(side).Insert(CRF_CampaignForce.STRATAGEM_WEATHER);
		Print(string.Format("%1 %2 set the battle to %3:%4, %5", LOG, SideName(side), hours, minutes.ToString(2), stateName), LogLevel.NORMAL);
		return string.Format("%1 set the battle to %2:%3, %4.", SideName(side), hours, minutes.ToString(2), stateName);
	}

	//===================================================================================
	// GAME MASTER
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! Who of the roster is here, for the game master
	string RosterText()
	{
		if (m_Roster.IsEmpty())
			return "The website sent no roster for this battle.";

		int filledBlufor, matchableBlufor, filledOpfor, matchableOpfor;
		m_Roster.Count(CRF_ECampaignOwner.BLUFOR, filledBlufor, matchableBlufor);
		m_Roster.Count(CRF_ECampaignOwner.OPFOR, filledOpfor, matchableOpfor);

		int here;
		int wrongSide;
		string strangers;
		PlayerManager playerManager = GetGame().GetPlayerManager();
		m_aPlayerIds.Clear();
		playerManager.GetPlayers(m_aPlayerIds);
		foreach (int playerId : m_aPlayerIds)
		{
			int side = m_Campaign.GetSideOfKey(CRF_RadioTransmissionEvents.GetPlayerFactionKey(playerId));
			if (side == CRF_ECampaignOwner.NONE)
				continue;

			CRF_CampaignRosterEntry entry = m_Roster.Find(playerId);
			if (!entry)
			{
				if (!strangers.IsEmpty())
					strangers += ", ";

				strangers += playerManager.GetPlayerName(playerId);
				continue;
			}

			here++;
			if (entry.m_iSide != side)
				wrongSide++;
		}

		string text = string.Format("Roster: BLUFOR %1 slots (%2 with a linked GUID), OPFOR %3 slots (%4 with a linked GUID).", filledBlufor, matchableBlufor, filledOpfor, matchableOpfor);
		text += string.Format("\nSlotted here and on the roster: %1. On the wrong side: %2.", here, wrongSide);
		if (!strangers.IsEmpty())
			text += "\nSlotted without a roster match: " + strangers;

		return text;
	}

	//------------------------------------------------------------------------------------------------
	//! Everything about one side for the game master
	string StatusText(int side, CRF_CampaignVehicles vehicles)
	{
		CRF_CampaignForce force = GetForce(side);
		if (!force)
			return "";

		string text = SideName(side);
		if (force.m_iTickets >= 0)
			text += string.Format(" - %1 tickets", force.m_iTickets);

		if (vehicles)
			text += "\nVehicles: " + vehicles.StatusText(side);

		if (!force.m_aPackages.IsEmpty())
			text += "\nPackages: " + CRF_CampaignForce.Join(force.m_aPackages);

		CRF_FortifyManagerComponent fortifyManager = CRF_FortifyManagerComponent.GetInstance();
		if (fortifyManager && force.m_iFortifyPoints > 0)
			text += string.Format("\nFortify budget: %1 of %2 points used", Math.Max(0, fortifyManager.GetPointsSpent(m_Campaign.KeyOf(side))), force.m_iFortifyPoints);

		array<string> manual = m_aManualPackagesOpfor;
		if (side == CRF_ECampaignOwner.BLUFOR)
			manual = m_aManualPackagesBlufor;

		if (!manual.IsEmpty())
		{
			string byHand = "";
			foreach (string packName : manual)
			{
				if (!byHand.IsEmpty())
					byHand += ", ";

				byHand += packName;
			}

			text += "\nYours to hand out: " + byHand;
		}

		array<string> used = UsedOf(side);
		foreach (CRF_CampaignForceItem stratagem : force.m_aStratagems)
		{
			string state = "ready";
			if (used.Contains(stratagem.m_sKey))
				state = "used";

			text += string.Format("\n%1 (%2): %3", stratagem.m_sName, stratagem.m_sKey, state);
		}

		text += string.Format("\nSecondaries: %1 of %2", SecondariesDone(side), Math.Min(force.m_aSecondaries.Count(), MAX_SECONDARIES));
		return text;
	}

	//------------------------------------------------------------------------------------------------
	protected string SideName(int side)
	{
		if (side == CRF_ECampaignOwner.BLUFOR)
			return "BLUFOR";

		if (side == CRF_ECampaignOwner.OPFOR)
			return "OPFOR";

		return "Nobody";
	}

	//===================================================================================
	// CHECKPOINTS
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! Fields for the checkpoint file, each with a leading comma
	string CheckpointJson()
	{
		string json = ",\"secondariesBlufor\":" + FlagsJson(m_aSecondariesBlufor);
		json += ",\"secondariesOpfor\":" + FlagsJson(m_aSecondariesOpfor);
		json += ",\"stratagemsBlufor\":" + KeysJson(m_aUsedBlufor);
		json += ",\"stratagemsOpfor\":" + KeysJson(m_aUsedOpfor);

		TimeAndWeatherManagerEntity weatherManager = FindWeatherManager();
		if (!weatherManager)
			return json;

		int hours, minutes, seconds;
		weatherManager.GetHoursMinutesSeconds(hours, minutes, seconds);
		json += ",\"time\":" + CRF_RallyJson.Str(hours.ToString(2) + minutes.ToString(2));

		WeatherState state = weatherManager.GetCurrentWeatherState();
		if (state)
			json += ",\"weather\":" + CRF_RallyJson.Str(state.GetStateName());

		return json;
	}

	//------------------------------------------------------------------------------------------------
	protected string FlagsJson(notnull array<bool> flags)
	{
		string json = "[";
		foreach (bool flag : flags)
		{
			if (json.Length() > 1)
				json += ",";

			if (flag)
				json += "1";
			else
				json += "0";
		}

		return json + "]";
	}

	//------------------------------------------------------------------------------------------------
	//! Before the round goes live, after a restart: what was achieved and used stays that way, and the
	//! battle picks up at the same hour in the same weather
	void Restore(notnull CRF_CampaignCheckpointData data)
	{
		RestoreSecondaries(CRF_ECampaignOwner.BLUFOR, m_aSecondariesBlufor, data.m_aSecondariesBlufor);
		RestoreSecondaries(CRF_ECampaignOwner.OPFOR, m_aSecondariesOpfor, data.m_aSecondariesOpfor);
		RestoreUsed(m_aUsedBlufor, data.m_aStratagemsBlufor);
		RestoreUsed(m_aUsedOpfor, data.m_aStratagemsOpfor);

		vector spawn;
		IEntity spawnEntity;
		if (SpawnPosition(CRF_ECampaignOwner.BLUFOR, spawn, spawnEntity))
			MoveCache(CRF_ECampaignOwner.BLUFOR, spawn);

		if (SpawnPosition(CRF_ECampaignOwner.OPFOR, spawn, spawnEntity))
			MoveCache(CRF_ECampaignOwner.OPFOR, spawn);

		TimeAndWeatherManagerEntity weatherManager = FindWeatherManager();
		if (!weatherManager)
			return;

		if (data.m_sTime.Length() == 4)
			weatherManager.SetHoursMinutesSeconds(data.m_sTime.Substring(0, 2).ToInt(), data.m_sTime.Substring(2, 2).ToInt(), 0, true);

		if (!data.m_sWeather.IsEmpty())
			weatherManager.ForceWeatherTo(true, data.m_sWeather, 0, 0.001);
	}

	//------------------------------------------------------------------------------------------------
	protected void RestoreSecondaries(int side, notnull array<bool> done, array<int> saved)
	{
		if (!saved)
			return;

		foreach (int index, int achieved : saved)
		{
			if (achieved != 1 || index >= done.Count() || done[index])
				continue;

			done[index] = true;
			CRF_ObjectiveTasks.Finish(SecondaryTaskId(side, index), SCR_ETaskState.COMPLETED);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void RestoreUsed(notnull array<string> used, array<string> saved)
	{
		if (!saved)
			return;

		foreach (string key : saved)
		{
			if (!used.Contains(key))
				used.Insert(key);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected TimeAndWeatherManagerEntity FindWeatherManager()
	{
		ChimeraWorld world = ChimeraWorld.CastFrom(GetGame().GetWorld());
		if (!world)
			return null;

		return world.GetTimeAndWeatherManager();
	}

	//===================================================================================
	// RESULT
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! {"BLUFOR":1,"OPFOR":0}
	string SecondariesJson()
	{
		return string.Format("{\"BLUFOR\":%1,\"OPFOR\":%2}", SecondariesDone(CRF_ECampaignOwner.BLUFOR), SecondariesDone(CRF_ECampaignOwner.OPFOR));
	}

	//------------------------------------------------------------------------------------------------
	//! {"BLUFOR":["recon"],"OPFOR":[]}
	string StratagemsUsedJson()
	{
		return string.Format("{\"BLUFOR\":%1,\"OPFOR\":%2}", KeysJson(m_aUsedBlufor), KeysJson(m_aUsedOpfor));
	}

	//------------------------------------------------------------------------------------------------
	protected string KeysJson(notnull array<string> keys)
	{
		string json = "[";
		foreach (string key : keys)
		{
			if (json.Length() > 1)
				json += ",";

			json += CRF_RallyJson.Str(key);
		}

		return json + "]";
	}
}

//------------------------------------------------------------------------------------------------
//! Server -> one player: their side's campaign briefing. It goes to the player alone, so the other
//! side's commitment never reaches their machine.
modded class SCR_PlayerController
{
	//------------------------------------------------------------------------------------------------
	//! Server
	void CRF_SendCampaignBrief(string brief)
	{
		Rpc(RpcDo_CRF_CampaignBrief, brief);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_CRF_CampaignBrief(string brief)
	{
		CRF_CampaignComponent.SetLocalBrief(brief);
	}
}

//------------------------------------------------------------------------------------------------
//! /campaign: the game master's controls for a campaign battle. The server checks who is asking.
modded class COA_PlayerChatCommandManager
{
	//------------------------------------------------------------------------------------------------
	override void AddMsgAction()
	{
		super.AddMsgAction();

		SCR_ChatPanelManager chatPanelManager = SCR_ChatPanelManager.GetInstance();
		if (!chatPanelManager)
			return;

		ChatCommandInvoker campaignInvoker = chatPanelManager.GetCommandInvoker("campaign");
		campaignInvoker.Insert(CRF_CampaignCommand);

		RegisterHelp("/campaign", "Campaign battle. Commanders: your stratagems (reserve, fire <east> <north>, forward <east> <north>, weather <time> <state>)");
		RegisterHelp("/campaign", "Campaign battle: both sides' forces, vehicles, stratagems, secondaries and roster", true);
		RegisterHelp("/campaign sec <blufor|opfor> <1|2>", "Mark a side's secondary objective achieved", true);
		RegisterHelp("/campaign reserve <blufor|opfor>", "Call a side's reserve wave", true);
		RegisterHelp("/campaign fire <blufor|opfor> <grid east> <grid north>", "Call a side's off-map fire mission, e.g. /campaign fire blufor 0452 0621", true);
		RegisterHelp("/campaign forward <blufor|opfor> <grid east> <grid north>", "Forward deploy a side up to 300 m before the round is live", true);
		RegisterHelp("/campaign weather <blufor|opfor> <time> <state>", "Set the side's chosen time and weather, e.g. /campaign weather opfor 0530 rainy", true);
		RegisterHelp("/campaign recon <blufor|opfor>", "Run a side's recon flyover again if it has not been used", true);
		RegisterHelp("/campaign resume", "Carry on an interrupted battle from its last checkpoint, before the round is live", true);
		RegisterHelp("/campaign roster", "Who of the website roster is here, and who is on the wrong side", true);
	}

	//------------------------------------------------------------------------------------------------
	void CRF_CampaignCommand(SCR_ChatPanel panel, string data)
	{
		COA_PlayerRplToAuthorityManager authority = COA_PlayerRplToAuthorityManager.GetInstance();
		if (authority)
			authority.CRF_RequestCampaignCommand(data);
	}
}

//------------------------------------------------------------------------------------------------
modded class COA_PlayerRplToAuthorityManager
{
	//------------------------------------------------------------------------------------------------
	void CRF_RequestCampaignCommand(string data)
	{
		Rpc(RpcAsk_CRF_CampaignCommand, data);
	}

	//------------------------------------------------------------------------------------------------
	//! Staff, or anyone with the Game Master editor open
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_CRF_CampaignCommand(string data)
	{
		LogTelemetry("RpcAsk_CRF_CampaignCommand", COA_BandwidthTelemetryManager.EstimateSize_String(data));

		int callerId = GetCallerPlayerId();
		if (!m_RplBroadcastManager)
			return;

		CRF_CampaignComponent campaign = CRF_CampaignComponent.GetInstance();
		if (!campaign)
		{
			m_RplBroadcastManager.SendHint("This mission has no campaign component.", callerId);
			return;
		}

		// Staff and game masters act for either side. A rostered Company Commander acts for their own.
		int commanderSide = CRF_ECampaignOwner.NONE;
		if (!IsCallerStaff() && !GetCallerZeusMode())
		{
			commanderSide = campaign.GetCommanderSide(callerId);
			if (commanderSide == CRF_ECampaignOwner.NONE)
			{
				m_RplBroadcastManager.SendHint("/campaign is for the two Company Commanders, staff and game masters. Commanders are matched by the Arma GUID on their coalitiongroup.net profile.", callerId);
				return;
			}
		}

		bool acted;
		string reply = campaign.HandleGmCommand(data, acted, commanderSide);
		m_RplBroadcastManager.SendHint(reply, callerId);
		if (acted)
			m_RplBroadcastManager.LogAdminAction(string.Format("%1 /campaign %2: %3", GetCallerName(), data, reply), callerId, false, COA_EAdminLogLevel.Medium);
	}
}
