//! Tells CRF_LeaderRespawnWaveComponent when the leader who holds a side's respawn waves may have
//! changed: a player's character died, went unconscious or woke up, or a slot changed hands, role,
//! lock or death state.
//! Event calls only, no subscriptions and no timers. Without the component each call returns at once.
modded class SCR_CharacterControllerComponent
{
	override void OnLifeStateChanged(ECharacterLifeState previousLifeState, ECharacterLifeState newLifeState, bool isJIP)
	{
		super.OnLifeStateChanged(previousLifeState, newLifeState, isJIP);

		// AI characters cannot hold a wave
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

	//! Locking a slot empties it
	override void UpdateSlotLockedState(int slotId, bool isLocked = false)
	{
		super.UpdateSlotLockedState(slotId, isLocked);
		CRF_LeaderRespawnWaveComponent.OnHolderMayHaveChanged();
	}

	//! A Game Master deleting a possession group removes its slots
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

//! Every change of a slot's role goes out through here: the slotting screen and an admin's gear change
modded class COA_RplBroadcastManager
{
	override void UpdateSlotRoleDelta(int slotId, COA_EGearRole role)
	{
		super.UpdateSlotRoleDelta(slotId, role);
		CRF_LeaderRespawnWaveComponent.OnHolderMayHaveChanged();
	}
}
