//------------------------------------------------------------------------------------
// UTR_RespawnCrates: gear crates at the respawn wave points.
//
// Each crate holds a list of weapons, ammunition and grenades. It is filled to the list at
// round start and topped up each time a wave is called at the wave point it belongs to.
// A top-up counts the root items in the crate whose prefab matches each list entry (items
// players put in and part-used magazines count), adds items until the count is back at the
// list number, removes nothing and logs how many did not fit. The planning is pure (PlanCrate,
// WaveMatches) so the self-check runs it without a world; TopUpCrate does the same plan
// against a real crate. Counting and the storage lookup are shared with UTR_ThunderAmmo.
//------------------------------------------------------------------------------------

//! One respawn gear crate: the placed crate, the wave point it is topped up at, and its list
[BaseContainerProps()]
class CRF_UpTheRiverRespawnCrate : CRF_UpTheRiverCrateStock
{
	[Attribute("", UIWidgets.EditBox, "Name of the wave point this crate belongs to (the wave point entity the manager names for a wave). The crate is topped up on every wave called at that point.")]
	string m_sWavePointName;
}

//------------------------------------------------------------------------------------
class UTR_RespawnCrates
{
	protected static const string LOG = "[CRF_UpTheRiver]";

	protected static ref array<string> s_aWarnedCrates = {};	//!< Crate names already warned about, so each warning prints once

	//------------------------------------------------------------------------------------------------
	//! \return True when a wave called at wavePointName tops this crate up. An empty name matches nothing.
	static bool WaveMatches(string crateWavePoint, string wavePointName)
	{
		return !wavePointName.IsEmpty() && crateWavePoint == wavePointName;
	}

	//------------------------------------------------------------------------------------------------
	//! The list numbers of a crate, one per prefab. A missing entry counts as 1.
	static void ResolveCounts(notnull CRF_UpTheRiverCrateStock stock, notnull array<int> counts)
	{
		counts.Clear();
		if (!stock.m_aPrefabs)
			return;

		foreach (int i, ResourceName prefab : stock.m_aPrefabs)
		{
			if (stock.m_aCounts && stock.m_aCounts.IsIndexValid(i))
				counts.Insert(stock.m_aCounts[i]);
			else
				counts.Insert(1);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! \return True when a prefab is listed more than once. Lists must not repeat a prefab: the count of that
	//! prefab would be planned once per entry, so the crate would be over-filled and then never topped up.
	static bool HasDuplicatePrefab(notnull array<ResourceName> prefabs)
	{
		foreach (int i, ResourceName prefab : prefabs)
		{
			if (prefabs.Find(prefab) != i)
				return true;
		}

		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! Fills had and toAdd, one entry per list prefab, from the prefabs of the root items in the crate
	static void PlanCrate(notnull CRF_UpTheRiverCrateStock stock, notnull array<ResourceName> contents, notnull array<int> had, notnull array<int> toAdd)
	{
		had.Clear();
		toAdd.Clear();
		if (!stock.m_aPrefabs)
			return;

		if (HasDuplicatePrefab(stock.m_aPrefabs) && UTR_ThunderAmmo.MarkWarned(s_aWarnedCrates, stock.m_sCrateName + "|duplicate"))
			Print(string.Format("%1 Respawn crate '%2' lists the same prefab twice; a list must not repeat a prefab.", LOG, stock.m_sCrateName), LogLevel.WARNING);

		array<int> counts = {};
		ResolveCounts(stock, counts);
		UTR_ThunderAmmo.PlanTopUp(contents, stock.m_aPrefabs, counts, had, toAdd);
	}

	//------------------------------------------------------------------------------------------------
	//! Server only. Round start: fills every respawn crate to its list
	static void FillAll(array<ref CRF_UpTheRiverRespawnCrate> crates)
	{
		if (!crates)
			return;

		foreach (CRF_UpTheRiverRespawnCrate crate : crates)
			TopUpCrate(crate, "round start");
	}

	//------------------------------------------------------------------------------------------------
	//! Server only. A wave was called at wavePointName: tops up every crate that belongs to that point
	static void TopUpWave(array<ref CRF_UpTheRiverRespawnCrate> crates, string wavePointName)
	{
		if (!crates)
			return;

		foreach (CRF_UpTheRiverRespawnCrate crate : crates)
		{
			if (crate && WaveMatches(crate.m_sWavePointName, wavePointName))
				TopUpCrate(crate, "wave at " + wavePointName);
		}
	}

	//------------------------------------------------------------------------------------------------
	static bool TopsUpWhenPrisonOpens(CRF_UpTheRiverCrateStock stock)
	{
		return stock && stock.m_bTopUpWhenPrisonOpens;
	}

	//------------------------------------------------------------------------------------------------
	//! Server only. Fills or tops up one crate to its list and logs one line.
	//! A crate name that is not in the world logs one warning; the other crates still fill.
	static void TopUpCrate(CRF_UpTheRiverCrateStock stock, string reason, bool prisonOpening = false)
	{
		if (!stock || !stock.m_aPrefabs)
			return;

		IEntity crate;
		if (!stock.m_sCrateName.IsEmpty())
			crate = GetGame().GetWorld().FindEntityByName(stock.m_sCrateName);

		if (!crate)
		{
			if (UTR_ThunderAmmo.MarkWarned(s_aWarnedCrates, stock.m_sCrateName))
			{
				if (prisonOpening)
					Print(string.Format("%1 No prison crate named '%2' in the world.", LOG, stock.m_sCrateName), LogLevel.WARNING);
				else
					Print(string.Format("%1 No respawn crate named '%2' in the world.", LOG, stock.m_sCrateName), LogLevel.WARNING);
			}

			return;
		}

		InventoryStorageManagerComponent manager = InventoryStorageManagerComponent.Cast(crate.FindComponent(InventoryStorageManagerComponent));
		BaseInventoryStorageComponent storage = UTR_ThunderAmmo.FindMainStorage(crate);
		if (!manager || !storage)
		{
			if (UTR_ThunderAmmo.MarkWarned(s_aWarnedCrates, stock.m_sCrateName + "|inventory"))
			{
				if (prisonOpening)
					Print(string.Format("%1 Prison crate '%2' has no inventory to fill.", LOG, stock.m_sCrateName), LogLevel.WARNING);
				else
					Print(string.Format("%1 Respawn crate '%2' has no inventory to fill.", LOG, stock.m_sCrateName), LogLevel.WARNING);
			}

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
		PlanCrate(stock, contents, had, toAdd);

		int held, wanted, added;
		string addedItems;
		foreach (int i, ResourceName prefab : stock.m_aPrefabs)
		{
			held += had[i];
			wanted += toAdd[i];
			int addedBefore = added;
			for (int n = 0; n < toAdd[i]; n++)
			{
				if (!manager.TrySpawnPrefabToStorage(prefab, storage))
					break;

				added++;
			}

			if (prisonOpening && added > addedBefore)
			{
				if (!addedItems.IsEmpty())
					addedItems += ", ";

				addedItems += string.Format("%1 x%2", UTR_ThunderAmmo.ShortName(prefab), added - addedBefore);
			}
		}

		if (prisonOpening)
		{
			if (wanted == 0)
				addedItems = "nothing missing";
			else if (added == 0)
				addedItems = "no items added";

			Print(string.Format("%1 Prison crate '%2' (%3): %4; total added %5, did not fit %6.", LOG, stock.m_sCrateName, reason, addedItems, added, wanted - added), LogLevel.NORMAL);
			return;
		}

		Print(string.Format("%1 Respawn crate '%2' (%3): held %4 listed items, added %5, did not fit %6.", LOG, stock.m_sCrateName, reason, held, added, wanted - added), LogLevel.NORMAL);
	}
}
