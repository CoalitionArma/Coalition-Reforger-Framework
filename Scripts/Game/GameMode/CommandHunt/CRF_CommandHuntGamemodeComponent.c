//------------------------------------------------------------------------------------
// CRF_CommandHuntGamemodeComponent: one side hunts the other side's player commanders while that side
// wires its command posts together with field telephones (Coalition VON phone lines)
//
// Two sides: the hunter faction and the command faction.
//   - Commanders are the command faction's players on the commander slot (m_sCommanderPrefab, the slot's
//     character prefab). They are counted when the round goes live; a late joiner on that slot is added.
//   - A living commander inside the holding area (m_sHoldingAreaName, m_fHoldingRadius) is captured: they
//     leave the round alive. The hunters win with m_iCapturesToWin captures.
//   - A commander who dies can't be captured any more. When too few are left for the hunters to reach
//     their number, the command faction wins.
//   - Command posts are named entities (m_aCommandPostNames), each with a telephone within m_fPostRadius.
//     A post is linked to another when their telephones are on the same circuit, which takes a whole
//     phone line between them (through other telephones is fine). Cutting a line breaks the circuit.
//   - When every post has been on one circuit for m_iNetworkHoldSeconds the hunt is over
//     (m_bEliminationAfterLink): the dead of both sides respawn, captured commanders included, the clock
//     stops, and the side that is wiped out loses. With the setting off the command faction wins there.
//   - m_iTimeLimitMinutes after the round goes live with neither done, the round is a draw.
//   - The mode never ends the round. The first result is final: it is announced to everyone and logged to
//     the admins, and play goes on until an admin ends it.
// This component puts nothing on the map. Pair it with CRF_HighValueTargetGamemodeManager (PLAYER entries
// on the same prefab) for the periodic commander markers.
// Only living players count; AI is ignored.
//
// Setup for mission makers (guide: !Docs/MissionMaking/Gamemodes/CRF_COMMAND_HUNT_MISSION_MAKERS_GUIDE.md):
//   1. Add this component to the COA_Lobby gamemode entity.
//   2. Give the command faction slots on one role nobody else on that faction uses, and set
//      m_sCommanderPrefab to that role's character prefab.
//   3. Place a named entity at the holding area (m_sHoldingAreaName).
//   4. Place a named entity and a Coalition VON telephone at every command post (m_aCommandPostNames).
//   5. Give the command faction phone line spools.
//------------------------------------------------------------------------------------

enum CRF_ECommandHuntPhase
{
	WAITING,	//!< the round isn't live yet
	LIVE,		//!< no result yet
	DECIDED,	//!< a result was announced; the round goes on until an admin ends it
	ELIMINATION	//!< the command posts are linked: both sides respawned, the side wiped out loses
}

//! The round's result (replicated)
enum CRF_ECommandHuntOutcome
{
	HUNTERS_WON,
	COMMAND_WON,
	DRAW
}

//------------------------------------------------------------------------------------------------
[ComponentEditorProps(category: "Game Mode Component", description: "Command Hunt: one side captures the other side's player commanders, who try to wire their command posts together with field telephones.")]
class CRF_CommandHuntGamemodeComponentClass : SCR_BaseGameModeComponentClass {}

class CRF_CommandHuntGamemodeComponent : SCR_BaseGameModeComponent
{
	[Attribute("BLUFOR", UIWidgets.EditBox, "Faction key of the side that captures the commanders", category: "Command Hunt - Factions")]
	protected string m_sHunterFaction;

	[Attribute("OPFOR", UIWidgets.EditBox, "Faction key of the side with the commanders and the command posts", category: "Command Hunt - Factions")]
	protected string m_sCommandFaction;

	[Attribute("{B3182F73DBEACB7B}Prefabs/!Systems/!Characters/GS_Characters/Leadership/COA_COY.et", UIWidgets.ResourceNamePicker, "Character prefab of the commander slots: every player of the command faction on a slot with this prefab is a commander. Use a role nobody else on that faction has.", params: "et", category: "Command Hunt - Commanders")]
	protected ResourceName m_sCommanderPrefab;

	[Attribute("2", UIWidgets.EditBox, "Captured commanders the hunters need to win. 0: every commander slotted when the round goes live.", params: "0 20 1", category: "Command Hunt - Commanders")]
	protected int m_iCapturesToWin;

	[Attribute("hunt_holding_area", UIWidgets.EditBox, "Name of an entity at the holding area the commanders have to be brought to", category: "Command Hunt - Commanders")]
	protected string m_sHoldingAreaName;

	[Attribute("30", UIWidgets.EditBox, "Metres from the holding area entity (on the map, height ignored) a living commander has to be inside to be captured", params: "5 1000 1", category: "Command Hunt - Commanders")]
	protected float m_fHoldingRadius;

	[Attribute("", UIWidgets.Auto, "Names of the entities at the command posts. Each needs a Coalition VON telephone within the post radius.", category: "Command Hunt - Phone network")]
	protected ref array<string> m_aCommandPostNames;

	[Attribute("15", UIWidgets.EditBox, "Metres from a command post entity its telephone has to be within", params: "1 200 1", category: "Command Hunt - Phone network")]
	protected float m_fPostRadius;

	[Attribute("60", UIWidgets.EditBox, "Seconds every command post has to stay on one circuit for the command faction to win", params: "0 3600 1", category: "Command Hunt - Phone network")]
	protected int m_iNetworkHoldSeconds;

	[Attribute("1", UIWidgets.CheckBox, "Tell the hunters how many command posts are linked whenever the number changes (they are never told where the posts are)", category: "Command Hunt - Phone network")]
	protected bool m_bReportNetworkToHunters;

	[Attribute("1", UIWidgets.CheckBox, "When the command posts are linked, the dead of both sides respawn and the side that is wiped out loses. Off: the command faction wins as soon as the posts are linked.", category: "Command Hunt - Phone network")]
	protected bool m_bEliminationAfterLink;

	[Attribute("75", UIWidgets.EditBox, "Minutes from the round going live until it is a draw. 0: no clock.", params: "0 600 1", category: "Command Hunt - Result")]
	protected int m_iTimeLimitMinutes;

	// Replicated: the pause-menu mission info
	[RplProp()]
	protected int m_iPhase;
	[RplProp()]
	protected CRF_ECommandHuntOutcome m_eOutcome;
	[RplProp()]
	protected int m_iCommanders;
	[RplProp()]
	protected int m_iNeeded;
	[RplProp()]
	protected int m_iCaptured;
	[RplProp()]
	protected int m_iKilled;
	[RplProp()]
	protected int m_iPosts;
	[RplProp()]
	protected int m_iLinked;
	[RplProp()]
	protected int m_iSecondsLeft = -1;

	// Server
	protected COA_Gamemode m_Gamemode;
	protected bool m_bRoundLive;
	protected bool m_bStopped;				//!< the mission left the game state
	protected bool m_bHolding;				//!< there is a holding area: captures are possible
	protected vector m_vHoldingArea;
	protected float m_fDeadline;			//!< world time (ms) of the draw, 0 = no clock
	protected float m_fNetworkSince;		//!< world time (ms) every post went on one circuit, 0 = not now
	protected float m_fEliminationFrom;		//!< world time (ms) the sides are counted from, after the respawn
	protected ref array<int> m_aAlive = {};	//!< scratch: one side's living players
	protected int m_iTicks;
	protected ref array<int> m_aCommanders = {};				//!< player ids
	protected ref set<int> m_aCounted = new set<int>();		//!< commanders already captured or killed
	protected ref array<vector> m_aPostPositions = {};
	protected ref array<int> m_aPostCircuits = {};				//!< scratch: circuit of each post's telephone this tick
	protected ref array<int> m_aPhoneIds = {};					//!< scratch: RplId of each telephone, -1 unusable
	protected ref array<int> m_aPhoneParents = {};				//!< scratch: union-find over the telephones
	protected ref array<int> m_aPhoneCircuitSizes = {};		//!< scratch: telephones per circuit, by root
	protected string m_sTaskCapture;
	protected string m_sTaskNetwork;

	protected static const int TICK_MS = 1000;
	protected static const int NETWORK_TICKS = 2;		//!< the circuits are read every this many ticks
	protected static const int ROSTER_TICKS = 30;		//!< late joiners on a commander slot are looked for this often
	protected static const int INFO_RESEND_SECONDS = 15;
	protected static const int ELIMINATION_TICKS = 5;			//!< the sides are counted every this many ticks
	protected static const int ELIMINATION_GRACE_MS = 45000;	//!< time for the respawned players to be back in a body
	protected static const string LOG = "[CRF_CommandHunt]";
	protected static const string MODE = "CommandHunt";

	//===================================================================================
	// LIFECYCLE
	//===================================================================================

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		if (!GetGame().InPlayMode() || !Replication.IsServer())
			return;

		// Polled: the Lobby managers may not exist yet this early
		GetGame().GetCallqueue().CallLater(WaitForRoundLive, 1000, true);
	}

	override void OnDelete(IEntity owner)
	{
		if (GetGame())
		{
			GetGame().GetCallqueue().Remove(WaitForRoundLive);
			GetGame().GetCallqueue().Remove(Tick);
		}

		if (m_Gamemode && m_Gamemode.GetOnStateChanged())
			m_Gamemode.GetOnStateChanged().Remove(OnGamemodeStateChanged);

		super.OnDelete(owner);
	}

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
		StartRound();
	}

	//! An admin ended the mission: stop watching
	protected void OnGamemodeStateChanged()
	{
		if (!m_Gamemode || m_Gamemode.m_GamemodeState == COA_EGamemodeState.GAME)
			return;

		m_bStopped = true;
		GetGame().GetCallqueue().Remove(Tick);
	}

	protected void StartRound()
	{
		if (m_bRoundLive)
			return;

		IEntity holdingArea = CRF_SpecialsHelper.FindNamedEntity(m_sHoldingAreaName, LOG);
		if (holdingArea)
		{
			m_bHolding = true;
			m_vHoldingArea = holdingArea.GetOrigin();
		}

		if (m_aCommandPostNames)
		{
			foreach (string postName : m_aCommandPostNames)
			{
				IEntity post = CRF_SpecialsHelper.FindNamedEntity(postName, LOG);
				if (post)
					m_aPostPositions.Insert(post.GetOrigin());
			}
		}

		FindCommanders();

		m_iPosts = m_aPostPositions.Count();
		if (m_iPosts < 2 && (!m_bHolding || m_aCommanders.IsEmpty()))
		{
			Print(LOG + " The round went live with no commanders to capture and fewer than two command posts: the mode is not running.", LogLevel.ERROR);
			return;
		}

		if (m_iPosts < 2)
			Print(LOG + " Fewer than two command posts: the phone network can't decide the round.", LogLevel.WARNING);
		if (!m_bHolding)
			Print(LOG + " No holding area: commanders can't be captured.", LogLevel.WARNING);
		else if (m_aCommanders.IsEmpty())
			Print(LOG + " The round went live with nobody on a commander slot.", LogLevel.WARNING);

		m_bRoundLive = true;
		UpdateNeeded();

		float now = GetGame().GetWorld().GetWorldTime();
		if (m_iTimeLimitMinutes > 0)
		{
			m_fDeadline = now + m_iTimeLimitMinutes * 60000;
			m_iSecondsLeft = m_iTimeLimitMinutes * 60;
		}

		m_iPhase = CRF_ECommandHuntPhase.LIVE;
		Replication.BumpMe();

		CreateTasks();

		string command = CRF_SpecialsHelper.GetFactionName(m_sCommandFaction);
		string hunters = CRF_SpecialsHelper.GetFactionName(m_sHunterFaction);
		CRF_RadioTransmissionEvents.PopupToFaction(m_sHunterFaction, "CAPTURE THE COMMANDERS",
			string.Format("%1 has %2 commanders in the field. Bring %3 of them to the holding area alive before they link their %4 command posts by telephone.", command, m_iCommanders, m_iNeeded, m_iPosts), 12);
		CRF_RadioTransmissionEvents.PopupToFaction(m_sCommandFaction, "LINK THE COMMAND POSTS",
			string.Format("Lay phone line until all %1 command posts are on one circuit. %2 is hunting your %3 commanders and needs %4 of them alive.", m_iPosts, hunters, m_iCommanders, m_iNeeded), 12);

		Print(string.Format("%1 Round live: %2 commanders, %3 needed, %4 command posts, %5 min.", LOG, m_iCommanders, m_iNeeded, m_iPosts, m_iTimeLimitMinutes), LogLevel.NORMAL);
		GetGame().GetCallqueue().CallLater(Tick, TICK_MS, true);
	}

	//===================================================================================
	// SERVER: COMMANDERS
	//===================================================================================

	//! Adds every living command faction player on a commander slot who isn't known yet
	protected void FindCommanders()
	{
		if (m_sCommanderPrefab.IsEmpty())
			return;

		array<int> players = {};
		CRF_SpecialsHelper.GetAlivePlayers(m_sCommandFaction, players);
		foreach (int playerId : players)
		{
			if (m_aCommanders.Contains(playerId))
				continue;

			IEntity entity = CRF_RadioTransmissionEvents.GetAlivePlayerEntity(playerId);
			if (!entity || !entity.GetPrefabData())
				continue;

			if (entity.GetPrefabData().GetPrefabName() != m_sCommanderPrefab)
				continue;

			m_aCommanders.Insert(playerId);
			if (m_bRoundLive)
				Print(string.Format("%1 %2 joined as a commander.", LOG, GetPlayerName(playerId)), LogLevel.NORMAL);
		}

		m_iCommanders = m_aCommanders.Count();
	}

	//! The captures the hunters need: the setting, never more than there are commanders, at least one
	protected void UpdateNeeded()
	{
		int needed = m_iCapturesToWin;
		if (needed <= 0 || needed > m_iCommanders)
			needed = m_iCommanders;

		m_iNeeded = Math.Max(1, needed);
	}

	protected void TickCommanders()
	{
		if (m_iTicks % ROSTER_TICKS == 0 && m_iPhase == CRF_ECommandHuntPhase.LIVE)
		{
			int before = m_iCommanders;
			FindCommanders();
			if (m_iCommanders != before)
			{
				UpdateNeeded();
				Replication.BumpMe();
				UpdateTasks();
			}
		}

		// Nobody is captured once the hunt has turned into the elimination
		if (!m_bHolding || m_iPhase == CRF_ECommandHuntPhase.ELIMINATION)
			return;

		foreach (int playerId : m_aCommanders)
		{
			if (m_aCounted.Contains(playerId))
				continue;

			IEntity entity = CRF_RadioTransmissionEvents.GetAlivePlayerEntity(playerId);
			if (!entity)
				continue;

			if (vector.DistanceXZ(entity.GetOrigin(), m_vHoldingArea) > m_fHoldingRadius)
				continue;

			m_aCounted.Insert(playerId);
			string name = GetPlayerName(playerId);
			CRF_SpecialsHelper.ExtractPlayer(playerId);
			CountCapture(name);
		}
	}

	protected void CountCapture(string name)
	{
		m_iCaptured++;
		Replication.BumpMe();
		UpdateTasks();

		HintAll("Commander captured", string.Format("%1 is in the holding area. Captured: %2 of %3 needed.", name, m_iCaptured, m_iNeeded));
		Print(string.Format("%1 Captured %2 of %3: %4", LOG, m_iCaptured, m_iNeeded, name), LogLevel.NORMAL);

		CheckResult();
	}

	protected void CheckResult()
	{
		if (m_iPhase != CRF_ECommandHuntPhase.LIVE)
			return;

		if (m_iCaptured >= m_iNeeded)
			Decide(CRF_ECommandHuntOutcome.HUNTERS_WON, string.Format("%1 captured %2 of %3 commanders.", CRF_SpecialsHelper.GetFactionName(m_sHunterFaction), m_iCaptured, m_iCommanders));
		else if (m_iCommanders - m_iKilled < m_iNeeded)
			Decide(CRF_ECommandHuntOutcome.COMMAND_WON, string.Format("Too many commanders died to capture %1: %2 of %3 are dead.", m_iNeeded, m_iKilled, m_iCommanders));
	}

	override void OnPlayerKilled(notnull SCR_InstigatorContextData instigatorContextData)
	{
		super.OnPlayerKilled(instigatorContextData);

		if (!Replication.IsServer() || !m_bRoundLive || m_bStopped || m_iPhase == CRF_ECommandHuntPhase.ELIMINATION)
			return;

		int victimId = instigatorContextData.GetVictimPlayerID();
		if (victimId <= 0 || m_aCounted.Contains(victimId) || !m_aCommanders.Contains(victimId))
			return;

		m_aCounted.Insert(victimId);
		m_iKilled++;
		Replication.BumpMe();
		UpdateTasks();

		string name = GetPlayerName(victimId);
		HintAll("Commander killed", string.Format("%1 is dead. Killed: %2. Captured: %3 of %4 needed.", name, m_iKilled, m_iCaptured, m_iNeeded));
		Print(string.Format("%1 Commander killed (%2 so far): %3", LOG, m_iKilled, name), LogLevel.NORMAL);

		CheckResult();
	}

	protected string GetPlayerName(int playerId)
	{
		if (playerId <= 0)
			return "A commander";

		string name = GetGame().GetPlayerManager().GetPlayerName(playerId);
		if (name.IsEmpty())
			return "A commander";

		return name;
	}

	//===================================================================================
	// SERVER: THE PHONE NETWORK
	//===================================================================================

	//! Root of a telephone in the scratch union-find (m_aPhoneParents)
	protected int FindPhoneRoot(int index)
	{
		while (m_aPhoneParents[index] != index)
			index = m_aPhoneParents[index];

		return index;
	}

	protected void JoinPhones(int a, int b)
	{
		if (a < 0 || b < 0)
			return;

		int rootA = FindPhoneRoot(a);
		int rootB = FindPhoneRoot(b);
		if (rootA != rootB)
			m_aPhoneParents[rootB] = rootA;
	}

	//! Works the circuits out from the telephones and lines themselves, so it doesn't depend on which
	//! Coalition VON build is loaded: telephones joined by whole lines, or sharing a pre-wired network
	//! number above 0, are one circuit. Fills m_aPhoneIds / m_aPhoneParents (same order as network.m_aPhones,
	//! -1 for a telephone that can't be used).
	protected void ComputeCircuits(notnull CVON_TelephoneNetworkComponent network)
	{
		m_aPhoneIds.Clear();
		m_aPhoneParents.Clear();
		m_aPhoneCircuitSizes.Clear();

		foreach (int index, CVON_TelephoneComponent phone : network.m_aPhones)
		{
			int id = -1;
			if (phone && phone.GetOwner())
			{
				RplId rplId = phone.GetRplId();
				if (rplId != RplId.Invalid())
					id = rplId;
			}

			m_aPhoneIds.Insert(id);
			m_aPhoneParents.Insert(index);
			m_aPhoneCircuitSizes.Insert(0);
		}

		// Pre-wired networks: the first telephone of each number is joined to the later ones
		int count = m_aPhoneIds.Count();
		for (int a = 0; a < count; a++)
		{
			if (m_aPhoneIds[a] < 0 || network.m_aPhones[a].m_iPrewiredNetwork <= 0)
				continue;

			for (int b = a + 1; b < count; b++)
			{
				if (m_aPhoneIds[b] >= 0 && network.m_aPhones[b].m_iPrewiredNetwork == network.m_aPhones[a].m_iPrewiredNetwork)
					JoinPhones(a, b);
			}
		}

		foreach (CVON_PhoneLine line : network.m_aLines)
		{
			if (!line || !line.IsLive())
				continue;

			int phoneA = line.m_PhoneA;
			int phoneB = line.m_PhoneB;
			JoinPhones(m_aPhoneIds.Find(phoneA), m_aPhoneIds.Find(phoneB));
		}

		for (int i = 0; i < count; i++)
		{
			if (m_aPhoneIds[i] < 0)
				continue;

			int root = FindPhoneRoot(i);
			m_aPhoneCircuitSizes[root] = m_aPhoneCircuitSizes[root] + 1;
		}
	}

	//! How many command posts are on the biggest circuit. A post counts through the nearest telephone
	//! within its radius that is joined to at least one other telephone. Circuits are numbered root + 1.
	protected int CountLinkedPosts()
	{
		CVON_TelephoneNetworkComponent network = CVON_TelephoneNetworkComponent.GetInstance();
		if (!network)
			return 0;

		ComputeCircuits(network);

		m_aPostCircuits.Clear();
		foreach (vector postPosition : m_aPostPositions)
		{
			int postCircuit = 0;
			float best = m_fPostRadius;
			foreach (int phoneIndex, CVON_TelephoneComponent postPhone : network.m_aPhones)
			{
				if (m_aPhoneIds[phoneIndex] < 0)
					continue;

				int phoneRoot = FindPhoneRoot(phoneIndex);
				if (m_aPhoneCircuitSizes[phoneRoot] < 2)
					continue;

				float distance = vector.DistanceXZ(postPhone.GetOwner().GetOrigin(), postPosition);
				if (distance > best)
					continue;

				best = distance;
				postCircuit = phoneRoot + 1;
			}

			m_aPostCircuits.Insert(postCircuit);
		}

		int linked = 0;
		foreach (int circuit : m_aPostCircuits)
		{
			if (circuit == 0)
				continue;

			int same = 0;
			foreach (int other : m_aPostCircuits)
			{
				if (other == circuit)
					same++;
			}

			if (same > linked)
				linked = same;
		}

		// One post on a circuit of its own is linked to no other post
		if (linked < 2)
			return 0;

		return linked;
	}

	protected void TickNetwork(float now)
	{
		if (m_iPosts < 2)
			return;

		int linked = CountLinkedPosts();
		if (linked != m_iLinked)
		{
			m_iLinked = linked;
			Replication.BumpMe();
			UpdateTasks();

			string text = string.Format("%1 of %2 command posts are on one circuit.", linked, m_iPosts);
			Hint(m_sCommandFaction, "Phone network", text);
			if (m_bReportNetworkToHunters)
				Hint(m_sHunterFaction, "Signals intelligence", text);
			Print(string.Format("%1 %2", LOG, text), LogLevel.NORMAL);
		}

		if (m_iPhase != CRF_ECommandHuntPhase.LIVE)
			return;

		if (linked < m_iPosts)
		{
			m_fNetworkSince = 0;
			return;
		}

		if (m_fNetworkSince == 0)
		{
			m_fNetworkSince = now;
			if (m_iNetworkHoldSeconds > 0)
			{
				Hint(m_sCommandFaction, "Phone network", string.Format("Every command post is linked. Keep the lines whole for %1 seconds.", m_iNetworkHoldSeconds));
				if (m_bReportNetworkToHunters)
					Hint(m_sHunterFaction, "Signals intelligence", string.Format("Every command post is linked. Cut a line within %1 seconds.", m_iNetworkHoldSeconds));
			}
		}

		if (now - m_fNetworkSince < m_iNetworkHoldSeconds * 1000)
			return;

		if (m_bEliminationAfterLink)
			StartElimination(now);
		else
			Decide(CRF_ECommandHuntOutcome.COMMAND_WON, string.Format("%1 linked all %2 command posts by telephone.", CRF_SpecialsHelper.GetFactionName(m_sCommandFaction), m_iPosts));
	}

	//===================================================================================
	// SERVER: THE ELIMINATION
	//===================================================================================

	//! The command posts are linked: the hunt is over, the dead of both sides come back (captured
	//! commanders too: their slots count as dead) and the side that is wiped out loses
	protected void StartElimination(float now)
	{
		if (m_iPhase != CRF_ECommandHuntPhase.LIVE)
			return;

		m_iPhase = CRF_ECommandHuntPhase.ELIMINATION;
		m_fDeadline = 0;
		m_iSecondsLeft = -1;
		m_fEliminationFrom = now + ELIMINATION_GRACE_MS;
		Replication.BumpMe();

		COA_RespawnManager respawnManager = COA_RespawnManager.GetInstance();
		if (respawnManager)
		{
			respawnManager.RespawnSide(m_sHunterFaction);
			respawnManager.RespawnSide(m_sCommandFaction);
		}

		string command = CRF_SpecialsHelper.GetFactionName(m_sCommandFaction);
		string hunters = CRF_SpecialsHelper.GetFactionName(m_sHunterFaction);
		CRF_ObjectiveTasks.SetText(m_sTaskCapture, string.Format("Eliminate %1", command), "The command posts are linked and the hunt is over. Both sides have their dead back. The side that is wiped out loses.");
		CRF_ObjectiveTasks.SetText(m_sTaskNetwork, string.Format("Eliminate %1", hunters), "The command posts are linked. Both sides have their dead back. The side that is wiped out loses.");

		CRF_RadioTransmissionEvents.PopupToFaction(m_sHunterFaction, "COMMAND POSTS LINKED",
			string.Format("The hunt is over. Both sides have their dead back. Wipe out %1.", command), 12);
		CRF_RadioTransmissionEvents.PopupToFaction(m_sCommandFaction, "COMMAND POSTS LINKED",
			string.Format("The network is up. Both sides have their dead back. Wipe out %1.", hunters), 12);

		string message = string.Format("Command Hunt: all %1 command posts are linked. Both sides respawned; the side that is wiped out loses.", m_iPosts);
		Print(string.Format("%1 %2", LOG, message), LogLevel.NORMAL);

		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (broadcastManager)
			broadcastManager.LogAdminAction(message, -1, false, COA_EAdminLogLevel.High);
	}

	protected void TickElimination(float now)
	{
		if (now < m_fEliminationFrom)
			return;

		CRF_SpecialsHelper.GetAlivePlayers(m_sHunterFaction, m_aAlive);
		int hunters = m_aAlive.Count();
		CRF_SpecialsHelper.GetAlivePlayers(m_sCommandFaction, m_aAlive);
		int command = m_aAlive.Count();

		if (hunters > 0 && command > 0)
			return;

		if (hunters == 0 && command == 0)
			Decide(CRF_ECommandHuntOutcome.DRAW, "Both sides were wiped out.");
		else if (command == 0)
			Decide(CRF_ECommandHuntOutcome.HUNTERS_WON, string.Format("%1 was wiped out.", CRF_SpecialsHelper.GetFactionName(m_sCommandFaction)));
		else
			Decide(CRF_ECommandHuntOutcome.COMMAND_WON, string.Format("%1 was wiped out.", CRF_SpecialsHelper.GetFactionName(m_sHunterFaction)));
	}

	//===================================================================================
	// SERVER: THE ROUND
	//===================================================================================

	protected void Tick()
	{
		if (m_bStopped)
			return;

		m_iTicks++;
		float now = GetGame().GetWorld().GetWorldTime();

		TickCommanders();

		if (m_iTicks % NETWORK_TICKS == 0)
			TickNetwork(now);

		if (m_iPhase == CRF_ECommandHuntPhase.LIVE && m_fDeadline > 0)
			TickClock(now);
		else if (m_iPhase == CRF_ECommandHuntPhase.ELIMINATION && m_iTicks % ELIMINATION_TICKS == 0)
			TickElimination(now);
	}

	protected void TickClock(float now)
	{
		int secondsLeft = Math.Max(0, Math.Ceil((m_fDeadline - now) / 1000));
		if (secondsLeft <= 0)
		{
			m_iSecondsLeft = 0;
			Replication.BumpMe();
			Decide(CRF_ECommandHuntOutcome.DRAW, string.Format("%1 minutes are up. Captured: %2 of %3 needed. Command posts linked: %4 of %5.", m_iTimeLimitMinutes, m_iCaptured, m_iNeeded, m_iLinked, m_iPosts));
			return;
		}

		if (m_iSecondsLeft - secondsLeft >= INFO_RESEND_SECONDS || secondsLeft <= 60)
		{
			m_iSecondsLeft = secondsLeft;
			Replication.BumpMe();
		}
	}

	//===================================================================================
	// SERVER: HINTS
	//===================================================================================

	//! A hint card ("[title] text") for one faction's players
	protected void Hint(string factionKey, string title, string text)
	{
		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (broadcastManager && !factionKey.IsEmpty())
			broadcastManager.SendHint(string.Format("[%1] %2", title, text), -1, factionKey);
	}

	protected void HintAll(string title, string text)
	{
		Hint(m_sHunterFaction, title, text);
		Hint(m_sCommandFaction, title, text);
	}

	//===================================================================================
	// SERVER: TASKS AND THE RESULT
	//===================================================================================

	//! No positions: the commanders and the command posts are secrets and tasks reach every client
	protected void CreateTasks()
	{
		m_sTaskCapture = CRF_ObjectiveTasks.MakeId(MODE, "Capture", m_sHunterFaction);
		CRF_ObjectiveTasks.Create(m_sTaskCapture, m_sHunterFaction, "Capture the commanders", DescribeCaptureTask(),
			CRF_ObjectiveTasks.ICON_CAPTURE, SCR_ETaskState.FAILED);

		m_sTaskNetwork = CRF_ObjectiveTasks.MakeId(MODE, "Network", m_sCommandFaction);
		CRF_ObjectiveTasks.Create(m_sTaskNetwork, m_sCommandFaction, "Link the command posts", DescribeNetworkTask(),
			CRF_ObjectiveTasks.ICON_DEFEND, SCR_ETaskState.FAILED);
	}

	protected string DescribeCaptureTask()
	{
		return string.Format("Bring %1 of the %2 commanders to the holding area alive. Captured: %3. Killed: %4.", m_iNeeded, m_iCommanders, m_iCaptured, m_iKilled);
	}

	//! The linked count stays out of this text when the hunters aren't told it: tasks reach every client
	protected string DescribeNetworkTask()
	{
		if (!m_bReportNetworkToHunters)
			return string.Format("Lay phone line until all %1 command posts are on one circuit. Keep your commanders out of enemy hands.", m_iPosts);

		return string.Format("Lay phone line until all %1 command posts are on one circuit. Linked: %2. Keep your commanders out of enemy hands.", m_iPosts, m_iLinked);
	}

	protected void UpdateTasks()
	{
		if (m_iPhase != CRF_ECommandHuntPhase.LIVE)
			return;

		CRF_ObjectiveTasks.SetText(m_sTaskCapture, "Capture the commanders", DescribeCaptureTask());
		CRF_ObjectiveTasks.SetProgress(m_sTaskCapture, m_iCaptured / Math.Max(m_iNeeded, 1.0));
		CRF_ObjectiveTasks.SetText(m_sTaskNetwork, "Link the command posts", DescribeNetworkTask());
		if (m_bReportNetworkToHunters)
			CRF_ObjectiveTasks.SetProgress(m_sTaskNetwork, m_iLinked / Math.Max(m_iPosts, 1.0));
	}

	//! The first result is final. It is announced and logged to the admins; the round goes on until an
	//! admin ends the mission (the mode never ends it).
	protected void Decide(CRF_ECommandHuntOutcome outcome, string reason)
	{
		if (m_iPhase != CRF_ECommandHuntPhase.LIVE && m_iPhase != CRF_ECommandHuntPhase.ELIMINATION)
			return;

		m_iPhase = CRF_ECommandHuntPhase.DECIDED;
		m_eOutcome = outcome;
		Replication.BumpMe();

		string winner;	// empty: a draw
		if (outcome == CRF_ECommandHuntOutcome.HUNTERS_WON)
			winner = m_sHunterFaction;
		else if (outcome == CRF_ECommandHuntOutcome.COMMAND_WON)
			winner = m_sCommandFaction;

		map<string, string> taskIds = new map<string, string>();
		taskIds.Set(m_sHunterFaction, m_sTaskCapture);
		taskIds.Set(m_sCommandFaction, m_sTaskNetwork);
		CRF_ObjectiveTasks.Resolve(taskIds, winner);

		AnnounceResult(winner, reason);

		string result = "a draw";
		if (!winner.IsEmpty())
			result = string.Format("%1 wins", CRF_SpecialsHelper.GetFactionName(winner));
		string message = string.Format("Command Hunt decided: %1. %2 End the mission from the admin menu.", result, reason);
		Print(string.Format("%1 %2", LOG, message), LogLevel.NORMAL);

		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (broadcastManager)
			broadcastManager.LogAdminAction(message, -1, false, COA_EAdminLogLevel.High);
	}

	//! winner empty: a draw
	protected void AnnounceResult(string winner, string reason)
	{
		string neutralTitle = "DRAW";
		if (!winner.IsEmpty())
			neutralTitle = string.Format("Winner: %1", CRF_SpecialsHelper.GetFactionName(winner));

		array<int> playerIds = {};
		GetGame().GetPlayerManager().GetPlayers(playerIds);
		foreach (int playerId : playerIds)
		{
			string faction = CRF_RadioTransmissionEvents.GetPlayerFactionKey(playerId);
			string title = neutralTitle;
			if (!winner.IsEmpty() && faction == winner)
				title = "VICTORY";
			else if (!winner.IsEmpty() && (faction == m_sHunterFaction || faction == m_sCommandFaction))
				title = "DEFEAT";

			CRF_RadioTransmissionEvents.PopupToPlayer(playerId, title, reason + " The mission goes on until an admin ends it.", 12);
		}
	}

	//===================================================================================
	// EVERY MACHINE
	//===================================================================================

	//! Pause menu mission info (CRF_MissionInfo hook), from replicated values
	override void CRF_AppendMissionInfo(notnull array<string> lines)
	{
		if (m_iPhase == CRF_ECommandHuntPhase.WAITING)
		{
			lines.Insert("Command Hunt: starts when the round goes live");
			return;
		}

		lines.Insert(string.Format("Commanders: %1 of %2 needed captured, %3 killed (of %4)", m_iCaptured, m_iNeeded, m_iKilled, m_iCommanders));

		if (m_iPosts >= 2 && (m_bReportNetworkToHunters || CRF_SpecialsHelper.GetLocalFactionKey() == m_sCommandFaction))
			lines.Insert(string.Format("Command posts: %1 of %2 on one circuit", m_iLinked, m_iPosts));

		if (m_iPhase == CRF_ECommandHuntPhase.DECIDED)
		{
			if (m_eOutcome == CRF_ECommandHuntOutcome.DRAW)
			{
				lines.Insert("Command Hunt: decided, a draw");
				return;
			}

			string winner = CRF_SpecialsHelper.GetFactionName(m_sCommandFaction);
			if (m_eOutcome == CRF_ECommandHuntOutcome.HUNTERS_WON)
				winner = CRF_SpecialsHelper.GetFactionName(m_sHunterFaction);
			lines.Insert(string.Format("Command Hunt: decided, %1 won", winner));
			return;
		}

		if (m_iPhase == CRF_ECommandHuntPhase.ELIMINATION)
		{
			lines.Insert("Command Hunt: command posts linked, the side that is wiped out loses");
			return;
		}

		if (m_iSecondsLeft >= 0)
			lines.Insert(string.Format("Command Hunt: %1 left", CRF_SpecialsHelper.FormatSeconds(m_iSecondsLeft)));
	}

	//------------------------------------------------------------------------------------------------
	//! Admin menu, Mission Settings tab (see COA_MissionSettings)
	override void COA_GetMissionSettings(notnull COA_MissionSettings settings)
	{
		super.COA_GetMissionSettings(settings);

		settings.SetGroup("Command Hunt");
		settings.AddFloat("m_fHoldingRadius", "Holding radius", m_fHoldingRadius);
		settings.AddFloat("m_fPostRadius", "Post radius", m_fPostRadius);
		settings.AddInt("m_iNetworkHoldSeconds", "Network hold (seconds)", m_iNetworkHoldSeconds);
		settings.AddBool("m_bReportNetworkToHunters", "Report network to hunters", m_bReportNetworkToHunters);
		settings.AddBool("m_bEliminationAfterLink", "Elimination after link", m_bEliminationAfterLink);
		settings.AddInt("m_iCapturesToWin", "Captures to win", m_iCapturesToWin, COA_EMissionSettingLock.NEVER, "How many commanders the hunters have to capture. 0 = all of them. The round is decided at once when the number is already reached.");
		settings.AddInt("m_iTimeLimitMinutes", "Time limit (minutes)", m_iTimeLimitMinutes, COA_EMissionSettingLock.NEVER, "The running clock moves by the minutes you add or take away. Less than has already passed ends the round. 0 = no limit.");
	}

	//------------------------------------------------------------------------------------------------
	override bool COA_SetMissionSetting(string name, float value)
	{
		switch (name)
		{
			case "m_fHoldingRadius": m_fHoldingRadius = value; return true;
			case "m_fPostRadius": m_fPostRadius = value; return true;
			case "m_iNetworkHoldSeconds": m_iNetworkHoldSeconds = value; return true;
			case "m_bReportNetworkToHunters": m_bReportNetworkToHunters = value != 0; return true;
			case "m_bEliminationAfterLink": m_bEliminationAfterLink = value != 0; return true;
			case "m_iCapturesToWin":
			{
				m_iCapturesToWin = value;

				if (Replication.IsServer() && m_iPhase == CRF_ECommandHuntPhase.LIVE)
				{
					UpdateNeeded();
					Replication.BumpMe();
					UpdateTasks();
					CheckResult();
				}

				return true;
			}
			case "m_iTimeLimitMinutes":
			{
				int oldMinutes = m_iTimeLimitMinutes;
				m_iTimeLimitMinutes = value;

				// The round's clock is already running
				if (Replication.IsServer() && m_iPhase == CRF_ECommandHuntPhase.LIVE)
				{
					m_fDeadline = CRF_SpecialsHelper.MoveDeadline(m_fDeadline, oldMinutes, m_iTimeLimitMinutes);
					m_iSecondsLeft = CRF_SpecialsHelper.GetSecondsUntil(m_fDeadline);
					Replication.BumpMe();
				}

				return true;
			}
		}

		return super.COA_SetMissionSetting(name, value);
	}
}
