//------------------------------------------------------------------------------------
// CRF Logistics - cargo side.
//
// Put this component on anything that should be loadable into a vehicle (supply caches, ammo crates).
// Every arsenal box has it through the CRF overrides of ArsenalBox_Base.et, AmmoBoxArsenal_Base.et and
// Campaign_Cache_FIA.et, which the arsenals of the game and of the mods inherit from.
// The entity also needs an RplComponent and a CRF_LogisticsLoadAction on its ActionsManagerComponent.
// The vehicle side is CRF_LogisticsVehicleComponent, which every vehicle gets from the CRF override of
// Prefabs/Vehicles/Core/Vehicle_Base.et.
//
// A loaded crate is the same entity the whole time, so its contents, damage and anything a game mode
// knows about it survive the trip. While loaded it is parked far below the map (LIMBO_DEPTH) where it
// cannot be seen, shot or used, and the vehicle keeps its RplId. Unloading moves it back next to the
// player. Props like these have nothing that replicates their transform, so every move is sent to the
// clients here, and RplSave/RplLoad cover players who join or stream the crate in later.
//------------------------------------------------------------------------------------
[ComponentEditorProps(category: "CRF/Logistics", description: "Makes this entity loadable into vehicles (CRF Logistics)")]
class CRF_LogisticsCargoComponentClass : ScriptComponentClass
{
}

class CRF_LogisticsCargoComponent : ScriptComponent
{
	//! How far below its loading spot a loaded crate is parked
	static const float LIMBO_DEPTH = 1000;

	[Attribute("1", desc: "Off: this entity cannot be loaded. For prefabs that inherit the component but must stay put, like objective caches")]
	protected bool m_bLoadable;

	[Attribute("1", UIWidgets.EditBox, "Cargo space this takes up in a vehicle", params: "1 100 1")]
	protected int m_iCargoSize;

	[Attribute("", UIWidgets.EditBox, "Name shown in the load and unload actions. Empty: the inventory name of the entity")]
	protected string m_sCargoName;

	protected bool m_bLoaded;

	// Set once the crate has been moved by this component; until then the spawn transform is right
	protected bool m_bMoved;
	protected vector m_vPosition;
	protected vector m_vAngles;

	//------------------------------------------------------------------------------------------------
	int GetCargoSize()
	{
		if (m_iCargoSize < 1)
			return 1;

		return m_iCargoSize;
	}

	//------------------------------------------------------------------------------------------------
	bool IsLoadable()
	{
		return m_bLoadable;
	}

	//------------------------------------------------------------------------------------------------
	bool IsLoaded()
	{
		return m_bLoaded;
	}

	//------------------------------------------------------------------------------------------------
	//! Name for the action texts. Can be a localisation key, so show it through WidgetManager.Translate.
	string GetCargoName()
	{
		if (!m_sCargoName.IsEmpty())
			return m_sCargoName;

		InventoryItemComponent item = InventoryItemComponent.Cast(GetOwner().FindComponent(InventoryItemComponent));
		if (item)
		{
			UIInfo info = item.GetUIInfo();
			if (info && !info.GetName().IsEmpty())
				return info.GetName();
		}

		return "Cargo";
	}

	//------------------------------------------------------------------------------------------------
	RplId GetRplId()
	{
		RplComponent rpl = RplComponent.Cast(GetOwner().FindComponent(RplComponent));
		if (!rpl)
			return RplId.Invalid();

		return rpl.Id();
	}

	//------------------------------------------------------------------------------------------------
	//! Server: take the crate out of the world. The vehicle that calls this keeps track of it.
	void Load_S()
	{
		if (!Replication.IsServer() || m_bLoaded || !m_bLoadable)
			return;

		vector transform[4];
		GetOwner().GetWorldTransform(transform);
		transform[3] = transform[3] - Vector(0, LIMBO_DEPTH, 0);
		Place_S(transform, true);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: put the crate back into the world at transform
	void Unload_S(vector transform[4])
	{
		if (!Replication.IsServer() || !m_bLoaded)
			return;

		Place_S(transform, false);
	}

	//------------------------------------------------------------------------------------------------
	protected void Place_S(vector transform[4], bool loaded)
	{
		IEntity owner = GetOwner();
		vector previousPosition = owner.GetOrigin();

		m_bLoaded = loaded;
		m_bMoved = true;
		m_vPosition = transform[3];
		m_vAngles = Math3D.MatrixToAngles(transform);
		ApplyTransform();

		// Tell replication the node jumped, so it is streamed to the players around its new place
		RplComponent rpl = RplComponent.Cast(owner.FindComponent(RplComponent));
		if (rpl)
			rpl.ForceNodeMovement(previousPosition);

		Rpc(RpcDo_Place, m_vPosition, m_vAngles, m_bLoaded);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_Place(vector position, vector angles, bool loaded)
	{
		m_bLoaded = loaded;
		m_bMoved = true;
		m_vPosition = position;
		m_vAngles = angles;
		ApplyTransform();
	}

	//------------------------------------------------------------------------------------------------
	//! Same steps as vanilla's SCR_EditableEntityComponent.SetTransformBroadcast for a prop
	protected void ApplyTransform()
	{
		GenericEntity owner = GenericEntity.Cast(GetOwner());
		if (!owner)
			return;

		vector transform[4];
		Math3D.AnglesToMatrix(m_vAngles, transform);
		transform[3] = m_vPosition;

		float scale = owner.GetScale();
		owner.SetWorldTransform(transform);
		owner.SetScale(scale);
		owner.Update();
		owner.OnTransformReset();

		// Arsenals are Game Master entities with a stored position: move their icon along
		SCR_EditableEntityComponent editable = SCR_EditableEntityComponent.Cast(owner.FindComponent(SCR_EditableEntityComponent));
		if (!editable)
			return;

		editable.UpdateStaticPos();
		SCR_EditableEntityCore core = SCR_EditableEntityCore.Cast(SCR_EditableEntityCore.GetInstance(SCR_EditableEntityCore));
		if (core)
			core.Event_OnEntityTransformChanged.Invoke(editable);
	}

	//------------------------------------------------------------------------------------------------
	override bool RplSave(ScriptBitWriter writer)
	{
		writer.WriteBool(m_bMoved);
		if (m_bMoved)
		{
			// Where the crate is now: a Game Master may have moved it since it was unloaded
			vector transform[4];
			GetOwner().GetWorldTransform(transform);
			writer.WriteBool(m_bLoaded);
			writer.WriteVector(transform[3]);
			writer.WriteVector(Math3D.MatrixToAngles(transform));
		}

		return true;
	}

	//------------------------------------------------------------------------------------------------
	override bool RplLoad(ScriptBitReader reader)
	{
		reader.ReadBool(m_bMoved);
		if (!m_bMoved)
			return true;

		reader.ReadBool(m_bLoaded);
		reader.ReadVector(m_vPosition);
		reader.ReadVector(m_vAngles);
		ApplyTransform();
		return true;
	}
}
