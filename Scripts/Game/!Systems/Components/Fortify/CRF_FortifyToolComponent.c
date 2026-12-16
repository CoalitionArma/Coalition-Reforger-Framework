//------------------------------------------------------------------------------------
// CRF_FortifyToolComponent: client side of the fortify hammer (Prefabs/Items/Equipment/Tools/CRF_FortifyHammer.et)
//
// Inputs: GadgetActivate -> ActivateAction (menu / cancel ghost / cancel timed build), CharacterPlaceItem -> the modded
// SCR_ItemPlacementComponent's StartPlaceItem, CRF_FortifyRotateLeft/Right, CRF_FortifyRemove.
// Their control hints come from Configs/ControlHints/AvailableActions.conf + CRF_FortifyHintCondition.
//
// The ghost is drawn and validated by vanilla's SCR_ItemPlacementComponent (same route as ACE's
// trenches): the hammer hands it a preview entity and CRF_FortifyPlaceableComponent, which adds the
// rotation and the fortify checks. The modded SCR_ItemPlacementComponent
// (CRF_Fortify_SCR_ItemPlacementComponent.c) turns the confirm click into a request to
// CRF_FortifyManagerComponent on the server.
//------------------------------------------------------------------------------------

class CRF_FortifyToolComponentClass : SCR_GadgetComponentClass {}

class CRF_FortifyToolComponent : SCR_GadgetComponent
{
	[Attribute("15", UIWidgets.EditBox, "Degrees one mouse wheel step turns the ghost", params: "1 90 1", category: "Fortify")]
	protected float m_fRotationStep;

	protected static const string ACTION_ROTATE_LEFT = "CRF_FortifyRotateLeft";
	protected static const string ACTION_ROTATE_RIGHT = "CRF_FortifyRotateRight";
	protected static const string ACTION_REMOVE = "CRF_FortifyRemove";

	protected static const ResourceName MATERIAL_GHOST = "{56EBF5038622AC95}Assets/Conflict/CanBuild.emat";
	protected static const ResourceName MATERIAL_BUILDING = "{8FBC3A6E946F056E}Common/Materials/Default_Transparent.emat";

	protected static const string HINT_TITLE = "Fortify";
	protected static const ResourceName PROGRESS_LAYOUT = "{C0A11F0271F1B003}UI/layouts/HUD/Fortify/CRF_FortifyProgress.layout";
	protected static const int PROGRESS_INTERVAL = 50;	//!< ms between two updates of the progress bar
	protected static const float REMOVE_REACH = 8;

	//! The hammer the local player has in hand, if any
	protected static CRF_FortifyToolComponent s_LocalTool;
	//! Ghost left standing where a timed build is going up
	protected static IEntity s_BuildGhost;
	//! What the local player is waiting on the server for (-1 = nothing)
	protected static int s_iAwaitedObject = -1;
	protected static int s_iAwaitToken;
	//! The fortify menu's switch: build the green look of the objects that have one. Kept for the session.
	protected static bool s_bGreen;

	// Progress bar of a timed build
	protected static Widget s_wProgress;
	protected static ProgressBarWidget s_wProgressBar;
	protected static TextWidget s_wProgressTime;
	protected static float s_fProgressStart;		//!< world time, ms
	protected static float s_fProgressLength;		//!< ms
	protected static int s_iProgressSeconds = -1;	//!< seconds left as last written to the widget

	protected bool m_bInHand;			//!< in the local player's hand
	protected bool m_bPlacing;
	protected int m_iObject = -1;		//!< selected object (index into the manager's list)
	protected bool m_bGreen;			//!< the ghost shows the object's green look
	protected int m_iBudgetIndex = -1;
	protected float m_fYaw;				//!< player's rotation on top of the camera direction, degrees
	protected vector m_vPlaceTransform[4];
	protected bool m_bAlignToSurface = true;
	protected bool m_bFreePlacement;	//!< held in the air along the aim instead of snapped to the ground
	protected float m_fFreeDistance = 3;
	protected int m_iResumeObject = -1;	//!< object to go back to once a timed build is done

	//===================================================================================
	// GADGET
	//===================================================================================

	override EGadgetType GetType()
	{
		return EGadgetType.SPECIALIST_ITEM;
	}

	override protected void ModeSwitch(EGadgetMode mode, IEntity charOwner)
	{
		super.ModeSwitch(mode, charOwner);

		if (mode != EGadgetMode.IN_HAND || !charOwner || charOwner != SCR_PlayerController.GetLocalControlledEntity())
			return;

		m_bInHand = true;
		s_LocalTool = this;
		GetGame().GetInputManager().AddActionListener(ACTION_REMOVE, EActionTrigger.DOWN, OnRemoveAction);

		CRF_FortifyManagerComponent manager = CRF_FortifyManagerComponent.GetInstance();
		if (!manager)
			return;

		if (!manager.IsOpen())
			ShowHint("Fortifying is over for this mission.", 4);
	}

	override protected void ModeClear(EGadgetMode mode)
	{
		super.ModeClear(mode);

		if (!m_bInHand)
			return;

		m_bInHand = false;
		m_iResumeObject = -1;
		StopPlacing();

		GetGame().GetInputManager().RemoveActionListener(ACTION_REMOVE, EActionTrigger.DOWN, OnRemoveAction);
		if (s_LocalTool == this)
			s_LocalTool = null;
	}

	override void OnDelete(IEntity owner)
	{
		if (m_bInHand && GetGame() && GetGame().GetInputManager())
		{
			StopPlacing();
			GetGame().GetInputManager().RemoveActionListener(ACTION_REMOVE, EActionTrigger.DOWN, OnRemoveAction);
		}

		if (s_LocalTool == this)
			s_LocalTool = null;

		super.OnDelete(owner);
	}

	//! Gadget key: cancel the ghost, call off the build in progress, or open the menu
	override void ActivateAction()
	{
		if (!m_bInHand)
			return;

		if (m_bPlacing)
		{
			StopPlacing();
			return;
		}

		if (s_iAwaitedObject >= 0)
		{
			CancelBuild();
			return;
		}

		CRF_FortifyManagerComponent manager = CRF_FortifyManagerComponent.GetInstance();
		if (!manager)
		{
			ShowHint("This mission has no fortifications to build.", 4);
			return;
		}

		if (!manager.IsOpen())
		{
			ShowHint("Fortifying is over for this mission.", 4);
			return;
		}

		if (manager.FindLocalBudget() < 0)
		{
			ShowHint("Your side has no fortification budget.", 4);
			return;
		}

		CRF_FortifyMenu.Open(this);
	}

	//! Ask the server to call off the timed build. The bar and the ghost go with its answer (OnResult).
	protected void CancelBuild()
	{
		m_iResumeObject = -1;

		PlayerController controller = GetGame().GetPlayerController();
		if (!controller)
			return;

		SCR_ItemPlacementComponent placement = SCR_ItemPlacementComponent.Cast(controller.FindComponent(SCR_ItemPlacementComponent));
		if (placement)
			placement.CRF_RequestFortifyCancel();
	}

	//===================================================================================
	// PLACING
	//===================================================================================

	bool IsPlacing()
	{
		return m_bPlacing;
	}

	static bool IsGreen()
	{
		return s_bGreen;
	}

	//! From the fortify menu's switch
	static void SetGreen(bool green)
	{
		s_bGreen = green;
	}

	//! Is the local player waiting for something they placed to go up?
	static bool IsBuilding()
	{
		return s_iAwaitedObject >= 0;
	}

	//! From the menu: show the ghost of this object
	void SelectObject(int objectIndex)
	{
		if (!m_bInHand)
			return;

		StopPlacing();
		StartPlacing(objectIndex);
	}

	protected void StartPlacing(int objectIndex)
	{
		CRF_FortifyManagerComponent manager = CRF_FortifyManagerComponent.GetInstance();
		if (!manager || !manager.IsOpen())
			return;

		CRF_FortifyObject object = manager.GetObject(objectIndex);
		if (!object)
			return;

		PlayerController controller = GetGame().GetPlayerController();
		if (!controller)
			return;

		SCR_ItemPlacementComponent placement = SCR_ItemPlacementComponent.Cast(controller.FindComponent(SCR_ItemPlacementComponent));
		CRF_FortifyPlaceableComponent placeable = CRF_FortifyPlaceableComponent.Cast(GetOwner().FindComponent(CRF_FortifyPlaceableComponent));
		if (!placement || !placeable)
			return;

		IEntity ghost = SpawnGhost(manager.GetObjectPrefab(objectIndex, s_bGreen), MATERIAL_GHOST);
		if (!ghost)
		{
			ShowHint("That object cannot be shown.", 3);
			return;
		}

		m_iObject = objectIndex;
		m_bGreen = s_bGreen;
		m_iBudgetIndex = manager.FindLocalBudget();
		m_bAlignToSurface = object.m_bAlignToSurface;
		m_bFreePlacement = object.m_bFreePlacement;
		m_fFreeDistance = object.m_fFreeDistance;
		m_fYaw = 0;
		m_bPlacing = true;
		Math3D.MatrixIdentity4(m_vPlaceTransform);

		placeable.SetTool(this);
		placeable.SetGhost(ghost);
		placement.CRF_BeginFortify(this, placeable, ghost);

		InputManager inputManager = GetGame().GetInputManager();
		inputManager.AddActionListener(ACTION_ROTATE_LEFT, EActionTrigger.VALUE, OnRotateLeft);
		inputManager.AddActionListener(ACTION_ROTATE_RIGHT, EActionTrigger.VALUE, OnRotateRight);
	}

	//! Drop the ghost. Safe to call when there is none.
	void StopPlacing()
	{
		if (!m_bPlacing)
			return;

		m_bPlacing = false;

		InputManager inputManager = GetGame().GetInputManager();
		if (inputManager)
		{
			inputManager.RemoveActionListener(ACTION_ROTATE_LEFT, EActionTrigger.VALUE, OnRotateLeft);
			inputManager.RemoveActionListener(ACTION_ROTATE_RIGHT, EActionTrigger.VALUE, OnRotateRight);
		}

		CRF_FortifyPlaceableComponent placeable = CRF_FortifyPlaceableComponent.Cast(GetOwner().FindComponent(CRF_FortifyPlaceableComponent));
		if (placeable)
			placeable.SetTool(null);

		PlayerController controller = GetGame().GetPlayerController();
		if (!controller)
			return;

		SCR_ItemPlacementComponent placement = SCR_ItemPlacementComponent.Cast(controller.FindComponent(SCR_ItemPlacementComponent));
		if (placement)
			placement.CRF_EndFortify(this);
	}

	//! Vanilla dropped the preview on its own (weapon drawn, vehicle entered, death, Game Master opened...)
	void OnPlacementAborted()
	{
		if (!m_bPlacing)
			return;

		// The placement component already let go of us: only our own state is left to clear
		m_bPlacing = false;

		InputManager inputManager = GetGame().GetInputManager();
		if (inputManager)
		{
			inputManager.RemoveActionListener(ACTION_ROTATE_LEFT, EActionTrigger.VALUE, OnRotateLeft);
			inputManager.RemoveActionListener(ACTION_ROTATE_RIGHT, EActionTrigger.VALUE, OnRotateRight);
		}

		CRF_FortifyPlaceableComponent placeable = CRF_FortifyPlaceableComponent.Cast(GetOwner().FindComponent(CRF_FortifyPlaceableComponent));
		if (placeable)
			placeable.SetTool(null);
	}

	//! The wheel reports a signed amount on both actions: each one only acts on its own direction
	protected void OnRotateLeft(float value = 0.0, EActionTrigger reason = 0, string actionName = string.Empty)
	{
		if (value < 0.001)
			return;

		m_fYaw = Math.Repeat(m_fYaw - m_fRotationStep, 360);
	}

	protected void OnRotateRight(float value = 0.0, EActionTrigger reason = 0, string actionName = string.Empty)
	{
		if (value < 0.001)
			return;

		m_fYaw = Math.Repeat(m_fYaw + m_fRotationStep, 360);
	}

	//! From CRF_FortifyPlaceableComponent, each time vanilla moves the ghost: turn the spot vanilla
	//! found (position + ground normal) into where the object will really stand.
	void BuildTransform(inout vector transform[4])
	{
		vector up = transform[1];
		if (!m_bAlignToSurface || m_bFreePlacement || up.LengthSq() < 0.5)
			up = vector.Up;

		float yaw = m_fYaw * Math.DEG2RAD;
		CameraManager cameraManager = GetGame().GetCameraManager();
		if (cameraManager && cameraManager.CurrentCamera())
		{
			vector cameraTransform[4];
			cameraManager.CurrentCamera().GetTransform(cameraTransform);
			yaw += Math.Atan2(cameraTransform[2][0], cameraTransform[2][2]);
		}

		vector direction = Vector(Math.Sin(yaw), 0, Math.Cos(yaw));
		vector right = up * direction;
		if (right.LengthSq() < 0.0001)
			right = vector.Right;

		right.Normalize();
		vector forward = right * up;
		forward.Normalize();

		transform[0] = right;
		transform[1] = up;
		transform[2] = forward;

		Math3D.MatrixCopy(transform, m_vPlaceTransform);
	}

	void GetPlaceTransform(out vector transform[4])
	{
		Math3D.MatrixCopy(m_vPlaceTransform, transform);
	}

	int GetBudgetIndex()
	{
		return m_iBudgetIndex;
	}

	int GetSelectedObject()
	{
		return m_iObject;
	}

	bool IsSelectedGreen()
	{
		return m_bGreen;
	}

	//! The modded SCR_ItemPlacementComponent then positions the ghost itself (CRF_UseFreePlacement)
	bool IsFreePlacement()
	{
		return m_bPlacing && m_bFreePlacement;
	}

	float GetFreeDistance()
	{
		return m_fFreeDistance;
	}

	//! From the modded SCR_ItemPlacementComponent: the player clicked on a valid spot
	//! \return true when the request should be sent
	bool ConfirmPlace()
	{
		CRF_FortifyManagerComponent manager = CRF_FortifyManagerComponent.GetInstance();
		if (!m_bPlacing || !manager)
			return false;

		if (!manager.IsOpen())
		{
			StopPlacing();
			ShowHint("Fortifying is over for this mission.", 4);
			return false;
		}

		if (s_iAwaitedObject >= 0)
			return false;

		CRF_FortifyObject object = manager.GetObject(m_iObject);
		if (!object)
			return false;

		if (manager.GetBudgetLeft(m_iBudgetIndex) < object.m_iCost)
		{
			ShowHint(string.Format("Not enough budget: this costs %1, your side has %2 left.", object.m_iCost, manager.GetBudgetLeft(m_iBudgetIndex)), 4);
			return false;
		}

		s_iAwaitedObject = m_iObject;
		s_iAwaitToken++;

		// Should the server's answer never come, let the player build again
		float buildTime = manager.GetBuildTime(m_iObject);
		GetGame().GetCallqueue().CallLater(AwaitTimeout, (buildTime + 10) * 1000, false, s_iAwaitToken);

		// A timed build: the ghost stays where it will stand, and the player gets their hands back
		if (buildTime > 0)
		{
			DeleteBuildGhost();
			s_BuildGhost = SpawnGhost(manager.GetObjectPrefab(m_iObject, m_bGreen), MATERIAL_BUILDING);
			if (s_BuildGhost)
			{
				s_BuildGhost.SetTransform(m_vPlaceTransform);
				s_BuildGhost.Update();
			}

			ResourceName image;
			ShowProgress(manager.GetObjectName(m_iObject, image, m_bGreen), buildTime);

			m_iResumeObject = m_iObject;
			StopPlacing();
		}

		return true;
	}

	//===================================================================================
	// REMOVING
	//===================================================================================

	protected void OnRemoveAction(float value = 0.0, EActionTrigger reason = 0, string actionName = string.Empty)
	{
		if (!m_bInHand || m_bPlacing)
			return;

		CRF_FortifyManagerComponent manager = CRF_FortifyManagerComponent.GetInstance();
		if (!manager)
			return;

		if (!manager.IsOpen())
		{
			ShowHint("Fortifying is over for this mission.", 4);
			return;
		}

		IEntity character = SCR_PlayerController.GetLocalControlledEntity();
		CameraManager cameraManager = GetGame().GetCameraManager();
		PlayerController controller = GetGame().GetPlayerController();
		if (!character || !controller || !cameraManager || !cameraManager.CurrentCamera())
			return;

		vector cameraTransform[4];
		cameraManager.CurrentCamera().GetTransform(cameraTransform);

		TraceParam trace = new TraceParam();
		trace.Start = cameraTransform[3];
		trace.End = trace.Start + cameraTransform[2] * REMOVE_REACH;
		trace.Flags = TraceFlags.WORLD | TraceFlags.ENTS;
		trace.Exclude = character;
		trace.LayerMask = EPhysicsLayerPresets.Projectile;
		character.GetWorld().TraceMove(trace, null);

		RplComponent rpl;
		if (trace.TraceEnt)
			rpl = RplComponent.Cast(trace.TraceEnt.GetRootParent().FindComponent(RplComponent));

		if (!rpl)
		{
			ShowHint("Look at a fortification to remove it.", 3);
			return;
		}

		SCR_ItemPlacementComponent placement = SCR_ItemPlacementComponent.Cast(controller.FindComponent(SCR_ItemPlacementComponent));
		if (placement)
			placement.CRF_RequestFortifyRemove(rpl.Id());
	}

	//===================================================================================
	// LOCAL PLAYER: ANSWERS FROM THE SERVER
	//===================================================================================

	//! From the modded SCR_ItemPlacementComponent's owner RPC
	static void OnResult(CRF_EFortifyResult result, int objectIndex, int value)
	{
		// The server only says "building" to confirm what the player already sees
		if (result == CRF_EFortifyResult.BUILDING)
			return;

		bool wasPlacement = result != CRF_EFortifyResult.REMOVED && objectIndex >= 0;
		if (wasPlacement)
		{
			s_iAwaitedObject = -1;
			DeleteBuildGhost();
			HideProgress();
		}

		switch (result)
		{
			case CRF_EFortifyResult.PLACED:
				ShowHint(string.Format("Built. Your side has %1 points left.", value), 3);
				break;

			case CRF_EFortifyResult.REMOVED:
				ShowHint(string.Format("Removed, %1 points returned.", value), 3);
				break;

			case CRF_EFortifyResult.CLOSED:
				ShowHint("Fortifying is over for this mission.", 4);
				break;

			case CRF_EFortifyResult.NO_BUDGET:
				ShowHint("Your side does not have enough budget left.", 4);
				break;

			case CRF_EFortifyResult.LIMIT:
				ShowHint("Your side already has as many of these as allowed.", 4);
				break;

			case CRF_EFortifyResult.TOO_FAR:
				ShowHint("Too far away.", 3);
				break;

			case CRF_EFortifyResult.OUTSIDE_AREA:
				ShowHint("Outside the area your side may fortify.", 4);
				break;

			case CRF_EFortifyResult.NO_TOOL:
				ShowHint("Keep the fortify hammer in your hand.", 4);
				break;

			case CRF_EFortifyResult.NOT_YOURS:
				ShowHint("That is not one of your side's fortifications.", 3);
				break;

			case CRF_EFortifyResult.CANCELLED:
				ShowHint(string.Format("Building stopped: you have to stay alive and close to it. %1 points returned.", value), 5);
				break;

			case CRF_EFortifyResult.ABORTED:
				ShowHint(string.Format("Build cancelled, %1 points returned.", value), 3);
				break;

			case CRF_EFortifyResult.BUSY:
				ShowHint("You are still building.", 3);
				break;

			default:
				ShowHint("That cannot be built there.", 3);
				break;
		}

		if (!s_LocalTool || !wasPlacement)
			return;

		// After a timed build, carry on with the same object
		int resume = s_LocalTool.m_iResumeObject;
		s_LocalTool.m_iResumeObject = -1;

		if (result == CRF_EFortifyResult.CLOSED || result == CRF_EFortifyResult.NO_TOOL || result == CRF_EFortifyResult.NO_BUDGET)
		{
			s_LocalTool.StopPlacing();
			return;
		}

		if (resume >= 0 && !s_LocalTool.m_bPlacing && result == CRF_EFortifyResult.PLACED)
			s_LocalTool.StartPlacing(resume);
	}

	protected static void AwaitTimeout(int token)
	{
		if (token != s_iAwaitToken || s_iAwaitedObject < 0)
			return;

		s_iAwaitedObject = -1;
		DeleteBuildGhost();
		HideProgress();
	}

	//! From the manager: safe start ended and fortifying was for safe start only
	static void OnFortifyClosed()
	{
		CRF_FortifyMenu.CloseOpen();

		if (!s_LocalTool)
			return;

		bool wasPlacing = s_LocalTool.m_bPlacing;
		s_LocalTool.m_iResumeObject = -1;
		s_LocalTool.StopPlacing();
		if (wasPlacing)
			ShowHint("Fortifying is over for this mission.", 4);
	}

	//===================================================================================
	// HELPERS
	//===================================================================================

	//! A local, see-through copy of a prefab (meshes only, no collision, not replicated)
	protected static IEntity SpawnGhost(ResourceName prefab, ResourceName material)
	{
		// Kept in a variable: the prefab must stay loaded while its preview is read
		Resource resource = Resource.Load(prefab);
		if (!resource || !resource.IsValid())
			return null;

		IEntity ghost = SCR_PrefabPreviewEntity.SpawnPreviewFromPrefab(resource, "SCR_PrefabPreviewEntity", GetGame().GetWorld(), null, material);
		if (ghost)
			ghost.ClearFlags(EntityFlags.TRACEABLE, true);

		return ghost;
	}

	protected static void DeleteBuildGhost()
	{
		if (s_BuildGhost)
			delete s_BuildGhost;

		s_BuildGhost = null;
	}

	//===================================================================================
	// PROGRESS BAR
	//===================================================================================

	//! Show the bar for a build that takes 'seconds'. It fills on a timer and goes away with the
	//! server's answer (OnResult).
	protected static void ShowProgress(string objectName, float seconds)
	{
		HideProgress();

		WorkspaceWidget workspace = GetGame().GetWorkspace();
		BaseWorld world = GetGame().GetWorld();
		if (!workspace || !world || seconds <= 0)
			return;

		s_wProgress = workspace.CreateWidgets(PROGRESS_LAYOUT);
		if (!s_wProgress)
			return;

		s_wProgressBar = ProgressBarWidget.Cast(s_wProgress.FindAnyWidget("Bar"));
		s_wProgressTime = TextWidget.Cast(s_wProgress.FindAnyWidget("TimeText"));

		TextWidget title = TextWidget.Cast(s_wProgress.FindAnyWidget("TitleText"));
		if (title)
			title.SetText(objectName);

		if (s_wProgressBar)
		{
			s_wProgressBar.SetMin(0);
			s_wProgressBar.SetMax(1);
			s_wProgressBar.SetCurrent(0);
		}

		s_fProgressStart = world.GetWorldTime();
		s_fProgressLength = seconds * 1000;
		s_iProgressSeconds = -1;

		UpdateProgress();
		GetGame().GetCallqueue().CallLater(UpdateProgress, PROGRESS_INTERVAL, true);
	}

	protected static void UpdateProgress()
	{
		BaseWorld world = GetGame().GetWorld();
		if (!s_wProgress || !world)
		{
			HideProgress();
			return;
		}

		float elapsed = world.GetWorldTime() - s_fProgressStart;
		if (s_wProgressBar)
			s_wProgressBar.SetCurrent(Math.Clamp(elapsed / s_fProgressLength, 0, 1));

		// The text only changes once a second
		int seconds = Math.Ceil(Math.Max(s_fProgressLength - elapsed, 0) * 0.001);
		if (seconds == s_iProgressSeconds || !s_wProgressTime)
			return;

		s_iProgressSeconds = seconds;
		s_wProgressTime.SetTextFormat("%1 s  |  Stay close", seconds);
	}

	protected static void HideProgress()
	{
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(UpdateProgress);

		if (s_wProgress)
			s_wProgress.RemoveFromHierarchy();

		s_wProgress = null;
		s_wProgressBar = null;
		s_wProgressTime = null;
	}

	protected static void ShowHint(string text, float duration)
	{
		SCR_HintManagerComponent.ShowCustomHint(text, HINT_TITLE, duration);
	}
}

//------------------------------------------------------------------------------------
//! Control hints (Configs/ControlHints/AvailableActions.conf): shows a hint while the local player
//! has the hammer in hand and fortifying is open. With "While Placing" off, when the hammer is idle
//! (menu, remove); with it on, while a ghost is up (place, rotate, cancel). "While Building" is the
//! timed-build state (cancel build).
//------------------------------------------------------------------------------------
[BaseContainerProps()]
class CRF_FortifyHintCondition : SCR_AvailableActionCondition
{
	[Attribute("0", UIWidgets.CheckBox, "On: show while a ghost is being placed. Off: show while the hammer is in hand without a ghost.")]
	protected bool m_bWhilePlacing;

	[Attribute("0", UIWidgets.CheckBox, "On: show only while a timed build is going up (overrides While Placing).")]
	protected bool m_bWhileBuilding;

	//------------------------------------------------------------------------------------------------
	override bool IsAvailable(notnull SCR_AvailableActionsConditionData data)
	{
		CRF_FortifyToolComponent tool = CRF_FortifyToolComponent.Cast(data.GetHeldGadgetComponent());
		if (!tool)
			return GetReturnResult(false);

		if (m_bWhileBuilding)
			return GetReturnResult(CRF_FortifyToolComponent.IsBuilding() && !tool.IsPlacing());

		CRF_FortifyManagerComponent manager = CRF_FortifyManagerComponent.GetInstance();
		if (!manager || !manager.IsOpen())
			return GetReturnResult(false);

		if (m_bWhilePlacing)
			return GetReturnResult(tool.IsPlacing());

		return GetReturnResult(!tool.IsPlacing() && !CRF_FortifyToolComponent.IsBuilding());
	}
}

//------------------------------------------------------------------------------------
//! Sits on the hammer next to CRF_FortifyToolComponent. Vanilla's SCR_ItemPlacementComponent asks
//! it where the ghost goes and whether the spot is good; reach, maximum tilt and "hold to force"
//! are its vanilla attributes, set on the hammer prefab.
//------------------------------------------------------------------------------------
class CRF_FortifyPlaceableComponentClass : SCR_PlaceableItemComponentClass {}

class CRF_FortifyPlaceableComponent : SCR_PlaceableItemComponent
{
	//! How much of the ghost's box has to be free: slightly smaller than the object, so pieces can
	//! be set tight against each other and against walls
	protected static const float BOX_SCALE = 0.85;
	protected static const float BOX_LIFT = 0.2;

	protected CRF_FortifyToolComponent m_Tool;
	protected IEntity m_Ghost;
	protected vector m_vBoundsMin;
	protected vector m_vBoundsMax;
	protected ref TraceOBB m_Trace = new TraceOBB();
	protected ref array<IEntity> m_aExcluded = {};

	//! Null when the hammer is not showing a ghost
	void SetTool(CRF_FortifyToolComponent tool)
	{
		m_Tool = tool;
		m_Ghost = null;
	}

	//! The ghost's box, read once per ghost
	void SetGhost(IEntity ghost)
	{
		m_Ghost = ghost;
		m_vBoundsMin = vector.Zero;
		m_vBoundsMax = vector.Zero;

		SCR_BasePreviewEntity preview = SCR_BasePreviewEntity.Cast(ghost);
		if (preview)
			preview.GetPreviewBounds(m_vBoundsMin, m_vBoundsMax);

		// A preview without meshes has no box
		if (m_vBoundsMax[0] <= m_vBoundsMin[0] || m_vBoundsMax[1] <= m_vBoundsMin[1] || m_vBoundsMax[2] <= m_vBoundsMin[2])
		{
			if (ghost)
				ghost.GetBounds(m_vBoundsMin, m_vBoundsMax);
		}

		vector center = (m_vBoundsMin + m_vBoundsMax) * 0.5;
		vector half = (m_vBoundsMax - m_vBoundsMin) * 0.5 * BOX_SCALE;
		m_vBoundsMin = center - half;
		m_vBoundsMax = center + half;
		m_vBoundsMin[1] = Math.Min(m_vBoundsMin[1] + BOX_LIFT, m_vBoundsMax[1] - 0.05);

		m_aExcluded.Clear();
		m_aExcluded.Insert(ghost);
		m_aExcluded.Insert(SCR_PlayerController.GetLocalControlledEntity());
	}

	//------------------------------------------------------------------------------------------------
	override void OverridePreviewTransform(notnull SCR_ItemPlacementComponent caller, inout vector transform[4])
	{
		if (m_Tool)
			m_Tool.BuildTransform(transform);
	}

	//------------------------------------------------------------------------------------------------
	//! Instead of vanilla's box check (which only knows the first mesh of the ghost and ignores the
	//! rotation): the allowed area, then the whole ghost's box where it will really stand
	override bool OverrideSpaceValidation(notnull SCR_ItemPlacementComponent caller, inout vector transform[4], out ENotification cantPlaceReason)
	{
		if (!m_Tool || !m_Ghost)
			return false;

		vector place[4];
		m_Tool.GetPlaceTransform(place);

		CRF_FortifyManagerComponent manager = CRF_FortifyManagerComponent.GetInstance();
		if (!manager || !manager.IsInsideArea(m_Tool.GetBudgetIndex(), place[3]))
		{
			cantPlaceReason = ENotification.PLACEABLE_ITEM_CANT_PLACE_GENERIC;
			return true;
		}

		// Free-placed objects bridge and lean on things by design: no free-space check
		if (m_Tool.IsFreePlacement())
			return true;

		m_Trace.Mat[0] = place[0];
		m_Trace.Mat[1] = place[1];
		m_Trace.Mat[2] = place[2];
		m_Trace.Start = place[3];
		m_Trace.Flags = TraceFlags.ENTS;
		m_Trace.ExcludeArray = m_aExcluded;
		m_Trace.LayerMask = EPhysicsLayerPresets.Projectile;
		m_Trace.Mins = m_vBoundsMin;
		m_Trace.Maxs = m_vBoundsMax;
		m_Trace.TraceEnt = null;
		GetOwner().GetWorld().TracePosition(m_Trace, caller.TraceEntitiesCallback);

		if (m_Trace.TraceEnt)
			cantPlaceReason = ENotification.PLACEABLE_ITEM_CANT_PLACE_NOT_ENOUGH_SPACE;

		return true;
	}
}
