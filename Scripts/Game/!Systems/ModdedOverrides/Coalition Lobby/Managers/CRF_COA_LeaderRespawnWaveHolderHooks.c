//! Tells CRF_LeaderRespawnWaveComponent when the leader who holds a side's respawn waves may have
//! changed: a character died, went unconscious or woke up, or a slot changed hands or its death state.
//! Event calls only, no subscriptions and no timers. Without the component each call returns at once.
modded class SCR_CharacterControllerComponent
{
	override void OnLifeStateChanged(ECharacterLifeState previousLifeState, ECharacterLifeState newLifeState, bool isJIP)
	{
		super.OnLifeStateChanged(previousLifeState, newLifeState, isJIP);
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

	override void ForceUpdateSlotPlayerID(int slotId, int newPlayerId)
	{
		super.ForceUpdateSlotPlayerID(slotId, newPlayerId);
		CRF_LeaderRespawnWaveComponent.OnHolderMayHaveChanged();
	}
}
