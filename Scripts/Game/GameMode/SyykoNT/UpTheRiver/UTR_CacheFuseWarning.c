class UTR_CacheFuseWarning
{
	protected static const float RADIUS_SQ = 30 * 30;
	protected static const string MESSAGE = "Charge set on %1. It blows in %2 s. Get clear.";
	protected static const ResourceName HINT_LAYOUT = "{43FC66BA3D85E9C7}UI/layouts/Hint/hint.layout";
	protected static const int SECOND_MS = 1000;

	protected Widget m_wRoot;
	protected TextWidget m_wText;
	protected BaseWorld m_World;
	protected string m_sCacheName;
	protected int m_iEndMs;

	static bool IsRecipient(bool connected, bool setter, bool hasBody, vector playerOrigin, vector cacheOrigin)
	{
		return connected && (setter || (hasBody && vector.DistanceSq(playerOrigin, cacheOrigin) <= RADIUS_SQ));
	}

	static int FuseMilliseconds(float fuseSeconds)
	{
		return (int)(fuseSeconds * SECOND_MS);
	}

	static int WholeSeconds(int remainingMs)
	{
		return (int)Math.Ceil(Math.Max(0, remainingMs) / 1000.0);
	}

	static int NextTickDelay(int remainingMs, int seconds)
	{
		return remainingMs - (seconds - 1) * SECOND_MS;
	}

	static void WarnRecipients(int setterId, vector cacheOrigin, string cacheName, int durationMs)
	{
		if (!Replication.IsServer() || durationMs <= 0)
			return;

		PlayerManager players = GetGame().GetPlayerManager();
		array<int> ids = {};
		players.GetPlayers(ids);
		string decisions;
		foreach (int playerId : ids)
		{
			bool connected = players.IsPlayerConnected(playerId);
			IEntity body = players.GetPlayerControlledEntity(playerId);
			vector origin;
			if (body)
				origin = body.GetOrigin();

			string decision;
			if (!connected)
				decision = "skipped(disconnected)";
			else if (COA_EntityHelper.IsSpectator(body))
				decision = "skipped(spectator)";
			else if (!IsRecipient(connected, playerId == setterId, body != null, origin, cacheOrigin))
			{
				if (body)
					decision = "skipped(outside radius)";
				else
					decision = "skipped(no controlled body)";
			}
			else
			{
				COA_PlayerRplToOwnerManager recipient = COA_PlayerRplToOwnerManager.GetForPlayer(playerId);
				if (recipient)
				{
					recipient.UTR_SendCacheFuseWarning(cacheName, durationMs);
					decision = "sent";
				}
				else
					decision = "skipped(no owner manager)";
			}
			decisions += string.Format(" %1=%2", playerId, decision);
		}
		Print(string.Format("[UTR_CACHE_FUSE] selection cache=%1 setter=%2 durationMs=%3 players=%4 decisions:%5", cacheName, setterId, durationMs, ids.Count(), decisions));
	}

	void Start(string cacheName, int durationMs)
	{
		Stop();
		m_World = GetGame().GetWorld();
		if (!m_World)
			return;

		m_sCacheName = cacheName;
		m_iEndMs = (int)m_World.GetWorldTime() + durationMs;

		// Use the Lobby hint card without its animation loop or shared hint slot.
		WorkspaceWidget workspace = GetGame().GetWorkspace();
		if (workspace)
			m_wRoot = workspace.CreateWidgets(HINT_LAYOUT);

		if (m_wRoot)
		{
			Widget card = m_wRoot.FindAnyWidget("HintCard");
			Widget progress = m_wRoot.FindAnyWidget("HintProgressRow");
			TextWidget title = TextWidget.Cast(m_wRoot.FindAnyWidget("HintTitle"));
			if (card)
				card.SetOpacity(1);
			if (progress)
				progress.SetVisible(false);
			if (title)
				title.SetText("CACHE FUSE WARNING");
			m_wText = TextWidget.Cast(m_wRoot.FindAnyWidget("hintText"));
		}

		Print(string.Format("[UTR_CACHE_FUSE] received player=%1 cache=%2 durationMs=%3", SCR_PlayerController.GetLocalPlayerId(), cacheName, durationMs));
		Tick();
	}

	protected void Tick()
	{
		if (!GetGame() || !m_World || GetGame().GetWorld() != m_World)
		{
			Stop();
			return;
		}

		int remainingMs = m_iEndMs - (int)m_World.GetWorldTime();
		int seconds = WholeSeconds(remainingMs);
		if (m_wText)
			m_wText.SetText(string.Format(MESSAGE, m_sCacheName, seconds));

		if (seconds == 0)
		{
			Print(string.Format("[UTR_CACHE_FUSE] zero player=%1 cache=%2 widgetTextSet=%3", SCR_PlayerController.GetLocalPlayerId(), m_sCacheName, m_wText != null));
			if (m_wRoot)
				GetGame().GetCallqueue().CallLater(Hide, SECOND_MS, false);
			return;
		}

		GetGame().GetCallqueue().CallLater(Tick, NextTickDelay(remainingMs, seconds), false);
	}

	void Stop()
	{
		if (GetGame() && GetGame().GetCallqueue())
		{
			GetGame().GetCallqueue().Remove(Tick);
			GetGame().GetCallqueue().Remove(Hide);
		}

		m_World = null;
		Hide();
	}

	protected void Hide()
	{
		Widget root = m_wRoot;
		m_wRoot = null;
		m_wText = null;
		if (!root)
			return;

		COA_Hint hint = COA_Hint.Cast(root.FindHandler(COA_Hint));
		if (hint)
			hint.DestroyHint();
		else
			root.RemoveFromHierarchy();
	}
}

// Only the mission's accepted-fuse path sends this RPC. OnDelete is the only owner method overridden, for teardown only.
modded class COA_PlayerRplToOwnerManager
{
	protected ref UTR_CacheFuseWarning m_UTRCacheFuseWarning;

	override void OnDelete(IEntity owner)
	{
		if (m_UTRCacheFuseWarning)
			m_UTRCacheFuseWarning.Stop();

		super.OnDelete(owner);
	}

	void UTR_SendCacheFuseWarning(string cacheName, int durationMs)
	{
		if (!Replication.IsServer())
			return;

		if (IsLocallyOwned())
			UTR_RpcDo_CacheFuseWarning(cacheName, durationMs);
		else
			Rpc(UTR_RpcDo_CacheFuseWarning, cacheName, durationMs);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void UTR_RpcDo_CacheFuseWarning(string cacheName, int durationMs)
	{
		if (durationMs <= 0 || !IsLocallyOwned())
			return;

		if (!CRF_UpTheRiverGamemodeManager.Cast(CRF_CacheHuntGamemodeManager.GetInstance()))
			return;

		if (!m_UTRCacheFuseWarning)
			m_UTRCacheFuseWarning = new UTR_CacheFuseWarning();

		m_UTRCacheFuseWarning.Start(cacheName, durationMs);
	}
}
