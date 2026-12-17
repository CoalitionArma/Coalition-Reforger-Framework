//------------------------------------------------------------------------------------
// CRF_FortifyManagerComponent: server authority for the fortify system
//
// Holds the object list and the per-side budgets, validates place / remove requests, spawns and
// tracks the objects, runs timed builds and refunds. Requests arrive through the RPCs on the modded
// SCR_ItemPlacementComponent (CRF_Fortify_SCR_ItemPlacementComponent.c); the client side is
// CRF_FortifyToolComponent. Budgets are the only state replicated to clients (broadcast RPC +
// RplSave/RplLoad).
//
// Usage is documented in !Docs/MissionMaking/CRF_FORTIFY_GUIDE.md.
//------------------------------------------------------------------------------------

class CRF_FortifyManagerComponentClass : SCR_BaseGameModeComponentClass {}

class CRF_FortifyManagerComponent : SCR_BaseGameModeComponent
{
	[Attribute("", UIWidgets.Object, "One entry per side that may fortify: its faction key and the points the side shares.", category: "Fortify")]
	protected ref array<ref CRF_FortifyBudget> m_aBudgets;

	[Attribute("{C0A11F0271F1A001}Configs/Fortify/CRF_FortifyObjects_Default.conf", UIWidgets.ResourceNamePicker, "List of placeable objects and their costs. The default holds everything; Configs/Fortify also has one list per category (Sandbags, Trenches, AntiVehicle, Wire, Concealment, Checkpoint, Access, Positions). Copy one to make your own.", params: "conf class=CRF_FortifyObjectList", category: "Fortify")]
	protected ResourceName m_sObjectList;

	[Attribute("", UIWidgets.ResourceNamePicker, "More lists, added after Object List: use these to combine categories, for example Sandbags + Wire. An object that is already in an earlier list is not added twice.", params: "conf class=CRF_FortifyObjectList", category: "Fortify")]
	protected ref array<ResourceName> m_aMoreObjectLists;

	[Attribute("", UIWidgets.Object, "Extra objects for this mission only, added after the ones from the list.", category: "Fortify")]
	protected ref array<ref CRF_FortifyObject> m_aExtraObjects;

	[Attribute("1", UIWidgets.CheckBox, "Players can only place and remove objects during safe start. Untick to allow it for the whole mission (see Build Time Per Point Live).", category: "Fortify")]
	protected bool m_bSafestartOnly;

	[Attribute("0", UIWidgets.EditBox, "Build time during safe start, in seconds per point of the object's cost. A 20 point object at 0.5 takes 10 seconds. 0 = instant.", params: "0 60 0.05", category: "Fortify")]
	protected float m_fBuildTimePerPointSafestart;

	[Attribute("1", UIWidgets.EditBox, "Build time once safe start is over, in seconds per point of the object's cost (only matters with Safestart Only unticked). A 20 point object at 1 takes 20 seconds. The builder has to stay alive and close to it.", params: "0 60 0.05", category: "Fortify")]
	protected float m_fBuildTimePerPointLive;

	[Attribute("120", UIWidgets.EditBox, "Longest any object takes to build, in seconds. 0 = no cap.", params: "0 3600 1", category: "Fortify")]
	protected float m_fBuildTimeMax;

	[Attribute("100", UIWidgets.EditBox, "Percentage of an object's cost the side gets back when it is removed with the hammer.", params: "0 100 1", category: "Fortify")]
	protected float m_fRefundPercent;

	//! Furthest a player can be from the spot they place on / the object they remove. The hammer's
	//! own reach (its placeable component's Max Placement Distance) is shorter; this is the
	//! server's sanity check, with room for movement and lag.
	protected static const float MAX_REACH = 12;

	protected static const string LOG = "[CRF_Fortify]";

	protected ref array<ref CRF_FortifyObject> m_aObjects = {};
	protected ref array<int> m_aBudgetLeft = {};				//!< replicated (RPC + RplSave)
	protected ref array<vector> m_aAreaCenters = {};
	protected ref array<bool> m_aAreaValid = {};
	protected bool m_bAreasResolved;

	// Server
	protected ref array<ref CRF_FortifyPlaced> m_aPlaced = {};
	protected ref array<ref CRF_FortifyPending> m_aPending = {};

	protected ref ScriptInvoker m_OnBudgetChanged = new ScriptInvoker();

	protected static CRF_FortifyManagerComponent s_Instance;

	//===================================================================================
	// LIFECYCLE
	//===================================================================================

	void CRF_FortifyManagerComponent(IEntityComponentSource src, IEntity ent, IEntity parent)
	{
		s_Instance = this;
	}

	void ~CRF_FortifyManagerComponent()
	{
		if (s_Instance == this)
			s_Instance = null;
	}

	//! Null when the mission has no fortify component
	static CRF_FortifyManagerComponent GetInstance()
	{
		return s_Instance;
	}

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		if (!GetGame().InPlayMode())
			return;

		LoadObjects();

		if (!m_aBudgets)
			m_aBudgets = {};

		foreach (CRF_FortifyBudget budget : m_aBudgets)
		{
			m_aBudgetLeft.Insert(budget.m_iBudget);
		}

		if (Replication.IsServer() && m_aBudgets.IsEmpty())
			Print(LOG + " No budgets set: nobody can fortify.", LogLevel.WARNING);

		// The Lobby managers may not exist yet this early
		if (!System.IsConsoleApp())
			GetGame().GetCallqueue().CallLater(WaitForSafestartManager, 1000, true);
	}

	override void OnDelete(IEntity owner)
	{
		if (GetGame())
		{
			GetGame().GetCallqueue().Remove(WaitForSafestartManager);
			GetGame().GetCallqueue().Remove(FinishBuild);
		}

		super.OnDelete(owner);
	}

	//! Same result on server and clients: object indices travel in the RPCs
	protected void LoadObjects()
	{
		m_aObjects.Clear();

		LoadObjectList(m_sObjectList);

		if (m_aMoreObjectLists)
		{
			foreach (ResourceName listName : m_aMoreObjectLists)
			{
				LoadObjectList(listName);
			}
		}

		if (m_aExtraObjects)
		{
			foreach (CRF_FortifyObject extra : m_aExtraObjects)
			{
				AddObject(extra);
			}
		}
	}

	protected void LoadObjectList(ResourceName listName)
	{
		if (listName.IsEmpty())
			return;

		Resource holder = BaseContainerTools.LoadContainer(listName);
		if (!holder || !holder.IsValid())
		{
			Print(LOG + " Could not load the object list " + listName, LogLevel.ERROR);
			return;
		}

		CRF_FortifyObjectList list = CRF_FortifyObjectList.Cast(BaseContainerTools.CreateInstanceFromContainer(holder.GetResource().ToBaseContainer()));
		if (!list || !list.m_aObjects)
			return;

		foreach (CRF_FortifyObject listed : list.m_aObjects)
		{
			AddObject(listed);
		}
	}

	//! Skips duplicates (same prefab in two lists) and prefabs of mods that are not loaded
	protected void AddObject(CRF_FortifyObject object)
	{
		if (!object || object.m_sPrefab.IsEmpty())
			return;

		foreach (CRF_FortifyObject added : m_aObjects)
		{
			if (added.m_sPrefab == object.m_sPrefab)
				return;
		}

		Resource prefab = Resource.Load(object.m_sPrefab);
		if (!prefab || !prefab.IsValid())
		{
			Print(LOG + " Skipping " + object.m_sPrefab + ": the prefab does not exist (is its mod loaded?)", LogLevel.WARNING);
			return;
		}

		m_aObjects.Insert(object);
	}

	//! Client: when safe start ends and fortifying was for safe start only, drop the ghost
	protected void WaitForSafestartManager()
	{
		COA_SafestartManager safestart = COA_SafestartManager.GetInstance();
		if (!safestart)
			return;

		GetGame().GetCallqueue().Remove(WaitForSafestartManager);
		safestart.m_OnRoundLive.Insert(OnRoundLive);
	}

	protected void OnRoundLive()
	{
		if (m_bSafestartOnly)
			CRF_FortifyToolComponent.OnFortifyClosed();
	}

	//===================================================================================
	// SHARED: STATE
	//===================================================================================

	//! Can objects be placed and removed right now?
	bool IsOpen()
	{
		if (!m_bSafestartOnly)
			return true;

		COA_SafestartManager safestart = COA_SafestartManager.GetInstance();
		if (!safestart)
			return true;

		return !safestart.IsRoundLive();
	}

	//! Seconds an object takes to build right now: its cost times the current per-point rate
	float GetBuildTime(int objectIndex)
	{
		CRF_FortifyObject object = GetObject(objectIndex);
		if (!object)
			return 0;

		float perPoint = m_fBuildTimePerPointSafestart;
		COA_SafestartManager safestart = COA_SafestartManager.GetInstance();
		if (safestart && safestart.IsRoundLive())
			perPoint = m_fBuildTimePerPointLive;

		float seconds = object.m_iCost * perPoint;
		if (m_fBuildTimeMax > 0)
			seconds = Math.Min(seconds, m_fBuildTimeMax);

		return seconds;
	}

	int GetObjectCount()
	{
		return m_aObjects.Count();
	}

	CRF_FortifyObject GetObject(int index)
	{
		if (!m_aObjects.IsIndexValid(index))
			return null;

		return m_aObjects[index];
	}

	//! The prefab an object is built from: its green look when asked for and it has one
	ResourceName GetObjectPrefab(int index, bool green)
	{
		CRF_FortifyObject object = GetObject(index);
		if (!object)
			return ResourceName.Empty;

		if (green && !object.m_sGreenPrefab.IsEmpty())
			return object.m_sGreenPrefab;

		return object.m_sPrefab;
	}

	//! Prefab to render in the menu for objects without a Game Master thumbnail. A composition's
	//! root has no mesh and its parts only spawn on the server, so its first part stands in for it.
	ResourceName GetObjectPreviewPrefab(int index, bool green)
	{
		ResourceName prefabName = GetObjectPrefab(index, green);
		if (prefabName.IsEmpty())
			return prefabName;

		// Kept in a variable: the prefab must stay loaded while its source is read
		Resource prefab = Resource.Load(prefabName);
		if (!prefab || !prefab.IsValid())
			return prefabName;

		IEntitySource source = SCR_BaseContainerTools.FindEntitySource(prefab);
		if (!source)
			return prefabName;

		IEntityComponentSource link = SCR_BaseContainerTools.FindComponentSource(source, SCR_EditorLinkComponent);
		if (!link)
			return prefabName;

		BaseContainerList entries = link.GetObjectArray("m_aEntries");
		if (!entries || entries.Count() == 0)
			return prefabName;

		ResourceName part;
		entries.Get(0).Get("m_Prefab", part);
		if (part.IsEmpty())
			return prefabName;

		return part;
	}

	//! Does any object come in a green look? (the menu only offers the switch then)
	bool HasGreenObjects()
	{
		foreach (CRF_FortifyObject object : m_aObjects)
		{
			if (!object.m_sGreenPrefab.IsEmpty())
				return true;
		}

		return false;
	}

	//! \return index into the budgets, -1 when the faction has none
	int FindBudget(string factionKey)
	{
		foreach (int i, CRF_FortifyBudget budget : m_aBudgets)
		{
			if (budget.m_sFactionKey == factionKey)
				return i;
		}

		return -1;
	}

	//! \return index of the local player's budget, -1 when their side has none
	int FindLocalBudget()
	{
		Faction faction = SCR_FactionManager.SGetLocalPlayerFaction();
		if (!faction)
			return -1;

		return FindBudget(faction.GetFactionKey());
	}

	int GetBudgetLeft(int budgetIndex)
	{
		if (!m_aBudgetLeft.IsIndexValid(budgetIndex))
			return 0;

		return m_aBudgetLeft[budgetIndex];
	}

	//! Invoked with (int budgetIndex, int pointsLeft) whenever a budget changes
	ScriptInvoker GetOnBudgetChanged()
	{
		return m_OnBudgetChanged;
	}

	//! Is the position inside the side's allowed area? Always true when it has none.
	bool IsInsideArea(int budgetIndex, vector position)
	{
		if (!m_aBudgets.IsIndexValid(budgetIndex))
			return false;

		if (!m_bAreasResolved)
			ResolveAreas();

		if (!m_aAreaValid[budgetIndex])
			return true;

		return vector.DistanceXZ(position, m_aAreaCenters[budgetIndex]) <= m_aBudgets[budgetIndex].m_fAreaRadius;
	}

	//! The area entities never move, so their positions are looked up once
	protected void ResolveAreas()
	{
		m_bAreasResolved = true;
		m_aAreaCenters.Clear();
		m_aAreaValid.Clear();

		BaseWorld world = GetGame().GetWorld();
		foreach (CRF_FortifyBudget budget : m_aBudgets)
		{
			IEntity area;
			if (world && !budget.m_sAreaEntityName.IsEmpty())
				area = world.FindEntityByName(budget.m_sAreaEntityName);

			if (area)
			{
				m_aAreaCenters.Insert(area.GetOrigin());
				m_aAreaValid.Insert(true);
				continue;
			}

			if (!budget.m_sAreaEntityName.IsEmpty())
				Print(LOG + " Area entity '" + budget.m_sAreaEntityName + "' of " + budget.m_sFactionKey + " was not found: that side can place anywhere.", LogLevel.WARNING);

			m_aAreaCenters.Insert(vector.Zero);
			m_aAreaValid.Insert(false);
		}
	}

	//! Name and Game Master thumbnail of an object, for the menu
	string GetObjectName(int index, out ResourceName image, bool green = false)
	{
		image = ResourceName.Empty;

		CRF_FortifyObject object = GetObject(index);
		if (!object)
			return string.Empty;

		string name = object.m_sName;

		ResourceName prefabName = GetObjectPrefab(index, green);
		Resource prefab = Resource.Load(prefabName);
		if (prefab && prefab.IsValid())
		{
			IEntityComponentSource editableSource = SCR_EditableEntityComponentClass.GetEditableEntitySource(prefab);
			if (editableSource)
			{
				SCR_EditableEntityUIInfo info = SCR_EditableEntityComponentClass.GetInfo(editableSource);
				if (info)
				{
					image = info.GetImage();
					if (name.IsEmpty())
						name = info.GetName();
				}
			}
		}

		if (name.IsEmpty())
			name = FilePath.StripExtension(FilePath.StripPath(prefabName));

		return name;
	}

	//===================================================================================
	// SERVER: REQUESTS
	//===================================================================================

	//! A player asked to place an object (from the modded SCR_ItemPlacementComponent's RPC)
	void RequestPlace(notnull SCR_PlayerController controller, int objectIndex, bool green, vector transform[4])
	{
		if (!Replication.IsServer())
			return;

		int value;
		CRF_EFortifyResult result = TryPlace(controller, objectIndex, green, transform, value);
		SendResult(controller.GetPlayerId(), result, objectIndex, value);
	}

	protected CRF_EFortifyResult TryPlace(notnull SCR_PlayerController controller, int objectIndex, bool green, vector transform[4], out int value)
	{
		CRF_FortifyObject object = GetObject(objectIndex);
		if (!object)
			return CRF_EFortifyResult.FAILED;

		// A sane matrix only: unit axes, no scaled or collapsed objects
		for (int axis = 0; axis < 3; axis++)
		{
			float length = transform[axis].Length();
			if (length < 0.95 || length > 1.05)
				return CRF_EFortifyResult.FAILED;
		}

		int budgetIndex;
		ChimeraCharacter character;
		CRF_EFortifyResult check = CheckPlayer(controller, transform[3], budgetIndex, character);
		if (check != CRF_EFortifyResult.PLACED)
			return check;

		int playerId = controller.GetPlayerId();
		if (FindPending(playerId))
			return CRF_EFortifyResult.BUSY;

		if (!IsInsideArea(budgetIndex, transform[3]))
			return CRF_EFortifyResult.OUTSIDE_AREA;

		if (m_aBudgetLeft[budgetIndex] < object.m_iCost)
			return CRF_EFortifyResult.NO_BUDGET;

		if (object.m_iLimit > 0 && CountObjects(budgetIndex, objectIndex) >= object.m_iLimit)
			return CRF_EFortifyResult.LIMIT;

		SetBudget(budgetIndex, m_aBudgetLeft[budgetIndex] - object.m_iCost);

		float buildTime = GetBuildTime(objectIndex);
		if (buildTime > 0)
		{
			CRF_FortifyPending pending = new CRF_FortifyPending();
			pending.m_iPlayerId = playerId;
			pending.m_iBudgetIndex = budgetIndex;
			pending.m_iObjectIndex = objectIndex;
			pending.m_bGreen = green;
			pending.m_iCost = object.m_iCost;
			pending.m_Character = character;
			Math3D.MatrixCopy(transform, pending.m_vTransform);
			m_aPending.Insert(pending);

			GetGame().GetCallqueue().CallLater(FinishBuild, buildTime * 1000, false, pending);

			value = Math.Ceil(buildTime);
			return CRF_EFortifyResult.BUILDING;
		}

		if (!SpawnObject(budgetIndex, objectIndex, green, object.m_iCost, transform, playerId))
		{
			SetBudget(budgetIndex, m_aBudgetLeft[budgetIndex] + object.m_iCost);
			return CRF_EFortifyResult.FAILED;
		}

		value = m_aBudgetLeft[budgetIndex];
		return CRF_EFortifyResult.PLACED;
	}

	//! A timed build is over: put the object up if its builder is still alive and close by
	protected void FinishBuild(CRF_FortifyPending pending)
	{
		if (!pending || !m_aPending.Contains(pending))
			return;

		m_aPending.RemoveItem(pending);

		bool builderThere;
		ChimeraCharacter character = ChimeraCharacter.Cast(pending.m_Character);
		if (character && character.GetCharacterController() && character.GetCharacterController().GetLifeState() == ECharacterLifeState.ALIVE)
			builderThere = vector.Distance(character.GetOrigin(), pending.m_vTransform[3]) <= MAX_REACH;

		if (!builderThere)
		{
			SetBudget(pending.m_iBudgetIndex, m_aBudgetLeft[pending.m_iBudgetIndex] + pending.m_iCost);
			SendResult(pending.m_iPlayerId, CRF_EFortifyResult.CANCELLED, pending.m_iObjectIndex, pending.m_iCost);
			return;
		}

		if (!SpawnObject(pending.m_iBudgetIndex, pending.m_iObjectIndex, pending.m_bGreen, pending.m_iCost, pending.m_vTransform, pending.m_iPlayerId))
		{
			SetBudget(pending.m_iBudgetIndex, m_aBudgetLeft[pending.m_iBudgetIndex] + pending.m_iCost);
			SendResult(pending.m_iPlayerId, CRF_EFortifyResult.FAILED, pending.m_iObjectIndex, 0);
			return;
		}

		SendResult(pending.m_iPlayerId, CRF_EFortifyResult.PLACED, pending.m_iObjectIndex, m_aBudgetLeft[pending.m_iBudgetIndex]);
	}

	//! A player called off the object they are building: full refund
	void RequestCancel(notnull SCR_PlayerController controller)
	{
		if (!Replication.IsServer())
			return;

		int playerId = controller.GetPlayerId();
		CRF_FortifyPending pending = FindPending(playerId);
		if (!pending)
			return;

		// FinishBuild's timer finds the record gone and does nothing
		m_aPending.RemoveItem(pending);
		SetBudget(pending.m_iBudgetIndex, m_aBudgetLeft[pending.m_iBudgetIndex] + pending.m_iCost);
		SendResult(playerId, CRF_EFortifyResult.ABORTED, pending.m_iObjectIndex, pending.m_iCost);
	}

	//! A player asked to remove the fortification they are looking at
	void RequestRemove(notnull SCR_PlayerController controller, RplId objectId)
	{
		if (!Replication.IsServer())
			return;

		int value;
		CRF_EFortifyResult result = TryRemove(controller, objectId, value);
		SendResult(controller.GetPlayerId(), result, -1, value);
	}

	protected CRF_EFortifyResult TryRemove(notnull SCR_PlayerController controller, RplId objectId, out int value)
	{
		RplComponent rpl = RplComponent.Cast(Replication.FindItem(objectId));
		if (!rpl)
			return CRF_EFortifyResult.NOT_YOURS;

		IEntity entity = rpl.GetEntity();
		if (!entity)
			return CRF_EFortifyResult.NOT_YOURS;

		CRF_FortifyPlaced placed = FindPlaced(entity);
		if (!placed)
			return CRF_EFortifyResult.NOT_YOURS;

		int budgetIndex;
		ChimeraCharacter character;
		CRF_EFortifyResult check = CheckPlayer(controller, entity.GetOrigin(), budgetIndex, character);
		if (check != CRF_EFortifyResult.PLACED)
			return check;

		if (placed.m_iBudgetIndex != budgetIndex)
			return CRF_EFortifyResult.NOT_YOURS;

		m_aPlaced.RemoveItem(placed);

		// Navmesh: areas are read now, rebuilt once the object is gone (as Game Master's delete does)
		SCR_AIWorld aiWorld = SCR_AIWorld.Cast(GetGame().GetAIWorld());
		if (aiWorld)
		{
			array<ref Tuple2<vector, vector>> areas = {};
			array<bool> redoRoads = {};
			aiWorld.GetNavmeshRebuildAreas(entity, areas, redoRoads);
			GetGame().GetCallqueue().CallLater(aiWorld.RequestNavmeshRebuildAreas, 1000, false, areas, redoRoads);
		}

		SCR_EntityHelper.DeleteEntityAndChildren(entity);

		value = Math.Round(placed.m_iCost * m_fRefundPercent * 0.01);
		if (value > 0)
			SetBudget(budgetIndex, m_aBudgetLeft[budgetIndex] + value);

		Print(string.Format("%1 Player %2 removed object %3 (+%4, %5 left)", LOG, controller.GetPlayerId(), placed.m_iObjectIndex, value, m_aBudgetLeft[budgetIndex]));
		return CRF_EFortifyResult.REMOVED;
	}

	//! Checks every request shares: fortifying is open, the player is alive with the hammer in
	//! hand, their side has a budget and they are close enough.
	//! \return PLACED when all is fine, the refusal otherwise
	protected CRF_EFortifyResult CheckPlayer(notnull SCR_PlayerController controller, vector position, out int budgetIndex, out ChimeraCharacter character)
	{
		budgetIndex = -1;

		if (!IsOpen())
			return CRF_EFortifyResult.CLOSED;

		character = ChimeraCharacter.Cast(controller.GetControlledEntity());
		if (!character)
			return CRF_EFortifyResult.FAILED;

		CharacterControllerComponent characterController = character.GetCharacterController();
		if (!characterController || characterController.GetLifeState() != ECharacterLifeState.ALIVE)
			return CRF_EFortifyResult.FAILED;

		IEntity held = characterController.GetAttachedGadgetAtLeftHandSlot();
		if (!held || !held.FindComponent(CRF_FortifyToolComponent))
			return CRF_EFortifyResult.NO_TOOL;

		Faction faction = SCR_FactionManager.SGetPlayerFaction(controller.GetPlayerId());
		if (faction)
			budgetIndex = FindBudget(faction.GetFactionKey());

		if (budgetIndex < 0)
			return CRF_EFortifyResult.NO_BUDGET;

		if (vector.Distance(character.GetOrigin(), position) > MAX_REACH)
			return CRF_EFortifyResult.TOO_FAR;

		return CRF_EFortifyResult.PLACED;
	}

	//===================================================================================
	// SERVER: OBJECTS
	//===================================================================================

	protected bool SpawnObject(int budgetIndex, int objectIndex, bool green, int cost, vector transform[4], int playerId)
	{
		ResourceName prefabName = GetObjectPrefab(objectIndex, green);
		if (prefabName.IsEmpty())
			return false;

		// Kept in a variable: the prefab must stay loaded while it is spawned
		Resource prefab = Resource.Load(prefabName);
		if (!prefab || !prefab.IsValid())
		{
			Print(LOG + " Cannot load " + prefabName, LogLevel.ERROR);
			return false;
		}

		EntitySpawnParams params = new EntitySpawnParams();
		params.TransformMode = ETransformMode.WORLD;
		params.Transform = transform;

		IEntity entity = GetGame().SpawnEntityPrefab(prefab, GetGame().GetWorld(), params);
		if (!entity)
		{
			Print(LOG + " Could not spawn " + prefabName, LogLevel.ERROR);
			return false;
		}

		if (!entity.FindComponent(RplComponent))
		{
			Print(LOG + " " + prefabName + " has no RplComponent, so clients would never see it. Use the editable prefab (PrefabsEditable/Auto/...) instead. Nothing was placed.", LogLevel.ERROR);
			delete entity;
			return false;
		}

		CRF_FortifyPlaced placed = new CRF_FortifyPlaced();
		placed.m_Entity = entity;
		placed.m_iBudgetIndex = budgetIndex;
		placed.m_iObjectIndex = objectIndex;
		placed.m_iCost = cost;
		m_aPlaced.Insert(placed);

		SCR_AIWorld aiWorld = SCR_AIWorld.Cast(GetGame().GetAIWorld());
		if (aiWorld)
			aiWorld.RequestNavmeshRebuildEntity(entity);

		Print(string.Format("%1 Player %2 placed object %3 at %4 (%5 left)", LOG, playerId, objectIndex, transform[3], m_aBudgetLeft[budgetIndex]));
		return true;
	}

	//! \return the record of a standing fortification (the entity itself or its root), null when it is not one
	protected CRF_FortifyPlaced FindPlaced(notnull IEntity entity)
	{
		IEntity root = entity.GetRootParent();
		foreach (CRF_FortifyPlaced placed : m_aPlaced)
		{
			if (placed.m_Entity && (placed.m_Entity == entity || placed.m_Entity == root))
				return placed;
		}

		return null;
	}

	//! How many of an object a side has standing or being built. Destroyed ones drop out here.
	protected int CountObjects(int budgetIndex, int objectIndex)
	{
		int count;
		for (int i = m_aPlaced.Count() - 1; i >= 0; i--)
		{
			CRF_FortifyPlaced placed = m_aPlaced[i];
			if (!placed.m_Entity)
			{
				m_aPlaced.Remove(i);
				continue;
			}

			if (placed.m_iBudgetIndex == budgetIndex && placed.m_iObjectIndex == objectIndex)
				count++;
		}

		foreach (CRF_FortifyPending pending : m_aPending)
		{
			if (pending.m_iBudgetIndex == budgetIndex && pending.m_iObjectIndex == objectIndex)
				count++;
		}

		return count;
	}

	protected CRF_FortifyPending FindPending(int playerId)
	{
		foreach (CRF_FortifyPending pending : m_aPending)
		{
			if (pending.m_iPlayerId == playerId)
				return pending;
		}

		return null;
	}

	//! Tell the requesting player how it went
	protected void SendResult(int playerId, CRF_EFortifyResult result, int objectIndex, int value)
	{
		PlayerController controller = GetGame().GetPlayerManager().GetPlayerController(playerId);
		if (!controller)
			return;

		SCR_ItemPlacementComponent placement = SCR_ItemPlacementComponent.Cast(controller.FindComponent(SCR_ItemPlacementComponent));
		if (placement)
			placement.CRF_SendFortifyResult(result, objectIndex, value);
	}

	//===================================================================================
	// REPLICATION: BUDGETS
	//===================================================================================

	protected void SetBudget(int budgetIndex, int points)
	{
		if (!m_aBudgetLeft.IsIndexValid(budgetIndex))
			return;

		points = Math.Max(points, 0);
		RpcDo_SetBudget(budgetIndex, points);
		Rpc(RpcDo_SetBudget, budgetIndex, points);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_SetBudget(int budgetIndex, int points)
	{
		if (!m_aBudgetLeft.IsIndexValid(budgetIndex))
			return;

		m_aBudgetLeft[budgetIndex] = points;
		m_OnBudgetChanged.Invoke(budgetIndex, points);
	}

	override bool RplSave(ScriptBitWriter writer)
	{
		int count = m_aBudgetLeft.Count();
		writer.WriteInt(count);
		foreach (int points : m_aBudgetLeft)
		{
			writer.WriteInt(points);
		}

		return true;
	}

	override bool RplLoad(ScriptBitReader reader)
	{
		int count;
		reader.ReadInt(count);
		for (int i = 0; i < count; i++)
		{
			int points;
			reader.ReadInt(points);
			if (m_aBudgetLeft.IsIndexValid(i))
				m_aBudgetLeft[i] = points;
		}

		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Admin menu, Mission Settings tab (see COA_MissionSettings)
	override void COA_GetMissionSettings(notnull COA_MissionSettings settings)
	{
		super.COA_GetMissionSettings(settings);

		settings.SetGroup("Fortify");
		settings.AddBool("m_bSafestartOnly", "Safestart only", m_bSafestartOnly);
		settings.AddFloat("m_fBuildTimePerPointSafestart", "Build time per point, safestart", m_fBuildTimePerPointSafestart);
		settings.AddFloat("m_fBuildTimePerPointLive", "Build time per point, round live", m_fBuildTimePerPointLive);
		settings.AddFloat("m_fBuildTimeMax", "Build time (longest)", m_fBuildTimeMax);
		settings.AddFloat("m_fRefundPercent", "Refund (%)", m_fRefundPercent);
	}

	//------------------------------------------------------------------------------------------------
	override bool COA_SetMissionSetting(string name, float value)
	{
		switch (name)
		{
			case "m_bSafestartOnly": m_bSafestartOnly = value != 0; return true;
			case "m_fBuildTimePerPointSafestart": m_fBuildTimePerPointSafestart = value; return true;
			case "m_fBuildTimePerPointLive": m_fBuildTimePerPointLive = value; return true;
			case "m_fBuildTimeMax": m_fBuildTimeMax = value; return true;
			case "m_fRefundPercent": m_fRefundPercent = value; return true;
		}

		return super.COA_SetMissionSetting(name, value);
	}
}
