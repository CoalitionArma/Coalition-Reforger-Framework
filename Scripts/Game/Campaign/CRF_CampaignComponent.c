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
//!  - Server, when the mission goes to the AAR: the result and the final grid go back to the website
//!    once (CRF_CampaignResultUpload).
//! It does not decide who wins: the mission's own game mode does, through CRF_LoggingManager as usual.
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

	protected static CRF_CampaignComponent s_Instance;

	protected COA_Gamemode m_Gamemode;
	protected ref CRF_CampaignFrontline m_Frontline;			// server: the territory
	protected ref CRF_CampaignBehindLines m_BehindLines;		// server: pings players deep in enemy territory
	protected ref CRF_CampaignFrontlineMap m_FrontlineMap;		// where someone plays: the territory on the map
	protected ref CRF_CampaignTerritory m_Territory = new CRF_CampaignTerritory();	// everywhere: the last published grid
	protected bool m_bHasTerritory;
	protected int m_iTerritoryVersion;

	protected ref CRF_CampaignBattleRequest m_BattleRequest;	// server
	protected ref CRF_CampaignBattle m_Battle;					// server: the website's battle, null without one
	protected bool m_bBattleAnswered;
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
		}

		if (m_Gamemode && m_Gamemode.GetOnStateChanged())
			m_Gamemode.GetOnStateChanged().Remove(OnGamemodeStateChanged);

		m_BattleRequest = null;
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
				Print(string.Format("%1 %2 battle %3: %4 (sector %5, %6 attacking, mode %7)", LOG, battle.m_sCampaign, battle.m_iBattle, battle.m_sSectorName, battle.m_iSectorIndex, battle.m_sAttacker, battle.m_sMode), LogLevel.NORMAL);
				Print(string.Format("%1 BLUFOR force: %2", LOG, battle.m_sForceBlufor), LogLevel.NORMAL);
				Print(string.Format("%1 OPFOR force: %2", LOG, battle.m_sForceOpfor), LogLevel.NORMAL);
			}
			else
			{
				Print(LOG + " The website's battle has no readable territory - using the fallback, and no result will be uploaded.", LogLevel.ERROR);
			}
		}
		else if (battle)
		{
			Print(LOG + " The website has no battle for this server right now - using the fallback.", LogLevel.NORMAL);
		}

		if (!seeded)
			SeedFallback();

		// The answer came after the round went live
		if (m_bRoundLive && !m_bEnded)
			StartFrontline();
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
		CountPlayers();
		SnapshotTickets();
		Print(string.Format("%1 Round live - battle session %2", LOG, m_sSessionId), LogLevel.NORMAL);

		StartFrontline();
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
		if (m_BehindLines)
			m_BehindLines.Stop();

		if (m_Frontline)
			m_Frontline.Stop();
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
	protected int TicketsUsed(string side, int atStart)
	{
		COA_RespawnManager respawnManager = COA_RespawnManager.GetInstance();
		if (atStart < 0 || !respawnManager)
			return -1;

		int remaining = respawnManager.GetFactionTickets(side);
		if (remaining < 0)
			return -1;

		return Math.Max(0, atStart - remaining);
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
		if (!m_bUseWebsite || !m_Battle || !m_Frontline)
		{
			Print(LOG + " No campaign battle on this round - nothing to upload.", LogLevel.NORMAL);
			return;
		}

		CRF_CampaignResultUpload.Send(m_sSessionId, BuildResultJson());
	}

	//------------------------------------------------------------------------------------------------
	//! Contract v1. Written by hand like the rally session: optional fields are left out, not sent as null.
	protected string BuildResultJson()
	{
		string winner;
		string endReason;
		CRF_LoggingManager loggingManager = CRF_LoggingManager.GetInstance();
		if (loggingManager && loggingManager.IsWinnerDetermined())
		{
			winner = loggingManager.GetWinningFaction();
			endReason = loggingManager.GetWinnerMethod();
		}

		string json = "{\"v\":1";
		json += ",\"sessionId\":" + CRF_RallyJson.Str(m_sSessionId);
		json += ",\"campaign\":" + CRF_RallyJson.Str(m_Battle.m_sCampaign);
		json += ",\"battle\":" + m_Battle.m_iBattle.ToString();
		json += ",\"sectorIndex\":" + m_Battle.m_iSectorIndex.ToString();
		json += ",\"winner\":" + CRF_RallyJson.Str(winner);
		json += ",\"endReason\":" + CRF_RallyJson.Str(endReason);
		json += ",\"territory\":" + CRF_RallyJson.Str(m_Frontline.Encode());

		int usedBlufor = TicketsUsed(SIDE_BLUFOR, m_iTicketsStartBlufor);
		if (usedBlufor >= 0)
			json += ",\"ticketsUsedBlufor\":" + usedBlufor.ToString();

		int usedOpfor = TicketsUsed(SIDE_OPFOR, m_iTicketsStartOpfor);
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

		json += ",\"startedAt\":" + m_iStartedAt.ToString();
		json += ",\"endedAt\":" + System.GetUnixTime().ToString();
		json += ",\"mission\":" + CRF_RallyJson.Str(GetGame().GetMissionName());
		return json + "}";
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
