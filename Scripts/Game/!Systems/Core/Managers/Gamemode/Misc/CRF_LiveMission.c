//------------------------------------------------------------------------------------------------
// Tells the website which phase the mission is in and who holds which slot, for the COALITION desktop
// app: its voice room opens when the game phase starts, and it lists people by squad.
//
// Dedicated server only, and only with a key in CRF_WebsiteApiConfig. The whole mission goes up each
// time, so one lost upload does no harm:
//   POST https://api.coalitiongroup.net/api/game/mission/live
//   { "v": 1, "session": 123, "phase": "slotting", "mission": "...", "players": 87, "sides": [
//     { "key": "BLUFOR", "name": "...", "color": [64, 96, 160], "squads": [
//       { "name": "...", "slots": [ { "role": "...", "guid": "...", "player": "..." }, { "role": "..." } ] } ] } ] }
// The website (backend/src/missionRoutes.ts) reads exactly these fields.
//
// It is sent when the phase or a slot changes, and every 15 seconds otherwise: the website and the voice
// server forget a mission they stop hearing about, which is also how they notice that a server is gone.
//------------------------------------------------------------------------------------------------
class CRF_LiveMission
{
	// Tells this run of the server from the one before it, and from other servers
	protected int m_iSession;

	protected int m_iSentSignature;
	protected int m_iSecondsSinceSent;
	protected bool m_bSlotsEdited;

	protected ref RestCallback m_Callback;
	protected bool m_bWaiting;
	protected bool m_bLastFailed;

	//------------------------------------------------------------------------------------------------
	void Start()
	{
		if (RplSession.Mode() != RplMode.Dedicated || CRF_WebsiteApiConfig.GetGameServerKey().IsEmpty())
			return;

		m_iSession = System.GetUnixTime();

		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		if (gamemode)
			gamemode.GetOnStateChanged().Insert(OnPhaseChanged);

		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (slottingManager)
			slottingManager.GetOnSlottingUpdate().Insert(OnSlotsEdited);

		// Every 2 seconds a cheap look at the slots, see Check
		GetGame().GetCallqueue().CallLater(Check, 2000, true);
	}

	//------------------------------------------------------------------------------------------------
	void ~CRF_LiveMission()
	{
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(Check);
	}

	//------------------------------------------------------------------------------------------------
	//! The voice room opens or closes with the phase, so this doesn't wait for the next look
	protected void OnPhaseChanged()
	{
		m_bWaiting = false;
		Send();
	}

	//------------------------------------------------------------------------------------------------
	//! Squads renamed or put in another order. This can fire many times in a row, so only note it.
	protected void OnSlotsEdited()
	{
		m_bSlotsEdited = true;
	}

	//------------------------------------------------------------------------------------------------
	protected void Check()
	{
		m_iSecondsSinceSent += 2;

		// One upload at a time. An answer that never comes is given up on.
		if (m_bWaiting && m_iSecondsSinceSent < 20)
			return;

		if (m_bSlotsEdited || m_iSecondsSinceSent >= 15 || GetSignature() != m_iSentSignature)
			Send();
	}

	//------------------------------------------------------------------------------------------------
	//! A number that changes when a slot is added, removed, taken or left
	protected int GetSignature()
	{
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!slottingManager)
			return 0;

		int signature = 17;
		foreach (int slotId, COA_SlotData slotData : slottingManager.GetSlotMap())
		{
			if (slotData)
				signature = (signature * 31 + slotId) * 31 + slotData.GetSlotCurrentPlayerId();
		}

		return signature;
	}

	//------------------------------------------------------------------------------------------------
	protected void Send()
	{
		RestApi rest = GetGame().GetRestApi();
		if (!rest)
			return;

		// Contexts are shared per base URL, so this one is different from every other in CRF (see CRF_AARManager)
		RestContext context = rest.GetContext("https://api.coalitiongroup.net/api/game/mission");
		if (!context)
			return;

		m_iSentSignature = GetSignature();
		m_iSecondsSinceSent = 0;
		m_bSlotsEdited = false;
		m_bWaiting = true;

		m_Callback = new RestCallback();
		m_Callback.SetOnSuccess(OnSent);
		m_Callback.SetOnError(OnFailed);
		context.SetTimeout(10);
		context.SetHeaders("Content-Type,application/json,x-game-server-key," + CRF_WebsiteApiConfig.GetGameServerKey());
		context.POST(m_Callback, "/live", BuildJson());
	}

	//------------------------------------------------------------------------------------------------
	protected void OnSent(RestCallback callback)
	{
		if (callback != m_Callback)
			return;

		m_bWaiting = false;
		if (m_bLastFailed)
			Print("[CRF_LiveMission] The website gets the mission again", LogLevel.NORMAL);

		m_bLastFailed = false;
	}

	//------------------------------------------------------------------------------------------------
	//! The next look or the 15 seconds send it again. Logged once, not every time.
	protected void OnFailed(RestCallback callback)
	{
		if (callback != m_Callback)
			return;

		m_bWaiting = false;
		if (!m_bLastFailed)
			Print("[CRF_LiveMission] The website didn't take the mission, HTTP code " + callback.GetHttpCode(), LogLevel.WARNING);

		m_bLastFailed = true;
	}

	//------------------------------------------------------------------------------------------------
	protected string GetPhaseName()
	{
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		if (!gamemode)
			return "none";

		switch (gamemode.m_GamemodeState)
		{
			case COA_EGamemodeState.BRIEFING: return "briefing";
			case COA_EGamemodeState.SLOTTING: return "slotting";
			case COA_EGamemodeState.GAME: return "game";
			case COA_EGamemodeState.AAR: return "aar";
		}

		return "none";
	}

	//------------------------------------------------------------------------------------------------
	protected string BuildJson()
	{
		string sides;
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (slottingManager)
		{
			array<FactionKey> factionKeys = {"BLUFOR", "OPFOR", "INDFOR", "CIV"};
			foreach (FactionKey factionKey : factionKeys)
			{
				string side = BuildSide(slottingManager, factionKey);
				if (side.IsEmpty())
					continue;

				if (!sides.IsEmpty())
					sides += ",";

				sides += side;
			}
		}

		string json = "{\"v\":1,\"session\":" + m_iSession.ToString();
		json += ",\"phase\":\"" + GetPhaseName() + "\"";
		json += ",\"mission\":" + CRF_RallyJson.Str(GetGame().GetMissionName());
		json += ",\"players\":" + GetGame().GetPlayerManager().GetPlayerCount().ToString();
		json += ",\"sides\":[" + sides + "]}";
		return json;
	}

	//------------------------------------------------------------------------------------------------
	//! \return one side with its squads in slotting-screen order, or an empty string without any
	protected string BuildSide(notnull COA_SlottingManager slottingManager, FactionKey factionKey)
	{
		FactionManager factionManager = GetGame().GetFactionManager();
		if (!factionManager)
			return string.Empty;

		Faction faction = factionManager.GetFactionByKey(factionKey);
		if (!faction)
			return string.Empty;

		// Many slots share a role, and looking a name up goes through the side's gearscript
		map<int, string> roleNames = new map<int, string>();

		string squads;
		array<SCR_AIGroup> groups = slottingManager.GetAllGroups(factionKey);
		foreach (SCR_AIGroup group : groups)
		{
			RplComponent groupRpl = RplComponent.Cast(group.FindComponent(RplComponent));
			if (!groupRpl)
				continue;

			string slots;
			array<int> slotIds = slottingManager.GetAllSlotIDsForGroup(groupRpl.Id());
			foreach (int slotId : slotIds)
			{
				COA_SlotData slotData = slottingManager.GetSlotData(slotId);
				if (!slotData)
					continue;

				if (!slots.IsEmpty())
					slots += ",";

				slots += BuildSlot(slotData, roleNames);
			}

			if (!squads.IsEmpty())
				squads += ",";

			squads += "{\"name\":" + CRF_RallyJson.Str(Readable(group.GetCustomNameWithOriginal())) + ",\"slots\":[" + slots + "]}";
		}

		if (squads.IsEmpty())
			return string.Empty;

		// Faction colours are linear, as widgets take them. The app wants ordinary screen colours.
		Color linear = faction.GetFactionColor();
		Color color = new Color(linear.R(), linear.G(), linear.B(), 1);
		color.LinearToSRGB();
		int red = Math.Round(Math.Clamp(color.R(), 0, 1) * 255);
		int green = Math.Round(Math.Clamp(color.G(), 0, 1) * 255);
		int blue = Math.Round(Math.Clamp(color.B(), 0, 1) * 255);

		string json = "{\"key\":\"" + factionKey + "\"";
		json += ",\"name\":" + CRF_RallyJson.Str(Readable(faction.GetFactionName()));
		json += ",\"color\":[" + red.ToString() + "," + green.ToString() + "," + blue.ToString() + "]";
		json += ",\"squads\":[" + squads + "]}";
		return json;
	}

	//------------------------------------------------------------------------------------------------
	protected string BuildSlot(notnull COA_SlotData slotData, notnull map<int, string> roleNames)
	{
		int role = slotData.GetSlotRole();
		string roleName;
		if (!roleNames.Find(role, roleName))
		{
			roleName = Readable(slotData.GetSlotName());
			roleNames.Set(role, roleName);
		}

		string json = "{\"role\":" + CRF_RallyJson.Str(roleName);

		int playerId = slotData.GetSlotCurrentPlayerId();
		if (playerId > 0)
		{
			json += ",\"guid\":" + CRF_RallyJson.Str(SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId));
			json += ",\"player\":" + CRF_RallyJson.Str(GetGame().GetPlayerManager().GetPlayerName(playerId));
		}

		return json + "}";
	}

	//------------------------------------------------------------------------------------------------
	//! Names can be string table keys
	protected string Readable(string name)
	{
		if (name.Contains("#"))
			return WidgetManager.Translate(name);

		return name;
	}
}
