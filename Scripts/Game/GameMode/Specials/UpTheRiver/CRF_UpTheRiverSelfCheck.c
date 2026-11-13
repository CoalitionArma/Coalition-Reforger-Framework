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
	protected static void ExpectWave(string name, int cachesDown, CRF_UpTheRiverWavePoint expAttacker, CRF_UpTheRiverWavePoint expDefender)
	{
		CRF_UpTheRiverWavePoint attacker, defender;
		CRF_UpTheRiverGamemodeManager.GetWaveSchedule(cachesDown, attacker, defender);

		Expect(name, attacker == expAttacker && defender == expDefender,
			string.Format("cachesDown=%1 blufor=%2 vc=%3 expected blufor=%4 vc=%5", cachesDown,
				typename.EnumToString(CRF_UpTheRiverWavePoint, attacker), typename.EnumToString(CRF_UpTheRiverWavePoint, defender),
				typename.EnumToString(CRF_UpTheRiverWavePoint, expAttacker), typename.EnumToString(CRF_UpTheRiverWavePoint, expDefender)));
	}

	//------------------------------------------------------------------------------------------------
	protected static void CheckWaveSchedule()
	{
		ExpectWave("wave_before_any_cache", 0, CRF_UpTheRiverWavePoint.NONE, CRF_UpTheRiverWavePoint.NONE);
		ExpectWave("wave_after_cache1", 1, CRF_UpTheRiverWavePoint.ATTACKER_CACHE1, CRF_UpTheRiverWavePoint.DEFENDER_MAIN);
		ExpectWave("wave_after_cache2", 2, CRF_UpTheRiverWavePoint.ATTACKER_CACHE2, CRF_UpTheRiverWavePoint.DEFENDER_PRISON);
		ExpectWave("wave_after_cache3_no_blufor", 3, CRF_UpTheRiverWavePoint.NONE, CRF_UpTheRiverWavePoint.DEFENDER_MAIN);
		ExpectWave("wave_after_extra_cache", 4, CRF_UpTheRiverWavePoint.NONE, CRF_UpTheRiverWavePoint.NONE);
	}
}
