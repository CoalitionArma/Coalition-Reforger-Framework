//------------------------------------------------------------------------------------
// CRF_LeaderRespawnWaveComponent: respawn waves a side's leader calls from the radial menu
//
// Each side holds a number of respawn waves. Its leader (the highest-ranking living player in a
// ticked leadership role) calls one from the radial menu under Command, and every dead player of
// that side comes back (COA_RespawnManager.RespawnSide). Waves are given at round start and earned
// through the rules list: a timer, kills, casualties, a game mode event, or an event a mission
// script raises (CRF_GamemodeEvents).
//
// Game modes that respawn both sides by themselves (Cache Hunt, Rush, Insurgency, Objective Chain,
// Frontline, the seizing and timed respawn components) need no settings: with this component on the
// same mission that respawn no longer happens. Each side's leader gets one wave to call instead, and
// sides start with none (see AutoRespawnSide and the waves at round start).
//
// A mission without this component is unchanged: the radial entry, the server request and the
// game mode events all do nothing while GetInstance() is null.
//
// The server decides everything. Clients get, per side, the waves held and when the cooldown ends,
// only to show the radial entry.
//
// Handlers (all on the server, none per frame):
//   round live            COA_SafestartManager.m_OnRoundLive, once
//   timer rules           one CallLater per timer rule, period = the rule's minutes
//   kill/casualty rules   OnPlayerKilled, only when such a rule exists (the same call tells a
//                         player who dies while the side holds a wave)
//   game mode events      CRF_GamemodeEvents.GetOnEvent()
//   leader request        one RPC per call (COA_PlayerRplToAuthorityManager.RequestLeaderRespawnWave)
//
// Setup for mission makers (full guide: !Docs/MissionMaking/CRF_LEADER_RESPAWN_WAVE_MISSION_MAKERS_GUIDE.md):
//   1. Add this component to the COA_Lobby gamemode entity.
//   2. Set the waves at round start, the cooldown and who can call.
//   3. Optionally add rules that give more waves.
//------------------------------------------------------------------------------------

//! Sides as checkboxes. Bit n is CRF_LeaderRespawnWaveComponent.SIDES[n].
enum CRF_ELeaderRespawnWaveSide
{
	BLUFOR = 1,
	OPFOR = 2,
	INDFOR = 4,
	CIV = 8
}

//! Leadership roles as checkboxes. Each value is 1 << (COA_EGearRole value - 1).
enum CRF_ELeaderRespawnWaveRole
{
	COMPANY_COMMANDER = 1,
	FIRST_SERGEANT = 2,
	PLATOON_LEADER = 4,
	PLATOON_SERGEANT = 8,
	MEDICAL_OFFICER = 16,
	FORWARD_OBSERVER = 32,
	JTAC = 64,
	SQUAD_LEAD = 128,
	VEHICLE_LEAD = 256,
	INDIRECT_LEAD = 512,
	LOGI_LEAD = 1024
}

enum CRF_ELeaderRespawnWaveEvent
{
	ROUND_START,
	TIMER,
	ENEMY_PLAYERS_KILLED,
	OWN_CASUALTIES,
	CACHE_DESTROYED,
	OBJECTIVE_FALLEN,
	ZONE_CLEARED,
	CUSTOM_EVENT,
	TASK_COMPLETED
}

//! What a player can do with their side's waves right now
enum CRF_ELeaderRespawnWaveState
{
	NOT_HOLDER,		//!< no component side, no slot, or someone else holds the waves
	NOT_LIVE,		//!< the round is not live
	NO_WAVES,
	COOLDOWN,
	READY
}

//------------------------------------------------------------------------------------
//! Names a rule in the Rules list, for example "BLUFOR: Cache destroyed"
class CRF_LeaderRespawnWaveRuleTitle : BaseContainerCustomTitle
{
	override bool _WB_GetCustomTitle(BaseContainer source, out string title)
	{
		int side, eventType;
		string name;
		source.Get("m_iSide", side);
		source.Get("m_eEvent", eventType);
		source.Get("m_sName", name);

		array<string> events = {"Round start", "Timer", "Enemy killed", "Own casualties", "Cache destroyed", "Objective fallen", "Zone cleared", "Custom", "Task"};
		if (!events.IsIndexValid(eventType))
			return false;

		title = "Every side";
		int sideIndex = SIDE_BITS.Find(side);
		if (sideIndex >= 0)
			title = SIDE_NAMES[sideIndex];

		title += ": " + events[eventType];
		if (!name.IsEmpty() && eventType >= CRF_ELeaderRespawnWaveEvent.CUSTOM_EVENT)
			title += " " + name;

		return true;
	}

	protected static const ref array<int> SIDE_BITS = {1, 2, 4, 8};
	protected static const ref array<string> SIDE_NAMES = {"BLUFOR", "OPFOR", "INDFOR", "CIV"};
}

[BaseContainerProps(), CRF_LeaderRespawnWaveRuleTitle()]
class CRF_LeaderRespawnWaveRule
{
	[Attribute("0", UIWidgets.ComboBox, "The side this rule is for.", enums: {ParamEnum("Every side", "0"), ParamEnum("BLUFOR", "1"), ParamEnum("OPFOR", "2"), ParamEnum("INDFOR", "4"), ParamEnum("CIV", "8")})]
	int m_iSide;

	[Attribute("0", UIWidgets.ComboBox, "What the rule counts.\nRound start: the round goes live (safe start ends). Amount is not used.\nTimer: minutes since the round went live.\nEnemy players killed: deaths of players on a side hostile to this rule's side.\nOwn casualties: deaths of players on this rule's side.\nCache destroyed, Objective fallen, Zone cleared: for missions with that game mode.\nTask completed: the Task Creator task named below was completed. With Side on Every side, only the side that completed it gets the result.\nCustom event: the event named below, from a CRF_RespawnWaveEventComponent placed on an object or trigger.", enums: {ParamEnum("Round start", "0"), ParamEnum("Timer (minutes)", "1"), ParamEnum("Enemy players killed", "2"), ParamEnum("Own casualties", "3"), ParamEnum("Cache destroyed (Cache Hunt)", "4"), ParamEnum("Objective fallen (Objective Chain)", "5"), ParamEnum("Zone cleared (Rush)", "6"), ParamEnum("Task completed (Task Creator)", "8"), ParamEnum("Custom event", "7")})]
	CRF_ELeaderRespawnWaveEvent m_eEvent;

	[Attribute("1", UIWidgets.EditBox, "What this number means depends on Event.\nRound start: not used.\nTimer: minutes after the round goes live (with Repeat on every time: every that many minutes).\nEnemy players killed: number of enemy player deaths.\nOwn casualties: number of this side's player deaths.\nCache destroyed: number of caches.\nObjective fallen: number of objectives.\nZone cleared: number of zones.\nTask completed: leave at 1.\nCustom event: number of times the event happens (for example 3 for every 3 trucks destroyed).", params: "1 10000 1")]
	int m_iAmount;

	[Attribute("0", UIWidgets.ComboBox, "Once: the rule works one time for each side.\nEvery time: the count starts again after each result, so the rule keeps giving.", enums: {ParamEnum("Once", "0"), ParamEnum("Every time the amount is reached again", "1")})]
	int m_iRepeat;

	[Attribute("0", UIWidgets.ComboBox, "What happens when the amount is reached.\nGive the leader one wave: the side's leader can call it from the radial menu when they choose.\nFire the wave immediately: the side's dead players come back at once, no leader needed.", enums: {ParamEnum("Give the leader one wave", "0"), ParamEnum("Fire the wave immediately", "1")})]
	int m_iResult;

	[Attribute("", UIWidgets.EditBox, "Only for the events Task completed and Custom event.\nTask completed: the task's Task Label, exactly as typed in the Task Creator.\nCustom event: the Event Name typed in the CRF_RespawnWaveEventComponent on your object or trigger.")]
	string m_sName;

	//! Progress per side (index in CRF_LeaderRespawnWaveComponent.SIDES); -1 once a non-repeating rule is spent
	protected int m_aCount[4];

	//! Count one occurrence for a side. True when the amount is reached.
	bool Count(int side)
	{
		if (m_aCount[side] < 0)
			return false;

		m_aCount[side] = m_aCount[side] + 1;
		if (m_aCount[side] < m_iAmount)
			return false;

		if (m_iRepeat)
			m_aCount[side] = 0;
		else
			m_aCount[side] = -1;

		return true;
	}

	//! Bits of CRF_ELeaderRespawnWaveSide this rule is for
	int GetSideMask()
	{
		if (m_iSide == 0)
			return 15;

		// One side only: any other value did not come from the dropdown and is for no side
		if (m_iSide != 1 && m_iSide != 2 && m_iSide != 4 && m_iSide != 8)
			return 0;

		return m_iSide;
	}

	//! The CRF_GamemodeEvents name this rule listens to, empty when it is not an event rule
	string GetEventName()
	{
		switch (m_eEvent)
		{
			case CRF_ELeaderRespawnWaveEvent.CACHE_DESTROYED: return CRF_GamemodeEvents.CACHE_DESTROYED;
			case CRF_ELeaderRespawnWaveEvent.OBJECTIVE_FALLEN: return CRF_GamemodeEvents.OBJECTIVE_FALLEN;
			case CRF_ELeaderRespawnWaveEvent.ZONE_CLEARED: return CRF_GamemodeEvents.ZONE_CLEARED;
			case CRF_ELeaderRespawnWaveEvent.CUSTOM_EVENT: return m_sName;
			case CRF_ELeaderRespawnWaveEvent.TASK_COMPLETED:
				// No Name is no task, not "a task without a label"
				if (m_sName.IsEmpty())
					return string.Empty;

				return CRF_GamemodeEvents.TASK_COMPLETED + m_sName;
		}

		return string.Empty;
	}
}

//------------------------------------------------------------------------------------
[ComponentEditorProps(category: "CRF Respawn Wave", description: "Leader-called respawn waves: each side holds waves its leader calls from the radial menu")]
class CRF_LeaderRespawnWaveComponentClass : SCR_BaseGameModeComponentClass {}

class CRF_LeaderRespawnWaveComponent : SCR_BaseGameModeComponent
{
	[Attribute("15", UIWidgets.Flags, "Sides that can hold and call respawn waves. An unticked side is left out completely: it gets no waves, and a game mode that respawns it by itself keeps doing so.", enums: {ParamEnum("BLUFOR", "1"), ParamEnum("OPFOR", "2"), ParamEnum("INDFOR", "4"), ParamEnum("CIV", "8")}, category: "Leader Respawn Wave")]
	protected int m_iSides;

	[Attribute("-1", UIWidgets.EditBox, "Waves each side holds when the round goes live (safe start ends).\n-1: automatic. 1 wave, or 0 next to a game mode that respawns both sides by itself (Cache Hunt, Rush, Insurgency, Objective Chain, Frontline, the timed respawn component): there the leaders get a wave each time the mode would have respawned them.\n0: sides start with none and must earn them.\n1 or more: that many, on any mission.", params: "-1 100 1", category: "Leader Respawn Wave")]
	protected int m_iStartWaves;

	[Attribute("3", UIWidgets.EditBox, "The most waves a side can hold. A wave earned while the side is at this number is lost.", params: "1 100 1", category: "Leader Respawn Wave")]
	protected int m_iMaxWaves;

	[Attribute("120", UIWidgets.EditBox, "Seconds a side must wait after calling a wave before it can call the next one. Never less than 3. Counted in whole seconds, so the wait can run up to 1 second longer.", params: "0 3600 1", category: "Leader Respawn Wave")]
	protected int m_iCooldown;

	[Attribute("143", UIWidgets.Flags, "Slot roles that can be the leader who calls the wave. On each side the highest ticked role on this list with a living player is the leader (the list is in rank order; two players in the same role: the one higher up the slot list).", enums: {ParamEnum("Company Commander", "1"), ParamEnum("First Sergeant", "2"), ParamEnum("Platoon Leader", "4"), ParamEnum("Platoon Sergeant", "8"), ParamEnum("Medical Officer", "16"), ParamEnum("Forward Observer", "32"), ParamEnum("JTAC", "64"), ParamEnum("Squad Lead", "128"), ParamEnum("Vehicle Lead", "256"), ParamEnum("Indirect Lead", "512"), ParamEnum("Logi Lead", "1024")}, category: "Leader Respawn Wave - Who Can Call")]
	protected int m_iWhoCanCall;

	[Attribute("1", UIWidgets.CheckBox, "On: when the leader is dead, unconscious or disconnected, the next player in a ticked role can call the wave. When no player in a ticked role is up, the highest-ranking player who is up can call it, whatever their role. Off: only the side's top leader can call it, and nobody can while they are down.", category: "Leader Respawn Wave - Who Can Call")]
	protected bool m_bPassDown;

	[Attribute("", UIWidgets.Object, "Extra ways to earn a wave. Each rule is one line: for this side, when this has happened this many times, do this. Leave empty to use only the waves at round start (and the ones a game mode gives).", category: "Leader Respawn Wave - Rules")]
	protected ref array<ref CRF_LeaderRespawnWaveRule> m_aRules;

	//! Faction keys the Lobby uses; a side's index here is its bit in CRF_ELeaderRespawnWaveSide
	static const ref array<string> SIDES = {"BLUFOR", "OPFOR", "INDFOR", "CIV"};

	//! Game modes a leader wave would break: the component stays off next to one. Evacuation, Slasher and
	//! The Turn count players who got out, who are dead slots a wave would bring back to be counted again.
	//! Prop Hunt is one life per round. Up The River scripts its own waves around its exfil.
	protected static const ref array<string> UNSUPPORTED_MODES = {"CRF_EvacuationGamemodeComponent", "CRF_SlasherGamemodeComponent", "CRF_TheTurnGamemodeComponent", "CRF_PropHuntGamemode", "CRF_UpTheRiverGamemodeManager"};

	//! Next to one of these on the gamemode entity, automatic Start Waves is 0: the mode's own respawns give the waves.
	//! Seizing objectives and a timed respawn component placed elsewhere in the world are not found here,
	//! so such a mission starts with 1 (the guide says so)
	protected static const ref array<string> TAKEOVER_MODES = {"CRF_CacheHuntGamemodeManager", "CRF_RushGamemodeManager", "CRF_InsurgencyGamemodeManager", "CRF_ObjectiveChainGamemodeComponent", "CRF_FrontlineGamemodeManager", "Quack_SpawnerComponent"};

	// Replicated, per side (index in SIDES)
	[RplProp()]
	protected ref array<int> m_aWavesHeld = {0, 0, 0, 0};
	[RplProp()]
	protected ref array<int> m_aCooldownEnd = {0, 0, 0, 0};		//!< seconds after m_RoundLiveTime
	[RplProp()]
	protected ref array<int> m_aHolder = {0, 0, 0, 0};			//!< player ID of each side's holder, kept by the server
	[RplProp()]
	protected WorldTimestamp m_RoundLiveTime;					//!< server clock when the round went live

	// Server
	protected bool m_bRunning;
	protected bool m_bOff;					//!< switched itself off (unsupported game mode, broken mission setup)
	protected bool m_bHasKillRules;
	protected bool m_bHolderCheckQueued;
	protected Faction m_aFactions[4];
	protected ref map<int, IEntity> m_mLastCountedVictim = new map<int, IEntity>();

	protected static const string LOG = "[CRF_LeaderRespawnWave]";

	protected static CRF_LeaderRespawnWaveComponent s_Instance;

	//===================================================================================
	// LIFECYCLE
	//===================================================================================

	void CRF_LeaderRespawnWaveComponent(IEntityComponentSource src, IEntity ent, IEntity parent)
	{
		s_Instance = this;
	}

	void ~CRF_LeaderRespawnWaveComponent()
	{
		if (s_Instance == this)
			s_Instance = null;
	}

	static CRF_LeaderRespawnWaveComponent GetInstance()
	{
		return s_Instance;
	}

	//! Server: true while this component turns the game modes' automatic respawns into leader waves
	static bool TakesOverAutoWaves()
	{
		return s_Instance && s_Instance.m_bRunning;
	}

	//! Server. Game modes call this in place of COA_RespawnManager.RespawnSide for an automatic wave.
	//! No running component, or a side it leaves out: the respawn, as before.
	//! Otherwise no respawn: the side's leader gets a wave to call.
	//! \param ruleEvent the CRF_ELeaderRespawnWaveEvent of this moment, if it has one: the mission
	//! maker's rules for that event and this side then replace the built-in wave
	//! \param wouldRespawn false when the mode's own setting says it does not respawn at this moment: a side
	//! the component leaves out then gets nothing, as without the component
	static void AutoRespawnSide(FactionKey faction, int ruleEvent = -1, bool wouldRespawn = true)
	{
		int side = SIDES.Find(faction);
		if (TakesOverAutoWaves() && side >= 0 && s_Instance.IsSideEnabled(side))
		{
			if (!s_Instance.HasRuleFor(ruleEvent, side))
				s_Instance.GiveWave(side);

			return;
		}

		if (!wouldRespawn)
			return;

		COA_RespawnManager respawnManager = COA_RespawnManager.GetInstance();
		if (respawnManager)
			respawnManager.RespawnSide(faction);
	}

	//! As AutoRespawnSide, for every side, in the order of COA_RespawnManager.RespawnAllSides
	static void AutoRespawnAllSides()
	{
		AutoRespawnSide("BLUFOR");
		AutoRespawnSide("INDFOR");
		AutoRespawnSide("OPFOR");
		AutoRespawnSide("CIV");
	}

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		if (!GetGame().InPlayMode() || !Replication.IsServer())
			return;

		// Once, after every Lobby manager on the gamemode entity has initialised
		GetGame().GetCallqueue().CallLater(WaitForRoundLive, 1000, false);
	}

	override void OnDelete(IEntity owner)
	{
		if (GetGame())
		{
			GetGame().GetCallqueue().Remove(WaitForRoundLive);
			GetGame().GetCallqueue().Remove(OnTimerRule);
			GetGame().GetCallqueue().Remove(RefreshHolders);
			GetGame().GetCallqueue().Remove(ResendDead);
			GetGame().GetCallqueue().Remove(AnnounceQueued);
		}

		CRF_GamemodeEvents.GetOnEvent().Remove(OnGamemodeEvent);

		COA_SafestartManager safestart = COA_SafestartManager.GetInstance();
		if (safestart)
			safestart.m_OnRoundLive.Remove(OnRoundLive);

		super.OnDelete(owner);
	}

	//===================================================================================
	// SERVER: START
	//===================================================================================

	protected void WaitForRoundLive()
	{
		string unsupported = FindMode(UNSUPPORTED_MODES);
		if (!unsupported.IsEmpty())
		{
			m_bOff = true;
			Print(string.Format("%1 %2 is on this mission and does not support leader respawn waves: the component is off. See the mission makers guide.", LOG, unsupported), LogLevel.WARNING);
			return;
		}

		COA_SafestartManager safestart = COA_SafestartManager.GetInstance();
		if (!safestart)
		{
			m_bOff = true;
			Print(string.Format("%1 No COA_SafestartManager: the component is off. Add it to the COA_Lobby gamemode entity.", LOG), LogLevel.ERROR);
			return;
		}

		if (safestart.IsRoundLive())
			OnRoundLive();
		else
			safestart.m_OnRoundLive.Insert(OnRoundLive);
	}

	//! Server: the Lobby's own respawn was switched (COA_RespawnManager)
	static void OnLobbyRespawnChanged()
	{
		if (TakesOverAutoWaves())
			s_Instance.WarnIfLobbyRespawnOn();
	}

	//! Logs a warning when the Lobby's own respawn brings dead players back by itself, which leaves
	//! the leaders' waves with nothing to do. Runs at round live and when respawn is switched.
	//! \return true when it warned
	bool WarnIfLobbyRespawnOn()
	{
		COA_RespawnManager respawnManager = COA_RespawnManager.GetInstance();
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		if (!respawnManager || !gamemode || !respawnManager.m_bCurrentRespawnEnabled)
			return false;

		string how = "after the respawn time";
		if (respawnManager.m_bCurrentWaveRespawn)
			how = "with each timed Lobby wave";

		string who;
		string fix = "turn Respawn off in the Configure Settings plugin";
		if (gamemode.m_eRespawnMode == COA_ERespawnMode.SLOT)
		{
			who = "players with respawns left on their slot or squad (slot-based respawn)";
		}
		else
		{
			// Team-based: only a side with tickets respawns (0 = none)
			for (int side = 0; side < 4; side++)
			{
				int tickets = respawnManager.GetFactionTickets(SIDES[side]);
				if (!IsSideEnabled(side) || tickets == 0)
					continue;

				if (!who.IsEmpty())
					who += ", ";

				who += string.Format("%1 (%2 tickets)", SIDES[side], tickets);
			}

			if (who.IsEmpty())
				return false;

			who = "dead players of " + who;
			fix += ", or set those sides' tickets to 0";
		}

		Print(string.Format("%1 Lobby respawn is ON: %2 come back by themselves %3, so the leaders' respawn waves have little or nothing to do. To leave respawns to the leaders, %4.", LOG, who, how, fix), LogLevel.WARNING);
		return true;
	}

	//! The first of these component class names found on the gamemode entity, or empty
	protected string FindMode(notnull array<string> classNames)
	{
		foreach (string className : classNames)
		{
			typename type = className.ToType();
			if (type && GetOwner().FindComponent(type))
				return className;
		}

		return string.Empty;
	}

	protected void OnRoundLive()
	{
		if (m_bRunning)
			return;

		m_bRunning = true;

		ChimeraWorld world = GetGame().GetWorld();
		m_RoundLiveTime = world.GetServerTimestamp();

		// Automatic: one wave, or none next to a mode whose own respawns give them
		int startingWaves = m_iStartWaves;
		if (startingWaves < 0)
		{
			startingWaves = 1;
			if (!FindMode(TAKEOVER_MODES).IsEmpty())
				startingWaves = 0;
		}

		FactionManager factionManager = GetGame().GetFactionManager();
		for (int side = 0; side < 4; side++)
		{
			if (factionManager)
				m_aFactions[side] = factionManager.GetFactionByKey(SIDES[side]);

			if (IsSideEnabled(side) && HasSlots(side))
				m_aWavesHeld[side] = Math.Min(startingWaves, m_iMaxWaves);
		}

		RefreshHolders(false);
		Replication.BumpMe();
		WarnIfLobbyRespawnOn();

		// Waves held from the start are announced like a gained wave
		for (int startSide = 0; startSide < 4; startSide++)
		{
			if (m_aWavesHeld[startSide] > 0)
				QueueAvailable(startSide);
		}

		CRF_GamemodeEvents.GetOnEvent().Insert(OnGamemodeEvent);

		if (!m_aRules)
			return;

		foreach (CRF_LeaderRespawnWaveRule rule : m_aRules)
		{
			if (rule.GetSideMask() == 0)
				Print(string.Format("%1 A rule has the Side value %2, which is not one of the choices: the rule is ignored. Pick the side again in the rule.", LOG, rule.m_iSide), LogLevel.WARNING);

			switch (rule.m_eEvent)
			{
				case CRF_ELeaderRespawnWaveEvent.ROUND_START:
					ApplyRule(rule, string.Empty, false);
					break;

				case CRF_ELeaderRespawnWaveEvent.CUSTOM_EVENT:
				case CRF_ELeaderRespawnWaveEvent.TASK_COMPLETED:
					if (rule.m_sName.IsEmpty())
						Print(string.Format("%1 A Custom event or Task completed rule has no Name, so it can never happen. Type the event name or the task's Task Label.", LOG), LogLevel.WARNING);

					break;

				case CRF_ELeaderRespawnWaveEvent.TIMER:
					// One timer per timer rule, minutes apart: not a poll
					GetGame().GetCallqueue().CallLater(OnTimerRule, Math.Max(1, rule.m_iAmount) * 60000, rule.m_iRepeat != 0, rule);
					break;

				case CRF_ELeaderRespawnWaveEvent.ENEMY_PLAYERS_KILLED:
				case CRF_ELeaderRespawnWaveEvent.OWN_CASUALTIES:
					m_bHasKillRules = true;
					break;
			}
		}
	}

	//! True while the mission is in its game state and the round is live (every machine)
	protected bool IsLive()
	{
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		COA_SafestartManager safestart = COA_SafestartManager.GetInstance();
		return gamemode && safestart && gamemode.m_GamemodeState == COA_EGamemodeState.GAME && safestart.IsRoundLive();
	}

	//===================================================================================
	// SERVER: RULES
	//===================================================================================

	protected void OnTimerRule(CRF_LeaderRespawnWaveRule rule)
	{
		if (IsLive())
			ApplyRule(rule, string.Empty, false);
	}

	protected void OnGamemodeEvent(string eventName, FactionKey eventSide)
	{
		if (eventName.IsEmpty() || !IsLive())
			return;

		if (!m_aRules)
			return;

		// A side that is not one of the four (a task completed by "all"): the rule's own sides
		// The Task Creator's name for the civilian side
		if (eventSide == "Civilians")
			eventSide = "CIV";

		// Every side: no name, or the Task Creator's name for a task completed by all. Any other name is a mistake.
		if (eventSide == "All Teams")
			eventSide = string.Empty;

		if (!eventSide.IsEmpty() && SIDES.Find(eventSide) < 0)
		{
			Print(string.Format("%1 Event '%2' came with the unknown side '%3' and was ignored. Sides are BLUFOR, OPFOR, INDFOR, CIV, or empty for every side.", LOG, eventName, eventSide), LogLevel.WARNING);
			return;
		}

		foreach (CRF_LeaderRespawnWaveRule rule : m_aRules)
		{
			if (rule.GetEventName() == eventName)
				ApplyRule(rule, eventSide, true);
		}
	}

	override void OnPlayerKilled(notnull SCR_InstigatorContextData instigatorContextData)
	{
		super.OnPlayerKilled(instigatorContextData);

		if (!m_bRunning || !IsLive())
			return;

		int victimId = instigatorContextData.GetVictimPlayerID();
		if (victimId <= 0)
			return;

		int victimSide = SIDES.Find(CRF_RadioTransmissionEvents.GetPlayerFactionKey(victimId));
		if (victimSide < 0)
			return;

		// One count per body, should the kill be reported twice
		IEntity victim = instigatorContextData.GetVictimEntity();
		if (victim && m_mLastCountedVictim.Get(victimId) == victim)
			return;

		m_mLastCountedVictim.Set(victimId, victim);
		NoteDeath(victimId, victimSide);

		if (m_bHasKillRules)
			CountKill(victimSide);
	}

	//! A player of victimSide was killed: counts it for the kill rules
	protected void CountKill(int victimSide)
	{
		foreach (CRF_LeaderRespawnWaveRule rule : m_aRules)
		{
			if (rule.m_eEvent == CRF_ELeaderRespawnWaveEvent.OWN_CASUALTIES)
			{
				CountRule(rule, victimSide);
				continue;
			}

			if (rule.m_eEvent != CRF_ELeaderRespawnWaveEvent.ENEMY_PLAYERS_KILLED || !m_aFactions[victimSide])
				continue;

			// A side with nobody slotted has killed nobody
			COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
			for (int side = 0; side < 4; side++)
			{
				if (side != victimSide && m_aFactions[side] && m_aFactions[side].IsFactionEnemy(m_aFactions[victimSide]) && slottingManager && slottingManager.GetSlottedPlayerCountByFaction(SIDES[side]) > 0)
					CountRule(rule, side);
			}
		}
	}

	//! A rule's event happened: for the sides it is for (only eventSide when one is given)
	protected void ApplyRule(notnull CRF_LeaderRespawnWaveRule rule, FactionKey eventSide, bool count)
	{
		for (int side = 0; side < 4; side++)
		{
			if (!eventSide.IsEmpty() && SIDES[side] != eventSide)
				continue;

			if (count)
				CountRule(rule, side);
			else if (IsRuleSide(rule, side))
				GiveResult(rule, side);
		}
	}

	protected void CountRule(notnull CRF_LeaderRespawnWaveRule rule, int side)
	{
		if (IsRuleSide(rule, side) && rule.Count(side))
			GiveResult(rule, side);
	}

	protected bool HasRuleFor(int ruleEvent, int side)
	{
		if (!m_aRules)
			return false;

		foreach (CRF_LeaderRespawnWaveRule rule : m_aRules)
		{
			if (rule.m_eEvent == ruleEvent && IsRuleSide(rule, side))
				return true;
		}

		return false;
	}

	protected bool IsRuleSide(notnull CRF_LeaderRespawnWaveRule rule, int side)
	{
		return IsSideEnabled(side) && (rule.GetSideMask() & (1 << side)) != 0;
	}

	protected void GiveResult(notnull CRF_LeaderRespawnWaveRule rule, int side)
	{
		if (rule.m_iResult != 0)
		{
			FireWave(side, "REINFORCEMENT WAVE", string.Format("%1 dead players are coming back.", SideName(side)));
			return;
		}

		GiveWave(side);
	}

	//! Server: one wave for each side in the mask (bits of CRF_ELeaderRespawnWaveSide, 0 = every side).
	//! For CRF_RespawnWaveEventComponent. Nothing before the round is live.
	void GiveWaves(int sideMask)
	{
		if (!m_bRunning || !IsLive())
			return;

		for (int side = 0; side < 4; side++)
		{
			if (sideMask == 0 || (sideMask & (1 << side)) != 0)
				GiveWave(side);
		}
	}

	//! A side the mission has no slots for holds no waves: nobody could ever call or use them
	protected bool HasSlots(int side)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return false;

		foreach (int slotId, COA_SlotData slotData : slottingManager.GetSlotMap())
		{
			if (slotData.GetSlotFactionKey() == SIDES[side])
				return true;
		}

		return false;
	}

	//------------------------------------------------------------------------------------------------
	protected void GiveWave(int side)
	{
		// Nothing once the round is over: a game mode's automatic respawn can still come in then
		if (side < 0 || !IsLive() || !IsSideEnabled(side) || m_aWavesHeld[side] >= m_iMaxWaves || !HasSlots(side))
			return;

		m_aWavesHeld[side] = m_aWavesHeld[side] + 1;
		Replication.BumpMe();

		Print(string.Format("%1 %2 earned a wave, holds %3.", LOG, SIDES[side], m_aWavesHeld[side]), LogLevel.NORMAL);
		QueueAvailable(side);
	}

	protected int m_iAnnounceQueued;	//!< one bit per side

	//! Waves a side gains in the same moment make one announcement with the total: one delayed call per side
	protected void QueueAvailable(int side)
	{
		if (m_iAnnounceQueued & (1 << side))
			return;

		m_iAnnounceQueued |= 1 << side;
		GetGame().GetCallqueue().CallLater(AnnounceQueued, 200, false, side);
	}

	protected void AnnounceQueued(int side)
	{
		if (!(m_iAnnounceQueued & (1 << side)))
			return;

		m_iAnnounceQueued &= ~(1 << side);

		// A holder change in the same moment (the holder's death earned this wave) is told here, in the one
		// message that names the new holder: RefreshHolders leaves the side alone while this is queued
		int previous = m_aHolder[side];
		int holder = ComputeHolder(side);
		if (holder != previous)
		{
			m_aHolder[side] = holder;
			Replication.BumpMe();
		}

		if (m_aWavesHeld[side] <= 0 || !IsLive())
			return;

		AnnounceAvailable(side);
		if (holder != previous && holder > 0)
			TellNewHolder(side, holder, string.Empty);
	}

	//! Tells the whole side that its leader has a wave to call
	protected void AnnounceAvailable(int side)
	{
		// Name the leader in charge, so the side knows who to ask
		string text = string.Format("No leader is up to call it. Your side holds %1.", m_aWavesHeld[side]);
		int holder = GetHolder(side);
		if (holder > 0)
			text = string.Format("%1 has a reinforcement wave to call in. Your side holds %2.", PlayerLabel(holder), m_aWavesHeld[side]);

		Announce(side, "REINFORCEMENTS AVAILABLE", text, DeadText(holder));
	}

	//! What a dead player is told while their side holds a wave
	protected string DeadText(int holder)
	{
		if (holder <= 0)
			return "Your side holds a reinforcement wave, but nobody is up to call it yet.";

		return string.Format("%1 has a reinforcement wave available. You will respawn when they call it in.", PlayerLabel(holder));
	}

	//! A player who dies while their side holds a wave learns that a call brings them back
	protected bool TellDead(int playerId, int side)
	{
		if (!IsSideEnabled(side) || m_aWavesHeld[side] <= 0 || !IsLive())
			return false;

		Tell(playerId, "REINFORCEMENTS AVAILABLE", DeadText(GetHolder(side)), false);
		return true;
	}

	// The Lobby shows new players a one-time spectating tip 6 s after they die, which replaces the hint
	// that is up. A dead-player hint sent in the first seconds after a death is sent once more after it.
	static const int DEAD_RESEND_MS = 15000;	//!< resend this long after the death
	static const int DEAD_TIP_WINDOW_MS = 10000;	//!< a hint sent this soon after the death may be covered
	protected ref map<int, int> m_mDeathTime = new map<int, int>();	//!< player -> world time of their last death
	protected ref set<int> m_sDeadResendDue = new set<int>();	//!< players whose hint is sent again

	//! One delayed call per death, nothing per frame
	protected void NoteDeath(int playerId, int side)
	{
		int now = GetGame().GetWorld().GetWorldTime();
		m_mDeathTime.Set(playerId, now);
		m_sDeadResendDue.RemoveItem(playerId);
		if (TellDead(playerId, side))
			m_sDeadResendDue.Insert(playerId);

		GetGame().GetCallqueue().CallLater(ResendDead, DEAD_RESEND_MS, false, playerId, side, now);
	}

	//! Sends nothing when the player died again since, respawned, left, or the wave is gone
	protected void ResendDead(int playerId, int side, int deathTime)
	{
		if (m_mDeathTime.Get(playerId) != deathTime || !m_sDeadResendDue.Contains(playerId))
			return;

		m_sDeadResendDue.RemoveItem(playerId);
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (slottingManager && slottingManager.IsPlayerConsideredDead(playerId) && IsConnected(playerId) && SIDES.Find(CRF_RadioTransmissionEvents.GetPlayerFactionKey(playerId)) == side)
			TellDead(playerId, side);
	}

	static const int DEAD_HINT_MS = 30000;	//!< how long a dead player's hint stays up

	//! Hint to one player, with the centre banner unless they are dead: in the spectator view
	//! the banner would cover the Lobby's own header
	protected void Tell(int playerId, string title, string message, bool banner)
	{
		if (banner)
			CRF_RadioTransmissionEvents.PopupToPlayer(playerId, title, message, 8);

		string hint = string.Format("[Reinforcement wave] %1", message);
		if (!banner)
		{
			SendLongHint(playerId, hint);
			return;
		}

		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (broadcastManager)
			broadcastManager.SendHint(hint, playerId);
	}

	//! The Lobby's SendHint always shows for 8 s. A dead player has only the hint, so theirs stays longer.
	protected void SendLongHint(int playerId, string hint)
	{
		SCR_PlayerController playerController = SCR_PlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
		if (playerController)
			playerController.CRF_ShowLeaderRespawnWaveHint(hint, DEAD_HINT_MS);
	}

	//! "Name (ROLE)" of a slotted player
	protected string PlayerLabel(int playerId)
	{
		string label = GetGame().GetPlayerManager().GetPlayerName(playerId);
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager || !slottingManager.GetPlayerSlotData(playerId))
			return label;

		string role = typename.EnumToString(COA_EGearRole, slottingManager.GetPlayerSlotData(playerId).GetSlotRole());
		role.Replace("_", " ");
		return string.Format("%1 (%2)", label, role);
	}

	//===================================================================================
	// SERVER: WHO HOLDS THE WAVES
	//===================================================================================

	//! Server: a leader may have gone down, come back, left or changed slot. Called from the hooks in
	//! CRF_COA_LeaderRespawnWaveHolderHooks.c. Many calls in one moment (a death is several) make one check.
	static void OnHolderMayHaveChanged()
	{
		if (!TakesOverAutoWaves() || s_Instance.m_bHolderCheckQueued)
			return;

		s_Instance.m_bHolderCheckQueued = true;
		GetGame().GetCallqueue().CallLater(s_Instance.RefreshHolders, 500, false, true);
	}

	//! A leader who comes back takes the wave back
	override void OnPlayerConnected(int playerId)
	{
		super.OnPlayerConnected(playerId);
		OnHolderMayHaveChanged();
	}

	override void OnPlayerDisconnected(int playerId, KickCauseCode cause, int timeout)
	{
		super.OnPlayerDisconnected(playerId, cause, timeout);
		OnHolderMayHaveChanged();
	}

	//! Server: works out each side's holder again. A new holder is told, and so is their side,
	//! while the side holds a wave.
	protected void RefreshHolders(bool tell = true)
	{
		m_bHolderCheckQueued = false;

		for (int side = 0; side < 4; side++)
		{
			if (!IsSideEnabled(side))
				continue;

			// A wave gained in this moment is about to be announced: AnnounceQueued tells the change with it
			if (tell && (m_iAnnounceQueued & (1 << side)))
				continue;

			int previous = m_aHolder[side];
			int holder = ComputeHolder(side);
			if (holder == previous)
				continue;

			m_aHolder[side] = holder;
			Replication.BumpMe();

			if (!tell || m_aWavesHeld[side] <= 0 || !IsLive())
				continue;

			// Why it moved, when the last holder is still slotted on this side but down
			string why;
			COA_SlotData previousSlot;
			COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
			if (slottingManager && previous > 0)
				previousSlot = slottingManager.GetPlayerSlotData(previous);

			if (previousSlot && previousSlot.GetSlotFactionKey() == SIDES[side] && IsDown(previous, previousSlot))
				why = PlayerLabel(previous) + " is down. ";

			if (holder <= 0)
			{
				Announce(side, "REINFORCEMENT WAVE", string.Format("%1No leader is up to call the reinforcement wave until one is revived or respawns. Your side holds %2.", why, m_aWavesHeld[side]));
				continue;
			}

			Announce(side, "REINFORCEMENT WAVE", string.Format("%1%2 now holds the reinforcement wave. Your side holds %3.", why, PlayerLabel(holder), m_aWavesHeld[side]));

			TellNewHolder(side, holder, why);
		}
	}

	//! The new holder's own hint, after the message to their side
	protected void TellNewHolder(int side, int holder, string why)
	{
		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (broadcastManager)
			broadcastManager.SendHint(string.Format("[Reinforcement wave] %1You now hold the reinforcement wave. Your side holds %2. Open the radial menu > Command to call it.", why, m_aWavesHeld[side]), holder);
	}

	//! Server: the Lobby can bring this side's dead back right now
	protected bool CanRespawn(int side)
	{
		COA_RespawnManager respawnManager = COA_RespawnManager.GetInstance();
		return respawnManager && !respawnManager.GetFactionSpawnpoints(SIDES[side]).IsEmpty();
	}

	protected bool IsConnected(int playerId)
	{
		return GetGame().GetPlayerManager().IsPlayerConnected(playerId);
	}

	//! Server: a slotted player who cannot lead right now: dead, unconscious or disconnected
	//! \param slotData the player's slot when the caller has it, which saves looking it up
	protected bool IsDown(int playerId, COA_SlotData slotData = null)
	{
		if (!slotData)
		{
			COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
			if (slottingManager)
				slotData = slottingManager.GetPlayerSlotData(playerId);
		}

		if (!slotData || slotData.GetIsDeadSlot() || !IsConnected(playerId))
			return true;

		ChimeraCharacter character = ChimeraCharacter.Cast(GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId));
		return character && character.GetCharacterController() && character.GetCharacterController().GetLifeState() != ECharacterLifeState.ALIVE;
	}

	protected void FireWave(int side, string title, string message, int callerId = -1)
	{
		COA_RespawnManager respawnManager = COA_RespawnManager.GetInstance();
		if (!respawnManager || !IsLive())
			return;

		// Told first, while the dead still count as dead: they get the hint, not the banner
		Announce(side, title, message);

		// The Lobby takes one ticket per dead player without checking the pool covers them all: 1 ticket and
		// 2 dead ends at -1, which it reads as unlimited. A pool that a wave empties stays empty.
		int ticketsBefore = respawnManager.GetFactionTickets(SIDES[side]);
		respawnManager.RespawnSide(SIDES[side]);
		int ticketsAfter = respawnManager.GetFactionTickets(SIDES[side]);
		if (ticketsBefore > 0 && ticketsAfter < 0)
			respawnManager.AddTicket(SIDES[side], -ticketsAfter, true);

		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (broadcastManager)
			broadcastManager.LogAdminAction(message, callerId, false, COA_EAdminLogLevel.Medium);
	}

	//! To every player slotted on the side, dead or alive: the popup goes to each of them by slot,
	//! the hint to every client whose own faction is the side
	//! To every player slotted on the side. The living get the centre banner and the hint; dead
	//! players (dead and waiting, not unconscious) get the hint only, with deadMessage when given.
	protected void Announce(int side, string title, string message, string deadMessage = "")
	{
		Print(string.Format("%1 To %2: %3: %4", LOG, SIDES[side], title, message), LogLevel.NORMAL);

		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return;

		// Only the wave available message has its own dead text; that one is sent again after the Lobby tip
		bool resend = !deadMessage.IsEmpty();
		if (!resend)
			deadMessage = message;

		int now = GetGame().GetWorld().GetWorldTime();
		int dead;
		foreach (int slotId, COA_SlotData slotData : slottingManager.GetSlotMap())
		{
			int playerId = slotData.GetSlotCurrentPlayerId();
			if (playerId <= 0 || slotData.GetSlotFactionKey() != SIDES[side])
				continue;

			if (slotData.GetIsDeadSlot())
			{
				Tell(playerId, title, deadMessage, false);
				dead++;
				if (resend && m_mDeathTime.Contains(playerId) && now - m_mDeathTime.Get(playerId) < DEAD_TIP_WINDOW_MS)
					m_sDeadResendDue.Insert(playerId);
			}
			else
			{
				Tell(playerId, title, message, true);
			}
		}

		if (dead > 0)
			Print(string.Format("%1 %2 dead players of %3 were told by hint only: %4", LOG, dead, SIDES[side], deadMessage), LogLevel.NORMAL);
	}

	//===================================================================================
	// SERVER: THE LEADER'S REQUEST
	//===================================================================================

	//! Shortest time between two calls of one side, whatever the Cooldown setting: a double click spends one wave
	static const int CALL_GUARD_S = 3;

	//! A player asked for a wave (COA_PlayerRplToAuthorityManager). Everything is checked here.
	//! \param expectedSide the side index the caller saw when they confirmed, -1 for none: a caller who has
	//! changed side since is refused
	void RequestWave(int playerId, int expectedSide = -1)
	{
		if (!Replication.IsServer() || playerId <= 0)
			return;

		int side;
		CRF_ELeaderRespawnWaveState state = GetCallState(playerId, side);
		if (expectedSide >= 0 && side != expectedSide)
			state = CRF_ELeaderRespawnWaveState.NOT_HOLDER;

		if (state != CRF_ELeaderRespawnWaveState.READY || !m_bRunning)
		{
			COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
			if (broadcastManager)
				broadcastManager.SendHint(GetRefusalText(state, side), playerId);

			// Their client showed the entry, so it may hold an old holder: send the current one
			if (state == CRF_ELeaderRespawnWaveState.NOT_HOLDER)
				OnHolderMayHaveChanged();

			return;
		}

		// Nowhere to come back at: the wave is kept
		if (!CanRespawn(side))
		{
			COA_RplBroadcastManager hintManager = COA_RplBroadcastManager.GetInstance();
			if (hintManager)
				hintManager.SendHint("Reinforcement wave not called: your side has no active spawn point. Your side keeps the wave.", playerId);

			return;
		}

		m_aWavesHeld[side] = m_aWavesHeld[side] - 1;
		// + 1: the clock here is in whole seconds, so the wait is never shorter than set
		m_aCooldownEnd[side] = GetSecondsSinceLive() + 1 + Math.Max(m_iCooldown, CALL_GUARD_S);
		Replication.BumpMe();

		FireWave(side, "REINFORCEMENTS CALLED IN", string.Format("%1 called a reinforcement wave for %2. Waves left: %3.", GetGame().GetPlayerManager().GetPlayerName(playerId), SideName(side), m_aWavesHeld[side]), playerId);
	}

	string GetRefusalText(CRF_ELeaderRespawnWaveState state, int side)
	{
		switch (state)
		{
			case CRF_ELeaderRespawnWaveState.NOT_LIVE: return "Reinforcement wave not called: the round is not live.";
			case CRF_ELeaderRespawnWaveState.NO_WAVES: return "Reinforcement wave not called: your side holds none.";
			case CRF_ELeaderRespawnWaveState.COOLDOWN: return string.Format("Reinforcement wave not called: ready in %1 s.", GetCooldownRemaining(side));
			case CRF_ELeaderRespawnWaveState.READY: return "Reinforcement wave not called: the round is not live.";
		}

		return "Reinforcement wave not called: you do not hold your side's waves right now.";
	}

	//===================================================================================
	// EVERY MACHINE: STATE (from replicated values and the Lobby's slot list)
	//===================================================================================

	//! What this player can do right now. side is their side's index in SIDES (-1 when NOT_HOLDER).
	CRF_ELeaderRespawnWaveState GetCallState(int playerId, out int side)
	{
		side = -1;

		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return CRF_ELeaderRespawnWaveState.NOT_HOLDER;

		COA_SlotData slotData = slottingManager.GetPlayerSlotData(playerId);
		if (!slotData)
			return CRF_ELeaderRespawnWaveState.NOT_HOLDER;

		int playerSide = SIDES.Find(slotData.GetSlotFactionKey());
		if (playerSide < 0 || !IsSideEnabled(playerSide) || GetHolder(playerSide) != playerId)
			return CRF_ELeaderRespawnWaveState.NOT_HOLDER;

		side = playerSide;

		if (!IsLive())
			return CRF_ELeaderRespawnWaveState.NOT_LIVE;

		if (m_aWavesHeld[side] <= 0)
			return CRF_ELeaderRespawnWaveState.NO_WAVES;

		if (GetCooldownRemaining(side) > 0)
			return CRF_ELeaderRespawnWaveState.COOLDOWN;

		return CRF_ELeaderRespawnWaveState.READY;
	}

	//! Player ID of the leader who holds a side's waves right now, 0 when nobody does.
	//! The server works it out on the spot. Clients read the server's value, because only the
	//! server knows who is unconscious.
	int GetHolder(int side)
	{
		if (Replication.IsServer())
			return ComputeHolder(side);

		return m_aHolder[side];
	}

	//! Server. Runs on a leader's request and after a leader's state changed, never on a timer.
	protected int ComputeHolder(int side)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return 0;

		array<int> roles = {};
		array<int> slotIds = {};
		array<int> playerIds = {};
		array<bool> dead = {};
		// A player the Lobby has in two slots counts in the first only: the slot every Lobby lookup
		// (side, dead state, respawn) and GetCallState use for them
		set<int> seen = new set<int>();
		foreach (int slotId, COA_SlotData slotData : slottingManager.GetSlotMap())
		{
			int playerId = slotData.GetSlotCurrentPlayerId();
			if (playerId <= 0 || seen.Contains(playerId))
				continue;

			seen.Insert(playerId);
			if (slotData.GetSlotFactionKey() != SIDES[side])
				continue;

			roles.Insert(slotData.GetSlotRole());
			slotIds.Insert(slotId);
			playerIds.Insert(playerId);
			dead.Insert(IsDown(playerId, slotData));	// down: dead, unconscious or disconnected
		}

		return PickHolder(roles, slotIds, playerIds, dead, m_iWhoCanCall, m_bPassDown);
	}

	//! The holder rule. Each index is one slotted player: slot role (COA_EGearRole), slot ID, player ID, dead.
	//! Rank is role order (lower COA_EGearRole first), then slot order (lower slot ID first).
	//! passDown: the highest-ranking LIVING player in a ticked role, and when there is none the
	//! highest-ranking living player of any role. Otherwise the highest-ranking player in a ticked
	//! role, and nobody while they are dead.
	//! \return player ID, 0 when nobody holds the waves
	static int PickHolder(notnull array<int> roles, notnull array<int> slotIds, notnull array<int> playerIds, notnull array<bool> dead, int roleMask, bool passDown)
	{
		int best = -1;
		for (int i = 0, count = roles.Count(); i < count; i++)
		{
			if (playerIds[i] <= 0 || !IsRoleTicked(roles[i], roleMask) || (passDown && dead[i]))
				continue;

			if (best < 0 || roles[i] < roles[best] || (roles[i] == roles[best] && slotIds[i] < slotIds[best]))
				best = i;
		}

		// No leader is up: the highest-ranking player who is. A slot with no role (0) ranks last.
		if (best < 0 && passDown)
		{
			for (int j = 0, all = roles.Count(); j < all; j++)
			{
				if (playerIds[j] <= 0 || dead[j])
					continue;

				if (best < 0 || (roles[j] > 0 && (roles[best] <= 0 || roles[j] < roles[best])) || (roles[j] == roles[best] && slotIds[j] < slotIds[best]))
					best = j;
			}
		}

		if (best < 0 || dead[best])
			return 0;

		return playerIds[best];
	}

	//! \param role a COA_EGearRole value
	//! \param roleMask bits of CRF_ELeaderRespawnWaveRole
	static bool IsRoleTicked(int role, int roleMask)
	{
		return role >= COA_EGearRole.COMPANY_COMMANDER && role <= COA_EGearRole.LOGI_LEAD && (roleMask & (1 << (role - 1))) != 0;
	}

	bool IsSideEnabled(int side)
	{
		return (m_iSides & (1 << side)) != 0;
	}

	//! Connected slotted players of a side who are dead and waiting (unconscious is not dead). Every machine:
	//! the Lobby sends each slot's death state to every client, so this needs no character in view.
	int CountDead(int side)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager || side < 0)
			return 0;

		int dead;
		foreach (int slotId, COA_SlotData slotData : slottingManager.GetSlotMap())
		{
			// Connected only: the Lobby's side respawn skips a dead player who has left
			if (slotData.GetSlotCurrentPlayerId() > 0 && slotData.GetIsDeadSlot() && slotData.GetSlotFactionKey() == SIDES[side] && IsConnected(slotData.GetSlotCurrentPlayerId()))
				dead++;
		}

		return dead;
	}

	int GetWavesHeld(int side)
	{
		return m_aWavesHeld[side];
	}

	//! Seconds until a side can call its next wave, 0 when it can
	int GetCooldownRemaining(int side)
	{
		return Math.Max(0, m_aCooldownEnd[side] - GetSecondsSinceLive());
	}

	protected int GetSecondsSinceLive()
	{
		ChimeraWorld world = GetGame().GetWorld();
		if (!world || m_RoundLiveTime == null)
			return 0;

		return world.GetServerTimestamp().DiffSeconds(m_RoundLiveTime);
	}

	protected string SideName(int side)
	{
		return CRF_SpecialsHelper.GetFactionName(SIDES[side]);
	}
}

modded class SCR_PlayerController
{
	//! Server -> this player: the Lobby's hint box, shown for durationMs instead of its fixed 8 s.
	//! It replaces the hint that is up, like every Lobby hint.
	void CRF_ShowLeaderRespawnWaveHint(string hint, int durationMs)
	{
		Rpc(RpcDo_CRF_ShowLeaderRespawnWaveHint, hint, durationMs);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_CRF_ShowLeaderRespawnWaveHint(string hint, int durationMs)
	{
		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (broadcastManager)
			broadcastManager.ShowLocalHint(hint, durationMs);
	}
}
