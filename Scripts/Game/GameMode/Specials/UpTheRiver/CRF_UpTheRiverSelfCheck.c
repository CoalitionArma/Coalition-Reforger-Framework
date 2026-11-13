//------------------------------------------------------------------------------------
// CRF_UpTheRiverSelfCheck: pure-logic self-check of the Up The River rules.
//
// Calls only the static rule functions of CRF_UpTheRiverGamemodeManager, so it needs no
// world. The manager runs it once on the server when the mission loads, and a headless
// Workbench plugin in a test addon can call Run() as well. Prints one PASS or FAIL line
// per case, tagged [UTR_SELFCHECK].
//------------------------------------------------------------------------------------
class CRF_UpTheRiverSelfCheck
{
	protected static int s_iPassed;
	protected static int s_iFailed;

	//------------------------------------------------------------------------------------------------
	//! \return Number of failed cases
	static int Run()
	{
		s_iPassed = 0;
		s_iFailed = 0;
		Print("[UTR_SELFCHECK] START Up The River rule self-check");

		CheckCacheOrder();
		CheckRefusal();
		CheckExfilThreshold();
		CheckMessagesOnce();
		CheckMessageSuppression();
		CheckWaveSchedule();
		CheckPrisonPhase();
		CheckPrisonOncePerPlayer();
		CheckCellRoundRobin();
		CheckExfilWithPrisoners();
		CheckSpawnHomeRestore();
		CheckRefusalLabels();
		CheckCacheTotal();

		Print(string.Format("[UTR_SELFCHECK] DONE passed=%1 failed=%2", s_iPassed, s_iFailed));
		return s_iFailed;
	}

	//------------------------------------------------------------------------------------------------
	protected static void Expect(string name, bool condition, string detail)
	{
		if (condition)
		{
			s_iPassed++;
			Print("[UTR_SELFCHECK] PASS " + name + " | " + detail);
		}
		else
		{
			s_iFailed++;
			Print("[UTR_SELFCHECK] FAIL " + name + " | " + detail);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected static void ExpectCurrent(string name, array<bool> destroyed, int expected)
	{
		int current = CRF_UpTheRiverGamemodeManager.FindCurrentCache(destroyed);
		Expect(name, current == expected, string.Format("current=%1 expected=%2", current, expected));
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckCacheOrder()
	{
		array<bool> noneDown = {false, false, false};
		array<bool> oneDown = {true, false, false};
		array<bool> twoDown = {true, true, false};
		array<bool> allDown = {true, true, true};

		ExpectCurrent("order_none_down", noneDown, 0);
		ExpectCurrent("order_cache1_down", oneDown, 1);
		ExpectCurrent("order_cache1_2_down", twoDown, 2);
		ExpectCurrent("order_all_down", allDown, 3);
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckRefusal()
	{
		Expect("refuse_cache2_while_cache1", !CRF_UpTheRiverGamemodeManager.CanDestroyCache(1, 0), "cache=1 current=0");
		Expect("refuse_cache3_while_cache1", !CRF_UpTheRiverGamemodeManager.CanDestroyCache(2, 0), "cache=2 current=0");
		Expect("refuse_cache3_while_cache2", !CRF_UpTheRiverGamemodeManager.CanDestroyCache(2, 1), "cache=2 current=1");
		Expect("allow_current_cache1", CRF_UpTheRiverGamemodeManager.CanDestroyCache(0, 0), "cache=0 current=0");
		Expect("allow_current_cache3", CRF_UpTheRiverGamemodeManager.CanDestroyCache(2, 2), "cache=2 current=2");
		Expect("refuse_before_caches_exist", !CRF_UpTheRiverGamemodeManager.CanDestroyCache(0, -1), "cache=0 current=-1");
		Expect("damage_off_in_safestart", !CRF_UpTheRiverGamemodeManager.IsCacheDamageAllowed(0, 0, false), "cache=0 current=0 roundLive=false");
		Expect("damage_on_current_live", CRF_UpTheRiverGamemodeManager.IsCacheDamageAllowed(0, 0, true), "cache=0 current=0 roundLive=true");
		Expect("damage_off_later_live", !CRF_UpTheRiverGamemodeManager.IsCacheDamageAllowed(1, 0, true), "cache=1 current=0 roundLive=true");
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckExfilThreshold()
	{
		array<int> counts = {1, 2, 37, 48, 0};
		array<int> expected = {1, 1, 19, 24, 1};

		foreach (int i, int n : counts)
		{
			int threshold = CRF_UpTheRiverGamemodeManager.GetExfilThreshold(n);
			Expect(string.Format("exfil_threshold_N%1", n), threshold == expected[i], string.Format("N=%1 threshold=%2 expected=%3", n, threshold, expected[i]));
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Runs the manager's flag handling over a series of polls and counts the sends
	protected static void CheckMessagesOnce()
	{
		// Exfil: N = 48, threshold 24; players arrive, then stay
		array<int> atExfil = {0, 10, 23, 24, 30, 30, 48};
		int threshold = CRF_UpTheRiverGamemodeManager.GetExfilThreshold(48);
		bool exfilSent, timeLimitSent;
		int exfilSends;

		foreach (int count : atExfil)
		{
			if (CRF_UpTheRiverGamemodeManager.ShouldSendExfilMessage(true, count, threshold, exfilSent, timeLimitSent))
			{
				exfilSent = true;
				exfilSends++;
			}
		}

		Expect("exfil_message_once", exfilSends == 1, string.Format("polls=%1 sends=%2", atExfil.Count(), exfilSends));

		// Time limit: counting down past 0, admins can't make it fire twice
		array<int> timeLeft = {120000, 2000, 0, -2000, -4000, 60000, -1000};
		exfilSent = false;
		timeLimitSent = false;
		int timeLimitSends;

		foreach (int left : timeLeft)
		{
			if (CRF_UpTheRiverGamemodeManager.ShouldSendTimeLimitMessage(true, left, exfilSent, timeLimitSent))
			{
				timeLimitSent = true;
				timeLimitSends++;
			}
		}

		Expect("time_limit_message_once", timeLimitSends == 1, string.Format("polls=%1 sends=%2", timeLeft.Count(), timeLimitSends));
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckMessageSuppression()
	{
		Expect("time_limit_suppressed_after_exfil", !CRF_UpTheRiverGamemodeManager.ShouldSendTimeLimitMessage(true, -1000, true, false), "exfilSent=true timeLeft=-1000");
		Expect("time_limit_fires_without_exfil", CRF_UpTheRiverGamemodeManager.ShouldSendTimeLimitMessage(true, 0, false, false), "exfilSent=false timeLeft=0");
		Expect("time_limit_waits_for_clock", !CRF_UpTheRiverGamemodeManager.ShouldSendTimeLimitMessage(false, 0, false, false), "timerRunning=false");
		Expect("time_limit_not_early", !CRF_UpTheRiverGamemodeManager.ShouldSendTimeLimitMessage(true, 1, false, false), "timeLeft=1");
		Expect("exfil_waits_for_last_cache", !CRF_UpTheRiverGamemodeManager.ShouldSendExfilMessage(false, 48, 24, false, false), "allCachesDown=false near=48");
		Expect("exfil_below_threshold", !CRF_UpTheRiverGamemodeManager.ShouldSendExfilMessage(true, 23, 24, false, false), "near=23 threshold=24");
		Expect("exfil_suppressed_after_time_limit", !CRF_UpTheRiverGamemodeManager.ShouldSendExfilMessage(true, 48, 24, false, true), "timeLimitSent=true");
	}

	//------------------------------------------------------------------------------------------------
	protected static void ExpectWave(string name, int cachesDown, int cacheTotal, CRF_UpTheRiverWavePoint expAttacker, CRF_UpTheRiverWavePoint expDefender)
	{
		CRF_UpTheRiverWavePoint attacker, defender;
		CRF_UpTheRiverGamemodeManager.GetWaveSchedule(cachesDown, cacheTotal, attacker, defender);

		Expect(name, attacker == expAttacker && defender == expDefender,
			string.Format("cachesDown=%1 total=%2 blufor=%3 vc=%4 expected blufor=%5 vc=%6", cachesDown, cacheTotal,
				typename.EnumToString(CRF_UpTheRiverWavePoint, attacker), typename.EnumToString(CRF_UpTheRiverWavePoint, defender),
				typename.EnumToString(CRF_UpTheRiverWavePoint, expAttacker), typename.EnumToString(CRF_UpTheRiverWavePoint, expDefender)));
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckWaveSchedule()
	{
		ExpectWave("wave_before_any_cache", 0, 3, CRF_UpTheRiverWavePoint.NONE, CRF_UpTheRiverWavePoint.NONE);
		ExpectWave("wave_after_cache1", 1, 3, CRF_UpTheRiverWavePoint.ATTACKER_CACHE1, CRF_UpTheRiverWavePoint.DEFENDER_MAIN);
		ExpectWave("wave_after_cache2", 2, 3, CRF_UpTheRiverWavePoint.ATTACKER_CACHE2, CRF_UpTheRiverWavePoint.DEFENDER_PRISON);
		ExpectWave("wave_after_cache3_no_blufor", 3, 3, CRF_UpTheRiverWavePoint.NONE, CRF_UpTheRiverWavePoint.DEFENDER_MAIN);
		// A cache name missing: only 2 caches spawn, so the second is the last one and no BLUFOR wave follows it
		ExpectWave("wave_two_caches_after_cache1", 1, 2, CRF_UpTheRiverWavePoint.ATTACKER_CACHE1, CRF_UpTheRiverWavePoint.DEFENDER_MAIN);
		ExpectWave("wave_two_caches_last_no_blufor", 2, 2, CRF_UpTheRiverWavePoint.NONE, CRF_UpTheRiverWavePoint.DEFENDER_MAIN);
		ExpectWave("wave_one_cache_last_no_blufor", 1, 1, CRF_UpTheRiverWavePoint.NONE, CRF_UpTheRiverWavePoint.DEFENDER_MAIN);
		ExpectWave("wave_no_caches", 1, 0, CRF_UpTheRiverWavePoint.NONE, CRF_UpTheRiverWavePoint.NONE);
	}

	//------------------------------------------------------------------------------------------------
	//! \return True when a BLUFOR (attacker slot) death that has not used the prison respawn gets it
	protected static bool PrisonAllowedAt(int cachesDown, int cacheTotal, bool waveRun)
	{
		// The phase starts only when the BLUFOR wave of this step runs and it is the cache 2 wave
		bool phaseStarted = false;
		for (int down = 1; down <= cachesDown; down++)
		{
			if (down == cachesDown && !waveRun)
				break;

			CRF_UpTheRiverWavePoint attacker, defender;
			CRF_UpTheRiverGamemodeManager.GetWaveSchedule(down, cacheTotal, attacker, defender);
			if (CRF_UpTheRiverGamemodeManager.StartsPrisonPhase(attacker))
				phaseStarted = true;
		}

		bool phaseRunning = CRF_UpTheRiverGamemodeManager.IsPrisonPhaseRunning(phaseStarted, cachesDown >= cacheTotal);
		return CRF_UpTheRiverGamemodeManager.IsPrisonRespawnAllowed(phaseRunning, true, false);
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckPrisonPhase()
	{
		Expect("prison_off_before_any_cache", !PrisonAllowedAt(0, 3, true), "cachesDown=0");
		Expect("prison_off_after_cache1_wave", !PrisonAllowedAt(1, 3, true), "cachesDown=1 wave run");
		Expect("prison_off_after_cache2_before_wave", !PrisonAllowedAt(2, 3, false), "cachesDown=2 wave not yet run");
		Expect("prison_on_after_cache2_wave", PrisonAllowedAt(2, 3, true), "cachesDown=2 wave run");
		Expect("prison_off_after_cache3", !PrisonAllowedAt(3, 3, true), "cachesDown=3");
		Expect("prison_never_with_two_caches", !PrisonAllowedAt(1, 2, true) && !PrisonAllowedAt(2, 2, true), "total=2");

		// Death in the phase, respawn due after cache 3 fell: checked again at the respawn, so no prison
		bool atDeath = CRF_UpTheRiverGamemodeManager.IsPrisonRespawnAllowed(CRF_UpTheRiverGamemodeManager.IsPrisonPhaseRunning(true, false), true, false);
		bool atRespawn = CRF_UpTheRiverGamemodeManager.IsPrisonRespawnAllowed(CRF_UpTheRiverGamemodeManager.IsPrisonPhaseRunning(true, true), true, false);
		Expect("prison_dropped_if_cache3_falls_while_waiting", atDeath && !atRespawn, string.Format("atDeath=%1 atRespawn=%2", atDeath, atRespawn));
	}

	//------------------------------------------------------------------------------------------------
	//! Models the manager's used list over one player's deaths in the prison phase
	protected static void CheckPrisonOncePerPlayer()
	{
		array<int> used = {};
		int playerId = 7;
		int respawns;

		// Death 1 as BLUFOR, death 2 as a prisoner (slot moved to CIV), death 3 back on BLUFOR (admin move)
		array<bool> slotIsAttacker = {true, false, true};
		foreach (bool attackerSlot : slotIsAttacker)
		{
			if (!CRF_UpTheRiverGamemodeManager.IsPrisonRespawnAllowed(true, attackerSlot, used.Contains(playerId)))
				continue;

			used.Insert(playerId);
			respawns++;
		}

		Expect("prison_once_per_player", respawns == 1, string.Format("deaths=%1 prisonRespawns=%2", slotIsAttacker.Count(), respawns));
		Expect("prison_refused_when_used", !CRF_UpTheRiverGamemodeManager.IsPrisonRespawnAllowed(true, true, true), "alreadyUsed=true");
		Expect("prison_refused_for_prisoner_slot", !CRF_UpTheRiverGamemodeManager.IsPrisonRespawnAllowed(true, false, false), "slotIsAttacker=false");
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckCellRoundRobin()
	{
		// 3 cages x 3 points, all usable: 0..8, then back to 0
		array<bool> usable = {true, true, true, true, true, true, true, true, true};
		array<int> picks = PickCells(usable, 10);

		bool inOrder = true;
		foreach (int i, int pick : picks)
		{
			if (pick != i % 9)
				inOrder = false;
		}

		Expect("cells_round_robin_9", inOrder, string.Format("picks=%1", PicksToString(picks)));

		// An unusable cell is skipped and the order goes on after it
		array<bool> oneOff = {true, false, true};
		array<int> skipPicks = PickCells(oneOff, 4);

		Expect("cells_skip_unusable", skipPicks[0] == 0 && skipPicks[1] == 2 && skipPicks[2] == 0 && skipPicks[3] == 2, string.Format("picks=%1", PicksToString(skipPicks)));

		array<bool> none = {false, false};
		array<bool> empty = {};
		Expect("cells_none_usable", CRF_UpTheRiverGamemodeManager.PickCellIndex(0, none) == -1 && CRF_UpTheRiverGamemodeManager.PickCellIndex(0, empty) == -1, "none usable or no names = -1 (stays in spectator)");
	}

	//------------------------------------------------------------------------------------------------
	//! Models the manager's m_iNextCellIndex over several prison respawns in a row
	protected static array<int> PickCells(array<bool> usable, int respawns)
	{
		array<int> picks = {};
		int nextIndex;
		for (int n = 0; n < respawns; n++)
		{
			int pick = CRF_UpTheRiverGamemodeManager.PickCellIndex(nextIndex, usable);
			picks.Insert(pick);
			nextIndex = pick + 1;
		}

		return picks;
	}

	//------------------------------------------------------------------------------------------------
	protected static string PicksToString(array<int> picks)
	{
		string text;
		foreach (int i, int pick : picks)
		{
			if (i > 0)
				text += ",";

			text += pick.ToString();
		}

		return text;
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckExfilWithPrisoners()
	{
		int threshold = CRF_UpTheRiverGamemodeManager.GetExfilThreshold(48);
		int withPrisoners = CRF_UpTheRiverGamemodeManager.GetExfilCount(20, 4);
		int oneShort = CRF_UpTheRiverGamemodeManager.GetExfilCount(20, 3);

		Expect("exfil_counts_prisoners", withPrisoners == 24 && CRF_UpTheRiverGamemodeManager.ShouldSendExfilMessage(true, withPrisoners, threshold, false, false), string.Format("blufor=20 prisoners=4 count=%1 threshold=%2", withPrisoners, threshold));
		Expect("exfil_prisoners_short", !CRF_UpTheRiverGamemodeManager.ShouldSendExfilMessage(true, oneShort, threshold, false, false), string.Format("blufor=20 prisoners=3 count=%1 threshold=%2", oneShort, threshold));
	}

	//------------------------------------------------------------------------------------------------
	//! Pure model of RespawnSideAt plus its next-frame safety move-back, with the home stored once
	protected static vector SpawnPositionAfterWave(vector storedHome, vector wavePoint, bool cutShort)
	{
		vector position = wavePoint;		// MoveTo_S onto the wave point
		if (!cutShort)
			position = storedHome;			// move back right after RespawnSide

		// RestoreDefaultSpawnHome, queued before the move, runs one frame later
		if (CRF_UpTheRiverGamemodeManager.NeedsMoveBack(position, storedHome))
			position = storedHome;

		return position;
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckSpawnHomeRestore()
	{
		vector home = "1590 5.6 481";
		vector tents1 = "900 3 3500";
		vector tents2 = "700 4 3900";

		vector afterFull = SpawnPositionAfterWave(home, tents1, false);
		Expect("home_after_full_wave", !CRF_UpTheRiverGamemodeManager.NeedsMoveBack(afterFull, home), string.Format("position=%1 home=%2", afterFull, home));

		vector afterCut = SpawnPositionAfterWave(home, tents1, true);
		Expect("home_after_cut_short_wave", !CRF_UpTheRiverGamemodeManager.NeedsMoveBack(afterCut, home), string.Format("position=%1 home=%2", afterCut, home));

		// The second wave still goes back to the home stored at setup, not where the first wave left it
		vector afterSecond = SpawnPositionAfterWave(home, tents2, true);
		Expect("home_after_second_cut_wave", !CRF_UpTheRiverGamemodeManager.NeedsMoveBack(afterSecond, home), string.Format("position=%1 home=%2", afterSecond, home));

		Expect("no_safety_move_at_home", !CRF_UpTheRiverGamemodeManager.NeedsMoveBack(home, home), "position=home");
		Expect("safety_move_away_from_home", CRF_UpTheRiverGamemodeManager.NeedsMoveBack(tents1, home), "position=wave point");
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckRefusalLabels()
	{
		string format = "Locked: destroy %1 first";
		array<string> expected = {"Locked: destroy Cache A first", "Locked: destroy Cache B first", "Locked: destroy Cache C first"};

		foreach (int index, string text : expected)
		{
			string reason = CRF_UpTheRiverGamemodeManager.FormatLockedReason(format, index);
			Expect(string.Format("refusal_label_index%1", index), reason == text, string.Format("reason='%1'", reason));
		}
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckCacheTotal()
	{
		Expect("cache_total_3_ok", CRF_UpTheRiverGamemodeManager.GetCacheTotalProblem(3).IsEmpty(), "total=3");
		Expect("cache_total_2_warns", !CRF_UpTheRiverGamemodeManager.GetCacheTotalProblem(2).IsEmpty(), "total=2");
		Expect("cache_total_0_warns", !CRF_UpTheRiverGamemodeManager.GetCacheTotalProblem(0).IsEmpty(), "total=0");
		Expect("cache_total_4_warns", !CRF_UpTheRiverGamemodeManager.GetCacheTotalProblem(4).IsEmpty(), "total=4");
	}
}
