//------------------------------------------------------------------------------------------------
//! CRF Fortify: lets the fortify hammer (CRF_FortifyToolComponent) use vanilla's item placement
//! preview for its ghost, and carries its requests to the server.
//!
//! Vanilla's component lives on the player controller and already draws, moves and validates a
//! preview every frame for mines and deployables. The hammer hands it a ghost and a placeable
//! component (CRF_BeginFortify); from then on vanilla does the work. Three things differ:
//!  - the confirm click asks the server to spawn the selected object instead of dropping an item
//!    from the inventory (StartPlaceItem, the same hook ACE's trenches use for the E-tool)
//!  - when vanilla drops the preview by itself (weapon drawn, vehicle entered, death, Game Master
//!    opened), the hammer is told so its own state follows (DisablePreview)
//!  - vanilla must never start its own preview for the hammer, which would show a ghost hammer
//!    (TogglePreview)
//!  - objects with m_bFreePlacement skip vanilla's ground snap, distance and tilt checks
//!    (UseXYZPlacement -> CRF_UseFreePlacement)
modded class SCR_ItemPlacementComponent
{
	protected CRF_FortifyToolComponent m_CRF_FortifyTool;
	protected ref TraceParam m_CRF_FreeTrace = new TraceParam();

	//------------------------------------------------------------------------------------------------
	//! Owner: start showing the hammer's ghost
	void CRF_BeginFortify(notnull CRF_FortifyToolComponent tool, notnull SCR_PlaceableItemComponent placeable, notnull IEntity ghost)
	{
		// Whatever was being previewed before goes first
		if (m_PreviewEntity || m_CRF_FortifyTool)
			DisablePreview();

		m_CRF_FortifyTool = tool;
		SetPlaceableItemComponent(placeable);
		SetPlacedItem(tool.GetOwner());
		SetPreviewEntity(ghost, true);
		EnablePlacement(true);
	}

	//------------------------------------------------------------------------------------------------
	//! Owner: the hammer is done with its ghost
	void CRF_EndFortify(notnull CRF_FortifyToolComponent tool)
	{
		if (m_CRF_FortifyTool != tool)
			return;

		// Cleared first, so DisablePreview below does not report back to the hammer
		m_CRF_FortifyTool = null;
		DisablePreview();
		SetPlacedItem(null);
	}

	//------------------------------------------------------------------------------------------------
	override void DisablePreview()
	{
		CRF_FortifyToolComponent tool = m_CRF_FortifyTool;
		m_CRF_FortifyTool = null;

		super.DisablePreview();

		if (!tool)
			return;

		// Otherwise vanilla would preview the hammer itself the next time it re-enables placement
		SetPlacedItem(null);
		tool.OnPlacementAborted();
	}

	//------------------------------------------------------------------------------------------------
	override protected void TogglePreview(IEntity weapon)
	{
		if (weapon && weapon.FindComponent(CRF_FortifyToolComponent))
		{
			DisablePreview();
			return;
		}

		super.TogglePreview(weapon);
	}

	//------------------------------------------------------------------------------------------------
	override void UseXYZPlacement(IEntity owner, float maxPlacementDistance, vector cameraMat[4])
	{
		if (m_CRF_FortifyTool && m_CRF_FortifyTool.IsFreePlacement())
			CRF_UseFreePlacement(owner, cameraMat);
		else
			super.UseXYZPlacement(owner, maxPlacementDistance, cameraMat);
	}

	//------------------------------------------------------------------------------------------------
	//! Hold the ghost along the aim at the object's free distance, or at the first surface in the way.
	//! No ground snap, no tilt or distance rejection; m_eCantPlaceReason was reset by the caller.
	protected void CRF_UseFreePlacement(IEntity owner, vector cameraMat[4])
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(SCR_PlayerController.GetLocalControlledEntity());
		if (!character || !m_PreviewEntity || !m_PlaceableItem)
			return;

		m_CRF_FreeTrace.Start = character.EyePosition();
		m_CRF_FreeTrace.End = m_CRF_FreeTrace.Start + cameraMat[2] * m_CRF_FortifyTool.GetFreeDistance();
		m_CRF_FreeTrace.Flags = TraceFlags.WORLD | TraceFlags.ENTS;
		m_CRF_FreeTrace.Exclude = character;
		m_CRF_FreeTrace.LayerMask = EPhysicsLayerPresets.Projectile;
		float traceDistance = owner.GetWorld().TraceMove(m_CRF_FreeTrace, FilterCallback);

		m_PreviewEntity.GetTransform(m_vCurrentMat);
		m_vCurrentMat[3] = m_CRF_FreeTrace.Start + (m_CRF_FreeTrace.End - m_CRF_FreeTrace.Start) * traceDistance;
		m_vCurrentMat[1] = vector.Up;

		vector matCopy[4] = m_vCurrentMat;
		m_PlaceableItem.OverridePreviewTransform(this, matCopy);
		m_PreviewEntity.SetTransform(matCopy);
		m_PreviewEntity.Update();

		m_PlaceableItem.OverrideSpaceValidation(this, m_vCurrentMat, m_eCantPlaceReason);
	}

	//------------------------------------------------------------------------------------------------
	//! The confirm click. With the hammer's ghost up, ask the server for the object.
	override protected void StartPlaceItem()
	{
		if (!m_CRF_FortifyTool)
		{
			super.StartPlaceItem();
			return;
		}

		if (m_eCantPlaceReason > 0)
		{
			SCR_NotificationsComponent.SendLocal(m_eCantPlaceReason);
			return;
		}

		CRF_FortifyToolComponent tool = m_CRF_FortifyTool;
		int objectIndex = tool.GetSelectedObject();
		bool green = tool.IsSelectedGreen();
		vector transform[4];
		tool.GetPlaceTransform(transform);

		// For a timed build this ends the preview, so everything needed was read above
		if (!tool.ConfirmPlace())
			return;

		Rpc(RpcAsk_CRF_FortifyPlace, objectIndex, green, transform);
	}

	//------------------------------------------------------------------------------------------------
	//! Owner: ask the server to remove a fortification
	void CRF_RequestFortifyRemove(RplId objectId)
	{
		Rpc(RpcAsk_CRF_FortifyRemove, objectId);
	}

	//------------------------------------------------------------------------------------------------
	//! Owner: ask the server to call off the timed build in progress
	void CRF_RequestFortifyCancel()
	{
		Rpc(RpcAsk_CRF_FortifyCancel);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: tell this player how their request went
	void CRF_SendFortifyResult(CRF_EFortifyResult result, int objectIndex, int value)
	{
		Rpc(RpcDo_CRF_FortifyResult, result, objectIndex, value);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_CRF_FortifyPlace(int objectIndex, bool green, vector transform[4])
	{
		SCR_PlayerController controller = SCR_PlayerController.Cast(GetOwner());
		CRF_FortifyManagerComponent manager = CRF_FortifyManagerComponent.GetInstance();
		if (!controller || !manager)
			return;

		manager.RequestPlace(controller, objectIndex, green, transform);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_CRF_FortifyRemove(RplId objectId)
	{
		SCR_PlayerController controller = SCR_PlayerController.Cast(GetOwner());
		CRF_FortifyManagerComponent manager = CRF_FortifyManagerComponent.GetInstance();
		if (!controller || !manager)
			return;

		manager.RequestRemove(controller, objectId);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_CRF_FortifyCancel()
	{
		SCR_PlayerController controller = SCR_PlayerController.Cast(GetOwner());
		CRF_FortifyManagerComponent manager = CRF_FortifyManagerComponent.GetInstance();
		if (!controller || !manager)
			return;

		manager.RequestCancel(controller);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_CRF_FortifyResult(int result, int objectIndex, int value)
	{
		CRF_FortifyToolComponent.OnResult(result, objectIndex, value);
	}
}
