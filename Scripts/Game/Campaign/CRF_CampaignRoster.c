//------------------------------------------------------------------------------------------------
//! One filled slot of the website's roster
class CRF_CampaignRosterEntry
{
	static const string RANK_COMMANDER = "C";
	static const string RANK_LEADER = "L";

	string m_sGuid;		// the player's Arma GUID as saved on their website profile, lower case; empty if none
	int m_iSide;		// CRF_ECampaignOwner
	string m_sElement;	// "1st Squad"
	string m_sRole;		// "Rifleman"
	string m_sName;		// their website name
	string m_sRank;		// RANK_COMMANDER, RANK_LEADER or empty

	//------------------------------------------------------------------------------------------------
	bool IsCommander()
	{
		return m_sRank == RANK_COMMANDER;
	}
}

//------------------------------------------------------------------------------------------------
//! Server: the website's roster for this battle (contract v2, "rosterBlufor"/"rosterOpfor"), entries
//! "<arma guid>|<element>|<role>|<name>|<rank>". Players are matched by the GUID on their website
//! profile, the same one the AAR and the emblems use. A player without one saved can't be matched and
//! is treated as off the roster: nothing is ever refused because of it.
class CRF_CampaignRoster
{
	protected ref map<string, ref CRF_CampaignRosterEntry> m_mByGuid = new map<string, ref CRF_CampaignRosterEntry>();
	protected ref array<ref CRF_CampaignRosterEntry> m_aEntries = {};

	//------------------------------------------------------------------------------------------------
	void CRF_CampaignRoster(array<string> blufor, array<string> opfor)
	{
		AddSide(CRF_ECampaignOwner.BLUFOR, blufor);
		AddSide(CRF_ECampaignOwner.OPFOR, opfor);
	}

	//------------------------------------------------------------------------------------------------
	protected void AddSide(int side, array<string> lines)
	{
		if (!lines)
			return;

		array<string> parts = {};
		foreach (string line : lines)
		{
			parts.Clear();
			line.Split("|", parts, false);
			if (parts.Count() < 4)
				continue;

			CRF_CampaignRosterEntry entry = new CRF_CampaignRosterEntry();
			entry.m_iSide = side;
			entry.m_sGuid = parts[0];
			entry.m_sGuid.ToLower();
			entry.m_sElement = parts[1];
			entry.m_sRole = parts[2];
			entry.m_sName = parts[3];
			if (parts.Count() > 4)
				entry.m_sRank = parts[4];

			m_aEntries.Insert(entry);
			if (!entry.m_sGuid.IsEmpty())
				m_mByGuid.Set(entry.m_sGuid, entry);
		}
	}

	//------------------------------------------------------------------------------------------------
	bool IsEmpty()
	{
		return m_aEntries.IsEmpty();
	}

	//------------------------------------------------------------------------------------------------
	//! Roster slots filled on a side, and how many of them can be matched to a player in game
	void Count(int side, out int filled, out int matchable)
	{
		filled = 0;
		matchable = 0;
		foreach (CRF_CampaignRosterEntry entry : m_aEntries)
		{
			if (entry.m_iSide != side)
				continue;

			filled++;
			if (!entry.m_sGuid.IsEmpty())
				matchable++;
		}
	}

	//------------------------------------------------------------------------------------------------
	//! The connected player's roster slot, null when they are not on it or can't be matched
	CRF_CampaignRosterEntry Find(int playerId)
	{
		if (m_mByGuid.IsEmpty())
			return null;

		UUID identity = SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId);
		if (identity.IsNull())
			return null;

		string guid = identity;
		guid.ToLower();
		return m_mByGuid.Get(guid);
	}

	//------------------------------------------------------------------------------------------------
	//! The side this player commands, NONE for anyone who is not a rostered Company Commander
	int CommanderSide(int playerId)
	{
		CRF_CampaignRosterEntry entry = Find(playerId);
		if (!entry || !entry.IsCommander())
			return CRF_ECampaignOwner.NONE;

		return entry.m_iSide;
	}
}

//------------------------------------------------------------------------------------------------
//! What one weapon package puts in a side's supply cache. Set on CRF_CampaignComponent; a package
//! without items for a side is handed out by the game master as before.
[BaseContainerProps(), SCR_BaseContainerCustomTitleFields({"m_sKey"}, "%1")]
class CRF_CampaignPackageItems
{
	[Attribute("", UIWidgets.EditBox, "The campaign's package key: mg, marksman, lat, mat, hmg, aa, engineers, fortification or mortar.")]
	string m_sKey;

	[Attribute("", UIWidgets.ResourceNamePicker, desc: "Items one of these packages gives BLUFOR: weapons, ammunition, tripods. List an item once for each one wanted.", params: "et")]
	ref array<ResourceName> m_aBluforItems;

	[Attribute("", UIWidgets.ResourceNamePicker, desc: "Items one of these packages gives OPFOR.", params: "et")]
	ref array<ResourceName> m_aOpforItems;
}
