//------------------------------------------------------------------------------------
// CRF_FireMissionGamemodeComponent: observer teams find targets only they know about and call another
// faction's artillery onto them
//
// Three sides: the observer faction (patrols), the gun faction (the battery, on the observers' side) and
// optionally an enemy faction that owns the target sites.
//   - A target is a named entity (CRF_FireMissionTarget.m_sEntityName) given to one observer team
//     (m_sTeam, the start of the team's group callsign). Only that team gets it on the map: a search
//     circle with the target somewhere inside (m_fSearchRadius), or the exact spot with the radius at 0.
//     The gun faction gets nothing on the map, so the team has to find the target and send its position.
//   - A shell fired by a gun faction player from a turret (howitzer, mortar tube with a seat) is followed
//     to where it lands. Landing within m_fHitRadius of an open target is a hit; m_iHitsToDestroy hits
//     destroy the target. Nothing else destroys one.
//   - The observers and the guns win together with m_iTargetsToWin targets destroyed.
//   - A team with nobody left alive loses its open targets: nobody else can see them. When too few
//     targets are left to reach the number, or m_iTimeLimitMinutes run out, the enemy faction wins.
//   - Teams with nobody slotted when the round goes live are left out, with their targets.
//   - Prisoners (m_bPrisoners): an observer who is killed before the result comes back after
//     m_iPrisonerRespawnSeconds at the prisoner camp (m_sPrisonerCampName), stripped of everything but
//     clothes and tied up (ACE Captives). A prisoner sees no targets and doesn't keep a team alive. A
//     prisoner who dies is dead.
//   - Rescue: when the observers have won and prisoners are alive, a secondary objective starts. The camp
//     goes on the observers' map; they free the prisoners (ACE release), arm them and bring them to the
//     extraction point (m_sExtractionName). A prisoner inside m_fExtractionRadius with a weapon is out.
//     It ends when no prisoner is left in the field or after m_iRescueMinutes, and is announced separately.
//   - The mode never ends the round. The first result is final: it is announced to everyone and logged to
//     the admins, and play goes on until an admin ends it.
// Only living players count; AI is ignored.
//
// Setup for mission makers (guide: !Docs/MissionMaking/Gamemodes/CRF_FIRE_MISSION_MISSION_MAKERS_GUIDE.md):
//   1. Add this component to the COA_Lobby gamemode entity.
//   2. Place a named entity at every target and list it in m_aTargets with the callsign of its team.
//   3. Give the gun faction turret artillery and ammunition, and both factions a radio net.
//------------------------------------------------------------------------------------

enum CRF_EFireMissionPhase
{
	WAITING,	//!< the round isn't live yet
	LIVE,		//!< no result yet
	DECIDED,	//!< a result was announced; the round goes on until an admin ends it
	RESCUE		//!< the observers won and are getting their prisoners out (secondary objective)
}

//! The round's result (replicated)
enum CRF_EFireMissionOutcome
{
	OBSERVERS_WON,
	ENEMY_WON
}

//! A target's state (replicated, one per entry of m_aTargets)
enum CRF_EFireMissionTargetState
{
	OPEN,
	DESTROYED,
	LOST,		//!< its team is dead: nobody can see it any more
	UNUSED		//!< its team had nobody slotted when the round went live, or its entity is missing
}

//------------------------------------------------------------------------------------------------
[BaseContainerProps(), SCR_BaseContainerCustomTitleFields({"m_sTeam", "m_sLabel"}, "%1: %2")]
class CRF_FireMissionTarget
{
	[Attribute("", UIWidgets.EditBox, "Name of the entity at the target")]
	string m_sEntityName;

	[Attribute("", UIWidgets.EditBox, "Start of the group callsign of the observer team this target belongs to (for example RT ANVIL). Empty: every observer sees it.")]
	string m_sTeam;

	[Attribute("Target", UIWidgets.EditBox, "What the team is told to look for (for example Ammunition cache). Shown on the team's map and in its hints.")]
	string m_sLabel;
}

//------------------------------------------------------------------------------------------------
//! Server: a shell in flight
class CRF_FireMissionShell
{
	IEntity m_Shell;
	ProjectileMoveComponent m_Move;
	int m_iPlayerId;		//!< who fired it, 0 until known
	vector m_vPosition;		//!< last sample
	vector m_vVelocity;		//!< last sample
	float m_fFired;			//!< world time (ms)
	float m_fStill;			//!< world time (ms) it was first seen lying still, 0 = moving
}

//------------------------------------------------------------------------------------------------
[ComponentEditorProps(category: "Game Mode Component", description: "Fire Mission: observer teams find targets only they can see and call another faction's artillery onto them.")]
class CRF_FireMissionGamemodeComponentClass : SCR_BaseGameModeComponentClass {}

class CRF_FireMissionGamemodeComponent : SCR_BaseGameModeComponent
{
	[Attribute("BLUFOR", UIWidgets.EditBox, "Faction key of the observer teams", category: "Fire Mission - Factions")]
	protected string m_sObserverFaction;

	[Attribute("INDFOR", UIWidgets.EditBox, "Faction key of the side with the artillery. It wins and loses with the observers.", category: "Fire Mission - Factions")]
	protected string m_sGunFaction;

	[Attribute("OPFOR", UIWidgets.EditBox, "Faction key of the side that owns the targets. Empty: nobody (the round is only won or failed).", category: "Fire Mission - Factions")]
	protected string m_sEnemyFaction;

	[Attribute("", UIWidgets.Object, "The targets", category: "Fire Mission - Targets")]
	protected ref array<ref CRF_FireMissionTarget> m_aTargets;

	[Attribute("0", UIWidgets.EditBox, "Destroyed targets the observers and guns need to win. 0: every target in play.", params: "0 50 1", category: "Fire Mission - Targets")]
	protected int m_iTargetsToWin;

	[Attribute("30", UIWidgets.EditBox, "Metres from the target entity (on the map, height ignored) a shell has to land within to be a hit", params: "1 500 1", category: "Fire Mission - Targets")]
	protected float m_fHitRadius;

	[Attribute("3", UIWidgets.EditBox, "Hits that destroy a target", params: "1 100 1", category: "Fire Mission - Targets")]
	protected int m_iHitsToDestroy;

	[Attribute("1", UIWidgets.CheckBox, "Only shells fired from a turret seat count (howitzers, crewed mortars). Off: anything a gun faction player fires or throws is followed, small arms included.", category: "Fire Mission - Targets")]
	protected bool m_bTurretsOnly;

	[Attribute("1", UIWidgets.CheckBox, "Tell the target's team about every hit and how many are still needed", category: "Fire Mission - Targets")]
	protected bool m_bReportHits;

	[Attribute("{DDDDBEC77B49A995}Prefabs/Systems/Explosions/Wrapper_Bomb_Huge.et", UIWidgets.ResourceNamePicker, "Spawned on a target when it is destroyed (a secondary explosion). Empty: nothing.", params: "et", category: "Fire Mission - Targets")]
	protected ResourceName m_sDestroyedEffect;

	[Attribute("150", UIWidgets.EditBox, "Radius in metres of the search circle a team gets for each of its targets. The target is somewhere inside, never at the centre. 0: the team gets the exact spot.", params: "0 2000 5", category: "Fire Mission - Map")]
	protected float m_fSearchRadius;

	[Attribute("1", UIWidgets.CheckBox, "The enemy faction sees every target site on its map, at the exact spot", category: "Fire Mission - Map")]
	protected bool m_bShowTargetsToEnemy;

	[Attribute("{428583D4284BC412}UI/Textures/Editor/EditableEntities/Waypoints/EditableEntity_Waypoint_SearchAndDestroy.edds", UIWidgets.ResourcePickerThumbnail, "Map marker icon of a target", "edds", category: "Fire Mission - Map")]
	protected ResourceName m_sMarkerIcon;

	[Attribute("{B1A844B7FEF4BC41}PrefabsMissionMaking/Markers/ShapeMarkers/ShapeMarker_Base.et", UIWidgets.ResourceNamePicker, "Marker entity of the search circle. Must be a COA_ShapeMarker.", params: "et", category: "Fire Mission - Map")]
	protected ResourceName m_sSearchMarkerPrefab;

	[Attribute("60", UIWidgets.EditBox, "Minutes from the round going live until the enemy faction wins. 0: no clock.", params: "0 600 1", category: "Fire Mission - Result")]
	protected int m_iTimeLimitMinutes;

	[Attribute("0", UIWidgets.CheckBox, "An observer killed before the result respawns once as an unarmed prisoner at the prisoner camp. After an observer win the others can free, arm and extract them (secondary objective).", category: "Fire Mission - Prisoners")]
	protected bool m_bPrisoners;

	[Attribute("fm_pow_camp", UIWidgets.EditBox, "Name of the entity prisoners respawn at. It needs an RplComponent: use a spawn point of a faction the mission doesn't play.", category: "Fire Mission - Prisoners")]
	protected string m_sPrisonerCampName;

	[Attribute("15", UIWidgets.EditBox, "Seconds between an observer's death and their respawn as a prisoner", params: "3 600 1", category: "Fire Mission - Prisoners")]
	protected int m_iPrisonerRespawnSeconds;

	[Attribute("1", UIWidgets.CheckBox, "Tie prisoners up (ACE Captives). They stay put until somebody releases them.", category: "Fire Mission - Prisoners")]
	protected bool m_bRestrainPrisoners;

	[Attribute("fm_extraction", UIWidgets.EditBox, "Name of the entity at the extraction point of the rescue", category: "Fire Mission - Prisoners")]
	protected string m_sExtractionName;

	[Attribute("40", UIWidgets.EditBox, "Metres from the extraction entity (on the map) an armed prisoner has to be inside to be out", params: "5 1000 1", category: "Fire Mission - Prisoners")]
	protected float m_fExtractionRadius;

	[Attribute("25", UIWidgets.EditBox, "Minutes the rescue runs after the observers' win. 0: until no prisoner is left in the field.", params: "0 600 1", category: "Fire Mission - Prisoners")]
	protected int m_iRescueMinutes;

	// Replicated. Positions reach every client, whatever its faction: the map only draws its own.
	[RplProp()]
	protected int m_iPhase;
	[RplProp()]
	protected CRF_EFireMissionOutcome m_eOutcome;
	[RplProp()]
	protected ref array<int> m_aStates = {};				//!< CRF_EFireMissionTargetState per target
	[RplProp()]
	protected ref array<int> m_aHits = {};					//!< hits per target
	[RplProp()]
	protected ref array<vector> m_aSearchCentres = {};		//!< per target: centre of the team's search circle
	[RplProp()]
	protected ref array<vector> m_aSitePositions = {};		//!< per target: the exact spot, only filled for the enemy's markers
	[RplProp()]
	protected int m_iInPlay;
	[RplProp()]
	protected int m_iNeeded;
	[RplProp()]
	protected int m_iDestroyed;
	[RplProp()]
	protected int m_iLost;
	[RplProp()]
	protected int m_iSecondsLeft = -1;
	[RplProp()]
	protected ref array<int> m_aPrisoners = {};			//!< player ids of everyone taken prisoner
	[RplProp()]
	protected int m_iPrisonersHeld;							//!< prisoners alive and not extracted
	[RplProp()]
	protected int m_iPrisonersOut;							//!< prisoners extracted with a weapon
	[RplProp()]
	protected vector m_vRescueCamp;							//!< set when the rescue starts, for the observers' map
	[RplProp()]
	protected vector m_vRescueExtraction;

	// Server
	protected COA_Gamemode m_Gamemode;
	protected bool m_bRoundLive;
	protected bool m_bStopped;										//!< the mission left the game state
	protected float m_fDeadline;									//!< world time (ms), 0 = no clock
	protected int m_iTicks;
	protected ref array<vector> m_aTargetPositions = {};			//!< per target: the exact spot
	protected ref array<string> m_aTeams = {};						//!< distinct team keys (lower case) with targets in play
	protected ref array<int> m_aTeamEmptyChecks = {};				//!< per team: checks in a row with nobody alive
	protected ref array<int> m_aScratchPlayers = {};
	protected ref array<IEntity> m_aHooked = {};					//!< gun faction characters with the shot handler on
	protected ref array<ref CRF_FireMissionShell> m_aShells = {};
	protected bool m_bShellTick;
	protected string m_sTaskObservers;
	protected string m_sTaskGuns;
	protected string m_sTaskEnemy;
	protected string m_sTaskRescue;
	protected string m_sTaskGuard;
	protected bool m_bPrisonerCamp;									//!< the camp entity was found: prisoners are on
	protected RplId m_PrisonerCampRplId;
	protected vector m_vPrisonerCamp;
	protected vector m_vExtraction;
	protected ref set<int> m_aPrisonersDone = new set<int>();		//!< prisoners who died or were extracted
	protected ref set<int> m_aPrisonersInCamp = new set<int>();	//!< prisoners who got their body in the camp
	protected ref set<int> m_aPrisonersWarned = new set<int>();		//!< told once that they need a weapon to extract
	protected int m_iRescueTotal;									//!< prisoners alive when the rescue started

	// Every machine
	protected ref array<string> m_aTeamKeys = {};					//!< per target: m_sTeam in lower case

	// Client
	protected ref CRF_SpecialsMarkerSet m_Markers;
	protected ref array<IEntity> m_aCircles = {};					//!< per target: the local search circle, null = none
	protected string m_sLocalTeam;

	protected static CRF_FireMissionGamemodeComponent s_Instance;

	protected static const int TICK_MS = 1000;
	protected static const int SHELL_TICK_MS = 100;			//!< only runs while a shell is in the air
	protected static const int ROSTER_TICKS = 15;			//!< gun faction players are (re)hooked this often
	protected static const int TEAM_TICKS = 5;				//!< the teams are counted this often
	protected static const int TEAM_EMPTY_CHECKS = 2;		//!< checks in a row with nobody alive before a team is gone
	protected static const int INFO_RESEND_SECONDS = 15;
	protected static const int CLIENT_REFRESH_MS = 2000;
	protected static const int PRISONER_PREPARE_MS = 4000;	//!< after the respawn: the gearscript has run by then
	protected static const int PRISONER_RETRIES = 5;
	protected static const int SHELL_MAX_MS = 180000;		//!< a shell followed longer than this is dropped
	protected static const int SHELL_STILL_MS = 1500;		//!< a shell lying still this long has landed (a dud)
	protected static const float SEARCH_OFFSET = 0.75;		//!< the circle's centre is up to this share of the radius off the target
	protected static const float GRAVITY = 9.81;
	protected static const int IMPACT_STEPS = 20;			//!< 10 ms each: two shell ticks
	protected static const string SHOT_EVENT = "OnProjectileShot";
	protected static const string LOG = "[CRF_FireMission]";
	protected static const string MODE = "FireMission";

	//===================================================================================
	// LIFECYCLE
	//===================================================================================

	static CRF_FireMissionGamemodeComponent GetInstance()
	{
		return s_Instance;
	}

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		if (!GetGame().InPlayMode())
			return;

		s_Instance = this;

		if (m_aTargets)
		{
			foreach (CRF_FireMissionTarget target : m_aTargets)
			{
				string key = target.m_sTeam;
				key.ToLower();
				key.TrimInPlace();
				m_aTeamKeys.Insert(key);
			}
		}

		// Polled: the Lobby managers may not exist yet this early
		if (Replication.IsServer())
			GetGame().GetCallqueue().CallLater(WaitForRoundLive, 1000, true);

		if (RplSession.Mode() != RplMode.Dedicated)
		{
			m_Markers = new CRF_SpecialsMarkerSet();
			GetGame().GetCallqueue().CallLater(UpdateLocalMarkers, CLIENT_REFRESH_MS, true);
		}
	}

	override void OnDelete(IEntity owner)
	{
		if (GetGame())
		{
			GetGame().GetCallqueue().Remove(WaitForRoundLive);
			GetGame().GetCallqueue().Remove(Tick);
			GetGame().GetCallqueue().Remove(TickShells);
			GetGame().GetCallqueue().Remove(UpdateLocalMarkers);
			GetGame().GetCallqueue().Remove(EnsureMarkerWidget);
			GetGame().GetCallqueue().Remove(RespawnPrisoner);
			GetGame().GetCallqueue().Remove(PreparePrisoner);
		}

		if (m_Gamemode && m_Gamemode.GetOnStateChanged())
			m_Gamemode.GetOnStateChanged().Remove(OnGamemodeStateChanged);

		UnhookGunners();
		ClearLocalMarkers();

		if (s_Instance == this)
			s_Instance = null;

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
		GetGame().GetCallqueue().Remove(TickShells);
		GetGame().GetCallqueue().Remove(RespawnPrisoner);
		GetGame().GetCallqueue().Remove(PreparePrisoner);
		m_bShellTick = false;
		m_aShells.Clear();
		UnhookGunners();
	}

	protected void StartRound()
	{
		if (m_bRoundLive)
			return;

		if (!m_aTargets || m_aTargets.IsEmpty())
		{
			Print(LOG + " No targets are set: the mode is not running.", LogLevel.ERROR);
			return;
		}

		// Who is on which team right now
		array<string> liveTeams = {};
		CRF_SpecialsHelper.GetAlivePlayers(m_sObserverFaction, m_aScratchPlayers);
		foreach (int playerId : m_aScratchPlayers)
		{
			string callsign = GetPlayerCallsign(playerId);
			if (!liveTeams.Contains(callsign))
				liveTeams.Insert(callsign);
		}

		foreach (int index, CRF_FireMissionTarget target : m_aTargets)
		{
			vector position = vector.Zero;
			int state = CRF_EFireMissionTargetState.OPEN;

			IEntity entity = CRF_SpecialsHelper.FindNamedEntity(target.m_sEntityName, LOG);
			if (entity)
				position = entity.GetOrigin();
			else
				state = CRF_EFireMissionTargetState.UNUSED;

			string team = m_aTeamKeys[index];
			if (state == CRF_EFireMissionTargetState.OPEN && !team.IsEmpty())
			{
				bool manned = false;
				foreach (string callsign : liveTeams)
				{
					if (callsign.StartsWith(team))
					{
						manned = true;
						break;
					}
				}

				if (!manned)
				{
					state = CRF_EFireMissionTargetState.UNUSED;
					Print(string.Format("%1 Nobody is on team '%2': target '%3' is left out.", LOG, target.m_sTeam, target.m_sEntityName), LogLevel.NORMAL);
				}
				else if (!m_aTeams.Contains(team))
				{
					m_aTeams.Insert(team);
					m_aTeamEmptyChecks.Insert(0);
				}
			}

			m_aTargetPositions.Insert(position);
			m_aStates.Insert(state);
			m_aHits.Insert(0);
			m_aSearchCentres.Insert(MakeSearchCentre(position));
			if (m_bShowTargetsToEnemy && !m_sEnemyFaction.IsEmpty())
				m_aSitePositions.Insert(position);

			if (state == CRF_EFireMissionTargetState.OPEN)
				m_iInPlay++;
		}

		if (m_iInPlay == 0)
		{
			Print(LOG + " The round went live with no target in play (missing entities, or nobody on the teams): the mode is not running.", LogLevel.ERROR);
			Replication.BumpMe();
			return;
		}

		UpdateNeeded();

		m_bRoundLive = true;
		FindPrisonerCamp();

		if (m_iTimeLimitMinutes > 0)
		{
			m_fDeadline = GetGame().GetWorld().GetWorldTime() + m_iTimeLimitMinutes * 60000;
			m_iSecondsLeft = m_iTimeLimitMinutes * 60;
		}

		m_iPhase = CRF_EFireMissionPhase.LIVE;
		Replication.BumpMe();

		CreateTasks();
		HookGunners();

		string guns = CRF_SpecialsHelper.GetFactionName(m_sGunFaction);
		string observers = CRF_SpecialsHelper.GetFactionName(m_sObserverFaction);
		CRF_RadioTransmissionEvents.PopupToFaction(m_sObserverFaction, "FIND YOUR TARGETS",
			string.Format("Each team has its own targets on its map. Find them and call %1's guns onto them. %2 targets have to be destroyed.", guns, m_iNeeded), 12);
		CRF_RadioTransmissionEvents.PopupToFaction(m_sGunFaction, "STAND BY FOR FIRE MISSIONS",
			string.Format("%1's teams will send you targets. You can't see them. A target takes %2 hits within %3 m. %4 targets have to be destroyed.", observers, m_iHitsToDestroy, Math.Round(m_fHitRadius), m_iNeeded), 12);
		if (!m_sEnemyFaction.IsEmpty())
		{
			CRF_RadioTransmissionEvents.PopupToFaction(m_sEnemyFaction, "PROTECT THE SITES",
				string.Format("Enemy teams are looking for your sites to bring artillery down on them. Find the teams before they find %1 of the sites.", m_iNeeded), 12);
		}

		Print(string.Format("%1 Round live: %2 targets in play, %3 needed, %4 teams, %5 hits within %6 m each, %7 min.", LOG, m_iInPlay, m_iNeeded, m_aTeams.Count(), m_iHitsToDestroy, m_fHitRadius, m_iTimeLimitMinutes), LogLevel.NORMAL);
		GetGame().GetCallqueue().CallLater(Tick, TICK_MS, true);
	}

	//! The centre of a target's search circle: off the target by up to SEARCH_OFFSET of the radius
	protected vector MakeSearchCentre(vector position)
	{
		if (m_fSearchRadius <= 0)
			return position;

		float angle = Math.RandomFloat(0, Math.PI2);
		float offset = Math.RandomFloat(0.2, SEARCH_OFFSET) * m_fSearchRadius;
		vector centre = position;
		centre[0] = position[0] + Math.Cos(angle) * offset;
		centre[2] = position[2] + Math.Sin(angle) * offset;
		return centre;
	}

	//===================================================================================
	// EVERY MACHINE: TEAMS
	//===================================================================================

	//! The player's group callsign in lower case ("" without a group)
	protected string GetPlayerCallsign(int playerId)
	{
		SCR_GroupsManagerComponent groupsManager = SCR_GroupsManagerComponent.GetInstance();
		if (!groupsManager)
			return "";

		SCR_AIGroup group = groupsManager.GetPlayerGroup(playerId);
		if (!group)
			return "";

		string company, platoon, squad, character, format;
		group.GetCallsigns(company, platoon, squad, character, format);
		squad.ToLower();
		squad.TrimInPlace();
		return squad;
	}

	//! Whether a team with this callsign gets the target (a target without a team is everyone's)
	protected bool IsTargetOfTeam(int index, string callsign)
	{
		string team = m_aTeamKeys[index];
		if (team.IsEmpty())
			return true;

		return !callsign.IsEmpty() && callsign.StartsWith(team);
	}

	//! Server: living observers who aren't prisoners
	protected void GetFreeObservers(notnull array<int> outPlayers)
	{
		CRF_SpecialsHelper.GetAlivePlayers(m_sObserverFaction, outPlayers);
		for (int i = outPlayers.Count() - 1; i >= 0; i--)
		{
			if (m_aPrisoners.Contains(outPlayers[i]))
				outPlayers.Remove(i);
		}
	}

	protected string GetTargetLabel(int index)
	{
		return m_aTargets[index].m_sLabel;
	}

	//===================================================================================
	// SERVER: SHELLS
	//===================================================================================

	//! Puts the shot handler on every living gun faction player's character. Repeated on a timer so
	//! reconnects and respawns are picked up.
	protected void HookGunners()
	{
		for (int i = m_aHooked.Count() - 1; i >= 0; i--)
		{
			if (!m_aHooked[i])
				m_aHooked.Remove(i);
		}

		CRF_SpecialsHelper.GetAlivePlayers(m_sGunFaction, m_aScratchPlayers);
		foreach (int playerId : m_aScratchPlayers)
		{
			IEntity entity = CRF_RadioTransmissionEvents.GetAlivePlayerEntity(playerId);
			if (!entity || m_aHooked.Contains(entity))
				continue;

			EventHandlerManagerComponent eventHandler = EventHandlerManagerComponent.Cast(entity.FindComponent(EventHandlerManagerComponent));
			if (!eventHandler)
				continue;

			eventHandler.RegisterScriptHandler(SHOT_EVENT, this, OnGunnerShot);
			m_aHooked.Insert(entity);
		}
	}

	protected void UnhookGunners()
	{
		foreach (IEntity entity : m_aHooked)
		{
			if (!entity)
				continue;

			EventHandlerManagerComponent eventHandler = EventHandlerManagerComponent.Cast(entity.FindComponent(EventHandlerManagerComponent));
			if (eventHandler)
				eventHandler.RemoveScriptHandler(SHOT_EVENT, this, OnGunnerShot);
		}

		m_aHooked.Clear();
	}

	//! A gun faction player fired something
	protected void OnGunnerShot(int playerID, BaseWeaponComponent weapon, IEntity entity)
	{
		if (!entity || !m_bRoundLive || m_bStopped || m_iPhase != CRF_EFireMissionPhase.LIVE)
			return;

		if (m_bTurretsOnly)
		{
			ChimeraCharacter character = ChimeraCharacter.Cast(GetGame().GetPlayerManager().GetPlayerControlledEntity(playerID));
			if (!character)
				return;

			CompartmentAccessComponent access = character.GetCompartmentAccessComponent();
			if (!access || !access.IsInCompartment())
				return;
		}

		TrackShell(entity, playerID);
	}

	//! Server: follow a shell to where it lands. Also called for mortar shells (the modded
	//! SCR_MortarShellGadgetComponent below), which have no shooter yet at that moment: playerId 0.
	void TrackShell(IEntity shell, int playerId)
	{
		if (!shell || !Replication.IsServer() || !m_bRoundLive || m_bStopped || m_iPhase != CRF_EFireMissionPhase.LIVE)
			return;

		foreach (CRF_FireMissionShell known : m_aShells)
		{
			if (known.m_Shell == shell)
			{
				if (known.m_iPlayerId <= 0)
					known.m_iPlayerId = playerId;
				return;
			}
		}

		ProjectileMoveComponent move = ProjectileMoveComponent.Cast(shell.FindComponent(ProjectileMoveComponent));
		if (!move)
			return;

		CRF_FireMissionShell tracked = new CRF_FireMissionShell();
		tracked.m_Shell = shell;
		tracked.m_Move = move;
		tracked.m_iPlayerId = playerId;
		tracked.m_vPosition = shell.GetOrigin();
		tracked.m_vVelocity = move.GetVelocity();
		tracked.m_fFired = GetGame().GetWorld().GetWorldTime();
		m_aShells.Insert(tracked);

		if (!m_bShellTick)
		{
			m_bShellTick = true;
			GetGame().GetCallqueue().CallLater(TickShells, SHELL_TICK_MS, true);
		}
	}

	//! Runs only while shells are in the air: samples each one, and when one is gone works out where it landed
	protected void TickShells()
	{
		float now = GetGame().GetWorld().GetWorldTime();

		for (int i = m_aShells.Count() - 1; i >= 0; i--)
		{
			CRF_FireMissionShell shell = m_aShells[i];

			// Gone: it went off between the last sample and now
			if (!shell.m_Shell)
			{
				m_aShells.Remove(i);
				OnShellLanded(shell, ProjectImpact(shell.m_vPosition, shell.m_vVelocity));
				continue;
			}

			shell.m_vPosition = shell.m_Shell.GetOrigin();
			shell.m_vVelocity = shell.m_Move.GetVelocity();

			if (shell.m_iPlayerId <= 0)
			{
				Instigator instigator = shell.m_Move.GetInstigator();
				if (instigator)
					shell.m_iPlayerId = instigator.GetInstigatorPlayerID();
			}

			// A dud lying on the ground
			if (shell.m_vVelocity.LengthSq() < 1)
			{
				if (shell.m_fStill == 0)
					shell.m_fStill = now;

				if (now - shell.m_fStill >= SHELL_STILL_MS)
				{
					m_aShells.Remove(i);
					OnShellLanded(shell, shell.m_vPosition);
					continue;
				}
			}
			else
			{
				shell.m_fStill = 0;
			}

			if (now - shell.m_fFired > SHELL_MAX_MS)
				m_aShells.Remove(i);
		}

		if (m_aShells.IsEmpty())
		{
			m_bShellTick = false;
			GetGame().GetCallqueue().Remove(TickShells);
		}
	}

	//! Where a shell last seen at position with velocity meets the ground (it flew on for less than one
	//! shell tick, so drag is left out)
	protected vector ProjectImpact(vector position, vector velocity)
	{
		float step = 0.01;
		for (int i = 0; i < IMPACT_STEPS; i++)
		{
			if (position[1] <= SCR_TerrainHelper.GetTerrainY(position))
				break;

			velocity[1] = velocity[1] - GRAVITY * step;
			position = position + velocity * step;
		}

		return position;
	}

	protected void OnShellLanded(notnull CRF_FireMissionShell shell, vector impact)
	{
		if (m_iPhase != CRF_EFireMissionPhase.LIVE)
			return;

		if (shell.m_iPlayerId <= 0 || CRF_RadioTransmissionEvents.GetPlayerFactionKey(shell.m_iPlayerId) != m_sGunFaction)
			return;

		int nearest = -1;
		float best = float.MAX;
		foreach (int index, int state : m_aStates)
		{
			if (state != CRF_EFireMissionTargetState.OPEN)
				continue;

			float distance = vector.DistanceXZ(impact, m_aTargetPositions[index]);
			if (distance < best)
			{
				best = distance;
				nearest = index;
			}
		}

		if (nearest < 0)
			return;

		// Every shell is logged: this is what the hit radius is tuned from
		Print(string.Format("%1 Shell by %2 landed at %3 %4, %5 m from '%6'.", LOG, GetGame().GetPlayerManager().GetPlayerName(shell.m_iPlayerId), Math.Round(impact[0]), Math.Round(impact[2]), Math.Round(best), m_aTargets[nearest].m_sEntityName), LogLevel.NORMAL);

		if (best > m_fHitRadius)
			return;

		m_aHits[nearest] = m_aHits[nearest] + 1;
		Replication.BumpMe();

		if (m_aHits[nearest] >= m_iHitsToDestroy)
		{
			DestroyTarget(nearest);
			return;
		}

		if (m_bReportHits)
			HintTeam(nearest, "Rounds on target", string.Format("%1: hit %2 of %3.", GetTargetLabel(nearest), m_aHits[nearest], m_iHitsToDestroy));
	}

	//===================================================================================
	// SERVER: TARGETS AND TEAMS
	//===================================================================================

	protected void DestroyTarget(int index)
	{
		if (m_aStates[index] != CRF_EFireMissionTargetState.OPEN)
			return;

		m_aStates[index] = CRF_EFireMissionTargetState.DESTROYED;
		m_iDestroyed++;
		Replication.BumpMe();
		UpdateTasks();

		if (!m_sDestroyedEffect.IsEmpty())
		{
			Resource effect = Resource.Load(m_sDestroyedEffect);
			if (effect && effect.IsValid())
			{
				EntitySpawnParams spawnParams = new EntitySpawnParams();
				spawnParams.TransformMode = ETransformMode.WORLD;
				spawnParams.Transform[3] = m_aTargetPositions[index];
				GetGame().SpawnEntityPrefab(effect, GetGame().GetWorld(), spawnParams);
			}
		}

		string label = GetTargetLabel(index);
		string text = string.Format("%1 (%2) is destroyed. Destroyed: %3 of %4 needed.", label, m_aTargets[index].m_sTeam, m_iDestroyed, m_iNeeded);
		Hint(m_sObserverFaction, "Target destroyed", text);
		Hint(m_sGunFaction, "Target destroyed", text);
		Hint(m_sEnemyFaction, "Site destroyed", string.Format("%1 was destroyed by artillery. Lost: %2. The enemy needs %3.", label, m_iDestroyed, m_iNeeded));
		Print(string.Format("%1 Target '%2' destroyed: %3 of %4 needed.", LOG, m_aTargets[index].m_sEntityName, m_iDestroyed, m_iNeeded), LogLevel.NORMAL);

		CheckResult();
	}

	//! A team with nobody alive for TEAM_EMPTY_CHECKS checks in a row is gone, and its open targets with it
	protected void TickTeams()
	{
		GetFreeObservers(m_aScratchPlayers);
		array<string> callsigns = {};
		foreach (int playerId : m_aScratchPlayers)
		{
			callsigns.Insert(GetPlayerCallsign(playerId));
		}

		bool changed;
		foreach (int teamIndex, string team : m_aTeams)
		{
			if (m_aTeamEmptyChecks[teamIndex] < 0)
				continue;	// already gone

			bool alive = false;
			foreach (string callsign : callsigns)
			{
				if (callsign.StartsWith(team))
				{
					alive = true;
					break;
				}
			}

			if (alive)
			{
				m_aTeamEmptyChecks[teamIndex] = 0;
				continue;
			}

			m_aTeamEmptyChecks[teamIndex] = m_aTeamEmptyChecks[teamIndex] + 1;
			if (m_aTeamEmptyChecks[teamIndex] < TEAM_EMPTY_CHECKS)
				continue;

			m_aTeamEmptyChecks[teamIndex] = -1;

			int lost = 0;
			string teamName = "";
			foreach (int index, int state : m_aStates)
			{
				if (state != CRF_EFireMissionTargetState.OPEN || m_aTeamKeys[index] != team)
					continue;

				m_aStates[index] = CRF_EFireMissionTargetState.LOST;
				teamName = m_aTargets[index].m_sTeam;
				lost++;
			}

			if (lost == 0)
				continue;

			m_iLost += lost;
			changed = true;

			string text = string.Format("%1 is gone. Its %2 open targets can't be found any more.", teamName, lost);
			Hint(m_sObserverFaction, "Team lost", text);
			Hint(m_sGunFaction, "Team lost", text);
			Hint(m_sEnemyFaction, "Enemy team destroyed", string.Format("%1 is wiped out. %2 of your sites are safe.", teamName, lost));
			Print(string.Format("%1 Team '%2' is gone: %3 targets lost.", LOG, teamName, lost), LogLevel.NORMAL);
		}

		if (!changed)
			return;

		Replication.BumpMe();
		UpdateTasks();
		CheckResult();
	}

	//! The targets to destroy: the setting, never more than there are in play
	protected void UpdateNeeded()
	{
		m_iNeeded = m_iTargetsToWin;
		if (m_iNeeded <= 0 || m_iNeeded > m_iInPlay)
			m_iNeeded = m_iInPlay;
	}

	protected void CheckResult()
	{
		if (m_iPhase != CRF_EFireMissionPhase.LIVE)
			return;

		if (m_iDestroyed >= m_iNeeded)
		{
			Decide(CRF_EFireMissionOutcome.OBSERVERS_WON, string.Format("%1 of %2 targets were destroyed by artillery.", m_iDestroyed, m_iInPlay));
			return;
		}

		int open = m_iInPlay - m_iDestroyed - m_iLost;
		if (m_iDestroyed + open < m_iNeeded)
			Decide(CRF_EFireMissionOutcome.ENEMY_WON, string.Format("Too many teams were lost to destroy %1 targets: %2 destroyed, %3 still open.", m_iNeeded, m_iDestroyed, open));
	}

	//===================================================================================
	// SERVER: THE ROUND
	//===================================================================================

	protected void Tick()
	{
		if (m_bStopped)
			return;

		if (m_iPhase == CRF_EFireMissionPhase.RESCUE)
		{
			TickRescue();
			return;
		}

		if (m_iPhase != CRF_EFireMissionPhase.LIVE)
			return;

		m_iTicks++;

		if (m_iTicks % ROSTER_TICKS == 0)
			HookGunners();

		if (m_iTicks % TEAM_TICKS == 0)
			TickTeams();

		if (m_iPhase == CRF_EFireMissionPhase.LIVE && m_fDeadline > 0)
			TickClock(GetGame().GetWorld().GetWorldTime());
	}

	protected void TickClock(float now)
	{
		int secondsLeft = Math.Max(0, Math.Ceil((m_fDeadline - now) / 1000));
		if (secondsLeft <= 0)
		{
			m_iSecondsLeft = 0;
			Replication.BumpMe();
			Decide(CRF_EFireMissionOutcome.ENEMY_WON, string.Format("%1 minutes are up. Destroyed: %2 of %3 needed.", m_iTimeLimitMinutes, m_iDestroyed, m_iNeeded));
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

	//! A hint card for the living members of the team a target belongs to
	protected void HintTeam(int index, string title, string text)
	{
		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (!broadcastManager)
			return;

		GetFreeObservers(m_aScratchPlayers);
		foreach (int playerId : m_aScratchPlayers)
		{
			if (IsTargetOfTeam(index, GetPlayerCallsign(playerId)))
				broadcastManager.SendHint(string.Format("[%1] %2", title, text), playerId);
		}
	}

	//===================================================================================
	// SERVER: TASKS AND THE RESULT
	//===================================================================================

	//! No positions and no team names with places: tasks reach every client
	protected void CreateTasks()
	{
		m_sTaskObservers = CRF_ObjectiveTasks.MakeId(MODE, "Observe", m_sObserverFaction);
		CRF_ObjectiveTasks.Create(m_sTaskObservers, m_sObserverFaction, "Call fire on your targets", DescribeObserverTask(),
			CRF_ObjectiveTasks.ICON_SEARCH, SCR_ETaskState.FAILED);

		m_sTaskGuns = CRF_ObjectiveTasks.MakeId(MODE, "Guns", m_sGunFaction);
		CRF_ObjectiveTasks.Create(m_sTaskGuns, m_sGunFaction, "Fire the missions", DescribeGunTask(),
			CRF_ObjectiveTasks.ICON_DESTROY, SCR_ETaskState.FAILED);

		if (m_sEnemyFaction.IsEmpty())
			return;

		m_sTaskEnemy = CRF_ObjectiveTasks.MakeId(MODE, "Protect", m_sEnemyFaction);
		CRF_ObjectiveTasks.Create(m_sTaskEnemy, m_sEnemyFaction, "Protect the sites", DescribeEnemyTask(),
			CRF_ObjectiveTasks.ICON_PROTECT, SCR_ETaskState.COMPLETED);
	}

	protected string DescribeObserverTask()
	{
		return string.Format("Find your team's targets and send their positions to the guns. A target takes %1 hits. Destroyed: %2 of %3 needed. Lost with their teams: %4.", m_iHitsToDestroy, m_iDestroyed, m_iNeeded, m_iLost);
	}

	protected string DescribeGunTask()
	{
		return string.Format("Fire on the positions the teams send you. A target takes %1 hits within %2 m. Destroyed: %3 of %4 needed.", m_iHitsToDestroy, Math.Round(m_fHitRadius), m_iDestroyed, m_iNeeded);
	}

	protected string DescribeEnemyTask()
	{
		return string.Format("Enemy teams are calling artillery onto your sites. Hunt them down. Sites destroyed: %1. The enemy needs %2.", m_iDestroyed, m_iNeeded);
	}

	protected void UpdateTasks()
	{
		if (m_iPhase != CRF_EFireMissionPhase.LIVE)
			return;

		float progress = m_iDestroyed / Math.Max(m_iNeeded, 1.0);
		CRF_ObjectiveTasks.SetText(m_sTaskObservers, "Call fire on your targets", DescribeObserverTask());
		CRF_ObjectiveTasks.SetProgress(m_sTaskObservers, progress);
		CRF_ObjectiveTasks.SetText(m_sTaskGuns, "Fire the missions", DescribeGunTask());
		CRF_ObjectiveTasks.SetProgress(m_sTaskGuns, progress);
		if (!m_sTaskEnemy.IsEmpty())
			CRF_ObjectiveTasks.SetText(m_sTaskEnemy, "Protect the sites", DescribeEnemyTask());
	}

	//! The first result is final. It is announced and logged to the admins; the round goes on until an
	//! admin ends the mission (the mode never ends it).
	protected void Decide(CRF_EFireMissionOutcome outcome, string reason)
	{
		if (m_iPhase != CRF_EFireMissionPhase.LIVE)
			return;

		m_iPhase = CRF_EFireMissionPhase.DECIDED;
		m_eOutcome = outcome;
		Replication.BumpMe();

		bool observersWon = outcome == CRF_EFireMissionOutcome.OBSERVERS_WON;

		SCR_ETaskState friendlyState = SCR_ETaskState.FAILED;
		SCR_ETaskState enemyState = SCR_ETaskState.COMPLETED;
		if (observersWon)
		{
			friendlyState = SCR_ETaskState.COMPLETED;
			enemyState = SCR_ETaskState.FAILED;
		}

		CRF_ObjectiveTasks.Finish(m_sTaskObservers, friendlyState);
		CRF_ObjectiveTasks.Finish(m_sTaskGuns, friendlyState);
		if (!m_sTaskEnemy.IsEmpty())
			CRF_ObjectiveTasks.Finish(m_sTaskEnemy, enemyState);

		string observers = CRF_SpecialsHelper.GetFactionName(m_sObserverFaction);
		string guns = CRF_SpecialsHelper.GetFactionName(m_sGunFaction);
		string result;
		if (observersWon)
			result = string.Format("%1 and %2 win", observers, guns);
		else if (m_sEnemyFaction.IsEmpty())
			result = string.Format("%1 and %2 failed", observers, guns);
		else
			result = string.Format("%1 wins", CRF_SpecialsHelper.GetFactionName(m_sEnemyFaction));

		array<int> playerIds = {};
		GetGame().GetPlayerManager().GetPlayers(playerIds);
		foreach (int playerId : playerIds)
		{
			string faction = CRF_RadioTransmissionEvents.GetPlayerFactionKey(playerId);
			bool friendly = faction == m_sObserverFaction || faction == m_sGunFaction;
			bool enemy = !m_sEnemyFaction.IsEmpty() && faction == m_sEnemyFaction;

			string title = "Result: " + result;
			if ((friendly && observersWon) || (enemy && !observersWon))
				title = "VICTORY";
			else if (friendly || enemy)
				title = "DEFEAT";

			CRF_RadioTransmissionEvents.PopupToPlayer(playerId, title, reason + " The mission goes on until an admin ends it.", 12);
		}

		string message = string.Format("Fire Mission decided: %1. %2 End the mission from the admin menu.", result, reason);
		Print(string.Format("%1 %2", LOG, message), LogLevel.NORMAL);

		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (broadcastManager)
			broadcastManager.LogAdminAction(message, -1, false, COA_EAdminLogLevel.High);

		if (observersWon)
			StartRescue();
	}

	//===================================================================================
	// SERVER: PRISONERS AND THE RESCUE
	//===================================================================================

	protected void FindPrisonerCamp()
	{
		if (!m_bPrisoners)
			return;

		IEntity camp = CRF_SpecialsHelper.FindNamedEntity(m_sPrisonerCampName, LOG);
		if (!camp)
			return;

		RplComponent rpl = RplComponent.Cast(camp.FindComponent(RplComponent));
		if (!rpl || rpl.Id() == RplId.Invalid())
		{
			Print(string.Format("%1 Prisoner camp '%2' has no RplComponent: prisoners are off. Use a spawn point of a faction the mission doesn't play.", LOG, m_sPrisonerCampName), LogLevel.ERROR);
			return;
		}

		m_PrisonerCampRplId = rpl.Id();
		m_vPrisonerCamp = camp.GetOrigin();
		m_bPrisonerCamp = true;

		IEntity extraction = CRF_SpecialsHelper.FindNamedEntity(m_sExtractionName, LOG);
		if (extraction)
			m_vExtraction = extraction.GetOrigin();
		else
			Print(LOG + " No extraction point: prisoners are taken, but there will be no rescue.", LogLevel.WARNING);
	}

	override void OnPlayerKilled(notnull SCR_InstigatorContextData instigatorContextData)
	{
		super.OnPlayerKilled(instigatorContextData);

		if (!Replication.IsServer() || !m_bRoundLive || m_bStopped || !m_bPrisonerCamp)
			return;

		int victimId = instigatorContextData.GetVictimPlayerID();
		if (victimId <= 0 || CRF_RadioTransmissionEvents.GetPlayerFactionKey(victimId) != m_sObserverFaction)
			return;

		string name = GetGame().GetPlayerManager().GetPlayerName(victimId);

		// A prisoner who dies is dead
		if (m_aPrisoners.Contains(victimId))
		{
			if (m_aPrisonersDone.Contains(victimId))
				return;

			m_aPrisonersDone.Insert(victimId);
			if (m_aPrisonersInCamp.Contains(victimId))
				m_iPrisonersHeld = Math.Max(0, m_iPrisonersHeld - 1);
			Replication.BumpMe();
			Hint(m_sObserverFaction, "Prisoner dead", string.Format("%1 died as a prisoner.", name));
			Hint(m_sEnemyFaction, "Prisoner dead", string.Format("%1 died as a prisoner.", name));
			Print(string.Format("%1 Prisoner %2 died.", LOG, name), LogLevel.NORMAL);
			return;
		}

		// Nobody is taken prisoner once there is a result
		if (m_iPhase != CRF_EFireMissionPhase.LIVE)
			return;

		m_aPrisoners.Insert(victimId);
		Replication.BumpMe();

		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (broadcastManager)
			broadcastManager.SendHint(string.Format("[Captured] You are wounded and taken prisoner. You wake up in the prisoner camp in %1 seconds.", m_iPrisonerRespawnSeconds), victimId);

		GetGame().GetCallqueue().CallLater(RespawnPrisoner, m_iPrisonerRespawnSeconds * 1000, false, victimId);
	}

	//! Server: bring a killed observer back at the prisoner camp
	protected void RespawnPrisoner(int playerId)
	{
		if (m_bStopped || m_aPrisonersDone.Contains(playerId))
			return;

		// The result came in between the death and now: they stay dead
		if (m_iPhase != CRF_EFireMissionPhase.LIVE && m_iPhase != CRF_EFireMissionPhase.RESCUE)
		{
			m_aPrisonersDone.Insert(playerId);
			return;
		}

		COA_RespawnManager respawnManager = COA_RespawnManager.GetInstance();
		if (!respawnManager)
			return;

		respawnManager.RespawnPlayer(playerId, -1, m_PrisonerCampRplId);
		GetGame().GetCallqueue().CallLater(PreparePrisoner, PRISONER_PREPARE_MS, false, playerId, 0);
	}

	//! Server: once the prisoner has a body and the gearscript has run, take everything but the clothes
	//! and tie them up. Runs a second time in case gear arrived late.
	protected void PreparePrisoner(int playerId, int attempt)
	{
		if (m_bStopped || m_aPrisonersDone.Contains(playerId))
			return;

		SCR_ChimeraCharacter character = SCR_ChimeraCharacter.Cast(CRF_RadioTransmissionEvents.GetAlivePlayerEntity(playerId));
		if (!character || COA_EntityHelper.IsSpectator(character))
		{
			if (attempt < PRISONER_RETRIES)
				GetGame().GetCallqueue().CallLater(PreparePrisoner, PRISONER_PREPARE_MS, false, playerId, attempt + 1);
			else
				m_aPrisonersDone.Insert(playerId);	// they left, or the respawn failed
			return;
		}

		StripPrisoner(character);

		// The second pass only strips again
		if (attempt < 0)
			return;

		if (m_bRestrainPrisoners)
		{
			SCR_CharacterControllerComponent controller = SCR_CharacterControllerComponent.Cast(character.GetCharacterController());
			if (controller && !controller.ACE_Captives_IsCaptive())
				controller.ACE_Captives_SetCaptive(true);
		}

		m_aPrisonersInCamp.Insert(playerId);
		m_iPrisonersHeld++;
		if (m_iPhase == CRF_EFireMissionPhase.RESCUE)
			m_iRescueTotal++;	// killed just before the win
		Replication.BumpMe();

		string name = GetGame().GetPlayerManager().GetPlayerName(playerId);
		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (broadcastManager)
			broadcastManager.SendHint("[Prisoner of war] You are held in the enemy's prisoner camp, unarmed. Your team can come for you once the targets are destroyed. You need a weapon before you can be extracted.", playerId);
		Hint(m_sObserverFaction, "Man captured", string.Format("%1 was taken prisoner. Prisoners held: %2.", name, m_iPrisonersHeld));
		Hint(m_sGunFaction, "Man captured", string.Format("%1 was taken prisoner. Prisoners held: %2.", name, m_iPrisonersHeld));
		Hint(m_sEnemyFaction, "Prisoner taken", string.Format("%1 is in the prisoner camp. Prisoners held: %2.", name, m_iPrisonersHeld));
		Print(string.Format("%1 %2 is a prisoner (%3 held).", LOG, name, m_iPrisonersHeld), LogLevel.NORMAL);

		GetGame().GetCallqueue().CallLater(PreparePrisoner, PRISONER_PREPARE_MS * 2, false, playerId, -1);
	}

	//! Server: delete everything the character carries except clothing
	protected void StripPrisoner(notnull SCR_ChimeraCharacter character)
	{
		InventoryStorageManagerComponent inventory = InventoryStorageManagerComponent.Cast(character.FindComponent(InventoryStorageManagerComponent));
		if (!inventory)
			return;

		array<IEntity> items = {};
		inventory.GetItems(items);

		BaseWeaponManagerComponent weaponManager = character.GetWeaponManager();
		if (weaponManager)
		{
			array<IEntity> weapons = {};
			weaponManager.GetWeaponsList(weapons);
			foreach (IEntity weapon : weapons)
			{
				if (!items.Contains(weapon))
					items.Insert(weapon);
			}
		}

		foreach (IEntity item : items)
		{
			if (!item || item.FindComponent(BaseLoadoutClothComponent))
				continue;

			inventory.TryDeleteItem(item);
		}
	}

	protected bool IsArmed(notnull SCR_ChimeraCharacter character)
	{
		BaseWeaponManagerComponent weaponManager = character.GetWeaponManager();
		if (!weaponManager)
			return false;

		array<IEntity> weapons = {};
		return weaponManager.GetWeaponsList(weapons) > 0;
	}

	//! The observers won: with prisoners alive and an extraction point, the rescue starts
	protected void StartRescue()
	{
		if (!m_bPrisonerCamp || m_vExtraction == vector.Zero || m_iPrisonersHeld <= 0)
			return;

		m_iPhase = CRF_EFireMissionPhase.RESCUE;
		m_iRescueTotal = m_iPrisonersHeld;
		m_vRescueCamp = m_vPrisonerCamp;
		m_vRescueExtraction = m_vExtraction;

		m_fDeadline = 0;
		m_iSecondsLeft = -1;
		if (m_iRescueMinutes > 0)
		{
			m_fDeadline = GetGame().GetWorld().GetWorldTime() + m_iRescueMinutes * 60000;
			m_iSecondsLeft = m_iRescueMinutes * 60;
		}

		Replication.BumpMe();

		m_sTaskRescue = CRF_ObjectiveTasks.MakeId(MODE, "Rescue", m_sObserverFaction);
		CRF_ObjectiveTasks.Create(m_sTaskRescue, m_sObserverFaction, "Get the prisoners out", DescribeRescueTask(),
			CRF_ObjectiveTasks.ICON_PROTECT, SCR_ETaskState.FAILED);
		if (!m_sEnemyFaction.IsEmpty())
		{
			m_sTaskGuard = CRF_ObjectiveTasks.MakeId(MODE, "Guard", m_sEnemyFaction);
			CRF_ObjectiveTasks.Create(m_sTaskGuard, m_sEnemyFaction, "Hold the prisoners", string.Format("You hold %1 prisoners in the camp. The enemy is coming for them.", m_iRescueTotal),
				CRF_ObjectiveTasks.ICON_DEFEND, SCR_ETaskState.COMPLETED);
		}

		CRF_RadioTransmissionEvents.PopupToFaction(m_sObserverFaction, "SECONDARY: GET THE PRISONERS OUT",
			string.Format("%1 of your men are held in the prisoner camp, now on your map. Free them, give each one a weapon and bring them to the extraction point.", m_iRescueTotal), 14);
		CRF_RadioTransmissionEvents.PopupToFaction(m_sGunFaction, "SECONDARY: PRISONER RESCUE",
			string.Format("The teams are going for %1 prisoners. Stand by to cover them.", m_iRescueTotal), 12);
		if (!m_sEnemyFaction.IsEmpty())
		{
			CRF_RadioTransmissionEvents.PopupToFaction(m_sEnemyFaction, "HOLD THE PRISONERS",
				string.Format("The enemy is coming for the %1 prisoners in your camp.", m_iRescueTotal), 12);
		}

		Print(string.Format("%1 Rescue started: %2 prisoners, %3 min.", LOG, m_iRescueTotal, m_iRescueMinutes), LogLevel.NORMAL);
	}

	protected string DescribeRescueTask()
	{
		return string.Format("Free the prisoners in the camp, arm them and bring them to the extraction point. A prisoner needs a weapon to be extracted. Out: %1 of %2.", m_iPrisonersOut, m_iRescueTotal);
	}

	//! Once a second while the rescue runs: a prisoner at the extraction point with a weapon is out
	protected void TickRescue()
	{
		int held = 0;
		foreach (int playerId : m_aPrisoners)
		{
			if (m_aPrisonersDone.Contains(playerId))
				continue;

			SCR_ChimeraCharacter character = SCR_ChimeraCharacter.Cast(CRF_RadioTransmissionEvents.GetAlivePlayerEntity(playerId));
			if (!character || COA_EntityHelper.IsSpectator(character))
				continue;

			held++;

			if (vector.DistanceXZ(character.GetOrigin(), m_vExtraction) > m_fExtractionRadius)
				continue;

			if (!IsArmed(character))
			{
				if (!m_aPrisonersWarned.Contains(playerId))
				{
					m_aPrisonersWarned.Insert(playerId);
					COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
					if (broadcastManager)
						broadcastManager.SendHint("[Extraction] You need a weapon before you can be extracted.", playerId);
				}

				continue;
			}

			held--;
			m_aPrisonersDone.Insert(playerId);
			m_iPrisonersOut++;
			string name = GetGame().GetPlayerManager().GetPlayerName(playerId);
			CRF_SpecialsHelper.ExtractPlayer(playerId);
			CRF_ObjectiveTasks.SetText(m_sTaskRescue, "Get the prisoners out", DescribeRescueTask());
			CRF_ObjectiveTasks.SetProgress(m_sTaskRescue, m_iPrisonersOut / Math.Max(m_iRescueTotal, 1.0));
			string text = string.Format("%1 is out. Prisoners out: %2 of %3.", name, m_iPrisonersOut, m_iRescueTotal);
			Hint(m_sObserverFaction, "Prisoner extracted", text);
			Hint(m_sGunFaction, "Prisoner extracted", text);
			Hint(m_sEnemyFaction, "Prisoner lost", text);
			Print(string.Format("%1 %2", LOG, text), LogLevel.NORMAL);
		}

		if (held != m_iPrisonersHeld)
		{
			m_iPrisonersHeld = held;
			Replication.BumpMe();
		}

		if (held == 0)
		{
			FinishRescue("No prisoner is left in the field.");
			return;
		}

		if (m_fDeadline <= 0)
			return;

		int secondsLeft = Math.Max(0, Math.Ceil((m_fDeadline - GetGame().GetWorld().GetWorldTime()) / 1000));
		if (secondsLeft <= 0)
		{
			FinishRescue(string.Format("%1 minutes are up.", m_iRescueMinutes));
			return;
		}

		if (m_iSecondsLeft - secondsLeft >= INFO_RESEND_SECONDS || secondsLeft <= 60)
		{
			m_iSecondsLeft = secondsLeft;
			Replication.BumpMe();
		}
	}

	//! The secondary objective is over. It doesn't change the round's result.
	protected void FinishRescue(string reason)
	{
		if (m_iPhase != CRF_EFireMissionPhase.RESCUE)
			return;

		m_iPhase = CRF_EFireMissionPhase.DECIDED;
		m_iSecondsLeft = -1;
		Replication.BumpMe();

		bool everyone = m_iPrisonersOut >= m_iRescueTotal;
		SCR_ETaskState rescueState = SCR_ETaskState.FAILED;
		SCR_ETaskState guardState = SCR_ETaskState.COMPLETED;
		if (everyone)
		{
			rescueState = SCR_ETaskState.COMPLETED;
			guardState = SCR_ETaskState.FAILED;
		}

		CRF_ObjectiveTasks.Finish(m_sTaskRescue, rescueState);
		if (!m_sTaskGuard.IsEmpty())
			CRF_ObjectiveTasks.Finish(m_sTaskGuard, guardState);

		string result = string.Format("%1 of %2 prisoners were brought out armed. %3", m_iPrisonersOut, m_iRescueTotal, reason);
		CRF_RadioTransmissionEvents.PopupToFaction("", "SECONDARY OBJECTIVE OVER", result + " The mission goes on until an admin ends it.", 12);

		string message = string.Format("Fire Mission rescue over: %1 End the mission from the admin menu.", result);
		Print(string.Format("%1 %2", LOG, message), LogLevel.NORMAL);

		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (broadcastManager)
			broadcastManager.LogAdminAction(message, -1, false, COA_EAdminLogLevel.High);
	}

	//===================================================================================
	// CLIENT: THE MAP
	//===================================================================================

	//! On a timer (never per frame): a team's own open targets, or every site for the enemy faction.
	//! The marker set and the circle list only touch what changed.
	protected void UpdateLocalMarkers()
	{
		if (!m_Markers || !m_aTargets)
			return;

		string faction = CRF_SpecialsHelper.GetLocalFactionKey();
		bool observer = faction == m_sObserverFaction;
		bool enemy = !m_sEnemyFaction.IsEmpty() && faction == m_sEnemyFaction;

		// A prisoner has lost the team's targets
		bool prisoner = m_aPrisoners.Contains(SCR_PlayerController.GetLocalPlayerId());

		m_sLocalTeam = "";
		if (observer && !prisoner)
			m_sLocalTeam = GetPlayerCallsign(SCR_PlayerController.GetLocalPlayerId());

		m_Markers.Begin();

		if (m_iPhase == CRF_EFireMissionPhase.RESCUE && (observer || faction == m_sGunFaction))
		{
			m_Markers.Want(m_vRescueCamp, string.Format("Prisoner camp (%1 held)", m_iPrisonersHeld), m_sMarkerIcon, ARGB(255, 240, 200, 40));
			m_Markers.Want(m_vRescueExtraction, "Extraction", m_sMarkerIcon, ARGB(255, 60, 200, 60));
		}

		int count = Math.Min(m_aTargets.Count(), m_aStates.Count());
		for (int index = 0; index < count; index++)
		{
			bool open = m_iPhase != CRF_EFireMissionPhase.WAITING && m_aStates[index] == CRF_EFireMissionTargetState.OPEN;
			bool mine = open && observer && !prisoner && IsTargetOfTeam(index, m_sLocalTeam) && index < m_aSearchCentres.Count();

			if (mine)
			{
				string label = GetTargetLabel(index);
				if (m_aHits.IsIndexValid(index) && m_aHits[index] > 0)
					label = string.Format("%1 (hit %2 of %3)", label, m_aHits[index], m_iHitsToDestroy);

				m_Markers.Want(m_aSearchCentres[index], label, m_sMarkerIcon, ARGB(255, 230, 60, 60));
			}
			else if (open && enemy && index < m_aSitePositions.Count())
			{
				m_Markers.Want(m_aSitePositions[index], GetTargetLabel(index), m_sMarkerIcon, ARGB(255, 255, 255, 255));
			}

			SetLocalCircle(index, mine && m_fSearchRadius > 0);
		}

		m_Markers.Apply();
	}

	//! Puts a target's search circle up or takes it down. Shape markers aren't replicated: each client
	//! spawns its own.
	protected void SetLocalCircle(int index, bool wanted)
	{
		while (m_aCircles.Count() <= index)
		{
			m_aCircles.Insert(null);
		}

		IEntity circle = m_aCircles[index];
		if (wanted == (circle != null))
			return;

		if (!wanted)
		{
			SCR_EntityHelper.DeleteEntityAndChildren(circle);
			m_aCircles[index] = null;
			return;
		}

		Resource markerResource = Resource.Load(m_sSearchMarkerPrefab);
		if (!markerResource || !markerResource.IsValid())
			return;

		EntitySpawnParams spawnParams = new EntitySpawnParams();
		spawnParams.TransformMode = ETransformMode.WORLD;
		spawnParams.Transform[3] = m_aSearchCentres[index];

		IEntity markerEntity = GetGame().SpawnEntityPrefab(markerResource, GetGame().GetWorld(), spawnParams);
		COA_ShapeMarker marker = COA_ShapeMarker.Cast(markerEntity);
		if (!marker)
		{
			if (markerEntity)
				SCR_EntityHelper.DeleteEntityAndChildren(markerEntity);
			return;
		}

		// Only this client has the entity, so it can show for any faction
		marker.m_bShowForAnyFaction = true;
		marker.m_bVisibleForEmptyFaction = true;
		marker.m_bUseWorldScale = true;
		marker.m_MarkerColor = Color.FromRGBA(230, 60, 60, 255);
		marker.SetShapeType(COA_EMapShapeMarkerType.CIRCLE);
		marker.SetShapeBorderWidth(2.5);
		marker.SetShapeRadius(m_fSearchRadius);

		m_aCircles[index] = markerEntity;

		// Spawned with the map already open, the marker has no widget until the map is reopened: build it
		GetGame().GetCallqueue().CallLater(EnsureMarkerWidget, 250, false, markerEntity);
	}

	protected void EnsureMarkerWidget(IEntity markerEntity)
	{
		COA_ManualMarker marker = COA_ManualMarker.Cast(markerEntity);
		if (!marker)
			return;

		SCR_MapEntity mapEntity = SCR_MapEntity.GetMapInstance();
		if (!mapEntity || !mapEntity.IsOpen())
			return;

		marker.CreateMapWidget(mapEntity.GetMapConfig());
	}

	protected void ClearLocalMarkers()
	{
		if (m_Markers)
			m_Markers.Clear();

		foreach (IEntity circle : m_aCircles)
		{
			if (circle)
				SCR_EntityHelper.DeleteEntityAndChildren(circle);
		}

		m_aCircles.Clear();
	}

	//===================================================================================
	// EVERY MACHINE
	//===================================================================================

	//! Pause menu mission info (CRF_MissionInfo hook), from replicated values
	override void CRF_AppendMissionInfo(notnull array<string> lines)
	{
		if (m_iPhase == CRF_EFireMissionPhase.WAITING)
		{
			lines.Insert("Fire Mission: starts when the round goes live");
			return;
		}

		lines.Insert(string.Format("Targets: %1 of %2 needed destroyed (%3 in play, %4 lost with their teams)", m_iDestroyed, m_iNeeded, m_iInPlay, m_iLost));

		if (m_aPrisoners.Count() > 0)
			lines.Insert(string.Format("Prisoners: %1 held, %2 extracted (%3 taken)", m_iPrisonersHeld, m_iPrisonersOut, m_aPrisoners.Count()));

		if (m_iPhase == CRF_EFireMissionPhase.RESCUE)
		{
			lines.Insert("Fire Mission: targets done. Secondary: free the prisoners, arm them and extract them");
			if (m_iSecondsLeft >= 0)
				lines.Insert(string.Format("Rescue: %1 left", CRF_SpecialsHelper.FormatSeconds(m_iSecondsLeft)));
			return;
		}

		if (CRF_SpecialsHelper.GetLocalFactionKey() == m_sObserverFaction && m_aTargets && !m_aPrisoners.Contains(SCR_PlayerController.GetLocalPlayerId()))
		{
			string callsign = GetPlayerCallsign(SCR_PlayerController.GetLocalPlayerId());
			int count = Math.Min(m_aTargets.Count(), m_aStates.Count());
			for (int index = 0; index < count; index++)
			{
				if (m_aStates[index] == CRF_EFireMissionTargetState.UNUSED || !IsTargetOfTeam(index, callsign))
					continue;

				string state = "open";
				if (m_aStates[index] == CRF_EFireMissionTargetState.DESTROYED)
					state = "destroyed";
				else if (m_aStates[index] == CRF_EFireMissionTargetState.LOST)
					state = "lost";
				else if (m_aHits.IsIndexValid(index) && m_aHits[index] > 0)
					state = string.Format("hit %1 of %2", m_aHits[index], m_iHitsToDestroy);

				lines.Insert(string.Format("Your target, %1: %2", GetTargetLabel(index), state));
			}
		}

		if (m_iPhase == CRF_EFireMissionPhase.DECIDED)
		{
			if (m_eOutcome == CRF_EFireMissionOutcome.OBSERVERS_WON)
				lines.Insert(string.Format("Fire Mission: decided, %1 and %2 won", CRF_SpecialsHelper.GetFactionName(m_sObserverFaction), CRF_SpecialsHelper.GetFactionName(m_sGunFaction)));
			else if (m_sEnemyFaction.IsEmpty())
				lines.Insert("Fire Mission: decided, failed");
			else
				lines.Insert(string.Format("Fire Mission: decided, %1 won", CRF_SpecialsHelper.GetFactionName(m_sEnemyFaction)));
			return;
		}

		if (m_iSecondsLeft >= 0)
			lines.Insert(string.Format("Fire Mission: %1 left", CRF_SpecialsHelper.FormatSeconds(m_iSecondsLeft)));
	}

	//------------------------------------------------------------------------------------------------
	//! Admin menu, Mission Settings tab (see COA_MissionSettings)
	override void COA_GetMissionSettings(notnull COA_MissionSettings settings)
	{
		super.COA_GetMissionSettings(settings);

		settings.SetGroup("Fire Mission");
		settings.AddFloat("m_fHitRadius", "Hit radius", m_fHitRadius);
		settings.AddBool("m_bTurretsOnly", "Turrets only", m_bTurretsOnly);
		settings.AddBool("m_bReportHits", "Report hits", m_bReportHits);
		settings.AddInt("m_iPrisonerRespawnSeconds", "Prisoner respawn (seconds)", m_iPrisonerRespawnSeconds);
		settings.AddBool("m_bRestrainPrisoners", "Restrain prisoners", m_bRestrainPrisoners);
		settings.AddFloat("m_fExtractionRadius", "Extraction radius", m_fExtractionRadius);
		settings.AddInt("m_iRescueMinutes", "Rescue (minutes)", m_iRescueMinutes);
		settings.AddInt("m_iTargetsToWin", "Targets to win", m_iTargetsToWin, COA_EMissionSettingLock.NEVER, "How many targets have to be destroyed. 0 = all of them. The round is decided at once when the number is already reached.");
		settings.AddInt("m_iHitsToDestroy", "Hits to destroy a target", m_iHitsToDestroy, COA_EMissionSettingLock.NEVER, "Hits a target takes before it is destroyed. A target that already has enough goes with its next hit.");
		settings.AddBool("m_bShowTargetsToEnemy", "Show targets to enemy", m_bShowTargetsToEnemy, COA_EMissionSettingLock.ROUND_LIVE);
		settings.AddInt("m_iTimeLimitMinutes", "Time limit (minutes)", m_iTimeLimitMinutes, COA_EMissionSettingLock.NEVER, "The running clock moves by the minutes you add or take away. Less than has already passed ends the round. 0 = no limit.");
		settings.AddBool("m_bPrisoners", "Prisoners", m_bPrisoners, COA_EMissionSettingLock.ROUND_LIVE);
	}

	//------------------------------------------------------------------------------------------------
	override bool COA_SetMissionSetting(string name, float value)
	{
		switch (name)
		{
			case "m_fHitRadius": m_fHitRadius = value; return true;
			case "m_bTurretsOnly": m_bTurretsOnly = value != 0; return true;
			case "m_bReportHits": m_bReportHits = value != 0; return true;
			case "m_iPrisonerRespawnSeconds": m_iPrisonerRespawnSeconds = value; return true;
			case "m_bRestrainPrisoners": m_bRestrainPrisoners = value != 0; return true;
			case "m_fExtractionRadius": m_fExtractionRadius = value; return true;
			case "m_iRescueMinutes": m_iRescueMinutes = value; return true;
			case "m_iTargetsToWin":
			{
				m_iTargetsToWin = value;

				if (Replication.IsServer() && m_iPhase == CRF_EFireMissionPhase.LIVE)
				{
					UpdateNeeded();
					Replication.BumpMe();
					UpdateTasks();
					CheckResult();
				}

				return true;
			}
			case "m_iHitsToDestroy": m_iHitsToDestroy = value; return true;
			case "m_bShowTargetsToEnemy": m_bShowTargetsToEnemy = value != 0; return true;
			case "m_iTimeLimitMinutes":
			{
				int oldMinutes = m_iTimeLimitMinutes;
				m_iTimeLimitMinutes = value;

				// The round's clock is already running
				if (Replication.IsServer() && m_iPhase == CRF_EFireMissionPhase.LIVE)
				{
					m_fDeadline = CRF_SpecialsHelper.MoveDeadline(m_fDeadline, oldMinutes, m_iTimeLimitMinutes);
					m_iSecondsLeft = CRF_SpecialsHelper.GetSecondsUntil(m_fDeadline);
					Replication.BumpMe();
				}

				return true;
			}
			case "m_bPrisoners": m_bPrisoners = value != 0; return true;
		}

		return super.COA_SetMissionSetting(name, value);
	}
}

//------------------------------------------------------------------------------------------------
//! Mortar shells are dropped down the tube by a loader, so no gunner fires them: the mode is handed the
//! shell here. Who fired it is read off the shell a moment later (vanilla blames the loader).
modded class SCR_MortarShellGadgetComponent
{
	override void OnShellFired(notnull BaseMuzzleComponent muzzle)
	{
		super.OnShellFired(muzzle);

		CRF_FireMissionGamemodeComponent fireMission = CRF_FireMissionGamemodeComponent.GetInstance();
		if (fireMission)
			fireMission.TrackShell(GetOwner(), 0);
	}
}
