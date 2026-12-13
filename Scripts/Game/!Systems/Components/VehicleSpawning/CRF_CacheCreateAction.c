//------------------------------------------------------------------------------------
// CRF_CacheCreateAction: "Create Supply Cache" on the ammo box of a logistics truck.
//
// Sets a supply cache down behind the player and moves everything in the truck's inventory into it
// (CRF_SupplyCacheComponent). The cache is CRF Logistics cargo, so it can be loaded into a vehicle
// again and carried on.
//
// Runs on the server (no local effect, no broadcast): the server knows the truck from the action's
// owner and the player from the action's user, nothing is taken from the client.
//------------------------------------------------------------------------------------
class CRF_CacheCreateAction : ScriptedUserAction
{
	protected static const ResourceName CACHE_BLUFOR = "{0E3A25C772CDDC95}Prefabs/Props/Military/AmmoBoxes/EquipmentBoxStack/US/CRF_BLUFOR_Cache.et";
	protected static const ResourceName CACHE_OTHER = "{F636545E6893F50B}Prefabs/Props/Military/AmmoBoxes/EquipmentBoxStack/USSR/CRF_OPFOR_Cache.et";
	protected static const string BLUFOR_KEY = "BLUFOR";

	//------------------------------------------------------------------------------------------------
	override bool CanBeShownScript(IEntity user)
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(user);
		return character && !character.IsInVehicle();
	}

	//------------------------------------------------------------------------------------------------
	override bool GetActionNameScript(out string outName)
	{
		outName = "Create Supply Cache";
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Server
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!Replication.IsServer() || !pOwnerEntity || !pUserEntity)
			return;

		Vehicle truck = Vehicle.Cast(pOwnerEntity.GetRootParent());
		if (!truck)
			return;

		array<IEntity> items = {};
		CRF_SupplyCacheComponent.GetTransferableItems(truck, items);
		if (items.IsEmpty())
			return;

		Resource cacheResource = Resource.Load(GetCachePrefab(truck, pUserEntity));
		if (!cacheResource || !cacheResource.IsValid())
			return;

		EntitySpawnParams spawnParams = new EntitySpawnParams();
		spawnParams.TransformMode = ETransformMode.WORLD;
		CRF_LogisticsVehicleComponent.GetDropTransform(truck, pUserEntity, spawnParams.Transform);

		IEntity cache = GetGame().SpawnEntityPrefab(cacheResource, truck.GetWorld(), spawnParams);
		if (!cache)
			return;

		CRF_SupplyCacheComponent cacheComponent = CRF_SupplyCacheComponent.Cast(cache.FindComponent(CRF_SupplyCacheComponent));
		if (!cacheComponent)
		{
			Print("[CRF_CacheCreateAction] The supply cache prefab has no CRF_SupplyCacheComponent", LogLevel.ERROR);
			SCR_EntityHelper.DeleteEntityAndChildren(cache);
			return;
		}

		cacheComponent.Fill_S(truck, items);
	}

	//------------------------------------------------------------------------------------------------
	//! Crates in the colours of the truck's side. A truck that no gearscript has claimed (placed by a
	//! Game Master) goes by the side of the player.
	protected ResourceName GetCachePrefab(notnull Vehicle truck, notnull IEntity user)
	{
		string factionKey = truck.m_sFactionKey;
		if (factionKey.IsEmpty())
		{
			FactionAffiliationComponent affiliation = FactionAffiliationComponent.Cast(user.FindComponent(FactionAffiliationComponent));
			if (affiliation && affiliation.GetAffiliatedFaction())
				factionKey = affiliation.GetAffiliatedFaction().GetFactionKey();
		}

		if (factionKey == BLUFOR_KEY)
			return CACHE_BLUFOR;

		return CACHE_OTHER;
	}

	//------------------------------------------------------------------------------------------------
	override bool HasLocalEffectOnlyScript()
	{
		return false;
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBroadcastScript()
	{
		return false;
	}
}
