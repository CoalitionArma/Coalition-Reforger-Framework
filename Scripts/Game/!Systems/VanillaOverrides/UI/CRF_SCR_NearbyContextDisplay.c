//------------------------------------------------------------------------------------------------
//! Hides the freelook interaction dots of other characters (and of everything they wear or carry) behind walls.
//! Vanilla only checks for walls on contexts with "LineOfSightCheck 1" in their prefab. Most clothing, weapon and
//! modded character contexts don't have it, so their dots gave away players and AI through walls.
modded class SCR_NearbyContextDisplay
{
	//! How long a wall check result is reused, in ms
	protected static const int CRF_WALL_CHECK_INTERVAL = 100;

	//! Wall check results since the last refresh
	protected ref map<UserActionContext, bool> m_mCRF_HiddenContexts = new map<UserActionContext, bool>();
	protected int m_iCRF_LastWallCheck;

	//------------------------------------------------------------------------------------------------
	override protected void SetVisibleWidgets()
	{
		super.SetVisibleWidgets();

		if (!m_wRoot || m_aCurrentlyUsedWidgets.IsEmpty())
			return;

		// Inspecting an item, vanilla skips the wall check here too
		if (m_InteractionHandlerComponent.GetManualCollectionOverride())
			return;

		int now = System.GetTickCount();
		if (now - m_iCRF_LastWallCheck >= CRF_WALL_CHECK_INTERVAL)
		{
			m_mCRF_HiddenContexts.Clear();
			m_iCRF_LastWallCheck = now;
		}

		// Vanilla shows every used widget again each frame, so the hidden ones have to be hidden again as well
		foreach (Widget w : m_aCurrentlyUsedWidgets)
		{
			if (!w)
				continue;

			SCR_NearbyContextWidgetComponentInteract widgetComp = SCR_NearbyContextWidgetComponentInteract.Cast(w.FindHandler(SCR_NearbyContextWidgetComponentInteract));
			if (!widgetComp)
				continue;

			UserActionContext context = widgetComp.GetAssignedContext();
			// Contexts with the flag have already been checked by vanilla
			if (!context || context.ShouldCheckLineOfSight())
				continue;

			bool hidden;
			if (!m_mCRF_HiddenContexts.Find(context, hidden))
			{
				hidden = CRF_IsBehindWallOnCharacter(context);
				m_mCRF_HiddenContexts.Set(context, hidden);
			}

			if (hidden)
				w.SetVisible(false);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! \return true if the context belongs to another character, or to something on them, and a wall is in the way
	protected bool CRF_IsBehindWallOnCharacter(notnull UserActionContext context)
	{
		BaseUserAction action = context.GetAction(0);
		if (!action)
			return false;

		IEntity actionOwner = action.GetOwner();
		if (!actionOwner)
			return false;

		// Not GetRootParent(), for a character in a vehicle that is the vehicle
		IEntity character = actionOwner;
		while (character && !ChimeraCharacter.Cast(character))
		{
			character = character.GetParent();
		}

		if (!character || character == SCR_PlayerController.GetLocalControlledEntity())
			return false;

		BaseWorld world = character.GetWorld();
		if (!world)
			return false;

		vector cameraTransform[4];
		world.GetCamera(world.GetCurrentCameraId(), cameraTransform);

		return IsObstructed(context.GetOrigin(), cameraTransform[3], world, actionOwner);
	}
}
