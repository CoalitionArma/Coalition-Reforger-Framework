//------------------------------------------------------------------------------------------------
//! Server: asks coalitiongroup.net for the roster of the event being played now and hands it to the
//! Lobby (CRF_EventRoster) for the game mode's "Match slots to the event" option. Started by the
//! game mode when that option is on. No answer or a server error is retried a few times; after
//! that, and when the website has no event near now, slotting stays open to everyone.
//!
//! GET /event/roster?mission=<mission name>, with the game server key:
//!   { "active": false }
//!   { "active": true, "title": "Operation Harvest Red", "roster": ["<guid>|<side index>|<side name>|<group>|<role>|<name>"] }
class CRF_EventRosterRequest
{
	protected static const string LOG = "[CRF_EventRoster]";
	protected static const string ROSTER_ENDPOINT = "/event/roster?mission=";
	protected static const int WATCHDOG_MS = 25000;
	protected static const int MAX_ATTEMPTS = 3;
	protected static const int FIRST_RETRY_MS = 5000;

	protected int m_iAttempts;
	protected int m_iRetryDelayMs = FIRST_RETRY_MS;
	protected bool m_bDone;
	protected ref RestCallback m_Callback;
	// Callbacks of earlier attempts, kept alive in case the engine still calls them
	protected ref array<ref RestCallback> m_aSpentCallbacks = {};

	//------------------------------------------------------------------------------------------------
	void ~CRF_EventRosterRequest()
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
			Finish("no gameServerKey in $profile:CRF_WebsiteApiConfig.json");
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
		context.GET(m_Callback, ROSTER_ENDPOINT + CRF_AARManager.EncodeQueryValue(GetGame().GetMissionName()));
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
			JsonLoadContext context = new JsonLoadContext();
			bool active;
			if (!context.LoadFromString(callback.GetData()) || !context.ReadValue("active", active))
			{
				Finish("the website's answer can't be read");
				return;
			}

			if (!active)
			{
				Finish("the website has no event near now");
				return;
			}

			string title;
			array<string> roster = {};
			context.ReadValue("title", title);
			context.ReadValue("roster", roster);
			m_bDone = true;
			CRF_EventRoster.Set(title, roster);
			Print(string.Format("%1 Slots are matched to the event \"%2\" (%3 roster entries)", LOG, title, roster.Count()), LogLevel.NORMAL);
			return;
		}

		string reason = string.Format("HTTP %1, %2", httpCode, typename.EnumToString(ERestResult, callback.GetRestResult()));

		// No answer at all, or the website had a problem: worth another go. A 4xx won't change on a resend.
		if (httpCode <= 0 || httpCode >= 500)
		{
			RetryOrGiveUp(reason);
			return;
		}

		Finish(reason);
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
			Finish(string.Format("%1 attempt(s), last: %2", m_iAttempts, reason));
			return;
		}

		Print(string.Format("%1 Roster lookup failed (%2) - retrying in %3 s", LOG, reason, m_iRetryDelayMs / 1000), LogLevel.WARNING);
		GetGame().GetCallqueue().CallLater(Attempt, m_iRetryDelayMs, false);
		m_iRetryDelayMs = m_iRetryDelayMs * 3;
	}

	//------------------------------------------------------------------------------------------------
	//! No roster: slotting stays open
	protected void Finish(string failure)
	{
		m_bDone = true;
		GetGame().GetCallqueue().Remove(OnWatchdog);
		Print(string.Format("%1 No event roster (%2) - slots are open to everyone", LOG, failure), LogLevel.WARNING);
	}
}
