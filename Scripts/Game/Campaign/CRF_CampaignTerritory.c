//------------------------------------------------------------------------------------------------
//! Owner codes of a territory square. The numbers are part of the website contract - don't reorder.
enum CRF_ECampaignOwner
{
	NONE,
	BLUFOR,
	OPFOR
}

//------------------------------------------------------------------------------------------------
//! The campaign's territory grid: square cells over the terrain, each held by a side. Ported from
//! Coalition Conflict's COA_AAS_Territory, with the same text format so the website, Conflict and CRF
//! all read each other's grids:
//!
//!   "1;<originX>;<originZ>;<cell>;<width>;<height>;<owner>:<count>,<owner>:<count>,..."   cells row by row,
//!   from the south-west corner (origin) - x east, z north
//!
//! The server keeps it (CRF_CampaignFrontline) and replicates the text (CRF_CampaignComponent.m_sTerritory);
//! clients decode it to draw (CRF_CampaignFrontlineMap).
class CRF_CampaignTerritory
{
	protected static const string VERSION = "1";

	float m_fOriginX;
	float m_fOriginZ;
	float m_fCell = 100;
	int m_iWidth;
	int m_iHeight;
	ref array<int> m_aOwners = {};

	//------------------------------------------------------------------------------------------------
	//! CRF_ECampaignOwner of a faction key, NONE for anyone else
	static int OwnerOfKey(FactionKey factionKey, FactionKey bluforKey, FactionKey opforKey)
	{
		if (factionKey.IsEmpty())
			return CRF_ECampaignOwner.NONE;

		if (factionKey == bluforKey)
			return CRF_ECampaignOwner.BLUFOR;

		if (factionKey == opforKey)
			return CRF_ECampaignOwner.OPFOR;

		return CRF_ECampaignOwner.NONE;
	}

	//------------------------------------------------------------------------------------------------
	//! CRF_ECampaignOwner of a faction, NONE for anyone else
	static int OwnerOf(Faction faction, FactionKey bluforKey, FactionKey opforKey)
	{
		if (!faction)
			return CRF_ECampaignOwner.NONE;

		return OwnerOfKey(faction.GetFactionKey(), bluforKey, opforKey);
	}

	//------------------------------------------------------------------------------------------------
	//! "<value>:<count>,<value>:<count>,..." into one value per cell, up to total cells. The rest is
	//! filled with fill. Used for the owners and for the website's sectorRuns.
	static void DecodeRuns(string data, int total, int fill, notnull array<int> values)
	{
		values.Clear();

		array<string> runs = {};
		data.Split(",", runs, true);
		foreach (string run : runs)
		{
			int colon = run.IndexOf(":");
			if (colon < 0)
				continue;

			int value = run.Substring(0, colon).ToInt();
			int length = run.Substring(colon + 1, run.Length() - colon - 1).ToInt();
			for (int n = 0; n < length && values.Count() < total; n++)
			{
				values.Insert(value);
			}
		}

		while (values.Count() < total)
		{
			values.Insert(fill);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! CRF_ECampaignOwner at a world position, NONE outside the grid
	int OwnerAtPosition(vector position)
	{
		int x, z;
		if (!CellAt(position, x, z))
			return CRF_ECampaignOwner.NONE;

		return m_aOwners[Index(x, z)];
	}

	//------------------------------------------------------------------------------------------------
	int Index(int x, int z)
	{
		return z * m_iWidth + x;
	}

	//------------------------------------------------------------------------------------------------
	//! CRF_ECampaignOwner of a cell, NONE outside the grid
	int OwnerAt(int x, int z)
	{
		if (x < 0 || z < 0 || x >= m_iWidth || z >= m_iHeight)
			return CRF_ECampaignOwner.NONE;

		return m_aOwners[Index(x, z)];
	}

	//------------------------------------------------------------------------------------------------
	//! The cell a world position falls in
	bool CellAt(vector position, out int x, out int z)
	{
		x = Math.Floor((position[0] - m_fOriginX) / m_fCell);
		z = Math.Floor((position[2] - m_fOriginZ) / m_fCell);
		return x >= 0 && z >= 0 && x < m_iWidth && z < m_iHeight;
	}

	//------------------------------------------------------------------------------------------------
	//! How many cells the side holds
	int Count(int side)
	{
		int count;
		foreach (int owner : m_aOwners)
		{
			if (owner == side)
				count++;
		}

		return count;
	}

	//------------------------------------------------------------------------------------------------
	//! Per cell: how far it is from the nearest cell the side holds, in cells (0 inside it). Two-pass
	//! chamfer distance (1 along, 1.414 diagonally) - close to straight-line distance, and cheap.
	void DistanceFrom(int side, notnull array<float> field)
	{
		int total = m_iWidth * m_iHeight;
		float far = m_iWidth + m_iHeight;
		field.Clear();
		for (int i = 0; i < total; i++)
		{
			if (m_aOwners[i] == side)
				field.Insert(0);
			else
				field.Insert(far);
		}

		float diagonal = 1.414;
		for (int z = 0; z < m_iHeight; z++)
		{
			for (int x = 0; x < m_iWidth; x++)
			{
				int cell = Index(x, z);
				float best = field[cell];
				if (x > 0)
					best = Math.Min(best, field[cell - 1] + 1);
				if (z > 0)
				{
					best = Math.Min(best, field[cell - m_iWidth] + 1);
					if (x > 0)
						best = Math.Min(best, field[cell - m_iWidth - 1] + diagonal);
					if (x + 1 < m_iWidth)
						best = Math.Min(best, field[cell - m_iWidth + 1] + diagonal);
				}

				field[cell] = best;
			}
		}

		for (int z2 = m_iHeight - 1; z2 >= 0; z2--)
		{
			for (int x2 = m_iWidth - 1; x2 >= 0; x2--)
			{
				int cell2 = Index(x2, z2);
				float best2 = field[cell2];
				if (x2 + 1 < m_iWidth)
					best2 = Math.Min(best2, field[cell2 + 1] + 1);
				if (z2 + 1 < m_iHeight)
				{
					best2 = Math.Min(best2, field[cell2 + m_iWidth] + 1);
					if (x2 + 1 < m_iWidth)
						best2 = Math.Min(best2, field[cell2 + m_iWidth + 1] + diagonal);
					if (x2 > 0)
						best2 = Math.Min(best2, field[cell2 + m_iWidth - 1] + diagonal);
				}

				field[cell2] = best2;
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	vector CellCentre(int x, int z)
	{
		return Vector(m_fOriginX + (x + 0.5) * m_fCell, 0, m_fOriginZ + (z + 0.5) * m_fCell);
	}

	//------------------------------------------------------------------------------------------------
	string Encode()
	{
		string data = string.Format("%1;%2;%3;%4;%5;%6;", VERSION, Math.Round(m_fOriginX), Math.Round(m_fOriginZ), Math.Round(m_fCell), m_iWidth, m_iHeight);
		int count = m_aOwners.Count();
		int i = 0;
		while (i < count)
		{
			int owner = m_aOwners[i];
			int run = 1;
			while (i + run < count && m_aOwners[i + run] == owner)
			{
				run++;
			}

			data += owner.ToString() + ":" + run.ToString() + ",";
			i += run;
		}

		return data;
	}

	//------------------------------------------------------------------------------------------------
	bool Decode(string data)
	{
		array<string> parts = {};
		data.Split(";", parts, false);
		if (parts.Count() < 7 || parts[0] != VERSION)
			return false;

		m_fOriginX = parts[1].ToFloat();
		m_fOriginZ = parts[2].ToFloat();
		m_fCell = parts[3].ToFloat();
		m_iWidth = parts[4].ToInt();
		m_iHeight = parts[5].ToInt();
		if (m_fCell <= 0 || m_iWidth <= 0 || m_iHeight <= 0)
			return false;

		// Short data: the rest is nobody's. Owners this build doesn't know are nobody's too.
		DecodeRuns(parts[6], m_iWidth * m_iHeight, CRF_ECampaignOwner.NONE, m_aOwners);
		foreach (int i, int owner : m_aOwners)
		{
			if (owner < CRF_ECampaignOwner.NONE || owner > CRF_ECampaignOwner.OPFOR)
				m_aOwners[i] = CRF_ECampaignOwner.NONE;
		}

		return true;
	}
}
