enum CRF_ELeaderRespawnWaveSide
{
	BLUFOR = 1,
	OPFOR = 2,
	INDFOR = 4,
	CIV = 8
}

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

enum CRF_ELeaderRespawnWaveState
{
	NOT_HOLDER,
	NOT_LIVE,
	NO_WAVES,
	COOLDOWN,
	READY
}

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
		int sideIndex = SIDE_BITS().Find(side);
		if (sideIndex >= 0)
			title = SIDE_NAMES()[sideIndex];

		title += ": " + events[eventType];
		if (!name.IsEmpty() && eventType >= CRF_ELeaderRespawnWaveEvent.CUSTOM_EVENT)
			title += " " + name;

		return true;
	}

	protected static ref array<int> s_Lazy_SIDE_BITS;
	//! Created on first use: a static initialiser that runs code counts against the Game module's shared static-init budget
	protected static array<int> SIDE_BITS()
	{
		if (!s_Lazy_SIDE_BITS)
		{
			array<int> values = {1, 2, 4, 8};
			s_Lazy_SIDE_BITS = values;
		}
		return s_Lazy_SIDE_BITS;
	}
	protected static ref array<string> s_Lazy_SIDE_NAMES;
	//! Created on first use: a static initialiser that runs code counts against the Game module's shared static-init budget
	protected static array<string> SIDE_NAMES()
	{
		if (!s_Lazy_SIDE_NAMES)
		{
			array<string> values = {"BLUFOR", "OPFOR", "INDFOR", "CIV"};
			s_Lazy_SIDE_NAMES = values;
		}
		return s_Lazy_SIDE_NAMES;
	}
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

	protected int m_aCount[4];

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

	int GetSideMask()
	{
		if (m_iSide == 0)
			return 15;

		if (m_iSide != 1 && m_iSide != 2 && m_iSide != 4 && m_iSide != 8)
			return 0;

		return m_iSide;
	}

	string GetEventName()
	{
		switch (m_eEvent)
		{
			case CRF_ELeaderRespawnWaveEvent.CACHE_DESTROYED: return CRF_GamemodeEvents.CACHE_DESTROYED;
			case CRF_ELeaderRespawnWaveEvent.OBJECTIVE_FALLEN: return CRF_GamemodeEvents.OBJECTIVE_FALLEN;
			case CRF_ELeaderRespawnWaveEvent.ZONE_CLEARED: return CRF_GamemodeEvents.ZONE_CLEARED;
			case CRF_ELeaderRespawnWaveEvent.CUSTOM_EVENT: return m_sName;
			case CRF_ELeaderRespawnWaveEvent.TASK_COMPLETED:
				if (m_sName.IsEmpty())
					return string.Empty;

				return CRF_GamemodeEvents.TASK_COMPLETED + m_sName;
		}

		return string.Empty;
	}
}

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

	static const string TEXT_TITLE = "[Reinforcement wave] ";
	static const string TEXT_AVAILABLE = "%F has %1 reinforcement wave(s) available.";
	static const string TEXT_AVAILABLE_NO_LEADER = "%F earned a reinforcement wave but no leader is up to call it.";
	static const string TEXT_DEAD = "%F earned a reinforcement wave, you will respawn when %1 calls it in.";
	static const string TEXT_DEAD_NO_LEADER = "%F earned a reinforcement wave, but no leaders are up to call it yet.";
	static const string TEXT_HOLDER_DOWN = "%1 is down. ";
	static const string TEXT_NEW_HOLDER = "%1You can now call a reinforcement wave (%F have %2 available)";
	static const string TEXT_AUTO_WAVE = "%F players have respawned.";
	static const string TEXT_CALLED = "%1 called a reinforcement wave for %F. Waves left: %2.";
	static const string TEXT_NO_SPAWN = "Reinforcement wave not called (no spawn point available)";
	static const string TEXT_REFUSED_NOT_LIVE = "Reinforcement wave not called (round not live)";
	static const string TEXT_REFUSED_NONE = "%F have no reinforcement waves available.";
	static const string TEXT_REFUSED_COOLDOWN = "Reinforcement wave on cooldown (ready in %1 s)";
	static const string TEXT_REFUSED_NOT_HOLDER = "You are not the active leader, reinforcements not called.";

	static const int CALL_GUARD_S = 3;
	static const int DEAD_HINT_MS = 30000;
	static const int DEAD_HINT_DELAY_MS = 500;
	static const int DEAD_RESEND_MS = 15000;
	static const int DEAD_TIP_WINDOW_MS = 10000;

	static const ref array<string> SIDES = {"BLUFOR", "OPFOR", "INDFOR", "CIV"};

	protected static ref array<string> s_Lazy_UNSUPPORTED_MODES;
	//! Created on first use: a static initialiser that runs code counts against the Game module's shared static-init budget
	protected static array<string> UNSUPPORTED_MODES()
	{
		if (!s_Lazy_UNSUPPORTED_MODES)
		{
			array<string> values = {"CRF_EvacuationGamemodeComponent", "CRF_SlasherGamemodeComponent", "CRF_TheTurnGamemodeComponent", "CRF_PropHuntGamemode", "CRF_UpTheRiverGamemodeManager"};
			s_Lazy_UNSUPPORTED_MODES = values;
		}
		return s_Lazy_UNSUPPORTED_MODES;
	}

	protected static ref array<string> s_Lazy_TAKEOVER_MODES;
	//! Created on first use: a static initialiser that runs code counts against the Game module's shared static-init budget
	protected static array<string> TAKEOVER_MODES()
	{
		if (!s_Lazy_TAKEOVER_MODES)
		{
			array<string> values = {"CRF_CacheHuntGamemodeManager", "CRF_RushGamemodeManager", "CRF_InsurgencyGamemodeManager", "CRF_ObjectiveChainGamemodeComponent", "CRF_FrontlineGamemodeManager", "Quack_SpawnerComponent"};
			s_Lazy_TAKEOVER_MODES = values;
		}
		return s_Lazy_TAKEOVER_MODES;
	}

	[RplProp()]
	protected ref array<int> m_aWavesHeld = {0, 0, 0, 0};
	[RplProp()]
	protected ref array<int> m_aCooldownEnd = {0, 0, 0, 0};
	[RplProp()]
	protected ref array<int> m_aHolder = {0, 0, 0, 0};
	[RplProp()]
	protected WorldTimestamp m_RoundLiveTime;

	protected bool m_bRunning;
	protected bool m_bOff;
	protected bool m_bHasKillRules;
	protected bool m_bHolderCheckQueued;
	protected Faction m_aFactions[4];
	protected ref map<int, IEntity> m_mLastCountedVictim = new map<int, IEntity>();
	protected int m_iAnnounceQueued;
	protected ref map<int, int> m_mDeathTime = new map<int, int>();
	protected ref set<int> m_sDeadResendDue = new set<int>();

	protected static const string LOG = "[CRF_LeaderRespawnWave]";

	protected static CRF_LeaderRespawnWaveComponent s_Instance;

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

	static bool TakesOverAutoWaves()
	{
		return s_Instance && s_Instance.m_bRunning;
	}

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
			GetGame().GetCallqueue().Remove(TellDeadOfSide);
		}

		CRF_GamemodeEvents.GetOnEvent().Remove(OnGamemodeEvent);

		COA_SafestartManager safestart = COA_SafestartManager.GetInstance();
		if (safestart)
			safestart.m_OnRoundLive.Remove(OnRoundLive);

		super.OnDelete(owner);
	}

	protected void WaitForRoundLive()
	{
		string unsupported = FindMode(UNSUPPORTED_MODES());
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

	static void OnLobbyRespawnChanged()
	{
		if (TakesOverAutoWaves())
			s_Instance.WarnIfLobbyRespawnOn();
	}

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

		int startingWaves = m_iStartWaves;
		if (startingWaves < 0)
		{
			startingWaves = 1;
			if (!FindMode(TAKEOVER_MODES()).IsEmpty())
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
					GetGame().GetCallqueue().CallLater(OnTimerRule, Math.Max(1, rule.m_iAmount) * 60000, rule.m_iRepeat != 0, rule);
					break;

				case CRF_ELeaderRespawnWaveEvent.ENEMY_PLAYERS_KILLED:
				case CRF_ELeaderRespawnWaveEvent.OWN_CASUALTIES:
					m_bHasKillRules = true;
					break;
			}
		}
	}

	bool IsLive()
	{
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		COA_SafestartManager safestart = COA_SafestartManager.GetInstance();
		return gamemode && safestart && gamemode.m_GamemodeState == COA_EGamemodeState.GAME && safestart.IsRoundLive();
	}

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

		if (eventSide == "Civilians")
			eventSide = "CIV";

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

		IEntity victim = instigatorContextData.GetVictimEntity();
		if (victim && m_mLastCountedVictim.Get(victimId) == victim)
			return;

		m_mLastCountedVictim.Set(victimId, victim);
		NoteDeath(victimId, victimSide);

		if (m_bHasKillRules)
			CountKill(victimSide);
	}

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

			COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
			for (int side = 0; side < 4; side++)
			{
				if (side != victimSide && m_aFactions[side] && m_aFactions[side].IsFactionEnemy(m_aFactions[victimSide]) && slottingManager && slottingManager.GetSlottedPlayerCountByFaction(SIDES[side]) > 0)
					CountRule(rule, side);
			}
		}
	}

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
			FireWave(side, WithSide(TEXT_AUTO_WAVE, side));
			return;
		}

		GiveWave(side);
	}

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

	protected void GiveWave(int side)
	{
		if (side < 0 || !IsLive() || !IsSideEnabled(side) || m_aWavesHeld[side] >= m_iMaxWaves || !HasSlots(side))
			return;

		m_aWavesHeld[side] = m_aWavesHeld[side] + 1;
		Replication.BumpMe();

		Print(string.Format("%1 %2 earned a wave, holds %3.", LOG, SIDES[side], m_aWavesHeld[side]), LogLevel.NORMAL);
		QueueAvailable(side);
	}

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

	protected void AnnounceAvailable(int side)
	{
		string text = WithSide(TEXT_AVAILABLE_NO_LEADER, side);
		if (GetHolder(side) > 0)
			text = string.Format(WithSide(TEXT_AVAILABLE, side), m_aWavesHeld[side]);

		Announce(side, text);

		GetGame().GetCallqueue().CallLater(TellDeadOfSide, DEAD_HINT_DELAY_MS, false, side);
	}

	protected string DeadText(int side)
	{
		int holder = GetHolder(side);
		if (holder <= 0)
			return WithSide(TEXT_DEAD_NO_LEADER, side);

		return string.Format(WithSide(TEXT_DEAD, side), PlayerLabel(holder));
	}

	protected bool TellDead(int playerId, int side, string text)
	{
		if (!IsSideEnabled(side) || m_aWavesHeld[side] <= 0 || !IsLive())
			return false;

		SCR_PlayerController playerController = SCR_PlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
		if (playerController)
			playerController.CRF_ShowLeaderRespawnWaveHint(TEXT_TITLE + text, DEAD_HINT_MS);

		return true;
	}

	protected void TellDeadOfSide(int side)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return;

		string text = DeadText(side);
		int now = GetGame().GetWorld().GetWorldTime();
		foreach (int slotId, COA_SlotData slotData : slottingManager.GetSlotMap())
		{
			int playerId = slotData.GetSlotCurrentPlayerId();
			if (playerId <= 0 || !slotData.GetIsDeadSlot() || slotData.GetSlotFactionKey() != SIDES[side] || !TellDead(playerId, side, text))
				continue;

			if (m_mDeathTime.Contains(playerId) && now - m_mDeathTime.Get(playerId) < DEAD_TIP_WINDOW_MS)
				m_sDeadResendDue.Insert(playerId);
		}
	}

	protected void NoteDeath(int playerId, int side)
	{
		int now = GetGame().GetWorld().GetWorldTime();
		m_mDeathTime.Set(playerId, now);
		m_sDeadResendDue.RemoveItem(playerId);
		if (TellDead(playerId, side, DeadText(side)))
			m_sDeadResendDue.Insert(playerId);

		GetGame().GetCallqueue().CallLater(ResendDead, DEAD_RESEND_MS, false, playerId, side, now);
	}

	protected void ResendDead(int playerId, int side, int deathTime)
	{
		if (m_mDeathTime.Get(playerId) != deathTime || !m_sDeadResendDue.Contains(playerId))
			return;

		m_sDeadResendDue.RemoveItem(playerId);
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (slottingManager && slottingManager.IsPlayerConsideredDead(playerId) && IsConnected(playerId) && SIDES.Find(CRF_RadioTransmissionEvents.GetPlayerFactionKey(playerId)) == side)
			TellDead(playerId, side, DeadText(side));
	}

	string PlayerLabel(int playerId)
	{
		string label = GetGame().GetPlayerManager().GetPlayerName(playerId);
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager || !slottingManager.GetPlayerSlotData(playerId))
			return label;

		string role = typename.EnumToString(COA_EGearRole, slottingManager.GetPlayerSlotData(playerId).GetSlotRole());
		role.Replace("_", " ");
		return string.Format("%1 (%2)", label, role);
	}

	static void OnHolderMayHaveChanged()
	{
		if (!TakesOverAutoWaves() || s_Instance.m_bHolderCheckQueued)
			return;

		s_Instance.m_bHolderCheckQueued = true;
		GetGame().GetCallqueue().CallLater(s_Instance.RefreshHolders, 500, false, true);
	}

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

	protected void RefreshHolders(bool tell = true)
	{
		m_bHolderCheckQueued = false;

		for (int side = 0; side < 4; side++)
		{
			if (!IsSideEnabled(side))
				continue;

			if (tell && (m_iAnnounceQueued & (1 << side)))
				continue;

			int previous = m_aHolder[side];
			int holder = ComputeHolder(side);
			if (holder == previous)
				continue;

			m_aHolder[side] = holder;
			Replication.BumpMe();

			if (!tell || holder <= 0 || m_aWavesHeld[side] <= 0 || !IsLive())
				continue;

			string why;
			COA_SlotData previousSlot;
			COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
			if (slottingManager && previous > 0)
				previousSlot = slottingManager.GetPlayerSlotData(previous);

			if (previousSlot && previousSlot.GetSlotFactionKey() == SIDES[side] && IsDown(previous, previousSlot))
				why = string.Format(TEXT_HOLDER_DOWN, PlayerLabel(previous));

			TellNewHolder(side, holder, why);
		}
	}

	protected void TellNewHolder(int side, int holder, string why)
	{
		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (broadcastManager)
			broadcastManager.SendHint(string.Format(TEXT_TITLE + WithSide(TEXT_NEW_HOLDER, side), why, m_aWavesHeld[side]), holder);
	}

	protected bool CanRespawn(int side)
	{
		COA_RespawnManager respawnManager = COA_RespawnManager.GetInstance();
		return respawnManager && !respawnManager.GetFactionSpawnpoints(SIDES[side]).IsEmpty();
	}

	protected bool IsConnected(int playerId)
	{
		return GetGame().GetPlayerManager().IsPlayerConnected(playerId);
	}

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

	protected void FireWave(int side, string message, int callerId = -1)
	{
		COA_RespawnManager respawnManager = COA_RespawnManager.GetInstance();
		if (!respawnManager || !IsLive())
			return;

		Announce(side, message);

		respawnManager.RespawnSide(SIDES[side]);

		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (broadcastManager)
			broadcastManager.LogAdminAction(message, callerId, false, COA_EAdminLogLevel.Medium);
	}

	protected void Announce(int side, string message)
	{
		Print(string.Format("%1 To %2: %3", LOG, SIDES[side], message), LogLevel.NORMAL);

		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (broadcastManager)
			broadcastManager.SendHint(TEXT_TITLE + message, -1, SIDES[side]);
	}

	void RequestWave(int playerId, int expectedSide = -1)
	{
		if (!Replication.IsServer() || playerId <= 0)
			return;

		int side;
		CRF_ELeaderRespawnWaveState state = GetCallState(playerId, side);
		if (expectedSide >= 0 && side != expectedSide)
			state = CRF_ELeaderRespawnWaveState.NOT_HOLDER;

		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (state != CRF_ELeaderRespawnWaveState.READY || !m_bRunning)
		{
			if (broadcastManager)
				broadcastManager.SendHint(TEXT_TITLE + GetRefusalText(state, side), playerId);

			if (state == CRF_ELeaderRespawnWaveState.NOT_HOLDER)
				OnHolderMayHaveChanged();

			return;
		}

		if (!CanRespawn(side))
		{
			if (broadcastManager)
				broadcastManager.SendHint(TEXT_TITLE + TEXT_NO_SPAWN, playerId);

			return;
		}

		m_aWavesHeld[side] = m_aWavesHeld[side] - 1;
		m_aCooldownEnd[side] = GetSecondsSinceLive() + 1 + Math.Max(m_iCooldown, CALL_GUARD_S);
		Replication.BumpMe();

		FireWave(side, string.Format(WithSide(TEXT_CALLED, side), GetGame().GetPlayerManager().GetPlayerName(playerId), m_aWavesHeld[side]), playerId);
	}

	string GetRefusalText(CRF_ELeaderRespawnWaveState state, int side)
	{
		switch (state)
		{
			case CRF_ELeaderRespawnWaveState.NOT_LIVE: return TEXT_REFUSED_NOT_LIVE;
			case CRF_ELeaderRespawnWaveState.NO_WAVES: return WithSide(TEXT_REFUSED_NONE, side);
			case CRF_ELeaderRespawnWaveState.COOLDOWN: return string.Format(TEXT_REFUSED_COOLDOWN, GetCooldownRemaining(side));
			case CRF_ELeaderRespawnWaveState.READY: return TEXT_REFUSED_NOT_LIVE;
		}

		return TEXT_REFUSED_NOT_HOLDER;
	}

	CRF_ELeaderRespawnWaveState GetCallState(int playerId, out int side)
	{
		side = -1;

		int playerSide = GetWaveSide(playerId);
		if (playerSide < 0 || GetHolder(playerSide) != playerId)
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

	int GetWaveSide(int playerId)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return -1;

		COA_SlotData slotData = slottingManager.GetPlayerSlotData(playerId);
		if (!slotData)
			return -1;

		int side = SIDES.Find(slotData.GetSlotFactionKey());
		if (side < 0 || !IsSideEnabled(side))
			return -1;

		return side;
	}

	int GetHolder(int side)
	{
		if (Replication.IsServer())
			return ComputeHolder(side);

		return m_aHolder[side];
	}

	protected int ComputeHolder(int side)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return 0;

		array<int> roles = {};
		array<int> slotIds = {};
		array<int> playerIds = {};
		array<bool> dead = {};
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
			dead.Insert(IsDown(playerId, slotData));
		}

		return PickHolder(roles, slotIds, playerIds, dead, m_iWhoCanCall, m_bPassDown);
	}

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

	static bool IsRoleTicked(int role, int roleMask)
	{
		return role >= COA_EGearRole.COMPANY_COMMANDER && role <= COA_EGearRole.LOGI_LEAD && (roleMask & (1 << (role - 1))) != 0;
	}

	bool IsSideEnabled(int side)
	{
		return (m_iSides & (1 << side)) != 0;
	}

	int CountDead(int side)
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager || side < 0)
			return 0;

		int dead;
		foreach (int slotId, COA_SlotData slotData : slottingManager.GetSlotMap())
		{
			if (slotData.GetSlotCurrentPlayerId() > 0 && slotData.GetIsDeadSlot() && slotData.GetSlotFactionKey() == SIDES[side] && IsConnected(slotData.GetSlotCurrentPlayerId()))
				dead++;
		}

		return dead;
	}

	int GetWavesHeld(int side)
	{
		return m_aWavesHeld[side];
	}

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

	static string WithSide(string text, int side)
	{
		string name = "Your side";
		if (SIDES.IsIndexValid(side))
			name = SIDES[side];

		text.Replace("%F", name);
		return text;
	}
}

modded class SCR_PlayerController
{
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
