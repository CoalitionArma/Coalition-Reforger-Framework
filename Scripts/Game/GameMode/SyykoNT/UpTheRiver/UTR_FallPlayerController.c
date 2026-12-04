modded class SCR_PlayerController
{
	protected int m_iUTRLastRescue;

	void UTR_SendRescueMove(int rescueId, vector position, float yaw)
	{
		if (!Replication.IsServer())
			return;

		IEntity character = GetControlledEntity();
		if (this == GetGame().GetPlayerController())
		{
			UTR_ApplyRescueMove(rescueId, character, position, yaw);
			return;
		}

		if (!character)
			return;
		RplComponent replication = RplComponent.Cast(character.FindComponent(RplComponent));
		if (replication)
			Rpc(RpcDo_UTR_RescueMove, rescueId, replication.Id(), position, yaw);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_UTR_RescueMove(int rescueId, RplId characterId, vector position, float yaw)
	{
		RplComponent replication = RplComponent.Cast(Replication.FindItem(characterId));
		if (replication)
			UTR_ApplyRescueMove(rescueId, replication.GetEntity(), position, yaw);
	}

	protected void UTR_ApplyRescueMove(int rescueId, IEntity target, vector position, float yaw)
	{
		if (this != GetGame().GetPlayerController() || rescueId <= m_iUTRLastRescue)
			return;

		ChimeraCharacter character = ChimeraCharacter.Cast(target);
		if (!character || character != GetControlledEntity())
			return;
		CharacterControllerComponent controller = character.GetCharacterController();
		if (!controller || controller.IsDead())
			return;

		m_iUTRLastRescue = rescueId;
		UTR_TunnelMover.MoveLocalPlayer(position, yaw);
	}
}
