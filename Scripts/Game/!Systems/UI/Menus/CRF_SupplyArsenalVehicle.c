modded enum ChimeraMenuPreset
{
	CRF_SupplyArsenalVehicle
}

class CRF_SupplyArsenalVehicle: ChimeraMenuBase
{
	// Hover/press feedback and entrance animation - see COA_UIPolish
	protected ref COA_MenuPolish m_UIPolish;

	VerticalLayoutWidget m_Items;
	SCR_ButtonComponent m_SelectedButton;
	IEntity m_Truck;
	ref array<IEntity> m_aTrucks = {};
	CRF_SupplyArsenalComponent m_RearmComponent;
	VerticalLayoutWidget m_Notifications;
	SCR_ButtonComponent m_AddItem;
	
	bool m_bSupplyEnabled;
	
	ref array<Widget> m_aNotifications = {};
	protected TextWidget m_wCurrentSupplies;
	protected int m_iShownSupply = -1;

	
	InputManager m_InputManager;
	bool m_bFocused = true;
	
	override void OnMenuOpen()
	{
		m_InputManager = GetGame().GetInputManager();
		m_bSupplyEnabled = SCR_ResourceSystemHelper.IsGlobalResourceTypeEnabled(EResourceType.SUPPLIES);
		m_wCurrentSupplies = TextWidget.Cast(GetRootWidget().FindAnyWidget("CurrentSupplies"));
		if (m_wCurrentSupplies)
			m_wCurrentSupplies.SetVisible(m_bSupplyEnabled);

		m_aTrucks.Clear();
		m_Items = VerticalLayoutWidget.Cast(GetRootWidget().FindAnyWidget("ItemButtons"));
		m_Notifications = VerticalLayoutWidget.Cast(GetRootWidget().FindAnyWidget("Notifications"));
		Widget addButtonWidget = GetRootWidget().FindAnyWidget("AddSupplyButton");
		Widget refreshButtonWidget = GetRootWidget().FindAnyWidget("RefreshButton");
		if (!m_Items || !m_Notifications || !addButtonWidget || !refreshButtonWidget)
			return;

		m_AddItem = SCR_ButtonComponent.Cast(addButtonWidget.FindHandler(SCR_ButtonComponent));
		SCR_ButtonComponent refreshButton = SCR_ButtonComponent.Cast(refreshButtonWidget.FindHandler(SCR_ButtonComponent));
		if (!m_AddItem || !refreshButton)
			return;

		m_AddItem.m_OnClicked.Insert(RearmTruck);
		refreshButton.m_OnClicked.Insert(InitMenu);
		GetGame().GetCallqueue().CallLater(InitMenu, 100, false);
		

		// Hover feedback on buttons without their own, and a quick staggered fade-in (COA_UIPolish)
		m_UIPolish = new COA_MenuPolish(GetRootWidget(), true);
	}
	
	override void OnMenuUpdate(float tDelta)
	{
		if (m_UIPolish)
			m_UIPolish.Update(tDelta);

		super.OnMenuUpdate(tDelta);
		UpdateSupplyText(m_RearmComponent);
	}
	
	void InitMenu()
	{
		if (!m_Items || !m_Truck)
			return;

		while(m_Items.GetChildren())
			m_Items.GetChildren().RemoveFromHierarchy();
		m_aTrucks.Clear();
		m_RearmComponent = CRF_SupplyArsenalComponent.Cast(m_Truck.FindComponent(CRF_SupplyArsenalComponent));
		IEntity controlledEntity = SCR_PlayerController.GetLocalControlledEntity();
		SCR_Faction localFaction = SCR_Faction.Cast(SCR_FactionManager.SGetLocalPlayerFaction());
		if (!controlledEntity || !localFaction)
			return;

		GetGame().GetWorld().QueryEntitiesBySphere(controlledEntity.GetOrigin(), 50, FindTruckCallback, null);
		string factionKey = localFaction.GetFactionKey();
		ChimeraWorld world = ChimeraWorld.CastFrom(GetGame().GetWorld());
		if (!world)
			return;

		ItemPreviewManagerEntity manager = world.GetItemPreviewManager();
		COA_PlayerRplToAuthorityManager rplManager = COA_PlayerRplToAuthorityManager.GetInstance();
		RplId truckId;
		if (rplManager && COA_ReplicationHelper.GetRplId(m_Truck, truckId))
			rplManager.UpdateSupplyArsneal(truckId);

		foreach (IEntity truck: m_aTrucks)
		{
			CRF_VehicleGearscriptManager gearscriptManager = CRF_VehicleGearscriptManager.GetInstance();
			if (!truck || !manager || !gearscriptManager)
				continue;

			CRF_MiniArsenalItemButton itemButton = DrawTruck(truck, manager, gearscriptManager.IsSupplyTruck(truck, factionKey), factionKey);
			if (itemButton)
				itemButton.m_OnClicked.Insert(SelectItem);
		}
	}
	
	CRF_MiniArsenalItemButton DrawTruck(IEntity truck, ItemPreviewManagerEntity manager, bool isSupply, string factionKey)
	{
		if (!truck || !manager || !truck.GetPrefabData())
			return null;

		RplId truckId;
		if (!COA_ReplicationHelper.GetRplId(truck, truckId))
			return null;

		Widget item = GetGame().GetWorkspace().CreateWidgets("{ADD28B3C4F9377B1}UI/layouts/Menus/Arsenal/SupplyArsenalItem.layout", m_Items);
		if (!item)
			return null;

		ItemPreviewWidget itemPreview = ItemPreviewWidget.Cast(item.FindWidget("ArsenalItemPreview"));
		if (!itemPreview)
		{
			item.RemoveFromHierarchy();
			return null;
		}

		manager.SetPreviewItemFromPrefab(itemPreview, truck.GetPrefabData().GetPrefabName());
		if (m_bSupplyEnabled)
		{
			CRF_VehicleGearscriptManager gearscriptManager = CRF_VehicleGearscriptManager.GetInstance();
			COA_PlayerRplToAuthorityManager rplManager = COA_PlayerRplToAuthorityManager.GetInstance();
			if (!gearscriptManager || !rplManager)
			{
				item.RemoveFromHierarchy();
				return null;
			}

			int supplies = gearscriptManager.GetTruckResupplyCost(truck.GetPrefabData().GetPrefabName());
			rplManager.RequestVehicleSupplies(truckId);
			GetGame().GetCallqueue().CallLater(RequestCurrentVehicleSupply, 500, false, truckId, item, supplies);
		}
		else
		{
			item.FindAnyWidget("Supply").SetVisible(false);
			item.FindAnyWidget("SupplyImage").SetVisible(false);
		}
		
		SCR_EditableEntityComponent editableComp = SCR_EditableEntityComponent.Cast(truck.FindComponent(SCR_EditableEntityComponent));
		TextWidget itemText = TextWidget.Cast(item.FindWidget("ArsenalItemText"));
		if (!editableComp || !editableComp.GetInfo() || !itemText)
		{
			item.RemoveFromHierarchy();
			return null;
		}

		itemText.SetText(editableComp.GetInfo().GetName());
		
		Widget buttonWidget = item.FindWidget("ArsenalItemButton");
		if (!buttonWidget)
		{
			item.RemoveFromHierarchy();
			return null;
		}

		CRF_MiniArsenalItemButton itemButton = CRF_MiniArsenalItemButton.Cast(buttonWidget.FindHandler(CRF_MiniArsenalItemButton));
		if (!itemButton)
		{
			item.RemoveFromHierarchy();
			return null;
		}

		itemButton.m_wButtonRoot = item;
		itemButton.m_sResource = truck.GetPrefabData().GetPrefabName();
		itemButton.m_iEntityId = truckId;
		return itemButton;
	}
	
	void RequestCurrentVehicleSupply(RplId truckId, Widget item, int supplyNeeded)
	{
		IEntity truck = COA_ReplicationHelper.GetEntityFromRplId(truckId);
		Vehicle vehicle = Vehicle.Cast(truck);
		if (!vehicle || !item)
			return;

		TextWidget supplyWidget = TextWidget.Cast(item.FindAnyWidget("Supply"));
		Widget buttonWidget = item.FindWidget("ArsenalItemButton");
		if (!buttonWidget)
			return;

		CRF_MiniArsenalItemButton itemButton = CRF_MiniArsenalItemButton.Cast(buttonWidget.FindHandler(CRF_MiniArsenalItemButton));
		if (!supplyWidget || !itemButton)
			return;

		int supplyCost = supplyNeeded - vehicle.m_iCurrentSupplies;
		supplyWidget.SetText(supplyCost.ToString());
		itemButton.m_iSupplyCost = supplyCost;
	}
	
	bool FindTruckCallback(IEntity entity)
	{
		if (m_Truck == entity)
			return true;
		
		if (Vehicle.Cast(entity))
		{
			m_aTrucks.Insert(entity);
			
			return true;
		}
			
		return true;
	}
	
	void SelectItem(SCR_ButtonComponent button)
	{
		m_SelectedButton = button;
	}
	
	void RearmTruck()
	{
		if (!m_SelectedButton)
			return;
		
		CRF_MiniArsenalItemButton itemButton = CRF_MiniArsenalItemButton.Cast(m_SelectedButton);
		if (!itemButton || (m_bSupplyEnabled && !m_RearmComponent))
			return;
		
		// One look at the supply points in range decides who pays what
		array<RplId> supplyObjectRplId = {};
		array<int> supplyToSubtract = {};
		if (m_bSupplyEnabled && !m_RearmComponent.PlanSupplyDraw(itemButton.m_iSupplyCost, supplyObjectRplId, supplyToSubtract))
		{
			NoSupplyNotification();
			return;
		}

		RplId rearmTruckId;
		COA_PlayerRplToAuthorityManager rplManager = COA_PlayerRplToAuthorityManager.GetInstance();
		if (!rplManager || !COA_ReplicationHelper.GetRplId(m_Truck, rearmTruckId))
			return;

		rplManager.RearmVehicle(itemButton.m_iEntityId, supplyObjectRplId, supplyToSubtract, rearmTruckId);
		AddNotification(itemButton.m_iEntityId);
		GetGame().GetCallqueue().CallLater(InitMenu, 100, false);
	}
	
	//------------------------------------------------------------------------------------------------
	//! Show a notification line for 3 seconds, then fade it out and remove it
	protected void ShowNotification(Widget item)
	{
		if (!item)
			return;

		m_aNotifications.Insert(item);
		GetGame().GetCallqueue().CallLater(FadeNotification, 3000, false, item);
	}

	//------------------------------------------------------------------------------------------------
	protected void FadeNotification(Widget item)
	{
		if (!item)
			return;

		AnimateWidget.Opacity(item, 0, 3);
		GetGame().GetCallqueue().CallLater(RemoveNotification, 500, false, item);
	}

	//------------------------------------------------------------------------------------------------
	protected void RemoveNotification(Widget item)
	{
		if (!item)
			return;

		m_aNotifications.RemoveItem(item);
		item.RemoveFromHierarchy();
	}

	//------------------------------------------------------------------------------------------------
	//! The supply counter changes rarely: write the text when the number changes, not every frame
	protected void UpdateSupplyText(CRF_SupplyArsenalComponent supplyComponent)
	{
		if (!m_bSupplyEnabled || !m_wCurrentSupplies || !supplyComponent)
			return;

		int supply = supplyComponent.GetCurrentSupply();
		if (supply == m_iShownSupply)
			return;

		m_iShownSupply = supply;
		m_wCurrentSupplies.SetText("Current Supplies: " + supply.ToString());
	}

	void NoSupplyNotification()
	{
		Widget item = GetGame().GetWorkspace().CreateWidgets("{8DE299D2A550FAFB}UI/layouts/Menus/Arsenal/SupplyArsenalNotification.layout", m_Notifications);
		TextWidget.Cast(item.FindAnyWidget("ArsenalItemText")).SetText(string.Format("Not Enough Supply Nearby"));
		item.FindAnyWidget("Image0").SetColor(Color.FromInt(Color.RED));
		ShowNotification(item);
	}
	
	void AddNotification(RplId truckId)
	{
		RplComponent rplComponent = RplComponent.Cast(Replication.FindItem(truckId));
		if (!rplComponent)
			return;

		IEntity truck = rplComponent.GetEntity();
		if (!truck)
			return;

		SCR_EditableEntityComponent editComp = SCR_EditableEntityComponent.Cast(truck.FindComponent(SCR_EditableEntityComponent));
		if (!editComp || !editComp.GetInfo())
			return;
		
		Widget item = GetGame().GetWorkspace().CreateWidgets("{8DE299D2A550FAFB}UI/layouts/Menus/Arsenal/SupplyArsenalNotification.layout", m_Notifications);
		if (!item)
			return;

		TextWidget.Cast(item.FindAnyWidget("ArsenalItemText")).SetText(string.Format("%1 has been rearmed", editComp.GetInfo().GetName()));
		ShowNotification(item);
	}
	
	override void OnMenuFocusLost()
	{
		m_bFocused = false;
		m_InputManager.RemoveActionListener(UIConstants.MENU_ACTION_OPEN, EActionTrigger.DOWN, Close);
		#ifdef WORKBENCH
			m_InputManager.RemoveActionListener(UIConstants.MENU_ACTION_OPEN_WB, EActionTrigger.DOWN, Close);
		#endif
	}

	//---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
	override void OnMenuFocusGained()
	{
		m_bFocused = true;
		m_InputManager.AddActionListener(UIConstants.MENU_ACTION_OPEN, EActionTrigger.DOWN, Close);
		#ifdef WORKBENCH
			m_InputManager.AddActionListener(UIConstants.MENU_ACTION_OPEN_WB, EActionTrigger.DOWN, Close);
		#endif
	}

	override void OnMenuClose()
	{
		if (m_UIPolish)
		{
			m_UIPolish.Cleanup();
			m_UIPolish = null;
		}

		if (GetGame())
		{
			GetGame().GetCallqueue().Remove(InitMenu);
			GetGame().GetCallqueue().Remove(RequestCurrentVehicleSupply);
			GetGame().GetCallqueue().Remove(FadeNotification);
			GetGame().GetCallqueue().Remove(RemoveNotification);
		}

		foreach (Widget notification : m_aNotifications)
		{
			if (notification)
				notification.RemoveFromHierarchy();
		}
		m_aNotifications.Clear();

		super.OnMenuClose();
	}
}
