class UTR_FallRules
{
	static const int TICK_MS = 2000;
	static const float DROP_BELOW = 3.0;
	static const float TRACK_RADIUS = 30.0;
	static const int WARN_MS = 20000;
	static const float TEST_DROP = 5.0;

	// shortcut: landings approximate the floor and bounds, replace with surveyed section marks.
	static float SectionFloor(array<vector> landings)
	{
		if (!landings || landings.IsEmpty())
			return 0;

		float floorY = landings[0][1];
		foreach (vector point : landings)
		{
			if (point[1] < floorY)
				floorY = point[1];
		}
		return floorY;
	}

	static bool IsBelow(float floorY, float y)
	{
		return floorY - y > DROP_BELOW;
	}

	static bool InSection(array<vector> landings, vector pos)
	{
		if (!landings)
			return false;

		foreach (vector point : landings)
		{
			point[1] = pos[1];
			if (vector.DistanceSq(point, pos) <= TRACK_RADIUS * TRACK_RADIUS)
				return true;
		}
		return false;
	}

	static bool IsTrackedSite(int site)
	{
		return site >= 1 && site <= UTR_TunnelRules.MAX_SITES && !UTR_TunnelRules.IsRadiusSite(site);
	}

	static bool ShouldWarn(int waitedMs, bool warned)
	{
		return !warned && waitedMs >= WARN_MS;
	}
}

class UTR_FallBodySource
{
	bool Read(int playerId, out vector pos, out bool alive)
	{
		return false;
	}

	int NowMs()
	{
		return System.GetTickCount();
	}
}

class UTR_FallWorldBodies : UTR_FallBodySource
{
	override bool Read(int playerId, out vector pos, out bool alive)
	{
		PlayerManager players = GetGame().GetPlayerManager();
		if (!players)
			return false;

		ChimeraCharacter character = ChimeraCharacter.Cast(players.GetPlayerControlledEntity(playerId));
		if (!character)
			return false;

		CharacterControllerComponent controller = character.GetCharacterController();
		alive = controller && !controller.IsDead();
		pos = character.GetOrigin();
		return true;
	}
}

class UTR_FallRescueSink
{
	void RequestRescue(int playerId, int site)
	{
	}
}

class UTR_FallEntry
{
	int m_iPlayerId;
	int m_iSite;
	float m_fFloorY;
	ref array<vector> m_aLandings;
	bool m_bPending;
	int m_iRequestedMs;
	bool m_bWarned;
}

// Server only. The owner supplies fixed site landings and calls Stop at round end.
class UTR_FallCatcher
{
	protected ref UTR_FallBodySource m_Bodies;
	protected ref UTR_FallRescueSink m_Sink;
	protected ref map<int, ref UTR_FallEntry> m_mEntries = new map<int, ref UTR_FallEntry>();
	protected bool m_bUseCallqueue;

	int m_iPositionReads;
	int m_iRescueRequests;
	int m_iWarnings;
	// Count timer transitions even when the self-check bypasses the engine queue.
	int m_iCallqueueArms;
	int m_iCallqueueRemoves;

	void UTR_FallCatcher(notnull UTR_FallBodySource bodies, notnull UTR_FallRescueSink sink, bool useCallqueue = true)
	{
		m_Bodies = bodies;
		m_Sink = sink;
		m_bUseCallqueue = useCallqueue;
	}

	int EntryCount()
	{
		return m_mEntries.Count();
	}

	void Track(int playerId, int site, array<vector> landings)
	{
		if (!UTR_FallRules.IsTrackedSite(site) || !landings || landings.IsEmpty())
			return;
		if (m_bUseCallqueue && !Replication.IsServer())
			return;

		UTR_FallEntry existing = m_mEntries.Get(playerId);
		if (existing && existing.m_iSite == site)
			return;

		bool first = m_mEntries.IsEmpty();
		UTR_FallEntry entry = new UTR_FallEntry();
		entry.m_iPlayerId = playerId;
		entry.m_iSite = site;
		entry.m_fFloorY = UTR_FallRules.SectionFloor(landings);
		entry.m_aLandings = landings;
		m_mEntries.Set(playerId, entry);
		if (first)
		{
			m_iCallqueueArms++;
			if (m_bUseCallqueue)
				GetGame().GetCallqueue().CallLater(Tick, UTR_FallRules.TICK_MS, true);
		}
	}

	void Untrack(int playerId)
	{
		if (!m_mEntries.Contains(playerId))
			return;

		m_mEntries.Remove(playerId);
		if (m_mEntries.IsEmpty())
			RemoveTimer();
	}

	void Stop()
	{
		if (m_mEntries.IsEmpty())
			return;

		m_mEntries.Clear();
		RemoveTimer();
	}

	protected void RemoveTimer()
	{
		m_iCallqueueRemoves++;
		if (m_bUseCallqueue && GetGame())
			GetGame().GetCallqueue().Remove(Tick);
	}

	void Tick()
	{
		if (m_mEntries.IsEmpty())
			return;

		int now = m_Bodies.NowMs();
		array<ref UTR_FallEntry> requests;
		for (int index = m_mEntries.Count() - 1; index >= 0; index--)
		{
			UTR_FallEntry entry = m_mEntries.GetElement(index);
			vector position;
			bool alive;
			m_iPositionReads++;
			if (!m_Bodies.Read(entry.m_iPlayerId, position, alive) || !alive)
			{
				Untrack(entry.m_iPlayerId);
				continue;
			}

			if (entry.m_bPending)
			{
				if (UTR_FallRules.ShouldWarn(now - entry.m_iRequestedMs, entry.m_bWarned))
				{
					entry.m_bWarned = true;
					m_iWarnings++;
					Print(string.Format("[UTR_Fall] Player %1 waiting for a free arrival point at site %2 for 20 s.", entry.m_iPlayerId, entry.m_iSite), LogLevel.WARNING);
				}
			}
			else if (UTR_FallRules.IsBelow(entry.m_fFloorY, position[1]))
			{
				entry.m_bPending = true;
				if (!requests)
					requests = new array<ref UTR_FallEntry>();
				requests.Insert(entry);
			}
			else if (!UTR_FallRules.InSection(entry.m_aLandings, position))
			{
				Untrack(entry.m_iPlayerId);
			}
		}

		if (!requests)
			return;

		// The sink can resolve or remove entries synchronously.
		foreach (UTR_FallEntry request : requests)
		{
			if (m_mEntries.Get(request.m_iPlayerId) != request || !request.m_bPending)
				continue;

			request.m_iRequestedMs = m_Bodies.NowMs();
			m_iRescueRequests++;
			m_Sink.RequestRescue(request.m_iPlayerId, request.m_iSite);
		}
	}

	void RescueDone(int playerId)
	{
		UTR_FallEntry entry = m_mEntries.Get(playerId);
		if (!entry)
			return;

		entry.m_bPending = false;
		entry.m_bWarned = false;
	}
}
