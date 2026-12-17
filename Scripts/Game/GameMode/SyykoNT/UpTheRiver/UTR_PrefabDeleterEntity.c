//------------------------------------------------------------------------------------
// UTR_PrefabDeleterEntity: Up The River's own map object deleter.
//
// Same job as vanilla SCR_PrefabDeleterEntity (scripts/Game/Campaign/SCR_PrefabDeleterEntity.c):
// on its first runtime frame it deletes the entities whose origin lies inside its radius,
// then deletes itself. Two changes:
// - It arms whenever its world is not in the World Editor's edit mode (BaseWorld.IsEditMode),
//   not only when GetGame().InPlayMode() is true, so it also runs on a dedicated server and on
//   clients. The vanilla Replication.Loadtime() and Replication.Runtime() gates stay as they are.
// - It never deletes another deleter or a UTR_BridgePartEntity (the mission's replacement
//   bridges and their walkable pieces), whatever their prefab data.
//------------------------------------------------------------------------------------
[EntityEditorProps(category: "GameScripted/Utility", description: "Up The River: deletes map entities in a small radius on every peer.")]
class UTR_PrefabDeleterEntityClass : SCR_PrefabDeleterEntityClass
{
}

class UTR_PrefabDeleterEntity : SCR_PrefabDeleterEntity
{

	//------------------------------------------------------------------------------------------------
	//! Arm decision. Play is told from edit mode by the world itself; InPlayMode is ignored on purpose,
	//! because it was recorded false on a dedicated server.
	//! \param[in] worldIsEditMode BaseWorld.IsEditMode() of the deleter's world
	//! \param[in] gameInPlayMode GetGame().InPlayMode(), passed only to show it does not decide
	//! \return True when the deleter should arm
	static bool ShouldArm(bool worldIsEditMode, bool gameInPlayMode)
	{
		return !worldIsEditMode;
	}

	//------------------------------------------------------------------------------------------------
	//! Radius test as vanilla SCR_PrefabDeleterEntity.c:82: 3D distance between origins, radius included
	static bool IsInsideRadius(vector deleterOrigin, vector entityOrigin, float radius)
	{
		return vector.DistanceSq(deleterOrigin, entityOrigin) <= radius * radius;
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] entityType Type of the entity the deleter would delete
	//! \param[in] rootType Type of that entity's root parent (the entity itself when it has no parent)
	//! \return True for entities this deleter never deletes: deleters, and the mission's bridge parts
	static bool IsKeptType(typename entityType, typename rootType)
	{
		if (entityType && entityType.IsInherited(SCR_PrefabDeleterEntity))
			return true;

		if (entityType && entityType.IsInherited(UTR_BridgePartEntity))
			return true;

		if (rootType && rootType.IsInherited(UTR_BridgePartEntity))
			return true;

		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! Delete decision, the vanilla rule (SCR_PrefabDeleterEntity.c:88 to :117) plus the kept types
	//! \param[in] keptType IsKeptType() of the entity
	//! \param[in] listUsed The prefab list has entries
	//! \param[in] hasPrefab The entity has prefab data (an entity without it is deleted, as in vanilla)
	//! \param[in] prefabListed The entity's prefab or one of its ancestors is in the list
	//! \param[in] listIsProtected m_bUsePrefabsListAsProtectedList
	static bool ShouldDelete(bool keptType, bool listUsed, bool hasPrefab, bool prefabListed, bool listIsProtected)
	{
		if (keptType)
			return false;

		if (listUsed && hasPrefab && prefabListed == listIsProtected)
			return false;

		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Vanilla prefab list test (SCR_PrefabDeleterEntity.c:93 to :113)
	protected bool IsPrefabListed(notnull IEntity entity, out bool hasPrefab)
	{
		hasPrefab = false;
		EntityPrefabData prefabData = entity.GetPrefabData();
		if (!prefabData)
			return false;

		BaseContainer ancestor = prefabData.GetPrefab();
		if (!ancestor)
			return false;

		hasPrefab = true;
		while (ancestor)
		{
			if (m_aPrefabsList.Contains(ancestor.GetResourceName()))
				return true;

			ancestor = ancestor.GetAncestor();
		}

		return false;
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsInEditMode(IEntity owner)
	{
		BaseWorld world = owner.GetWorld();
		return world && world.IsEditMode();
	}

	//------------------------------------------------------------------------------------------------
	//! Vanilla EOnInit (loadtime and root checks) with an edit mode guard in front of it
	override void EOnInit(IEntity owner)
	{
		if (IsInEditMode(owner))
		{
			ClearEventMask(EntityEvent.INIT | EntityEvent.FRAME);
			return;
		}

		super.EOnInit(owner);
	}

	//------------------------------------------------------------------------------------------------
	//! Same steps as vanilla PerformDeletion, plus the kept types
	override protected void PerformDeletion(IEntity owner)
	{
		if (IsInEditMode(owner))
			return;

		EQueryEntitiesFlags flags = EQueryEntitiesFlags.ALL;
		if (m_bOnlyDeleteVisibleEntities)
			flags |= EQueryEntitiesFlags.WITH_OBJECT;

		vector origin = owner.GetOrigin();

		m_aFoundEntities.Clear();
		GetWorld().QueryEntitiesBySphere(origin, m_fRadius, PerformDeletion_QueryEntitiesCallback, null, flags);

		bool useList = m_aPrefabsList && !m_aPrefabsList.IsEmpty();

		foreach (IEntity entity : m_aFoundEntities)
		{
			if (!entity) // if one saw its parent already deleted
				continue;

			if (!IsInsideRadius(origin, entity.GetOrigin(), m_fRadius))
				continue;

			if (m_bDeleteRootEntities)
				entity = entity.GetRootParent();

			bool keptType = IsKeptType(entity.Type(), entity.GetRootParent().Type());

			bool hasPrefab;
			bool prefabListed;
			if (useList && !keptType)
				prefabListed = IsPrefabListed(entity, hasPrefab);

			if (!ShouldDelete(keptType, useList, hasPrefab, prefabListed, m_bUsePrefabsListAsProtectedList))
				continue;

			SCR_EntityHelper.DeleteBuilding(entity);
		}

		RplComponent.DeleteRplEntity(owner, false); // destroy self
	}

	//------------------------------------------------------------------------------------------------
	// constructor
	//! The vanilla constructor arms only when GetGame().InPlayMode(); this one also arms on a dedicated
	//! server and on clients, and never in the World Editor's edit mode.
	//! \param[in] src
	//! \param[in] parent
	void UTR_PrefabDeleterEntity(IEntitySource src, IEntity parent)
	{
		bool gameInPlayMode = GetGame() && GetGame().InPlayMode();
		if (!ShouldArm(IsInEditMode(this), gameInPlayMode))
			return;

		SetEventMask(EntityEvent.INIT | EntityEvent.FRAME);
	}
}

//------------------------------------------------------------------------------------
//! Up The River bridge part: the root class of the mission's replacement bridges and of their
//! invisible walkable pieces. It adds nothing; UTR_PrefabDeleterEntity never deletes it, so a
//! replacement can stand at the exact origin of the map object it replaces, even if it reads
//! as prefab-less at runtime.
//------------------------------------------------------------------------------------
[EntityEditorProps(category: "GameScripted/Utility", description: "Up The River: replacement bridge part, never deleted by UTR_PrefabDeleterEntity.")]
class UTR_BridgePartEntityClass : GenericEntityClass
{
}

class UTR_BridgePartEntity : GenericEntity
{
}
