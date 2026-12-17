//------------------------------------------------------------------------------------------------
//! Server: the territory each side holds, as squares, and how it moves during a campaign battle.
//! Ported from Coalition Conflict's COA_AAS_Frontline. What is the same:
//!  - A square only one side's living, conscious players stand in is taken once they've held it for the
//!    capture time; defenders in it as well stop the clock, leaving resets it.
//!  - A square taken away from that side's territory (a team dropped or driven past the front) takes the
//!    shortest strip of squares back to it along - the front bulges out to them instead of leaving islands.
//!  - Sea squares belong to nobody, for good.
//! What is different:
//!  - No bases. The grid is not seeded from the nearest base, it is the campaign's saved grid from the
//!    website (or, with no website, the whole terrain given to one side).
//!  - Only squares of the battle's play sectors can change hands. The rest of the country is shown, not fought.
//!  - It only runs while the round is live (CRF_CampaignComponent starts and stops it).
//! Owned by CRF_CampaignComponent, which replicates the result (m_sTerritory) to everyone. Changes are
//! published at most every publish interval, because the text is the whole map.
class CRF_CampaignFrontline
{
	protected static const int MAX_CELLS = 40000;
	protected static const int NO_SECTOR = -1;

	protected CRF_CampaignComponent m_Campaign;
	protected FactionKey m_sBluforKey;
	protected FactionKey m_sOpforKey;
	protected ref CRF_CampaignTerritory m_Territory = new CRF_CampaignTerritory();
	protected ref array<int> m_aSector = {};		// per cell: the campaign sector's index, -1 = sea / unknown
	protected ref array<bool> m_aPlayable = {};		// per cell: land that can change hands in this battle
	protected ref map<int, ref array<int>> m_mSectorCells = new map<int, ref array<int>>();	// sector -> its cells, built on first use
	protected bool m_bSeeded;
	protected bool m_bHasSectors;

	protected float m_fCaptureTime;
	protected float m_fTick;
	protected float m_fPublishInterval;
	protected bool m_bRunning;
	protected bool m_bUnpublished;
	protected float m_fSincePublish;

	// Squares being taken: cell -> taking side, and for how long [s]
	protected ref map<int, int> m_mTakingSide = new map<int, int>();
	protected ref map<int, float> m_mTakingTime = new map<int, float>();

	//------------------------------------------------------------------------------------------------
	void CRF_CampaignFrontline(CRF_CampaignComponent campaign, FactionKey bluforKey, FactionKey opforKey, float captureTime, float tick, float publishInterval)
	{
		m_Campaign = campaign;
		m_sBluforKey = bluforKey;
		m_sOpforKey = opforKey;
		m_fCaptureTime = Math.Max(1, captureTime);
		m_fTick = Math.Max(1, tick);
		m_fPublishInterval = Math.Max(m_fTick, publishInterval);
	}

	//------------------------------------------------------------------------------------------------
	void ~CRF_CampaignFrontline()
	{
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(Tick);
	}

	//------------------------------------------------------------------------------------------------
	//! The campaign's saved grid.
	//! \param[in] territory who holds every square (CRF_CampaignTerritory text)
	//! \param[in] sectorRuns the sector of every square, same cell order ("<sector index, -1 sea>:<count>,")
	//! \param[in] playSectors the sectors whose squares can change hands in this battle
	//! \return false when the territory text can't be read - nothing is seeded then
	bool Seed(string territory, string sectorRuns, notnull array<int> playSectors)
	{
		if (!m_Territory.Decode(territory))
			return false;

		int total = m_Territory.m_iWidth * m_Territory.m_iHeight;
		m_bHasSectors = !sectorRuns.IsEmpty();
		CRF_CampaignTerritory.DecodeRuns(sectorRuns, total, NO_SECTOR, m_aSector);

		m_aPlayable.Clear();
		m_mSectorCells.Clear();
		int playable;
		for (int cell = 0; cell < total; cell++)
		{
			bool canChange;
			if (m_bHasSectors)
				canChange = m_aSector[cell] != NO_SECTOR && playSectors.Contains(m_aSector[cell]);
			else
				canChange = m_Territory.m_aOwners[cell] != CRF_ECampaignOwner.NONE;	// no sector sheet: every held square, nobody's is the sea

			m_aPlayable.Insert(canChange);
			if (canChange)
				playable++;
		}

		m_bSeeded = true;
		ResetTaking();
		Print(string.Format("[CRF_Campaign] Frontline: %1 x %2 cells of %3 m from the campaign, %4 can change hands", m_Territory.m_iWidth, m_Territory.m_iHeight, m_Territory.m_fCell, playable), LogLevel.NORMAL);
		Publish();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! No campaign grid: the whole terrain in squares, every land square to one side, all of it in play
	//! \param[in] owner CRF_ECampaignOwner holding everything at the start
	void SeedWholeTerrain(int owner, float cellSize)
	{
		vector minimum, maximum;
		GetGame().GetWorld().GetBoundBox(minimum, maximum);

		// Too many squares for the area: make them bigger (in 25 m steps) rather than fail
		float cell = Math.Max(25, cellSize);
		float area = (maximum[0] - minimum[0]) * (maximum[2] - minimum[2]);
		if (area / (cell * cell) > MAX_CELLS)
		{
			cell = Math.Ceil(Math.Sqrt(area / MAX_CELLS) / 25) * 25;
			while (Math.Ceil((maximum[0] - minimum[0]) / cell + 1) * Math.Ceil((maximum[2] - minimum[2]) / cell + 1) > MAX_CELLS)
			{
				cell += 25;
			}
		}

		m_Territory.m_fCell = cell;
		m_Territory.m_fOriginX = Math.Floor(minimum[0] / cell) * cell;
		m_Territory.m_fOriginZ = Math.Floor(minimum[2] / cell) * cell;
		m_Territory.m_iWidth = Math.Ceil((maximum[0] - m_Territory.m_fOriginX) / cell);
		m_Territory.m_iHeight = Math.Ceil((maximum[2] - m_Territory.m_fOriginZ) / cell);

		m_Territory.m_aOwners.Clear();
		m_aSector.Clear();
		m_aPlayable.Clear();
		m_mSectorCells.Clear();
		m_bHasSectors = false;
		for (int z = 0; z < m_Territory.m_iHeight; z++)
		{
			for (int x = 0; x < m_Territory.m_iWidth; x++)
			{
				bool land = IsLand(x, z);
				m_aSector.Insert(NO_SECTOR);
				m_aPlayable.Insert(land);
				if (land)
					m_Territory.m_aOwners.Insert(owner);
				else
					m_Territory.m_aOwners.Insert(CRF_ECampaignOwner.NONE);
			}
		}

		m_bSeeded = true;
		ResetTaking();
		Print(string.Format("[CRF_Campaign] Frontline: no campaign grid - %1 x %2 cells of %3 m, all held by owner %4", m_Territory.m_iWidth, m_Territory.m_iHeight, cell, owner), LogLevel.NORMAL);
		Publish();
	}

	//------------------------------------------------------------------------------------------------
	bool IsSeeded()
	{
		return m_bSeeded;
	}

	//------------------------------------------------------------------------------------------------
	CRF_CampaignTerritory GetTerritory()
	{
		return m_Territory;
	}

	//------------------------------------------------------------------------------------------------
	//! The round is live: squares can be taken from now on
	void Start()
	{
		if (m_bRunning || !m_bSeeded)
			return;

		m_bRunning = true;
		ResetTaking();
		GetGame().GetCallqueue().CallLater(Tick, m_fTick * 1000, true);
	}

	//------------------------------------------------------------------------------------------------
	//! The round is over: the grid stays as it is, and everyone gets the final one
	void Stop()
	{
		if (m_bRunning)
			GetGame().GetCallqueue().Remove(Tick);

		m_bRunning = false;
		ResetTaking();
		if (m_bUnpublished)
			Publish();
	}

	//------------------------------------------------------------------------------------------------
	//! The grid as text, as it is right now (not the last one published)
	string Encode()
	{
		return m_Territory.Encode();
	}

	//------------------------------------------------------------------------------------------------
	//! A checkpoint's grid over the seeded one, after a restart
	//! \return false when it can't be read or isn't this battle's grid; nothing changes then
	bool Restore(string territory)
	{
		CRF_CampaignTerritory saved = new CRF_CampaignTerritory();
		if (!m_bSeeded || territory.IsEmpty() || !saved.Decode(territory))
			return false;

		if (saved.m_iWidth != m_Territory.m_iWidth || saved.m_iHeight != m_Territory.m_iHeight || saved.m_aOwners.Count() != m_Territory.m_aOwners.Count())
			return false;

		foreach (int cell, int owner : saved.m_aOwners)
			m_Territory.m_aOwners[cell] = owner;

		ResetTaking();
		Publish();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Campaign sector index at a world position, -1 for the sea, off the grid or without a sector sheet
	int SectorAt(vector position)
	{
		int x, z;
		if (!m_bSeeded || !m_Territory.CellAt(position, x, z))
			return NO_SECTOR;

		return m_aSector[m_Territory.Index(x, z)];
	}

	//------------------------------------------------------------------------------------------------
	//! Share (0-1) of a sector's squares the side holds, -1 when the sector has no squares on this grid.
	//! Walks the sector's squares - fine for a result check or a slow timer, not for every frame.
	float SectorShare(int sector, int side)
	{
		array<int> cells = SectorCells(sector);
		if (!cells || cells.IsEmpty())
			return -1;

		float held;
		foreach (int cell : cells)
		{
			if (m_Territory.m_aOwners[cell] == side)
				held += 1;
		}

		return held / cells.Count();
	}

	//------------------------------------------------------------------------------------------------
	//! Can the square at this position change hands in this battle
	bool IsPlayable(vector position)
	{
		int x, z;
		if (!m_bSeeded || !m_Territory.CellAt(position, x, z))
			return false;

		return m_aPlayable[m_Territory.Index(x, z)];
	}

	//------------------------------------------------------------------------------------------------
	protected array<int> SectorCells(int sector)
	{
		if (!m_bSeeded || !m_bHasSectors || sector == NO_SECTOR)
			return null;

		array<int> cells = m_mSectorCells.Get(sector);
		if (cells)
			return cells;

		cells = {};
		foreach (int cell, int cellSector : m_aSector)
		{
			if (cellSector == sector)
				cells.Insert(cell);
		}

		m_mSectorCells.Set(sector, cells);
		return cells;
	}

	//------------------------------------------------------------------------------------------------
	protected void ResetTaking()
	{
		m_mTakingSide.Clear();
		m_mTakingTime.Clear();
	}

	//------------------------------------------------------------------------------------------------
	//! Where the living players stand, and what that takes
	protected void Tick()
	{
		if (!m_bSeeded || m_Territory.m_aOwners.IsEmpty())
			return;

		// Cell -> bit per side standing in it
		map<int, int> presence = new map<int, int>();
		array<int> playerIds = {};
		GetGame().GetPlayerManager().GetPlayers(playerIds);
		foreach (int playerId : playerIds)
		{
			SCR_ChimeraCharacter character = SCR_ChimeraCharacter.Cast(GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId));
			if (!character)
				continue;

			CharacterControllerComponent controller = character.GetCharacterController();
			if (!controller || controller.IsDead() || controller.IsUnconscious())
				continue;

			int side = CRF_CampaignTerritory.OwnerOf(character.GetFaction(), m_sBluforKey, m_sOpforKey);
			int x, z;
			if (side == CRF_ECampaignOwner.NONE || !m_Territory.CellAt(character.GetOrigin(), x, z))
				continue;

			int cell = m_Territory.Index(x, z);
			presence.Set(cell, presence.Get(cell) | (1 << side));
		}

		map<int, int> takingSide = new map<int, int>();
		map<int, float> takingTime = new map<int, float>();
		foreach (int presentCell, int sides : presence)
		{
			int soleSide = SoleSide(sides);
			if (soleSide == CRF_ECampaignOwner.NONE || !m_aPlayable[presentCell] || m_Territory.m_aOwners[presentCell] == soleSide)
				continue;

			float held = m_fTick;
			if (m_mTakingSide.Get(presentCell) == soleSide)
				held += m_mTakingTime.Get(presentCell);

			if (held >= m_fCaptureTime)
			{
				int cellX = presentCell % m_Territory.m_iWidth;
				int cellZ = presentCell / m_Territory.m_iWidth;
				bool cutOff = !Borders(cellX, cellZ, soleSide);
				m_Territory.m_aOwners[presentCell] = soleSide;
				if (cutOff)
					JoinToTerritory(presentCell, soleSide);

				m_bUnpublished = true;
				continue;
			}

			takingSide.Set(presentCell, soleSide);
			takingTime.Set(presentCell, held);
		}

		// Squares nobody is still taking start over
		m_mTakingSide = takingSide;
		m_mTakingTime = takingTime;

		m_fSincePublish += m_fTick;
		if (m_bUnpublished && m_fSincePublish >= m_fPublishInterval)
			Publish();
	}

	//------------------------------------------------------------------------------------------------
	//! The one side in a presence mask, NONE when it's nobody or contested
	protected int SoleSide(int sides)
	{
		for (int side = CRF_ECampaignOwner.BLUFOR; side <= CRF_ECampaignOwner.OPFOR; side++)
		{
			if (sides == (1 << side))
				return side;
		}

		return CRF_ECampaignOwner.NONE;
	}

	//------------------------------------------------------------------------------------------------
	//! Is any of a square above the sea: its centre or a point near each corner (so the beach counts)
	protected bool IsLand(int x, int z)
	{
		BaseWorld world = GetGame().GetWorld();
		if (!world.IsOcean())
			return true;

		float sea = world.GetOceanBaseHeight();
		float cell = m_Territory.m_fCell;
		float x0 = m_Territory.m_fOriginX + x * cell;
		float z0 = m_Territory.m_fOriginZ + z * cell;
		// Centre, then the four corners (as fractions of the square)
		array<float> u = {0.5, 0.15, 0.85, 0.15, 0.85};
		array<float> v = {0.5, 0.15, 0.15, 0.85, 0.85};
		foreach (int sample, float fraction : u)
		{
			if (world.GetSurfaceY(x0 + fraction * cell, z0 + v[sample] * cell) > sea)
				return true;
		}

		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! Does a square touch the side's territory (edge to edge)
	protected bool Borders(int x, int z, int side)
	{
		return m_Territory.OwnerAt(x - 1, z) == side || m_Territory.OwnerAt(x + 1, z) == side
			|| m_Territory.OwnerAt(x, z - 1) == side || m_Territory.OwnerAt(x, z + 1) == side;
	}

	//------------------------------------------------------------------------------------------------
	//! A square taken away from the side's territory: the shortest strip of squares in play (edge to edge)
	//! from it back to that territory goes to the side too. Nothing more when there's no way back through
	//! squares in play - a landing from the sea starts as its own pocket.
	protected void JoinToTerritory(int start, int side)
	{
		int width = m_Territory.m_iWidth;
		array<int> stepX = {-1, 1, 0, 0};
		array<int> stepZ = {0, 0, -1, 1};

		// Breadth-first out from the pocket: square -> the square it was reached from
		map<int, int> previous = new map<int, int>();
		previous.Set(start, -1);
		array<int> queue = {start};
		int head;
		int reached = -1;	// the last square before the side's territory
		while (head < queue.Count() && reached == -1)
		{
			int cell = queue[head];
			head++;

			int x = cell % width;
			int z = cell / width;
			for (int i = 0; i < 4; i++)
			{
				int nx = x + stepX[i];
				int nz = z + stepZ[i];
				if (nx < 0 || nz < 0 || nx >= width || nz >= m_Territory.m_iHeight)
					continue;

				int next = m_Territory.Index(nx, nz);
				if (previous.Contains(next))
					continue;

				// The side's own ground ends the search, in play or not (the staging sector behind the front)
				if (m_Territory.m_aOwners[next] == side)
				{
					reached = cell;
					break;
				}

				if (!m_aPlayable[next])
					continue;

				previous.Set(next, cell);
				queue.Insert(next);
			}
		}

		// Back along the way to the pocket
		while (reached != -1)
		{
			m_Territory.m_aOwners[reached] = side;
			reached = previous.Get(reached);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void Publish()
	{
		m_bUnpublished = false;
		m_fSincePublish = 0;
		m_Campaign.SetTerritory(m_Territory.Encode());
	}
}
