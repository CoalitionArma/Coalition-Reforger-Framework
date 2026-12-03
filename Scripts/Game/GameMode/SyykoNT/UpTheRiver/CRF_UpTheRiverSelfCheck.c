//------------------------------------------------------------------------------------
// CRF_UpTheRiverSelfCheck: pure-logic self-check of the Up The River rules.
//
// Calls the static rules of CRF_UpTheRiverGamemodeManager, CRF_UpTheRiverTunnelMap
// (with a fixed name table in place of the world), UTR_PrefabDeleterEntity (with
// peer and prefab facts injected), and UTR_CacheFuseWarning. The manager runs it
// once on the server when the mission loads, passing the live fuse setting.
// A headless Workbench plugin can call Run() without a world or the live setting.
// Prints one PASS or FAIL line per executed case, tagged [UTR_SELFCHECK].
//------------------------------------------------------------------------------------
class CRF_UpTheRiverSelfCheck
{
	protected static int s_iPassed;
	protected static int s_iFailed;

	//------------------------------------------------------------------------------------------------
	//! \return Number of failed cases
	static int Run(float liveFuseSeconds = 0, bool hasLiveFuse = false)
	{
		s_iPassed = 0;
		s_iFailed = 0;
		Print("[UTR_SELFCHECK] START Up The River rule self-check");

		CheckCacheOrder();
		CheckRefusal();
		CheckCacheFuse();
		if (hasLiveFuse)
			CheckLiveCacheFuse(liveFuseSeconds);
		else
			Print("[UTR_SELFCHECK] SKIP fuse_live_attribute | no loaded mission fuse setting");
		CheckExfilThreshold();
		CheckMessagesOnce();
		CheckMessageSuppression();
		CheckWaveSchedule();
		CheckPrisonPhase();
		CheckPrisonOncePerPlayer();
		CheckCellRoundRobin();
		CheckCellOrderByCage();
		CheckPrisonSlotKeys();
		CheckPrisonerReturn();
		CheckExfilWithPrisoners();
		CheckExfilFirebaseZone();
		CheckSpawnHomeRestore();
		CheckRefusalLabels();
		CheckCacheTotal();
		CheckTunnelMapDraw();
		CheckTunnelNetwork();
		CheckTunnelIcons();
		CheckTunnelEightSites();
		CheckTunnelMapGive();
		CheckDeleterArm();
		CheckDeleterDecision();
		CheckDeleterRadius();
		CheckColorTeams();
		CheckThunderTeleport();
		CheckThunderAmmo();
		CheckRespawnCrates();
		CheckPrisonCrate();
		CheckTunnelTeleport();
		CheckTravel();
		CheckBoatFuel();
		CheckFallRules();
		CheckFallTracking();
		CheckFallBurst();
		CheckFallRecovery();
		CheckStorm();
		CheckFallTravelRules();
		CheckFallVehicle();

		Print(string.Format("[UTR_SELFCHECK] DONE passed=%1 failed=%2", s_iPassed, s_iFailed));
		return s_iFailed;
	}

	protected static void CheckStorm()
	{
		Expect("storm_not_before_live", !UTR_Storm.ShouldStart(false, false, 1800000, 1800000), "still in safe start");
		Expect("storm_not_before_delay", !UTR_Storm.ShouldStart(true, false, 1799999, 1800000), "one ms early");
		Expect("storm_starts_at_delay", UTR_Storm.ShouldStart(true, false, 1800000, 1800000), "exact delay");
		Expect("storm_starts_after_delay", UTR_Storm.ShouldStart(true, false, 1800001, 1800000), "one ms late");
		Expect("storm_only_once", !UTR_Storm.ShouldStart(true, true, 1800001, 1800000), "already started");
		Expect("storm_delay_default_30min", UTR_Storm.DelayMs(30, 0) == 1800000, "30 minutes");
		Expect("storm_delay_cli_override", UTR_Storm.DelayMs(30, 90) == 90000, "90 seconds");

		TimeAndWeatherManagerEntity manager;
		if (Replication.IsServer() && GetGame())
			manager = UTR_Storm.GetWeatherManager();
		if (!manager)
		{
			Print("[UTR_SELFCHECK] SKIP storm_state_exists | no server weather manager");
			return;
		}
		array<string> names = {};
		bool exists = UTR_Storm.HasStorm(manager, names);
		Expect("storm_state_exists", exists, string.Join(", ", names, true));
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
		array<bool> noneDown = {false, false, false, false};
		array<bool> oneDown = {true, false, false, false};
		array<bool> twoDown = {true, true, false, false};
		array<bool> threeDown = {true, true, true, false};
		array<bool> allDown = {true, true, true, true};

		ExpectCurrent("order_none_down", noneDown, 0);
		ExpectCurrent("order_cache1_down", oneDown, 1);
		ExpectCurrent("order_cache1_2_down", twoDown, 2);
		ExpectCurrent("order_cache1_2_3_down", threeDown, 3);
		ExpectCurrent("order_all_down", allDown, 4);
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckRefusal()
	{
		Expect("refuse_cache2_while_cache1", !CRF_UpTheRiverGamemodeManager.CanDestroyCache(1, 0), "cache=1 current=0");
		Expect("refuse_cache3_while_cache1", !CRF_UpTheRiverGamemodeManager.CanDestroyCache(2, 0), "cache=2 current=0");
		Expect("refuse_cache3_while_cache2", !CRF_UpTheRiverGamemodeManager.CanDestroyCache(2, 1), "cache=2 current=1");
		Expect("refuse_cache4_while_cache1", !CRF_UpTheRiverGamemodeManager.CanDestroyCache(3, 0), "cache=3 current=0");
		Expect("refuse_cache4_while_cache3", !CRF_UpTheRiverGamemodeManager.CanDestroyCache(3, 2), "cache=3 current=2");
		Expect("allow_current_cache1", CRF_UpTheRiverGamemodeManager.CanDestroyCache(0, 0), "cache=0 current=0");
		Expect("allow_current_cache3", CRF_UpTheRiverGamemodeManager.CanDestroyCache(2, 2), "cache=2 current=2");
		Expect("allow_current_cache4", CRF_UpTheRiverGamemodeManager.CanDestroyCache(3, 3), "cache=3 current=3");
		Expect("refuse_before_caches_exist", !CRF_UpTheRiverGamemodeManager.CanDestroyCache(0, -1), "cache=0 current=-1");
		Expect("damage_off_in_safestart", !CRF_UpTheRiverGamemodeManager.IsCacheDamageAllowed(0, 0, false), "cache=0 current=0 roundLive=false");
		Expect("damage_on_current_live", CRF_UpTheRiverGamemodeManager.IsCacheDamageAllowed(0, 0, true), "cache=0 current=0 roundLive=true");
		Expect("damage_off_later_live", !CRF_UpTheRiverGamemodeManager.IsCacheDamageAllowed(1, 0, true), "cache=1 current=0 roundLive=true");
		Expect("damage_on_last_cache_live", CRF_UpTheRiverGamemodeManager.IsCacheDamageAllowed(3, 3, true), "cache=3 current=3 roundLive=true");
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckCacheFuse()
	{
		vector cacheOrigin = "0 0 0";
		Expect("fuse_recipient_setter", UTR_CacheFuseWarning.IsRecipient(true, true, true, "100 0 0", cacheOrigin), "setter at 100 m");
		Expect("fuse_recipient_29m", UTR_CacheFuseWarning.IsRecipient(true, false, true, "0 0 29", cacheOrigin), "body at 29 m");
		Expect("fuse_recipient_30m", UTR_CacheFuseWarning.IsRecipient(true, false, true, "0 30 0", cacheOrigin), "body at 30 m vertically");
		Expect("fuse_recipient_31m", !UTR_CacheFuseWarning.IsRecipient(true, false, true, "0 31 0", cacheOrigin), "body at 31 m vertically");
		Expect("fuse_recipient_100m", !UTR_CacheFuseWarning.IsRecipient(true, false, true, "100 0 0", cacheOrigin), "non-setter at 100 m");
		Expect("fuse_recipient_no_body", !UTR_CacheFuseWarning.IsRecipient(true, false, false, cacheOrigin, cacheOrigin), "non-setter without body");
		Expect("fuse_recipient_disconnected", !UTR_CacheFuseWarning.IsRecipient(false, true, true, cacheOrigin, cacheOrigin), "disconnected setter");

		int durationMs = UTR_CacheFuseWarning.FuseMilliseconds(2.25);
		Expect("fuse_nondefault_ms", durationMs == 2250, string.Format("ms=%1 expected=2250", durationMs));
		Expect("fuse_fractional_first_tick", UTR_CacheFuseWarning.WholeSeconds(durationMs) == 3 && UTR_CacheFuseWarning.NextTickDelay(durationMs, 3) == 250, "3 s for 250 ms");
		Expect("fuse_nondefault_whole", UTR_CacheFuseWarning.FuseMilliseconds(4) == 4000 && UTR_CacheFuseWarning.WholeSeconds(4000) == 4 && UTR_CacheFuseWarning.NextTickDelay(4000, 4) == 1000, "4 s for 1000 ms");
		Expect("fuse_last_tick", UTR_CacheFuseWarning.WholeSeconds(1000) == 1 && UTR_CacheFuseWarning.NextTickDelay(1000, 1) == 1000, "1 s until deadline");
		Expect("fuse_zero", UTR_CacheFuseWarning.FuseMilliseconds(0) == 0 && UTR_CacheFuseWarning.WholeSeconds(0) == 0, "at deadline");
		Expect("fuse_delayed_zero", UTR_CacheFuseWarning.WholeSeconds(-125) == 0, "past deadline");
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckLiveCacheFuse(float liveFuseSeconds)
	{
		int expectedMs = (int)(liveFuseSeconds * 1000);
		int expectedSeconds = 0;
		if (expectedMs > 0)
			expectedSeconds = 1 + (expectedMs - 1) / 1000;
		int durationMs = UTR_CacheFuseWarning.FuseMilliseconds(liveFuseSeconds);
		int wholeSeconds = UTR_CacheFuseWarning.WholeSeconds(durationMs);
		Expect("fuse_live_attribute", durationMs == expectedMs && wholeSeconds == expectedSeconds, string.Format("liveSeconds=%1 ms=%2 expectedMs=%3 wholeSeconds=%4 expectedWholeSeconds=%5", liveFuseSeconds, durationMs, expectedMs, wholeSeconds, expectedSeconds));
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
	protected static void ExpectWave(string name, int cachesDown, int cacheTotal, bool afterLastSet, bool vcAfterLast, CRF_UpTheRiverWavePoint expAttacker, CRF_UpTheRiverWavePoint expDefender)
	{
		CRF_UpTheRiverWavePoint attacker, defender;
		CRF_UpTheRiverGamemodeManager.GetWaveSchedule(cachesDown, cacheTotal, afterLastSet, vcAfterLast, attacker, defender);

		Expect(name, attacker == expAttacker && defender == expDefender,
			string.Format("cachesDown=%1 total=%2 afterLastSet=%3 vcAfterLast=%8 blufor=%4 vc=%5 expected blufor=%6 vc=%7", cachesDown, cacheTotal, afterLastSet,
				typename.EnumToString(CRF_UpTheRiverWavePoint, attacker), typename.EnumToString(CRF_UpTheRiverWavePoint, defender),
				typename.EnumToString(CRF_UpTheRiverWavePoint, expAttacker), typename.EnumToString(CRF_UpTheRiverWavePoint, expDefender), vcAfterLast));
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckWaveSchedule()
	{
		CRF_UpTheRiverWavePoint none = CRF_UpTheRiverWavePoint.NONE;
		CRF_UpTheRiverWavePoint tents = CRF_UpTheRiverWavePoint.ATTACKER_TENTS;
		CRF_UpTheRiverWavePoint exfil = CRF_UpTheRiverWavePoint.ATTACKER_AFTER_LAST;
		CRF_UpTheRiverWavePoint vcMain = CRF_UpTheRiverWavePoint.DEFENDER_MAIN;
		CRF_UpTheRiverWavePoint vcPrison = CRF_UpTheRiverWavePoint.DEFENDER_PRISON;

		// The A, B and C waves do not depend on either after-last switch (both values tried)
		ExpectWave("wave_before_any_cache", 0, 4, true, true, none, none);
		ExpectWave("wave_after_cacheA", 1, 4, true, true, tents, vcMain);
		ExpectWave("wave_after_cacheB", 2, 4, true, true, tents, vcMain);
		ExpectWave("wave_after_cacheC", 3, 4, true, true, tents, vcPrison);
		ExpectWave("wave_after_cacheA_shipped_switches", 1, 4, false, false, tents, vcMain);
		ExpectWave("wave_after_cacheB_shipped_switches", 2, 4, false, false, tents, vcMain);
		ExpectWave("wave_after_cacheC_shipped_switches", 3, 4, false, false, tents, vcPrison);
		ExpectWave("wave_after_cacheA_blufor_point_only", 1, 4, true, false, tents, vcMain);
		ExpectWave("wave_after_cacheC_vc_switch_only", 3, 4, false, true, tents, vcPrison);
		// After the last cache a side gets a wave only when its own switch is on
		ExpectWave("wave_after_cacheD_both_switches_on", 4, 4, true, true, exfil, vcMain);
		ExpectWave("wave_after_cacheD_blufor_point_only", 4, 4, true, false, exfil, none);
		ExpectWave("wave_after_cacheD_vc_switch_only", 4, 4, false, true, none, vcMain);
		// The shipped setup (no after-last BLUFOR point, VC switch off): no wave for either side after D
		ExpectWave("wave_after_cacheD_shipped_none_for_either_side", 4, 4, false, false, none, none);
		// A cache name missing: only 3 caches spawn, so the third is the last one and no tent wave follows it
		ExpectWave("wave_three_caches_after_cache2", 2, 3, true, true, tents, vcMain);
		ExpectWave("wave_three_caches_last", 3, 3, true, true, exfil, vcMain);
		ExpectWave("wave_three_caches_last_shipped_none", 3, 3, false, false, none, none);
		ExpectWave("wave_one_cache_last_shipped_none", 1, 1, false, false, none, none);
		ExpectWave("wave_no_caches", 1, 0, true, true, none, none);
	}

	//------------------------------------------------------------------------------------------------
	//! \return True when a BLUFOR (attacker slot) death that has not used the prison respawn gets it
	protected static bool PrisonAllowedAt(int cachesDown, int cacheTotal, bool waveRun)
	{
		// The phase starts only when the BLUFOR wave of this step runs and it is the tent wave after cache C
		bool phaseStarted = false;
		for (int down = 1; down <= cachesDown; down++)
		{
			if (down == cachesDown && !waveRun)
				break;

			CRF_UpTheRiverWavePoint attacker, defender;
			CRF_UpTheRiverGamemodeManager.GetWaveSchedule(down, cacheTotal, true, true, attacker, defender);
			if (CRF_UpTheRiverGamemodeManager.StartsPrisonPhase(down, attacker))
				phaseStarted = true;
		}

		bool phaseRunning = CRF_UpTheRiverGamemodeManager.IsPrisonPhaseRunning(phaseStarted, cachesDown >= cacheTotal);
		return CRF_UpTheRiverGamemodeManager.IsPrisonRespawnAllowed(phaseRunning, true, false);
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckPrisonPhase()
	{
		Expect("prison_off_before_any_cache", !PrisonAllowedAt(0, 4, true), "cachesDown=0");
		Expect("prison_off_after_cacheA_wave", !PrisonAllowedAt(1, 4, true), "cachesDown=1 wave run");
		Expect("prison_off_after_cacheB_wave", !PrisonAllowedAt(2, 4, true), "cachesDown=2 wave run");
		Expect("prison_off_after_cacheC_before_wave", !PrisonAllowedAt(3, 4, false), "cachesDown=3 wave not yet run");
		Expect("prison_on_after_cacheC_wave", PrisonAllowedAt(3, 4, true), "cachesDown=3 wave run");
		Expect("prison_off_after_cacheD", !PrisonAllowedAt(4, 4, true), "cachesDown=4");
		Expect("prison_never_with_three_caches", !PrisonAllowedAt(1, 3, true) && !PrisonAllowedAt(2, 3, true) && !PrisonAllowedAt(3, 3, true), "total=3");

		bool onlyTentWaveAfterC = CRF_UpTheRiverGamemodeManager.StartsPrisonPhase(3, CRF_UpTheRiverWavePoint.ATTACKER_TENTS)
			&& !CRF_UpTheRiverGamemodeManager.StartsPrisonPhase(3, CRF_UpTheRiverWavePoint.ATTACKER_AFTER_LAST)
			&& !CRF_UpTheRiverGamemodeManager.StartsPrisonPhase(2, CRF_UpTheRiverWavePoint.ATTACKER_TENTS)
			&& !CRF_UpTheRiverGamemodeManager.StartsPrisonPhase(3, CRF_UpTheRiverWavePoint.NONE);
		Expect("prison_window_opens_with_tent_wave_after_C", onlyTentWaveAfterC, "only cachesDown=3 with the tent wave");

		// Death in the phase, respawn due after cache D fell: checked again at the respawn, so no prison
		bool atDeath = CRF_UpTheRiverGamemodeManager.IsPrisonRespawnAllowed(CRF_UpTheRiverGamemodeManager.IsPrisonPhaseRunning(true, false), true, false);
		bool atRespawn = CRF_UpTheRiverGamemodeManager.IsPrisonRespawnAllowed(CRF_UpTheRiverGamemodeManager.IsPrisonPhaseRunning(true, true), true, false);
		Expect("prison_dropped_if_cacheD_falls_while_waiting", atDeath && !atRespawn, string.Format("atDeath=%1 atRespawn=%2", atDeath, atRespawn));
	}

	//------------------------------------------------------------------------------------------------
	//! Models the manager's used list (keyed by slot id) over one slot's deaths in the prison phase
	protected static void CheckPrisonOncePerPlayer()
	{
		array<int> used = {};
		int slotId = 7;
		int respawns;

		// Death 1 as BLUFOR, death 2 as a prisoner (slot moved to CIV), death 3 back on BLUFOR (admin move)
		array<bool> slotIsAttacker = {true, false, true};
		foreach (bool attackerSlot : slotIsAttacker)
		{
			if (!CRF_UpTheRiverGamemodeManager.IsPrisonRespawnAllowed(true, attackerSlot, used.Contains(slotId)))
				continue;

			used.Insert(slotId);
			respawns++;
		}

		Expect("prison_once_per_player", respawns == 1, string.Format("deaths=%1 prisonRespawns=%2", slotIsAttacker.Count(), respawns));

		// Reconnect: the player id changes (7 to 12) and the slot stays; the used entry is found by slot, so no second respawn
		int playerIdBefore = 7;
		int playerIdAfter = 12;
		int slotOfPlayer = 3;
		array<int> usedBySlot = {};
		usedBySlot.Insert(slotOfPlayer);
		bool byPlayerFound = usedBySlot.Contains(playerIdAfter) || usedBySlot.Contains(playerIdBefore);
		bool bySlotFound = usedBySlot.Contains(slotOfPlayer);
		Expect("prison_used_survives_reconnect", bySlotFound && !byPlayerFound && !CRF_UpTheRiverGamemodeManager.IsPrisonRespawnAllowed(true, true, bySlotFound), string.Format("slot=%1 playerBefore=%2 playerAfter=%3 foundBySlot=%4", slotOfPlayer, playerIdBefore, playerIdAfter, bySlotFound));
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
	//! The cell names in the order the layer lists them (A, A, B, B, C, C, then the second pair of each cage)
	protected static array<string> GetCellNames()
	{
		array<string> names = {"utr_cell_a_1", "utr_cell_a_2", "utr_cell_b_1", "utr_cell_b_2", "utr_cell_c_1", "utr_cell_c_2", "utr_cell_a_3", "utr_cell_a_4", "utr_cell_b_3", "utr_cell_b_4", "utr_cell_c_3", "utr_cell_c_4"};
		return names;
	}

	//------------------------------------------------------------------------------------------------
	//! The cage letter of a cell name such as utr_cell_b_3
	protected static string CageOf(string cellName)
	{
		return cellName.Substring(9, 1);
	}

	//------------------------------------------------------------------------------------------------
	//! Seven prisoners walk the names in the layer's order: A, A, B, B, C, C, A, and the order wraps after 12
	protected static void CheckCellOrderByCage()
	{
		array<string> names = GetCellNames();
		array<bool> usable = {};
		foreach (string cellName : names)
			usable.Insert(true);

		array<int> picks = PickCells(usable, 13);
		string cages;
		for (int i = 0; i < 7; i++)
			cages += CageOf(names[picks[i]]);

		Expect("cells_order_aabbcca_7_prisoners", cages == "aabbcca", string.Format("cages=%1 picks=%2", cages, PicksToString(picks)));

		string firstTwelve;
		for (int j = 0; j < 12; j++)
			firstTwelve += CageOf(names[picks[j]]);

		Expect("cells_order_twelve_cells", firstTwelve == "aabbccaabbcc" && picks[12] == 0, string.Format("cages=%1 wrapPick=%2", firstTwelve, picks[12]));

		// Cell A's first two spots are the ones the first two prisoners get
		Expect("cells_first_two_in_cell_a", names[picks[0]] == "utr_cell_a_1" && names[picks[1]] == "utr_cell_a_2", string.Format("first=%1 second=%2", names[picks[0]], names[picks[1]]));
	}

	//------------------------------------------------------------------------------------------------
	//! The record of a prisoner's original role and group is kept per slot id, first one wins
	protected static void CheckPrisonSlotKeys()
	{
		array<ref CRF_UpTheRiverPrisonerRecord> records = {};
		CRF_UpTheRiverPrisonerRecord first = CRF_UpTheRiverPrisonerRecord.Store(records, 5, COA_EGearRole.MEDIUM_MACHINEGUN, 42);
		CRF_UpTheRiverPrisonerRecord again = CRF_UpTheRiverPrisonerRecord.Store(records, 5, COA_EGearRole.RIFLEMAN, 99);
		CRF_UpTheRiverPrisonerRecord other = CRF_UpTheRiverPrisonerRecord.Store(records, 9, COA_EGearRole.RIFLEMAN, 43);

		Expect("prison_record_keeps_first_original", first == again && again.m_eRole == COA_EGearRole.MEDIUM_MACHINEGUN && again.m_GroupRplId == 42, string.Format("records=%1 role=%2 group=%3", records.Count(), again.m_eRole, again.m_GroupRplId));
		Expect("prison_record_per_slot", records.Count() == 2 && CRF_UpTheRiverPrisonerRecord.Find(records, 9) == other && !CRF_UpTheRiverPrisonerRecord.Find(records, 6), string.Format("records=%1", records.Count()));
	}

	//------------------------------------------------------------------------------------------------
	//! The BLUFOR wave after the last cache brings back dead prisoner slots only, and only with the attribute on
	protected static void CheckPrisonerReturn()
	{
		CRF_UpTheRiverWavePoint afterLast = CRF_UpTheRiverWavePoint.ATTACKER_AFTER_LAST;
		CRF_UpTheRiverWavePoint tents = CRF_UpTheRiverWavePoint.ATTACKER_TENTS;

		// Four prisoner slots: dead, alive (freed), dead, dead but an admin already moved it back to BLUFOR
		array<bool> dead = {true, false, true, true};
		array<bool> onPrisonFaction = {true, true, true, false};
		array<int> slotIds = {11, 12, 13, 14};
		array<ref CRF_UpTheRiverPrisonerRecord> records = {};
		foreach (int slotId : slotIds)
			CRF_UpTheRiverPrisonerRecord.Store(records, slotId, COA_EGearRole.RIFLEMAN_DEMO, 100 + slotId);

		string returned;
		foreach (int i, int id : slotIds)
		{
			CRF_UpTheRiverPrisonerRecord record = CRF_UpTheRiverPrisonerRecord.Find(records, id);
			if (CRF_UpTheRiverGamemodeManager.ShouldReturnPrisoner(true, afterLast, dead[i], onPrisonFaction[i], record != null))
				returned += id.ToString() + ",";
		}

		Expect("prisoners_returned_dead_only", returned == "11,13,", string.Format("returned=%1", returned));

		// The returned slot gets its original role and group back
		CRF_UpTheRiverPrisonerRecord restored = CRF_UpTheRiverPrisonerRecord.Find(records, 11);
		Expect("prisoners_original_role_group_restored", restored && restored.m_eRole == COA_EGearRole.RIFLEMAN_DEMO && restored.m_GroupRplId == 111, "slot 11 role RIFLEMAN_DEMO group 111");

		Expect("prisoners_stay_with_attribute_off", !CRF_UpTheRiverGamemodeManager.ShouldReturnPrisoner(false, afterLast, true, true, true), "m_bReturnPrisonersAfterLast=false");
		Expect("prisoners_stay_in_tent_waves", !CRF_UpTheRiverGamemodeManager.ShouldReturnPrisoner(true, tents, true, true, true), "tent wave");
		Expect("prisoners_stay_without_record", !CRF_UpTheRiverGamemodeManager.ShouldReturnPrisoner(true, afterLast, true, true, false), "no record");

		// With the after-D point empty there is no BLUFOR wave, so nothing is returned
		CRF_UpTheRiverWavePoint attacker, defender;
		CRF_UpTheRiverGamemodeManager.GetWaveSchedule(4, 4, false, false, attacker, defender);
		Expect("prisoners_stay_without_after_wave", !CRF_UpTheRiverGamemodeManager.ShouldReturnPrisoner(true, attacker, true, true, true), "after-D point empty");

		// The shipped setup (point empty, VC switch off, return off): at every step from A to D the CIV
		// return is never called for a dead prisoner slot, with the return switch off and also with it on
		bool returnCalled = false;
		for (int down = 1; down <= 4; down++)
		{
			CRF_UpTheRiverGamemodeManager.GetWaveSchedule(down, 4, false, false, attacker, defender);
			if (CRF_UpTheRiverGamemodeManager.ShouldReturnPrisoner(false, attacker, true, true, true) || CRF_UpTheRiverGamemodeManager.ShouldReturnPrisoner(true, attacker, true, true, true))
				returnCalled = true;
		}

		Expect("prisoner_return_never_called_shipped", !returnCalled, "cachesDown 1..4, point empty, return switch off and on");

		CRF_UpTheRiverGamemodeManager.GetWaveSchedule(4, 4, false, false, attacker, defender);
		Expect("nothing_called_after_D_either_side_shipped", attacker == CRF_UpTheRiverWavePoint.NONE && defender == CRF_UpTheRiverWavePoint.NONE
			&& !CRF_UpTheRiverGamemodeManager.ShouldReturnPrisoner(false, attacker, true, true, true), string.Format("blufor=%1 vc=%2", typename.EnumToString(CRF_UpTheRiverWavePoint, attacker), typename.EnumToString(CRF_UpTheRiverWavePoint, defender)));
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
	//! Counts the players of a made-up list the way the manager does: one flat distance test per
	//! player against the ship circle (300 m) and, when it exists, the firebase circle (50 m)
	protected static int CountInZones(array<vector> positions, bool hasFirebase)
	{
		vector ship = Vector(1000, 0, 1000);
		vector firebase = Vector(5000, 0, 5000);
		int count;
		foreach (vector position : positions)
		{
			if (CRF_UpTheRiverGamemodeManager.IsInExfilZones(position, ship, 300, hasFirebase, firebase, 50))
				count++;
		}

		return count;
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckExfilFirebaseZone()
	{
		array<vector> atFirebase = {Vector(5000, 0, 5000)};
		array<vector> justOutside = {Vector(5051, 0, 5000)};
		array<vector> justInside = {Vector(5050, 0, 5000)};
		array<vector> highAbove = {Vector(5000, 400, 5000)};
		array<vector> atShip = {Vector(1100, 0, 1100)};
		array<vector> farAway = {Vector(3000, 0, 3000)};

		Expect("exfil_firebase_player_counts", CountInZones(atFirebase, true) == 1, "player at the firebase centre");
		Expect("exfil_firebase_edge_counts", CountInZones(justInside, true) == 1, "player 50 m from the firebase centre");
		Expect("exfil_firebase_51m_does_not_count", CountInZones(justOutside, true) == 0, "player 51 m from the firebase centre");
		Expect("exfil_firebase_height_ignored", CountInZones(highAbove, true) == 1, "player 400 m above the firebase centre");
		Expect("exfil_ship_player_counts", CountInZones(atShip, true) == 1, "player at the ship");
		Expect("exfil_far_player_does_not_count", CountInZones(farAway, true) == 0, "player in neither zone");

		array<vector> shipEdge = {"1180 400 1240"};
		array<vector> shipOutside = {"1300.01 0 1000"};
		array<vector> firebaseEdge = {"5030 400 5040"};
		array<vector> firebaseOutside = {"5050.01 0 5000"};
		Expect("exfil_ship_exact_radius", CountInZones(shipEdge, true) == 1, "180 and 240 m offsets give exactly 300 m flat");
		Expect("exfil_ship_just_outside", CountInZones(shipOutside, true) == 0, "300.01 m is outside the ship");
		Expect("exfil_firebase_exact_radius", CountInZones(firebaseEdge, true) == 1, "30 and 40 m offsets give exactly 50 m flat");
		Expect("exfil_firebase_just_outside", CountInZones(firebaseOutside, true) == 0, "50.01 m is outside the firebase");

		// N = 48, threshold 24: 10 at the ship, 8 at the firebase, 6 prisoners at the firebase
		array<vector> mix = {};
		for (int i = 0; i < 10; i++)
		{
			mix.Insert(Vector(1000 + i, 0, 1000));
		}
		for (int j = 0; j < 8; j++)
		{
			mix.Insert(Vector(5000 + j, 0, 5000));
		}
		for (int k = 0; k < 7; k++)
		{
			mix.Insert(Vector(3000 + k, 0, 3000));
		}

		int threshold = CRF_UpTheRiverGamemodeManager.GetExfilThreshold(48);
		int attackersNear = CountInZones(mix, true);
		int withPrisoners = CRF_UpTheRiverGamemodeManager.GetExfilCount(attackersNear, 6);
		int withoutPrisoners = CRF_UpTheRiverGamemodeManager.GetExfilCount(attackersNear, 5);
		Expect("exfil_both_zones_reach_threshold", attackersNear == 18 && withPrisoners == 24 && CRF_UpTheRiverGamemodeManager.ShouldSendExfilMessage(true, withPrisoners, threshold, false, false), string.Format("ship 10 + firebase 8 + prisoners 6 = %1, threshold=%2", withPrisoners, threshold));
		Expect("exfil_both_zones_one_short", !CRF_UpTheRiverGamemodeManager.ShouldSendExfilMessage(true, withoutPrisoners, threshold, false, false), string.Format("ship 10 + firebase 8 + prisoners 5 = %1, threshold=%2", withoutPrisoners, threshold));
		Expect("exfil_both_zones_wait_for_last_cache", !CRF_UpTheRiverGamemodeManager.ShouldSendExfilMessage(false, withPrisoners, threshold, false, false), "caches not all down");

		// Firebase centre missing: only the ship circle counts, and the ship rule is unchanged
		array<vector> shipAndFirebase = {Vector(1100, 0, 1100), Vector(5000, 0, 5000)};
		Expect("exfil_firebase_missing_ship_still_counts", CountInZones(atShip, false) == 1, "no firebase centre, player at the ship");
		Expect("exfil_firebase_missing_firebase_ignored", CountInZones(atFirebase, false) == 0, "no firebase centre, player at the old firebase spot");
		Expect("exfil_firebase_present_counts_both", CountInZones(shipAndFirebase, true) == 2 && CountInZones(shipAndFirebase, false) == 1, "one at the ship and one at the firebase: 2 with the firebase centre, 1 without");

		// The arming log line names both zones, or says the firebase is off
		Expect("exfil_log_names_both_zones", CRF_UpTheRiverGamemodeManager.DescribeExfilZones("utr_exfil_ship", 300, "utr_thunder_pole_firebase", 50, true) == "ship 'utr_exfil_ship' 300 m, firebase 'utr_thunder_pole_firebase' 50 m", "ship and firebase found");
		Expect("exfil_log_firebase_not_found", CRF_UpTheRiverGamemodeManager.DescribeExfilZones("utr_exfil_ship", 300, "utr_thunder_pole_firebase", 50, false) == "ship 'utr_exfil_ship' 300 m, firebase off", "firebase name set, no entity found");
		Expect("exfil_log_firebase_name_empty", CRF_UpTheRiverGamemodeManager.DescribeExfilZones("utr_exfil_ship", 300, "", 50, false) == "ship 'utr_exfil_ship' 300 m, firebase off", "firebase name empty");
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
		array<string> expected = {"Locked: destroy Cache A first", "Locked: destroy Cache B first", "Locked: destroy Cache C first", "Locked: destroy Cache D first"};

		foreach (int index, string text : expected)
		{
			string reason = CRF_UpTheRiverGamemodeManager.FormatLockedReason(format, index);
			Expect(string.Format("refusal_label_index%1", index), reason == text, string.Format("reason='%1'", reason));
		}
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckCacheTotal()
	{
		Expect("cache_total_4_ok", CRF_UpTheRiverGamemodeManager.GetCacheTotalProblem(4).IsEmpty(), "total=4");
		Expect("cache_total_3_warns", !CRF_UpTheRiverGamemodeManager.GetCacheTotalProblem(3).IsEmpty(), "total=3");
		Expect("cache_total_0_warns", !CRF_UpTheRiverGamemodeManager.GetCacheTotalProblem(0).IsEmpty(), "total=0");
		Expect("cache_total_5_warns", !CRF_UpTheRiverGamemodeManager.GetCacheTotalProblem(5).IsEmpty(), "total=5");
	}

	//------------------------------------------------------------------------------------------------
	//! Tunnel map: who gets the overlay
	protected static void CheckTunnelMapDraw()
	{
		Expect("tunnel_draw_opfor_with_item", CRF_UpTheRiverTunnelMap.ShouldDraw("OPFOR", "OPFOR", "OPFOR", true, true), "faction=OPFOR alive item");
		Expect("tunnel_none_opfor_without_item", !CRF_UpTheRiverTunnelMap.ShouldDraw("OPFOR", "OPFOR", "OPFOR", true, false), "faction=OPFOR alive no item");
		Expect("tunnel_none_blufor_with_item", !CRF_UpTheRiverTunnelMap.ShouldDraw("BLUFOR", "", "OPFOR", true, true), "faction=BLUFOR alive item");
		Expect("tunnel_none_prisoner_with_item", !CRF_UpTheRiverTunnelMap.ShouldDraw("CIV", "CIV", "OPFOR", true, true), "faction=CIV (prisoner) alive item");
		Expect("tunnel_none_dead_opfor", !CRF_UpTheRiverTunnelMap.ShouldDraw("OPFOR", "OPFOR", "OPFOR", false, true), "faction=OPFOR dead item");
		Expect("tunnel_none_no_character", !CRF_UpTheRiverTunnelMap.ShouldDraw("", "", "OPFOR", false, false), "no character (spectator)");
		Expect("tunnel_none_unset_side", !CRF_UpTheRiverTunnelMap.ShouldDraw("", "", "", true, true), "defending side not set");
		Expect("tunnel_none_blufor_prisoner", !CRF_UpTheRiverTunnelMap.ShouldDraw("", "CIV", "OPFOR", true, true), "BLUFOR prisoner on the CIV slot, alive with item");
		Expect("tunnel_none_blufor_dead_with_item", !CRF_UpTheRiverTunnelMap.ShouldDraw("BLUFOR", "BLUFOR", "OPFOR", false, true), "faction=BLUFOR dead item");
		Expect("tunnel_draw_lobby_opfor_char_other", CRF_UpTheRiverTunnelMap.ShouldDraw("OPFOR", "USSR", "OPFOR", true, true), "Lobby OPFOR, character USSR");
		Expect("tunnel_draw_lobby_empty_char_opfor", CRF_UpTheRiverTunnelMap.ShouldDraw("", "OPFOR", "OPFOR", true, true), "no Lobby faction, character OPFOR");
		Expect("tunnel_none_prisoner_lobby_blufor", !CRF_UpTheRiverTunnelMap.ShouldDraw("BLUFOR", "CIV", "OPFOR", true, true), "Lobby BLUFOR, character CIV");
		Expect("tunnel_none_blufor_both", !CRF_UpTheRiverTunnelMap.ShouldDraw("BLUFOR", "BLUFOR", "OPFOR", true, true), "Lobby and character BLUFOR");

		// Re-checked on every map open: item carried, dropped, picked up again
		array<bool> carried = {true, false, true};
		string seen;
		foreach (bool hasItem : carried)
		{
			if (CRF_UpTheRiverTunnelMap.ShouldDraw("OPFOR", "OPFOR", "OPFOR", true, hasItem))
				seen += "1";
			else
				seen += "0";
		}

		Expect("tunnel_recheck_each_open", seen == "101", string.Format("opens=%1 drawn=%2", carried.Count(), seen));
		CheckTunnelMapItem();
		CheckTunnelExtraObjects();
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckTunnelExtraObjects()
	{
		CRF_UpTheRiverTunnelTestNames names = new CRF_UpTheRiverTunnelTestNames();
		vector vines = "100 0 100";
		vector hatch = "110 0 100";
		vector surface = "150 0 120";
		names.Add("utr_tun_5", vines);
		names.Add("utr_tun_5_exit_1", surface);
		CRF_UpTheRiverTunnelNetwork net = BuildTestNetwork(names);
		array<vector> diamonds = {};
		map<int, ref TextDrawCommand> labels = new map<int, ref TextDrawCommand>();
		CRF_UpTheRiverTunnelMap.CollectDiamonds(net, diamonds, labels);
		Expect("tunnel_extra_object_absent", net.m_aSiteNumbers.Count() == 1 && diamonds.Count() == 1 && diamonds[0] == vines && net.m_aRouteLines.Count() == 1 && net.m_aMissingNames.IsEmpty(), "main diamond and one route, no optional names required");

		names.Add("utr_tun_5_b", hatch);
		net = BuildTestNetwork(names);
		diamonds.Clear();
		labels.Clear();
		CRF_UpTheRiverTunnelMap.CollectDiamonds(net, diamonds, labels);
		array<vector> direct = {};
		direct.Insert(vines);
		direct.Insert(surface);
		Expect("tunnel_extra_object_same_site", net.m_aSiteNumbers.Count() == 1 && net.m_aSiteNumbers[0] == 5 && diamonds.Count() == 2 && diamonds[0] == vines && diamonds[1] == hatch && net.m_aRouteLines.Count() == 1 && SameLine(net.m_aRouteLines[0], direct) && net.m_aMissingNames.IsEmpty(), "two diamonds, route from vines only");
		TextDrawCommand label = labels.Get(0);
		Expect("tunnel_one_label_per_site", labels.Count() == 1 && label && label.m_sText == "Cache B Tunnels", "one label on the first diamond");

		names = new CRF_UpTheRiverTunnelTestNames();
		names.Add("utr_tun_5_b", hatch);
		net = BuildTestNetwork(names);
		diamonds.Clear();
		labels.Clear();
		CRF_UpTheRiverTunnelMap.CollectDiamonds(net, diamonds, labels);
		label = labels.Get(0);
		Expect("tunnel_extra_object_alone", net.m_aSiteNumbers.Count() == 1 && net.m_aSiteNumbers[0] == 5 && diamonds.Count() == 1 && diamonds[0] == hatch && net.m_aRouteLines.IsEmpty() && label && label.m_sText == "Cache B Tunnels", "hatch carries the site label but starts no route");

		array<string> expected = {"HQ bunker", "Prison camp", "Bone cave", "Cache A Tunnels", "Cache B Tunnels", "Hill House", "", "Cache C Tunnels", "River Village"};
		bool match = true;
		foreach (int i, string text : expected)
		{
			if (CRF_UpTheRiverTunnelMap.GetSiteLabel(i + 1) != text)
				match = false;
		}
		Expect("tunnel_labels_final", match, "all sites except retired site 7 have labels");
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckTunnelMapItem()
	{
		if (!Replication.IsServer() || !GetGame().GetWorld())
			return;

		ResourceName prefabName;
		bool component, recognised, parentRecognised;
		bool parentSpawned = CRF_UpTheRiverTunnelMap.CheckProbeItems(prefabName, component, recognised, parentRecognised);
		Expect("tunnel_item_recognised", recognised, string.Format("prefab='%1' component=%2", prefabName, component));
		Expect("tunnel_item_parent_not_recognised", parentSpawned && !parentRecognised, string.Format("parent spawned=%1 recognised=%2", parentSpawned, parentRecognised));
	}

	//------------------------------------------------------------------------------------------------
	protected static CRF_UpTheRiverTunnelNetwork BuildTestNetwork(notnull CRF_UpTheRiverTunnelTestNames names)
	{
		CRF_UpTheRiverTunnelNetwork network = new CRF_UpTheRiverTunnelNetwork();
		CRF_UpTheRiverTunnelMap.BuildNetwork(names, network);
		return network;
	}

	//------------------------------------------------------------------------------------------------
	protected static bool SameLine(notnull array<vector> line, notnull array<vector> expected)
	{
		if (line.Count() != expected.Count())
			return false;

		foreach (int i, vector position : expected)
		{
			if (vector.DistanceSq(line[i], position) > 0.0001)
				return false;
		}

		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! \return True when every vertex lies between minX and maxX (a site's own strip of the test world)
	protected static bool AllVerticesInStrip(notnull array<vector> line, float minX, float maxX)
	{
		foreach (vector position : line)
		{
			if (position[0] < minX || position[0] > maxX)
				return false;
		}

		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Tunnel map: each site is read on its own (object, exits, routes toward each exit)
	protected static void CheckTunnelNetwork()
	{
		// A site with 1 exit: object, 2 route points, then the exit
		CRF_UpTheRiverTunnelTestNames one = new CRF_UpTheRiverTunnelTestNames();
		one.Add("utr_tun_1", Vector(100, 0, 100));
		one.Add("utr_tun_1_exit_1", Vector(160, 0, 100));
		one.Add("utr_tun_1_route_1_1", Vector(120, 0, 110));
		one.Add("utr_tun_1_route_1_2", Vector(140, 0, 120));
		CRF_UpTheRiverTunnelNetwork net = BuildTestNetwork(one);
		array<vector> expectedLine = {};
		expectedLine.Insert(Vector(100, 0, 100));
		expectedLine.Insert(Vector(120, 0, 110));
		expectedLine.Insert(Vector(140, 0, 120));
		expectedLine.Insert(Vector(160, 0, 100));
		Expect("tunnel_one_exit_site", net.m_aSiteNumbers.Count() == 1 && net.m_aSiteHasObject[0] && net.m_aExitNumbers.Count() == 1 && net.m_aRouteLines.Count() == 1 && net.m_aRouteSites[0] == 1 && net.m_aRouteExits[0] == 1,
			string.Format("sites=%1 exits=%2 routes=%3", net.m_aSiteNumbers.Count(), net.m_aExitNumbers.Count(), net.m_aRouteLines.Count()));
		Expect("tunnel_one_exit_route_order", net.m_aRouteLines.Count() == 1 && SameLine(net.m_aRouteLines[0], expectedLine), "object, route_1_1, route_1_2, exit_1");
		Expect("tunnel_one_exit_no_warning", net.m_aMissingNames.IsEmpty() && CRF_UpTheRiverTunnelMap.GetSetupWarning(net).IsEmpty(), string.Format("missing=%1", net.m_aMissingNames.Count()));

		// No route points: a straight line from the object to the exit
		CRF_UpTheRiverTunnelTestNames direct = new CRF_UpTheRiverTunnelTestNames();
		direct.Add("utr_tun_1", Vector(100, 0, 100));
		direct.Add("utr_tun_1_exit_1", Vector(160, 0, 100));
		net = BuildTestNetwork(direct);
		Expect("tunnel_exit_without_route_points", net.m_aRouteLines.Count() == 1 && net.m_aRouteLines[0].Count() == 2 && net.m_aMissingNames.IsEmpty(), "object to exit, 2 vertices");

		// S1 (site 4): radio room to exit 1 (entrance 3); exit 2 (entrance 2) continues from exit 1.
		// The route for exit 2 repeats the first route's points and a point on exit 1, then goes on.
		CRF_UpTheRiverTunnelTestNames s1 = new CRF_UpTheRiverTunnelTestNames();
		s1.Add("utr_tun_4", Vector(1675.5, 0.35, 3599.69));
		s1.Add("utr_tun_4_exit_1", Vector(1649.82, 0.05, 3601.72));
		s1.Add("utr_tun_4_exit_2", Vector(1598.22, -0.03, 3641.02));
		s1.Add("utr_tun_4_route_1_1", Vector(1663.21, 0.69, 3601.55));
		s1.Add("utr_tun_4_route_1_2", Vector(1652.2, 0.22, 3601.39));
		s1.Add("utr_tun_4_route_2_1", Vector(1663.21, 0.69, 3601.55));
		s1.Add("utr_tun_4_route_2_2", Vector(1652.2, 0.22, 3601.39));
		s1.Add("utr_tun_4_route_2_3", Vector(1649.82, 0.05, 3601.72));
		s1.Add("utr_tun_4_route_2_4", Vector(1628.43, 0.03, 3601.78));
		s1.Add("utr_tun_4_route_2_5", Vector(1607.41, 0.79, 3605.36));
		s1.Add("utr_tun_4_route_2_6", Vector(1597.65, 1.25, 3624.31));
		net = BuildTestNetwork(s1);
		Expect("tunnel_s1_two_exits", net.m_aSiteNumbers.Count() == 1 && net.m_aSiteNumbers[0] == 4 && net.m_aExitNumbers.Count() == 2 && net.m_aRouteLines.Count() == 2 && net.m_aRouteExits[0] == 1 && net.m_aRouteExits[1] == 2 && net.m_aMissingNames.IsEmpty(),
			string.Format("site=%1 exits=%2 routes=%3 missing=%4", net.m_aSiteNumbers.Count(), net.m_aExitNumbers.Count(), net.m_aRouteLines.Count(), net.m_aMissingNames.Count()));
		Expect("tunnel_s1_route_to_exit_1", net.m_aRouteLines.Count() == 2 && net.m_aRouteLines[0].Count() == 4 && vector.DistanceSq(net.m_aRouteLines[0][0], Vector(1675.5, 0.35, 3599.69)) < 0.0001 && vector.DistanceSq(net.m_aRouteLines[0][3], Vector(1649.82, 0.05, 3601.72)) < 0.0001,
			"radio room object, route_1_1, route_1_2, exit_1");
		Expect("tunnel_s1_route_to_exit_2_via_exit_1", net.m_aRouteLines.Count() == 2 && net.m_aRouteLines[1].Count() == 8 && vector.DistanceSq(net.m_aRouteLines[1][0], Vector(1675.5, 0.35, 3599.69)) < 0.0001 && vector.DistanceSq(net.m_aRouteLines[1][3], Vector(1649.82, 0.05, 3601.72)) < 0.0001 && vector.DistanceSq(net.m_aRouteLines[1][7], Vector(1598.22, -0.03, 3641.02)) < 0.0001,
			"object, route_2_1..2_6 (route_2_3 sits on exit 1), exit_2 = 8 vertices");

		// S3 (site 5): 4 exits, each with its own route from the one object
		CRF_UpTheRiverTunnelTestNames s3 = new CRF_UpTheRiverTunnelTestNames();
		s3.Add("utr_tun_5", Vector(620, 0, 3270));
		for (int exitIndex = 1; exitIndex <= 4; exitIndex++)
		{
			s3.Add(string.Format("utr_tun_5_exit_%1", exitIndex), Vector(620 + exitIndex * 10, 0, 3300));
			s3.Add(string.Format("utr_tun_5_route_%1_1", exitIndex), Vector(620 + exitIndex * 5, 0, 3285));
		}

		net = BuildTestNetwork(s3);
		bool s3Ok = net.m_aRouteLines.Count() == 4 && net.m_aExitNumbers.Count() == 4;
		string s3Detail;
		foreach (int routeIndex, array<vector> s3Line : net.m_aRouteLines)
		{
			bool startsAtObject = vector.DistanceSq(s3Line[0], Vector(620, 0, 3270)) < 0.0001;
			bool endsAtOwnExit = s3Line.Count() == 3 && vector.DistanceSq(s3Line[2], net.m_aExitPositions[routeIndex]) < 0.0001 && net.m_aRouteExits[routeIndex] == routeIndex + 1;
			if (!startsAtObject || !endsAtOwnExit)
				s3Ok = false;

			s3Detail += string.Format("%1%2 ", startsAtObject, endsAtOwnExit);
		}

		Expect("tunnel_s3_four_exits", s3Ok && net.m_aSiteNumbers.Count() == 1, string.Format("routes=%1 exits=%2 (start at object, end at own exit): %3", net.m_aRouteLines.Count(), net.m_aExitNumbers.Count(), s3Detail));

		// A site with no object: its landing spot 1 is the diamond and the start of its routes
		CRF_UpTheRiverTunnelTestNames noObject = new CRF_UpTheRiverTunnelTestNames();
		noObject.Add("utr_tun_2_land_1", Vector(250, 0, 100));
		noObject.Add("utr_tun_2_exit_1", Vector(290, 0, 100));
		noObject.Add("utr_tun_2_exit_2", Vector(270, 0, 140));
		noObject.Add("utr_tun_2_route_2_1", Vector(260, 0, 120));
		net = BuildTestNetwork(noObject);
		Expect("tunnel_no_object_uses_landing_spot", net.m_aSiteNumbers.Count() == 1 && !net.m_aSiteHasObject[0] && net.m_aSiteHasIcon[0] && vector.DistanceSq(net.m_aSiteIconPositions[0], Vector(250, 0, 100)) < 0.0001 && net.m_aRouteLines.Count() == 2 && net.m_aRouteLines[0].Count() == 2 && net.m_aRouteLines[1].Count() == 3 && vector.DistanceSq(net.m_aRouteLines[1][0], Vector(250, 0, 100)) < 0.0001 && net.m_aMissingNames.IsEmpty(),
			string.Format("hasObject=%1 routes=%2 missing=%3", net.m_aSiteHasObject[0], net.m_aRouteLines.Count(), net.m_aMissingNames.Count()));

		// No object and no landing spot: exits draw, there is nothing to start a route from, one name reported
		CRF_UpTheRiverTunnelTestNames noStart = new CRF_UpTheRiverTunnelTestNames();
		noStart.Add("utr_tun_3_exit_1", Vector(350, 0, 100));
		net = BuildTestNetwork(noStart);
		Expect("tunnel_no_start_exit_only", net.m_aExitNumbers.Count() == 1 && net.m_aRouteLines.IsEmpty() && !net.m_aSiteHasIcon[0] && net.m_aMissingNames.Contains("utr_tun_3_land_1"), string.Format("exits=%1 routes=%2", net.m_aExitNumbers.Count(), net.m_aRouteLines.Count()));

		// 5 sites, each with its own object, exit and route, 100 m apart: no line joins two sites
		CRF_UpTheRiverTunnelTestNames five = new CRF_UpTheRiverTunnelTestNames();
		for (int site = 1; site <= 5; site++)
		{
			five.Add(string.Format("utr_tun_%1", site), Vector(site * 100, 0, 100));
			five.Add(string.Format("utr_tun_%1_exit_1", site), Vector(site * 100 + 40, 0, 100));
			five.Add(string.Format("utr_tun_%1_route_1_1", site), Vector(site * 100 + 20, 0, 110));
		}

		net = BuildTestNetwork(five);
		bool stripsOk = net.m_aRouteLines.Count() == 5;
		foreach (int fiveIndex, array<vector> fiveLine : net.m_aRouteLines)
		{
			int fiveSite = fiveIndex + 1;
			if (net.m_aRouteSites[fiveIndex] != fiveSite || !AllVerticesInStrip(fiveLine, fiveSite * 100, fiveSite * 100 + 50))
				stripsOk = false;
		}

		Expect("tunnel_five_sites_no_cross_line", net.m_aSiteNumbers.Count() == 5 && stripsOk, string.Format("sites=%1 routes=%2 (expected 5 routes, 1 per site, none from a site to the next)", net.m_aSiteNumbers.Count(), net.m_aRouteLines.Count()));

		// Sites may be absent: sites 1 and 3 only, nothing reported
		CRF_UpTheRiverTunnelTestNames sparse = new CRF_UpTheRiverTunnelTestNames();
		sparse.Add("utr_tun_1", Vector(100, 0, 100));
		sparse.Add("utr_tun_1_exit_1", Vector(140, 0, 100));
		sparse.Add("utr_tun_3", Vector(300, 0, 100));
		sparse.Add("utr_tun_3_exit_1", Vector(340, 0, 100));
		net = BuildTestNetwork(sparse);
		Expect("tunnel_absent_site_not_reported", net.m_aSiteNumbers.Count() == 2 && net.m_aSiteNumbers[1] == 3 && net.m_aMissingNames.IsEmpty() && net.m_aRouteLines.Count() == 2, string.Format("sites=%1 missing=%2", net.m_aSiteNumbers.Count(), net.m_aMissingNames.Count()));

		// A site with an object and no exit: the object draws, the first exit name is reported
		CRF_UpTheRiverTunnelTestNames noExit = new CRF_UpTheRiverTunnelTestNames();
		noExit.Add("utr_tun_1", Vector(100, 0, 100));
		net = BuildTestNetwork(noExit);
		Expect("tunnel_site_without_exit_reported", net.m_aSiteNumbers.Count() == 1 && net.m_aSiteHasIcon[0] && net.m_aExitNumbers.IsEmpty() && net.m_aMissingNames.Contains("utr_tun_1_exit_1") && net.m_aMissingNames.Count() == 1, string.Format("missing=%1", net.m_aMissingNames.Count()));

		// A hole in the exit numbers: both exits draw, the missing one is reported
		CRF_UpTheRiverTunnelTestNames exitGap = new CRF_UpTheRiverTunnelTestNames();
		exitGap.Add("utr_tun_1", Vector(100, 0, 100));
		exitGap.Add("utr_tun_1_exit_1", Vector(140, 0, 100));
		exitGap.Add("utr_tun_1_exit_3", Vector(160, 0, 100));
		net = BuildTestNetwork(exitGap);
		Expect("tunnel_exit_gap_reported", net.m_aExitNumbers.Count() == 2 && net.m_aExitNumbers[1] == 3 && net.m_aRouteLines.Count() == 2 && net.m_aMissingNames.Count() == 1 && net.m_aMissingNames.Contains("utr_tun_1_exit_2"), string.Format("exits=%1 missing=%2", net.m_aExitNumbers.Count(), net.m_aMissingNames.Count()));

		// A hole inside a route: the points after it are not drawn and the hole is reported
		CRF_UpTheRiverTunnelTestNames routeGap = new CRF_UpTheRiverTunnelTestNames();
		routeGap.Add("utr_tun_1", Vector(100, 0, 100));
		routeGap.Add("utr_tun_1_exit_1", Vector(190, 0, 100));
		routeGap.Add("utr_tun_1_route_1_1", Vector(130, 0, 100));
		routeGap.Add("utr_tun_1_route_1_3", Vector(170, 0, 100));
		net = BuildTestNetwork(routeGap);
		Expect("tunnel_route_stops_at_first_missing", net.m_aRouteLines.Count() == 1 && net.m_aRouteLines[0].Count() == 3 && net.m_aMissingNames.Count() == 1 && net.m_aMissingNames.Contains("utr_tun_1_route_1_2"), "object, route_1_1, exit_1 = 3 vertices; route_1_2 reported");

		// A gap of two points inside a route is reported at its first missing name
		CRF_UpTheRiverTunnelTestNames routeWideGap = new CRF_UpTheRiverTunnelTestNames();
		routeWideGap.Add("utr_tun_1", Vector(100, 0, 100));
		routeWideGap.Add("utr_tun_1_exit_1", Vector(190, 0, 100));
		routeWideGap.Add("utr_tun_1_route_1_1", Vector(130, 0, 100));
		routeWideGap.Add("utr_tun_1_route_1_4", Vector(170, 0, 100));
		net = BuildTestNetwork(routeWideGap);
		Expect("tunnel_route_wide_gap_reported", net.m_aRouteLines.Count() == 1 && net.m_aRouteLines[0].Count() == 3 && net.m_aMissingNames.Count() == 1 && net.m_aMissingNames.Contains("utr_tun_1_route_1_2"), "object, route_1_1, exit_1 = 3 vertices; route_1_2 reported for a two-point gap");

		// Route points for an exit that does not exist: no line, the exit name is reported
		CRF_UpTheRiverTunnelTestNames orphan = new CRF_UpTheRiverTunnelTestNames();
		orphan.Add("utr_tun_1", Vector(100, 0, 100));
		orphan.Add("utr_tun_1_exit_1", Vector(140, 0, 100));
		orphan.Add("utr_tun_1_route_2_1", Vector(120, 0, 130));
		net = BuildTestNetwork(orphan);
		Expect("tunnel_route_without_exit_reported", net.m_aRouteLines.Count() == 1 && net.m_aRouteExits[0] == 1 && net.m_aMissingNames.Count() == 1 && net.m_aMissingNames.Contains("utr_tun_1_exit_2"), string.Format("routes=%1 missing=%2", net.m_aRouteLines.Count(), net.m_aMissingNames.Count()));

		// The old names are dropped: utr_tun_<n>_exit and utr_tun_<n>_route_<k> draw no exit and no route
		CRF_UpTheRiverTunnelTestNames oldNames = new CRF_UpTheRiverTunnelTestNames();
		oldNames.Add("utr_tun_1", Vector(100, 0, 100));
		oldNames.Add("utr_tun_1_exit", Vector(140, 0, 100));
		oldNames.Add("utr_tun_1_route_1", Vector(120, 0, 110));
		net = BuildTestNetwork(oldNames);
		Expect("tunnel_old_names_dropped", net.m_aExitNumbers.IsEmpty() && net.m_aRouteLines.IsEmpty() && net.m_aMissingNames.Contains("utr_tun_1_exit_1"), string.Format("exits=%1 routes=%2", net.m_aExitNumbers.Count(), net.m_aRouteLines.Count()));

		// Only sites 1 to 9 are read, and a site's exits stop at 6
		CRF_UpTheRiverTunnelTestNames beyond = new CRF_UpTheRiverTunnelTestNames();
		beyond.Add("utr_tun_8", Vector(800, 0, 100));
		beyond.Add("utr_tun_8_exit_6", Vector(840, 0, 100));
		beyond.Add("utr_tun_8_exit_7", Vector(850, 0, 100));
		beyond.Add("utr_tun_10", Vector(900, 0, 100));
		beyond.Add("utr_tun_10_exit_1", Vector(940, 0, 100));
		net = BuildTestNetwork(beyond);
		Expect("tunnel_limits_site_8_exit_6", net.m_aSiteNumbers.Count() == 1 && net.m_aSiteNumbers[0] == 8 && net.m_aExitNumbers.Count() == 1 && net.m_aExitNumbers[0] == 6, string.Format("sites=%1 exits=%2", net.m_aSiteNumbers.Count(), net.m_aExitNumbers.Count()));

		// Nothing placed: no crash, nothing drawn, one warning
		net = BuildTestNetwork(new CRF_UpTheRiverTunnelTestNames());
		string warning = CRF_UpTheRiverTunnelMap.GetSetupWarning(net);
		Expect("tunnel_empty_world", net.m_aSiteNumbers.IsEmpty() && net.m_aExitNumbers.IsEmpty() && net.m_aRouteLines.IsEmpty() && warning.Contains("utr_tun_1 to utr_tun_9"), warning);
	}

	//------------------------------------------------------------------------------------------------
	//! Tunnel map: icon shapes
	protected static void CheckTunnelIcons()
	{
		array<float> vertices = {};
		CRF_UpTheRiverTunnelMap.GetDiamond(50, 60, 9, vertices);
		Expect("tunnel_icon_point_diamond", vertices.Count() == 8 && vertices[0] == 50 && vertices[1] == 51 && vertices[2] == 59, string.Format("vertices=%1", vertices.Count()));

		CRF_UpTheRiverTunnelMap.GetTriangle(50, 60, 8, vertices);
		Expect("tunnel_icon_exit_triangle", vertices.Count() == 6 && vertices[1] == 52 && vertices[3] == 68, string.Format("vertices=%1", vertices.Count()));
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckTunnelMapGive()
	{
		Expect("tunnel_give_vc_without_item", CRF_UpTheRiverTunnelMap.ShouldGiveItem("OPFOR", "OPFOR", true, false), "living defender needs item");
		Expect("tunnel_give_vc_with_item", !CRF_UpTheRiverTunnelMap.ShouldGiveItem("OPFOR", "OPFOR", true, true), "already carries item");
		Expect("tunnel_give_blufor", !CRF_UpTheRiverTunnelMap.ShouldGiveItem("BLUFOR", "OPFOR", true, false), "attacker");
		Expect("tunnel_give_prisoner_civ", !CRF_UpTheRiverTunnelMap.ShouldGiveItem("CIV", "OPFOR", true, false), "prisoner");
		Expect("tunnel_give_dead", !CRF_UpTheRiverTunnelMap.ShouldGiveItem("OPFOR", "OPFOR", false, false), "dead defender");
		Expect("tunnel_give_side_unset", !CRF_UpTheRiverTunnelMap.ShouldGiveItem("", "", true, false), "no defending side");
	}

	protected static void CheckTunnelEightSites()
	{
		CRF_UpTheRiverTunnelTestNames full = new CRF_UpTheRiverTunnelTestNames();
		for (int site = 1; site <= 9; site++)
		{
			full.Add(string.Format("utr_tun_%1", site), Vector(site * 100, 0, 100));
			if (site <= 5 || site == 8)
				full.Add(string.Format("utr_tun_%1_exit_1", site), Vector(site * 100 + 40, 0, 100));
		}
		full.Add("utr_tun_5_exit_2", Vector(540, 0, 140));
		full.Add("utr_tun_7_exit_1", Vector(740, 0, 100));
		full.Add("utr_tun_7_route_1_1", Vector(720, 0, 110));
		CRF_UpTheRiverTunnelNetwork net = BuildTestNetwork(full);
		int diamondCount = 0;
		foreach (bool hasIcon : net.m_aSiteHasIcon)
		{
			if (hasIcon)
				diamondCount++;
		}
		Expect("tunnel_full_eight_sites", IntsToString(net.m_aSiteNumbers) == "1,2,3,4,5,6,8,9" && diamondCount == 8 && net.m_aExitNumbers.Count() == 7 && !net.m_aExitSites.Contains(7) && !net.m_aRouteSites.Contains(7) && net.m_aMissingNames.IsEmpty() && CRF_UpTheRiverTunnelMap.GetSetupWarning(net).IsEmpty(),
			string.Format("sites=%1 diamonds=%2 exits=%3 missing=%4", net.m_aSiteNumbers.Count(), diamondCount, net.m_aExitNumbers.Count(), net.m_aMissingNames.Count()));

		CRF_UpTheRiverTunnelTestNames hatchSix = new CRF_UpTheRiverTunnelTestNames();
		vector sixPosition = Vector(600, 0, 100);
		hatchSix.Add("utr_tun_6", sixPosition);
		net = BuildTestNetwork(hatchSix);
		Expect("tunnel_site_6_hatch_only", net.m_aSiteNumbers.Count() == 1 && net.m_aSiteNumbers[0] == 6 && net.m_aSiteHasIcon[0] && vector.DistanceSq(net.m_aSiteIconPositions[0], sixPosition) < 0.0001
			&& net.m_aExitNumbers.IsEmpty() && net.m_aRouteLines.IsEmpty() && CRF_UpTheRiverTunnelMap.GetSetupWarning(net).IsEmpty(), "house hatch diamond only");

		CRF_UpTheRiverTunnelTestNames hatchNine = new CRF_UpTheRiverTunnelTestNames();
		hatchNine.Add("utr_tun_9", Vector(900, 0, 100));
		net = BuildTestNetwork(hatchNine);
		Expect("tunnel_map_river_point_only", IntsToString(net.m_aSiteNumbers) == "9" && net.m_aSiteHasIcon[0] && net.m_aSiteIconPositions[0] == Vector(900, 0, 100) && net.m_aExitNumbers.IsEmpty() && net.m_aRouteLines.IsEmpty() && CRF_UpTheRiverTunnelMap.GetSetupWarning(net).IsEmpty(), "River Village draws its hatch only");
		hatchNine.Add("utr_tun_9_exit_1", Vector(920, 0, 100));
		hatchNine.Add("utr_tun_9_route_1_1", Vector(912, 0, 100));
		net = BuildTestNetwork(hatchNine);
		Expect("tunnel_map_river_ignores_exit", net.m_aExitNumbers.IsEmpty() && net.m_aRouteLines.IsEmpty() && net.m_aMissingNames.IsEmpty(), "stray exit and route do not draw");

		// Names read by the overlay from OBJECTIVES, with fixture positions.
		CRF_UpTheRiverTunnelTestNames objectives = new CRF_UpTheRiverTunnelTestNames();
		objectives.Add("utr_tun_1", Vector(100, 0, 100));
		objectives.Add("utr_tun_1_land_1", Vector(110, 0, 100));
		objectives.Add("utr_tun_1_exit_1", Vector(140, 0, 100));
		objectives.Add("utr_tun_2", Vector(200, 0, 100));
		objectives.Add("utr_tun_2_land_1", Vector(210, 0, 100));
		objectives.Add("utr_tun_3", Vector(300, 0, 100));
		objectives.Add("utr_tun_3_land_1", Vector(310, 0, 100));
		objectives.Add("utr_tun_3_exit_1", Vector(340, 0, 100));
		objectives.Add("utr_tun_4_land_1", Vector(400, 0, 100));
		objectives.Add("utr_tun_4_exit_1", Vector(440, 0, 100));
		objectives.Add("utr_tun_4_exit_2", Vector(440, 0, 140));
		for (int point = 1; point <= 2; point++)
			objectives.Add(string.Format("utr_tun_4_route_1_%1", point), Vector(400 + point * 10, 0, 100));
		for (int waypoint = 1; waypoint <= 6; waypoint++)
			objectives.Add(string.Format("utr_tun_4_route_2_%1", waypoint), Vector(400 + waypoint * 5, 0, 100 + waypoint * 5));
		objectives.Add("utr_tun_5_land_1", Vector(500, 0, 100));
		objectives.Add("utr_tun_5_exit_1", Vector(540, 0, 100));
		objectives.Add("utr_tun_5_exit_2", Vector(540, 0, 140));
		objectives.Add("utr_tun_5_exit_3", Vector(500, 0, 140));
		objectives.Add("utr_tun_6", sixPosition);
		objectives.Add("utr_tun_6_land_1", Vector(610, 0, 100));
		objectives.Add("utr_tun_8", Vector(800, 0, 100));
		objectives.Add("utr_tun_8_land_1", Vector(810, 0, 100));
		objectives.Add("utr_tun_8_exit_1", Vector(840, 0, 100));
		objectives.Add("utr_tun_8_route_1_1", Vector(820, 0, 110));
		objectives.Add("utr_tun_8_route_1_2", Vector(830, 0, 110));
		objectives.Add("utr_tun_9", Vector(900, 0, 100));
		net = BuildTestNetwork(objectives);
		string warning = CRF_UpTheRiverTunnelMap.GetSetupWarning(net);
		Expect("tunnel_layer_sites_exits", net.m_aSiteNumbers.Count() == 8 && net.m_aExitNumbers.Count() == 8 && net.m_aRouteLines.Count() == 8 && net.m_aMissingNames.IsEmpty() && warning.IsEmpty(), warning);

		CRF_UpTheRiverTunnelTestNames hatchTwo = new CRF_UpTheRiverTunnelTestNames();
		vector twoPosition = Vector(200, 0, 100);
		hatchTwo.Add("utr_tun_2", twoPosition);
		hatchTwo.Add("utr_tun_2_land_1", Vector(210, 0, 100));
		net = BuildTestNetwork(hatchTwo);
		Expect("tunnel_site_2_hatch_only", net.m_aSiteNumbers.Count() == 1 && net.m_aSiteNumbers[0] == 2 && net.m_aSiteHasIcon[0] && vector.DistanceSq(net.m_aSiteIconPositions[0], twoPosition) < 0.0001
			&& net.m_aExitNumbers.IsEmpty() && net.m_aRouteLines.IsEmpty() && CRF_UpTheRiverTunnelMap.GetSetupWarning(net).IsEmpty(), "prison camp HQ hut hatch diamond only");

		hatchTwo.Add("utr_tun_2_exit_1", Vector(240, 0, 100));
		net = BuildTestNetwork(hatchTwo);
		Expect("tunnel_site_2_placed_exit", net.m_aExitNumbers.Count() == 1 && net.m_aExitNumbers[0] == 1 && net.m_aExitSites[0] == 2
			&& net.m_aRouteLines.Count() == 1 && net.m_aRouteSites[0] == 2 && CRF_UpTheRiverTunnelMap.GetSetupWarning(net).IsEmpty(), "prison camp hatch with exit 1 and its route");
	}

	//------------------------------------------------------------------------------------------------
	//! Bridge deleter: arms in play on every peer, never in the World Editor's edit mode.
	//! Inputs are injected: world edit mode and GetGame().InPlayMode() as each peer reports them.
	protected static void CheckDeleterArm()
	{
		// Dedicated server: not edit mode; InPlayMode is false there
		Expect("deleter_arms_server_play", UTR_PrefabDeleterEntity.ShouldArm(false, false), "server: editMode=false inPlayMode=false");
		// Client (also a late joiner, which loads the same world): not edit mode, InPlayMode either way
		Expect("deleter_arms_client_play", UTR_PrefabDeleterEntity.ShouldArm(false, false) && UTR_PrefabDeleterEntity.ShouldArm(false, true), "client: editMode=false inPlayMode=false or true");
		// Workbench play mode
		Expect("deleter_arms_workbench_play", UTR_PrefabDeleterEntity.ShouldArm(false, true), "workbench play: editMode=false inPlayMode=true");
		// World Editor edit mode
		Expect("deleter_idle_edit_mode", !UTR_PrefabDeleterEntity.ShouldArm(true, false), "edit mode: editMode=true inPlayMode=false");
	}

	//------------------------------------------------------------------------------------------------
	//! Bridge deleter: which entities inside the radius go. Real entity types, prefab facts injected.
	//! The S8a deleter lists PierWooden_02_bridge.et and has m_bUsePrefabsListAsProtectedList off.
	protected static void CheckDeleterDecision()
	{
		bool mapPieceKept = UTR_PrefabDeleterEntity.IsKeptType(SCR_DestructibleBuildingEntity, SCR_DestructibleBuildingEntity);
		Expect("deleter_deletes_noprefab", !mapPieceKept && UTR_PrefabDeleterEntity.ShouldDelete(mapPieceKept, true, false, false, false), "map piece with no prefab data, list used");
		Expect("deleter_deletes_listed", UTR_PrefabDeleterEntity.ShouldDelete(mapPieceKept, true, true, true, false), "prefab in the list, list not protected");
		Expect("deleter_keeps_unlisted", !UTR_PrefabDeleterEntity.ShouldDelete(mapPieceKept, true, true, false, false), "prefab not in the list");
		Expect("deleter_deletes_any_without_list", UTR_PrefabDeleterEntity.ShouldDelete(mapPieceKept, false, true, false, false), "empty list: everything in the radius (vanilla)");

		bool deleterKept = UTR_PrefabDeleterEntity.IsKeptType(UTR_PrefabDeleterEntity, UTR_PrefabDeleterEntity);
		bool vanillaDeleterKept = UTR_PrefabDeleterEntity.IsKeptType(SCR_PrefabDeleterEntity, SCR_PrefabDeleterEntity);
		Expect("deleter_keeps_deleter", deleterKept && vanillaDeleterKept && !UTR_PrefabDeleterEntity.ShouldDelete(deleterKept, true, false, false, false),
			"UTR_PrefabDeleterEntity (and vanilla) kept even with no prefab data");

		bool bridgeKept = UTR_PrefabDeleterEntity.IsKeptType(UTR_BridgePartEntity, UTR_BridgePartEntity);
		Expect("deleter_keeps_replacement", bridgeKept && !UTR_PrefabDeleterEntity.ShouldDelete(bridgeKept, true, false, false, false) && !UTR_PrefabDeleterEntity.ShouldDelete(bridgeKept, true, true, false, false),
			"UTR_BridgePartEntity root kept with or without prefab data");

		bool childKept = UTR_PrefabDeleterEntity.IsKeptType(GenericEntity, UTR_BridgePartEntity);
		bool partChildKept = UTR_PrefabDeleterEntity.IsKeptType(UTR_BridgePartEntity, UTR_BridgePartEntity);
		Expect("deleter_keeps_replacement_child", childKept && partChildKept && !UTR_PrefabDeleterEntity.ShouldDelete(childKept, true, false, false, false),
			"child of a UTR_BridgePartEntity kept, prefab-less or not");
	}

	//------------------------------------------------------------------------------------------------
	//! Bridge deleter: radius 0.3 m, origin to origin, 3D, radius included (vanilla :82)
	protected static void CheckDeleterRadius()
	{
		float radius = 0.3;
		vector zero = vector.Zero;
		Expect("deleter_radius_0_29_inside", UTR_PrefabDeleterEntity.IsInsideRadius(zero, Vector(0.29, 0, 0), radius), "0.29 m");
		Expect("deleter_radius_0_30_inside", UTR_PrefabDeleterEntity.IsInsideRadius(zero, Vector(0.3, 0, 0), radius), "0.30 m (radius included)");
		Expect("deleter_radius_0_31_outside", !UTR_PrefabDeleterEntity.IsInsideRadius(zero, Vector(0.31, 0, 0), radius), "0.31 m");

		// 3D at the S8a origin: the height counts as much as x and z
		vector s8a = Vector(840.836, 6.22, 3604.505);
		Expect("deleter_radius_3d_height", UTR_PrefabDeleterEntity.IsInsideRadius(s8a, s8a + Vector(0, 0.29, 0), radius) && !UTR_PrefabDeleterEntity.IsInsideRadius(s8a, s8a + Vector(0, 0.31, 0), radius),
			"0.29 m above inside, 0.31 m above outside");
	}

	//------------------------------------------------------------------------------------------------
	protected static void ExpectColor(string name, bool active, FactionKey factionKey, COA_EGearRole role, bool expectSet, CSI_EColorTeam expected)
	{
		CSI_EColorTeam color = CSI_EColorTeam.NONE;
		bool isSet = CRF_UpTheRiverColorTeams.TryGetMissionColorTeam(active, factionKey, role, color);
		bool ok = (isSet == expectSet) && (!expectSet || color == expected);
		Expect(name, ok, string.Format("set=%1 color=%2 expectedSet=%3 expected=%4", isSet, color, expectSet, expected));
	}

	//------------------------------------------------------------------------------------------------
	//! SEAL fireteam colours: BLUFOR in this mission only; everything else goes to CRF
	protected static void CheckColorTeams()
	{
		ExpectColor("color_blufor_rifleman_red", true, "BLUFOR", COA_EGearRole.RIFLEMAN, true, CSI_EColorTeam.RED);
		ExpectColor("color_blufor_mmg_red", true, "BLUFOR", COA_EGearRole.MEDIUM_MACHINEGUN, true, CSI_EColorTeam.RED);
		ExpectColor("color_blufor_ammg_red", true, "BLUFOR", COA_EGearRole.ASSISTANT_MEDIUM_MACHINEGUN, true, CSI_EColorTeam.RED);
		ExpectColor("color_blufor_spotter_green", true, "BLUFOR", COA_EGearRole.SPOTTER, true, CSI_EColorTeam.GREEN);
		ExpectColor("color_blufor_demo_green", true, "BLUFOR", COA_EGearRole.RIFLEMAN_DEMO, true, CSI_EColorTeam.GREEN);
		ExpectColor("color_blufor_unlisted_crf", true, "BLUFOR", COA_EGearRole.TEAM_LEAD, false, CSI_EColorTeam.NONE);
		ExpectColor("color_blufor_seal_leader_crf", true, "BLUFOR", COA_EGearRole.LOGI_LEAD, false, CSI_EColorTeam.NONE);
		ExpectColor("color_blufor_no_manager_crf", false, "BLUFOR", COA_EGearRole.RIFLEMAN, false, CSI_EColorTeam.NONE);
		ExpectColor("color_opfor_rifleman_crf", true, "OPFOR", COA_EGearRole.RIFLEMAN, false, CSI_EColorTeam.NONE);
		ExpectColor("color_opfor_mmg_crf", true, "OPFOR", COA_EGearRole.MEDIUM_MACHINEGUN, false, CSI_EColorTeam.NONE);
	}

	//------------------------------------------------------------------------------------------------
	//! THUNDER poles: role filter, faction filter, open attribute, alive filter and the return trip rule
	protected static void CheckThunderTeleport()
	{
		Expect("thunder_role_lead", UTR_ThunderTeleportAction.IsThunderRole(COA_EGearRole.INDIRECT_LEAD), "INDIRECT_LEAD");
		Expect("thunder_role_gunner", UTR_ThunderTeleportAction.IsThunderRole(COA_EGearRole.INDIRECT_GUNNER), "INDIRECT_GUNNER");
		Expect("thunder_role_loader", UTR_ThunderTeleportAction.IsThunderRole(COA_EGearRole.INDIRECT_LOADER), "INDIRECT_LOADER");
		Expect("thunder_role_others_refused", !UTR_ThunderTeleportAction.IsThunderRole(COA_EGearRole.RIFLEMAN) && !UTR_ThunderTeleportAction.IsThunderRole(COA_EGearRole.SQUAD_LEAD) && !UTR_ThunderTeleportAction.IsThunderRole(COA_EGearRole.PLATOON_LEADER),
			"rifleman, squad lead and platoon leader get no action");

		// The poles work the whole mission: ShouldShow has no safe start input, so the crew roles
		// show the same before and after safe start. The open attribute widens it to all of BLUFOR.
		Expect("thunder_shows_blufor_crew_before_safestart_end", UTR_ThunderTeleportAction.ShouldShow("BLUFOR", COA_EGearRole.INDIRECT_GUNNER, false, true), "BLUFOR INDIRECT_GUNNER, open off, alive (safe start on)");
		Expect("thunder_shows_blufor_crew_after_safestart", UTR_ThunderTeleportAction.ShouldShow("BLUFOR", COA_EGearRole.INDIRECT_LEAD, false, true), "BLUFOR INDIRECT_LEAD, open off, alive (safe start off)");
		Expect("thunder_shows_blufor_loader_both_ways", UTR_ThunderTeleportAction.ShouldShow("BLUFOR", COA_EGearRole.INDIRECT_LOADER, false, true), "BLUFOR INDIRECT_LOADER, open off, alive (quay pole and firebase pole use the same filter)");
		Expect("thunder_hidden_other_role_open_off", !UTR_ThunderTeleportAction.ShouldShow("BLUFOR", COA_EGearRole.RIFLEMAN, false, true), "BLUFOR RIFLEMAN, open off");
		Expect("thunder_shows_other_role_open_on", UTR_ThunderTeleportAction.ShouldShow("BLUFOR", COA_EGearRole.RIFLEMAN, true, true) && UTR_ThunderTeleportAction.ShouldShow("BLUFOR", COA_EGearRole.SQUAD_LEAD, true, true), "BLUFOR RIFLEMAN and SQUAD_LEAD, open on");
		Expect("thunder_hidden_opfor_open_off", !UTR_ThunderTeleportAction.ShouldShow("OPFOR", COA_EGearRole.INDIRECT_LOADER, false, true), "OPFOR INDIRECT_LOADER, open off");
		Expect("thunder_hidden_opfor_open_on", !UTR_ThunderTeleportAction.ShouldShow("OPFOR", COA_EGearRole.RIFLEMAN, true, true) && !UTR_ThunderTeleportAction.ShouldShow("OPFOR", COA_EGearRole.INDIRECT_GUNNER, true, true), "OPFOR RIFLEMAN and INDIRECT_GUNNER, open on");
		Expect("thunder_hidden_civ", !UTR_ThunderTeleportAction.ShouldShow("CIV", COA_EGearRole.INDIRECT_GUNNER, true, true), "CIV INDIRECT_GUNNER, open on");
		Expect("thunder_hidden_dead_crew", !UTR_ThunderTeleportAction.ShouldShow("BLUFOR", COA_EGearRole.INDIRECT_LEAD, false, false), "BLUFOR INDIRECT_LEAD, dead or spectating");
		Expect("thunder_hidden_dead_open_on", !UTR_ThunderTeleportAction.ShouldShow("BLUFOR", COA_EGearRole.RIFLEMAN, true, false), "BLUFOR RIFLEMAN, open on, dead or spectating");

		Expect("thunder_return_trip_firebase_pole", UTR_ThunderTeleportAction.IsReturnTrip("utr_thunder_pole_firebase", "utr_thunder_pole_firebase"), "firebase pole returns to the ship");
		Expect("thunder_outward_trip_quay_pole", !UTR_ThunderTeleportAction.IsReturnTrip("utr_thunder_pole_ship", "utr_thunder_pole_firebase") && !UTR_ThunderTeleportAction.IsReturnTrip("", "utr_thunder_pole_firebase") && !UTR_ThunderTeleportAction.IsReturnTrip("", ""),
			"quay pole, unnamed pole and empty setting go outward");

		Expect("thunder_blank_crf_action_hidden", UTR_ThunderTeleportAction.IsBlankAction("", "") && !UTR_ThunderTeleportAction.IsBlankAction("Spawn", "") && !UTR_ThunderTeleportAction.IsBlankAction("", "{0123456789ABCDEF}Gear/x.conf"),
			"no target and no gearscript hides the inherited CRF action; a real target or gearscript keeps it");
	}

	protected static const string AMMO_HE = "{F8DBCA67B4D42C14}Prefabs/Weapons/Ammo/Ammo_105x372/Ammo_105x372_HE_M1.et";
	protected static const string AMMO_WP = "{22DD5EDC83F1A3E2}Prefabs/Weapons/Ammo/Ammo_105x372/Ammo_105x372_WP_M60.et";
	protected static const string AMMO_ILLUM = "{633EDBC4A959030F}Prefabs/Weapons/Ammo/Ammo_105x372/Ammo_105x372_Illum_M314.et";

	//------------------------------------------------------------------------------------------------
	protected static array<ResourceName> AmmoPrefabs()
	{
		array<ResourceName> prefabs = {};
		prefabs.Insert(AMMO_HE);
		prefabs.Insert(AMMO_WP);
		prefabs.Insert(AMMO_ILLUM);
		return prefabs;
	}

	//------------------------------------------------------------------------------------------------
	//! Puts count items of a prefab into the crate model, named the way a spawned item reports itself (no GUID)
	protected static void AmmoPut(notnull array<ResourceName> crate, ResourceName prefab, int count)
	{
		string plain = UTR_ThunderAmmo.PrefabKey(prefab);
		for (int i = 0; i < count; i++)
			crate.Insert(plain);
	}

	//------------------------------------------------------------------------------------------------
	protected static void AmmoTake(notnull array<ResourceName> crate, ResourceName prefab, int count)
	{
		string wanted = UTR_ThunderAmmo.PrefabKey(prefab);
		for (int i = crate.Count() - 1; i >= 0 && count > 0; i--)
		{
			if (UTR_ThunderAmmo.PrefabKey(crate[i]) == wanted)
			{
				crate.RemoveOrdered(i);
				count--;
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	//! One top-up as the server does it: plan from what the crate holds, then add the planned rounds
	protected static void AmmoTopUp(notnull array<ResourceName> crate, notnull array<ResourceName> prefabs, notnull array<int> caps, notnull array<int> had, notnull array<int> toAdd)
	{
		UTR_ThunderAmmo.PlanTopUp(crate, prefabs, caps, had, toAdd);
		foreach (int i, ResourceName prefab : prefabs)
			AmmoPut(crate, prefab, toAdd[i]);
	}

	//------------------------------------------------------------------------------------------------
	//! "HE/smoke/illumination" counts in the crate model
	protected static string AmmoCounts(notnull array<ResourceName> crate, notnull array<ResourceName> prefabs)
	{
		string text;
		foreach (int i, ResourceName prefab : prefabs)
		{
			if (i > 0)
				text += "/";

			text += UTR_ThunderAmmo.CountPrefab(crate, prefab).ToString();
		}

		return text;
	}

	//------------------------------------------------------------------------------------------------
	//! Boat fuel: the spawner name list, the fill decision (new vehicle only) and the full-tank test
	protected static void CheckBoatFuel()
	{
		array<string> names = {};
		UTR_BoatFuel.BuildNames(names);
		Expect("boat_fuel_names_cover_every_spawner", names.Count() == 19 && names[0] == "utr_pbr_1" && names[5] == "utr_pbr_6" && names[6] == "utr_sampan_vc_1" && names[13] == "utr_sampan_vc_8" && names[14] == "utr_sampan_exfil_1" && names[18] == "utr_sampan_exfil_5",
			string.Format("%1 names, first %2, last %3", names.Count(), names[0], names[names.Count() - 1]));

		Expect("boat_fuel_fills_new_vehicle_once", UTR_BoatFuel.NeedsFill("", "12") && !UTR_BoatFuel.NeedsFill("12", "12") && UTR_BoatFuel.NeedsFill("12", "40") && !UTR_BoatFuel.NeedsFill("12", "") && !UTR_BoatFuel.NeedsFill("", ""),
			"a first vehicle and a respawned one (new id) are filled, the same one is not filled again, no vehicle means no fill");

		Expect("boat_fuel_full_tank_test", UTR_BoatFuel.IsFull(600, 600) && UTR_BoatFuel.IsFull(80, 80) && UTR_BoatFuel.IsFull(40, 40) && !UTR_BoatFuel.IsFull(450, 600) && !UTR_BoatFuel.IsFull(60, 80) && !UTR_BoatFuel.IsFull(30, 40) && !UTR_BoatFuel.IsFull(0, 0),
			"600, 80 and 40 unit tanks are full at capacity, not at their shipped levels");

		Expect("boat_fuel_log_percent", UTR_BoatFuel.Percent(450, 600) == 75 && UTR_BoatFuel.Percent(60, 80) == 75 && UTR_BoatFuel.Percent(30, 40) == 75 && UTR_BoatFuel.Percent(40, 40) == 100 && UTR_BoatFuel.Percent(600, 600) == 100 && UTR_BoatFuel.Percent(5, 0) == 0,
			"shipped tanks read 75 percent, full tanks read 100");
	}

	//------------------------------------------------------------------------------------------------
	//! THUNDER ammo crate: fill to the caps, top up to the caps, never above a cap, remove nothing
	protected static void CheckThunderAmmo()
	{
		array<ResourceName> prefabs = AmmoPrefabs();
		array<int> caps = {20, 30, 40};
		array<int> had = {};
		array<int> toAdd = {};
		array<ResourceName> crate = {};

		Expect("thunder_ammo_key_strips_guid", UTR_ThunderAmmo.PrefabKey(AMMO_HE) == "Prefabs/Weapons/Ammo/Ammo_105x372/Ammo_105x372_HE_M1.et" && UTR_ThunderAmmo.PrefabKey("Prefabs/x.et") == "Prefabs/x.et" && UTR_ThunderAmmo.PrefabKey("") == "",
			"a {GUID} prefix is dropped, a plain path and an empty name stay as they are");
		Expect("thunder_ammo_short_name", UTR_ThunderAmmo.ShortName(AMMO_WP) == "Ammo_105x372_WP_M60" && UTR_ThunderAmmo.ShortName(AMMO_ILLUM) == "Ammo_105x372_Illum_M314",
			"log name: " + UTR_ThunderAmmo.ShortName(AMMO_WP));
		Expect("thunder_ammo_rounds_to_add", UTR_ThunderAmmo.RoundsToAdd(0, 20) == 20 && UTR_ThunderAmmo.RoundsToAdd(7, 20) == 13 && UTR_ThunderAmmo.RoundsToAdd(20, 20) == 0 && UTR_ThunderAmmo.RoundsToAdd(25, 20) == 0 && UTR_ThunderAmmo.RoundsToAdd(3, 0) == 0,
			"0 of 20 adds 20, 7 adds 13, 20 and 25 add 0, cap 0 adds 0");

		// Round start: an empty crate is filled to the caps
		AmmoTopUp(crate, prefabs, caps, had, toAdd);
		Expect("thunder_ammo_fill_from_empty", had[0] == 0 && had[1] == 0 && had[2] == 0 && toAdd[0] == 20 && toAdd[1] == 30 && toAdd[2] == 40 && AmmoCounts(crate, prefabs) == "20/30/40" && crate.Count() == 90,
			string.Format("had 0/0/0, added %1/%2/%3, crate now %4 (%5 items)", toAdd[0], toAdd[1], toAdd[2], AmmoCounts(crate, prefabs), crate.Count()));

		// Cache falls, nothing taken: nothing added
		AmmoTopUp(crate, prefabs, caps, had, toAdd);
		Expect("thunder_ammo_topup_none_taken", toAdd[0] == 0 && toAdd[1] == 0 && toAdd[2] == 0 && had[0] == 20 && had[1] == 30 && had[2] == 40 && crate.Count() == 90,
			string.Format("had %1/%2/%3, added %4/%5/%6, crate stays %7 items", had[0], had[1], had[2], toAdd[0], toAdd[1], toAdd[2], crate.Count()));

		// Some taken: only the missing rounds come back
		AmmoTake(crate, AMMO_HE, 13);
		AmmoTake(crate, AMMO_ILLUM, 28);
		string before = AmmoCounts(crate, prefabs);
		AmmoTopUp(crate, prefabs, caps, had, toAdd);
		Expect("thunder_ammo_topup_some_taken", before == "7/30/12" && toAdd[0] == 13 && toAdd[1] == 0 && toAdd[2] == 28 && AmmoCounts(crate, prefabs) == "20/30/40",
			string.Format("had %1, added %2/%3/%4, crate now %5", before, toAdd[0], toAdd[1], toAdd[2], AmmoCounts(crate, prefabs)));

		// All taken
		AmmoTake(crate, AMMO_HE, 20);
		AmmoTake(crate, AMMO_WP, 30);
		AmmoTake(crate, AMMO_ILLUM, 40);
		before = AmmoCounts(crate, prefabs);
		AmmoTopUp(crate, prefabs, caps, had, toAdd);
		Expect("thunder_ammo_topup_all_taken", before == "0/0/0" && toAdd[0] == 20 && toAdd[1] == 30 && toAdd[2] == 40 && AmmoCounts(crate, prefabs) == "20/30/40",
			string.Format("had %1, added %2/%3/%4, crate now %5", before, toAdd[0], toAdd[1], toAdd[2], AmmoCounts(crate, prefabs)));

		// Rounds put back push a type above its cap: nothing added, nothing removed
		AmmoPut(crate, AMMO_HE, 5);
		AmmoPut(crate, AMMO_WP, 3);
		AmmoPut(crate, AMMO_ILLUM, 1);
		AmmoTopUp(crate, prefabs, caps, had, toAdd);
		Expect("thunder_ammo_above_cap_untouched", toAdd[0] == 0 && toAdd[1] == 0 && toAdd[2] == 0 && AmmoCounts(crate, prefabs) == "25/33/41" && crate.Count() == 99,
			string.Format("had %1/%2/%3, added %4/%5/%6, crate stays %7 (%8 items)", had[0], had[1], had[2], toAdd[0], toAdd[1], toAdd[2], AmmoCounts(crate, prefabs), crate.Count()));

		// One type above its cap does not pay for another type that is short
		AmmoTake(crate, AMMO_WP, 23);
		AmmoTopUp(crate, prefabs, caps, had, toAdd);
		Expect("thunder_ammo_types_are_independent", toAdd[0] == 0 && toAdd[1] == 20 && toAdd[2] == 0 && AmmoCounts(crate, prefabs) == "25/30/41",
			string.Format("HE 25 and illumination 41 above cap stay, smoke 10 gains %1 -> %2", toAdd[1], AmmoCounts(crate, prefabs)));

		// Other items in the crate are ignored and kept
		array<ResourceName> mixed = {};
		AmmoPut(mixed, "Prefabs/Items/Test/Other_Item.et", 5);
		AmmoPut(mixed, AMMO_HE, 4);
		AmmoTopUp(mixed, prefabs, caps, had, toAdd);
		Expect("thunder_ammo_other_items_ignored", UTR_ThunderAmmo.CountPrefab(mixed, "Prefabs/Items/Test/Other_Item.et") == 5 && AmmoCounts(mixed, prefabs) == "20/30/40" && mixed.Count() == 95,
			string.Format("5 other items kept, rounds now %1, %2 items", AmmoCounts(mixed, prefabs), mixed.Count()));

		// A plain path and a GUID path count as the same prefab
		array<ResourceName> guidItems = {};
		guidItems.Insert(AMMO_HE);
		guidItems.Insert("Prefabs/Weapons/Ammo/Ammo_105x372/Ammo_105x372_HE_M1.et");
		Expect("thunder_ammo_guid_and_path_match", UTR_ThunderAmmo.CountPrefab(guidItems, AMMO_HE) == 2 && UTR_ThunderAmmo.CountPrefab(guidItems, AMMO_WP) == 0,
			"both spellings of the HE round count");

		// A missing cap counts as 0: nothing is added for that type
		array<int> shortCaps = {20, 30};
		array<ResourceName> shortCrate = {};
		AmmoTopUp(shortCrate, prefabs, shortCaps, had, toAdd);
		Expect("thunder_ammo_missing_cap_adds_nothing", toAdd[2] == 0 && toAdd.Count() == 3 && AmmoCounts(shortCrate, prefabs) == "20/30/0",
			string.Format("caps 20/30 only, crate now %1", AmmoCounts(shortCrate, prefabs)));

		// An empty prefab list plans nothing
		array<ResourceName> noPrefabs = {};
		UTR_ThunderAmmo.PlanTopUp(crate, noPrefabs, caps, had, toAdd);
		Expect("thunder_ammo_empty_list_plans_nothing", had.IsEmpty() && toAdd.IsEmpty(), "no prefabs, no plan");

		// Four caches: one top-up per cache, the crew fires between them, no count ever goes above its cap
		array<ResourceName> run = {};
		AmmoTopUp(run, prefabs, caps, had, toAdd);
		int topUps = 0;
		bool neverAbove = true;
		int taken;
		int addedTotal;
		string trail = AmmoCounts(run, prefabs);
		for (int cache = 0; cache < 4; cache++)
		{
			int takeHe = 5 + cache * 4;
			int takeWp = cache * 3;
			int takeIllum = 10 + cache * 10;
			AmmoTake(run, AMMO_HE, takeHe);
			AmmoTake(run, AMMO_WP, takeWp);
			AmmoTake(run, AMMO_ILLUM, takeIllum);
			taken += takeHe + takeWp + takeIllum;

			AmmoTopUp(run, prefabs, caps, had, toAdd);
			topUps++;
			addedTotal += toAdd[0] + toAdd[1] + toAdd[2];
			foreach (int i, ResourceName prefab : prefabs)
			{
				if (UTR_ThunderAmmo.CountPrefab(run, prefab) > caps[i])
					neverAbove = false;
			}

			trail += " > " + AmmoCounts(run, prefabs);
		}

		// The "no inventory" warning prints once per crate name
		array<string> warnedCrates = {};
		Expect("thunder_ammo_warn_once_per_crate", UTR_ThunderAmmo.MarkWarned(warnedCrates, "crate_a") && !UTR_ThunderAmmo.MarkWarned(warnedCrates, "crate_a") && UTR_ThunderAmmo.MarkWarned(warnedCrates, "crate_b") && !UTR_ThunderAmmo.MarkWarned(warnedCrates, "crate_b") && warnedCrates.Count() == 2, "first sighting true, repeat false, per name");

		Expect("thunder_ammo_four_caches", topUps == 4 && neverAbove && addedTotal == taken && AmmoCounts(run, prefabs) == "20/30/40",
			string.Format("%1 top-ups, %2 rounds taken, %3 added, never above caps: %4, counts %5", topUps, taken, addedTotal, neverAbove, trail));
	}

	//------------------------------------------------------------------------------------------------
	protected static CRF_UpTheRiverRespawnCrate MakeRespawnEntry(string crateName, string wavePoint, notnull array<ResourceName> prefabs, notnull array<int> counts)
	{
		CRF_UpTheRiverRespawnCrate entry = new CRF_UpTheRiverRespawnCrate();
		entry.m_sCrateName = crateName;
		entry.m_sWavePointName = wavePoint;
		entry.m_aPrefabs = new array<ResourceName>();
		entry.m_aPrefabs.Copy(prefabs);
		entry.m_aCounts = new array<int>();
		entry.m_aCounts.Copy(counts);
		return entry;
	}

	//------------------------------------------------------------------------------------------------
	//! One top-up of a respawn crate as the server does it: plan from what the crate holds, then add the planned items
	protected static void RespawnTopUp(notnull CRF_UpTheRiverRespawnCrate entry, notnull array<ResourceName> crate, notnull array<int> had, notnull array<int> toAdd)
	{
		UTR_RespawnCrates.PlanCrate(entry, crate, had, toAdd);
		foreach (int i, ResourceName prefab : entry.m_aPrefabs)
			AmmoPut(crate, prefab, toAdd[i]);
	}

	//------------------------------------------------------------------------------------------------
	//! Respawn gear crates: fill, top up after none, some and all taken, extras kept, part-used magazines, wave point matching
	protected static void CheckRespawnCrates()
	{
		string rifle = "{0123456789ABCDEF}Prefabs/Weapons/Rifles/Test/Rifle_A.et";
		string mag = "{0123456789ABCDE0}Prefabs/Weapons/Magazines/Test/Mag_A.et";
		string nade = "{0123456789ABCDE1}Prefabs/Weapons/Grenades/Test/Nade_A.et";
		array<ResourceName> prefabs = {rifle, mag, nade};
		array<int> counts = {4, 30, 8};
		CRF_UpTheRiverRespawnCrate entry = MakeRespawnEntry("utr_resp_crate_test", "utr_wave_test", prefabs, counts);
		array<int> had = {};
		array<int> toAdd = {};
		array<ResourceName> crate = {};

		// Round start: an empty crate is filled to the list
		RespawnTopUp(entry, crate, had, toAdd);
		Expect("respawn_crate_fill_from_empty", had[0] == 0 && had[1] == 0 && had[2] == 0 && toAdd[0] == 4 && toAdd[1] == 30 && toAdd[2] == 8 && AmmoCounts(crate, prefabs) == "4/30/8" && crate.Count() == 42,
			string.Format("added %1/%2/%3, crate now %4 (%5 items)", toAdd[0], toAdd[1], toAdd[2], AmmoCounts(crate, prefabs), crate.Count()));

		// Wave called, nothing taken: nothing added
		RespawnTopUp(entry, crate, had, toAdd);
		Expect("respawn_crate_topup_none_taken", toAdd[0] == 0 && toAdd[1] == 0 && toAdd[2] == 0 && crate.Count() == 42,
			string.Format("had %1/%2/%3, added %4/%5/%6, crate stays %7 items", had[0], had[1], had[2], toAdd[0], toAdd[1], toAdd[2], crate.Count()));

		// Some taken: only the missing items come back
		AmmoTake(crate, rifle, 3);
		AmmoTake(crate, mag, 12);
		string before = AmmoCounts(crate, prefabs);
		RespawnTopUp(entry, crate, had, toAdd);
		Expect("respawn_crate_topup_some_taken", before == "1/18/8" && toAdd[0] == 3 && toAdd[1] == 12 && toAdd[2] == 0 && AmmoCounts(crate, prefabs) == "4/30/8",
			string.Format("had %1, added %2/%3/%4, crate now %5", before, toAdd[0], toAdd[1], toAdd[2], AmmoCounts(crate, prefabs)));

		// All taken
		AmmoTake(crate, rifle, 4);
		AmmoTake(crate, mag, 30);
		AmmoTake(crate, nade, 8);
		before = AmmoCounts(crate, prefabs);
		RespawnTopUp(entry, crate, had, toAdd);
		Expect("respawn_crate_topup_all_taken", before == "0/0/0" && toAdd[0] == 4 && toAdd[1] == 30 && toAdd[2] == 8 && AmmoCounts(crate, prefabs) == "4/30/8",
			string.Format("had %1, added %2/%3/%4, crate now %5", before, toAdd[0], toAdd[1], toAdd[2], AmmoCounts(crate, prefabs)));

		// Items players put in are kept and count; a type above its list number gets nothing and loses nothing
		array<ResourceName> mixed = {};
		AmmoPut(mixed, "Prefabs/Items/Test/Other_Item.et", 5);
		AmmoPut(mixed, rifle, 6);
		AmmoPut(mixed, mag, 10);
		RespawnTopUp(entry, mixed, had, toAdd);
		Expect("respawn_crate_extra_items_kept", UTR_ThunderAmmo.CountPrefab(mixed, "Prefabs/Items/Test/Other_Item.et") == 5 && toAdd[0] == 0 && toAdd[1] == 20 && toAdd[2] == 8 && AmmoCounts(mixed, prefabs) == "6/30/8" && mixed.Count() == 49,
			string.Format("5 other items kept, 6 rifles stay (list 4), magazines and grenades filled: %1, %2 items", AmmoCounts(mixed, prefabs), mixed.Count()));

		// A part-used magazine is still one root item of its prefab: it counts, nothing extra is added for it
		array<ResourceName> partUsed = {};
		AmmoPut(partUsed, rifle, 4);
		AmmoPut(partUsed, nade, 8);
		AmmoPut(partUsed, mag, 29);
		partUsed.Insert("Prefabs/Weapons/Magazines/Test/Mag_A.et");
		RespawnTopUp(entry, partUsed, had, toAdd);
		Expect("respawn_crate_part_used_magazine_counts", had[1] == 30 && toAdd[1] == 0 && partUsed.Count() == 42,
			string.Format("29 full plus 1 part-used = %1 magazines, added %2, crate stays %3 items", had[1], toAdd[1], partUsed.Count()));

		// A missing count counts as 1
		array<int> shortCounts = {4};
		CRF_UpTheRiverRespawnCrate shortEntry = MakeRespawnEntry("utr_resp_crate_short", "utr_wave_test", prefabs, shortCounts);
		array<int> resolved = {};
		UTR_RespawnCrates.ResolveCounts(shortEntry, resolved);
		Expect("respawn_crate_missing_count_is_one", resolved.Count() == 3 && resolved[0] == 4 && resolved[1] == 1 && resolved[2] == 1,
			string.Format("counts 4 only -> %1/%2/%3", resolved[0], resolved[1], resolved[2]));

		// Wave point matching: a wave tops up only the crates that belong to its point
		Expect("respawn_wave_match_rules", UTR_RespawnCrates.WaveMatches("utr_wave_vc_main", "utr_wave_vc_main") && !UTR_RespawnCrates.WaveMatches("utr_wave_vc_main", "utr_wave_vc_prison") && !UTR_RespawnCrates.WaveMatches("utr_wave_vc_main", "") && !UTR_RespawnCrates.WaveMatches("", "") && !UTR_RespawnCrates.WaveMatches("utr_wave_vc_main", "UTR_WAVE_VC_MAIN"),
			"same name matches; other name, empty wave name, empty crate point and a different case do not");

		array<ref CRF_UpTheRiverRespawnCrate> entries = {};
		entries.Insert(MakeRespawnEntry("utr_resp_crate_us_tents_1", "utr_wave_blufor_tents", prefabs, counts));
		entries.Insert(MakeRespawnEntry("utr_resp_crate_vc_main", "utr_wave_vc_main", prefabs, counts));
		entries.Insert(MakeRespawnEntry("utr_resp_crate_vc_prison", "utr_wave_vc_prison", prefabs, counts));
		entries.Insert(MakeRespawnEntry("utr_resp_crate_us_tents_2", "utr_wave_blufor_tents", prefabs, counts));

		array<string> waves = {"utr_wave_blufor_tents", "utr_wave_vc_main", "utr_wave_vc_prison", "utr_wave_nowhere", ""};
		array<string> expected = {"utr_resp_crate_us_tents_1,utr_resp_crate_us_tents_2", "utr_resp_crate_vc_main", "utr_resp_crate_vc_prison", "", ""};
		bool allMatch = true;
		string trail;
		foreach (int w, string wave : waves)
		{
			string hit = "";
			foreach (CRF_UpTheRiverRespawnCrate matchEntry : entries)
			{
				if (!UTR_RespawnCrates.WaveMatches(matchEntry.m_sWavePointName, wave))
					continue;

				if (!hit.IsEmpty())
					hit += ",";

				hit += matchEntry.m_sCrateName;
			}

			if (hit != expected[w])
				allMatch = false;

			trail += string.Format("[%1 -> %2]", wave, hit);
		}

		Expect("respawn_wave_selects_matching_crates", allMatch, trail);

		// A wave at the VC main point refills the VC main crate only; the others stay as the players left them
		array<ref CRF_UpTheRiverRespawnTestCrate> models = {};
		foreach (int k, CRF_UpTheRiverRespawnCrate fillEntry : entries)
		{
			models.Insert(new CRF_UpTheRiverRespawnTestCrate());
			RespawnTopUp(fillEntry, models[k].m_aItems, had, toAdd);
			AmmoTake(models[k].m_aItems, rifle, 2);
			AmmoTake(models[k].m_aItems, nade, 5);
		}

		foreach (int j, CRF_UpTheRiverRespawnCrate waveEntry : entries)
		{
			if (UTR_RespawnCrates.WaveMatches(waveEntry.m_sWavePointName, "utr_wave_vc_main"))
				RespawnTopUp(waveEntry, models[j].m_aItems, had, toAdd);
		}

		string states;
		foreach (int q, CRF_UpTheRiverRespawnTestCrate model : models)
		{
			if (q > 0)
				states += " ";

			states += AmmoCounts(model.m_aItems, prefabs);
		}

		Expect("respawn_wave_tops_up_only_its_crate", states == "2/30/3 4/30/8 2/30/3 2/30/3",
			"tents_1, vc_main, vc_prison, tents_2 after a wave at the VC main point: " + states);

		// A list that repeats a prefab is caught; the lists above have none
		array<ResourceName> twice = {rifle, mag, rifle};
		Expect("respawn_crate_duplicate_prefab_caught", UTR_RespawnCrates.HasDuplicatePrefab(twice) && !UTR_RespawnCrates.HasDuplicatePrefab(prefabs) && !UTR_RespawnCrates.HasDuplicatePrefab(new array<ResourceName>()),
			"rifle listed twice is a duplicate; the three-prefab list and an empty list are not");

		// A crate with no list plans nothing
		CRF_UpTheRiverRespawnCrate emptyEntry = new CRF_UpTheRiverRespawnCrate();
		UTR_RespawnCrates.PlanCrate(emptyEntry, crate, had, toAdd);
		Expect("respawn_crate_no_list_plans_nothing", had.IsEmpty() && toAdd.IsEmpty(), "no prefabs, no plan");
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckPrisonCrate()
	{
		array<ResourceName> prefabs = {
			"{41AD4E19A9BDBDCE}Prefabs/Weapons/Rifles/AK47/BC_Rifle_AK47.et",
			"{067C721F30C8CB92}Prefabs/Weapons/Rifles/Type 56/BC_Rifle_Type56.et",
			"{D66B57C62D7D503C}Prefabs/Weapons/Magazines/AK/BC_Magazine_762x39_AK_30rnd_Last_5Tracer.et",
			"{B452629074C5A1C5}Prefabs/Weapons/Rifles/SKS/SKS.et",
			"{6ADC466FE3F54B64}Prefabs/Weapons/Magazines/SKS mag.et",
			"{6AA1C567A2F7F8CE}Prefabs/Weapons/Rifles/PPSh41/BC_SMG_PPSh41.et",
			"{4198718E0E2A3A83}Prefabs/Weapons/Magazines/PPSh41/BC_Magazine_762x25_PPSh41_71rnd_Drum.et"
		};
		array<int> counts = {10, 10, 80, 5, 20, 5, 20};
		CRF_UpTheRiverCrateStock stock = new CRF_UpTheRiverCrateStock();
		stock.m_sCrateName = "utr_prison_crate";
		stock.m_aPrefabs = prefabs;
		stock.m_aCounts = counts;
		CRF_UpTheRiverRespawnCrate unflagged = new CRF_UpTheRiverRespawnCrate();
		bool defaultOff = !UTR_RespawnCrates.TopsUpWhenPrisonOpens(stock);
		stock.m_bTopUpWhenPrisonOpens = true;
		Expect("prison_crate_selects_flagged_stock", defaultOff && UTR_RespawnCrates.TopsUpWhenPrisonOpens(stock) && !UTR_RespawnCrates.TopsUpWhenPrisonOpens(unflagged) && !UTR_RespawnCrates.TopsUpWhenPrisonOpens(null),
			"only flagged stock is selected; unflagged stock and null are skipped");

		array<ResourceName> crate = {};
		array<int> had = {};
		array<int> toAdd = {};
		foreach (int i, ResourceName prefab : prefabs)
			AmmoPut(crate, prefab, counts[i]);

		Expect("prison_crate_stock_list", prefabs.Count() == 7 && counts.Count() == 7 && !UTR_RespawnCrates.HasDuplicatePrefab(prefabs) && crate.Count() == 150,
			string.Format("%1 listed prefabs, %2 items", prefabs.Count(), crate.Count()));

		UTR_RespawnCrates.PlanCrate(stock, crate, had, toAdd);
		bool full = toAdd.Count() == 7;
		foreach (int count : toAdd)
			full = full && count == 0;

		Expect("prison_crate_full_adds_nothing", full && crate.Count() == 150, "all seven deficits are zero");

		array<int> missing = {1, 2, 6, 3, 5, 4, 7};
		foreach (int i, ResourceName prefab : prefabs)
			AmmoTake(crate, prefab, missing[i]);

		UTR_RespawnCrates.PlanCrate(stock, crate, had, toAdd);
		bool partial = toAdd.Count() == 7;
		foreach (int i, int deficit : missing)
		{
			partial = partial && toAdd[i] == deficit;
			if (toAdd.IsIndexValid(i))
				AmmoPut(crate, prefabs[i], toAdd[i]);
		}

		Expect("prison_crate_partial_adds_exact_deficits", partial && AmmoCounts(crate, prefabs) == "10/10/80/5/20/5/20",
			"deficits 1/2/6/3/5/4/7; stock after refill " + AmmoCounts(crate, prefabs));

		ResourceName other = "Prefabs/Items/Test/Other_Item.et";
		AmmoPut(crate, prefabs[0], 3);
		AmmoPut(crate, other, 2);
		UTR_RespawnCrates.PlanCrate(stock, crate, had, toAdd);
		bool overstock = toAdd.Count() == 7;
		foreach (int count : toAdd)
			overstock = overstock && count == 0;

		Expect("prison_crate_overstock_and_unrelated_kept", overstock && AmmoCounts(crate, prefabs) == "13/10/80/5/20/5/20" && UTR_ThunderAmmo.CountPrefab(crate, other) == 2 && crate.Count() == 155,
			"no additions; all 150 listed items, 3 extra rifles and 2 unrelated items stay");
	}

	//------------------------------------------------------------------------------------------------
	//! Adds the named entities of one tunnel site to a test name table. Landing spot k sits at
	//! x = n * 100 + k, so the order of a site's spots can be read back from the positions.
	protected static void AddTunnelSite(notnull UTR_TunnelTestSpots spots, int site, bool withObject, int landings, bool withExit)
	{
		if (withObject)
			spots.Add(UTR_TunnelRules.ObjectName(site), Vector(site * 100, 0, 0), 0);

		for (int landing = 1; landing <= landings; landing++)
		{
			spots.Add(UTR_TunnelRules.LandingName(site, landing), Vector(site * 100 + landing, 0, 0), landing * 10);
		}

		if (withExit)
			spots.Add(UTR_TunnelRules.ExitName(site, 1), Vector(site * 100 + 50, 0, 0), 90);
	}

	//------------------------------------------------------------------------------------------------
	protected static UTR_TunnelNetwork BuildTunnelTestNetwork(notnull UTR_TunnelTestSpots spots)
	{
		UTR_TunnelNetwork network = new UTR_TunnelNetwork();
		UTR_TunnelNetwork.Build(spots, network);
		return network;
	}

	//------------------------------------------------------------------------------------------------
	protected static string IntsToString(notnull array<int> values)
	{
		string text;
		foreach (int i, int value : values)
		{
			if (i > 0)
				text += ",";
			text += value.ToString();
		}

		return text;
	}

	//------------------------------------------------------------------------------------------------
	protected static array<bool> FirstBlocked(int spotCount, int blockedCount)
	{
		array<bool> blocked = {};
		for (int i = 0; i < spotCount; i++)
		{
			blocked.Insert(i < blockedCount);
		}

		return blocked;
	}

	//------------------------------------------------------------------------------------------------
	protected static void ExpectDestinations(string name, notnull UTR_TunnelNetwork network, int ownerSite, string expected)
	{
		string actual = IntsToString(UTR_TunnelRules.GetDestinations(network, ownerSite));
		Expect(name, actual == expected, string.Format("owner=%1 destinations=[%2] expected=[%3]", ownerSite, actual, expected));
	}

	//------------------------------------------------------------------------------------------------
	//! VC tunnel teleport: gating, destination lists, landing fallback, fall guard, names
	protected static void CheckTunnelTeleport()
	{
		CheckTunnelGating();
		CheckTunnelDestinations();
		CheckTunnelFallback();
		CheckTunnelRescue();
		CheckTunnelNetworkRead();
		CheckTunnelLabels();
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckTunnelGating()
	{
		Expect("tunnel_act_opfor_live", UTR_TunnelRules.ShouldShow("OPFOR", "OPFOR", true), "OPFOR defender, round live");
		Expect("tunnel_act_hidden_safestart", !UTR_TunnelRules.ShouldShow("OPFOR", "OPFOR", false), "OPFOR defender, safe start on");
		Expect("tunnel_act_hidden_blufor", !UTR_TunnelRules.ShouldShow("BLUFOR", "OPFOR", true), "BLUFOR, round live");
		Expect("tunnel_act_hidden_prisoner", !UTR_TunnelRules.ShouldShow("CIV", "OPFOR", true), "CIV prisoner, round live");
		Expect("tunnel_act_hidden_no_character", !UTR_TunnelRules.ShouldShow("", "OPFOR", true), "no faction, round live");
		Expect("tunnel_act_hidden_unset_side", !UTR_TunnelRules.ShouldShow("", "", true), "defending side not set");
		Expect("tunnel_act_follows_defending_side", UTR_TunnelRules.ShouldShow("BLUFOR", "BLUFOR", true) && !UTR_TunnelRules.ShouldShow("OPFOR", "BLUFOR", true), "the side comes from the defending side, not a fixed key");

		Expect("tunnel_owner_site_1", UTR_TunnelRules.SiteOfObject("utr_tun_1") == 1, "utr_tun_1");
		Expect("tunnel_owner_site_6", UTR_TunnelRules.SiteOfObject("utr_tun_6") == 6, "utr_tun_6");
		Expect("tunnel_owner_site_5_b", UTR_TunnelRules.SiteOfObject("utr_tun_5_b") == 5, "second Cache B object");
		Expect("tunnel_owner_out_of_bounds", UTR_TunnelRules.SiteOfObject("utr_tun_10") == -1, "site 10 is outside the network");
		Expect("tunnel_owner_b_out_of_bounds", UTR_TunnelRules.SiteOfObject("utr_tun_10_b") == -1, "site 10 is outside the network");
		Expect("tunnel_owner_bad_suffix", UTR_TunnelRules.SiteOfObject("utr_tun_5_c") == -1, "only the _b suffix identifies a second object");
		Expect("tunnel_owner_site_not_object", UTR_TunnelRules.SiteOfObject("utr_tun_3_land_1") == -1 && UTR_TunnelRules.SiteOfObject("utr_tun_11") == -1 && UTR_TunnelRules.SiteOfObject("utr_tun_") == -1 && UTR_TunnelRules.SiteOfObject("") == -1,
			"a landing spot, site 11, a bare prefix and an empty name are not objects");
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckTunnelDestinations()
	{
		// Two sites, both with an object
		UTR_TunnelTestSpots two = new UTR_TunnelTestSpots();
		AddTunnelSite(two, 1, true, 5, true);
		AddTunnelSite(two, 2, true, 3, true);
		UTR_TunnelNetwork twoNetwork = BuildTunnelTestNetwork(two);
		ExpectDestinations("tunnel_dest_2sites_from_1", twoNetwork, 1, "2");
		ExpectDestinations("tunnel_dest_2sites_from_2", twoNetwork, 2, "1");
		Expect("tunnel_dest_2sites_slot_2_unused", UTR_TunnelRules.GetSlotDestination(twoNetwork, 1, 1) == 2 && UTR_TunnelRules.GetSlotDestination(twoNetwork, 1, 2) == -1, "slot 1 goes to site 2, slot 2 is hidden");

		// The mission's shape: three objects, S1 and S3 are landing only
		UTR_TunnelTestSpots five = new UTR_TunnelTestSpots();
		AddTunnelSite(five, 1, true, 5, true);
		AddTunnelSite(five, 2, true, 5, true);
		AddTunnelSite(five, 3, true, 5, true);
		AddTunnelSite(five, 4, false, 5, true);
		AddTunnelSite(five, 5, false, 4, true);
		UTR_TunnelNetwork fiveNetwork = BuildTunnelTestNetwork(five);
		ExpectDestinations("tunnel_dest_5sites_from_1", fiveNetwork, 1, "2,3,4,5");
		ExpectDestinations("tunnel_dest_5sites_from_2", fiveNetwork, 2, "1,3,4,5");
		ExpectDestinations("tunnel_dest_5sites_from_3", fiveNetwork, 3, "1,2,4,5");
		ExpectDestinations("tunnel_dest_destination_only_4_offers_nothing", fiveNetwork, 4, "");
		ExpectDestinations("tunnel_dest_destination_only_5_offers_nothing", fiveNetwork, 5, "");
		Expect("tunnel_dest_slots_from_1", UTR_TunnelRules.GetSlotDestination(fiveNetwork, 1, 1) == 2 && UTR_TunnelRules.GetSlotDestination(fiveNetwork, 1, 3) == 4 && UTR_TunnelRules.GetSlotDestination(fiveNetwork, 1, 4) == 5 && UTR_TunnelRules.GetSlotDestination(fiveNetwork, 1, 5) == -1,
			"slot k goes to the k-th other site; slot 5 hidden");
		Expect("tunnel_dest_slots_from_3", UTR_TunnelRules.GetSlotDestination(fiveNetwork, 3, 1) == 1 && UTR_TunnelRules.GetSlotDestination(fiveNetwork, 3, 2) == 2 && UTR_TunnelRules.GetSlotDestination(fiveNetwork, 3, 3) == 4,
			"the owner's own site is skipped");

		// Six sites, every one with an object: five slots are all used
		UTR_TunnelTestSpots six = new UTR_TunnelTestSpots();
		for (int site = 1; site <= 6; site++)
		{
			AddTunnelSite(six, site, true, 1 + site % 5, true);
		}

		UTR_TunnelNetwork sixNetwork = BuildTunnelTestNetwork(six);
		ExpectDestinations("tunnel_dest_6sites_from_1", sixNetwork, 1, "2,3,4,5,6");
		ExpectDestinations("tunnel_dest_6sites_from_4", sixNetwork, 4, "1,2,3,5,6");
		ExpectDestinations("tunnel_dest_6sites_from_6", sixNetwork, 6, "1,2,3,4,5");
		Expect("tunnel_dest_6sites_slot_5_used", UTR_TunnelRules.GetSlotDestination(sixNetwork, 6, 5) == 5 && UTR_TunnelRules.GetSlotDestination(sixNetwork, 1, 5) == 6, "slot 5 is used when 6 sites exist");

		// A site with an object but no landing spot is not offered
		UTR_TunnelTestSpots objectOnly = new UTR_TunnelTestSpots();
		AddTunnelSite(objectOnly, 1, true, 2, false);
		AddTunnelSite(objectOnly, 2, true, 0, false);
		AddTunnelSite(objectOnly, 3, true, 1, false);
		UTR_TunnelNetwork objectOnlyNetwork = BuildTunnelTestNetwork(objectOnly);
		ExpectDestinations("tunnel_dest_object_without_landing_not_offered", objectOnlyNetwork, 1, "3");
		ExpectDestinations("tunnel_dest_object_without_landing_still_offers", objectOnlyNetwork, 2, "1,3");

		// Nothing placed
		UTR_TunnelNetwork emptyNetwork = BuildTunnelTestNetwork(new UTR_TunnelTestSpots());
		ExpectDestinations("tunnel_dest_empty_world", emptyNetwork, 1, "");
		Expect("tunnel_dest_empty_world_no_sites", emptyNetwork.m_aSites.IsEmpty() && emptyNetwork.m_aMissingNames.IsEmpty(), "no sites, no warning");
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckTunnelFallback()
	{
		// Landing order with 0 to N spots blocked, for sites that have 1, 4 and 5 spots
		array<int> spotCounts = {1, 4, 5};
		foreach (int spotCount : spotCounts)
		{
			for (int blockedCount = 0; blockedCount <= spotCount; blockedCount++)
			{
				int expected = -1;
				if (blockedCount < spotCount)
					expected = blockedCount;

				int first = UTR_TunnelRules.FirstFree(FirstBlocked(spotCount, blockedCount));
				Expect(string.Format("tunnel_fallback_%1spots_%2blocked", spotCount, blockedCount), first == expected, string.Format("spots=%1 blocked=%2 first free=%3 expected=%4", spotCount, blockedCount, first, expected));
			}
		}

		array<bool> scattered = {true, false, true, false, true};
		Expect("tunnel_fallback_skips_blocked_in_between", UTR_TunnelRules.FirstFree(scattered) == 1, "blocked 1, 3 and 5: spot 2 is the first free");

		// A character standing on a spot
		vector spot = Vector(100, 10, 100);
		Expect("tunnel_block_same_spot", UTR_TunnelRules.IsBlocking(spot, spot), "standing on the spot");
		Expect("tunnel_block_half_metre_away", UTR_TunnelRules.IsBlocking(spot, Vector(100.5, 10, 100)), "0.5 m away blocks");
		Expect("tunnel_block_free_beyond_radius", !UTR_TunnelRules.IsBlocking(spot, Vector(100.7, 10, 100)), "0.7 m away is free");
		Expect("tunnel_block_other_floor_above", !UTR_TunnelRules.IsBlocking(spot, Vector(100, 12, 100)), "2 m above is another floor");
		Expect("tunnel_block_other_floor_below", !UTR_TunnelRules.IsBlocking(spot, Vector(100, 9.4, 100)), "0.6 m below is another floor");
		Expect("tunnel_block_standing_body_height", UTR_TunnelRules.IsBlocking(spot, Vector(100, 11, 100)), "1 m above still overlaps the body");
	}

	//------------------------------------------------------------------------------------------------
	protected static void ExpectRescue(string name, int spotCount, int current, array<bool> blocked, int rescuesDone, int expected)
	{
		int actual = UTR_TunnelRules.ChooseRescue(spotCount, current, blocked, rescuesDone);
		Expect(name, actual == expected, string.Format("spots=%1 current=%2 rescues=%3 chose=%4 expected=%5", spotCount, current, rescuesDone, actual, expected));
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckTunnelRescue()
	{
		Expect("tunnel_guard_fell_below", UTR_TunnelRules.NeedsRescue(10, 8.4, false, false), "1.6 m below the spot");
		Expect("tunnel_guard_within_tolerance", !UTR_TunnelRules.NeedsRescue(10, 8.5, false, false), "exactly 1.5 m below is allowed");
		Expect("tunnel_guard_standing_ok", !UTR_TunnelRules.NeedsRescue(10, 10.02, false, false), "on the spot");
		Expect("tunnel_guard_above_ok", !UTR_TunnelRules.NeedsRescue(10, 13, false, false), "above the spot is not a fall through");
		Expect("tunnel_guard_still_falling", UTR_TunnelRules.NeedsRescue(10, 10, true, false), "still falling at the spot's height");
		Expect("tunnel_guard_on_another_character", UTR_TunnelRules.NeedsRescue(10, 10, false, true), "sharing the spot with another character at the arrival check");
		Expect("tunnel_shared_rebuild_first_use", UTR_TunnelRules.NeedsRebuild(false, false), "nothing built yet");
		Expect("tunnel_shared_rebuild_same_world_keeps", !UTR_TunnelRules.NeedsRebuild(true, true), "built for this world");
		Expect("tunnel_shared_rebuild_world_changed", UTR_TunnelRules.NeedsRebuild(true, false), "built for another world");
		Expect("tunnel_guard_timing", UTR_TunnelRules.GUARD_STAGE_1_MS == 1500, "checks once at 1.5 s");

		array<bool> none = {false, false, false, false, false};
		array<bool> secondBlocked = {false, true, false, false, false};
		array<bool> allOthersBlocked = {false, true, true, true, true};
		array<bool> single = {false};

		ExpectRescue("tunnel_rescue_next_spot", 5, 0, none, 0, 1);
		ExpectRescue("tunnel_rescue_wraps_round", 5, 4, none, 0, 0);
		ExpectRescue("tunnel_rescue_skips_blocked_spot", 5, 0, secondBlocked, 0, 2);
		ExpectRescue("tunnel_rescue_no_free_spot_goes_to_exit", 5, 0, allOthersBlocked, 0, UTR_TunnelRules.RESCUE_EXIT);
		ExpectRescue("tunnel_rescue_second_rescue_goes_to_exit", 5, 1, none, 1, UTR_TunnelRules.RESCUE_EXIT);
		ExpectRescue("tunnel_rescue_single_spot_goes_to_exit", 1, 0, single, 0, UTR_TunnelRules.RESCUE_EXIT);
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckTunnelNetworkRead()
	{
		// Spots are read in order with their heading, and the exit is read
		UTR_TunnelTestSpots full = new UTR_TunnelTestSpots();
		AddTunnelSite(full, 2, true, 5, true);
		UTR_TunnelNetwork fullNetwork = BuildTunnelTestNetwork(full);
		UTR_TunnelSite site = fullNetwork.FindSite(2);
		bool inOrder = site && site.m_iNamedLandings == 5;
		if (inOrder)
		{
			for (int i = 0; i < 5; i++)
			{
				if (!float.AlmostEqual(site.m_aLandings[i][0], 201 + i) || !float.AlmostEqual(site.m_aLandingYaws[i], (i + 1) * 10))
					inOrder = false;
			}
		}

		Expect("tunnel_read_spots_in_order", inOrder, "5 spots with their headings, in order");
		Expect("tunnel_read_exit_and_object", site && site.m_bHasObject && site.m_bHasExit && float.AlmostEqual(site.m_vExit[0], 250) && float.AlmostEqual(site.m_fExitYaw, 90), "object and _exit_1 read");
		Expect("tunnel_read_complete_site_no_warning", fullNetwork.m_aMissingNames.IsEmpty(), "complete site gives no warning");

		UTR_TunnelTestSpots cacheA = new UTR_TunnelTestSpots();
		AddTunnelSite(cacheA, 4, true, 15, true);
		UTR_TunnelNetwork cacheNetwork = BuildTunnelTestNetwork(cacheA);
		UTR_TunnelSite cacheSite = cacheNetwork.FindSite(4);
		Expect("tunnel_read_fifteenth_landing", cacheSite && cacheSite.m_iNamedLandings == 15 && float.AlmostEqual(cacheSite.m_aLandings[14][0], 415), "Cache A reads landing 15 in order");

		// A missing _land_1: that site is not a destination, the others still work, one name is reported
		UTR_TunnelTestSpots noFirst = new UTR_TunnelTestSpots();
		AddTunnelSite(noFirst, 1, true, 3, true);
		noFirst.Add(UTR_TunnelRules.ObjectName(2), Vector(200, 0, 0), 0);
		noFirst.Add(UTR_TunnelRules.LandingName(2, 2), Vector(202, 0, 0), 0);
		AddTunnelSite(noFirst, 3, true, 2, true);
		UTR_TunnelNetwork noFirstNetwork = BuildTunnelTestNetwork(noFirst);
		ExpectDestinations("tunnel_missing_land_1_not_offered", noFirstNetwork, 1, "3");
		ExpectDestinations("tunnel_missing_land_1_others_still_work", noFirstNetwork, 3, "1");
		Expect("tunnel_missing_land_1_reported", noFirstNetwork.m_aMissingNames.Count() == 1 && noFirstNetwork.m_aMissingNames[0] == "utr_tun_2_land_1", string.Format("reported %1 name(s)", noFirstNetwork.m_aMissingNames.Count()));

		// A hole inside the numbering: the spots that exist are used, the hole is reported
		UTR_TunnelTestSpots hole = new UTR_TunnelTestSpots();
		hole.Add(UTR_TunnelRules.LandingName(1, 1), Vector(101, 0, 0), 0);
		hole.Add(UTR_TunnelRules.LandingName(1, 2), Vector(102, 0, 0), 0);
		hole.Add(UTR_TunnelRules.LandingName(1, 4), Vector(104, 0, 0), 0);
		UTR_TunnelNetwork holeNetwork = BuildTunnelTestNetwork(hole);
		UTR_TunnelSite holeSite = holeNetwork.FindSite(1);
		Expect("tunnel_missing_hole_spots_used", holeSite && holeSite.m_aLandings.Count() == 3 && float.AlmostEqual(holeSite.m_aLandings[2][0], 104), "spots 1, 2 and 4 are used");
		Expect("tunnel_missing_hole_reported", holeNetwork.m_aMissingNames.Count() == 1 && holeNetwork.m_aMissingNames[0] == "utr_tun_1_land_3", string.Format("reported %1 name(s)", holeNetwork.m_aMissingNames.Count()));

		// Spots after the last one are not holes
		UTR_TunnelTestSpots four = new UTR_TunnelTestSpots();
		AddTunnelSite(four, 5, false, 4, false);
		UTR_TunnelNetwork fourNetwork = BuildTunnelTestNetwork(four);
		Expect("tunnel_missing_none_after_last_spot", fourNetwork.m_aMissingNames.IsEmpty() && fourNetwork.FindSite(5) && fourNetwork.FindSite(5).IsDestination(), "a site with 4 of 5 spots is complete");
		Expect("tunnel_missing_absent_site_ignored", fourNetwork.FindSite(1) == null && fourNetwork.FindSite(6) == null, "sites that were not placed do not exist");
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckTunnelLabels()
	{
		Expect("tunnel_label_defaults", UTR_TunnelRules.GetLabel(1, null) == "HQ bunker" && UTR_TunnelRules.GetLabel(2, null) == "Prison camp" && UTR_TunnelRules.GetLabel(3, null) == "Bone cave" && UTR_TunnelRules.GetLabel(4, null) == "Cache A Tunnels" && UTR_TunnelRules.GetLabel(5, null) == "Cache B Tunnels",
			"default labels of sites 1 to 5");
		Expect("tunnel_label_retired_and_cache_c", UTR_TunnelRules.GetLabel(7, null) == "Site 7" && UTR_TunnelRules.GetLabel(8, null) == "Cache C Tunnels", "site 7 falls back; site 8 keeps its name");
		Expect("tunnel_label_site_6_default", UTR_TunnelRules.GetLabel(6, null) == "Hill House", "site 6 default");

		array<string> defaults = {};
		for (int site = 1; site <= 9; site++)
		{
			if (site == 7)
				continue;
			string label = UTR_TunnelRules.GetLabel(site, null);
			if (!defaults.Contains(label))
				defaults.Insert(label);
		}
		Expect("tunnel_label_defaults_distinct", defaults.Count() == 8 && !defaults.Contains("Cache C Hutts Tunnels"), "eight distinct live destination labels");
		Expect("travel_river_village_label", UTR_TunnelRules.GetLabel(9, null) == "River Village" && CRF_UpTheRiverTunnelMap.GetSiteLabel(9) == UTR_TunnelRules.GetLabel(9, null), "action and map use River Village");
		Expect("tunnel_label_unknown_site_fallback", UTR_TunnelRules.GetLabel(0, null) == "Site 0", "unknown site uses Site <n>");

		array<string> custom = {"Command post", "", "Skull cave"};
		Expect("tunnel_label_renamed", UTR_TunnelRules.GetLabel(1, custom) == "Command post" && UTR_TunnelRules.GetLabel(3, custom) == "Skull cave", "entries 1 and 3 replace the defaults");
		Expect("tunnel_label_empty_entry_uses_default", UTR_TunnelRules.GetLabel(2, custom) == "Prison camp", "an empty entry keeps the default");
		Expect("tunnel_label_short_list_uses_default", UTR_TunnelRules.GetLabel(4, custom) == "Cache A Tunnels", "a site past the end of the list keeps the default");
	}

	protected static bool HasSevenTravelDestinations(notnull UTR_TunnelNetwork network, int owner)
	{
		array<int> destinations = UTR_TunnelRules.GetDestinations(network, owner);
		if (destinations.Count() != 7 || UTR_TunnelRules.GetSlotDestination(network, owner, 8) != -1 || UTR_TunnelRules.GetSlotDestination(network, owner, 9) != -1)
			return false;

		array<string> shown = {};
		int slot = 0;
		for (int expected = 1; expected <= 9; expected++)
		{
			if (expected == owner || expected == 7)
				continue;
			slot++;

			int actual = UTR_TunnelRules.GetSlotDestination(network, owner, slot);
			string label = UTR_TunnelRules.ActionLabel(actual, null);
			if (destinations[slot - 1] != expected || actual != expected || label != "Travel to " + UTR_TunnelRules.DefaultLabel(expected) || shown.Contains(label))
				return false;
			shown.Insert(label);
		}
		return true;
	}

	protected static void CheckPrisonFallback(UTR_TunnelNetwork network, vector hatch, array<vector> named)
	{
		bool geometry = UTR_TunnelRules.FALLBACK_RING_COUNT == 8;
		bool sites = true;
		for (int i = 0; i < 8; i++)
		{
			vector raw = UTR_TunnelRules.FallbackRingPoint(vector.Zero, i);
			geometry = geometry && Math.AbsFloat(vector.DistanceSq(vector.Zero, raw) - 9) < 0.0001 && UTR_TunnelRules.IsInArrivalRing(vector.Zero, raw);
			sites = sites && (UTR_TunnelRules.HasRingFallback(i + 1) == (i == 1));
		}
		Expect("prison_ring_geometry", geometry, "eight ring points at 3 m");
		Expect("prison_ring_sites", sites, "only site 2 has fallback points");

		array<vector> kept = {"0 1 0"};
		Expect("prison_ring_height", !UTR_TunnelRules.KeepFallbackPoint(vector.Zero, "3 1.6 0", kept), "reject a 1.6 m climb");
		Expect("prison_ring_near_named", !UTR_TunnelRules.KeepFallbackPoint(vector.Zero, "0.8 0 0", kept), "flat distance to a named point is under 1 m");
		if (UTR_TunnelRules.KeepFallbackPoint(vector.Zero, "3 0 0", kept))
			kept.Insert("3 0 0");
		Expect("prison_ring_near_kept", kept.Count() == 2 && !UTR_TunnelRules.KeepFallbackPoint(vector.Zero, "3.8 0 0", kept), "keep only the first of two nearby ring points");

		UTR_TunnelSite prison = network.FindSite(2);
		bool ordered = prison && prison.m_iNamedLandings == 5 && prison.m_aLandings.Count() == 11 && prison.m_aLandingYaws.Count() == 11;
		int total;
		if (ordered)
		{
			total = prison.m_aLandings.Count();
			foreach (int index, vector landing : prison.m_aLandings)
			{
				if (index < 5)
					ordered = ordered && vector.DistanceSq(landing, named[index]) < 0.0001;
				else
				{
					ordered = ordered && UTR_TunnelRules.IsInArrivalRing(hatch, landing) && float.AlmostEqual(prison.m_aLandingYaws[index], 40);
					foreach (vector marker : named)
					{
						marker[1] = landing[1];
						ordered = ordered && vector.DistanceSq(landing, marker) >= 1;
					}
				}
			}
		}
		Expect("prison_ring_network", ordered, "five markers followed by six clear ring points with hatch yaw");
		UTR_TunnelSite third = network.FindSite(3);
		Expect("prison_ring_other_site", third && third.m_iNamedLandings == 5 && third.m_aLandings.Count() == 5, "site 3 keeps only its markers");

		Expect("prison_claim_named", UTR_TravelRules.DirectClaim(0, FirstBlocked(total, 0)) == 0, "first named point wins");
		array<bool> blocked = FirstBlocked(total, 5);
		Expect("prison_claim_ring", UTR_TravelRules.DirectClaim(0, blocked) == 5, "five blocked markers spill into the ring");
		if (blocked.Count() > 2)
			blocked[2] = false;
		Expect("prison_claim_named_again", UTR_TravelRules.DirectClaim(0, blocked) == 2, "marker 3 wins over a free ring point");
		array<int> waiting = {0, 0, 0, 0, 0, 0, 0};
		array<int> assignments = {};
		UTR_TravelRules.PlanQueue(FirstBlocked(total, 0), waiting, assignments);
		bool fifo = assignments.Count() == 7;
		foreach (int slot, int assigned : assignments)
			fifo = fifo && slot == assigned;
		Expect("prison_queue_ring", fifo, "seven waiting trips take five markers then two ring points");

		bool valid = true;
		for (int size = 1; size <= 13; size++)
			valid = valid && UTR_TunnelRules.ValidCoordinateList(size * 3, size - 1);
		Expect("prison_rpc_valid", valid, "one through thirteen coordinate triples");
		Expect("travel_rpc_fifteenth_landing", UTR_TunnelRules.ValidCoordinateList(45, 14), "last of fifteen coordinate triples");
		Expect("prison_rpc_length", !UTR_TunnelRules.ValidCoordinateList(0, 0) && !UTR_TunnelRules.ValidCoordinateList(4, 0) && !UTR_TunnelRules.ValidCoordinateList(46, 0) && !UTR_TunnelRules.ValidCoordinateList(48, 0), "reject empty, partial and oversized lists");
		Expect("prison_rpc_index", !UTR_TunnelRules.ValidCoordinateList(39, 13) && !UTR_TunnelRules.ValidCoordinateList(3, -1), "both index bounds enforced");
	}

	protected static void CheckRiverVillage()
	{
		vector hatch = "1350 10 2936";
		bool geometry = UTR_TunnelRules.RIVER_RING_COUNT == 8;
		for (int i = 0; i < 8; i++)
		{
			vector raw = UTR_TunnelRules.RiverRingPoint(hatch, i);
			geometry = geometry && Math.AbsFloat(vector.DistanceSq(hatch, raw) - 12.25) < 0.003 && UTR_TunnelRules.IsInArrivalRing(hatch, raw, 5);
		}
		Expect("travel_river_ring_geometry", geometry, "eight raw points at 3.5 m");

		array<vector> existing = {"3 0 0"};
		Expect("travel_river_keep_rules", !UTR_TunnelRules.KeepFallbackPoint(vector.Zero, "0 1.6 3", existing)
			&& !UTR_TunnelRules.KeepFallbackPoint(vector.Zero, "3.8 0 0", existing)
			&& !UTR_TunnelRules.IsValidRadiusSnap(vector.Zero, "5 0 0", "5.2 0 0", UTR_TunnelRules.RIVER_ARRIVAL_RADIUS)
			&& !UTR_TunnelRules.IsValidRadiusSnap(vector.Zero, "1 0 0", "0.9 0 0", UTR_TunnelRules.RIVER_ARRIVAL_RADIUS)
			&& !UTR_TunnelRules.IsValidRadiusSnap(vector.Zero, "3 0 0", "3.6 0 0", UTR_TunnelRules.RIVER_ARRIVAL_RADIUS)
			&& UTR_TunnelRules.IsValidRadiusSnap(vector.Zero, "0 0 4.5", "0 1 5", UTR_TunnelRules.RIVER_ARRIVAL_RADIUS)
			&& UTR_TunnelRules.KeepFallbackPoint(vector.Zero, "0 1 5", existing), "height, spacing, travel radius and snap displacement");

		UTR_TunnelTestSpots source = new UTR_TunnelTestSpots();
		source.Add("utr_tun_9", hatch, 55);
		UTR_TunnelNetwork network = BuildTunnelTestNetwork(source);
		UTR_TunnelSite site = network.FindSite(9);
		bool valid = site && site.IsDestination() && site.m_aLandings.Count() == 8 && site.m_aLandingYaws.Count() == 8;
		if (valid)
		{
			foreach (vector point : site.m_aLandings)
				valid = valid && UTR_TunnelRules.IsInArrivalRing(hatch, point, 5);
			valid = valid && float.AlmostEqual(site.m_aLandingYaws[0], 90);
		}
		source.m_bRejectRiverPoints = true;
		network = BuildTunnelTestNetwork(source);
		site = network.FindSite(9);
		Expect("travel_river_network", valid && site && site.IsDestination() && site.m_aLandings.Count() == 1 && site.m_aLandings[0] == hatch, "snapped landings face out; failed snaps leave just the hatch");
		Expect("travel_river_rpc_coordinates", UTR_TunnelRules.ValidCoordinateList(24, 7), "eighth of eight coordinate triples");
	}

	protected static void CheckTravel()
	{
		UTR_TunnelTestSpots names = new UTR_TunnelTestSpots();
		for (int site = 1; site <= 6; site++)
			AddTunnelSite(names, site, true, 5, true);
		AddTunnelSite(names, 7, true, 0, true);
		names.Add("utr_tun_7_b", Vector(705, 0, 0), 0);
		names.Add("utr_tun_7_land_2", Vector(702, 0, 0), 0);
		AddTunnelSite(names, 8, true, 2, false);
		AddTunnelSite(names, 9, true, 4, true);
		AddTunnelSite(names, 10, true, 4, false);
		vector cacheBHatch = Vector(505.6, 0, 0);
		names.Add("utr_tun_5_b", cacheBHatch, 0);

		vector prisonHatch = "123.348 12.115 4007.12";
		array<vector> prisonNamed = {"124.953 12.316 4006.8", "127.304 12.316 4007.09", "127.825 12.315 4010.1", "122.843 12.316 4010.3", "118.265 11.638 4009.29"};
		names.Add("utr_tun_2", prisonHatch, 40);
		foreach (int namedIndex, vector namedPoint : prisonNamed)
			names.Add(UTR_TunnelRules.LandingName(2, namedIndex + 1), namedPoint, namedIndex * 10);

		UTR_TunnelNetwork network = BuildTunnelTestNetwork(names);
		CheckPrisonFallback(network, prisonHatch, prisonNamed);
		CheckRiverVillage();
		bool everyOwner = true;
		for (int siteIndex = 1; siteIndex <= 9; siteIndex++)
		{
			if (siteIndex == 7)
				continue;
			int owner = UTR_TunnelRules.SiteOfObject(UTR_TunnelRules.ObjectName(siteIndex));
			bool ownerOK = owner == siteIndex && HasSevenTravelDestinations(network, owner);
			everyOwner = everyOwner && ownerOK;
			Expect(string.Format("travel_eight_sites_owner_%1", siteIndex), ownerOK, "seven distinct destinations in site order, never the owner or site 7");
		}
		UTR_TunnelSite cacheB = network.FindSite(5);
		int hatchOwner = UTR_TunnelRules.SiteOfObject("utr_tun_5_b");
		Expect("travel_destinations_eight", everyOwner && cacheB && cacheB.m_bHasObject && cacheB.m_bHasObjectB && vector.DistanceSq(cacheB.m_vObjectPositionB, cacheBHatch) < 0.0001
			&& hatchOwner == 5 && HasSevenTravelDestinations(network, hatchOwner), "all departures including the Cache B hatch offer the seven other sites");
		Expect("travel_retired_objects", UTR_TunnelRules.SiteOfObject("utr_tun_7") == -1 && UTR_TunnelRules.SiteOfObject("utr_tun_7_b") == -1 && UTR_TunnelRules.GetSlotDestination(network, 7, 1) == -1, "neither leftover object offers travel");
		Expect("travel_no_actions_invalid_site", !network.FindSite(10) && UTR_TunnelRules.GetSlotDestination(network, 10, 1) == -1, "out-of-bounds object and landings do not add a site");
		Expect("travel_retired_site_ignored", network.m_aSites.Count() == 8 && !network.FindSite(7) && network.m_aMissingNames.IsEmpty(), "retired objects and incomplete landings ignored");
		UTR_TunnelSite river = network.FindSite(9);
		Expect("travel_river_ignores_markers", river && !river.m_bHasExit && river.m_iNamedLandings == 0, "stray named landings and exit ignored");
		Expect("travel_site_8_label", UTR_TunnelRules.ActionLabel(8, null) == "Travel to Cache C Tunnels", "default label");
		array<string> labels = {"HQ", "", "", "", "", "", "Unused", "Surface cache"};
		Expect("travel_cache_c_label_override", UTR_TunnelRules.ActionLabel(8, labels) == "Travel to Surface cache", "mission override stays in entry 8");

		Expect("travel_hint_heading", SCR_PlayerController.UTR_TRAVEL_HEADING == "VC Tunnel Travel", "shared travel heading");
		bool onlyRiver = true;
		bool onlySevenRemoved = true;
		for (int number = 1; number <= 9; number++)
		{
			onlyRiver = onlyRiver && (UTR_TunnelRules.IsRadiusSite(number) == (number == 9)) && (UTR_TunnelRules.HasRingFallback(number) == (number == 2));
			onlySevenRemoved = onlySevenRemoved && (UTR_TunnelRules.IsRemovedSite(number) == (number == 7));
		}
		Expect("travel_radius_site_9_only", onlyRiver, "only River Village uses radius arrivals; only Prison camp has a fallback ring");
		Expect("travel_removed_sites", onlySevenRemoved, "only site 7 is retired");
		bool namedLandings = cacheB && cacheB.IsDestination() && cacheB.m_aLandings.Count() == 5;
		if (namedLandings)
		{
			foreach (int i, vector landing : cacheB.m_aLandings)
				namedLandings = namedLandings && vector.DistanceSq(landing, Vector(501 + i, 0, 0)) < 0.0001;
		}
		Expect("travel_cache_b_named_landings", namedLandings, "five named arrivals in landing order, neither departure object");
		Expect("travel_radius_snap_ok", UTR_TunnelRules.IsValidRadiusSnap(vector.Zero, "2.5 0 0", "3 1 0"), "ground snap may shift half a metre horizontally");
		Expect("travel_radius_snap_reject", !UTR_TunnelRules.IsValidRadiusSnap(vector.Zero, "2.5 0 0", "4.01 0 0") && !UTR_TunnelRules.IsValidRadiusSnap(vector.Zero, "2.5 0 0", "0.99 0 0"), "reject displaced snap");

		CheckTravelSecondaryDeparture();
		Expect("travel_origin_only_a", UTR_TravelRules.PickOrigin(true, 4, false, 0) == 1, "only A exists");
		Expect("travel_origin_only_b", UTR_TravelRules.PickOrigin(false, 0, true, 4) == 2, "only B exists");
		Expect("travel_origin_nearer", UTR_TravelRules.PickOrigin(true, 31.36, true, 16) == 2 && UTR_TravelRules.PickOrigin(true, 16, true, 31.36) == 1
			&& UTR_TravelRules.PickOrigin(true, 16, true, 16) == 1, "nearest object wins, A wins ties");
		Expect("travel_origin_neither", UTR_TravelRules.PickOrigin(false, 0, false, 0) == 0, "no object exists");

		for (int used = 0; used <= 5; used++)
		{
			array<bool> blocked = {};
			for (int pointIndex = 0; pointIndex < 5; pointIndex++)
			{
				bool disabled = pointIndex < used;
				int obstacle = pointIndex % 3;
				blocked.Insert(!UTR_TravelRules.CanClaim(disabled && obstacle == 0, disabled && obstacle == 1, disabled && obstacle == 2, 1999));
			}

			int expectedIndex = used;
			if (used == 5)
				expectedIndex = -1;
			Expect(string.Format("travel_first_free_%1_blocked", used), UTR_TunnelRules.FirstFree(blocked) == expectedIndex, "skips claimed, occupied and staggered points");
		}
		Expect("travel_stagger_boundary", !UTR_TravelRules.CanClaim(false, false, true, 1999) && UTR_TravelRules.CanClaim(false, false, true, 2000), "exactly 2 s reopens the point");
		array<bool> queuePoints = {false, false};
		Expect("travel_queue_empty", UTR_TravelRules.DirectClaim(0, queuePoints) == 0, "empty queue allows direct dispatch");
		Expect("travel_queue_waiting_before_new", UTR_TravelRules.DirectClaim(2, queuePoints) == -1, "new trip queues even with a free point");

		array<int> elapsedMs = {20000, 4000, 19999};
		array<int> assignments = {};
		UTR_TravelRules.PlanQueue(queuePoints, elapsedMs, assignments);
		bool fullPass = assignments.Count() == elapsedMs.Count();
		Expect("travel_queue_fifo", fullPass && assignments[0] == 0 && assignments[1] == 1 && assignments[2] == UTR_TravelRules.QUEUE_WAIT, "first two receive points in order and the third waits");
		Expect("travel_queue_unique_points", fullPass && assignments[0] != assignments[1] && assignments[2] < 0 && queuePoints[0] && queuePoints[1], "no arrival point is served twice in a pass");
		Expect("travel_queue_serve_at_deadline", fullPass && assignments[0] == 0, "at exactly 20 s a free point is still offered");
		array<int> expiredMs = {20000, 20001};
		array<bool> fullPoints = {true, true};
		array<int> refusals = {};
		UTR_TravelRules.PlanQueue(fullPoints, expiredMs, refusals);
		Expect("travel_queue_expire_at_deadline", refusals.Count() == 2 && refusals[0] == UTR_TravelRules.QUEUE_EXPIRED, "at exactly 20 s with no free point, refuse");
		Expect("travel_queue_expire_past_deadline", refusals.Count() == 2 && refusals[1] == UTR_TravelRules.QUEUE_EXPIRED, "past 20 s with no free point, refuse");

		Expect("travel_claim_arrival_distance", UTR_TravelRules.ClaimStep(false, 2.25, 4999) == UTR_TravelClaimState.ARRIVED && UTR_TravelRules.ClaimStep(false, 2.26, 4999) == UTR_TravelClaimState.KEEP, "1.5 m counts as arrival, farther does not");
		Expect("travel_claim_arrival_deadline", UTR_TravelRules.ClaimStep(false, 2.25, 5000) == UTR_TravelClaimState.ARRIVED && UTR_TravelRules.ClaimStep(false, 2.25, 5001) == UTR_TravelClaimState.NO_ARRIVAL, "at 5 s arrival still counts, after 5 s it is too late");
		Expect("travel_claim_release_departure", UTR_TravelRules.ClaimStep(true, 2.26, 1000) == UTR_TravelClaimState.RELEASE, "release when the character leaves the arrival radius");
		Expect("travel_claim_release_after_arrival", UTR_TravelRules.ClaimStep(true, 2.25, 4999) == UTR_TravelClaimState.KEEP && UTR_TravelRules.ClaimStep(true, 2.25, 5000) == UTR_TravelClaimState.RELEASE, "release at 5 s even if the character remains");
		Expect("travel_claim_release_unobserved", UTR_TravelRules.ClaimStep(false, 2.26, 5000) == UTR_TravelClaimState.NO_ARRIVAL, "release and warn when no arrival is observed in 5 s");

		Expect("travel_stale_trip_id", UTR_TravelRules.MatchesTrip(4, 4) && !UTR_TravelRules.MatchesTrip(4, 3) && !UTR_TravelRules.MatchesTrip(0, 4), "closed or different id cannot move the owner");
		Expect("travel_cancel_distance_boundary", !UTR_TravelRules.MovedTooFar(vector.Zero, "0 2 0") && UTR_TravelRules.MovedTooFar(vector.Zero, "0 2.01 0"), "strictly over 2 m in 3D cancels");

		array<vector> sparse = {"0 0 0", "0 0 1"};
		array<vector> crowded = {"0 0 0", "0 0 0.5", "0 0 2"};
		array<vector> clear = {"0 0 0", "0 0 1", "0 0 2"};
		Expect("travel_warn_too_few_points", UTR_TunnelRules.LandingWarning(sparse) == "fewer than 3 arrival points", "two arrivals are allowed but warned");
		Expect("travel_warn_close_points", UTR_TunnelRules.LandingWarning(crowded) == "arrival points less than 1 m apart", "0.5 m apart warns");
		Expect("travel_no_warning_at_one_metre", UTR_TunnelRules.LandingWarning(clear).IsEmpty(), "1 m separation is allowed");
	}

	protected static void CheckTravelSecondaryDeparture()
	{
		UTR_TunnelTestSpots spots = new UTR_TunnelTestSpots();
		AddTunnelSite(spots, 1, true, 1, false);
		AddTunnelSite(spots, 5, false, 1, false);
		spots.Add("utr_tun_5_b", Vector(505.6, 0, 0), 0);
		spots.Add("utr_tun_6_b", Vector(600, 0, 0), 0);
		spots.Add("utr_tun_7_b", Vector(700, 0, 0), 0);
		UTR_TunnelNetwork network = BuildTunnelTestNetwork(spots);
		UTR_TunnelSite cacheB = network.FindSite(5);
		Expect("travel_secondary_only_with_landings", cacheB && !cacheB.m_bHasObject && cacheB.m_bHasObjectB && cacheB.HasDeparture() && cacheB.IsDestination()
			&& UTR_TunnelRules.GetSlotDestination(network, 5, 1) == 1 && UTR_TunnelRules.GetSlotDestination(network, 1, 1) == 5, "site can send and receive without the base object");
		UTR_TunnelSite house = network.FindSite(6);
		Expect("travel_secondary_only_departure", house && house.HasDeparture() && !house.IsDestination() && UTR_TunnelRules.GetSlotDestination(network, 6, 1) == 1
			&& !network.FindSite(7), "live secondary-only sites can send without named landings; a retired hatch cannot");
	}

	protected static void CheckFallRules()
	{
		array<vector> heights = {"0 12 0", "1 10 0", "2 11 0"};
		float floorY = UTR_FallRules.SectionFloor(heights);
		Expect("fall_lowest_landing", floorY == 10, string.Format("floor=%1 expected=10", floorY));
		Expect("fall_depth_boundary", !UTR_FallRules.IsBelow(floorY, 7) && UTR_FallRules.IsBelow(floorY, 6.99), "3 m stays, 3.01 m falls");

		array<vector> points = {"-60 0 0", "0 12 0"};
		Expect("fall_radius_boundary", UTR_FallRules.InSection(points, "18 -100 24") && !UTR_FallRules.InSection(points, "30.01 12 0"), "30 m flat from any point stays, 30.01 m leaves; height ignored");

		bool tunnelsTracked = true;
		for (int site = 1; site <= 6; site++)
			tunnelsTracked = tunnelsTracked && UTR_FallRules.IsTrackedSite(site);
		Expect("travel_river_not_fall_tracked", tunnelsTracked && !UTR_FallRules.IsTrackedSite(0) && !UTR_FallRules.IsTrackedSite(7) && UTR_FallRules.IsTrackedSite(8) && !UTR_FallRules.IsTrackedSite(9), "track sites 1 to 6 and 8 only");
		Expect("fall_warning_boundary", !UTR_FallRules.ShouldWarn(19999, false) && UTR_FallRules.ShouldWarn(20000, false) && !UTR_FallRules.ShouldWarn(22000, true), "warn once at 20 s");
		Expect("fall_recovered_at_boundary", UTR_FallRules.IsRecovered(false, false, false, 10, 9.5), "grounded on foot at floor minus 0.5 m before any move");
		Expect("fall_recovered_move_sent", !UTR_FallRules.IsRecovered(true, false, false, 10, 9.5), "already sent a move");
		Expect("fall_recovered_still_falling", !UTR_FallRules.IsRecovered(false, true, false, 10, 9.5), "still falling");
		Expect("fall_recovered_in_vehicle", !UTR_FallRules.IsRecovered(false, false, true, 10, 9.5), "in a vehicle");
		Expect("fall_recovered_too_low", !UTR_FallRules.IsRecovered(false, false, false, 10, 9.49), "below floor minus 0.5 m");
	}

	protected static void CheckFallTracking()
	{
		UTR_FallTestBodies bodies = new UTR_FallTestBodies();
		UTR_FallTestSink sink = new UTR_FallTestSink();
		UTR_FallCatcher catcher = new UTR_FallCatcher(bodies, sink, false);
		array<vector> landings = {"0 10 0"};
		array<vector> empty = {};
		catcher.Track(1, 1, empty);
		catcher.Track(1, 0, landings);
		catcher.Track(1, 7, landings);
		catcher.Track(1, 9, landings);
		catcher.Tick();
		Expect("fall_idle", catcher.EntryCount() == 0 && catcher.m_iCallqueueArms == 0 && catcher.m_iPositionReads == 0, "bad sites and empty landings leave the tracker idle");

		array<vector> higher = {"0 20 0"};
		bodies.m_mPositions.Set(1, "0 10 0");
		catcher.Track(1, 8, landings);
		catcher.Track(1, 8, higher);
		catcher.Tick();
		Expect("fall_duplicate_track", catcher.EntryCount() == 1 && catcher.m_iCallqueueArms == 1 && catcher.m_iPositionReads == 1 && sink.m_aPlayers.IsEmpty(), "one entry, arm and read; duplicate cannot replace the floor");
		catcher.Untrack(1);
		catcher.Untrack(1);
		catcher.Tick();
		Expect("fall_last_untrack", catcher.EntryCount() == 0 && catcher.m_iCallqueueRemoves == 1 && catcher.m_iPositionReads == 1, "last removal disarms once and ends reads");

		catcher.Track(1, 1, landings);
		bodies.m_iNowMs = 500;
		bodies.m_mPositions.Set(1, "31 6 0");
		catcher.Tick();
		bodies.m_iNowMs = 2500;
		bodies.m_bFalling = true;
		bodies.m_mPositions.Set(1, "31 10 0");
		catcher.Tick();
		Expect("fall_request_once", catcher.m_iRescueRequests == 1 && sink.m_aPlayers.Count() == 1 && sink.m_aPlayers[0] == 1 && sink.m_iLastSite == 1, "fall beats radius exit and sends one request over two ticks");
		Expect("fall_pending_outside", catcher.EntryCount() == 1 && catcher.m_iCallqueueRemoves == 1, "pending stays tracked even when no longer below and outside");

		bodies.m_mPositions.Set(1, "31 6 0");
		bodies.m_bFalling = false;
		bool warningTiming = catcher.m_iWarnings == 0;
		for (int tick = 2; tick <= 12; tick++)
		{
			int waitedMs = tick * 2000;
			if (tick == 9)
				waitedMs = 19999;
			bodies.m_iNowMs = 500 + waitedMs;
			catcher.Tick();
			int expectedWarnings = 0;
			if (waitedMs >= 20000)
				expectedWarnings = 1;
			warningTiming = warningTiming && catcher.m_iWarnings == expectedWarnings;
		}
		Expect("fall_warning_once", warningTiming && catcher.EntryCount() == 1 && sink.m_aPlayers.Count() == 1, "12 pending ticks, no warning at 19.999 s, one at 20 s and no expiry");

		catcher.RescueDone(1);
		bodies.m_mPositions.Set(1, "0 10 0");
		catcher.Tick();
		bool keptTracking = catcher.EntryCount() == 1 && sink.m_aPlayers.Count() == 1;
		bodies.m_mPositions.Set(1, "0 6 0");
		catcher.Tick();
		Expect("fall_later_incident", keptTracking && sink.m_aPlayers.Count() == 2, "rescue completion keeps tracking; next fall sends another request");

		bodies.m_mPositions.Set(1, "0 10 0");
		catcher.Track(1, 2, higher);
		catcher.Tick();
		Expect("fall_section_change", catcher.EntryCount() == 1 && catcher.m_iCallqueueArms == 2 && sink.m_aPlayers.Count() == 3 && sink.m_iLastSite == 2 && sink.m_iCancels == 1, "new site cancels the old rescue and replaces the floor without another arm");

		catcher.RescueDone(1);
		bodies.m_mPositions.Set(1, "31 20 0");
		catcher.Tick();
		Expect("fall_walk_out", catcher.EntryCount() == 0 && catcher.m_iCallqueueRemoves == 2 && sink.m_aPlayers.Count() == 3, "outside and not below ends tracking without a request");

		catcher.Track(1, 1, landings);
		catcher.Track(2, 1, landings);
		bodies.m_iDeadPlayer = 1;
		int readsBefore = catcher.m_iPositionReads;
		catcher.Tick();
		Expect("fall_dead_and_missing", catcher.EntryCount() == 0 && catcher.m_iCallqueueRemoves == 3 && catcher.m_iPositionReads - readsBefore == 2, "dead player 1 and missing player 2 both removed");

		catcher.Track(1, 1, landings);
		catcher.Track(2, 1, landings);
		catcher.Stop();
		catcher.Stop();
		Expect("fall_stop", catcher.EntryCount() == 0 && catcher.m_iCallqueueArms == 4 && catcher.m_iCallqueueRemoves == 4, "stop clears every entry and disarms once");
	}

	protected static void CheckFallBurst()
	{
		UTR_FallTestBodies bodies = new UTR_FallTestBodies();
		UTR_FallTestSink sink = new UTR_FallTestSink();
		UTR_FallCatcher catcher = new UTR_FallCatcher(bodies, sink, false);
		array<vector> landings = {"0 10 0"};
		for (int playerId = 1; playerId <= 40; playerId++)
		{
			bodies.m_mPositions.Set(playerId, "0 10 0");
			catcher.Track(playerId, 1, landings);
		}

		catcher.Tick();
		Expect("fall_40_single_tick", catcher.EntryCount() == 40 && catcher.m_iPositionReads == 40 && catcher.m_iCallqueueArms == 1, "40 entries, 40 reads, one arm");

		int readsBefore = catcher.m_iPositionReads;
		int startMs = System.GetTickCount();
		for (int tick = 0; tick < 100; tick++)
			catcher.Tick();
		int elapsedMs = System.GetTickCount() - startMs;
		int reads = catcher.m_iPositionReads - readsBefore;
		Expect("fall_40_timed", reads == 4000 && sink.m_aPlayers.IsEmpty(), string.Format("100 ticks, reads=%1 expected=4000 elapsed=%2 ms", reads, elapsedMs));

		for (int playerId = 1; playerId <= 40; playerId++)
			bodies.m_mPositions.Set(playerId, "0 6 0");

		array<bool> blocked = {true};
		array<int> waitedMs = {};
		array<bool> rescuers = {};
		array<int> assignments = {};
		for (int slot = 0; slot < 40; slot++)
		{
			waitedMs.Insert(25000);
			rescuers.Insert(true);
		}
		UTR_TravelRules.PlanQueue(blocked, waitedMs, assignments, rescuers);
		bool allWaiting = assignments.Count() == 40;
		foreach (int assignment : assignments)
			allWaiting = allWaiting && assignment == UTR_TravelRules.QUEUE_WAIT;
		Expect("fall_40_saturated_no_expiry", allWaiting, "40 rescues still wait at 25 s while the site is full");

		readsBefore = catcher.m_iPositionReads;
		catcher.Tick();
		bool allRequested = sink.m_aPlayers.Count() == 40 && catcher.m_iRescueRequests == 40 && catcher.m_iPositionReads - readsBefore == 40;
		for (int playerId = 1; playerId <= 40; playerId++)
			allRequested = allRequested && sink.m_aPlayers.Find(playerId) >= 0;
		for (int pendingTick = 1; pendingTick < 10; pendingTick++)
		{
			readsBefore = catcher.m_iPositionReads;
			bodies.m_iNowMs += UTR_FallRules.TICK_MS;
			catcher.Tick();
			allRequested = allRequested && catcher.m_iPositionReads - readsBefore == 40;
		}
		Expect("fall_40_requests_once", allRequested && sink.m_aPlayers.Count() == 40 && catcher.m_iRescueRequests == 40 && catcher.EntryCount() == 40, "40 distinct requests, no duplicates over 10 saturated ticks, 40 reads per tick");
		catcher.Stop();
	}

	protected static void CheckFallRecovery()
	{
		UTR_FallTestBodies bodies = new UTR_FallTestBodies();
		UTR_FallTestSink sink = new UTR_FallTestSink();
		UTR_FallCatcher catcher = new UTR_FallCatcher(bodies, sink, false);
		array<vector> landings = {"0 10 0", "2 10 0"};
		catcher.Track(1, 1, landings);
		bodies.m_iNowMs = 100;
		bodies.m_mPositions.Set(1, "1 9.5 0");
		catcher.Tick();
		bodies.m_iNowMs = 200;
		bodies.m_bFalling = true;
		bodies.m_mPositions.Set(1, "0 10 0");
		catcher.Tick();
		bodies.m_bFalling = false;
		bodies.m_mPositions.Set(1, "0 9.49 0");
		catcher.Tick();
		bodies.m_mPositions.Set(1, "0 6 0");
		catcher.Tick();
		Expect("fall_safe_grounded_sample", sink.m_bLastHasSafe && vector.DistanceSq(sink.m_vLastSafe, Vector(1, 9.5, 0)) == 0 && sink.m_iLastSafeMs == 100, "the grounded sample at floor minus 0.5 m survives falling, low and below-floor ticks");

		catcher.Track(1, 2, landings);
		catcher.Tick();
		Expect("fall_safe_new_site_clears_sample", sink.m_iLastSite == 2 && !sink.m_bLastHasSafe, "new site cannot reuse the previous site's sample");
		Expect("fall_safe_fresh_boundary", UTR_FallRules.IsLastSafeFresh(true, 4000) && !UTR_FallRules.IsLastSafeFresh(true, 4001) && !UTR_FallRules.IsLastSafeFresh(false, 0), "4 s is fresh, 4001 ms and no sample are not");

		array<bool> empty = {};
		array<bool> ordinary = {false, false};
		array<bool> mixed = {true, false};
		array<bool> rescues = {true, true};
		Expect("fall_rescue_insert_empty", UTR_TravelRules.RescueInsertIndex(empty) == 0, "first rescue heads an empty list");
		Expect("fall_rescue_insert_ordinary", UTR_TravelRules.RescueInsertIndex(ordinary) == 0, "ahead of ordinary trips");
		Expect("fall_rescue_insert_mixed", UTR_TravelRules.RescueInsertIndex(mixed) == 1, "after an earlier rescue and before travel");
		Expect("fall_rescue_insert_rescues", UTR_TravelRules.RescueInsertIndex(rescues) == 2, "FIFO among rescues");

		array<bool> earlierRescue = {true};
		array<bool> allBlocked = {true, true};
		array<bool> freePoint = {false, true};
		int earlier = UTR_TravelRules.RescueInsertIndex(earlierRescue);
		bool lastSafeChosen = UTR_TravelRules.RescueTarget(true, earlier, allBlocked) == UTR_TravelRules.RESCUE_LAST_SAFE;
		bool pointReserved = UTR_TravelRules.RescueTarget(false, earlier, freePoint) == UTR_TravelRules.QUEUE_WAIT;
		Expect("fall_last_safe_skips_wait", earlier == 1 && lastSafeChosen && pointReserved, "a later rescue can use its free last safe, but cannot take an arrival point ahead of an earlier rescue");

		array<bool> siteBlocked = {true, false};
		Expect("fall_d7_same_site_first_free", !UTR_FallRules.IsLastSafeFresh(sink.m_bLastHasSafe, 0) && UTR_TunnelRules.FirstFree(siteBlocked) == 1, "no start or last safe, so choose the site's first free arrival");

		array<bool> waiting = {false};
		waiting.InsertAt(true, UTR_TravelRules.RescueInsertIndex(waiting));
		array<int> elapsed = {20000, 19000};
		array<int> full = {};
		siteBlocked[1] = true;
		UTR_TravelRules.PlanQueue(siteBlocked, elapsed, full, waiting);
		bodies.m_iNowMs += 19999;
		catcher.Tick();
		bool warnedEarly = catcher.m_iWarnings > 0;
		bodies.m_iNowMs++;
		catcher.Tick();
		catcher.Tick();
		siteBlocked[1] = false;
		array<int> freed = {};
		UTR_TravelRules.PlanQueue(siteBlocked, elapsed, freed, waiting);
		bool bothWait = full.Count() == 2 && full[0] == UTR_TravelRules.QUEUE_WAIT && full[1] == UTR_TravelRules.QUEUE_WAIT;
		bool warnedOnce = !warnedEarly && catcher.m_iWarnings == 1;
		bool rescueFirst = waiting[0] && freed.Count() == 2 && freed[0] == 1 && freed[1] == UTR_TravelRules.QUEUE_WAIT;
		Expect("fall_d7_saturated_then_first", bothWait && warnedOnce && rescueFirst, "rescue waits without expiry, warns once at 20 s and takes the next free point before travel");

		catcher.RescueSent(1, true);
		catcher.Tick();
		bool stillBelow = sink.m_iObservations == 0;
		bodies.m_mPositions.Set(1, "0 10 0");
		catcher.Tick();
		catcher.RescueDone(1);
		catcher.Tick();
		Expect("fall_last_safe_observed", stillBelow && sink.m_iObservations == 1, "a sent last-safe move is observed once when the next read is not below");

		bodies.m_mPositions.Set(1, "0 6 0");
		catcher.Tick();
		int cancelsBefore = sink.m_iCancels;
		bodies.m_mPositions.Set(1, "0 9.49 0");
		catcher.Tick();
		bodies.m_bFalling = true;
		bodies.m_mPositions.Set(1, "0 9.5 0");
		catcher.Tick();
		bool stillPending = sink.m_iCancels == cancelsBefore;
		bodies.m_bFalling = false;
		catcher.Tick();
		catcher.RescueDone(1);
		catcher.Tick();
		Expect("fall_waiting_rescue_cancelled", stillPending && sink.m_iCancels == cancelsBefore + 1 && sink.m_bLastRecovered && sink.m_iObservations == 1 && catcher.EntryCount() == 1, "grounded at floor minus 0.5 m cancels the pending rescue once without a move and keeps tracking");
		catcher.Stop();
	}

	protected static void CheckFallTravelRules()
	{
		array<bool> blocked = {false};
		array<int> elapsedMs = {25000, 1000};
		array<bool> rescues = {true, false};
		array<bool> held = {true, false};
		array<int> assignments = {};
		UTR_TravelRules.PlanQueue(blocked, elapsedMs, assignments, rescues, held);
		Expect("fall_held_head_passes_point", assignments.Count() == 2 && assignments[0] == UTR_TravelRules.QUEUE_WAIT && assignments[1] == 0, "held head keeps its place while slot two takes the only point");
		array<int> full = {};
		UTR_TravelRules.PlanQueue(blocked, elapsedMs, full, rescues, held);
		Expect("fall_held_head_never_expires", full.Count() == 2 && full[0] == UTR_TravelRules.QUEUE_WAIT, "held rescue still waits when full past 20 s");
		blocked[0] = false;
		held[0] = false;
		array<int> ready = {};
		UTR_TravelRules.PlanQueue(blocked, elapsedMs, ready, rescues, held);
		Expect("fall_held_head_resumes", ready.Count() == 2 && ready[0] == 0 && ready[1] == UTR_TravelRules.QUEUE_WAIT, "head gets the next free point once no longer held");

		Expect("fall_request_drop", UTR_TravelRules.RescueRequestAction(false, true, false, true) == UTR_TravelRules.RESCUE_DROP, "unusable body drops tracking before handling the vehicle");
		Expect("fall_request_defer", UTR_TravelRules.RescueRequestAction(true, true, false, true) == UTR_TravelRules.RESCUE_DEFER, "vehicle leaves ordinary trip untouched");
		Expect("fall_request_ignore", UTR_TravelRules.RescueRequestAction(true, false, true, false) == UTR_TravelRules.RESCUE_IGNORE, "existing rescue stays open");
		Expect("fall_request_cancel_then_start", UTR_TravelRules.RescueRequestAction(true, false, false, true) == UTR_TravelRules.RESCUE_CANCEL_THEN_START, "on foot cancels ordinary trip before rescue");
		Expect("fall_request_start", UTR_TravelRules.RescueRequestAction(true, false, false, false) == UTR_TravelRules.RESCUE_START, "on foot without an open trip starts rescue");

		array<vector> spots = {"3 0 0", "0 0 0"};
		array<vector> empty = {};
		Expect("fall_spot_at_one_metre", UTR_TravelRules.NearSpot("1 50 0", spots, UTR_TravelRules.SAFE_CLAIM_RADIUS), "exactly 1 m flat matches regardless of height");
		Expect("fall_spot_beyond_one_metre", !UTR_TravelRules.NearSpot("0 0 1.01", spots, UTR_TravelRules.SAFE_CLAIM_RADIUS), "1.01 m flat does not match");
		Expect("fall_spot_no_claims", !UTR_TravelRules.NearSpot(vector.Zero, empty, UTR_TravelRules.SAFE_CLAIM_RADIUS), "no spots means no match");

		Expect("fall_last_safe_keep", UTR_TravelRules.LastSafeStep(4999) == UTR_TravelClaimState.KEEP, "keep the claim at 4999 ms");
		Expect("fall_last_safe_timeout", UTR_TravelRules.LastSafeStep(5000) == UTR_TravelClaimState.NO_ARRIVAL, "release an unobserved claim at 5000 ms");
	}

	protected static void CheckFallVehicle()
	{
		UTR_FallTestBodies bodies = new UTR_FallTestBodies();
		UTR_FallTestSink sink = new UTR_FallTestSink();
		UTR_FallCatcher catcher = new UTR_FallCatcher(bodies, sink, false);
		array<vector> landings = {"0 10 0"};
		catcher.Track(1, 1, landings);
		bodies.m_bInVehicle = true;
		bodies.m_mPositions.Set(1, "0 10 0");
		catcher.Tick();
		bodies.m_mPositions.Set(1, "0 6 0");
		for (int tick = 0; tick < 5; tick++)
		{
			bodies.m_iNowMs += UTR_FallRules.TICK_MS;
			catcher.Tick();
		}
		Expect("fall_vehicle_no_request", catcher.EntryCount() == 1 && catcher.m_iRescueRequests == 0 && sink.m_aPlayers.IsEmpty(), "tracked in a vehicle below the floor for five ticks without a request");

		bodies.m_bInVehicle = false;
		catcher.Tick();
		Expect("fall_vehicle_exit_requests", catcher.m_iRescueRequests == 1 && sink.m_aPlayers.Count() == 1 && !sink.m_bLastHasSafe, "exiting the vehicle sends one request without a vehicle sample");

		bodies.m_bInVehicle = true;
		bodies.m_iNowMs += UTR_FallRules.WARN_MS;
		bodies.m_mPositions.Set(1, "31 10 0");
		catcher.Tick();
		Expect("fall_vehicle_pending_untouched", catcher.EntryCount() == 1 && sink.m_iCancels == 0 && catcher.m_iWarnings == 0 && catcher.m_iRescueRequests == 1, "pending grounded body outside the radius in a vehicle neither recovers nor warns");

		catcher.RescueDone(1);
		bodies.m_mPositions.Set(1, "31 6 0");
		catcher.Tick();
		Expect("fall_vehicle_radius_exit", catcher.EntryCount() == 0 && catcher.m_iRescueRequests == 1, "non-pending vehicle outside the section untracks even below the floor");
	}
}

//------------------------------------------------------------------------------------
//! Fixed name table standing in for the world in the tunnel teleport self-check
class UTR_TunnelTestSpots : UTR_TunnelSpotSource
{
	bool m_bRejectRiverPoints;

	override bool SnapRiverPoint(vector raw, out vector point)
	{
		point = raw;
		return !m_bRejectRiverPoints;
	}

	protected ref map<string, vector> m_mPositions = new map<string, vector>();
	protected ref map<string, float> m_mYaws = new map<string, float>();

	//------------------------------------------------------------------------------------------------
	void Add(string entityName, vector position, float yaw)
	{
		m_mPositions.Set(entityName, position);
		m_mYaws.Set(entityName, yaw);
	}

	//------------------------------------------------------------------------------------------------
	override bool Find(string entityName, out vector position, out float yaw)
	{
		if (!m_mPositions.Find(entityName, position))
			return false;

		m_mYaws.Find(entityName, yaw);
		return true;
	}
}

//------------------------------------------------------------------------------------
//! Fixed name table standing in for the world in the tunnel map self-check
class CRF_UpTheRiverTunnelTestNames : CRF_UpTheRiverTunnelNameSource
{
	protected ref map<string, vector> m_mNames = new map<string, vector>();

	//------------------------------------------------------------------------------------------------
	void Add(string entityName, vector position)
	{
		m_mNames.Set(entityName, position);
	}

	//------------------------------------------------------------------------------------------------
	override bool FindPosition(string entityName, out vector position)
	{
		return m_mNames.Find(entityName, position);
	}
}

//! A crate's root items by prefab, for the respawn crate self-check
class CRF_UpTheRiverRespawnTestCrate
{
	ref array<ResourceName> m_aItems = {};
}

class UTR_FallTestBodies : UTR_FallBodySource
{
	ref map<int, vector> m_mPositions = new map<int, vector>();
	int m_iDeadPlayer;
	int m_iNowMs;
	bool m_bFalling;
	bool m_bInVehicle;

	override bool Read(int playerId, out vector pos, out bool alive, out bool falling, out bool inVehicle)
	{
		alive = playerId != m_iDeadPlayer;
		falling = m_bFalling;
		inVehicle = m_bInVehicle;
		return m_mPositions.Find(playerId, pos);
	}

	override int NowMs()
	{
		return m_iNowMs;
	}
}

class UTR_FallTestSink : UTR_FallRescueSink
{
	ref array<int> m_aPlayers = {};
	int m_iLastSite;
	int m_iCancels;
	bool m_bLastRecovered;
	int m_iObservations;
	bool m_bLastHasSafe;
	vector m_vLastSafe;
	int m_iLastSafeMs;

	override void RequestRescue(int playerId, int site, bool hasSafe, vector safe, int safeMs)
	{
		m_aPlayers.Insert(playerId);
		m_iLastSite = site;
		m_bLastHasSafe = hasSafe;
		m_vLastSafe = safe;
		m_iLastSafeMs = safeMs;
	}

	override void CancelRescue(int playerId, bool recovered = false)
	{
		m_iCancels++;
		m_bLastRecovered = recovered;
	}

	override void ObserveLastSafe(int playerId, vector position)
	{
		m_iObservations++;
	}
}
