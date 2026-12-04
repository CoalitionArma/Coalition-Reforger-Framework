//------------------------------------------------------------------------------------
// UTR_ThunderAmmo: the THUNDER howitzer ammo crate.
//
// The crate is filled to a cap per round type at round start and topped back up to the caps
// each time a cache is destroyed. A top-up counts the root items in the crate whose prefab
// matches each entry (rounds put back count), adds rounds until each count is back at its cap,
// removes nothing and never goes above a cap. The planning is pure (PlanTopUp) so the
// self-check runs it without a world; TopUp does the same plan against a real crate.
//------------------------------------------------------------------------------------
class UTR_ThunderAmmo
{
	protected static const string LOG = "[CRF_UpTheRiver]";

	protected static ref array<string> s_aWarnedCrates = {};	//!< Crate names already warned about, so each warning prints once

	//------------------------------------------------------------------------------------------------
	//! Records the name in the list. \return True the first time a name is seen, false after that
	static bool MarkWarned(notnull array<string> warned, string name)
	{
		if (warned.Contains(name))
			return false;

		warned.Insert(name);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Strips a leading {GUID} so a spawned item's prefab name and an attribute entry compare equal
	static string PrefabKey(ResourceName prefab)
	{
		string key = prefab;
		if (key.Length() > 0 && key.Substring(0, 1) == "{")
		{
			int close = key.IndexOf("}");
			if (close >= 0)
				key = key.Substring(close + 1, key.Length() - close - 1);
		}

		return key;
	}

	//------------------------------------------------------------------------------------------------
	//! File name without folders and extension, for the log line
	static string ShortName(ResourceName prefab)
	{
		string key = PrefabKey(prefab);
		int start = 0;
		for (int i = key.Length() - 1; i >= 0; i--)
		{
			if (key.Substring(i, 1) == "/")
			{
				start = i + 1;
				break;
			}
		}

		key = key.Substring(start, key.Length() - start);
		if (key.Length() > 3 && key.Substring(key.Length() - 3, 3) == ".et")
			key = key.Substring(0, key.Length() - 3);

		return key;
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] contents Prefab of every root item in the crate
	//! \return How many of them are this prefab
	static int CountPrefab(notnull array<ResourceName> contents, ResourceName prefab)
	{
		string wanted = PrefabKey(prefab);
		int found = 0;
		foreach (ResourceName entry : contents)
		{
			if (PrefabKey(entry) == wanted)
				found++;
		}

		return found;
	}

	//------------------------------------------------------------------------------------------------
	//! \return Rounds to add so the count is back at the cap; 0 at or above the cap
	static int RoundsToAdd(int had, int cap)
	{
		if (had >= cap)
			return 0;

		return cap - had;
	}

	//------------------------------------------------------------------------------------------------
	//! Fills had and toAdd, one entry per prefab, in the order of prefabs. A missing cap counts as 0.
	static void PlanTopUp(notnull array<ResourceName> contents, notnull array<ResourceName> prefabs, notnull array<int> caps, notnull array<int> had, notnull array<int> toAdd)
	{
		had.Clear();
		toAdd.Clear();

		foreach (int i, ResourceName prefab : prefabs)
		{
			int cap = 0;
			if (caps.IsIndexValid(i))
				cap = caps[i];

			int count = CountPrefab(contents, prefab);
			had.Insert(count);
			toAdd.Insert(RoundsToAdd(count, cap));
		}
	}

	//------------------------------------------------------------------------------------------------
	//! The storage that holds the rounds: the crate's largest one by volume (the vanilla crate
	//! carries a second, disabled storage with a tenth of the room)
	static BaseInventoryStorageComponent FindMainStorage(notnull IEntity crate)
	{
		array<Managed> components = {};
		crate.FindComponents(BaseInventoryStorageComponent, components);

		BaseInventoryStorageComponent best;
		float bestVolume = -1;
		foreach (Managed component : components)
		{
			BaseInventoryStorageComponent candidate = BaseInventoryStorageComponent.Cast(component);
			if (!candidate)
				continue;

			float volume = candidate.GetMaxVolumeCapacity();
			if (volume > bestVolume)
			{
				best = candidate;
				bestVolume = volume;
			}
		}

		return best;
	}

	//------------------------------------------------------------------------------------------------
	//! Server only. Fills or tops up the crate to the caps and logs one line per round type:
	//! had, added, did not fit. A round that cannot be placed is logged and the next type goes on.
	//! \param[in] reason Shown in the log ("round start", "Cache B destroyed")
	static void TopUp(IEntity crate, string crateName, notnull array<ResourceName> prefabs, notnull array<int> caps, string reason)
	{
		if (!crate)
			return;

		InventoryStorageManagerComponent manager = InventoryStorageManagerComponent.Cast(crate.FindComponent(InventoryStorageManagerComponent));
		BaseInventoryStorageComponent storage = FindMainStorage(crate);
		if (!manager || !storage)
		{
			if (MarkWarned(s_aWarnedCrates, crateName))
				Print(string.Format("%1 THUNDER ammo crate '%2' has no inventory to fill.", LOG, crateName), LogLevel.WARNING);

			return;
		}

		array<IEntity> items = {};
		storage.GetAll(items, false);

		array<ResourceName> contents = {};
		foreach (IEntity item : items)
		{
			if (!item)
				continue;

			EntityPrefabData data = item.GetPrefabData();
			if (data)
				contents.Insert(data.GetPrefabName());
		}

		array<int> had = {};
		array<int> toAdd = {};
		PlanTopUp(contents, prefabs, caps, had, toAdd);

		foreach (int i, ResourceName prefab : prefabs)
		{
			int cap = 0;
			if (caps.IsIndexValid(i))
				cap = caps[i];

			int added = 0;
			for (int n = 0; n < toAdd[i]; n++)
			{
				if (!manager.TrySpawnPrefabToStorage(prefab, storage))
					break;

				added++;
			}

			Print(string.Format("%1 THUNDER ammo (%2) '%3' %4: had %5, added %6, did not fit %7 (cap %8).", LOG, reason, crateName, ShortName(prefab), had[i], added, toAdd[i] - added, cap), LogLevel.NORMAL);
		}
	}
}
