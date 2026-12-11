//------------------------------------------------------------------------------------
// UTR_BoatFuel: every mission boat starts with a full tank.
//
// The boat prefabs ship with a part-filled tank (SYK PBR 450 of 600, SYK Sampan 60 of 80, both
// 75 percent), and COA_VehicleSpawner has no fuel setting. This server-side poll looks at the
// vehicle each boat spawner currently holds and fills its tanks on first spawn and every respawn.
//------------------------------------------------------------------------------------
class UTR_BoatFuel
{
	protected static const float FULL_TANK = 1.0;
	protected static const float FULL_TOLERANCE = 0.999;

	protected ref array<string> m_aNames = {};
	protected ref array<COA_VehicleSpawner> m_aSpawners = {};
	protected ref array<RplId> m_aFilledIds = {};
	protected ref array<string> m_aWarned = {};

	//------------------------------------------------------------------------------------------------
	void UTR_BoatFuel()
	{
		BuildNames(m_aNames);
		foreach (string name : m_aNames)
		{
			m_aFilledIds.Insert(RplId.Invalid());
			m_aSpawners.Insert(null);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Entity names of every boat spawner in the mission layers
	static void BuildNames(notnull array<string> names)
	{
		names.Insert("utr_pbr_1");
		names.Insert("utr_pbr_2");
		names.Insert("utr_pbr_3");
		names.Insert("utr_pbr_4");
		names.Insert("utr_pbr_5");
		names.Insert("utr_pbr_6");
		names.Insert("utr_sampan_vc_5");
		names.Insert("utr_sampan_vc_6");
		names.Insert("utr_sampan_vc_7");
		names.Insert("utr_sampan_vc_8");
		names.Insert("utr_sampan_exfil_1");
		names.Insert("utr_sampan_exfil_2");
		names.Insert("utr_sampan_exfil_3");
		names.Insert("utr_sampan_exfil_4");
		names.Insert("utr_sampan_exfil_5");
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
			COA_VehicleSpawner spawner = m_aSpawners[i];
			if (!spawner || spawner.IsDeleted() || spawner.GetName() != name)
			{
				if (m_aWarned.Contains(name))
					continue;

				spawner = COA_VehicleSpawner.Cast(world.FindEntityByName(name));
				m_aSpawners[i] = spawner;
			}
			if (!spawner || spawner.IsDeleted())
			{
				UTR_ThunderAmmo.MarkWarned(m_aWarned, name);
				continue;
			}

			RplId id = spawner.m_VehicleRplId;
			if (!id.IsValid() || m_aFilledIds[i] == id)
				continue;

			RplComponent rpl = RplComponent.Cast(Replication.FindItem(id));
			if (!rpl)
				continue;

			IEntity vehicle = rpl.GetEntity();
			if (!vehicle || vehicle.IsDeleted())
				continue;

			if (FillTanks(vehicle))
				m_aFilledIds[i] = id;
		}
	}

	//------------------------------------------------------------------------------------------------
	protected bool FillTanks(notnull IEntity vehicle)
	{
		SCR_FuelManagerComponent fuelManager = SCR_FuelManagerComponent.Cast(vehicle.FindComponent(SCR_FuelManagerComponent));
		if (!fuelManager)
			return false;

		fuelManager.SetTotalFuelPercentage(FULL_TANK);
		return IsFull(fuelManager.GetTotalFuel(), fuelManager.GetTotalMaxFuel());
	}
}
