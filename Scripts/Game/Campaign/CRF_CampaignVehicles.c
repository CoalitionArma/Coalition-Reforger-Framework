//------------------------------------------------------------------------------------------------
//! One vehicle the campaign is watching
class CRF_CampaignVehicleRecord
{
	Vehicle m_Vehicle;									// null once the entity is deleted
	SCR_VehicleDamageManagerComponent m_DamageManager;
	string m_sClass;									// the campaign's vehicle class
	int m_iSide = CRF_ECampaignOwner.NONE;				// NONE until the vehicle's side is known
	bool m_bLost;
}

//------------------------------------------------------------------------------------------------
//! Server: counts the vehicles each side fields in a campaign battle and the ones it loses, by the
//! campaign's vehicle classes, for the result the website settles the motor pools with.
//!  - Every Vehicle in the mission is watched (CRF_VehicleGearscriptManager already lists them all,
//!    Zeus-placed ones included). Nothing is placed or removed here: Zeus fields the hulls.
//!  - A vehicle belongs to the side whose faction it was built for, or failing that to the side of
//!    the first player who gets in. It counts as fielded from that moment.
//!  - A fielded vehicle that is destroyed before the round ends is a lost hull.
//!  - Checked on a timer (TICK_MS), never per frame.
//! The classes are a best guess from the vehicle's simulation, type and editor labels; the game
//! master corrects the numbers on the website before the result is applied.
class CRF_CampaignVehicles
{
	static const string CLASS_LIGHT = "light";
	static const string CLASS_TRUCK = "truck";
	static const string CLASS_REPAIR_TRUCK = "repairTruck";
	static const string CLASS_AMMO_TRUCK = "ammoTruck";
	static const string CLASS_FUEL_TRUCK = "fuelTruck";
	static const string CLASS_MSP = "msp";
	static const string CLASS_GUN_TRUCK = "gunTruck";
	static const string CLASS_APC = "apc";
	static const string CLASS_IFV = "ifv";
	static const string CLASS_TANK = "tank";
	static const string CLASS_TRANSPORT_HELO = "transportHelo";
	static const string CLASS_ATTACK_HELO = "attackHelo";

	protected static const string LOG = "[CRF_Campaign]";
	protected static const int TICK_MS = 5000;

	protected CRF_CampaignComponent m_Campaign;
	protected ref CRF_CampaignForce m_ForceBlufor;
	protected ref CRF_CampaignForce m_ForceOpfor;
	// By entity id: a deleted vehicle leaves no dangling key
	protected ref map<EntityID, ref CRF_CampaignVehicleRecord> m_mRecords = new map<EntityID, ref CRF_CampaignVehicleRecord>();
	protected ref array<ref CRF_CampaignVehicleRecord> m_aRecords = {};
	protected ref map<string, int> m_mFieldedBlufor = new map<string, int>();
	protected ref map<string, int> m_mFieldedOpfor = new map<string, int>();
	protected ref map<string, int> m_mLostBlufor = new map<string, int>();
	protected ref map<string, int> m_mLostOpfor = new map<string, int>();
	protected ref array<int> m_aPlayerIds = {};
	protected ref array<EEditableEntityLabel> m_aLabels = {};
	protected bool m_bRunning;

	//------------------------------------------------------------------------------------------------
	void CRF_CampaignVehicles(CRF_CampaignComponent campaign, CRF_CampaignForce forceBlufor, CRF_CampaignForce forceOpfor)
	{
		m_Campaign = campaign;
		m_ForceBlufor = forceBlufor;
		m_ForceOpfor = forceOpfor;
	}

	//------------------------------------------------------------------------------------------------
	void ~CRF_CampaignVehicles()
	{
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(Tick);
	}

	//------------------------------------------------------------------------------------------------
	void Start()
	{
		if (m_bRunning)
			return;

		m_bRunning = true;
		GetGame().GetCallqueue().CallLater(Tick, TICK_MS, true);
	}

	//------------------------------------------------------------------------------------------------
	//! The round is over: one last look, then the counts are final
	void Stop()
	{
		if (!m_bRunning)
			return;

		Tick();
		m_bRunning = false;
		GetGame().GetCallqueue().Remove(Tick);
	}

	//------------------------------------------------------------------------------------------------
	protected void Tick()
	{
		if (!m_Campaign)
			return;

		WatchNewVehicles();
		ClaimCrewedVehicles();
		CountLosses();
	}

	//------------------------------------------------------------------------------------------------
	//! Vehicles that appeared since the last look
	protected void WatchNewVehicles()
	{
		CRF_VehicleGearscriptManager vehicleManager = CRF_VehicleGearscriptManager.GetInstance();
		if (!vehicleManager)
			return;

		array<Vehicle> vehicles = vehicleManager.GetSpawnedVehicleArray();
		if (!vehicles)
			return;

		foreach (Vehicle vehicle : vehicles)
		{
			if (!vehicle || m_mRecords.Contains(vehicle.GetID()))
				continue;

			CRF_CampaignVehicleRecord record = new CRF_CampaignVehicleRecord();
			record.m_Vehicle = vehicle;
			record.m_sClass = Classify(vehicle);
			record.m_DamageManager = SCR_VehicleDamageManagerComponent.Cast(vehicle.FindComponent(SCR_VehicleDamageManagerComponent));
			m_mRecords.Insert(vehicle.GetID(), record);

			// Static weapons, trailers and the like are not hulls
			if (record.m_sClass.IsEmpty())
				continue;

			m_aRecords.Insert(record);

			// Built for one of the two sides: it is that side's from the start
			FactionAffiliationComponent affiliation = FactionAffiliationComponent.Cast(vehicle.FindComponent(FactionAffiliationComponent));
			if (affiliation)
			{
				int side = m_Campaign.GetSideOfKey(affiliation.GetDefaultFactionKey());
				if (side != CRF_ECampaignOwner.NONE)
					Field(record, side);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	//! A vehicle nobody owns yet goes to the side of the first player found in it
	protected void ClaimCrewedVehicles()
	{
		bool anyUnowned;
		foreach (CRF_CampaignVehicleRecord watched : m_aRecords)
		{
			if (watched.m_Vehicle && watched.m_iSide == CRF_ECampaignOwner.NONE)
			{
				anyUnowned = true;
				break;
			}
		}

		if (!anyUnowned)
			return;

		PlayerManager playerManager = GetGame().GetPlayerManager();
		m_aPlayerIds.Clear();
		playerManager.GetPlayers(m_aPlayerIds);
		foreach (int playerId : m_aPlayerIds)
		{
			ChimeraCharacter character = ChimeraCharacter.Cast(playerManager.GetPlayerControlledEntity(playerId));
			if (!character || !character.IsInVehicle())
				continue;

			CompartmentAccessComponent access = character.GetCompartmentAccessComponent();
			if (!access)
				continue;

			IEntity inside = access.GetVehicleIn(character);
			if (!inside)
				continue;

			// A seat on a turret is a child of the hull
			Vehicle vehicle = Vehicle.Cast(inside);
			if (!vehicle)
				vehicle = Vehicle.Cast(inside.GetRootParent());

			if (!vehicle)
				continue;

			CRF_CampaignVehicleRecord crewed = m_mRecords.Get(vehicle.GetID());
			if (!crewed || crewed.m_sClass.IsEmpty() || crewed.m_iSide != CRF_ECampaignOwner.NONE)
				continue;

			int side = m_Campaign.GetSideOfKey(CRF_RadioTransmissionEvents.GetPlayerFactionKey(playerId));
			if (side != CRF_ECampaignOwner.NONE)
				Field(crewed, side);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void CountLosses()
	{
		foreach (CRF_CampaignVehicleRecord record : m_aRecords)
		{
			if (record.m_bLost || record.m_iSide == CRF_ECampaignOwner.NONE || !record.m_Vehicle || !record.m_DamageManager)
				continue;

			if (record.m_DamageManager.GetState() != EDamageState.DESTROYED)
				continue;

			record.m_bLost = true;
			int lost = Add(LostOf(record.m_iSide), record.m_sClass);
			Print(string.Format("%1 %2 lost a %3 (%4 lost so far)", LOG, SideName(record.m_iSide), record.m_sClass, lost), LogLevel.NORMAL);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void Field(notnull CRF_CampaignVehicleRecord record, int side)
	{
		record.m_iSide = side;
		int fielded = Add(FieldedOf(side), record.m_sClass);

		CRF_CampaignForce force = m_ForceOpfor;
		if (side == CRF_ECampaignOwner.BLUFOR)
			force = m_ForceBlufor;

		int committed;
		if (force)
			committed = force.CommittedHulls(record.m_sClass);

		if (fielded > committed)
		{
			Print(string.Format("%1 %2 has fielded %3 x %4 and committed %5 - over its commitment", LOG, SideName(side), fielded, record.m_sClass, committed), LogLevel.WARNING);
			m_Campaign.NotifyGameMasters(string.Format("[Campaign] %1 is over its commitment: %2 x %3 in the field, %4 committed.", SideName(side), fielded, record.m_sClass, committed));
		}
		else
			Print(string.Format("%1 %2 fielded a %3 (%4 of %5)", LOG, SideName(side), record.m_sClass, fielded, committed), LogLevel.NORMAL);
	}

	//------------------------------------------------------------------------------------------------
	//! The campaign's class for a vehicle, empty for anything that is not a hull
	protected string Classify(notnull Vehicle vehicle)
	{
		bool armed = HasLabel(vehicle, EEditableEntityLabel.TRAIT_ARMED);

		if (vehicle.FindComponent(VehicleHelicopterSimulation))
		{
			// A gunship carries few or no passengers; a transport with door guns still carries a squad
			if (armed && !HasLabel(vehicle, EEditableEntityLabel.TRAIT_PASSENGERS_LARGE))
				return CLASS_ATTACK_HELO;

			return CLASS_TRANSPORT_HELO;
		}

		// Fixed-wing aircraft have no class in the campaign
		if (vehicle.FindComponent(VehicleFixedWingSimulation))
			return "";

		bool tracked = vehicle.FindComponent(VehicleTrackedSimulation) != null;
		bool wheeled = vehicle.FindComponent(VehicleWheeledSimulation) != null;
		if (!tracked && !wheeled)
			return "";

		EVehicleType type = vehicle.m_eVehicleType;
		if (type == EVehicleType.MORTAR)
			return "";

		if (tracked)
		{
			// Tracked troop carriers (BMP, M113) are typed APC; a tracked hull without that is a tank
			if (type == EVehicleType.APC)
				return CLASS_IFV;

			return CLASS_TANK;
		}

		if (type == EVehicleType.APC)
			return CLASS_APC;

		// The truck family, by what the prefab says it is; the labels catch a mod that left the type at its default.
		// The command truck is the mobile spawn point.
		if (type == EVehicleType.COMM_TRUCK)
			return CLASS_MSP;

		if (type == EVehicleType.REPAIR || HasLabel(vehicle, EEditableEntityLabel.TRAIT_REPAIRING))
			return CLASS_REPAIR_TRUCK;

		if (type == EVehicleType.FUEL_TRUCK || HasLabel(vehicle, EEditableEntityLabel.TRAIT_REFUELING))
			return CLASS_FUEL_TRUCK;

		if (type == EVehicleType.SUPPLY_TRUCK || type == EVehicleType.ARSENAL || HasLabel(vehicle, EEditableEntityLabel.TRAIT_REARMING))
			return CLASS_AMMO_TRUCK;

		if (armed)
			return CLASS_GUN_TRUCK;

		if (type == EVehicleType.TRUCK)
			return CLASS_TRUCK;

		return CLASS_LIGHT;
	}

	//------------------------------------------------------------------------------------------------
	protected bool HasLabel(notnull Vehicle vehicle, EEditableEntityLabel label)
	{
		SCR_EditableEntityComponent editable = SCR_EditableEntityComponent.Cast(vehicle.FindComponent(SCR_EditableEntityComponent));
		if (!editable)
			return false;

		SCR_EditableEntityUIInfo info = SCR_EditableEntityUIInfo.Cast(editable.GetInfo());
		if (!info)
			return false;

		m_aLabels.Clear();
		info.GetEntityLabels(m_aLabels);
		return m_aLabels.Contains(label);
	}

	//------------------------------------------------------------------------------------------------
	protected int Add(notnull map<string, int> counts, string vehicleClass)
	{
		int count = counts.Get(vehicleClass) + 1;
		counts.Set(vehicleClass, count);
		return count;
	}

	//------------------------------------------------------------------------------------------------
	protected map<string, int> FieldedOf(int side)
	{
		if (side == CRF_ECampaignOwner.BLUFOR)
			return m_mFieldedBlufor;

		return m_mFieldedOpfor;
	}

	//------------------------------------------------------------------------------------------------
	protected map<string, int> LostOf(int side)
	{
		if (side == CRF_ECampaignOwner.BLUFOR)
			return m_mLostBlufor;

		return m_mLostOpfor;
	}

	//------------------------------------------------------------------------------------------------
	protected string SideName(int side)
	{
		if (side == CRF_ECampaignOwner.BLUFOR)
			return "BLUFOR";

		return "OPFOR";
	}

	//------------------------------------------------------------------------------------------------
	//! {"BLUFOR":{"apc":1},"OPFOR":{}} for the result
	string FieldedJson()
	{
		return string.Format("{\"BLUFOR\":%1,\"OPFOR\":%2}", CountsJson(m_mFieldedBlufor), CountsJson(m_mFieldedOpfor));
	}

	//------------------------------------------------------------------------------------------------
	string LostJson()
	{
		return string.Format("{\"BLUFOR\":%1,\"OPFOR\":%2}", CountsJson(m_mLostBlufor), CountsJson(m_mLostOpfor));
	}

	//------------------------------------------------------------------------------------------------
	//! ["apc|1"] for the checkpoint file
	string LostListJson(int side)
	{
		map<string, int> lost = LostOf(side);
		string json = "[";
		foreach (string vehicleClass, int count : lost)
		{
			if (json.Length() > 1)
				json += ",";

			json += CRF_RallyJson.Str(vehicleClass + "|" + count.ToString());
		}

		return json + "]";
	}

	//------------------------------------------------------------------------------------------------
	//! After a restart: hulls lost before it are lost. They count as fielded too, and the ones that were
	//! still alive count again when the game master places them.
	//! \param[in] losses "<vehicle class>|<count>"
	void RestoreLosses(int side, array<string> losses)
	{
		if (!losses)
			return;

		array<string> parts = {};
		foreach (string loss : losses)
		{
			parts.Clear();
			loss.Split("|", parts, false);
			if (parts.Count() < 2)
				continue;

			int lost = parts[1].ToInt();
			if (lost <= 0)
				continue;

			map<string, int> lostCounts = LostOf(side);
			map<string, int> fieldedCounts = FieldedOf(side);
			lostCounts.Set(parts[0], lostCounts.Get(parts[0]) + lost);
			fieldedCounts.Set(parts[0], fieldedCounts.Get(parts[0]) + lost);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected string CountsJson(notnull map<string, int> counts)
	{
		string json = "{";
		foreach (string vehicleClass, int count : counts)
		{
			if (json.Length() > 1)
				json += ",";

			json += string.Format("\"%1\":%2", vehicleClass, count);
		}

		return json + "}";
	}

	//------------------------------------------------------------------------------------------------
	//! "apc 1 of 2 fielded, 1 lost; light 3 of 2 fielded" for the game master
	string StatusText(int side)
	{
		map<string, int> fielded = FieldedOf(side);
		map<string, int> lost = LostOf(side);
		CRF_CampaignForce force = m_ForceOpfor;
		if (side == CRF_ECampaignOwner.BLUFOR)
			force = m_ForceBlufor;

		// Every class the side committed or fielded
		array<string> classes = {};
		if (force)
		{
			foreach (CRF_CampaignForceItem item : force.m_aHulls)
				classes.Insert(item.m_sKey);
		}

		foreach (string fieldedClass, int fieldedCount : fielded)
		{
			if (!classes.Contains(fieldedClass))
				classes.Insert(fieldedClass);
		}

		if (classes.IsEmpty())
			return "no vehicles";

		string text;
		foreach (string vehicleClass : classes)
		{
			if (!text.IsEmpty())
				text += "; ";

			int committed = 0;
			if (force)
				committed = force.CommittedHulls(vehicleClass);

			text += string.Format("%1 %2 of %3 fielded", vehicleClass, fielded.Get(vehicleClass), committed);
			if (lost.Get(vehicleClass) > 0)
				text += string.Format(", %1 lost", lost.Get(vehicleClass));
		}

		return text;
	}
}
