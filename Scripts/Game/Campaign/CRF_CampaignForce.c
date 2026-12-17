//------------------------------------------------------------------------------------------------
//! One line of a side's committed force: a vehicle class, a weapon package, a stratagem, or a share
//! of one of those given to an element
class CRF_CampaignForceItem
{
	string m_sKey;		// the campaign's key: "apc", "mg", "recon"
	int m_iCount = 1;
	string m_sName;		// "APC", "Machine gun team", "Recon flyover"
	string m_sElement;	// assignments only: the roster element it was given to

	//------------------------------------------------------------------------------------------------
	//! "2 x APC", or just the name for a single one
	string Text()
	{
		if (m_iCount == 1)
			return m_sName;

		return string.Format("%1 x %2", m_iCount, m_sName);
	}
}

//------------------------------------------------------------------------------------------------
//! What one side committed to this battle on the website (contract v2). The website sends flat text
//! lists so the game needs no schema:
//!   hulls and packages  "<key>|<count>|<name>"
//!   stratagems          "<key>|<name>"
//!   assignments         "<element>|<key>|<count>|<name>"
class CRF_CampaignForce
{
	// The campaign's stratagem keys
	static const string STRATAGEM_WEATHER = "weather";
	static const string STRATAGEM_RECON = "recon";
	static const string STRATAGEM_FORWARD = "forward";
	static const string STRATAGEM_FIRE = "fire";
	static const string STRATAGEM_RESERVE = "reserve";

	int m_iSide;			// CRF_ECampaignOwner
	int m_iTickets = -1;	// -1 = not given
	int m_iFortifyPoints;	// the side's Fortify budget for this battle
	ref array<ref CRF_CampaignForceItem> m_aHulls = {};
	ref array<ref CRF_CampaignForceItem> m_aPackages = {};
	ref array<ref CRF_CampaignForceItem> m_aStratagems = {};
	ref array<ref CRF_CampaignForceItem> m_aAssignments = {};
	ref array<string> m_aSecondaries = {};

	//------------------------------------------------------------------------------------------------
	static CRF_CampaignForce Build(int side, int tickets, array<string> hulls, array<string> packages, array<string> stratagems, array<string> assignments, array<string> secondaries)
	{
		CRF_CampaignForce force = new CRF_CampaignForce();
		force.m_iSide = side;
		force.m_iTickets = tickets;

		array<string> parts = {};
		if (hulls)
		{
			foreach (string hull : hulls)
			{
				CRF_CampaignForceItem hullItem = ParseCounted(hull, parts);
				if (hullItem)
					force.m_aHulls.Insert(hullItem);
			}
		}

		if (packages)
		{
			foreach (string pack : packages)
			{
				CRF_CampaignForceItem packItem = ParseCounted(pack, parts);
				if (packItem)
					force.m_aPackages.Insert(packItem);
			}
		}

		if (stratagems)
		{
			foreach (string stratagem : stratagems)
			{
				parts.Clear();
				stratagem.Split("|", parts, false);
				if (parts.Count() < 1 || parts[0].IsEmpty())
					continue;

				CRF_CampaignForceItem stratagemItem = new CRF_CampaignForceItem();
				stratagemItem.m_sKey = parts[0];
				stratagemItem.m_sName = parts[0];
				if (parts.Count() > 1 && !parts[1].IsEmpty())
					stratagemItem.m_sName = parts[1];

				force.m_aStratagems.Insert(stratagemItem);
			}
		}

		if (assignments)
		{
			foreach (string assignment : assignments)
			{
				parts.Clear();
				assignment.Split("|", parts, false);
				if (parts.Count() < 3 || parts[0].IsEmpty() || parts[1].IsEmpty())
					continue;

				CRF_CampaignForceItem given = new CRF_CampaignForceItem();
				given.m_sElement = parts[0];
				given.m_sKey = parts[1];
				given.m_iCount = Math.Max(1, parts[2].ToInt());
				given.m_sName = parts[1];
				if (parts.Count() > 3 && !parts[3].IsEmpty())
					given.m_sName = parts[3];

				force.m_aAssignments.Insert(given);
			}
		}

		if (secondaries)
		{
			foreach (string secondary : secondaries)
			{
				if (!secondary.IsEmpty())
					force.m_aSecondaries.Insert(secondary);
			}
		}

		return force;
	}

	//------------------------------------------------------------------------------------------------
	//! "<key>|<count>|<name>" - null when it can't be read or the count is zero
	protected static CRF_CampaignForceItem ParseCounted(string text, notnull array<string> parts)
	{
		parts.Clear();
		text.Split("|", parts, false);
		if (parts.Count() < 2 || parts[0].IsEmpty())
			return null;

		int count = parts[1].ToInt();
		if (count <= 0)
			return null;

		CRF_CampaignForceItem item = new CRF_CampaignForceItem();
		item.m_sKey = parts[0];
		item.m_iCount = count;
		item.m_sName = parts[0];
		if (parts.Count() > 2 && !parts[2].IsEmpty())
			item.m_sName = parts[2];

		return item;
	}

	//------------------------------------------------------------------------------------------------
	//! Hulls of a vehicle class the side committed
	int CommittedHulls(string vehicleClass)
	{
		foreach (CRF_CampaignForceItem item : m_aHulls)
		{
			if (item.m_sKey == vehicleClass)
				return item.m_iCount;
		}

		return 0;
	}

	//------------------------------------------------------------------------------------------------
	//! Weapon packages of one kind the side committed
	int CommittedPackages(string key)
	{
		foreach (CRF_CampaignForceItem item : m_aPackages)
		{
			if (item.m_sKey == key)
				return item.m_iCount;
		}

		return 0;
	}

	//------------------------------------------------------------------------------------------------
	bool HasStratagem(string key)
	{
		foreach (CRF_CampaignForceItem item : m_aStratagems)
		{
			if (item.m_sKey == key)
				return true;
		}

		return false;
	}

	//------------------------------------------------------------------------------------------------
	string StratagemName(string key)
	{
		foreach (CRF_CampaignForceItem item : m_aStratagems)
		{
			if (item.m_sKey == key)
				return item.m_sName;
		}

		return key;
	}

	//------------------------------------------------------------------------------------------------
	//! "2 x APC, 1 x Tank" - empty for an empty list
	static string Join(notnull array<ref CRF_CampaignForceItem> items)
	{
		string text;
		foreach (CRF_CampaignForceItem item : items)
		{
			if (!text.IsEmpty())
				text += ", ";

			text += item.Text();
		}

		return text;
	}

	//------------------------------------------------------------------------------------------------
	//! The side's own briefing, a line each: what it brings, who was given what, its secondary
	//! objectives. Only ever sent to that side's players.
	//! \param[in] ownElement the reader's roster element: its share is listed first, as theirs
	void BuildBrief(notnull array<string> lines, string ownElement = "")
	{
		if (!ownElement.IsEmpty())
		{
			string own = "";
			foreach (CRF_CampaignForceItem mine : m_aAssignments)
			{
				if (mine.m_sElement != ownElement)
					continue;

				if (!own.IsEmpty())
					own += ", ";

				own += mine.Text();
			}

			if (!own.IsEmpty())
				lines.Insert(string.Format("Assigned to your element: %1", own));
		}

		if (m_iTickets >= 0)
			lines.Insert(string.Format("Respawn tickets: %1", m_iTickets));

		if (!m_aHulls.IsEmpty())
			lines.Insert("Vehicles: " + Join(m_aHulls));

		if (!m_aPackages.IsEmpty())
			lines.Insert("Weapon packages: " + Join(m_aPackages));

		if (m_iFortifyPoints > 0)
			lines.Insert(string.Format("Fortify budget: %1 points. Build with a Fortify Hammer during safe start.", m_iFortifyPoints));

		if (!m_aStratagems.IsEmpty())
			lines.Insert("Stratagems: " + Join(m_aStratagems));

		// Assignments, grouped by element in the order they arrived
		array<string> elements = {};
		foreach (CRF_CampaignForceItem assignment : m_aAssignments)
		{
			if (!elements.Contains(assignment.m_sElement))
				elements.Insert(assignment.m_sElement);
		}

		foreach (string element : elements)
		{
			string share = "";
			foreach (CRF_CampaignForceItem part : m_aAssignments)
			{
				if (part.m_sElement != element)
					continue;

				if (!share.IsEmpty())
					share += ", ";

				share += part.Text();
			}

			lines.Insert(string.Format("%1: %2", element, share));
		}

		foreach (int index, string secondary : m_aSecondaries)
			lines.Insert(string.Format("Secondary %1: %2", index + 1, secondary));
	}
}
