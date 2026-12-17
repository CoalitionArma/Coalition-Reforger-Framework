//------------------------------------------------------------------------------------------------
//! A campaign battle as it stood at one moment, read back from a checkpoint file
class CRF_CampaignCheckpointData
{
	int m_iSeq;
	bool m_bFinished;
	string m_sSessionId;
	string m_sCampaign;
	int m_iBattle;
	int m_iSavedAt;				// unix seconds
	int m_iStartedAt;
	string m_sTerritory;
	int m_iTicketsBlufor = -1;	// left, -1 = not counted
	int m_iTicketsOpfor = -1;
	int m_iUsedBlufor = -1;
	int m_iUsedOpfor = -1;
	int m_iDeathsBlufor;
	int m_iDeathsOpfor;
	int m_iPlayersBlufor;
	int m_iPlayersOpfor;
	ref array<string> m_aLostBlufor = {};			// "<vehicle class>|<count>"
	ref array<string> m_aLostOpfor = {};
	ref array<int> m_aSecondariesBlufor = {};		// 1 = achieved, in briefing order
	ref array<int> m_aSecondariesOpfor = {};
	ref array<string> m_aStratagemsBlufor = {};		// keys already used
	ref array<string> m_aStratagemsOpfor = {};
	int m_iOwner;									// the objective's, 0 without one
	int m_iHeld;
	int m_iSecondsLeft = -1;
	string m_sSpawnBlufor;							// "x|z"
	string m_sSpawnOpfor;
	string m_sTime;									// "0530"
	string m_sWeather;								// the terrain's name for the state

	//------------------------------------------------------------------------------------------------
	//! \return null for a file that is missing, cut short or not a checkpoint
	static CRF_CampaignCheckpointData Load(string path)
	{
		if (!FileIO.FileExists(path))
			return null;

		JsonLoadContext context = new JsonLoadContext();
		if (!context.LoadFromFile(path))
			return null;

		CRF_CampaignCheckpointData data = new CRF_CampaignCheckpointData();
		if (!context.ReadValue("seq", data.m_iSeq) || !context.ReadValue("campaign", data.m_sCampaign) || !context.ReadValue("battle", data.m_iBattle))
			return null;

		// Written last, so a file the crash cut off doesn't have it
		int complete;
		if (!context.ReadValue("complete", complete) || complete != 1)
			return null;

		context.ReadValue("finished", data.m_bFinished);
		context.ReadValue("sessionId", data.m_sSessionId);
		context.ReadValue("savedAt", data.m_iSavedAt);
		context.ReadValue("startedAt", data.m_iStartedAt);
		context.ReadValue("territory", data.m_sTerritory);
		context.ReadValue("ticketsBlufor", data.m_iTicketsBlufor);
		context.ReadValue("ticketsOpfor", data.m_iTicketsOpfor);
		context.ReadValue("usedBlufor", data.m_iUsedBlufor);
		context.ReadValue("usedOpfor", data.m_iUsedOpfor);
		context.ReadValue("deathsBlufor", data.m_iDeathsBlufor);
		context.ReadValue("deathsOpfor", data.m_iDeathsOpfor);
		context.ReadValue("playersBlufor", data.m_iPlayersBlufor);
		context.ReadValue("playersOpfor", data.m_iPlayersOpfor);
		context.ReadValue("lostBlufor", data.m_aLostBlufor);
		context.ReadValue("lostOpfor", data.m_aLostOpfor);
		context.ReadValue("secondariesBlufor", data.m_aSecondariesBlufor);
		context.ReadValue("secondariesOpfor", data.m_aSecondariesOpfor);
		context.ReadValue("stratagemsBlufor", data.m_aStratagemsBlufor);
		context.ReadValue("stratagemsOpfor", data.m_aStratagemsOpfor);
		context.ReadValue("owner", data.m_iOwner);
		context.ReadValue("held", data.m_iHeld);
		context.ReadValue("secondsLeft", data.m_iSecondsLeft);
		context.ReadValue("spawnBlufor", data.m_sSpawnBlufor);
		context.ReadValue("spawnOpfor", data.m_sSpawnOpfor);
		context.ReadValue("time", data.m_sTime);
		context.ReadValue("weather", data.m_sWeather);
		return data;
	}
}

//------------------------------------------------------------------------------------------------
//! Server: keeps a campaign battle's state on disk while the round is live, so a server that crashes
//! doesn't cost the week's battle.
//!  - Written every minute, in turn to two files in $profile:campaign. If the server dies while one is
//!    being written, the other is a minute older and whole.
//!  - Every third one also goes to the website as a partial report, for the case where the server's
//!    disk is lost too. The website never lets a partial take the place of a finished report.
//!  - When the mission starts again for the same battle, the game masters are told, and
//!    /campaign resume puts the state back before the round goes live. Starting without it plays the
//!    battle from the beginning; the interrupted round's files are kept under its session id.
//! Positions, kit and vehicles of the players are not saved: everyone starts from their side's spawn
//! point and the game master places the vehicles that were still alive.
class CRF_CampaignCheckpoint
{
	protected static const string LOG = "[CRF_Campaign]";
	protected static const string DIR = "$profile:campaign";
	protected static const string FILE_A = "$profile:campaign/checkpoint_a.json";
	protected static const string FILE_B = "$profile:campaign/checkpoint_b.json";
	protected static const int SAVE_MS = 60000;
	protected static const int UPLOAD_EVERY = 3;		// checkpoints
	protected static const int MAX_AGE = 43200;			// [s] half a day: the same evening, never last week's
	protected static const int REMIND_MS = 60000;
	protected static const int REMIND_TIMES = 10;

	protected CRF_CampaignComponent m_Campaign;
	protected ref CRF_CampaignCheckpointData m_Pending;	// an unfinished round of this battle, null without one
	protected int m_iSeq;
	protected int m_iReminded;
	protected bool m_bRunning;

	//------------------------------------------------------------------------------------------------
	void CRF_CampaignCheckpoint(CRF_CampaignComponent campaign)
	{
		m_Campaign = campaign;
	}

	//------------------------------------------------------------------------------------------------
	void ~CRF_CampaignCheckpoint()
	{
		if (GetGame() && GetGame().GetCallqueue())
		{
			GetGame().GetCallqueue().Remove(Save);
			GetGame().GetCallqueue().Remove(Remind);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! The battle arrived: is there an unfinished round of it on disk
	void Look(notnull CRF_CampaignBattle battle)
	{
		CRF_CampaignCheckpointData newest = CRF_CampaignCheckpointData.Load(FILE_A);
		CRF_CampaignCheckpointData other = CRF_CampaignCheckpointData.Load(FILE_B);
		if (!newest || (other && other.m_iSeq > newest.m_iSeq))
			newest = other;

		if (!newest)
			return;

		// Keep counting up, so the next save is always the newest of the two
		m_iSeq = newest.m_iSeq;
		if (newest.m_bFinished || newest.m_sCampaign != battle.m_sCampaign || newest.m_iBattle != battle.m_iBattle)
			return;

		int age = System.GetUnixTime() - newest.m_iSavedAt;
		if (age < 0 || age > MAX_AGE)
		{
			Print(string.Format("%1 An unfinished round of this battle is on disk from %2 minutes ago. It is too old to resume.", LOG, age / 60), LogLevel.NORMAL);
			return;
		}

		m_Pending = newest;
		Print(string.Format("%1 An unfinished round of this battle (%2) was saved %3 minutes ago", LOG, newest.m_sSessionId, age / 60), LogLevel.WARNING);
		GetGame().GetCallqueue().CallLater(Remind, REMIND_MS, true);
		Remind();
	}

	//------------------------------------------------------------------------------------------------
	//! The editor may not be open yet when the mission starts, so it is said more than once
	protected void Remind()
	{
		if (!m_Pending || m_iReminded >= REMIND_TIMES)
		{
			GetGame().GetCallqueue().Remove(Remind);
			return;
		}

		m_iReminded++;
		m_Campaign.NotifyGameMasters("[Campaign] " + PendingText());
	}

	//------------------------------------------------------------------------------------------------
	//! Empty when there is nothing to resume
	string PendingText()
	{
		if (!m_Pending)
			return "";

		int age = (System.GetUnixTime() - m_Pending.m_iSavedAt) / 60;
		return string.Format("This battle was interrupted %1 minutes ago. Type /campaign resume before the round goes live to carry on from there. Going live without it starts the battle over.", age);
	}

	//------------------------------------------------------------------------------------------------
	//! \return the state to put back, null when there is none. It can be taken once.
	CRF_CampaignCheckpointData Take()
	{
		CRF_CampaignCheckpointData data = m_Pending;
		m_Pending = null;
		GetGame().GetCallqueue().Remove(Remind);
		return data;
	}

	//------------------------------------------------------------------------------------------------
	//! The round is live: save from now on
	void Start()
	{
		if (m_bRunning)
			return;

		m_bRunning = true;
		GetGame().GetCallqueue().Remove(Remind);
		if (m_Pending)
		{
			// Started over: the interrupted round's files would be written over within two minutes
			KeepOld(FILE_A, "a");
			KeepOld(FILE_B, "b");
			m_Pending = null;
		}

		GetGame().GetCallqueue().CallLater(Save, SAVE_MS, true);
		Write(false);
	}

	//------------------------------------------------------------------------------------------------
	protected void KeepOld(string path, string suffix)
	{
		if (!FileIO.FileExists(path))
			return;

		string kept = string.Format("%1/interrupted_%2_%3.json", DIR, m_Pending.m_sSessionId, suffix);
		if (FileIO.CopyFile(path, kept))
			Print(string.Format("%1 The battle started over. The interrupted round is kept in %2", LOG, kept), LogLevel.WARNING);
	}

	//------------------------------------------------------------------------------------------------
	//! The result is final: nothing to resume any more
	void Finish()
	{
		if (!m_bRunning)
			return;

		m_bRunning = false;
		GetGame().GetCallqueue().Remove(Save);
		Write(true);
	}

	//------------------------------------------------------------------------------------------------
	protected void Save()
	{
		Write(false);
		if (m_iSeq % UPLOAD_EVERY == 0)
			m_Campaign.SendPartialResult();
	}

	//------------------------------------------------------------------------------------------------
	protected void Write(bool finished)
	{
		m_iSeq++;
		string path = FILE_A;
		if (m_iSeq % 2 == 0)
			path = FILE_B;

		string json = "{\"v\":1,\"seq\":" + m_iSeq.ToString();
		json += ",\"finished\":" + CRF_RallyJson.Bool(finished);
		json += ",\"savedAt\":" + System.GetUnixTime().ToString();
		json += m_Campaign.CheckpointJson();
		json += ",\"complete\":1}";

		FileIO.MakeDirectory(DIR);
		FileHandle file = FileIO.OpenFile(path, FileMode.WRITE);
		if (!file)
		{
			Print(string.Format("%1 Couldn't write the battle checkpoint %2", LOG, path), LogLevel.ERROR);
			return;
		}

		file.Write(json);
		file.Close();
	}
}
