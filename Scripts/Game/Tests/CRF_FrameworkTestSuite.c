#ifdef WORKBENCH

//------------------------------------------------------------------------------------------------
//! Suite for framework tests that need a loaded world and a live COA_Gamemode.
//!
//! Run it:
//!   Workbench  - put the cursor in a test case class (or in this suite) and press F4.
//!   Headless   - ArmaReforgerSteam.exe -autotest CRF_FrameworkTestSuite
//!                Results land in autotest.log.
//!
//! The suite boots the world below before any case runs, so cases can assume the
//! world exists but must NOT assume the gamemode has finished initialising -
//! poll for that in the Main step, which re-runs each frame until it returns true.
//!
//! Everything here is WORKBENCH-only and never ships to a server.
//------------------------------------------------------------------------------------------------
class CRF_FrameworkTestSuite : SCR_AutotestSuiteBase
{
	//! Arland lobby test world. Swap for another mission world to validate that one instead.
	static const ResourceName TEST_WORLD = "{06EB09DA0FBAD133}Worlds/Arland/COA_LobbyTestWorld.ent";

	//------------------------------------------------------------------------------------------------
	override ResourceName GetWorldFile()
	{
		return TEST_WORLD;
	}
}

//------------------------------------------------------------------------------------------------
//! Shared helpers for framework test cases.
//------------------------------------------------------------------------------------------------
class CRF_TestHelper
{
	//------------------------------------------------------------------------------------------------
	//! Faction keys the framework configures gearscripts for.
	static void GetFactionKeys(out notnull array<string> keys)
	{
		keys.Clear();
		keys.Insert("BLUFOR");
		keys.Insert("OPFOR");
		keys.Insert("INDFOR");
		keys.Insert("CIV");
	}

	//------------------------------------------------------------------------------------------------
	//! True when a ResourceName points at a config the engine can actually open.
	//!
	//! Mirrors how COA_SlottingMenu and COA_GearscriptManager load gearscripts, so
	//! a renamed or deleted config fails here instead of in a live mission.
	static bool CanLoadContainer(ResourceName resource)
	{
		if (resource.IsEmpty())
			return false;

		Resource holder = BaseContainerTools.LoadContainer(resource);
		if (!holder || !holder.IsValid())
			return false;

		BaseResourceObject object = holder.GetResource();
		if (!object)
			return false;

		return object.ToBaseContainer() != null;
	}
}

//------------------------------------------------------------------------------------------------
//! Leader respawn wave: who holds a side's waves (CRF_LeaderRespawnWaveComponent.PickHolder).
//! Pure logic, so it needs neither the gamemode nor the component in the world.
//------------------------------------------------------------------------------------------------
[Test(suite: CRF_FrameworkTestSuite, timeoutMs: 60000)]
class CRF_Test_LeaderRespawnWave_HolderRule : SCR_AutotestCaseBase
{
	[TestStep(TestStage.Main)]
	bool Execute()
	{
		// The default ticked roles
		int mask = CRF_ELeaderRespawnWaveRole.COMPANY_COMMANDER | CRF_ELeaderRespawnWaveRole.FIRST_SERGEANT | CRF_ELeaderRespawnWaveRole.PLATOON_LEADER | CRF_ELeaderRespawnWaveRole.PLATOON_SERGEANT | CRF_ELeaderRespawnWaveRole.SQUAD_LEAD;
		AssertTrue(mask == 143, "The default role mask in the component attribute (143) no longer matches the role enum");
		AssertTrue(CRF_LeaderRespawnWaveComponent.IsRoleTicked(COA_EGearRole.SQUAD_LEAD, mask), "Squad lead should be ticked by default");
		AssertTrue(!CRF_LeaderRespawnWaveComponent.IsRoleTicked(COA_EGearRole.MEDICAL_OFFICER, mask), "Medical officer should not be ticked by default");
		AssertTrue(!CRF_LeaderRespawnWaveComponent.IsRoleTicked(COA_EGearRole.RIFLEMAN, 2047), "A non-leadership role can never be ticked");
		AssertTrue(!CRF_LeaderRespawnWaveComponent.IsRoleTicked(COA_EGearRole.UNARMED, 2047), "UNARMED can never be ticked");

		// Player 10: squad lead in slot 1. Player 20: platoon leader in slot 5. Player 30: squad lead in slot 3.
		// Player 40: rifleman in slot 2. An empty company commander slot 9.
		array<int> roles = {COA_EGearRole.SQUAD_LEAD, COA_EGearRole.PLATOON_LEADER, COA_EGearRole.SQUAD_LEAD, COA_EGearRole.RIFLEMAN, COA_EGearRole.COMPANY_COMMANDER};
		array<int> slotIds = {1, 5, 3, 2, 9};
		array<int> playerIds = {10, 20, 30, 40, 0};
		array<bool> dead = {false, false, false, false, false};

		AssertTrue(CRF_LeaderRespawnWaveComponent.PickHolder(roles, slotIds, playerIds, dead, mask, true) == 20, "The platoon leader outranks the squad leads; the empty commander slot is skipped");

		dead[1] = true;
		AssertTrue(CRF_LeaderRespawnWaveComponent.PickHolder(roles, slotIds, playerIds, dead, mask, true) == 10, "Leader dead, pass down on: the squad lead in the lower slot holds the waves");
		AssertTrue(CRF_LeaderRespawnWaveComponent.PickHolder(roles, slotIds, playerIds, dead, mask, false) == 0, "Leader dead, pass down off: nobody holds the waves");

		dead[0] = true;
		AssertTrue(CRF_LeaderRespawnWaveComponent.PickHolder(roles, slotIds, playerIds, dead, mask, true) == 30, "Next in line is the other squad lead");

		dead[2] = true;
		AssertTrue(CRF_LeaderRespawnWaveComponent.PickHolder(roles, slotIds, playerIds, dead, mask, true) == 40, "Every ticked leader dead, pass down on: the rifleman, the highest-ranking player alive");
		AssertTrue(CRF_LeaderRespawnWaveComponent.PickHolder(roles, slotIds, playerIds, dead, mask, false) == 0, "Every ticked leader dead, pass down off: nobody, never the rifleman");

		dead[1] = false;
		AssertTrue(CRF_LeaderRespawnWaveComponent.PickHolder(roles, slotIds, playerIds, dead, mask, false) == 20, "Pass down off: the top leader holds the waves while alive");
		AssertTrue(CRF_LeaderRespawnWaveComponent.PickHolder(roles, slotIds, playerIds, dead, CRF_ELeaderRespawnWaveRole.SQUAD_LEAD, true) == 20, "Only squad leads ticked and both dead: the highest-ranking player alive, here the platoon leader");

		dead[1] = true;
		dead[3] = true;
		AssertTrue(CRF_LeaderRespawnWaveComponent.PickHolder(roles, slotIds, playerIds, dead, mask, true) == 0, "Everybody dead: nobody");

		return true;
	}
}

//------------------------------------------------------------------------------------------------
//! Leader respawn wave: a rule's counter (CRF_LeaderRespawnWaveRule.Count) reaches its amount
//! once, or every time, and counts each side on its own.
//------------------------------------------------------------------------------------------------
[Test(suite: CRF_FrameworkTestSuite, timeoutMs: 60000)]
class CRF_Test_LeaderRespawnWave_RuleCounters : SCR_AutotestCaseBase
{
	[TestStep(TestStage.Main)]
	bool Execute()
	{
		CRF_LeaderRespawnWaveRule once = new CRF_LeaderRespawnWaveRule();
		once.m_iAmount = 3;
		once.m_iRepeat = 0;
		AssertTrue(!once.Count(0) && !once.Count(0), "Amount 3: nothing on the first two");
		AssertTrue(once.Count(0), "Amount 3: reached on the third");
		AssertTrue(!once.Count(0) && !once.Count(0) && !once.Count(0), "Once: never again for that side");
		AssertTrue(!once.Count(1) && !once.Count(1) && once.Count(1), "Each side has its own count");

		CRF_LeaderRespawnWaveRule repeating = new CRF_LeaderRespawnWaveRule();
		repeating.m_iAmount = 2;
		repeating.m_iRepeat = 1;
		AssertTrue(!repeating.Count(2) && repeating.Count(2), "Repeating: reached on the second");
		AssertTrue(!repeating.Count(2) && repeating.Count(2), "Repeating: and on the fourth");

		CRF_LeaderRespawnWaveRule single = new CRF_LeaderRespawnWaveRule();
		single.m_iAmount = 1;
		single.m_iRepeat = 1;
		AssertTrue(single.Count(3) && single.Count(3), "Amount 1, repeating: every time");

		CRF_LeaderRespawnWaveRule sides = new CRF_LeaderRespawnWaveRule();
		sides.m_iSide = 0;
		AssertTrue(sides.GetSideMask() == 15, "Every side is all four bits");
		sides.m_iSide = CRF_ELeaderRespawnWaveSide.OPFOR;
		AssertTrue(sides.GetSideMask() == 2, "A single side is its own bit");

		sides.m_eEvent = CRF_ELeaderRespawnWaveEvent.CACHE_DESTROYED;
		AssertTrue(sides.GetEventName() == CRF_GamemodeEvents.CACHE_DESTROYED, "Cache rule listens to the cache event");
		sides.m_eEvent = CRF_ELeaderRespawnWaveEvent.CUSTOM_EVENT;
		sides.m_sName = "BridgeBlown";
		AssertTrue(sides.GetEventName() == "BridgeBlown", "Custom rule listens to its typed name");
		sides.m_eEvent = CRF_ELeaderRespawnWaveEvent.TIMER;
		AssertTrue(sides.GetEventName().IsEmpty(), "A timer rule listens to no event");

		return true;
	}
}

#endif
