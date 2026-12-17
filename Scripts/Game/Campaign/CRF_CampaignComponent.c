//------------------------------------------------------------------------------------------------
//! What the territory starts as when the website gives no battle
enum CRF_ECampaignFallback
{
	OFF,			//!< no territory at all - the mission plays as it would without this component
	ALL_OPFOR,		//!< the whole terrain held by OPFOR, all of it in play
	ALL_BLUFOR		//!< the whole terrain held by BLUFOR, all of it in play
}

//------------------------------------------------------------------------------------------------
//! Campaign battle (Operation Harvest Red): puts the campaign's territory grid on any CRF TvT mission.
//!  - Server, at mission start: asks coalitiongroup.net which battle this is (CRF_CampaignBattleRequest)
//!    and seeds the grid from the campaign's saved one. No answer or no battle: the fallback attribute
//!    decides, and the mission is still playable.
//!  - While the round is live, squares in the battle's play sectors change hands by where players stand
//!    (CRF_CampaignFrontline), and players deep in enemy ground are pinged (CRF_CampaignBehindLines).
//!  - Everyone sees the territory and the front on the map (CRF_CampaignFrontlineMap).
//!  - Each side's committed force comes with the battle: players are briefed on their own side's,
//!    secondary objectives go up as tasks, stratagems are run and vehicles are counted
//!    (CRF_CampaignOperations, CRF_CampaignVehicles). The game master drives it with /campaign.
//!  - With Run Battlefield on, the mission is the campaign's own: spawn points move to the battle's
//!    sector and the objective there decides the winner (CRF_CampaignBattlefield). With it off, the
//!    mission's own game mode decides, through CRF_LoggingManager as usual.
//!  - Server, when the battle is decided or the mission goes to the AAR: the result and the final grid
//!    go back to the website once (CRF_CampaignResultUpload).
//!  - The state is kept on disk while the round is live, so a crashed battle can be carried on with
//!    /campaign resume (CRF_CampaignCheckpoint).
//! Add it to the game mode entity next to the mode's own component. Contract:
//! !Docs/Scripting/CAMPAIGN_FRONTLINE_CONTRACT.md
[ComponentEditorProps(category: "Game Mode Component", description: "Campaign battle: the campaign's territory grid and front line on this mission, loaded from and reported back to coalitiongroup.net.")]
class CRF_CampaignComponentClass : SCR_BaseGameModeComponentClass {}

class CRF_CampaignComponent : SCR_BaseGameModeComponent
{
	//===================================================================================
	// EDITOR ATTRIBUTES
	//===================================================================================

	[Attribute("BLUFOR", UIWidgets.EditBox, "Faction key of the side the campaign calls BLUFOR.", category: "Campaign - Factions")]
	protected FactionKey m_sBluforKey;

	[Attribute("OPFOR", UIWidgets.EditBox, "Faction key of the side the campaign calls OPFOR.", category: "Campaign - Factions")]
	protected FactionKey m_sOpforKey;

	[Attribute("1", UIWidgets.CheckBox, "Ask coalitiongroup.net for the battle and report the result back. Off: always use the fallback, and nothing is uploaded.", category: "Campaign - Website")]
	protected bool m_bUseWebsite;

	[Attribute("1", UIWidgets.ComboBox, "What the territory starts as when the website gives no battle (unreachable, no key, or no battle scheduled).", "", ParamEnumArray.FromEnum(CRF_ECampaignFallback), category: "Campaign - Website")]
	protected CRF_ECampaignFallback m_eFallback;

	[Attribute("1", UIWidgets.CheckBox, "Set each side's respawn tickets to the number the campaign committed for this battle (team respawn mode only). Off: the mission keeps its own tickets.", category: "Campaign - Website")]
	protected bool m_bApplyTickets;

	[Attribute("", UIWidgets.Object, "What each weapon package puts in a side's supply cache at its spawn. A package left out, or with no items for a side, is handed out by the game master.", category: "Campaign - Weapon Packages")]
	protected ref array<ref CRF_CampaignPackageItems> m_aPackageItems;

	[Attribute("0", UIWidgets.CheckBox, "This mission is built for the campaign: move each side's spawn point to the battle's sector and let the objective there decide the winner. Off: the mission keeps its own spawns and its own game mode decides.", category: "Campaign - Battlefield")]
	protected bool m_bRunBattlefield;

	[Attribute("75", UIWidgets.EditBox, "Length of the battle [min], only when the mission has no Lobby time limit. With one, the Lobby's timer is the battle's clock.", params: "1 600 1", category: "Campaign - Battlefield")]
	protected int m_iBattleMinutes;

	[Attribute("15", UIWidgets.EditBox, "The attacker wins early by owning the objective this long without a break [min]. 0: only the clock decides.", params: "0 600 1", category: "Campaign - Battlefield")]
	protected int m_iHoldMinutes;

	[Attribute("60", UIWidgets.EditBox, "How long a side must outnumber the other two to one inside the objective to take it [s].", params: "1 600 1", category: "Campaign - Battlefield")]
	protected int m_iSecureSeconds;

	[Attribute("3", UIWidgets.EditBox, "Fewest players a side needs inside to take the objective. A side with fewer left alive needs all of them.", params: "1 64 1", category: "Campaign - Battlefield")]
	protected int m_iMinPlayers;

	[Attribute("100", UIWidgets.EditBox, "Fallback only: territory square size [m]. With a battle the website's grid sets it.", params: "25 1000 1", category: "Campaign - Frontline")]
	protected float m_fFallbackCellSize;

	[Attribute("30", UIWidgets.EditBox, "How long one side's players must hold a square to take it [s]. One away from their territory takes the shortest strip back to it along.", params: "1 600 1", category: "Campaign - Frontline")]
	protected float m_fCaptureTime;

	[Attribute("5", UIWidgets.EditBox, "How often player positions are checked [s].", params: "1 60 1", category: "Campaign - Frontline")]
	protected float m_fTick;

	[Attribute("10", UIWidgets.EditBox, "Changed territory is sent to players at most this often [s]. The whole map goes out each time, so don't set it low.", params: "5 120 1", category: "Campaign - Frontline")]
	protected float m_fPublishInterval;

	[Attribute("1", UIWidgets.CheckBox, "Players deep in enemy territory have their rough position pinged on the enemy's map - keeps the fighting at the front. Never used for a landing from the sea.", category: "Campaign - Behind Enemy Lines")]
	protected bool m_bBehindLines;

	[Attribute("300", UIWidgets.EditBox, "How far past their own territory players can go before they're pinged [m].", params: "0 5000 1", category: "Campaign - Behind Enemy Lines")]
	protected float m_fBehindLinesGrace;

	[Attribute("1500", UIWidgets.EditBox, "From this far past their own territory, pings come every min interval [m].", params: "0 10000 1", category: "Campaign - Behind Enemy Lines")]
	protected float m_fBehindLinesDeep;

	[Attribute("60", UIWidgets.EditBox, "Seconds between pings just past the grace distance.", params: "5 600 1", category: "Campaign - Behind Enemy Lines")]
	protected float m_fBehindLinesMaxInterval;

	[Attribute("15", UIWidgets.EditBox, "Seconds between pings at the deep distance and beyond.", params: "5 600 1", category: "Campaign - Behind Enemy Lines")]
	protected float m_fBehindLinesMinInterval;

	[Attribute("45", UIWidgets.EditBox, "How long a ping stays on the enemy's map [s].", params: "5 600 1", category: "Campaign - Behind Enemy Lines")]
	protected float m_fBehindLinesPingDuration;

	//===================================================================================
	// REPLICATED STATE
	//===================================================================================

	//! The territory as text (CRF_CampaignTerritory) - empty until the grid is seeded
	[RplProp(onRplName: "OnTerritoryReplicated")]
	protected string m_sTerritory;

	//! "Harvest Red, battle 3: Mogilevka" for the pause menu - empty without a battle
	[RplProp()]
	protected string m_sBattleLabel;

	//! The objective's name, empty when the mission runs no battlefield
	[RplProp(onRplName: "RefreshObjectiveMarker")]
	protected string m_sObjectiveName;

	[RplProp(onRplName: "RefreshObjectiveMarker")]
	protected vector m_vObjectivePosition;

	//! CRF_ECampaignOwner
	[RplProp(onRplName: "RefreshObjectiveMarker")]
	protected int m_iObjectiveOwner;

	//! "Mogilevka: held by ChDKZ, 41:15 left" for the pause menu
	[RplProp()]
	protected string m_sObjectiveStatus;

	//===================================================================================
	// RUNTIME
	//===================================================================================

	protected static const string LOG = "[CRF_Campaign]";
	protected static const int BEHIND_LINES_TICK = 5;				// [s]
	protected static const int HINT_DURATION = 8;					// [s]
	protected static const float SPOTTED_HINT_COOLDOWN_MS = 60000;	// per side
	protected static const int RESULT_DELAY_MS = 3000;				// after the AAR starts, so the winner is logged first
	protected static const string SIDE_BLUFOR = "BLUFOR";			// the Lobby's own side names (tickets, results)
	protected static const string SIDE_OPFOR = "OPFOR";
	protected static const int MARKER_TICK_MS = 5000;				// the map marker manager and the player's slot come later than the objective
	protected static const ResourceName OBJECTIVE_ICON = "{1B3B38AAA1577734}UI/Textures/Editor/EditableEntities/Waypoints/EditableEntity_Waypoint_Defend.edds";

	protected static CRF_CampaignComponent s_Instance;

	protected COA_Gamemode m_Gamemode;
	protected ref CRF_CampaignFrontline m_Frontline;			// server: the territory
	protected ref CRF_CampaignBehindLines m_BehindLines;		// server: pings players deep in enemy territory
	protected ref CRF_CampaignFrontlineMap m_FrontlineMap;		// where someone plays: the territory on the map
	protected ref CRF_CampaignTerritory m_Territory = new CRF_CampaignTerritory();	// everywhere: the last published grid
	protected bool m_bHasTerritory;
	protected int m_iTerritoryVersion;

	protected ref CRF_CampaignBattleRequest m_BattleRequest;	// server
	protected ref CRF_CampaignOperations m_Operations;			// server: briefings, secondaries, stratagems - null without a battle
	protected ref CRF_CampaignVehicles m_Vehicles;				// server: hulls fielded and lost - null without a battle
	protected ref CRF_CampaignBattlefield m_Battlefield;		// server: spawns and objective - null when the mission has its own mode
	protected ref CRF_CampaignCheckpoint m_Checkpoint;			// server: the state on disk - null without a battle
	protected ref CRF_SpecialsMarkerSet m_ObjectiveMarkers;		// where someone plays
	protected static ref array<string> s_aLocalBrief = {};		// this player's own side's briefing, a line each
	protected ref CRF_CampaignBattle m_Battle;					// server: the website's battle, null without one
	protected bool m_bBattleAnswered;
	protected bool m_bFortifyCounted;			// the campaign's Fortify budgets are in force on this mission
	protected bool m_bRoundLive;
	protected bool m_bEnded;
	protected bool m_bResultSent;
	protected string m_sSessionId;
	protected int m_iStartedAt;
	protected int m_iPlayersBlufor;
	protected int m_iPlayersOpfor;
	protected int m_iDeathsBlufor;
	protected int m_iDeathsOpfor;
	protected int m_iTicketsStartBlufor = -1;	// -1 = not counted (unlimited, or slot respawns)
	protected int m_iTicketsStartOpfor = -1;
	protected int m_iUsedBeforeBlufor;			// tickets used before a restart the battle was resumed from
	protected int m_iUsedBeforeOpfor;
	protected string m_sResumedSession;			// set by /campaign resume: the round goes on under its old id
	protected int m_iResumedStartedAt;
	protected int m_iEndedAt;
	protected bool m_bDecided;					// the objective decided the battle, before the mission ended
	protected string m_sSentWinner;
	protected float m_fNextSpottedHintBlufor;	// world time [ms] BLUFOR may next be told "enemy behind our lines"
	protected float m_fNextSpottedHintOpfor;

	//===================================================================================
	// STATIC ACCESSOR
	//===================================================================================

	void CRF_CampaignComponent(IEntityComponentSource src, IEntity ent, IEntity parent)
	{
		s_Instance = this;
	}

	void ~CRF_CampaignComponent()
	{
		if (s_Instance == this)
			s_Instance = null;
	}

	//! Null on a mission without the component
	static CRF_CampaignComponent GetInstance()
	{
		return s_Instance;
	}

	//===================================================================================
	// FOR OTHER MODES
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! Everywhere: is there a territory grid on this mission yet
	bool HasTerritory()
	{
		return m_bHasTerritory;
	}

	//------------------------------------------------------------------------------------------------
	//! Everywhere: CRF_ECampaignOwner holding the square at a world position, as last published (clients
	//! are up to the publish interval behind the server). NONE for the sea, off the grid or without a grid.
	int GetOwnerAt(vector position)
	{
		if (!m_bHasTerritory)
			return CRF_ECampaignOwner.NONE;

		return m_Territory.OwnerAtPosition(position);
	}

	//------------------------------------------------------------------------------------------------
	//! Everywhere: faction key holding the square at a world position, empty when nobody does
	FactionKey GetOwnerKeyAt(vector position)
	{
		return KeyOf(GetOwnerAt(position));
	}

	//------------------------------------------------------------------------------------------------
	//! Server: share (0-1) of a campaign sector's squares the side holds right now, -1 when unknown
	//! (no battle from the website, or the sector isn't on the grid). Not for every frame.
	//! \param[in] sectorIndex the campaign's sector index (GetBattleSectorIndex for this battle's)
	//! \param[in] side CRF_ECampaignOwner
	float GetSectorShare(int sectorIndex, int side)
	{
		if (!m_Frontline)
			return -1;

		return m_Frontline.SectorShare(sectorIndex, side);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: the sector this battle is fought over, -1 without a battle from the website
	int GetBattleSectorIndex()
	{
		if (!m_Battle)
			return -1;

		return m_Battle.m_iSectorIndex;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: the website's battle, null without one
	CRF_CampaignBattle GetBattle()
	{
		return m_Battle;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: briefings, secondary objectives and stratagems of this battle, null without one
	CRF_CampaignOperations GetOperations()
	{
		return m_Operations;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: the side this player commands by the website's roster, NONE for everyone else
	int GetCommanderSide(int playerId)
	{
		if (!m_Operations)
			return CRF_ECampaignOwner.NONE;

		return m_Operations.GetRoster().CommanderSide(playerId);
	}

	//------------------------------------------------------------------------------------------------
	//! The items one weapon package gives a side on this mission; empty when none are set
	void GetPackageItems(string key, int side, notnull array<ResourceName> items)
	{
		if (!m_aPackageItems)
			return;

		foreach (CRF_CampaignPackageItems config : m_aPackageItems)
		{
			if (!config || config.m_sKey != key)
				continue;

			array<ResourceName> list = config.m_aOpforItems;
			if (side == CRF_ECampaignOwner.BLUFOR)
				list = config.m_aBluforItems;

			if (list)
				items.InsertAll(list);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Server: a hint for everyone who has the Game Master editor open, and a line in the admin log
	void NotifyGameMasters(string message)
	{
		Print(string.Format("%1 %2", LOG, message), LogLevel.NORMAL);

		COA_RplBroadcastManager broadcast = COA_RplBroadcastManager.GetInstance();
		if (!broadcast)
			return;

		broadcast.LogAdminAction(message, -1, false, COA_EAdminLogLevel.Medium);

		SCR_EditorManagerCore core = SCR_EditorManagerCore.Cast(SCR_EditorManagerCore.GetInstance(SCR_EditorManagerCore));
		if (!core)
			return;

		array<int> playerIds = {};
		GetGame().GetPlayerManager().GetPlayers(playerIds);
		foreach (int playerId : playerIds)
		{
			SCR_EditorManagerEntity editorManager = core.GetEditorManager(playerId);
			if (editorManager && editorManager.IsOpened() && !editorManager.IsLimited())
				broadcast.SendHint(message, playerId);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Everywhere: what players call the side ("ChDKZ")
	string DisplayName(int side)
	{
		if (side == CRF_ECampaignOwner.NONE)
			return "nobody";

		return CRF_SpecialsHelper.GetFactionName(KeyOf(side));
	}

	//------------------------------------------------------------------------------------------------
	//! CRF_ECampaignOwner of a faction key on this mission
	int GetSideOfKey(FactionKey factionKey)
	{
		return CRF_CampaignTerritory.OwnerOfKey(factionKey, m_sBluforKey, m_sOpforKey);
	}

	//------------------------------------------------------------------------------------------------
	FactionKey KeyOf(int side)
	{
		if (side == CRF_ECampaignOwner.BLUFOR)
			return m_sBluforKey;

		if (side == CRF_ECampaignOwner.OPFOR)
			return m_sOpforKey;

		return "";
	}

	//===================================================================================
	// LIFECYCLE
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		if (!GetGame().InPlayMode())
			return;

		// Wherever someone plays: the territory on the map
		if (!System.IsConsoleApp())
		{
			m_FrontlineMap = new CRF_CampaignFrontlineMap(m_sBluforKey, m_sOpforKey);
			if (!m_sTerritory.IsEmpty())
				OnTerritoryReplicated();

			// Joining a running mission: the territory may have arrived before this component was ready for it
			GetGame().GetCallqueue().CallLater(CatchUpTerritory, 3000, false);

			m_ObjectiveMarkers = new CRF_SpecialsMarkerSet();
			GetGame().GetCallqueue().CallLater(RefreshObjectiveMarker, MARKER_TICK_MS, true);
		}

		if (!Replication.IsServer())
			return;

		m_Frontline = new CRF_CampaignFrontline(this, m_sBluforKey, m_sOpforKey, m_fCaptureTime, m_fTick, m_fPublishInterval);

		// A moment later: the REST API and the Lobby managers aren't all there this early
		GetGame().GetCallqueue().CallLater(RequestBattle, 1000, false);

		// Polled: the Lobby managers may not exist yet, and a mission without safestart goes live on
		// the gamemode state instead
		GetGame().GetCallqueue().CallLater(WaitForRoundLive, 1000, true);
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		if (GetGame() && GetGame().GetCallqueue())
		{
			GetGame().GetCallqueue().Remove(CatchUpTerritory);
			GetGame().GetCallqueue().Remove(RequestBattle);
			GetGame().GetCallqueue().Remove(WaitForRoundLive);
			GetGame().GetCallqueue().Remove(SendResult);
			GetGame().GetCallqueue().Remove(ResendIfOverruled);
			GetGame().GetCallqueue().Remove(RefreshObjectiveMarker);
		}

		if (m_Gamemode && m_Gamemode.GetOnStateChanged())
			m_Gamemode.GetOnStateChanged().Remove(OnGamemodeStateChanged);

		m_BattleRequest = null;
		m_Checkpoint = null;
		m_Battlefield = null;
		m_Operations = null;
		m_Vehicles = null;
		m_ObjectiveMarkers = null;
		s_aLocalBrief.Clear();
		m_BehindLines = null;
		m_Frontline = null;
		m_FrontlineMap = null;

		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	//! The mission is over some way that skipped the AAR state: still report it
	override void OnGameModeEnd(SCR_GameModeEndData data)
	{
		super.OnGameModeEnd(data);

		if (!Replication.IsServer() || !m_bRoundLive)
			return;

		EndRound();
		GetGame().GetCallqueue().Remove(SendResult);
		SendResult();
		if (m_bDecided)
			ResendIfOverruled();
	}

	//------------------------------------------------------------------------------------------------
	//! Server: casualties per side while the round is live, for the result
	override protected void OnPlayerKilled(notnull SCR_InstigatorContextData instigatorContextData)
	{
		super.OnPlayerKilled(instigatorContextData);

		if (!Replication.IsServer() || !m_bRoundLive || m_bEnded)
			return;

		SCR_ChimeraCharacter victim = SCR_ChimeraCharacter.Cast(instigatorContextData.GetVictimEntity());
		if (!victim)
			return;

		int side = CRF_CampaignTerritory.OwnerOf(victim.GetFaction(), m_sBluforKey, m_sOpforKey);
		if (side == CRF_ECampaignOwner.BLUFOR)
			m_iDeathsBlufor++;
		else if (side == CRF_ECampaignOwner.OPFOR)
			m_iDeathsOpfor++;
	}

	//------------------------------------------------------------------------------------------------
	//! Pause menu mission info: which campaign battle this is
	override void CRF_AppendMissionInfo(notnull array<string> lines)
	{
		if (!m_sBattleLabel.IsEmpty())
			lines.Insert(m_sBattleLabel);

		if (!m_sObjectiveStatus.IsEmpty())
			lines.Insert(m_sObjectiveStatus);

		foreach (string line : s_aLocalBrief)
			lines.Insert(line);
	}

	//------------------------------------------------------------------------------------------------
	//! This player's machine (SCR_PlayerController, from the server): their own side's briefing as
	//! lines joined by newlines. Empty clears it.
	static void SetLocalBrief(string brief)
	{
		s_aLocalBrief.Clear();
		if (brief.IsEmpty())
			return;

		brief.Split("\n", s_aLocalBrief, true);

		SCR_PopUpNotification notification = SCR_PopUpNotification.GetInstance();
		if (notification)
			notification.PopupMsg("CAMPAIGN BRIEFING", 8, "Your side's force and your element's assignments are in the pause menu's mission info.");
	}

	//===================================================================================
	// SERVER - THE BATTLE FROM THE WEBSITE
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	protected void RequestBattle()
	{
		if (!m_bUseWebsite)
		{
			OnBattleAnswer(null);
			return;
		}

		m_BattleRequest = new CRF_CampaignBattleRequest(this);
		m_BattleRequest.Start();
	}

	//------------------------------------------------------------------------------------------------
	//! Server (CRF_CampaignBattleRequest): the website's answer.
	//! \param[in] battle null = the website couldn't be asked; m_bActive false = it has no battle for us
	void OnBattleAnswer(CRF_CampaignBattle battle)
	{
		if (m_bBattleAnswered)
			return;

		m_bBattleAnswered = true;

		bool seeded;
		if (battle && battle.m_bActive)
		{
			seeded = m_Frontline.Seed(battle.m_sTerritory, battle.m_sSectorRuns, battle.m_aPlaySectors);
			if (seeded)
			{
				m_Battle = battle;
				m_sBattleLabel = BattleLabel(battle);
				Replication.BumpMe();
				ApplyTickets(battle);
				ApplyFortifyBudgets(battle);
				Print(string.Format("%1 %2 battle %3: %4 (sector %5, %6 attacking, mode %7)", LOG, battle.m_sCampaign, battle.m_iBattle, battle.m_sSectorName, battle.m_iSectorIndex, battle.m_sAttacker, battle.m_sMode), LogLevel.NORMAL);
				Print(string.Format("%1 BLUFOR force: %2", LOG, battle.m_sForceBlufor), LogLevel.NORMAL);
				Print(string.Format("%1 OPFOR force: %2", LOG, battle.m_sForceOpfor), LogLevel.NORMAL);

				// Before the operations: the supply caches go up beside the spawn points a few seconds later
				StartBattlefield(battle);

				m_Operations = new CRF_CampaignOperations(this, battle);
				m_Operations.Start();
				m_Vehicles = new CRF_CampaignVehicles(this, m_Operations.GetForce(CRF_ECampaignOwner.BLUFOR), m_Operations.GetForce(CRF_ECampaignOwner.OPFOR));
				m_Vehicles.Start();

				m_Checkpoint = new CRF_CampaignCheckpoint(this);
				m_Checkpoint.Look(battle);
			}
			else
			{
				Print(LOG + " The website's battle has no readable territory - using the fallback, and no result will be uploaded.", LogLevel.ERROR);
			}
		}
		else if (battle)
		{
			if (battle.m_sReason.IsEmpty())
				Print(LOG + " The website has no battle for this server right now - using the fallback.", LogLevel.NORMAL);
			else
				Print(string.Format("%1 No battle for this mission (%2) - using the fallback.", LOG, battle.m_sReason), LogLevel.NORMAL);
		}

		if (!seeded)
			SeedFallback();

		// The answer came after the round went live
		if (m_bRoundLive && !m_bEnded)
		{
			StartRound();
		}
	}

	//------------------------------------------------------------------------------------------------
	//! The campaign's own mission: the battle goes to its sector
	protected void StartBattlefield(notnull CRF_CampaignBattle battle)
	{
		if (!m_bRunBattlefield)
			return;

		m_Battlefield = new CRF_CampaignBattlefield(this, m_iBattleMinutes, m_iHoldMinutes, m_iSecureSeconds, m_iMinPlayers);
		if (!m_Battlefield.Prepare(battle))
		{
			m_Battlefield = null;
			NotifyGameMasters("[Campaign] The website gave no objective for this battle. Place both spawns by hand and choose the winner when you end the mission.");
			return;
		}

		m_sObjectiveName = m_Battlefield.GetName();
		m_vObjectivePosition = m_Battlefield.GetObjective();
		SetObjectiveState(m_Battlefield.GetOwner(), string.Format("Objective: %1, held by %2", m_sObjectiveName, DisplayName(m_Battlefield.GetOwner())));
	}

	//------------------------------------------------------------------------------------------------
	protected void SeedFallback()
	{
		if (m_eFallback == CRF_ECampaignFallback.ALL_OPFOR)
			m_Frontline.SeedWholeTerrain(CRF_ECampaignOwner.OPFOR, m_fFallbackCellSize);
		else if (m_eFallback == CRF_ECampaignFallback.ALL_BLUFOR)
			m_Frontline.SeedWholeTerrain(CRF_ECampaignOwner.BLUFOR, m_fFallbackCellSize);
		else
			Print(LOG + " No battle and the fallback is off: no territory on this mission.", LogLevel.NORMAL);
	}

	//------------------------------------------------------------------------------------------------
	protected string BattleLabel(notnull CRF_CampaignBattle battle)
	{
		string label = string.Format("Campaign battle %1: %2", battle.m_iBattle, battle.m_sSectorName);
		if (battle.m_sAttacker == SIDE_BLUFOR || battle.m_sAttacker == SIDE_OPFOR)
			label += string.Format(" (%1 attacking)", battle.m_sAttacker);

		return label;
	}

	//------------------------------------------------------------------------------------------------
	//! The tickets each side committed in the campaign replace the mission's own (team respawns only)
	protected void ApplyTickets(notnull CRF_CampaignBattle battle)
	{
		if (!m_bApplyTickets)
			return;

		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		COA_RespawnManager respawnManager = COA_RespawnManager.GetInstance();
		if (!gamemode || !respawnManager || gamemode.m_eRespawnMode != COA_ERespawnMode.TEAM)
		{
			Print(LOG + " Campaign tickets not applied: this mission doesn't use team respawn tickets.", LogLevel.WARNING);
			return;
		}

		SetTickets(respawnManager, SIDE_BLUFOR, battle.m_iTicketsBlufor);
		SetTickets(respawnManager, SIDE_OPFOR, battle.m_iTicketsOpfor);
	}

	//------------------------------------------------------------------------------------------------
	//! The Fortify points each side reserved in the campaign replace the budgets on the mission's
	//! CRF_FortifyManagerComponent. A resumed battle gets the whole budget again: what was built before
	//! the crash is gone.
	protected void ApplyFortifyBudgets(notnull CRF_CampaignBattle battle)
	{
		SetFortifyBudget(CRF_ECampaignOwner.BLUFOR, battle.m_iFortifyBlufor);
		SetFortifyBudget(CRF_ECampaignOwner.OPFOR, battle.m_iFortifyOpfor);
	}

	//------------------------------------------------------------------------------------------------
	protected void SetFortifyBudget(int side, int points)
	{
		if (points < 0)
			return;

		CRF_FortifyManagerComponent fortifyManager = CRF_FortifyManagerComponent.GetInstance();
		if (fortifyManager && fortifyManager.SetSideBudget(KeyOf(side), points))
		{
			m_bFortifyCounted = true;
			Print(string.Format("%1 %2 fortify budget set to %3 points", LOG, KeyOf(side), points), LogLevel.NORMAL);
			return;
		}

		if (points > 0)
			NotifyGameMasters(string.Format("[Campaign] %1 reserved %2 fortify points, and this mission has no Fortify budget for that side. Build their fortifications for them.", DisplayName(side), points));
	}

	//------------------------------------------------------------------------------------------------
	protected int FortifyPointsUsed(int side)
	{
		CRF_FortifyManagerComponent fortifyManager = CRF_FortifyManagerComponent.GetInstance();
		if (!fortifyManager)
			return 0;

		return Math.Max(0, fortifyManager.GetPointsSpent(KeyOf(side)));
	}

	//------------------------------------------------------------------------------------------------
	protected void SetTickets(notnull COA_RespawnManager respawnManager, string side, int wanted)
	{
		if (wanted < 0)
			return;

		// Forced: this runs during the briefing, when tickets are otherwise frozen
		int current = respawnManager.GetFactionTickets(side);
		respawnManager.AddTicket(side, wanted - current, true);
		Print(string.Format("%1 %2 respawn tickets set to %3 (the mission had %4)", LOG, side, wanted, current), LogLevel.NORMAL);
	}

	//===================================================================================
	// SERVER - THE ROUND
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	protected void WaitForRoundLive()
	{
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		if (!gamemode)
			return;

		COA_SafestartManager safestart = COA_SafestartManager.GetInstance();
		if (safestart)
		{
			if (!safestart.IsRoundLive())
				return;
		}
		else if (gamemode.m_GamemodeState != COA_EGamemodeState.GAME)
		{
			return;
		}

		GetGame().GetCallqueue().Remove(WaitForRoundLive);
		m_Gamemode = gamemode;
		m_Gamemode.GetOnStateChanged().Insert(OnGamemodeStateChanged);

		m_bRoundLive = true;
		m_iStartedAt = System.GetUnixTime();
		m_sSessionId = BuildSessionId();

		// Counted up from the interrupted round's numbers when one was resumed
		int playersBeforeBlufor = m_iPlayersBlufor;
		int playersBeforeOpfor = m_iPlayersOpfor;
		CountPlayers();
		if (!m_sResumedSession.IsEmpty())
		{
			m_sSessionId = m_sResumedSession;
			m_iStartedAt = m_iResumedStartedAt;
			m_iPlayersBlufor = Math.Max(m_iPlayersBlufor, playersBeforeBlufor);
			m_iPlayersOpfor = Math.Max(m_iPlayersOpfor, playersBeforeOpfor);
		}

		SnapshotTickets();
		Print(string.Format("%1 Round live - battle session %2", LOG, m_sSessionId), LogLevel.NORMAL);
		StartRound();
	}

	//------------------------------------------------------------------------------------------------
	//! Round live and the battle known, in whichever order they came
	protected void StartRound()
	{
		StartFrontline();
		if (m_Operations)
			m_Operations.OnRoundLive();

		if (m_Battlefield)
			m_Battlefield.Start();

		// Without a website answer yet there is nothing to save: OnBattleAnswer comes back here
		if (m_Checkpoint)
			m_Checkpoint.Start();
	}

	//------------------------------------------------------------------------------------------------
	protected void StartFrontline()
	{
		if (!m_Frontline || !m_Frontline.IsSeeded())
			return;

		m_Frontline.Start();

		// A landing from the sea has no lines to be behind - everyone ashore would be pinged
		bool fromSea;
		if (m_Battle)
			fromSea = m_Battle.m_bFromSea;

		if (m_bBehindLines && !fromSea && !m_BehindLines)
		{
			m_BehindLines = new CRF_CampaignBehindLines(this, m_sBluforKey, m_sOpforKey, m_fBehindLinesGrace, m_fBehindLinesDeep, m_fBehindLinesMaxInterval, m_fBehindLinesMinInterval, BEHIND_LINES_TICK);
			m_BehindLines.Start();
		}
	}

	//------------------------------------------------------------------------------------------------
	//! The mission left the game state (it ended on its own, or an admin ended it)
	protected void OnGamemodeStateChanged()
	{
		if (!m_Gamemode || m_Gamemode.m_GamemodeState == COA_EGamemodeState.GAME)
			return;

		if (m_bDecided)
		{
			GetGame().GetCallqueue().Remove(ResendIfOverruled);
			GetGame().GetCallqueue().CallLater(ResendIfOverruled, RESULT_DELAY_MS, false);
			return;
		}

		if (!m_bRoundLive || m_bEnded)
			return;

		EndRound();

		// The winner is logged just before the state changes; a moment's grace costs nothing
		GetGame().GetCallqueue().CallLater(SendResult, RESULT_DELAY_MS, false);
	}

	//------------------------------------------------------------------------------------------------
	//! Squares stop changing hands; the grid is final
	protected void EndRound()
	{
		if (m_bEnded)
			return;

		m_bEnded = true;
		m_iEndedAt = System.GetUnixTime();
		if (m_Battlefield)
			m_Battlefield.Stop();

		if (m_Operations)
			m_Operations.OnRoundEnded();

		if (m_Vehicles)
			m_Vehicles.Stop();

		if (m_BehindLines)
			m_BehindLines.Stop();

		if (m_Frontline)
			m_Frontline.Stop();
	}

	//------------------------------------------------------------------------------------------------
	//! Server (CRF_CampaignBattlefield): the objective decided the battle. The ground and the losses are
	//! final and the result goes out now. The mission itself goes on until an admin ends it.
	void OnBattleDecided(int winner, string reason)
	{
		if (m_bEnded)
			return;

		m_bDecided = true;
		string winnerSide = SIDE_OPFOR;
		if (winner == CRF_ECampaignOwner.BLUFOR)
			winnerSide = SIDE_BLUFOR;

		Print(string.Format("%1 Battle decided, %2 wins: %3", LOG, winnerSide, reason), LogLevel.NORMAL);

		// The log line is comma separated
		string method = reason;
		method.Replace(",", "");
		CRF_LoggingManager loggingManager = CRF_LoggingManager.GetInstance();
		if (loggingManager)
			loggingManager.SetWinningFaction(winnerSide, method);

		EndRound();
		SendResult();
		AnnounceResult(winner, reason);
		NotifyGameMasters(string.Format("[Campaign] The battle is decided. %1 The ground, tickets and losses are final and the result is on its way to the website. End the mission when you are ready.", reason));
	}

	//------------------------------------------------------------------------------------------------
	protected void AnnounceResult(int winner, string reason)
	{
		string neutralTitle = "Winner: " + DisplayName(winner);
		array<int> playerIds = {};
		GetGame().GetPlayerManager().GetPlayers(playerIds);
		foreach (int playerId : playerIds)
		{
			int side = GetSideOfKey(CRF_RadioTransmissionEvents.GetPlayerFactionKey(playerId));
			string title = neutralTitle;
			if (side == winner)
				title = "VICTORY";
			else if (side != CRF_ECampaignOwner.NONE)
				title = "DEFEAT";

			CRF_RadioTransmissionEvents.PopupToPlayer(playerId, title, reason, 12);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! The mission ended after the objective had decided it. An admin who picked another winner is right:
	//! the report goes out again, and the website replaces the first one by its session id.
	protected void ResendIfOverruled()
	{
		CRF_LoggingManager loggingManager = CRF_LoggingManager.GetInstance();
		if (!m_bResultSent || !loggingManager || !loggingManager.IsWinnerDetermined())
			return;

		if (loggingManager.GetWinningFaction() == m_sSentWinner)
			return;

		Print(string.Format("%1 The winner was changed from %2 to %3 when the mission ended - sending the result again", LOG, m_sSentWinner, loggingManager.GetWinningFaction()), LogLevel.NORMAL);
		m_bResultSent = false;
		SendResult();
	}

	//------------------------------------------------------------------------------------------------
	//! <scenario GUID>_<startedAt>_<4 random hex digits>, as the rally results build theirs
	protected string BuildSessionId()
	{
		string scenario;
		MissionHeader header = GetGame().GetMissionHeader();
		if (header)
			scenario = header.GetHeaderResourceName();

		string scenarioGuid = "local";
		int guidEnd = scenario.IndexOf("}");
		if (scenario.StartsWith("{") && guidEnd > 1)
			scenarioGuid = scenario.Substring(1, guidEnd - 1);

		int randomValue = Math.RandomInt(0, 65536);
		string random = randomValue.ToString(4, true);
		random.ToLower();
		return scenarioGuid + "_" + m_iStartedAt.ToString() + "_" + random;
	}

	//------------------------------------------------------------------------------------------------
	//! Players slotted on each side when the round goes live
	protected void CountPlayers()
	{
		m_iPlayersBlufor = 0;
		m_iPlayersOpfor = 0;
		array<int> playerIds = {};
		GetGame().GetPlayerManager().GetPlayers(playerIds);
		foreach (int playerId : playerIds)
		{
			int side = GetSideOfKey(CRF_RadioTransmissionEvents.GetPlayerFactionKey(playerId));
			if (side == CRF_ECampaignOwner.BLUFOR)
				m_iPlayersBlufor++;
			else if (side == CRF_ECampaignOwner.OPFOR)
				m_iPlayersOpfor++;
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Each side's respawn tickets as the round goes live, to tell how many it used. Not counted when
	//! they're unlimited (-1) or the mission gives respawns per slot.
	protected void SnapshotTickets()
	{
		m_iTicketsStartBlufor = -1;
		m_iTicketsStartOpfor = -1;
		COA_RespawnManager respawnManager = COA_RespawnManager.GetInstance();
		if (!respawnManager || !m_Gamemode || m_Gamemode.m_eRespawnMode != COA_ERespawnMode.TEAM)
			return;

		m_iTicketsStartBlufor = respawnManager.GetFactionTickets(SIDE_BLUFOR);
		m_iTicketsStartOpfor = respawnManager.GetFactionTickets(SIDE_OPFOR);
	}

	//------------------------------------------------------------------------------------------------
	//! Tickets a side used since the round went live, -1 when they weren't counted
	//! \param[in] before used before a restart the battle was resumed from
	protected int TicketsUsed(string side, int atStart, int before)
	{
		COA_RespawnManager respawnManager = COA_RespawnManager.GetInstance();
		if (atStart < 0 || !respawnManager)
			return -1;

		int remaining = respawnManager.GetFactionTickets(side);
		if (remaining < 0)
			return -1;

		return before + Math.Max(0, atStart - remaining);
	}

	//===================================================================================
	// SERVER - THE RESULT
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! Once per round: the result and the final grid to the website. Only for a battle the website gave us.
	protected void SendResult()
	{
		if (m_bResultSent)
			return;

		m_bResultSent = true;
		if (m_Checkpoint)
			m_Checkpoint.Finish();

		if (!m_bUseWebsite || !m_Battle || !m_Frontline)
		{
			Print(LOG + " No campaign battle on this round - nothing to upload.", LogLevel.NORMAL);
			return;
		}

		CRF_CampaignResultUpload.Send(m_sSessionId, BuildResultJson(false));
		CRF_LoggingManager loggingManager = CRF_LoggingManager.GetInstance();
		if (loggingManager && loggingManager.IsWinnerDetermined())
			m_sSentWinner = loggingManager.GetWinningFaction();
	}

	//------------------------------------------------------------------------------------------------
	//! Server (CRF_CampaignCheckpoint): how the round stands, in case the server never gets to the end
	void SendPartialResult()
	{
		if (!m_bUseWebsite || !m_Battle || !m_Frontline || !m_bRoundLive || m_bEnded)
			return;

		CRF_CampaignResultUpload.Send(m_sSessionId, BuildResultJson(true), true);
	}

	//------------------------------------------------------------------------------------------------
	//! Contract v2. Written by hand like the rally session: optional fields are left out, not sent as null.
	//! \param[in] partial the round is still being played
	protected string BuildResultJson(bool partial)
	{
		string winner;
		string endReason;
		CRF_LoggingManager loggingManager = CRF_LoggingManager.GetInstance();
		if (!partial && loggingManager && loggingManager.IsWinnerDetermined())
		{
			winner = loggingManager.GetWinningFaction();
			endReason = loggingManager.GetWinnerMethod();
		}

		int endedAt = m_iEndedAt;
		if (endedAt == 0)
			endedAt = System.GetUnixTime();

		string json = "{\"v\":2";
		if (partial)
			json += ",\"partial\":true";

		json += ",\"sessionId\":" + CRF_RallyJson.Str(m_sSessionId);
		json += ",\"campaign\":" + CRF_RallyJson.Str(m_Battle.m_sCampaign);
		json += ",\"battle\":" + m_Battle.m_iBattle.ToString();
		json += ",\"sectorIndex\":" + m_Battle.m_iSectorIndex.ToString();
		json += ",\"winner\":" + CRF_RallyJson.Str(winner);
		json += ",\"endReason\":" + CRF_RallyJson.Str(endReason);
		json += ",\"territory\":" + CRF_RallyJson.Str(m_Frontline.Encode());

		int usedBlufor = TicketsUsed(SIDE_BLUFOR, m_iTicketsStartBlufor, m_iUsedBeforeBlufor);
		if (usedBlufor >= 0)
			json += ",\"ticketsUsedBlufor\":" + usedBlufor.ToString();

		int usedOpfor = TicketsUsed(SIDE_OPFOR, m_iTicketsStartOpfor, m_iUsedBeforeOpfor);
		if (usedOpfor >= 0)
			json += ",\"ticketsUsedOpfor\":" + usedOpfor.ToString();

		json += ",\"playersBlufor\":" + m_iPlayersBlufor.ToString();
		json += ",\"playersOpfor\":" + m_iPlayersOpfor.ToString();
		json += ",\"deathsBlufor\":" + m_iDeathsBlufor.ToString();
		json += ",\"deathsOpfor\":" + m_iDeathsOpfor.ToString();

		float shareBlufor = m_Frontline.SectorShare(m_Battle.m_iSectorIndex, CRF_ECampaignOwner.BLUFOR);
		float shareOpfor = m_Frontline.SectorShare(m_Battle.m_iSectorIndex, CRF_ECampaignOwner.OPFOR);
		if (shareBlufor >= 0 && shareOpfor >= 0)
		{
			json += ",\"sectorShareBlufor\":" + CRF_RallyJson.Number(shareBlufor);
			json += ",\"sectorShareOpfor\":" + CRF_RallyJson.Number(shareOpfor);
		}

		// v2: what the game counted itself. The game master can correct each on the website.
		if (m_Vehicles)
		{
			json += ",\"hullsFielded\":" + m_Vehicles.FieldedJson();
			json += ",\"hullsLost\":" + m_Vehicles.LostJson();
		}

		if (m_Operations)
		{
			json += ",\"secondaries\":" + m_Operations.SecondariesJson();
			json += ",\"stratagemsUsed\":" + m_Operations.StratagemsUsedJson();
		}

		if (m_bFortifyCounted)
			json += ",\"fortifyUsed\":{\"BLUFOR\":" + FortifyPointsUsed(CRF_ECampaignOwner.BLUFOR).ToString() + ",\"OPFOR\":" + FortifyPointsUsed(CRF_ECampaignOwner.OPFOR).ToString() + "}";

		json += ",\"startedAt\":" + m_iStartedAt.ToString();
		json += ",\"endedAt\":" + endedAt.ToString();
		json += ",\"mission\":" + CRF_RallyJson.Str(GetGame().GetMissionName());
		return json + "}";
	}

	//===================================================================================
	// SERVER - CHECKPOINTS
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! Server (CRF_CampaignCheckpoint): the battle as it stands, each field with a leading comma
	string CheckpointJson()
	{
		string json = ",\"sessionId\":" + CRF_RallyJson.Str(m_sSessionId);
		if (!m_Battle || !m_Frontline)
			return json;

		json += ",\"campaign\":" + CRF_RallyJson.Str(m_Battle.m_sCampaign);
		json += ",\"battle\":" + m_Battle.m_iBattle.ToString();
		json += ",\"startedAt\":" + m_iStartedAt.ToString();
		json += ",\"territory\":" + CRF_RallyJson.Str(m_Frontline.Encode());

		int usedBlufor = TicketsUsed(SIDE_BLUFOR, m_iTicketsStartBlufor, m_iUsedBeforeBlufor);
		int usedOpfor = TicketsUsed(SIDE_OPFOR, m_iTicketsStartOpfor, m_iUsedBeforeOpfor);
		COA_RespawnManager respawnManager = COA_RespawnManager.GetInstance();
		if (respawnManager && usedBlufor >= 0)
			json += ",\"ticketsBlufor\":" + respawnManager.GetFactionTickets(SIDE_BLUFOR).ToString() + ",\"usedBlufor\":" + usedBlufor.ToString();

		if (respawnManager && usedOpfor >= 0)
			json += ",\"ticketsOpfor\":" + respawnManager.GetFactionTickets(SIDE_OPFOR).ToString() + ",\"usedOpfor\":" + usedOpfor.ToString();

		json += ",\"deathsBlufor\":" + m_iDeathsBlufor.ToString();
		json += ",\"deathsOpfor\":" + m_iDeathsOpfor.ToString();
		json += ",\"playersBlufor\":" + m_iPlayersBlufor.ToString();
		json += ",\"playersOpfor\":" + m_iPlayersOpfor.ToString();

		if (m_Vehicles)
		{
			json += ",\"lostBlufor\":" + m_Vehicles.LostListJson(CRF_ECampaignOwner.BLUFOR);
			json += ",\"lostOpfor\":" + m_Vehicles.LostListJson(CRF_ECampaignOwner.OPFOR);
		}

		if (m_Operations)
			json += m_Operations.CheckpointJson();

		if (m_Battlefield)
			json += m_Battlefield.CheckpointJson();

		return json;
	}

	//------------------------------------------------------------------------------------------------
	//! Game master, before the round is live: back to the interrupted round's last checkpoint
	//! \param[out] acted false when there was nothing to resume
	protected string Resume(out bool acted)
	{
		acted = false;
		if (m_bRoundLive)
			return "The round is already live. A battle can only be resumed before that.";

		if (!m_Checkpoint)
			return "There is no interrupted round of this battle to resume.";

		CRF_CampaignCheckpointData data = m_Checkpoint.Take();
		if (!data)
			return "There is no interrupted round of this battle to resume.";

		acted = true;
		m_sResumedSession = data.m_sSessionId;
		m_iResumedStartedAt = data.m_iStartedAt;
		m_iDeathsBlufor = data.m_iDeathsBlufor;
		m_iDeathsOpfor = data.m_iDeathsOpfor;
		m_iPlayersBlufor = data.m_iPlayersBlufor;
		m_iPlayersOpfor = data.m_iPlayersOpfor;
		m_iUsedBeforeBlufor = Math.Max(0, data.m_iUsedBlufor);
		m_iUsedBeforeOpfor = Math.Max(0, data.m_iUsedOpfor);

		string problems;
		if (!m_Frontline.Restore(data.m_sTerritory))
			problems += " The ground could not be read, so it starts as the campaign has it.";

		COA_RespawnManager respawnManager = COA_RespawnManager.GetInstance();
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		if (respawnManager && gamemode && gamemode.m_eRespawnMode == COA_ERespawnMode.TEAM)
		{
			SetTickets(respawnManager, SIDE_BLUFOR, data.m_iTicketsBlufor);
			SetTickets(respawnManager, SIDE_OPFOR, data.m_iTicketsOpfor);
		}

		// The battlefield first: it puts the spawn points back, and the supply caches go beside them
		if (m_Battlefield)
			m_Battlefield.Restore(data);

		if (m_Operations)
			m_Operations.Restore(data);

		if (m_Vehicles)
		{
			m_Vehicles.RestoreLosses(CRF_ECampaignOwner.BLUFOR, data.m_aLostBlufor);
			m_Vehicles.RestoreLosses(CRF_ECampaignOwner.OPFOR, data.m_aLostOpfor);
		}

		int played = (data.m_iSavedAt - data.m_iStartedAt) / 60;
		Print(string.Format("%1 Battle %2 resumed from its checkpoint, %3 minutes in (session %4)", LOG, data.m_iBattle, played, data.m_sSessionId), LogLevel.NORMAL);
		return string.Format("The battle is back where it was %1 minutes in: ground, tickets, losses, stratagems and clock.%2 Place the vehicles that were still alive, then go live.", played, problems);
	}

	//===================================================================================
	// GAME MASTER (/campaign)
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! Server (COA_PlayerRplToAuthorityManager, after it checked the caller): one /campaign command.
	//! \param[in] data everything typed after "/campaign"
	//! \param[out] acted true when the command changed something, for the admin log
	//! \param[in] commanderSide NONE for staff and game masters. A side: the caller is that side's
	//!            rostered commander, sees only their own side and names no side in the command.
	//! \return what to tell the caller
	string HandleGmCommand(string data, out bool acted, int commanderSide = CRF_ECampaignOwner.NONE)
	{
		acted = false;
		if (!m_Operations || !m_Battle)
			return "No campaign battle is loaded on this mission.";

		array<string> words = {};
		data.Split(" ", words, true);
		string verb;
		if (!words.IsEmpty())
		{
			verb = words[0];
			verb.ToLower();
		}

		bool commander = commanderSide != CRF_ECampaignOwner.NONE;
		if (verb.IsEmpty() || verb == "status")
		{
			string head = m_sBattleLabel;
			if (m_Battlefield)
				head += "\n" + m_Battlefield.StatusText(commanderSide);

			if (!commander && m_Checkpoint && !m_Checkpoint.PendingText().IsEmpty())
				head += "\n" + m_Checkpoint.PendingText();

			if (commander)
				return string.Format("%1\n\n%2\n\nYour commands: /campaign reserve, /campaign fire <east> <north>, /campaign forward <east> <north>, /campaign weather <time> <state>", head, m_Operations.StatusText(commanderSide, m_Vehicles));

			return string.Format("%1\n\n%2\n\n%3", head, m_Operations.StatusText(CRF_ECampaignOwner.BLUFOR, m_Vehicles), m_Operations.StatusText(CRF_ECampaignOwner.OPFOR, m_Vehicles));
		}

		if (commander)
		{
			// A commander names no side: theirs goes in where staff would type it
			if (verb != "reserve" && verb != "fire" && verb != "forward" && verb != "weather")
				return "Commanders can use /campaign reserve, fire, forward and weather. The game master does the rest.";

			// "fire 045 062" becomes "fire blufor 045 062"
			string ownSide = "opfor";
			if (commanderSide == CRF_ECampaignOwner.BLUFOR)
				ownSide = "blufor";

			array<string> withSide = {words[0], ownSide};
			for (int w = 1; w < words.Count(); w++)
				withSide.Insert(words[w]);

			words = withSide;
		}
		else if (verb == "roster")
		{
			return m_Operations.RosterText();
		}
		else if (verb == "resume")
		{
			return Resume(acted);
		}

		int side = CRF_ECampaignOwner.NONE;
		if (words.Count() > 1)
		{
			string sideWord = words[1];
			sideWord.ToLower();
			if (sideWord == "blufor" || sideWord == "usmc" || sideWord == "b")
				side = CRF_ECampaignOwner.BLUFOR;
			else if (sideWord == "opfor" || sideWord == "chdkz" || sideWord == "o")
				side = CRF_ECampaignOwner.OPFOR;
		}

		if (side == CRF_ECampaignOwner.NONE)
			return "Name the side after the command: blufor or opfor. Type /campaign alone for the status.";

		string reply;
		if (verb == "sec" || verb == "secondary")
		{
			if (words.Count() < 3)
				return "Which one? /campaign sec <blufor|opfor> <1|2>";

			reply = m_Operations.CompleteSecondary(side, words[2].ToInt());
		}
		else if (verb == "reserve")
		{
			reply = m_Operations.ReserveWave(side);
		}
		else if (verb == "recon")
		{
			reply = m_Operations.ReconFlyover(side);
		}
		else if (verb == "fire")
		{
			vector target;
			if (words.Count() < 4 || !GridToPosition(words[2], words[3], target))
				return "Give the grid as two numbers of 3 to 5 digits, east then north: /campaign fire blufor 0452 0621";

			reply = m_Operations.FireMission(side, target);
		}
		else if (verb == "forward")
		{
			vector forward;
			if (words.Count() < 4 || !GridToPosition(words[2], words[3], forward))
				return "Give the grid as two numbers of 3 to 5 digits, east then north: /campaign forward 0452 0621";

			reply = m_Operations.ForwardDeploy(side, forward);
		}
		else if (verb == "weather")
		{
			if (words.Count() < 4)
				return "Give the time and the weather: /campaign weather 0530 rainy";

			reply = m_Operations.SetTimeAndWeather(side, words[2], words[3]);
		}
		else if (verb == "applied")
		{
			if (words.Count() < 3)
				return "Which one? /campaign applied <blufor|opfor> <weather|forward>";

			string key = words[2];
			key.ToLower();
			if (key != CRF_CampaignForce.STRATAGEM_WEATHER && key != CRF_CampaignForce.STRATAGEM_FORWARD)
				return "Only weather and forward can be noted as applied by hand.";

			reply = m_Operations.MarkApplied(side, key);
		}
		else
		{
			return "Unknown /campaign command. Use status, roster, resume, sec, reserve, fire, forward, weather, recon or applied.";
		}

		acted = true;
		return reply;
	}

	//------------------------------------------------------------------------------------------------
	//! Map grid digits to a world position at the middle of the grid square: 3 digits are 100 m
	//! squares, 4 are 10 m, 5 are 1 m
	protected bool GridToPosition(string east, string north, out vector position)
	{
		float x, z;
		if (!GridToMetres(east, x) || !GridToMetres(north, z))
			return false;

		position = Vector(x, 0, z);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected bool GridToMetres(string digits, out float metres)
	{
		int length = digits.Length();
		if (length < 3 || length > 5)
			return false;

		for (int i = 0; i < length; i++)
		{
			int code = digits.ToAscii(i);
			if (code < 48 || code > 57)
				return false;
		}

		float square = 100;
		if (length == 4)
			square = 10;
		else if (length == 5)
			square = 1;

		metres = (digits.ToInt() + 0.5) * square;
		return true;
	}

	//===================================================================================
	// THE OBJECTIVE, FOR EVERYONE
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! Server (CRF_CampaignBattlefield): who owns the objective and the pause menu's line about it
	void SetObjectiveState(int objectiveOwner, string status)
	{
		m_iObjectiveOwner = objectiveOwner;
		m_sObjectiveStatus = status;
		Replication.BumpMe();

		// Replication callbacks don't run where the change was made - a player hosting needs it too
		RefreshObjectiveMarker();
	}

	//------------------------------------------------------------------------------------------------
	//! Where someone plays: the objective on the map, in its owner's colour. The marker set leaves a
	//! marker that hasn't changed alone.
	protected void RefreshObjectiveMarker()
	{
		if (!m_ObjectiveMarkers || m_sObjectiveName.IsEmpty() || m_vObjectivePosition == vector.Zero)
			return;

		int color = ARGB(255, 225, 25, 0);
		if (m_iObjectiveOwner == CRF_ECampaignOwner.BLUFOR)
			color = ARGB(255, 0, 110, 220);

		m_ObjectiveMarkers.Begin();
		m_ObjectiveMarkers.Want(m_vObjectivePosition, m_sObjectiveName, OBJECTIVE_ICON, color);
		m_ObjectiveMarkers.Apply();
	}

	//===================================================================================
	// RECON FLYOVER
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! Server (CRF_CampaignOperations): an enemy position for one side's map
	void SendReconPing(int forSide, vector position, float duration)
	{
		Rpc(RpcDo_ReconPing, forSide, position, duration);
		if (RplSession.Mode() != RplMode.Dedicated)
			RpcDo_ReconPing(forSide, position, duration);
	}

	//------------------------------------------------------------------------------------------------
	//! Everyone: only the side that flew the recon draws it
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_ReconPing(int forSide, vector position, float duration)
	{
		if (!m_FrontlineMap)
			return;

		PlayerController controller = GetGame().GetPlayerController();
		if (!controller)
			return;

		SCR_ChimeraCharacter character = SCR_ChimeraCharacter.Cast(controller.GetControlledEntity());
		if (!character)
			return;

		if (CRF_CampaignTerritory.OwnerOf(character.GetFaction(), m_sBluforKey, m_sOpforKey) != forSide)
			return;

		// Drawn in the enemy's colour
		int enemy = CRF_ECampaignOwner.BLUFOR;
		if (forSide == CRF_ECampaignOwner.BLUFOR)
			enemy = CRF_ECampaignOwner.OPFOR;

		m_FrontlineMap.AddPing(position, enemy, duration);
	}

	//===================================================================================
	// TERRITORY REPLICATION
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! Server (CRF_CampaignFrontline): new territory for everyone
	void SetTerritory(string territory)
	{
		m_sTerritory = territory;
		Replication.BumpMe();

		// Replication callbacks don't run where the change was made - a player hosting needs it too
		OnTerritoryReplicated();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnTerritoryReplicated()
	{
		m_bHasTerritory = !m_sTerritory.IsEmpty() && m_Territory.Decode(m_sTerritory);
		m_iTerritoryVersion++;

		if (m_FrontlineMap)
			m_FrontlineMap.SetTerritory(m_sTerritory);
	}

	//------------------------------------------------------------------------------------------------
	protected void CatchUpTerritory()
	{
		if (!m_bHasTerritory && !m_sTerritory.IsEmpty())
			OnTerritoryReplicated();
	}

	//------------------------------------------------------------------------------------------------
	//! Server: the grid as it is this second (CRF_CampaignBehindLines), null until it is seeded
	CRF_CampaignTerritory GetServerTerritory()
	{
		if (!m_Frontline || !m_Frontline.IsSeeded())
			return null;

		return m_Frontline.GetTerritory();
	}

	//------------------------------------------------------------------------------------------------
	//! Goes up every time new territory is published
	int GetTerritoryVersion()
	{
		return m_iTerritoryVersion;
	}

	//===================================================================================
	// BEHIND ENEMY LINES
	//===================================================================================

	//------------------------------------------------------------------------------------------------
	//! Server (CRF_CampaignBehindLines): a player of the side is deep in enemy territory, roughly here
	void RevealBehindLines(int side, vector position)
	{
		Rpc(RpcDo_RevealBehindLines, side, position);
		if (RplSession.Mode() != RplMode.Dedicated)
			RpcDo_RevealBehindLines(side, position);

		// Tell the other side to look - not for every ping
		float now = GetGame().GetWorld().GetWorldTime();
		if (side == CRF_ECampaignOwner.BLUFOR)
		{
			if (now < m_fNextSpottedHintOpfor)
				return;

			m_fNextSpottedHintOpfor = now + SPOTTED_HINT_COOLDOWN_MS;
			CRF_RadioTransmissionEvents.PopupToFaction(m_sOpforKey, "ENEMY BEHIND OUR LINES", "Their rough position is on the map.", HINT_DURATION);
		}
		else if (side == CRF_ECampaignOwner.OPFOR)
		{
			if (now < m_fNextSpottedHintBlufor)
				return;

			m_fNextSpottedHintBlufor = now + SPOTTED_HINT_COOLDOWN_MS;
			CRF_RadioTransmissionEvents.PopupToFaction(m_sBluforKey, "ENEMY BEHIND OUR LINES", "Their rough position is on the map.", HINT_DURATION);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Everyone: only the other side's players see it
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_RevealBehindLines(int side, vector position)
	{
		if (!m_FrontlineMap)
			return;

		PlayerController controller = GetGame().GetPlayerController();
		if (!controller)
			return;

		SCR_ChimeraCharacter character = SCR_ChimeraCharacter.Cast(controller.GetControlledEntity());
		if (!character)
			return;

		int localSide = CRF_CampaignTerritory.OwnerOf(character.GetFaction(), m_sBluforKey, m_sOpforKey);
		if (localSide == CRF_ECampaignOwner.NONE || localSide == side)
			return;

		m_FrontlineMap.AddPing(position, side, m_fBehindLinesPingDuration);
	}

	//------------------------------------------------------------------------------------------------
	//! Server (CRF_CampaignBehindLines): the player went deep into enemy territory, or came back
	void NotifyBehindLines(int playerId, bool behind)
	{
		if (behind)
			CRF_RadioTransmissionEvents.PopupToPlayer(playerId, "BEHIND ENEMY LINES", "The enemy is being told roughly where you are. The deeper you go, the more often.", HINT_DURATION);
		else
			CRF_RadioTransmissionEvents.PopupToPlayer(playerId, "BACK NEAR FRIENDLY LINES", "Your position is no longer being reported.", HINT_DURATION);
	}
}
