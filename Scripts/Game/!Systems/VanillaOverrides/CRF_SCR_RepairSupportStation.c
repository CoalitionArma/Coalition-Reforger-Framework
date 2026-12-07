//! The wrench repairs without supplies, up to its own prefab limit (m_fMaxHealScaled).
//! Repair trucks and repair zones keep their vanilla supply cost.
modded class SCR_RepairSupportStationComponent
{
	//! -1 not checked yet, 0 no, 1 yes
	protected int m_iCRF_IsGadgetStation = -1;

	//------------------------------------------------------------------------------------------------
	//! \return true when this station sits on a gadget such as the wrench
	bool CRF_IsGadgetStation()
	{
		if (m_iCRF_IsGadgetStation < 0)
		{
			IEntity owner = GetOwner();
			if (!owner)
				return false;

			if (!UsesRange() && owner.FindComponent(SCR_SupportStationGadgetComponent))
				m_iCRF_IsGadgetStation = 1;
			else
				m_iCRF_IsGadgetStation = 0;
		}

		return m_iCRF_IsGadgetStation == 1;
	}

	//------------------------------------------------------------------------------------------------
	override bool AreSuppliesEnabled()
	{
		if (CRF_IsGadgetStation())
			return false;

		return super.AreSuppliesEnabled();
	}
}

modded class SCR_RepairAtSupportStationAction
{
	//------------------------------------------------------------------------------------------------
	//! Vanilla skips the held wrench when a station in range has no supplies, so try it here
	protected override SCR_BaseSupportStationComponent GetClosestValidSupportStation(IEntity actionOwner, IEntity actionUser, out ESupportStationReasonInvalid reasonInvalid = 0)
	{
		SCR_BaseSupportStationComponent supportStation = super.GetClosestValidSupportStation(actionOwner, actionUser, reasonInvalid);
		if (supportStation || !m_SupportStationGadget || !AllowGetSupportStationFromGadget())
			return supportStation;

		SCR_BaseSupportStationComponent gadgetStation = m_SupportStationGadget.GetSupportStation(GetSupportStationType());
		if (!gadgetStation)
			return null;

		//~ Locals, so a failed wrench check leaves the other station's reason and cost on the action
		ESupportStationReasonInvalid gadgetReasonInvalid;
		int gadgetSupplies;
		if (!gadgetStation.IsValid(actionOwner, actionUser, this, GetWorldPositionAction(), gadgetReasonInvalid, gadgetSupplies))
			return null;

		m_iSuppliesOnUse = gadgetSupplies;
		return gadgetStation;
	}
}
