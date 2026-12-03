modded class SCR_PlayerController
{
	protected int m_iUTRLastRescue;

	void UTR_SendRescueMove(int rescueId, vector position, float yaw)
	{
		if (Replication.IsServer())
			Rpc(RpcDo_UTR_RescueMove, rescueId, position, yaw);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_UTR_RescueMove(int rescueId, vector position, float yaw)
	{
		if (this != GetGame().GetPlayerController() || rescueId <= m_iUTRLastRescue)
			return;

		m_iUTRLastRescue = rescueId;
		UTR_TunnelMover.MoveLocalPlayer(position, yaw);
	}
}
