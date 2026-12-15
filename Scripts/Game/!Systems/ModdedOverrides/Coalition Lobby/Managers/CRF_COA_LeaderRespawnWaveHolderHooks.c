modded class SCR_CharacterControllerComponent
{
	override void OnLifeStateChanged(ECharacterLifeState previousLifeState, ECharacterLifeState newLifeState, bool isJIP)
	{
		super.OnLifeStateChanged(previousLifeState, newLifeState, isJIP);

		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (CRF_LeaderRespawnWaveComponent.TakesOverAutoWaves() && playerManager && GetOwner() && playerManager.GetPlayerIdFromControlledEntity(GetOwner()) > 0)
			CRF_LeaderRespawnWaveComponent.OnHolderMayHaveChanged();
	}
}

modded class COA_SlottingManager
{
	override void UpdateSlotDeathState(int slotId, bool input)
	{
		super.UpdateSlotDeathState(slotId, input);
		CRF_LeaderRespawnWaveComponent.OnHolderMayHaveChanged();
	}

	override void UpdateSlotPlayerID(int slotId, int playerId = -1)
	{
		super.UpdateSlotPlayerID(slotId, playerId);
		CRF_LeaderRespawnWaveComponent.OnHolderMayHaveChanged();
	}

	override void UpdateSlotLockedState(int slotId, bool isLocked = false)
	{
		super.UpdateSlotLockedState(slotId, isLocked);
		CRF_LeaderRespawnWaveComponent.OnHolderMayHaveChanged();
	}

	override protected void RemoveSlot(int slotId)
	{
		super.RemoveSlot(slotId);
		CRF_LeaderRespawnWaveComponent.OnHolderMayHaveChanged();
	}

	override void ForceUpdateSlotPlayerID(int slotId, int newPlayerId)
	{
		super.ForceUpdateSlotPlayerID(slotId, newPlayerId);
		CRF_LeaderRespawnWaveComponent.OnHolderMayHaveChanged();
	}
}

modded class COA_RplBroadcastManager
{
	override void UpdateSlotRoleDelta(int slotId, COA_EGearRole role)
	{
		super.UpdateSlotRoleDelta(slotId, role);
		CRF_LeaderRespawnWaveComponent.OnHolderMayHaveChanged();
	}
}
