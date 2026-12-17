//------------------------------------------------------------------------------------
// CRF Logistics - user actions.
//
// CRF_LogisticsLoadAction    on a crate with CRF_LogisticsCargoComponent: "Load into <vehicle>".
//                            Takes the nearest vehicle within CRF_LogisticsVehicleComponent.LOAD_RANGE
//                            that has the space.
// CRF_LogisticsUnloadAction  on every vehicle (Vehicle_Base.et override): "Unload <crate>". Shown only
//                            while the vehicle carries cargo. Puts the crate down behind the player.
//
// Both run on the server (no local effect, no broadcast): the server picks the vehicle and the place
// itself from where the crate, the vehicle and the player are.
//------------------------------------------------------------------------------------
class CRF_LogisticsLoadAction : ScriptedUserAction
{
	//! The vehicle search runs this often while the action is on screen (ms)
	protected static const float SEARCH_INTERVAL = 500;

	protected CRF_LogisticsCargoComponent m_Cargo;
	protected CRF_LogisticsVehicleComponent m_Target;
	protected bool m_bTargetFull;
	protected float m_fNextSearch;

	//------------------------------------------------------------------------------------------------
	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_Cargo = CRF_LogisticsCargoComponent.Cast(pOwnerEntity.FindComponent(CRF_LogisticsCargoComponent));
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBeShownScript(IEntity user)
	{
		if (!m_Cargo || !m_Cargo.IsLoadable() || m_Cargo.IsLoaded())
			return false;

		ChimeraCharacter character = ChimeraCharacter.Cast(user);
		return character && !character.IsInVehicle();
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBePerformedScript(IEntity user)
	{
		UpdateTarget();
		if (!m_Target)
		{
			if (m_bTargetFull)
				SetCannotPerformReason("No cargo space left");
			else
				SetCannotPerformReason("No vehicle nearby");

			return false;
		}

		if (m_Target.IsMoving())
		{
			SetCannotPerformReason("Vehicle is moving");
			return false;
		}

		return true;
	}

	//------------------------------------------------------------------------------------------------
	override bool GetActionNameScript(out string outName)
	{
		if (m_Target)
			outName = WidgetManager.Translate("Load into %1", m_Target.GetVehicleName());
		else
			outName = "Load into vehicle";

		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Server
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!Replication.IsServer() || !m_Cargo || !m_Cargo.IsLoadable() || m_Cargo.IsLoaded())
			return;

		bool foundFull;
		CRF_LogisticsVehicleComponent vehicle = CRF_LogisticsVehicleComponent.FindVehicleFor(m_Cargo, pOwnerEntity.GetOrigin(), foundFull);
		if (vehicle)
			vehicle.Load_S(m_Cargo);
	}

	//------------------------------------------------------------------------------------------------
	//! Look for a vehicle every SEARCH_INTERVAL, not on every frame the action is on screen
	protected void UpdateTarget()
	{
		float now = GetGame().GetWorld().GetWorldTime();
		if (now < m_fNextSearch)
			return;

		m_fNextSearch = now + SEARCH_INTERVAL;
		m_Target = CRF_LogisticsVehicleComponent.FindVehicleFor(m_Cargo, GetOwner().GetOrigin(), m_bTargetFull);
	}

	//------------------------------------------------------------------------------------------------
	override bool HasLocalEffectOnlyScript()
	{
		return false;
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBroadcastScript()
	{
		return false;
	}
}

//------------------------------------------------------------------------------------
class CRF_LogisticsUnloadAction : ScriptedUserAction
{
	protected CRF_LogisticsVehicleComponent m_Vehicle;

	//------------------------------------------------------------------------------------------------
	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_Vehicle = CRF_LogisticsVehicleComponent.Cast(pOwnerEntity.FindComponent(CRF_LogisticsVehicleComponent));
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBeShownScript(IEntity user)
	{
		if (!m_Vehicle || m_Vehicle.GetCargoCount() <= 0)
			return false;

		ChimeraCharacter character = ChimeraCharacter.Cast(user);
		return character && !character.IsInVehicle();
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBePerformedScript(IEntity user)
	{
		if (m_Vehicle.IsMoving())
		{
			SetCannotPerformReason("Vehicle is moving");
			return false;
		}

		return true;
	}

	//------------------------------------------------------------------------------------------------
	override bool GetActionNameScript(out string outName)
	{
		if (!m_Vehicle)
			return false;

		int remaining = m_Vehicle.GetCargoCount() - 1;
		if (remaining > 0)
			outName = WidgetManager.Translate("Unload %1 (%2 more loaded)", m_Vehicle.GetNextCargoName(), remaining.ToString());
		else
			outName = WidgetManager.Translate("Unload %1", m_Vehicle.GetNextCargoName());

		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Server
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!Replication.IsServer() || !m_Vehicle || !pUserEntity)
			return;

		m_Vehicle.UnloadNext_S(pUserEntity);
	}

	//------------------------------------------------------------------------------------------------
	override bool HasLocalEffectOnlyScript()
	{
		return false;
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBroadcastScript()
	{
		return false;
	}
}
