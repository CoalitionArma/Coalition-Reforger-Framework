//------------------------------------------------------------------------------------
// CRF Logistics - vehicle side.
//
// Every vehicle has this component through the CRF override of Prefabs/Vehicles/Core/Vehicle_Base.et,
// together with a CRF_LogisticsUnloadAction. It holds the cargo (CRF_LogisticsCargoComponent entities)
// loaded into the vehicle. Cargo comes out in reverse order: the crate loaded last is unloaded first.
//
// Cargo space is counted in units. A crate takes CRF_LogisticsCargoComponent.m_iCargoSize units (1 by
// default). A vehicle's space comes from its size unless the prefab sets Cargo Capacity:
// a jeep carries 1-2 crates, a truck or transport helicopter up to 8.
//
// The server owns the cargo list. Clients only get what the actions show: how much is loaded and the
// name of the crate that comes out next.
//------------------------------------------------------------------------------------
[ComponentEditorProps(category: "CRF/Logistics", description: "Lets this vehicle carry CRF Logistics cargo")]
class CRF_LogisticsVehicleComponentClass : ScriptComponentClass
{
}

class CRF_LogisticsVehicleComponent : ScriptComponent
{
	//! A crate can be loaded when the vehicle's origin is within this distance of it
	static const float LOAD_RANGE = 10;

	//! Loading and unloading need the vehicle slower than this (m/s)
	static const float MAX_SPEED = 1.5;

	//! Vehicle volume (m3) per unit of cargo space, when the space comes from the vehicle's size
	static const float VOLUME_PER_UNIT = 8;

	//! Anything smaller than this (m3) carries no cargo unless its prefab says so
	static const float MIN_VOLUME = 6;

	static const int MAX_AUTO_CAPACITY = 8;

	//! How far behind the player an unloaded crate is put down
	static const float UNLOAD_DISTANCE = 1.5;

	[Attribute("-1", UIWidgets.EditBox, "Cargo space in units. -1: from the size of the vehicle. 0: this vehicle carries no cargo", params: "-1 100 1")]
	protected int m_iCargoCapacity;

	[RplProp()]
	protected int m_iCargoUsed;

	[RplProp()]
	protected int m_iCargoCount;

	[RplProp()]
	protected string m_sNextCargoName;

	// Server only, in loading order
	protected ref array<RplId> m_aCargo = {};

	protected int m_iResolvedCapacity = -1;

	//------------------------------------------------------------------------------------------------
	//! Cargo space of this vehicle in units. The same on server and clients.
	int GetCapacity()
	{
		if (m_iResolvedCapacity >= 0)
			return m_iResolvedCapacity;

		if (m_iCargoCapacity >= 0)
		{
			m_iResolvedCapacity = m_iCargoCapacity;
			return m_iResolvedCapacity;
		}

		vector mins, maxs;
		GetOwner().GetBounds(mins, maxs);
		vector size = maxs - mins;
		float volume = size[0] * size[1] * size[2];
		if (volume < MIN_VOLUME)
		{
			m_iResolvedCapacity = 0;
			return m_iResolvedCapacity;
		}

		int units = Math.Round(volume / VOLUME_PER_UNIT);
		m_iResolvedCapacity = Math.ClampInt(units, 1, MAX_AUTO_CAPACITY);

		return m_iResolvedCapacity;
	}

	//------------------------------------------------------------------------------------------------
	int GetFreeSpace()
	{
		return GetCapacity() - m_iCargoUsed;
	}

	//------------------------------------------------------------------------------------------------
	int GetCargoCount()
	{
		return m_iCargoCount;
	}

	//------------------------------------------------------------------------------------------------
	//! Name of the crate that is unloaded next. Can be a localisation key.
	string GetNextCargoName()
	{
		return m_sNextCargoName;
	}

	//------------------------------------------------------------------------------------------------
	//! Name of the vehicle for the action texts. Can be a localisation key.
	string GetVehicleName()
	{
		SCR_EditableEntityComponent editable = SCR_EditableEntityComponent.Cast(GetOwner().FindComponent(SCR_EditableEntityComponent));
		if (editable)
		{
			string name = editable.GetDisplayName();
			if (!name.IsEmpty())
				return name;
		}

		return "vehicle";
	}

	//------------------------------------------------------------------------------------------------
	bool IsMoving()
	{
		Physics physics = GetOwner().GetPhysics();
		if (!physics)
			return false;

		return physics.GetVelocity().LengthSq() > MAX_SPEED * MAX_SPEED;
	}

	//------------------------------------------------------------------------------------------------
	bool HasSpaceFor(notnull CRF_LogisticsCargoComponent cargo)
	{
		return GetFreeSpace() >= cargo.GetCargoSize();
	}

	//------------------------------------------------------------------------------------------------
	//! Nearest vehicle to position that can take the crate now.
	//! \param[out] foundFull true when a vehicle is in range but none has the space
	static CRF_LogisticsVehicleComponent FindVehicleFor(notnull CRF_LogisticsCargoComponent cargo, vector position, out bool foundFull)
	{
		CRF_LogisticsVehicleQuery query = new CRF_LogisticsVehicleQuery();
		return query.Find(cargo, position, foundFull);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: load the crate into this vehicle
	bool Load_S(notnull CRF_LogisticsCargoComponent cargo)
	{
		if (!Replication.IsServer() || !cargo.IsLoadable() || cargo.IsLoaded() || IsMoving() || !HasSpaceFor(cargo))
			return false;

		RplId cargoId = cargo.GetRplId();
		if (cargoId == RplId.Invalid())
			return false;

		cargo.Load_S();
		m_aCargo.Insert(cargoId);
		RefreshCargoState_S();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: unload the crate loaded last and put it down behind the player, away from the vehicle
	bool UnloadNext_S(notnull IEntity user)
	{
		if (!Replication.IsServer() || IsMoving())
			return false;

		// Skip crates that no longer exist
		CRF_LogisticsCargoComponent cargo;
		while (!cargo && !m_aCargo.IsEmpty())
		{
			int last = m_aCargo.Count() - 1;
			cargo = GetCargo(m_aCargo[last]);
			m_aCargo.Remove(last);
		}

		if (cargo)
		{
			vector transform[4];
			GetDropTransform(GetOwner(), user, transform);
			cargo.Unload_S(transform);
		}

		RefreshCargoState_S();
		return cargo != null;
	}

	//------------------------------------------------------------------------------------------------
	protected CRF_LogisticsCargoComponent GetCargo(RplId cargoId)
	{
		RplComponent rpl = RplComponent.Cast(Replication.FindItem(cargoId));
		if (!rpl || !rpl.GetEntity())
			return null;

		return CRF_LogisticsCargoComponent.Cast(rpl.GetEntity().FindComponent(CRF_LogisticsCargoComponent));
	}

	//------------------------------------------------------------------------------------------------
	//! Where something taken off a vehicle is put down: upright, on the surface under a point
	//! UNLOAD_DISTANCE behind the player as seen from the vehicle
	static void GetDropTransform(notnull IEntity owner, notnull IEntity user, out vector transform[4])
	{
		vector userPosition = user.GetOrigin();
		vector direction = userPosition - owner.GetOrigin();
		direction[1] = 0;
		if (direction.LengthSq() < 0.01)
			direction = vector.Forward;

		direction.Normalize();
		vector position = userPosition + direction * UNLOAD_DISTANCE;

		// Surface under that point: a deck, a floor or a bridge counts, the vehicle and the player do not
		TraceParam trace = new TraceParam();
		trace.Start = position + Vector(0, 1.5, 0);
		trace.End = position - Vector(0, 10, 0);
		trace.Flags = TraceFlags.WORLD | TraceFlags.ENTS;
		array<IEntity> excluded = {};
		excluded.Insert(owner);
		excluded.Insert(user);
		trace.ExcludeArray = excluded;

		BaseWorld world = owner.GetWorld();
		float hit = world.TraceMove(trace, null);
		if (hit < 1)
			position = trace.Start + (trace.End - trace.Start) * hit;
		else
			position[1] = world.GetSurfaceY(position[0], position[2]);

		Math3D.AnglesToMatrix(Vector(direction.ToYaw(), 0, 0), transform);
		transform[3] = position;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: rebuild what the clients see from the cargo list
	protected void RefreshCargoState_S()
	{
		int used;
		string nextName;
		for (int i = m_aCargo.Count() - 1; i >= 0; i--)
		{
			CRF_LogisticsCargoComponent cargo = GetCargo(m_aCargo[i]);
			if (!cargo)
			{
				m_aCargo.Remove(i);
				continue;
			}

			used += cargo.GetCargoSize();
			if (nextName.IsEmpty())
				nextName = cargo.GetCargoName();
		}

		m_iCargoUsed = used;
		m_iCargoCount = m_aCargo.Count();
		m_sNextCargoName = nextName;
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	//! Cargo goes with the vehicle when the vehicle is deleted
	override protected void OnDelete(IEntity owner)
	{
		super.OnDelete(owner);

		if (m_aCargo.IsEmpty() || !Replication.IsServer() || !GetGame() || !GetGame().GetCallqueue())
			return;

		array<RplId> cargo = {};
		cargo.Copy(m_aCargo);
		m_aCargo.Clear();
		GetGame().GetCallqueue().CallLater(DeleteCargo_S, 0, false, cargo);
	}

	//------------------------------------------------------------------------------------------------
	protected static void DeleteCargo_S(array<RplId> cargo)
	{
		foreach (RplId cargoId : cargo)
		{
			RplComponent rpl = RplComponent.Cast(Replication.FindItem(cargoId));
			if (rpl && rpl.GetEntity())
				SCR_EntityHelper.DeleteEntityAndChildren(rpl.GetEntity());
		}
	}
}

//------------------------------------------------------------------------------------
//! One search for a vehicle that can take a crate (QueryEntitiesBySphere needs an instance callback)
class CRF_LogisticsVehicleQuery
{
	protected CRF_LogisticsCargoComponent m_Cargo;
	protected vector m_vPosition;
	protected CRF_LogisticsVehicleComponent m_Best;
	protected float m_fBestDistanceSq;
	protected bool m_bFoundFull;

	//------------------------------------------------------------------------------------------------
	CRF_LogisticsVehicleComponent Find(notnull CRF_LogisticsCargoComponent cargo, vector position, out bool foundFull)
	{
		m_Cargo = cargo;
		m_vPosition = position;
		m_Best = null;
		m_bFoundFull = false;

		BaseWorld world = cargo.GetOwner().GetWorld();
		if (world)
			world.QueryEntitiesBySphere(position, CRF_LogisticsVehicleComponent.LOAD_RANGE, AddEntity);

		foundFull = m_bFoundFull && !m_Best;
		return m_Best;
	}

	//------------------------------------------------------------------------------------------------
	protected bool AddEntity(IEntity entity)
	{
		if (!Vehicle.Cast(entity))
			return true;

		CRF_LogisticsVehicleComponent vehicle = CRF_LogisticsVehicleComponent.Cast(entity.FindComponent(CRF_LogisticsVehicleComponent));
		if (!vehicle || vehicle.GetCapacity() <= 0)
			return true;

		float distanceSq = vector.DistanceSq(entity.GetOrigin(), m_vPosition);
		if (distanceSq > CRF_LogisticsVehicleComponent.LOAD_RANGE * CRF_LogisticsVehicleComponent.LOAD_RANGE)
			return true;

		if (!vehicle.HasSpaceFor(m_Cargo))
		{
			m_bFoundFull = true;
			return true;
		}

		if (!m_Best || distanceSq < m_fBestDistanceSq)
		{
			m_Best = vehicle;
			m_fBestDistanceSq = distanceSq;
		}

		return true;
	}
}
