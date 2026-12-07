//------------------------------------------------------------------------------------------------
//! One filled role of the website event's roster
class CRF_EventRosterEntry
{
	string m_sGuid;				// the player's Arma GUID, lower case
	FactionKey m_sFactionKey;	// the faction the event side stands for
	string m_sGroup;			// group name, as written on the website
	string m_sRole;				// role name, as written on the website
	string m_sName;				// the player's website name
	string m_sKey;				// faction, group and role folded into one comparable text
	string m_sGroupKey;			// faction and group
}

//------------------------------------------------------------------------------------------------
//! Server: the roster of the website event this mission is played for, used by the game mode's
//! "Match slots to the event" option (added to COA_Gamemode by CRF). CRF_EventRosterRequest fetches
//! it and hands it over with CRF_EventRoster.Set(); the slot request is checked in CRF's
//! COA_PlayerRplToAuthorityManager.
//!
//! Entries are "<arma guid>|<side index>|<side name>|<group>|<role>|<player name>". Players are
//! matched by the Arma GUID saved on their website profile. Names are compared without case,
//! spaces or punctuation, so "1st Squad" and "1ST-SQUAD" are the same group.
//!
//! What a player may take:
//!  - On the roster: the slot of their role in their group. When the mission has no slot of that
//!    name in the group, any slot of the group. When it has no group of that name, any slot of
//!    their side.
//!  - Off the roster, or without a saved GUID: any slot that is not being held for a rostered player.
//! Until a roster arrives, and when the website has no event, nobody is held back.
class CRF_EventRoster
{
	protected static const string LOG = "[CRF_EventRoster]";
	protected static ref CRF_EventRoster s_Instance;

	protected string m_sTitle;
	protected ref map<string, ref CRF_EventRosterEntry> m_mByGuid = new map<string, ref CRF_EventRosterEntry>();
	protected ref map<string, int> m_mHeld = new map<string, int>();	// slot key -> roles the roster fills with a known GUID
	protected int m_iUnmatchable;										// roles filled by a player with no GUID saved

	//------------------------------------------------------------------------------------------------
	//! Null until a roster was handed over
	static CRF_EventRoster GetInstance()
	{
		return s_Instance;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: hand over the event's roster. An empty list clears it.
	static void Set(string title, array<string> lines)
	{
		if (!lines || lines.IsEmpty())
		{
			s_Instance = null;
			return;
		}

		s_Instance = new CRF_EventRoster(title, lines);
	}

	//------------------------------------------------------------------------------------------------
	static void Clear()
	{
		s_Instance = null;
	}

	//------------------------------------------------------------------------------------------------
	void CRF_EventRoster(string title, notnull array<string> lines)
	{
		m_sTitle = title;

		array<string> parts = {};
		foreach (string line : lines)
		{
			parts.Clear();
			line.Split("|", parts, false);
			if (parts.Count() < 6)
				continue;

			if (parts[0].IsEmpty())
			{
				m_iUnmatchable++;
				continue;
			}

			CRF_EventRosterEntry entry = new CRF_EventRosterEntry();
			entry.m_sGuid = parts[0];
			entry.m_sGuid.ToLower();
			entry.m_sFactionKey = FactionOfSide(parts[1].ToInt(), parts[2]);
			entry.m_sGroup = parts[3];
			entry.m_sRole = parts[4];
			entry.m_sName = parts[5];
			entry.m_sGroupKey = entry.m_sFactionKey + "/" + Fold(entry.m_sGroup);
			entry.m_sKey = entry.m_sGroupKey + "/" + Fold(entry.m_sRole);

			m_mByGuid.Set(entry.m_sGuid, entry);
			m_mHeld.Set(entry.m_sKey, m_mHeld.Get(entry.m_sKey) + 1);
		}

		Print(string.Format("%1 Roster of \"%2\": %3 player(s) matched by GUID, %4 without a saved GUID", LOG, m_sTitle, m_mByGuid.Count(), m_iUnmatchable), LogLevel.NORMAL);
	}

	//------------------------------------------------------------------------------------------------
	string GetTitle()
	{
		return m_sTitle;
	}

	//------------------------------------------------------------------------------------------------
	//! The connected player's role on the roster, null when they are not on it or have no GUID saved
	CRF_EventRosterEntry Find(int playerId)
	{
		if (playerId <= 0 || m_mByGuid.IsEmpty())
			return null;

		string guid = SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId);
		if (guid.IsEmpty())
			return null;

		guid.ToLower();
		return m_mByGuid.Get(guid);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: may this player take this slot for themselves
	//! \param[out] refusal what to tell the player when the answer is no
	bool CanTakeSlot(int playerId, notnull COA_SlotData slot, notnull COA_SlottingManager slottingManager, out string refusal)
	{
		string slotGroupKey = GroupKeyOf(slot);
		string slotKey = slotGroupKey + "/" + Fold(slot.GetSlotName());
		map<int, ref COA_SlotData> slots = slottingManager.GetSlotMap();

		CRF_EventRosterEntry entry = Find(playerId);
		if (entry)
		{
			// The tightest fit the mission has a slot for: their role, else their group, else their side
			bool roleExists;
			bool groupExists;
			foreach (int otherId, COA_SlotData other : slots)
			{
				if (!other || other.GetSlotFactionKey() != entry.m_sFactionKey)
					continue;

				string otherGroupKey = GroupKeyOf(other);
				if (otherGroupKey != entry.m_sGroupKey)
					continue;

				groupExists = true;
				if (otherGroupKey + "/" + Fold(other.GetSlotName()) == entry.m_sKey)
				{
					roleExists = true;
					break;
				}
			}

			bool allowed;
			if (roleExists)
				allowed = slotKey == entry.m_sKey;
			else if (groupExists)
				allowed = slotGroupKey == entry.m_sGroupKey;
			else
				allowed = slot.GetSlotFactionKey() == entry.m_sFactionKey;

			if (!allowed)
				refusal = string.Format("The event roster has you as %1 in %2 (%3). Take that slot.", entry.m_sRole, entry.m_sGroup, entry.m_sFactionKey);

			return allowed;
		}

		// Off the roster: free to take whatever is not being held for someone who is on it
		int held = m_mHeld.Get(slotKey);
		if (held <= 0)
			return true;

		int open;
		foreach (int seatId, COA_SlotData seat : slots)
		{
			if (!seat || seat.GetSlotFactionKey() != slot.GetSlotFactionKey())
				continue;

			if (GroupKeyOf(seat) + "/" + Fold(seat.GetSlotName()) != slotKey)
				continue;

			int occupant = seat.GetSlotCurrentPlayerId();
			if (occupant <= 0)
			{
				open++;
				continue;
			}

			// A rostered player already sitting in their slot no longer needs one held
			CRF_EventRosterEntry seated = Find(occupant);
			if (seated && seated.m_sKey == slotKey)
				held--;
		}

		if (open > held)
			return true;

		refusal = "That slot is held for a player on the event roster. Slot on the website to reserve one, or take an open slot.";
		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! Faction and group of a slot as one comparable text
	protected string GroupKeyOf(notnull COA_SlotData slot)
	{
		string groupName;
		SCR_AIGroup group = COA_EntityHelper.GetGroupFromRplId(slot.GetSlotCurrentGroup());
		if (group)
		{
			groupName = group.GetCustomName();
			if (groupName.IsEmpty())
				groupName = group.GetCustomNameWithOriginal();
		}

		return slot.GetSlotFactionKey() + "/" + Fold(groupName);
	}

	//------------------------------------------------------------------------------------------------
	//! The Lobby's faction for an event side: by its name when that names one, else by its place
	//! in the event (first side BLUFOR, second OPFOR, third INDFOR, fourth CIV)
	protected FactionKey FactionOfSide(int sideIndex, string sideName)
	{
		string folded = Fold(sideName);
		if (folded.Contains("blufor"))
			return "BLUFOR";

		if (folded.Contains("opfor"))
			return "OPFOR";

		if (folded.Contains("indfor") || folded.Contains("independent"))
			return "INDFOR";

		if (folded.Contains("civ"))
			return "CIV";

		switch (sideIndex)
		{
			case 0: return "BLUFOR";
			case 1: return "OPFOR";
			case 2: return "INDFOR";
		}

		return "CIV";
	}

	//------------------------------------------------------------------------------------------------
	//! Lower case letters and digits only
	protected string Fold(string text)
	{
		text.ToLower();
		string folded;
		for (int i = 0, length = text.Length(); i < length; i++)
		{
			int code = text.ToAscii(i);
			if ((code >= 48 && code <= 57) || (code >= 97 && code <= 122))
				folded += text.Get(i);
		}

		return folded;
	}
}
