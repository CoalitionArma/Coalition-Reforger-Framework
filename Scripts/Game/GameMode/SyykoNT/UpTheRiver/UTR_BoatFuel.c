//------------------------------------------------------------------------------------
// UTR_BoatFuel: every mission boat starts with a full tank.
//
// The boat prefabs ship with a part-filled tank (SYK PBR 450 of 600, SYK Sampan 60 of 80, both
// 75 percent), and COA_VehicleSpawner has no fuel setting. This server-side poll looks at the
// vehicle each boat spawner currently holds and, the first time it sees a new vehicle (the
// first spawn and every respawn), fills its tanks to 100 percent and logs one line.
// Only the poll and the fill touch the world; the name list and the decision rules are pure
// so the self-check can run them without one.
//------------------------------------------------------------------------------------
class UTR_BoatFuel
{
	protected static const string LOG = "[UTR_FUEL]";
	protected static const float FULL_TANK = 1.0;
	protected static const float FULL_TOLERANCE = 0.999;
	protected static const int PBR_COUNT = 6;
	protected static const int SAMPAN_VC_COUNT = 8;
	protected static const int SAMPAN_EXFIL_COUNT = 5;

	protected ref array<string> m_aNames = {};
	protected ref array<string> m_aFilledKeys = {};		//!< Replication id of the vehicle already filled for each name, "" before the first fill
	protected ref array<string> m_aWarned = {};

	//------------------------------------------------------------------------------------------------
	void UTR_BoatFuel()
	{
		BuildNames(m_aNames);
		foreach (string name : m_aNames)
		{
			m_aFilledKeys.Insert("");
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Entity names of every boat spawner in the mission layers
	static void BuildNames(notnull array<string> names)
	{
		AddNames(names, "utr_pbr_", PBR_COUNT);
		AddNames(names, "utr_sampan_vc_", SAMPAN_VC_COUNT);
		AddNames(names, "utr_sampan_exfil_", SAMPAN_EXFIL_COUNT);
	}

	//------------------------------------------------------------------------------------------------
	protected static void AddNames(notnull array<string> names, string prefix, int count)
	{
		for (int i = 1; i <= count; i++)
		{
			names.Insert(prefix + i.ToString());
		}
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] filledKey Replication id text of the last vehicle filled for this spawner, "" if none
	//! \param[in] currentKey Replication id text of the vehicle the spawner holds now, "" if none
	//! \return True when the spawner holds a vehicle that has not been filled yet
	static bool NeedsFill(string filledKey, string currentKey)
	{
		return !currentKey.IsEmpty() && currentKey != filledKey;
	}

	//------------------------------------------------------------------------------------------------
	static bool IsFull(float fuel, float maxFuel)
	{
		return maxFuel > 0 && fuel >= maxFuel * FULL_TOLERANCE;
	}

	//------------------------------------------------------------------------------------------------
	//! Percent as a whole number for the log line
	static int Percent(float fuel, float maxFuel)
	{
		if (maxFuel <= 0)
			return 0;

		return Math.Round(100 * fuel / maxFuel);
	}

	//------------------------------------------------------------------------------------------------
	//! One pass over every boat spawner. Server only.
	void Poll()
	{
		BaseWorld world = GetGame().GetWorld();
		if (!world)
			return;

		foreach (int i, string name : m_aNames)
		{
			COA_VehicleSpawner spawner = COA_VehicleSpawner.Cast(world.FindEntityByName(name));
			if (!spawner)
			{
				if (UTR_ThunderAmmo.MarkWarned(m_aWarned, name))
					Print(string.Format("%1 Boat spawner '%2' not found; its boat gets no fuel fill.", LOG, name), LogLevel.WARNING);

				continue;
			}

			if (!spawner.m_VehicleRplId.IsValid())
				continue;

			string key = spawner.m_VehicleRplId.AsString();
			if (!NeedsFill(m_aFilledKeys[i], key))
				continue;

			RplComponent rpl = RplComponent.Cast(Replication.FindItem(spawner.m_VehicleRplId));
			if (!rpl)
				continue;

			IEntity vehicle = rpl.GetEntity();
			if (!vehicle || vehicle.IsDeleted())
				continue;

			// Whatever the result, this vehicle is not tried again
			m_aFilledKeys[i] = key;
			FillTanks(vehicle, name);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void FillTanks(notnull IEntity vehicle, string name)
	{
		SCR_FuelManagerComponent fuelManager = SCR_FuelManagerComponent.Cast(vehicle.FindComponent(SCR_FuelManagerComponent));
		if (!fuelManager)
		{
			Print(string.Format("%1 Boat '%2' has no fuel manager; nothing filled.", LOG, name), LogLevel.WARNING);
			return;
		}

		float fuelBefore, maxFuel, shareBefore;
		fuelManager.GetTotalValuesOfFuelNodes(fuelBefore, maxFuel, shareBefore);

		fuelManager.SetTotalFuelPercentage(FULL_TANK);

		float fuelAfter, maxAfter, shareAfter;
		fuelManager.GetTotalValuesOfFuelNodes(fuelAfter, maxAfter, shareAfter);

		string prefabName = "";
		EntityPrefabData prefabData = vehicle.GetPrefabData();
		if (prefabData)
			prefabName = UTR_ThunderAmmo.ShortName(prefabData.GetPrefabName());

		LogLevel level = LogLevel.NORMAL;
		if (!IsFull(fuelAfter, maxAfter))
			level = LogLevel.WARNING;

		Print(string.Format("%1 %2 (%3) fuel %4 of %5 (%6 percent) -> %7 of %8 (%9 percent)", LOG, name, prefabName, fuelBefore, maxFuel, Percent(fuelBefore, maxFuel), fuelAfter, maxAfter, Percent(fuelAfter, maxAfter)), level);
	}
}
