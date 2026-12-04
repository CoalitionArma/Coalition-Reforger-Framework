class UTR_FallRules
{
	static const int TICK_MS = 2000;
	static const float DROP_BELOW = 3.0;
	static const float TRACK_RADIUS = 30.0;
	static const int WARN_MS = 20000;
	static const int SAFE_MAX_AGE_MS = 4000;

	static bool IsLastSafeFresh(bool has, int ageMs)
	{
		return has && ageMs >= 0 && ageMs <= SAFE_MAX_AGE_MS;
	}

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

	static bool IsRecovered(bool moveSent, bool falling, bool inVehicle, float floorY, float y)
	{
		return !moveSent && !falling && !inVehicle && y >= floorY - 0.5;
	}

	static bool WithinFlatRadius(vector a, vector b, float radius)
	{
		float dx = a[0] - b[0];
		float dz = a[2] - b[2];
		return dx * dx + dz * dz <= radius * radius;
	}

	static bool InSection(array<vector> landings, vector pos)
	{
		if (!landings)
			return false;

		foreach (vector point : landings)
		{
			if (WithinFlatRadius(point, pos, TRACK_RADIUS))
				return true;
		}
		return false;
	}

	static bool IsTrackedSite(int site)
	{
		return site >= 1 && site <= UTR_TunnelRules.MAX_SITES && !UTR_TunnelRules.IsRemovedSite(site) && !UTR_TunnelRules.IsRadiusSite(site);
	}

	static bool ShouldWarn(int waitedMs, bool warned)
	{
		return !warned && waitedMs >= WARN_MS;
	}
}

class UTR_FallBodySource
{
	IEntity m_ReadCharacter;

	bool Read(int playerId, out vector pos, out bool alive, out bool falling, out bool inVehicle)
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
	override bool Read(int playerId, out vector pos, out bool alive, out bool falling, out bool inVehicle)
	{
		PlayerManager players = GetGame().GetPlayerManager();
		if (!players || !players.IsPlayerConnected(playerId))
			return false;

		ChimeraCharacter character = ChimeraCharacter.Cast(players.GetPlayerControlledEntity(playerId));
		if (!character)
			return false;

		CharacterControllerComponent controller = character.GetCharacterController();
		alive = controller && !controller.IsDead();
		falling = controller && controller.IsFalling();
		inVehicle = UTR_TunnelAction.IsInVehicle(character);
		m_ReadCharacter = character;
		pos = character.GetOrigin();
		return true;
	}
}

class UTR_FallRescueSink
{
	void RequestRescue(int playerId, int site, bool hasSafe, vector safe, int safeMs)
	{
	}

	void CancelRescue(int playerId, bool recovered = false)
	{
	}

	void ObserveLastSafe(int playerId, vector position)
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
	bool m_bHasSafe;
	vector m_vLastSafe;
	int m_iLastSafeMs;
	bool m_bMoveSent;
	bool m_bLastSafeSent;
	IEntity m_Character;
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

	void Track(int playerId, int site, array<vector> landings, IEntity character = null)
	{
		if (!UTR_FallRules.IsTrackedSite(site) || !landings || landings.IsEmpty())
			return;
		if (m_bUseCallqueue && !Replication.IsServer())
			return;

		UTR_FallEntry existing = m_mEntries.Get(playerId);
		if (existing && existing.m_iSite == site && existing.m_Character == character)
			return;
		if (existing && existing.m_bPending)
			m_Sink.CancelRescue(playerId);

		bool first = m_mEntries.IsEmpty();
		UTR_FallEntry entry = new UTR_FallEntry();
		entry.m_iPlayerId = playerId;
		entry.m_iSite = site;
		entry.m_fFloorY = UTR_FallRules.SectionFloor(landings);
		entry.m_aLandings = landings;
		entry.m_Character = character;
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
		UTR_FallEntry entry = m_mEntries.Get(playerId);
		if (!entry)
			return;

		bool pending = entry.m_bPending;
		m_mEntries.Remove(playerId);
		if (m_mEntries.IsEmpty())
			RemoveTimer();
		if (pending)
			m_Sink.CancelRescue(playerId);
	}

	void UntrackCharacter(int playerId, IEntity character)
	{
		UTR_FallEntry entry = m_mEntries.Get(playerId);
		if (entry && entry.m_Character == character)
			Untrack(playerId);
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
			bool falling;
			bool inVehicle;
			m_iPositionReads++;
			if (!m_Bodies.Read(entry.m_iPlayerId, position, alive, falling, inVehicle) || !alive || m_Bodies.m_ReadCharacter != entry.m_Character)
			{
				Untrack(entry.m_iPlayerId);
				continue;
			}

			bool below = UTR_FallRules.IsBelow(entry.m_fFloorY, position[1]);
			if (entry.m_bPending)
			{
				if (inVehicle)
					continue;
				if (entry.m_bLastSafeSent && !below)
					m_Sink.ObserveLastSafe(entry.m_iPlayerId, position);
				else if (UTR_FallRules.IsRecovered(entry.m_bMoveSent, falling, inVehicle, entry.m_fFloorY, position[1]))
					m_Sink.CancelRescue(entry.m_iPlayerId, true);
				else if (!entry.m_bMoveSent && UTR_FallRules.ShouldWarn(now - entry.m_iRequestedMs, entry.m_bWarned))
				{
					entry.m_bWarned = true;
					m_iWarnings++;
					Print(string.Format("[UTR_Fall] Player %1 waiting for a free arrival point at site %2 for 20 s.", entry.m_iPlayerId, entry.m_iSite), LogLevel.WARNING);
				}
			}
			else if (below && !inVehicle)
			{
				entry.m_bPending = true;
				entry.m_iRequestedMs = now;
				if (!requests)
					requests = new array<ref UTR_FallEntry>();
				requests.Insert(entry);
			}
			else if (!UTR_FallRules.InSection(entry.m_aLandings, position))
			{
				Untrack(entry.m_iPlayerId);
			}
			else if (!inVehicle && !falling && position[1] >= entry.m_fFloorY - 0.5)
			{
				entry.m_bHasSafe = true;
				entry.m_vLastSafe = position;
				entry.m_iLastSafeMs = now;
			}
		}

		if (!requests)
			return;

		// The sink can resolve or remove entries synchronously.
		foreach (UTR_FallEntry request : requests)
		{
			if (m_mEntries.Get(request.m_iPlayerId) != request || !request.m_bPending)
				continue;

			m_iRescueRequests++;
			m_Sink.RequestRescue(request.m_iPlayerId, request.m_iSite, request.m_bHasSafe, request.m_vLastSafe, request.m_iLastSafeMs);
		}
	}

	void RescueSent(int playerId, bool lastSafe)
	{
		UTR_FallEntry entry = m_mEntries.Get(playerId);
		if (!entry)
			return;

		entry.m_bMoveSent = true;
		entry.m_bLastSafeSent = lastSafe;
	}

	void RescueDone(int playerId)
	{
		UTR_FallEntry entry = m_mEntries.Get(playerId);
		if (!entry)
			return;

		entry.m_bPending = false;
		entry.m_bWarned = false;
		entry.m_bMoveSent = false;
		entry.m_bLastSafeSent = false;
	}
}
