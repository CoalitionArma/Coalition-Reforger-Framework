//------------------------------------------------------------------------------------------------
//! One thing a staff member asked for on the desktop app's Admin page. The website fills in every field.
class CRF_AdminCommand
{
	int id;
	string kind;		// message, close, heal, respawn, teleport, kick or ban
	int player;			// player ID, or 0
	string guid;		// the player's identity, so a reused player ID never hits somebody else
	int target;			// teleport: the player to bring them to
	string side;		// message without a player: a faction key, STAFF, or empty for everyone
	string text;		// what to say, or the reason for a kick or ban
	int seconds;		// ban: how long, 0 for good
	string by;			// the staff member's name on the website
}

//------------------------------------------------------------------------------------------------
// Lets staff help from the COALITION desktop app without being in game: the website gets the players, the chat,
// the open tickets and the staff log, and answers with what staff asked for.
//
// Dedicated server only, and only with a key in CRF_WebsiteApiConfig:
//   POST https://api.coalitiongroup.net/api/game/admin/sync
//   { "v": 1, "session": 123, "phase": "game", "mission": "...",
//     "players": [ { "id": 5, "name": "...", "guid": "...", "side": "BLUFOR", "group": "...", "role": "...", "state": "alive", "staff": false } ],
//     "tickets": [ { "id": 5, "name": "...", "messages": [ { "sender": "...", "text": "..." } ] } ],
//     "chat": [ { "n": 1, "kind": "side", "player": 5, "name": "...", "text": "..." } ], "log": [ { "n": 2, "level": 1, "text": "..." } ],
//     "seen": 0, "done": [ { "id": 7, "ok": true, "text": "..." } ] }
//   Answer: { "every": 2, "commands": [ CRF_AdminCommand ] }
// The website (backend/src/adminRoutes.ts) checks who may do what. It says how often to report: every 2 seconds
// while somebody has the page open, every 10 otherwise.
//
// Chat and log lines are numbered and sent again until the website has them. A command comes again until "seen"
// reaches its number, and is only ever done once.
//
// Everything staff do from the app goes into the in-game staff log with their name, so staff in game and the
// website's session report see it too.
//------------------------------------------------------------------------------------------------
class CRF_AdminLink
{
	protected static const int MAX_WAITING_LINES = 300;
	protected static const int MAX_LINES_PER_UPLOAD = 100;
	protected static const int MAX_TEXT = 300;
	protected static const int SECONDS_AFTER_FAILURE = 30;
	// Time for the player to read why, before they are gone
	protected static const int REMOVE_DELAY_MS = 4000;

	protected static CRF_AdminLink s_Instance;

	// Tells this run of the server from the one before it, and from other servers
	protected int m_iSession;

	// JSON objects the website doesn't have yet, oldest first, and how many of them are in the running upload
	protected ref array<string> m_aChat = {};
	protected ref array<string> m_aLog = {};
	protected ref array<string> m_aDone = {};
	protected int m_iChatSent;
	protected int m_iLogSent;
	protected int m_iDoneSent;
	protected int m_iLastLine;

	protected int m_iSeenCommand;

	// Names of everyone who was here, for the tickets of those who left
	protected ref map<int, string> m_mNames = new map<int, string>();

	// The same names and roles go up every time, and making a JSON string of one is slow
	protected ref map<string, string> m_mQuoted = new map<string, string>();

	protected int m_iEvery = 10;
	protected int m_iSecondsSinceSent;
	protected ref RestCallback m_Callback;
	protected bool m_bWaiting;
	protected bool m_bLastFailed;

	//------------------------------------------------------------------------------------------------
	void Start()
	{
		if (RplSession.Mode() != RplMode.Dedicated || CRF_WebsiteApiConfig.GetGameServerKey().IsEmpty())
			return;

		s_Instance = this;
		m_iSession = System.GetUnixTime();
		COA_SessionLog.GetOnAdminAction().Insert(OnAdminAction);
		GetGame().GetCallqueue().CallLater(Check, 2000, true);
	}

	//------------------------------------------------------------------------------------------------
	void ~CRF_AdminLink()
	{
		// The next mission's link may already be there
		if (s_Instance == this)
			s_Instance = null;

		if (m_iSession == 0)
			return;

		COA_SessionLog.GetOnAdminAction().Remove(OnAdminAction);
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(Check);
	}

	// ── What goes up ─────────────────────────────────────────────────────────────────────────────
	//------------------------------------------------------------------------------------------------
	//! Server: a chat message for the app. Does nothing on a server that isn't linked.
	//! \param[in] kind all, side, group, near, vehicle or staff
	static void OnChat(string kind, int playerId, string text)
	{
		if (s_Instance)
			s_Instance.AddChat(kind, playerId, GetGame().GetPlayerManager().GetPlayerName(playerId), text);
	}

	//------------------------------------------------------------------------------------------------
	protected void AddChat(string kind, int playerId, string name, string text)
	{
		m_iLastLine++;
		string json = "{\"n\":" + m_iLastLine.ToString() + ",\"kind\":\"" + kind + "\",\"player\":" + playerId.ToString();
		json += ",\"name\":" + CRF_RallyJson.Str(name) + ",\"text\":" + CRF_RallyJson.Str(Shortened(text)) + "}";
		m_iChatSent = AddLine(m_aChat, json, m_iChatSent);
	}

	//------------------------------------------------------------------------------------------------
	//! COA_SessionLog: everything in the in-game staff log
	protected void OnAdminAction(string text, COA_EAdminLogLevel level)
	{
		m_iLastLine++;
		int levelNumber = level;
		string json = "{\"n\":" + m_iLastLine.ToString() + ",\"level\":" + levelNumber.ToString() + ",\"text\":" + CRF_RallyJson.Str(text) + "}";
		m_iLogSent = AddLine(m_aLog, json, m_iLogSent);
	}

	//------------------------------------------------------------------------------------------------
	//! With the website down the oldest lines go first
	//! \param[in] sent how many lines at the front are in the running upload
	//! \return the same after adding
	protected int AddLine(notnull array<string> lines, string json, int sent)
	{
		if (lines.Count() >= MAX_WAITING_LINES)
		{
			lines.RemoveOrdered(0);
			sent = Math.Max(0, sent - 1);
		}

		lines.Insert(json);
		return sent;
	}

	//------------------------------------------------------------------------------------------------
	protected void Check()
	{
		m_iSecondsSinceSent += 2;

		// One upload at a time. An answer that never comes is given up on.
		if (m_bWaiting && m_iSecondsSinceSent < 20)
			return;

		if (m_bWaiting || m_iSecondsSinceSent >= m_iEvery)
			Send();
	}

	//------------------------------------------------------------------------------------------------
	protected void Send()
	{
		RestApi rest = GetGame().GetRestApi();
		if (!rest)
			return;

		// Contexts are shared per base URL, so this one is different from every other in CRF (see CRF_AARManager)
		RestContext context = rest.GetContext("https://api.coalitiongroup.net/api/game/admin");
		if (!context)
			return;

		m_iSecondsSinceSent = 0;
		m_bWaiting = true;
		m_iChatSent = Math.Min(m_aChat.Count(), MAX_LINES_PER_UPLOAD);
		m_iLogSent = Math.Min(m_aLog.Count(), MAX_LINES_PER_UPLOAD);
		m_iDoneSent = Math.Min(m_aDone.Count(), MAX_LINES_PER_UPLOAD);

		string json = "{\"v\":1,\"session\":" + m_iSession.ToString();
		json += ",\"phase\":\"" + CRF_LiveMission.GetPhaseName() + "\"";
		json += ",\"mission\":" + CRF_RallyJson.Str(GetGame().GetMissionName());
		json += ",\"players\":[" + BuildPlayers() + "]";
		json += ",\"tickets\":[" + BuildTickets() + "]";
		json += ",\"chat\":[" + Joined(m_aChat, m_iChatSent) + "]";
		json += ",\"log\":[" + Joined(m_aLog, m_iLogSent) + "]";
		json += ",\"seen\":" + m_iSeenCommand.ToString();
		json += ",\"done\":[" + Joined(m_aDone, m_iDoneSent) + "]}";

		m_Callback = new RestCallback();
		m_Callback.SetOnSuccess(OnSent);
		m_Callback.SetOnError(OnFailed);
		context.SetTimeout(10);
		context.SetHeaders("Content-Type,application/json,x-game-server-key," + CRF_WebsiteApiConfig.GetGameServerKey());
		context.POST(m_Callback, "/sync", json);
	}

	//------------------------------------------------------------------------------------------------
	protected string Joined(notnull array<string> lines, int count)
	{
		string joined;
		for (int i = 0; i < count; i++)
		{
			if (i > 0)
				joined += ",";

			joined += lines[i];
		}

		return joined;
	}

	//------------------------------------------------------------------------------------------------
	protected string Quoted(string value)
	{
		string quoted;
		if (m_mQuoted.Find(value, quoted))
			return quoted;

		if (m_mQuoted.Count() > 2000)
			m_mQuoted.Clear();

		quoted = CRF_RallyJson.Str(value);
		m_mQuoted.Set(value, quoted);
		return quoted;
	}

	//------------------------------------------------------------------------------------------------
	protected string Shortened(string text)
	{
		if (text.Length() > MAX_TEXT)
			return text.Substring(0, MAX_TEXT);

		return text;
	}

	//------------------------------------------------------------------------------------------------
	protected string BuildPlayers()
	{
		// One pass over the slots, since asking the slotting manager per player goes over all of them each time
		map<int, COA_SlotData> slots = new map<int, COA_SlotData>();
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (slottingManager)
		{
			foreach (int slotId, COA_SlotData slot : slottingManager.GetSlotMap())
			{
				if (slot && slot.GetSlotCurrentPlayerId() > 0)
					slots.Set(slot.GetSlotCurrentPlayerId(), slot);
			}
		}

		PlayerManager playerManager = GetGame().GetPlayerManager();
		map<RplId, string> groupNames = new map<RplId, string>();
		map<int, string> roleNames = new map<int, string>();

		string players;
		array<int> playerIds = {};
		playerManager.GetPlayers(playerIds);
		foreach (int playerId : playerIds)
		{
			string name = playerManager.GetPlayerName(playerId);
			m_mNames.Set(playerId, name);

			string side = "";
			string group = "";
			string role = "";
			COA_SlotData slotData = null;
			if (slots.Find(playerId, slotData))
			{
				side = slotData.GetSlotFactionKey();

				RplId groupId = slotData.GetSlotCurrentGroup();
				if (!groupNames.Find(groupId, group))
				{
					SCR_AIGroup groupEntity = COA_EntityHelper.GetGroupFromRplId(groupId);
					if (groupEntity)
						group = CRF_LiveMission.Readable(groupEntity.GetCustomNameWithOriginal());

					groupNames.Set(groupId, group);
				}

				int roleId = slotData.GetSlotRole();
				if (!roleNames.Find(roleId, role))
				{
					role = CRF_LiveMission.Readable(slotData.GetSlotName());
					roleNames.Set(roleId, role);
				}
			}

			if (!players.IsEmpty())
				players += ",";

			players += "{\"id\":" + playerId.ToString() + ",\"name\":" + Quoted(name);
			string guid = SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId);
			players += ",\"guid\":" + Quoted(guid);
			players += ",\"side\":\"" + side + "\",\"group\":" + Quoted(group) + ",\"role\":" + Quoted(role);
			players += ",\"state\":\"" + GetState(playerId, slotData) + "\"";
			if (IsStaff(playerId))
				players += ",\"staff\":true}";
			else
				players += ",\"staff\":false}";
		}

		return players;
	}

	//------------------------------------------------------------------------------------------------
	protected string GetState(int playerId, COA_SlotData slotData)
	{
		if (!slotData)
			return "unslotted";

		// Before the game starts nobody is in their slot's character yet
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		if (!gamemode || gamemode.m_GamemodeState != COA_EGamemodeState.GAME)
			return "slotted";

		if (slotData.GetIsDeadSlot())
			return "dead";

		SCR_ChimeraCharacter character = SCR_ChimeraCharacter.Cast(GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId));
		if (!character || !character.GetCharacterController())
			return "slotted";

		switch (character.GetCharacterController().GetLifeState())
		{
			case ECharacterLifeState.DEAD: return "dead";
			case ECharacterLifeState.INCAPACITATED: return "down";
		}

		return "alive";
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsStaff(int playerId)
	{
		if (SCR_Global.IsAdmin(playerId))
			return true;

		COA_PermissionManager permissionManager = COA_PermissionManager.GetInstance();
		return permissionManager && permissionManager.IsModerator(playerId);
	}

	//------------------------------------------------------------------------------------------------
	protected string BuildTickets()
	{
		COA_AdminMenuManager adminMenuManager = COA_AdminMenuManager.GetInstance();
		if (!adminMenuManager)
			return string.Empty;

		string tickets;
		array<int> ticketIds = adminMenuManager.GetOpenTickets();
		foreach (int ticketId : ticketIds)
		{
			string messages = "";
			array<ref COA_TicketMessageData> ticketMessages = adminMenuManager.GetTicketMessages(ticketId);
			if (ticketMessages)
			{
				foreach (COA_TicketMessageData message : ticketMessages)
				{
					if (!messages.IsEmpty())
						messages += ",";

					messages += "{\"sender\":" + Quoted(message.sender) + ",\"text\":" + Quoted(message.msg) + "}";
				}
			}

			if (!tickets.IsEmpty())
				tickets += ",";

			tickets += "{\"id\":" + ticketId.ToString() + ",\"name\":" + Quoted(GetName(ticketId)) + ",\"messages\":[" + messages + "]}";
		}

		return tickets;
	}

	//------------------------------------------------------------------------------------------------
	//! Also of a player who left
	protected string GetName(int playerId)
	{
		string name = GetGame().GetPlayerManager().GetPlayerName(playerId);
		if (name.IsEmpty())
			m_mNames.Find(playerId, name);

		return name;
	}

	// ── What comes back ──────────────────────────────────────────────────────────────────────────
	//------------------------------------------------------------------------------------------------
	protected void OnSent(RestCallback callback)
	{
		if (callback != m_Callback)
			return;

		m_bWaiting = false;
		if (m_bLastFailed)
			Print("[CRF_AdminLink] The website answers again", LogLevel.NORMAL);

		m_bLastFailed = false;

		Forget(m_aChat, m_iChatSent);
		Forget(m_aLog, m_iLogSent);
		Forget(m_aDone, m_iDoneSent);
		m_iChatSent = 0;
		m_iLogSent = 0;
		m_iDoneSent = 0;

		JsonLoadContext context = new JsonLoadContext();
		int every;
		array<ref CRF_AdminCommand> commands = {};
		if (!context.LoadFromString(callback.GetData()) || !context.ReadValue("every", every) || !context.ReadValue("commands", commands))
		{
			Print("[CRF_AdminLink] Couldn't read the website's answer: " + callback.GetData(), LogLevel.WARNING);
			m_iEvery = SECONDS_AFTER_FAILURE;
			return;
		}

		m_iEvery = Math.ClampInt(every, 2, 60);

		bool anyDone;
		foreach (CRF_AdminCommand command : commands)
		{
			if (command.id <= m_iSeenCommand)
				continue;

			m_iSeenCommand = command.id;
			anyDone = true;

			bool ok = false;
			string text = Execute(command, ok);
			string okText = "false";
			if (ok)
				okText = "true";

			Print(string.Format("[CRF_AdminLink] %1 for %2: %3", command.kind, command.by, text), LogLevel.NORMAL);
			m_aDone.Insert("{\"id\":" + command.id.ToString() + ",\"ok\":" + okText + ",\"text\":" + CRF_RallyJson.Str(text) + "}");
		}

		// Somebody is waiting to hear how it went
		if (anyDone)
			Send();
	}

	//------------------------------------------------------------------------------------------------
	protected void Forget(notnull array<string> lines, int count)
	{
		for (int i = 0; i < count && !lines.IsEmpty(); i++)
		{
			lines.RemoveOrdered(0);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Everything stays in line for the next upload. Logged once, not every time.
	protected void OnFailed(RestCallback callback)
	{
		if (callback != m_Callback)
			return;

		m_bWaiting = false;
		m_iEvery = SECONDS_AFTER_FAILURE;
		if (!m_bLastFailed)
			Print("[CRF_AdminLink] The website didn't answer, HTTP code " + callback.GetHttpCode(), LogLevel.WARNING);

		m_bLastFailed = true;
	}

	// ── Doing it ─────────────────────────────────────────────────────────────────────────────────
	//------------------------------------------------------------------------------------------------
	//! \param[out] ok whether it was done
	//! \return what happened, for the staff member who asked
	protected string Execute(notnull CRF_AdminCommand command, out bool ok)
	{
		ok = false;

		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (!broadcastManager)
			return "The mission is still loading.";

		// The player may have left while the command was on its way
		string guid = SCR_PlayerIdentityUtils.GetPlayerIdentityId(command.player);
		if (!command.guid.IsEmpty() && guid != command.guid)
			return "That player has left the server.";

		if (command.kind == "message")
		{
			if (command.player > 0)
				return MessagePlayer(command, broadcastManager, ok);

			if (command.side == "STAFF")
				return MessageStaff(command, broadcastManager, ok);

			return MessageSide(command, broadcastManager, ok);
		}

		if (command.kind == "close")
			return CloseTicket(command, ok);

		if (command.kind == "heal")
			return Heal(command, ok);

		if (command.kind == "respawn")
			return Respawn(command, ok);

		if (command.kind == "teleport")
			return Teleport(command, broadcastManager, ok);

		if (command.kind == "kick" || command.kind == "ban")
			return RemovePlayer(command, broadcastManager, ok);

		return "This server's mods don't know that command. They may need an update.";
	}

	//------------------------------------------------------------------------------------------------
	//! Into the in-game staff log, which also goes to the session report and back to the app
	protected void Log(string text, notnull CRF_AdminCommand command, bool tellPlayer, COA_EAdminLogLevel level)
	{
		COA_RplBroadcastManager.GetInstance().LogAdminAction(command.by + " (desktop app): " + text, command.player, tellPlayer, level);
	}

	//------------------------------------------------------------------------------------------------
	protected string MessagePlayer(notnull CRF_AdminCommand command, notnull COA_RplBroadcastManager broadcastManager, out bool ok)
	{
		string name = GetName(command.player);
		string text = command.text + " (" + command.by + ")";

		// With an open ticket this is the answer to it
		COA_AdminMenuManager adminMenuManager = COA_AdminMenuManager.GetInstance();
		if (adminMenuManager)
		{
			array<ref COA_TicketMessageData> messages = adminMenuManager.GetTicketMessages(command.player);
			if (messages)
			{
				COA_TicketMessageData message = new COA_TicketMessageData();
				message.sender = command.by;
				message.msg = command.text;
				message.timestamp = COA_AdminMenuManager.GetFormattedTimestamp();
				messages.Insert(message);
				broadcastManager.RefreshAdminMenuLists();
			}
		}

		// The player's chat and that of staff, and on the player's screen as chat is easy to miss
		broadcastManager.ReplyAdminMessage(text, command.player, 0, false);
		broadcastManager.SendHint("Admin: " + text, command.player);

		Log("Message to " + name + ": " + command.text, command, false, COA_EAdminLogLevel.Low);
		AddChat("admin", command.player, command.by + " to " + name, command.text);
		ok = true;
		return "Sent to " + name + ".";
	}

	//------------------------------------------------------------------------------------------------
	protected string MessageStaff(notnull CRF_AdminCommand command, notnull COA_RplBroadcastManager broadcastManager, out bool ok)
	{
		bool anyStaff;
		array<int> playerIds = {};
		GetGame().GetPlayerManager().GetPlayers(playerIds);
		foreach (int playerId : playerIds)
		{
			if (IsStaff(playerId))
				anyStaff = true;
		}

		if (!anyStaff)
			return "No staff are in game right now.";

		// Entries of this level show up in the chat of staff
		broadcastManager.LogAdminAction(command.by + " (desktop app) to staff: " + command.text, 0, false, COA_EAdminLogLevel.High);
		AddChat("staff", 0, command.by, command.text);
		ok = true;
		return "Sent to staff in game.";
	}

	//------------------------------------------------------------------------------------------------
	//! To a side, or to everyone
	protected string MessageSide(notnull CRF_AdminCommand command, notnull COA_RplBroadcastManager broadcastManager, out bool ok)
	{
		string text = command.text + " (" + command.by + ")";
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();

		int reached;
		array<int> playerIds = {};
		GetGame().GetPlayerManager().GetPlayers(playerIds);
		foreach (int playerId : playerIds)
		{
			if (!command.side.IsEmpty())
			{
				if (!slottingManager)
					continue;

				COA_SlotData slotData = slottingManager.GetPlayerSlotData(playerId);
				if (!slotData || slotData.GetSlotFactionKey() != command.side)
					continue;
			}

			COA_PlayerRplToOwnerManager ownerManager = COA_PlayerRplToOwnerManager.GetForPlayer(playerId);
			if (!ownerManager)
				continue;

			// In their chat, and on their screen as chat is easy to miss
			ownerManager.ReceiveAdminReply(text, playerId, 0);
			if (!command.side.IsEmpty())
				broadcastManager.SendHint("Admin: " + text, playerId);

			reached++;
		}

		if (reached == 0)
			return "Nobody is there to read it.";

		string whom = "everyone";
		if (command.side.IsEmpty())
			broadcastManager.SendHint("Admin: " + text);
		else
			whom = command.side;

		Log("Message to " + whom + ": " + command.text, command, false, COA_EAdminLogLevel.Low);
		AddChat("admin", 0, command.by + " to " + whom, command.text);
		ok = true;
		return "Sent to " + whom + ".";
	}

	//------------------------------------------------------------------------------------------------
	protected string CloseTicket(notnull CRF_AdminCommand command, out bool ok)
	{
		COA_AdminMenuManager adminMenuManager = COA_AdminMenuManager.GetInstance();
		if (!adminMenuManager || !adminMenuManager.TicketExists(command.player))
			return "That ticket is already closed.";

		string name = GetName(command.player);
		COA_SessionLog.Ticket("closed", name, command.by);
		adminMenuManager.CloseTicket(command.player);
		Log("Ticket of " + name + " was closed", command, false, COA_EAdminLogLevel.Low);
		ok = true;
		return "The ticket of " + name + " is closed.";
	}

	//------------------------------------------------------------------------------------------------
	//! \return the player's character while it is alive or knocked out, or null
	protected SCR_ChimeraCharacter GetLivingCharacter(int playerId)
	{
		SCR_ChimeraCharacter character = SCR_ChimeraCharacter.Cast(GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId));
		if (!character || !character.GetCharacterController())
			return null;

		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (slottingManager && slottingManager.IsPlayerConsideredDead(playerId))
			return null;

		if (character.GetCharacterController().GetLifeState() == ECharacterLifeState.DEAD)
			return null;

		return character;
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsGamePhase()
	{
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		return gamemode && gamemode.m_GamemodeState == COA_EGamemodeState.GAME;
	}

	//------------------------------------------------------------------------------------------------
	//! The same as Heal in the admin menu (COA_PlayerRplToAuthorityManager.RpcAsk_Heal)
	protected string Heal(notnull CRF_AdminCommand command, out bool ok)
	{
		string name = GetName(command.player);
		SCR_ChimeraCharacter character = GetLivingCharacter(command.player);
		if (!character)
			return name + " has no living character.";

		SCR_DamageManagerComponent damageComponent = SCR_DamageManagerComponent.Cast(character.FindComponent(SCR_DamageManagerComponent));
		if (!damageComponent)
			return name + " can't be healed.";

		damageComponent.FullHeal();
		damageComponent.SetHealthScaled(1);
		Log(name + " was healed", command, true, COA_EAdminLogLevel.Medium);
		ok = true;
		return name + " was healed.";
	}

	//------------------------------------------------------------------------------------------------
	protected string Respawn(notnull CRF_AdminCommand command, out bool ok)
	{
		string name = GetName(command.player);
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		COA_RespawnManager respawnManager = COA_RespawnManager.GetInstance();
		if (!slottingManager || !respawnManager || !IsGamePhase())
			return "Players can only be respawned while the game is on.";

		COA_SlotData slotData = slottingManager.GetPlayerSlotData(command.player);
		if (!slotData)
			return name + " has no slot.";

		if (!slotData.GetIsDeadSlot())
			return name + " isn't dead.";

		// The respawn manager would send them back to spectating
		if (respawnManager.GetFactionSpawnpoints(slotData.GetSlotFactionKey()).IsEmpty())
			return "The side of " + name + " has no spawn point.";

		respawnManager.RespawnPlayer(command.player);
		Log(name + " was respawned", command, true, COA_EAdminLogLevel.Medium);
		ok = true;
		return name + " is respawning.";
	}

	//------------------------------------------------------------------------------------------------
	protected string Teleport(notnull CRF_AdminCommand command, notnull COA_RplBroadcastManager broadcastManager, out bool ok)
	{
		string name = GetName(command.player);
		string targetName = GetName(command.target);
		if (!IsGamePhase())
			return "Players can only be moved while the game is on.";

		if (!GetLivingCharacter(command.player))
			return name + " has no living character.";

		if (!GetLivingCharacter(command.target))
			return targetName + " has no living character.";

		broadcastManager.TeleportPlayers(command.player, command.target, false);
		Log(name + " was teleported to " + targetName, command, true, COA_EAdminLogLevel.Medium);
		ok = true;
		return name + " was brought to " + targetName + ".";
	}

	//------------------------------------------------------------------------------------------------
	//! Kick or ban
	protected string RemovePlayer(notnull CRF_AdminCommand command, notnull COA_RplBroadcastManager broadcastManager, out bool ok)
	{
		string name = GetName(command.player);
		string result;
		if (command.kind == "ban")
		{
			// As the game's own #ban does it
			BackendApi backendApi = GetGame().GetBackendApi();
			BanServiceApi banService;
			if (backendApi)
				banService = backendApi.GetBanServiceApi();

			if (!banService || !banService.CreateBanPlayerId(null, command.player, command.text + " (" + command.by + ")", command.seconds))
				return "The game didn't accept the ban. " + name + " is still on the server.";

			int minutes = command.seconds / 60;
			string duration = " for " + minutes.ToString() + " minutes";
			if (command.seconds == 0)
				duration = " for good";

			Log(name + " was banned" + duration + " (" + command.text + ")", command, false, COA_EAdminLogLevel.High);
			broadcastManager.SendHint("You are banned from this server: " + command.text, command.player);
			GetGame().GetCallqueue().CallLater(Kick, REMOVE_DELAY_MS, false, command.player, command.guid, PlayerManagerKickReason.BAN);
			result = name + " is banned and is being removed.";
		}
		else
		{
			Log(name + " was kicked (" + command.text + ")", command, false, COA_EAdminLogLevel.High);
			broadcastManager.SendHint("You are being kicked: " + command.text, command.player);
			GetGame().GetCallqueue().CallLater(Kick, REMOVE_DELAY_MS, false, command.player, command.guid, PlayerManagerKickReason.KICK);
			result = name + " is being kicked.";
		}

		ok = true;
		return result;
	}

	//------------------------------------------------------------------------------------------------
	protected void Kick(int playerId, string guid, PlayerManagerKickReason reason)
	{
		// They may have left by themselves
		string guidNow = SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId);
		if (guidNow == guid)
			GetGame().GetPlayerManager().KickPlayer(playerId, reason, 0);
	}
}
