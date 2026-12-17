//------------------------------------------------------------------------------------------------
//! Server: puts a campaign battle on the ground the website chose and fights it over the objective.
//! This is what lets one mission serve every battle of the campaign:
//!  - Before the round: each side's spawn point moves to its start position in or beside the battle's
//!    sector (before the supply caches are placed, so they follow), and each side gets a task.
//!  - While the round is live: the objective belongs to the defender. A side takes it by having enough
//!    living players inside and outnumbering the other two to one for the secure time.
//!  - The attacker wins by holding it without a break for the hold time, or by owning it when the
//!    clock runs out. The defender wins by owning it when the clock runs out. A side with no tickets
//!    left and nobody alive loses.
//!  - The result is announced once. Play goes on until an admin ends the mission.
//! The clock is the Lobby's mission timer, so an admin's time extension counts here too. A mission
//! without a time limit uses the component's battle minutes.
//! Owned by CRF_CampaignComponent. Runs on timers, never per frame.
class CRF_CampaignBattlefield
{
	protected static const string LOG = "[CRF_Campaign]";
	protected static const string TASK_MODE = "Campaign";
	protected static const int PLACE_RETRY_MS = 1000;		// spawn points register themselves with the Lobby first
	protected static const int PLACE_MAX_TRIES = 60;
	protected static const int TICK_MS = 1000;
	protected static const int STATUS_SECONDS = 15;			// how often the pause menu line is sent out
	protected static const int ELIMINATED_SECONDS = 60;		// no tickets and nobody alive for this long
	protected static const int MIN_RESUME_SECONDS = 300;	// a resumed battle has at least this left
	protected static const int POPUP_DURATION = 10;			// [s]
	protected static const float SPAWN_SEARCH = 40;			// [m] around the website's spot for clear ground
	protected static const float SPAWN_CLEAR = 3;
	protected static const float LEFT_BEHIND = 100;			// [m] players further than this from their moved spawn are brought along

	protected CRF_CampaignComponent m_Campaign;
	protected int m_iBattleMinutes;
	protected int m_iHoldSeconds;
	protected int m_iSecureSeconds;
	protected int m_iMinPlayers;

	protected string m_sName;
	protected vector m_vObjective;
	protected float m_fRadius;
	protected int m_iAttacker = CRF_ECampaignOwner.NONE;
	protected int m_iDefender = CRF_ECampaignOwner.NONE;
	protected vector m_vSpawnBlufor;			// zero = leave the mission's own
	protected vector m_vSpawnOpfor;
	protected bool m_bPlacedBlufor;
	protected bool m_bPlacedOpfor;
	protected int m_iPlaceTries;
	protected string m_sTaskAttacker;
	protected string m_sTaskDefender;

	protected int m_iOwner = CRF_ECampaignOwner.NONE;
	protected int m_iSecuring;					// seconds the side that doesn't own it has been taking it
	protected bool m_bSecuringTold;
	protected int m_iHeld;						// seconds the attacker has owned it without a break
	protected int m_iOwnDeadline;				// world time [ms], only used without a Lobby time limit
	protected int m_iRestoreRemaining = -1;		// [s] clock to put back after a restart
	protected int m_iSinceStatus = STATUS_SECONDS;
	protected int m_iGoneBlufor;				// seconds without tickets or anyone alive
	protected int m_iGoneOpfor;
	protected bool m_bHadBlufor;
	protected bool m_bHadOpfor;
	protected bool m_bRunning;
	protected bool m_bDecided;
	protected ref array<int> m_aBlufor = {};
	protected ref array<int> m_aOpfor = {};

	//------------------------------------------------------------------------------------------------
	void CRF_CampaignBattlefield(CRF_CampaignComponent campaign, int battleMinutes, int holdMinutes, int secureSeconds, int minPlayers)
	{
		m_Campaign = campaign;
		m_iBattleMinutes = Math.Max(1, battleMinutes);
		m_iHoldSeconds = holdMinutes * 60;
		m_iSecureSeconds = Math.Max(1, secureSeconds);
		m_iMinPlayers = Math.Max(1, minPlayers);
	}

	//------------------------------------------------------------------------------------------------
	void ~CRF_CampaignBattlefield()
	{
		if (GetGame() && GetGame().GetCallqueue())
		{
			GetGame().GetCallqueue().Remove(PlaceSpawns);
			GetGame().GetCallqueue().Remove(Tick);
		}
	}

	//===================================================================================
	// BEFORE THE ROUND
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! \return false when the website gave no usable objective; nothing is placed or run then
	bool Prepare(notnull CRF_CampaignBattle battle)
	{
		// "name|x|z|radius"
		array<string> parts = {};
		battle.m_sSite.Split("|", parts, false);
		if (parts.Count() < 4)
			return false;

		m_sName = parts[0];
		m_vObjective = Vector(parts[1].ToFloat(), 0, parts[2].ToFloat());
		m_fRadius = parts[3].ToFloat();
		if (m_sName.IsEmpty() || m_fRadius <= 0 || !SCR_Global.IsPositionWithinTerrainBounds(m_vObjective))
		{
			Print(string.Format("%1 The battle's objective '%2' is not on this terrain. The mission keeps its own spawns.", LOG, battle.m_sSite), LogLevel.ERROR);
			return false;
		}

		if (battle.m_sAttacker == "BLUFOR")
		{
			m_iAttacker = CRF_ECampaignOwner.BLUFOR;
			m_iDefender = CRF_ECampaignOwner.OPFOR;
		}
		else if (battle.m_sAttacker == "OPFOR")
		{
			m_iAttacker = CRF_ECampaignOwner.OPFOR;
			m_iDefender = CRF_ECampaignOwner.BLUFOR;
		}
		else
		{
			Print(string.Format("%1 The battle names no attacker ('%2'), so its objective can't be run.", LOG, battle.m_sAttacker), LogLevel.ERROR);
			return false;
		}

		m_vObjective[1] = GetGame().GetWorld().GetSurfaceY(m_vObjective[0], m_vObjective[2]);
		m_iOwner = m_iDefender;
		m_vSpawnBlufor = ParsePosition(battle.m_sSpawnBlufor);
		m_vSpawnOpfor = ParsePosition(battle.m_sSpawnOpfor);

		CreateTasks();
		GetGame().GetCallqueue().CallLater(PlaceSpawns, PLACE_RETRY_MS, true);
		PlaceSpawns();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! "x|z" on the terrain, zero for anything else
	protected vector ParsePosition(string text)
	{
		array<string> parts = {};
		text.Split("|", parts, false);
		if (parts.Count() < 2)
			return vector.Zero;

		vector position = Vector(parts[0].ToFloat(), 0, parts[1].ToFloat());
		if (position == vector.Zero || !SCR_Global.IsPositionWithinTerrainBounds(position))
			return vector.Zero;

		return position;
	}

	//------------------------------------------------------------------------------------------------
	protected bool AllPlaced()
	{
		if (!m_bPlacedBlufor && m_vSpawnBlufor != vector.Zero)
			return false;

		return m_bPlacedOpfor || m_vSpawnOpfor == vector.Zero;
	}

	//------------------------------------------------------------------------------------------------
	//! Moves each side's spawn point once the Lobby has it on its list
	protected void PlaceSpawns()
	{
		if (!m_bPlacedBlufor && m_vSpawnBlufor != vector.Zero)
			m_bPlacedBlufor = PlaceSpawn(CRF_ECampaignOwner.BLUFOR, m_vSpawnBlufor, true);

		if (!m_bPlacedOpfor && m_vSpawnOpfor != vector.Zero)
			m_bPlacedOpfor = PlaceSpawn(CRF_ECampaignOwner.OPFOR, m_vSpawnOpfor, true);

		m_iPlaceTries++;
		if (AllPlaced())
		{
			GetGame().GetCallqueue().Remove(PlaceSpawns);
			m_Campaign.NotifyGameMasters(string.Format("[Campaign] The battle is set at %1, grid %2. %3", m_sName, CRF_RadioTransmissionEvents.GetGrid100(m_vObjective), StartGrids()));
			return;
		}

		if (m_iPlaceTries >= PLACE_MAX_TRIES)
		{
			GetGame().GetCallqueue().Remove(PlaceSpawns);
			Print(LOG + " A side has no spawn point to move to its start position.", LogLevel.ERROR);
			m_Campaign.NotifyGameMasters(string.Format("[Campaign] A side's spawn point could not be moved. Place it by hand. %1", StartGrids()));
		}
	}

	//------------------------------------------------------------------------------------------------
	protected string StartGrids()
	{
		string text;
		if (m_vSpawnBlufor != vector.Zero)
			text = string.Format("BLUFOR starts at grid %1.", CRF_RadioTransmissionEvents.GetGrid100(m_vSpawnBlufor));

		if (m_vSpawnOpfor != vector.Zero)
			text += string.Format(" OPFOR starts at grid %1.", CRF_RadioTransmissionEvents.GetGrid100(m_vSpawnOpfor));

		return text;
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] search look for clear ground around the spot; off for a position that was already used
	//! \return false when the side has no registered spawn point yet
	protected bool PlaceSpawn(int side, vector position, bool search)
	{
		IEntity spawnEntity = SpawnEntity(side);
		if (!spawnEntity)
			return false;

		BaseWorld world = GetGame().GetWorld();
		vector spot = position;
		spot[1] = world.GetSurfaceY(spot[0], spot[2]);
		if (search)
		{
			vector clear;
			if (SCR_WorldTools.FindEmptyTerrainPosition(clear, spot, SPAWN_SEARCH, SPAWN_CLEAR, 2))
				spot = clear;

			spot[1] = world.GetSurfaceY(spot[0], spot[2]);
		}

		// Facing the objective
		vector toObjective = m_vObjective - spot;
		toObjective[1] = 0;
		vector transform[4];
		Math3D.AnglesToMatrix(Vector(toObjective.ToYaw(), 0, 0), transform);
		transform[3] = spot;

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

		BringPlayers(side, spot);
		Print(string.Format("%1 %2 starts at %3, %4 m from %5", LOG, SideName(side), spot, Math.Round(vector.DistanceXZ(spot, m_vObjective)), m_sName), LogLevel.NORMAL);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Players who spawned before the website answered, or before a resume moved their side
	protected void BringPlayers(int side, vector spot)
	{
		COA_ForwardDeployManager deployManager = COA_ForwardDeployManager.GetInstance();
		if (!deployManager)
			return;

		array<int> playerIds = {};
		CRF_SpecialsHelper.GetAlivePlayers(m_Campaign.KeyOf(side), playerIds);
		foreach (int playerId : playerIds)
		{
			ChimeraCharacter character = ChimeraCharacter.Cast(GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId));
			if (!character || character.IsInVehicle() || vector.DistanceXZ(character.GetOrigin(), spot) < LEFT_BEHIND)
				continue;

			deployManager.CreateForwardDeployRequest(playerId, spot);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected IEntity SpawnEntity(int side)
	{
		COA_RespawnManager respawnManager = COA_RespawnManager.GetInstance();
		if (!respawnManager)
			return null;

		COA_SpawnPointData spawnData = respawnManager.FindInitalFactionSpawnpoint(m_Campaign.KeyOf(side));
		if (!spawnData)
			return null;

		return COA_EntityHelper.GetEntityFromRplId(spawnData.GetSpawnPointEntity());
	}

	//------------------------------------------------------------------------------------------------
	protected void CreateTasks()
	{
		FactionKey attackerKey = m_Campaign.KeyOf(m_iAttacker);
		FactionKey defenderKey = m_Campaign.KeyOf(m_iDefender);
		m_sTaskAttacker = CRF_ObjectiveTasks.MakeId(TASK_MODE, "Objective", attackerKey);
		m_sTaskDefender = CRF_ObjectiveTasks.MakeId(TASK_MODE, "Objective", defenderKey);

		string take = string.Format("Put at least %1 of you within %2 m and outnumber the enemy there two to one for %3 seconds.", m_iMinPlayers, Math.Round(m_fRadius), m_iSecureSeconds);
		if (m_iHoldSeconds > 0)
			take += string.Format(" Then hold it for %1 minutes, or still own it when time runs out.", m_iHoldSeconds / 60);
		else
			take += " Then still own it when time runs out.";

		string hold = string.Format("Own it when time runs out. The enemy takes it by outnumbering you two to one within %1 m for %2 seconds, and you can take it back the same way.", Math.Round(m_fRadius), m_iSecureSeconds);
		CRF_ObjectiveTasks.Create(m_sTaskAttacker, attackerKey, "Take " + m_sName, take, CRF_ObjectiveTasks.ICON_SEIZE, SCR_ETaskState.FAILED, m_vObjective);
		CRF_ObjectiveTasks.Create(m_sTaskDefender, defenderKey, "Hold " + m_sName, hold, CRF_ObjectiveTasks.ICON_DEFEND, SCR_ETaskState.COMPLETED, m_vObjective);
	}

	//===================================================================================
	// THE ROUND
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	void Start()
	{
		if (m_bRunning || m_bDecided)
			return;

		m_bRunning = true;
		m_iOwnDeadline = WorldTime() + m_iBattleMinutes * 60000;

		string upper = UpperName();
		string body = string.Format("The objective is at grid %1 and is marked on your map.", CRF_RadioTransmissionEvents.GetGrid100(m_vObjective));
		CRF_RadioTransmissionEvents.PopupToFaction(m_Campaign.KeyOf(m_iAttacker), "TAKE " + upper, body, POPUP_DURATION);
		CRF_RadioTransmissionEvents.PopupToFaction(m_Campaign.KeyOf(m_iDefender), "HOLD " + upper, body, POPUP_DURATION);
		GetGame().GetCallqueue().CallLater(Tick, TICK_MS, true);
	}

	//------------------------------------------------------------------------------------------------
	void Stop()
	{
		m_bRunning = false;
		GetGame().GetCallqueue().Remove(Tick);
		GetGame().GetCallqueue().Remove(PlaceSpawns);
	}

	//------------------------------------------------------------------------------------------------
	protected void Tick()
	{
		if (!m_bRunning || m_bDecided)
			return;

		// An admin put the safestart back on: everything waits, and the Lobby restarts its own clock
		COA_SafestartManager safestart = COA_SafestartManager.GetInstance();
		if (safestart && safestart.GetSafestartStatus())
			return;

		RestoreClock();

		m_aBlufor.Clear();
		m_aOpfor.Clear();
		CRF_SpecialsHelper.GetAlivePlayers(m_Campaign.KeyOf(CRF_ECampaignOwner.BLUFOR), m_aBlufor);
		CRF_SpecialsHelper.GetAlivePlayers(m_Campaign.KeyOf(CRF_ECampaignOwner.OPFOR), m_aOpfor);

		TickObjective();
		if (m_bDecided)
			return;

		TickElimination();
		if (m_bDecided)
			return;

		if (SecondsLeft() <= 0)
		{
			Decide(m_iOwner, string.Format("%1 owned %2 when time ran out.", m_Campaign.DisplayName(m_iOwner), m_sName));
			return;
		}

		m_iSinceStatus++;
		if (m_iSinceStatus >= STATUS_SECONDS)
			SendStatus();
	}

	//------------------------------------------------------------------------------------------------
	protected void TickObjective()
	{
		int taker = m_iAttacker;
		if (m_iOwner == m_iAttacker)
			taker = m_iDefender;

		array<int> takers = m_aOpfor;
		array<int> owners = m_aBlufor;
		if (taker == CRF_ECampaignOwner.BLUFOR)
		{
			takers = m_aBlufor;
			owners = m_aOpfor;
		}

		int takersInside = CRF_SpecialsHelper.CountPlayersWithin(takers, m_vObjective, m_fRadius);
		int ownersInside = CRF_SpecialsHelper.CountPlayersWithin(owners, m_vObjective, m_fRadius);

		// A side worn down below the minimum can still take it with everyone it has left
		int needed = Math.Max(1, Math.Min(m_iMinPlayers, takers.Count()));
		if (takersInside >= needed && takersInside >= ownersInside * 2)
		{
			m_iSecuring++;
			if (m_iSecuring >= m_iSecureSeconds)
			{
				ChangeOwner(taker);
			}
			else if (!m_bSecuringTold)
			{
				m_bSecuringTold = true;
				CRF_RadioTransmissionEvents.PopupToFaction(m_Campaign.KeyOf(taker), "SECURING " + UpperName(), string.Format("Keep outnumbering them there for %1 seconds.", m_iSecureSeconds - m_iSecuring), POPUP_DURATION);
				CRF_RadioTransmissionEvents.PopupToFaction(m_Campaign.KeyOf(m_iOwner), UpperName() + " IS FALLING", string.Format("Get people back in within %1 seconds.", m_iSecureSeconds - m_iSecuring), POPUP_DURATION);
			}
		}
		else if (m_iSecuring > 0)
		{
			m_iSecuring--;
			if (m_iSecuring == 0)
				m_bSecuringTold = false;
		}

		if (m_iOwner != m_iAttacker)
			return;

		m_iHeld++;
		if (m_iHoldSeconds <= 0)
			return;

		if (m_iHeld % STATUS_SECONDS == 0)
			CRF_ObjectiveTasks.SetProgress(m_sTaskAttacker, m_iHeld / (m_iHoldSeconds * 1.0));

		if (m_iHeld >= m_iHoldSeconds)
			Decide(m_iAttacker, string.Format("%1 took %2 and held it for %3 minutes.", m_Campaign.DisplayName(m_iAttacker), m_sName, m_iHoldSeconds / 60));
	}

	//------------------------------------------------------------------------------------------------
	protected void ChangeOwner(int side)
	{
		int loser = m_iOwner;
		m_iOwner = side;
		m_iSecuring = 0;
		m_bSecuringTold = false;
		m_iHeld = 0;
		CRF_ObjectiveTasks.SetProgress(m_sTaskAttacker, 0);

		string ours = "Hold it.";
		string theirs = "Take it back.";
		if (side == m_iAttacker && m_iHoldSeconds > 0)
		{
			ours = string.Format("Hold it for %1 minutes to win the battle.", m_iHoldSeconds / 60);
			theirs = string.Format("Take it back within %1 minutes.", m_iHoldSeconds / 60);
		}

		CRF_RadioTransmissionEvents.PopupToFaction(m_Campaign.KeyOf(side), UpperName() + " IS OURS", ours, POPUP_DURATION);
		CRF_RadioTransmissionEvents.PopupToFaction(m_Campaign.KeyOf(loser), UpperName() + " IS LOST", theirs, POPUP_DURATION);
		Print(string.Format("%1 %2 took %3", LOG, SideName(side), m_sName), LogLevel.NORMAL);
		SendStatus();
	}

	//------------------------------------------------------------------------------------------------
	//! Team tickets only: a side with none left and nobody alive can't come back
	protected void TickElimination()
	{
		if (!m_aBlufor.IsEmpty())
			m_bHadBlufor = true;

		if (!m_aOpfor.IsEmpty())
			m_bHadOpfor = true;

		// One side on its own (a test or a rehearsal) has nobody to eliminate
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		COA_RespawnManager respawnManager = COA_RespawnManager.GetInstance();
		if (!m_bHadBlufor || !m_bHadOpfor || !gamemode || !respawnManager || gamemode.m_eRespawnMode != COA_ERespawnMode.TEAM)
			return;

		if (m_aBlufor.IsEmpty() && respawnManager.GetFactionTickets("BLUFOR") == 0)
			m_iGoneBlufor++;
		else
			m_iGoneBlufor = 0;

		if (m_aOpfor.IsEmpty() && respawnManager.GetFactionTickets("OPFOR") == 0)
			m_iGoneOpfor++;
		else
			m_iGoneOpfor = 0;

		if (m_iGoneBlufor >= ELIMINATED_SECONDS)
			Decide(CRF_ECampaignOwner.OPFOR, string.Format("%1 has nobody left to fight.", m_Campaign.DisplayName(CRF_ECampaignOwner.BLUFOR)));
		else if (m_iGoneOpfor >= ELIMINATED_SECONDS)
			Decide(CRF_ECampaignOwner.BLUFOR, string.Format("%1 has nobody left to fight.", m_Campaign.DisplayName(CRF_ECampaignOwner.OPFOR)));
	}

	//------------------------------------------------------------------------------------------------
	protected void Decide(int winner, string reason)
	{
		if (m_bDecided)
			return;

		m_bDecided = true;
		GetGame().GetCallqueue().Remove(Tick);

		map<string, string> taskIds = new map<string, string>();
		taskIds.Set(m_Campaign.KeyOf(m_iAttacker), m_sTaskAttacker);
		taskIds.Set(m_Campaign.KeyOf(m_iDefender), m_sTaskDefender);
		CRF_ObjectiveTasks.Resolve(taskIds, m_Campaign.KeyOf(winner));

		m_Campaign.SetObjectiveState(m_iOwner, "Battle over: " + reason);
		m_Campaign.OnBattleDecided(winner, reason);
	}

	//------------------------------------------------------------------------------------------------
	protected void SendStatus()
	{
		m_iSinceStatus = 0;
		string text = string.Format("%1: held by %2, %3 left", m_sName, m_Campaign.DisplayName(m_iOwner), CRF_SpecialsHelper.FormatSeconds(SecondsLeft()));
		if (m_iOwner == m_iAttacker && m_iHoldSeconds > 0)
			text += string.Format(". Won in %1 if it stays theirs", CRF_SpecialsHelper.FormatSeconds(m_iHoldSeconds - m_iHeld));

		m_Campaign.SetObjectiveState(m_iOwner, text);
	}

	//===================================================================================
	// THE CLOCK
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	protected int WorldTime()
	{
		return GetGame().GetWorld().GetWorldTime();
	}

	//------------------------------------------------------------------------------------------------
	//! The Lobby's timer when this mission has a time limit and the timer is running, null otherwise
	protected COA_GameTimerManager LobbyTimer()
	{
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		COA_GameTimerManager timer = COA_GameTimerManager.GetInstance();
		if (!gamemode || !timer || gamemode.m_iTimeLimitMinutes <= 0 || timer.m_iTimeMissionEnds <= 0)
			return null;

		return timer;
	}

	//------------------------------------------------------------------------------------------------
	int SecondsLeft()
	{
		// Resumed, and the first tick hasn't put the clock back yet
		if (m_iRestoreRemaining >= 0)
			return m_iRestoreRemaining;

		int ends = m_iOwnDeadline;
		COA_GameTimerManager timer = LobbyTimer();
		if (timer)
			ends = timer.m_iTimeMissionEnds;

		return Math.Max(0, (ends - WorldTime()) / 1000);
	}

	//------------------------------------------------------------------------------------------------
	//! After a resumed restart: the clock goes back to what was left. The Lobby sends its timer out
	//! again by itself every time it updates the display.
	protected void RestoreClock()
	{
		if (m_iRestoreRemaining < 0)
			return;

		int ends = WorldTime() + m_iRestoreRemaining * 1000;
		m_iRestoreRemaining = -1;
		m_iOwnDeadline = ends;
		COA_GameTimerManager timer = LobbyTimer();
		if (timer)
			timer.m_iTimeMissionEnds = ends;
	}

	//===================================================================================
	// CHECKPOINTS
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! Fields for the checkpoint file, each with a leading comma
	string CheckpointJson()
	{
		string json = ",\"owner\":" + m_iOwner.ToString();
		json += ",\"held\":" + m_iHeld.ToString();
		json += ",\"secondsLeft\":" + SecondsLeft().ToString();
		json += ",\"spawnBlufor\":" + CRF_RallyJson.Str(SpawnText(CRF_ECampaignOwner.BLUFOR));
		json += ",\"spawnOpfor\":" + CRF_RallyJson.Str(SpawnText(CRF_ECampaignOwner.OPFOR));
		return json;
	}

	//------------------------------------------------------------------------------------------------
	//! Where the side's spawn point stands now, forward deployment included
	protected string SpawnText(int side)
	{
		IEntity spawnEntity = SpawnEntity(side);
		if (!spawnEntity)
			return "";

		vector position = spawnEntity.GetOrigin();
		int x = Math.Round(position[0]);
		int z = Math.Round(position[2]);
		return x.ToString() + "|" + z.ToString();
	}

	//------------------------------------------------------------------------------------------------
	//! Before the round goes live: back to where the battle was when the server went down
	void Restore(notnull CRF_CampaignCheckpointData data)
	{
		if (data.m_iOwner == m_iAttacker || data.m_iOwner == m_iDefender)
			m_iOwner = data.m_iOwner;

		m_iHeld = 0;
		if (m_iOwner == m_iAttacker)
			m_iHeld = data.m_iHeld;

		if (data.m_iSecondsLeft >= 0)
			m_iRestoreRemaining = Math.Max(data.m_iSecondsLeft, MIN_RESUME_SECONDS);
		else
			m_iRestoreRemaining = m_iBattleMinutes * 60;

		vector blufor = ParsePosition(data.m_sSpawnBlufor);
		if (blufor != vector.Zero)
		{
			m_vSpawnBlufor = blufor;
			m_bPlacedBlufor = PlaceSpawn(CRF_ECampaignOwner.BLUFOR, blufor, false);
		}

		vector opfor = ParsePosition(data.m_sSpawnOpfor);
		if (opfor != vector.Zero)
		{
			m_vSpawnOpfor = opfor;
			m_bPlacedOpfor = PlaceSpawn(CRF_ECampaignOwner.OPFOR, opfor, false);
		}

		m_Campaign.SetObjectiveState(m_iOwner, string.Format("%1: held by %2, %3 left when the round goes live", m_sName, m_Campaign.DisplayName(m_iOwner), CRF_SpecialsHelper.FormatSeconds(m_iRestoreRemaining)));
	}

	//===================================================================================
	// FOR THE COMPONENT
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	string GetName()
	{
		return m_sName;
	}

	//------------------------------------------------------------------------------------------------
	vector GetObjective()
	{
		return m_vObjective;
	}

	//------------------------------------------------------------------------------------------------
	int GetOwner()
	{
		return m_iOwner;
	}

	//------------------------------------------------------------------------------------------------
	//! One line for /campaign. A commander isn't told where the enemy starts.
	//! \param[in] forSide NONE for staff and game masters
	string StatusText(int forSide)
	{
		string text = string.Format("Objective: %1 at grid %2, held by %3.", m_sName, CRF_RadioTransmissionEvents.GetGrid100(m_vObjective), m_Campaign.DisplayName(m_iOwner));
		if (forSide == CRF_ECampaignOwner.NONE)
			text += " " + StartGrids();

		if (m_bRunning && !m_bDecided)
			text += string.Format(" %1 left.", CRF_SpecialsHelper.FormatSeconds(SecondsLeft()));

		return text;
	}

	//------------------------------------------------------------------------------------------------
	//! string.ToUpper() changes the string in place, so work on a copy
	protected string UpperName()
	{
		string upper = m_sName;
		upper.ToUpper();
		return upper;
	}

	//------------------------------------------------------------------------------------------------
	protected string SideName(int side)
	{
		if (side == CRF_ECampaignOwner.BLUFOR)
			return "BLUFOR";

		return "OPFOR";
	}
}
