class CRF_VehicleRearmAction: ScriptedUserAction
{
	IEntity m_ArsenalPoint;
	IEntity m_ClosestTruck;
	string m_CurrentMessage;

	// The vehicle search runs once a second while the action is on screen, not every frame
	protected static const float SEARCH_INTERVAL = 1000;
	protected float m_fNextSearch;

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_ArsenalPoint = pOwnerEntity;
		m_CurrentMessage = "Open Rearm Vehicle Menu";
	}
	
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		CRF_SupplyArsenalVehicle menu = CRF_SupplyArsenalVehicle.Cast(GetGame().GetMenuManager().OpenMenu(ChimeraMenuPreset.CRF_SupplyArsenalVehicle));
		menu.m_Truck = pOwnerEntity.GetRootParent();
		RplComponent rplComp = RplComponent.Cast(pOwnerEntity.FindComponent(RplComponent));
		if (!rplComp)
			return;
		
		COA_PlayerRplToAuthorityManager.GetInstance().RequestSupplyUpdate(rplComp.Id());
	}
	
	override bool CanBePerformedScript(IEntity user)
	{
		IEntity truck = GetNearestVehicle();
		if (!truck)
		{
			m_CurrentMessage = "No Vehicle in Range";
			return false;
		}
		else
		{
			m_CurrentMessage = "Open Rearm Vehicle Menu";
			return true;
		}
	}
	
	override bool GetActionNameScript(out string outName)
	{
		outName = m_CurrentMessage;
		return true;
	}
	
	override bool CanBeShownScript(IEntity user)
	{
		return true;
	}
	
	override bool HasLocalEffectOnlyScript()
	{
		return true;
	}
	
	IEntity GetNearestVehicle()
	{
		float now = GetGame().GetWorld().GetWorldTime();
		if (now < m_fNextSearch)
			return m_ClosestTruck;

		m_fNextSearch = now + SEARCH_INTERVAL;
		m_ClosestTruck = null;
		GetGame().GetWorld().QueryEntitiesBySphere(m_ArsenalPoint.GetOrigin(), 50, FindTruckCallback, null);
		return m_ClosestTruck;
	}
	
	bool FindTruckCallback(IEntity entity)
	{
		if (Vehicle.Cast(entity))
		{
			if (!m_ClosestTruck)
			{
				m_ClosestTruck = entity;
				return true;
			}
				
			if (vector.Distance(m_ClosestTruck.GetOrigin(), m_ArsenalPoint.GetOrigin()) > vector.Distance(entity.GetOrigin(), m_ArsenalPoint.GetOrigin()))
				m_ClosestTruck = entity;
			
			return true;
		}
			
		return true;
	}
}