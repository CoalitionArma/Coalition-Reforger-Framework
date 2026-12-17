//------------------------------------------------------------------------------------
// The campaign's two calls to coalitiongroup.net (contract version 2, shared with the website backend -
// field names and meanings must not drift; see !Docs/Scripting/CAMPAIGN_FRONTLINE_CONTRACT.md):
//   GET  https://api.coalitiongroup.net/api/game/campaign/battle   the battle this server is about to play
//   POST https://api.coalitiongroup.net/api/game/campaign/result   how it ended, with the territory grid;
//                                                                  also every few minutes while it runs (partial)
// Both send the game server key (CRF_WebsiteApiConfig) and use the same REST context and headers as the
// rally results (CRF_RallySessionUpload.GetApiContext). Server only.
//------------------------------------------------------------------------------------


//------------------------------------------------------------------------------------------------
//! The battle as the website describes it
class CRF_CampaignBattle
{
	bool m_bActive;
	string m_sCampaign;
	int m_iBattle;
	string m_sSectorId;
	int m_iSectorIndex = -1;
	string m_sSectorName;
	ref array<int> m_aPlaySectors = {};
	string m_sAttacker;			// "BLUFOR" or "OPFOR"
	bool m_bFromSea;
	string m_sMode;
	int m_iTicketsBlufor = -1;	// -1 = not given, the mission keeps its own
	int m_iTicketsOpfor = -1;
	int m_iFortifyBlufor = -1;	// Fortify points reserved. -1 = not given, the mission keeps its own
	int m_iFortifyOpfor = -1;
	string m_sForceBlufor;
	string m_sForceOpfor;
	string m_sTerritory;
	string m_sSectorRuns;

	// Contract v2: what the battle is fought over and what each side committed (CRF_CampaignForce
	// reads the lists). All empty from a v1 website.
	string m_sObjective;
	string m_sObjectiveBrief;
	ref array<string> m_aSecondariesBlufor = {};
	ref array<string> m_aSecondariesOpfor = {};
	ref array<string> m_aHullsBlufor = {};
	ref array<string> m_aHullsOpfor = {};
	ref array<string> m_aPackagesBlufor = {};
	ref array<string> m_aPackagesOpfor = {};
	ref array<string> m_aStratagemsBlufor = {};
	ref array<string> m_aStratagemsOpfor = {};
	ref array<string> m_aAssignmentsBlufor = {};
	ref array<string> m_aAssignmentsOpfor = {};
	ref array<string> m_aRosterBlufor = {};		// CRF_CampaignRoster reads these
	ref array<string> m_aRosterOpfor = {};

	// Where it is fought (CRF_CampaignBattlefield). Empty when the website has no site for the sector.
	string m_sSite;								// "name|x|z|radius"
	string m_sSpawnBlufor;						// "x|z"
	string m_sSpawnOpfor;
	string m_sReason;							// with m_bActive false: why this mission was given no battle

	//------------------------------------------------------------------------------------------------
	//! \return null when the text isn't the website's JSON at all. A battle with m_bActive false is the
	//! website saying "nothing to play".
	static CRF_CampaignBattle Parse(string json)
	{
		JsonLoadContext context = new JsonLoadContext();
		if (!context.LoadFromString(json))
			return null;

		CRF_CampaignBattle battle = new CRF_CampaignBattle();
		if (!context.ReadValue("active", battle.m_bActive))
			return null;

		if (!battle.m_bActive)
		{
			context.ReadValue("reason", battle.m_sReason);
			return battle;
		}

		// Anything missing keeps its default; the territory is the one thing a battle can't do without
		context.ReadValue("campaign", battle.m_sCampaign);
		context.ReadValue("battle", battle.m_iBattle);
		context.ReadValue("sectorId", battle.m_sSectorId);
		context.ReadValue("sectorIndex", battle.m_iSectorIndex);
		context.ReadValue("sectorName", battle.m_sSectorName);
		context.ReadValue("playSectors", battle.m_aPlaySectors);
		context.ReadValue("attacker", battle.m_sAttacker);
		context.ReadValue("fromSea", battle.m_bFromSea);
		context.ReadValue("mode", battle.m_sMode);
		context.ReadValue("ticketsBlufor", battle.m_iTicketsBlufor);
		context.ReadValue("ticketsOpfor", battle.m_iTicketsOpfor);
		context.ReadValue("fortifyBlufor", battle.m_iFortifyBlufor);
		context.ReadValue("fortifyOpfor", battle.m_iFortifyOpfor);
		context.ReadValue("forceBlufor", battle.m_sForceBlufor);
		context.ReadValue("forceOpfor", battle.m_sForceOpfor);
		context.ReadValue("territory", battle.m_sTerritory);
		context.ReadValue("sectorRuns", battle.m_sSectorRuns);
		if (!battle.m_aPlaySectors)
			battle.m_aPlaySectors = {};

		context.ReadValue("objective", battle.m_sObjective);
		context.ReadValue("objectiveBrief", battle.m_sObjectiveBrief);
		context.ReadValue("secondariesBlufor", battle.m_aSecondariesBlufor);
		context.ReadValue("secondariesOpfor", battle.m_aSecondariesOpfor);
		context.ReadValue("hullsBlufor", battle.m_aHullsBlufor);
		context.ReadValue("hullsOpfor", battle.m_aHullsOpfor);
		context.ReadValue("packagesBlufor", battle.m_aPackagesBlufor);
		context.ReadValue("packagesOpfor", battle.m_aPackagesOpfor);
		context.ReadValue("stratagemsBlufor", battle.m_aStratagemsBlufor);
		context.ReadValue("stratagemsOpfor", battle.m_aStratagemsOpfor);
		context.ReadValue("assignmentsBlufor", battle.m_aAssignmentsBlufor);
		context.ReadValue("assignmentsOpfor", battle.m_aAssignmentsOpfor);
		context.ReadValue("rosterBlufor", battle.m_aRosterBlufor);
		context.ReadValue("rosterOpfor", battle.m_aRosterOpfor);
		context.ReadValue("site", battle.m_sSite);
		context.ReadValue("spawnBlufor", battle.m_sSpawnBlufor);
		context.ReadValue("spawnOpfor", battle.m_sSpawnOpfor);

		return battle;
	}
}


//------------------------------------------------------------------------------------------------
//! Asks the website which battle this server is playing. Each attempt gets a fresh callback and a
//! watchdog (as CRF_RallySessionUpload does); no answer or a server error is retried a few times, then
//! the component is told there is no battle and uses its fallback.
class CRF_CampaignBattleRequest
{
	protected static const string BATTLE_ENDPOINT = "/campaign/battle?mission=";
	protected static const int WATCHDOG_MS = 25000;
	protected static const int MAX_ATTEMPTS = 3;
	protected static const int FIRST_RETRY_MS = 5000;

	protected CRF_CampaignComponent m_Campaign;
	protected int m_iAttempts;
	protected int m_iRetryDelayMs = FIRST_RETRY_MS;
	protected bool m_bDone;
	protected ref RestCallback m_Callback;
	// Callbacks of earlier attempts, kept alive in case the engine still calls them
	protected ref array<ref RestCallback> m_aSpentCallbacks = {};

	//------------------------------------------------------------------------------------------------
	void CRF_CampaignBattleRequest(CRF_CampaignComponent campaign)
	{
		m_Campaign = campaign;
	}

	//------------------------------------------------------------------------------------------------
	void ~CRF_CampaignBattleRequest()
	{
		if (GetGame() && GetGame().GetCallqueue())
		{
			GetGame().GetCallqueue().Remove(Attempt);
			GetGame().GetCallqueue().Remove(OnWatchdog);
		}
	}

	//------------------------------------------------------------------------------------------------
	void Start()
	{
		if (CRF_WebsiteApiConfig.GetGameServerKey().IsEmpty())
		{
			Finish(null, "no gameServerKey in $profile:CRF_WebsiteApiConfig.json");
			return;
		}

		Attempt();
	}

	//------------------------------------------------------------------------------------------------
	protected void Attempt()
	{
		if (m_bDone)
			return;

		m_iAttempts++;
		RestContext context = CRF_RallySessionUpload.GetApiContext();
		if (!context)
		{
			RetryOrGiveUp("no REST context");
			return;
		}

		if (m_Callback)
			m_aSpentCallbacks.Insert(m_Callback);

		m_Callback = new RestCallback();
		m_Callback.SetOnSuccess(OnAnswer);
		m_Callback.SetOnError(OnAnswer);

		GetGame().GetCallqueue().Remove(OnWatchdog);
		GetGame().GetCallqueue().CallLater(OnWatchdog, WATCHDOG_MS, false);
		context.GET(m_Callback, BATTLE_ENDPOINT + CRF_AARManager.EncodeQueryValue(GetGame().GetMissionName()));
	}

	//------------------------------------------------------------------------------------------------
	protected void OnAnswer(RestCallback callback)
	{
		// A late answer to an attempt the watchdog already gave up on
		if (m_bDone || !m_Callback || callback != m_Callback)
			return;

		GetGame().GetCallqueue().Remove(OnWatchdog);
		int httpCode = callback.GetHttpCode();
		if (httpCode == HttpCode.HTTP_CODE_200)
		{
			CRF_CampaignBattle battle = CRF_CampaignBattle.Parse(callback.GetData());
			if (!battle)
			{
				Finish(null, "the website's answer can't be read");
				return;
			}

			Finish(battle, "");
			return;
		}

		string reason = string.Format("HTTP %1, %2", httpCode, typename.EnumToString(ERestResult, callback.GetRestResult()));

		// No answer at all, or the website had a problem: worth another go. A 4xx won't change on a resend.
		if (httpCode <= 0 || httpCode >= 500)
		{
			RetryOrGiveUp(reason);
			return;
		}

		Finish(null, reason);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnWatchdog()
	{
		if (m_bDone || !m_Callback)
			return;

		m_aSpentCallbacks.Insert(m_Callback);
		m_Callback = null;
		RetryOrGiveUp(string.Format("no callback within %1 ms", WATCHDOG_MS));
	}

	//------------------------------------------------------------------------------------------------
	protected void RetryOrGiveUp(string reason)
	{
		if (m_iAttempts >= MAX_ATTEMPTS)
		{
			Finish(null, string.Format("%1 attempt(s), last: %2", m_iAttempts, reason));
			return;
		}

		Print(string.Format("[CRF_Campaign] Battle lookup failed (%1) - retrying in %2 s", reason, m_iRetryDelayMs / 1000), LogLevel.WARNING);
		GetGame().GetCallqueue().CallLater(Attempt, m_iRetryDelayMs, false);
		m_iRetryDelayMs = m_iRetryDelayMs * 3;
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] battle null = the website couldn't be asked
	protected void Finish(CRF_CampaignBattle battle, string failure)
	{
		m_bDone = true;
		GetGame().GetCallqueue().Remove(OnWatchdog);
		if (!battle)
			Print(string.Format("[CRF_Campaign] No battle from the website (%1)", failure), LogLevel.WARNING);

		if (m_Campaign)
			m_Campaign.OnBattleAnswer(battle);
	}
}


//------------------------------------------------------------------------------------------------
//! One battle result on its way to the website. Same shape as CRF_RallySessionUpload: the JSON is always
//! written to $profile:campaign/<sessionId>.json first, then posted with a few retries. The website
//! replaces a report on a repeat POST of its sessionId, so a retry of an upload that did arrive is harmless.
class CRF_CampaignResultUpload
{
	protected static const string RESULT_ENDPOINT = "/campaign/result";
	protected static const string BACKUP_DIR = "$profile:campaign";
	protected static const int WATCHDOG_MS = 25000;
	protected static const int MAX_ATTEMPTS = 4;
	protected static const int FIRST_RETRY_MS = 5000;

	// Uploads outlive the component (the mission may change right after the AAR); finished ones are
	// dropped on the next Send
	protected static ref array<ref CRF_CampaignResultUpload> s_aUploads;

	protected string m_sSessionId;
	protected string m_sJson;
	protected bool m_bPartial;
	protected int m_iAttempts;
	protected int m_iRetryDelayMs = FIRST_RETRY_MS;
	protected bool m_bDone;
	protected ref RestCallback m_Callback;
	protected ref array<ref RestCallback> m_aSpentCallbacks = {};

	//------------------------------------------------------------------------------------------------
	//! Server: back the result up to $profile:campaign and post it to the website
	//! \param[in] partial a checkpoint of a round still being played: one attempt and no file, because the
	//!            next one replaces it (CRF_CampaignCheckpoint keeps its own on disk)
	static void Send(string sessionId, string json, bool partial = false)
	{
		if (!partial)
			WriteBackup(sessionId, json);

		if (CRF_WebsiteApiConfig.GetGameServerKey().IsEmpty())
		{
			if (partial)
				return;

			Print(string.Format("[CRF_Campaign] No gameServerKey in $profile:CRF_WebsiteApiConfig.json - battle result %1 is only in %2", sessionId, BACKUP_DIR), LogLevel.WARNING);
			return;
		}

		if (!s_aUploads)
			s_aUploads = {};

		for (int i = s_aUploads.Count() - 1; i >= 0; i--)
		{
			if (s_aUploads[i].m_bDone)
				s_aUploads.Remove(i);
		}

		CRF_CampaignResultUpload upload = new CRF_CampaignResultUpload(sessionId, json, partial);
		s_aUploads.Insert(upload);
		upload.Attempt();
	}

	//------------------------------------------------------------------------------------------------
	protected static void WriteBackup(string sessionId, string json)
	{
		FileIO.MakeDirectory(BACKUP_DIR);
		string path = string.Format("%1/%2.json", BACKUP_DIR, sessionId);
		FileHandle file = FileIO.OpenFile(path, FileMode.WRITE);
		if (!file)
		{
			Print(string.Format("[CRF_Campaign] Couldn't write the battle result backup %1", path), LogLevel.ERROR);
			return;
		}

		file.Write(json);
		file.Close();
		Print(string.Format("[CRF_Campaign] Battle result %1 saved to %2", sessionId, path), LogLevel.NORMAL);
	}

	//------------------------------------------------------------------------------------------------
	void CRF_CampaignResultUpload(string sessionId, string json, bool partial)
	{
		m_sSessionId = sessionId;
		m_sJson = json;
		m_bPartial = partial;
	}

	//------------------------------------------------------------------------------------------------
	void ~CRF_CampaignResultUpload()
	{
		if (GetGame() && GetGame().GetCallqueue())
		{
			GetGame().GetCallqueue().Remove(Attempt);
			GetGame().GetCallqueue().Remove(OnWatchdog);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void Attempt()
	{
		m_iAttempts++;
		RestContext context = CRF_RallySessionUpload.GetApiContext();
		if (!context)
		{
			RetryOrGiveUp("no REST context");
			return;
		}

		if (m_Callback)
			m_aSpentCallbacks.Insert(m_Callback);

		m_Callback = new RestCallback();
		m_Callback.SetOnSuccess(OnAnswer);
		m_Callback.SetOnError(OnAnswer);

		GetGame().GetCallqueue().Remove(OnWatchdog);
		GetGame().GetCallqueue().CallLater(OnWatchdog, WATCHDOG_MS, false);
		context.POST(m_Callback, RESULT_ENDPOINT, m_sJson);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnAnswer(RestCallback callback)
	{
		// A late answer to an attempt the watchdog already gave up on
		if (!m_Callback || callback != m_Callback)
			return;

		GetGame().GetCallqueue().Remove(OnWatchdog);
		int httpCode = callback.GetHttpCode();
		if (httpCode == HttpCode.HTTP_CODE_200)
		{
			if (!m_bPartial)
				Print(string.Format("[CRF_Campaign] Battle result %1 uploaded: %2", m_sSessionId, callback.GetData()), LogLevel.NORMAL);

			m_bDone = true;
			return;
		}

		string reason = string.Format("HTTP %1, %2: %3", httpCode, typename.EnumToString(ERestResult, callback.GetRestResult()), callback.GetData());

		// No answer at all, or the website had a problem: worth another go. A 4xx won't change on a resend.
		if (httpCode <= 0 || httpCode >= 500)
		{
			RetryOrGiveUp(reason);
			return;
		}

		if (m_bPartial)
		{
			PartialFailed(reason);
			return;
		}

		Print(string.Format("[CRF_Campaign] Website rejected battle result %1 (%2) - it is in %3", m_sSessionId, reason, BACKUP_DIR), LogLevel.ERROR);
		m_bDone = true;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnWatchdog()
	{
		if (!m_Callback)
			return;

		m_aSpentCallbacks.Insert(m_Callback);
		m_Callback = null;
		RetryOrGiveUp(string.Format("no callback within %1 ms", WATCHDOG_MS));
	}

	//------------------------------------------------------------------------------------------------
	protected void PartialFailed(string reason)
	{
		m_bDone = true;
		Print(string.Format("[CRF_Campaign] Checkpoint not uploaded (%1). The next one is on its way in a few minutes.", reason), LogLevel.WARNING);
	}

	//------------------------------------------------------------------------------------------------
	protected void RetryOrGiveUp(string reason)
	{
		if (m_bPartial)
		{
			PartialFailed(reason);
			return;
		}

		if (m_iAttempts >= MAX_ATTEMPTS)
		{
			Print(string.Format("[CRF_Campaign] Giving up on battle result %1 after %2 attempt(s) (%3) - it is in %4", m_sSessionId, m_iAttempts, reason, BACKUP_DIR), LogLevel.ERROR);
			m_bDone = true;
			return;
		}

		Print(string.Format("[CRF_Campaign] Battle result %1 upload failed (%2) - retrying in %3 s", m_sSessionId, reason, m_iRetryDelayMs / 1000), LogLevel.WARNING);
		GetGame().GetCallqueue().CallLater(Attempt, m_iRetryDelayMs, false);
		m_iRetryDelayMs = m_iRetryDelayMs * 3;
	}
}
