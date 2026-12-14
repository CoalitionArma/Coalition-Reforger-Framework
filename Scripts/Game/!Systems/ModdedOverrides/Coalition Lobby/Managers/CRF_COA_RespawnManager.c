	
modded class COA_RespawnManager 
{
	//------------------------------------------------------------------------------------------------
	override void WaveRespawnTimer()
	{
		// Client-side: Just update local timer display
		if (!Replication.IsServer())
		{
			// Timer value already updated via replication
			// Update local display time if needed
			if (m_iRespawnWaveCurrentTime == 0)
			{
				m_iLocalTimeToRespawn = m_iCurrentTimeToRespawn;
			}
			return;
		}
		
		// Server-side: Update timer and trigger replication
		if (m_Gamemode.m_GamemodeState != COA_EGamemodeState.GAME)
			return;

		m_iRespawnWaveCurrentTime--;
		
		if (m_iRespawnWaveCurrentTime == 0)
		{
			m_iRespawnWaveCurrentTime = m_iCurrentTimeToRespawn;
			m_iLocalTimeToRespawn = m_iCurrentTimeToRespawn;

			RespawnAllVehicles();
		}

		if (!m_bSuppressReplication)
			Replication.BumpMe();
	}
	
	
	//------------------------------------------------------------------------------------------------
	// Respawn switched mid-mission: the leader respawn wave component warns if it is now on
	override void ToggleRespawn()
	{
		super.ToggleRespawn();
		CRF_LeaderRespawnWaveComponent.OnLobbyRespawnChanged();
	}

	override void SetRespawnEnabled(bool enabled)
	{
		super.SetRespawnEnabled(enabled);
		CRF_LeaderRespawnWaveComponent.OnLobbyRespawnChanged();
	}

	//------------------------------------------------------------------------------------------------
	override void RespawnSide(FactionKey faction)
	{
		// Read before the Lobby takes the vehicles' tickets: what the side can afford is decided on this amount
		int ticketsBefore = GetFactionTickets(faction);
		super.RespawnSide(faction);

		RespawnSideVehicles(faction, ticketsBefore);
	}
    
    //------------------------------------------------------------------------------------------------
	void RespawnAllVehicles()
	{
		//Makes my life 20x easier
		array<string> factionKeys = {"BLUFOR", "OPFOR", "INDFOR", "CIV"};
		foreach (string faction: factionKeys)
			RespawnSideVehicles(faction);
	}

	//------------------------------------------------------------------------------------------------
	//! Queue every eligible vehicle spawner for this faction.
	//!
	//! This used to call CRF_VehicleGearscriptManager.SpawnVehicle() directly in the loop, so a side
	//! respawn spawned every matching vehicle in a single frame - and RespawnAllVehicles() runs on
	//! every respawn wave, so that burst repeated all mission rather than only at start.
	//! It now enqueues, and the manager drains a couple per tick.
	//!
	//! RespawnAllVehicles() previously duplicated this body verbatim; it now just calls this per
	//! faction, so the two paths cannot drift apart.
	//! \param factionTickets the side's tickets before any were taken for this respawn; left out, its tickets now
	void RespawnSideVehicles(FactionKey faction, int factionTickets = int.MIN)
	{
		if (factionTickets == int.MIN)
			factionTickets = GetFactionTickets(faction);

		CRF_VehicleGearscriptManager gearscriptManager = CRF_VehicleGearscriptManager.GetInstance();
		if (!gearscriptManager)
			return;

		if (!m_aVehicleSpawners)
			return;

		//Vehicle respawn logic (without additional ticket operations)
		foreach (COA_VehicleSpawner vehicle: m_aVehicleSpawners)
		{
			if (!vehicle || vehicle.m_sFactionKey != faction)
				continue;

			// Not enough tickets. -1 is unlimited and 0 means tickets are not used: both are enough.
			// The same test the Lobby uses when it takes the tickets, so none are taken for a vehicle skipped here.
			if (factionTickets > 0 && factionTickets < vehicle.m_iTicketsPerRespawn)
				continue;

			// Resolved through replication rather than the raw m_eVehicle pointer, which the engine
			// does not null when the entity is deleted - see CRF_VehicleGearscriptManager.SetVehicleGearById().
			// This loop runs every respawn wave over every registered spawner, so a stale m_eVehicle
			// here would eventually race a deletion and dereference freed memory.
			IEntity vehicleEntity;
			if (vehicle.m_VehicleRplId.IsValid())
			{
				RplComponent vehicleRpl = RplComponent.Cast(Replication.FindItem(vehicle.m_VehicleRplId));
				if (vehicleRpl)
					vehicleEntity = vehicleRpl.GetEntity();
			}

			//Is the vehicle non existant anymore
			if (!vehicleEntity)
			{
				// Only the side-respawn flavour of spawner respawns from here. Note the original
				// fell through to the FindComponent() call below when m_eVehicle was null and
				// m_bShouldRespawnOnSideRespawn was false - a straight null dereference.
				if (vehicle.m_bShouldRespawnOnSideRespawn)
					gearscriptManager.QueueSpawn(vehicle);

				continue;
			}

			//Vehicle is not vehicling wth
			SCR_VehicleDamageManagerComponent vehicleDamageManager = SCR_VehicleDamageManagerComponent.Cast(vehicleEntity.FindComponent(SCR_VehicleDamageManagerComponent));
			if (!vehicleDamageManager)
				continue;

			if (vehicleDamageManager.GetState() != EDamageState.DESTROYED)
				continue;

			//Vehicle is destroyed respawn it.
			gearscriptManager.QueueSpawn(vehicle);
		}
	}
}