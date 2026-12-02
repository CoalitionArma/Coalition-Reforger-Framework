//------------------------------------------------------------------------------------------------
//! Server: keeps the fighting at the front by giving away players deep in enemy territory. Ported from
//! Coalition Conflict's COA_AAS_BehindLines, without its base and objective exemptions (a campaign battle
//! has no Conflict bases):
//!  - Within the grace distance past their own side's territory nothing happens - flanking the front is fine.
//!  - Beyond it the player is told they're behind enemy lines, and from then on their rough position is
//!    pinged on the enemy's map (CRF_CampaignFrontlineMap) - every max interval just past the grace
//!    distance, down to every min interval at the deep distance and beyond.
//!  - Never in a helicopter (inserting, resupplying), never on ground nobody holds, and never for a side
//!    that holds no ground at all yet (a landing from the sea has no "own lines" to be behind).
//! Players only, alive and conscious. Runs on a slow timer while the round is live.
class CRF_CampaignBehindLines
{
	protected static const float PING_JITTER = 60;	// the ping is up to this far off the player [m]

	protected CRF_CampaignComponent m_Campaign;
	protected FactionKey m_sBluforKey;
	protected FactionKey m_sOpforKey;
	protected float m_fGrace;
	protected float m_fDeep;
	protected float m_fMaxInterval;
	protected float m_fMinInterval;
	protected float m_fTick;
	protected bool m_bRunning;

	// Distance of every cell from each side's territory [cells], rebuilt when the territory changes.
	// A side without any ground has no entry.
	protected ref map<int, ref array<float>> m_mDistance = new map<int, ref array<float>>();
	protected int m_iTerritoryVersion = -1;

	// Players behind the lines -> seconds to their next ping
	protected ref map<int, float> m_mNextPing = new map<int, float>();

	//------------------------------------------------------------------------------------------------
	void CRF_CampaignBehindLines(CRF_CampaignComponent campaign, FactionKey bluforKey, FactionKey opforKey, float grace, float deep, float maxInterval, float minInterval, float tick)
	{
		m_Campaign = campaign;
		m_sBluforKey = bluforKey;
		m_sOpforKey = opforKey;
		m_fGrace = grace;
		m_fDeep = Math.Max(deep, grace + 1);
		m_fMaxInterval = Math.Max(1, maxInterval);
		m_fMinInterval = Math.Clamp(minInterval, 1, m_fMaxInterval);
		m_fTick = Math.Max(1, tick);
	}

	//------------------------------------------------------------------------------------------------
	void ~CRF_CampaignBehindLines()
	{
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(Tick);
	}

	//------------------------------------------------------------------------------------------------
	void Start()
	{
		if (m_bRunning)
			return;

		m_bRunning = true;
		GetGame().GetCallqueue().CallLater(Tick, m_fTick * 1000, true);
	}

	//------------------------------------------------------------------------------------------------
	void Stop()
	{
		if (m_bRunning)
			GetGame().GetCallqueue().Remove(Tick);

		m_bRunning = false;
		m_mNextPing.Clear();
	}

	//------------------------------------------------------------------------------------------------
	protected void Tick()
	{
		CRF_CampaignTerritory territory = m_Campaign.GetServerTerritory();
		if (!territory)
			return;

		if (m_iTerritoryVersion != m_Campaign.GetTerritoryVersion())
		{
			m_iTerritoryVersion = m_Campaign.GetTerritoryVersion();
			m_mDistance.Clear();
			for (int side = CRF_ECampaignOwner.BLUFOR; side <= CRF_ECampaignOwner.OPFOR; side++)
			{
				if (territory.Count(side) == 0)
					continue;

				array<float> field = {};
				territory.DistanceFrom(side, field);
				m_mDistance.Set(side, field);
			}
		}

		map<int, float> nextPing = new map<int, float>();
		array<int> playerIds = {};
		GetGame().GetPlayerManager().GetPlayers(playerIds);
		foreach (int playerId : playerIds)
		{
			SCR_ChimeraCharacter character = SCR_ChimeraCharacter.Cast(GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId));
			float depth = Depth(territory, character);
			bool wasBehind = m_mNextPing.Contains(playerId);
			if (depth <= m_fGrace)
			{
				// Back on their side (not dead or gone - that just ends it quietly)
				if (wasBehind && depth >= 0)
					m_Campaign.NotifyBehindLines(playerId, false);

				continue;
			}

			// Deeper pings sooner: a countdown already running is cut short to the new interval
			float interval = Interval(depth);
			float remaining = interval;
			if (wasBehind)
				remaining = Math.Min(m_mNextPing.Get(playerId), interval) - m_fTick;
			else
				m_Campaign.NotifyBehindLines(playerId, true);

			if (remaining <= 0)
			{
				Ping(character);
				remaining = interval;
			}

			nextPing.Set(playerId, remaining);
		}

		// Anyone gone (left, died, back home) is forgotten
		m_mNextPing = nextPing;
	}

	//------------------------------------------------------------------------------------------------
	//! How far past their side's territory the player stands [m], 0 when it doesn't count there,
	//! -1 when there's no living, conscious character
	protected float Depth(notnull CRF_CampaignTerritory territory, SCR_ChimeraCharacter character)
	{
		if (!character)
			return -1;

		CharacterControllerComponent controller = character.GetCharacterController();
		if (!controller || controller.IsDead() || controller.IsUnconscious())
			return -1;

		int side = CRF_CampaignTerritory.OwnerOf(character.GetFaction(), m_sBluforKey, m_sOpforKey);
		array<float> field = m_mDistance.Get(side);
		if (!field)
			return 0;

		// Only the other side's ground - not the sea, nobody's ground, or anywhere off the grid
		int x, z;
		if (!territory.CellAt(character.GetOrigin(), x, z))
			return 0;

		int owner = territory.OwnerAt(x, z);
		if (owner == CRF_ECampaignOwner.NONE || owner == side)
			return 0;

		if (IsInAircraft(character))
			return 0;

		return field[territory.Index(x, z)] * territory.m_fCell;
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsInAircraft(notnull SCR_ChimeraCharacter character)
	{
		if (!character.IsInVehicle())
			return false;

		CompartmentAccessComponent access = character.GetCompartmentAccessComponent();
		if (!access)
			return false;

		IEntity vehicle = access.GetVehicleIn(character);
		if (!vehicle)
			return false;

		return vehicle.FindComponent(HelicopterControllerComponent) != null;
	}

	//------------------------------------------------------------------------------------------------
	//! Seconds between pings at a depth: max interval just past the grace distance, min from the deep distance
	protected float Interval(float depth)
	{
		float t = Math.Clamp((depth - m_fGrace) / (m_fDeep - m_fGrace), 0, 1);
		return Math.Lerp(m_fMaxInterval, m_fMinInterval, t);
	}

	//------------------------------------------------------------------------------------------------
	//! A rough position - somewhere within PING_JITTER of the player
	protected void Ping(notnull SCR_ChimeraCharacter character)
	{
		vector position = character.GetOrigin();
		float angle = Math.RandomFloat(0, Math.PI2);
		float offset = Math.RandomFloat(0, PING_JITTER);
		position[0] = position[0] + Math.Cos(angle) * offset;
		position[2] = position[2] + Math.Sin(angle) * offset;

		m_Campaign.RevealBehindLines(CRF_CampaignTerritory.OwnerOf(character.GetFaction(), m_sBluforKey, m_sOpforKey), position);
	}
}
