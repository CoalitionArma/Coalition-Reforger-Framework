//------------------------------------------------------------------------------------
// CRF_SupplyCacheComponent: the supply cache a logistics truck sets down (CRF_CacheCreateAction).
//
// Sits on the cache prefabs (CRF_OPFOR_Cache.et, CRF_BLUFOR_Cache.et). The server hands it the items
// of the truck and it moves them into the cache's storage a few at a time, so emptying a full truck
// is spread over several frames. The items are moved, not deleted and spawned again: a half-used
// magazine stays half used, a weapon keeps its attachments, a pack keeps what is in it. Anything that
// does not fit stays in the truck.
//------------------------------------------------------------------------------------
[ComponentEditorProps(category: "CRF/Logistics", description: "Supply cache filled from a logistics truck")]
class CRF_SupplyCacheComponentClass : ScriptComponentClass
{
}

class CRF_SupplyCacheComponent : ScriptComponent
{
	//! Items moved per step
	protected static const int BATCH_SIZE = 20;

	//! Time between steps (ms)
	protected static const int BATCH_INTERVAL = 100;

	protected IEntity m_Source;
	protected ref array<IEntity> m_aPending;

	//------------------------------------------------------------------------------------------------
	//! Items of the vehicle that can be handed over: what lies in the vehicle's storages themselves.
	//! Things inside those items (magazine in a weapon, bandages in a pack) travel with their container.
	static void GetTransferableItems(notnull IEntity vehicle, notnull array<IEntity> outItems)
	{
		outItems.Clear();
		SCR_VehicleInventoryStorageManagerComponent manager = SCR_VehicleInventoryStorageManagerComponent.Cast(vehicle.FindComponent(SCR_VehicleInventoryStorageManagerComponent));
		if (!manager)
			return;

		array<IEntity> items = {};
		manager.GetItems(items);
		foreach (IEntity item : items)
		{
			if (item && !IsInsideStoredItem(item))
				outItems.Insert(item);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected static bool IsInsideStoredItem(notnull IEntity item)
	{
		InventoryItemComponent itemComponent = InventoryItemComponent.Cast(item.FindComponent(InventoryItemComponent));
		if (!itemComponent)
			return true;

		InventoryStorageSlot slot = itemComponent.GetParentSlot();
		if (!slot || !slot.GetStorage())
			return true;

		// The storage this item lies in is itself stored somewhere: the item is inside another item
		return slot.GetStorage().GetParentSlot() != null;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: move the items from the source vehicle into this cache, BATCH_SIZE at a time
	void Fill_S(notnull IEntity source, notnull array<IEntity> items)
	{
		if (!Replication.IsServer() || items.IsEmpty())
			return;

		m_Source = source;
		m_aPending = {};
		m_aPending.Copy(items);

		MoveBatch();
		if (m_aPending)
			GetGame().GetCallqueue().CallLater(MoveBatch, BATCH_INTERVAL, true);
	}

	//------------------------------------------------------------------------------------------------
	protected void MoveBatch()
	{
		BaseInventoryStorageComponent storage = BaseInventoryStorageComponent.Cast(GetOwner().FindComponent(BaseInventoryStorageComponent));
		InventoryStorageManagerComponent manager;
		if (m_Source)
			manager = InventoryStorageManagerComponent.Cast(m_Source.FindComponent(InventoryStorageManagerComponent));

		if (!storage || !manager || !m_aPending)
		{
			Finish();
			return;
		}

		int moved;
		while (moved < BATCH_SIZE && !m_aPending.IsEmpty())
		{
			int last = m_aPending.Count() - 1;
			IEntity item = m_aPending[last];
			m_aPending.Remove(last);
			if (!item)
				continue;

			manager.TryMoveItemToStorage(item, storage);
			moved++;
		}

		if (m_aPending.IsEmpty())
			Finish();
	}

	//------------------------------------------------------------------------------------------------
	protected void Finish()
	{
		GetGame().GetCallqueue().Remove(MoveBatch);
		m_aPending = null;

		// The rearm menu prices a truck by what it is missing: tell it the truck is empty now
		Vehicle vehicle = Vehicle.Cast(m_Source);
		CRF_VehicleGearscriptManager gearscriptManager = CRF_VehicleGearscriptManager.GetInstance();
		if (vehicle && gearscriptManager)
			vehicle.UpdateVehicleSupplies(gearscriptManager.GetSuppliesInTruck(vehicle));

		m_Source = null;
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnDelete(IEntity owner)
	{
		super.OnDelete(owner);

		if (m_aPending && GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(MoveBatch);
	}
}
