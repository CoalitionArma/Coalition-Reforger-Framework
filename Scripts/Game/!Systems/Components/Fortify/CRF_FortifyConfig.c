//------------------------------------------------------------------------------------
// CRF Fortify: data classes
//
// CRF_FortifyObject      one placeable object (config)
// CRF_FortifyObjectList  config root holding a list of them (Configs/Fortify/CRF_FortifyObjects_Default.conf)
// CRF_FortifyBudget      one side's budget (attribute of CRF_FortifyManagerComponent)
// CRF_FortifyPlaced / CRF_FortifyPending  server-only records
//------------------------------------------------------------------------------------

//! What the server answers to a place / remove request (sent to the requesting player only)
enum CRF_EFortifyResult
{
	PLACED,			//!< value = budget left
	BUILDING,		//!< value = seconds until it is built
	REMOVED,		//!< value = points refunded
	CLOSED,			//!< fortification is over (safe start ended)
	NO_BUDGET,
	LIMIT,			//!< the side already has as many of this object as allowed
	TOO_FAR,
	OUTSIDE_AREA,
	NO_TOOL,
	NOT_YOURS,		//!< remove: not a fortification, or the other side's
	CANCELLED,		//!< timed build: the builder died or walked away, points returned
	BUSY,			//!< the player is still building something
	FAILED,
	ABORTED			//!< timed build: the builder called it off, value = points returned
}

//------------------------------------------------------------------------------------
[BaseContainerProps(), SCR_BaseContainerCustomTitleResourceName("m_sPrefab", true)]
class CRF_FortifyObject
{
	[Attribute("", UIWidgets.ResourcePickerThumbnail, "Prefab that gets placed. It MUST have an RplComponent, or clients never see it: use the editable prefabs (PrefabsEditable/Auto/..., the ones Game Master places).", params: "et")]
	ResourceName m_sPrefab;

	[Attribute("", UIWidgets.ResourcePickerThumbnail, "Optional: the same object in the green look (for sandbags, the plastic prefab). Players switch between the two looks in the fortify menu; cost and limit are shared. Same rule as Prefab: it needs an RplComponent.", params: "et")]
	ResourceName m_sGreenPrefab;

	[Attribute("", UIWidgets.EditBox, "Name shown in the fortify menu. Empty: the prefab's Game Master name, or its file name.")]
	string m_sName;

	[Attribute("10", UIWidgets.EditBox, "Points one of these costs from the side's budget.", params: "0 100000 1")]
	int m_iCost;

	[Attribute("0", UIWidgets.EditBox, "How many of these one side can have standing at once. 0 = no limit.", params: "0 1000 1")]
	int m_iLimit;

	[Attribute("1", UIWidgets.CheckBox, "Tilt the object to follow the ground it stands on. Off: it always stands upright.")]
	bool m_bAlignToSurface;

	[Attribute("0", UIWidgets.CheckBox, "The object can be placed anywhere in the air, level, where the player aims (walkways, ladders). It does not snap to the ground and may overlap other objects.")]
	bool m_bFreePlacement;

	[Attribute("3", UIWidgets.EditBox, "Free Placement: how far in front of the player the object is held, in metres. It stops at the first surface in the way.", params: "1 7 0.1")]
	float m_fFreeDistance;
}

//------------------------------------------------------------------------------------
[BaseContainerProps(configRoot: true)]
class CRF_FortifyObjectList
{
	[Attribute("", UIWidgets.Object, "Objects players can place with the fortify hammer")]
	ref array<ref CRF_FortifyObject> m_aObjects;
}

//------------------------------------------------------------------------------------
[BaseContainerProps(), SCR_BaseContainerCustomTitleField("m_sFactionKey")]
class CRF_FortifyBudget
{
	[Attribute("BLUFOR", UIWidgets.EditBox, "Faction key of the side this budget belongs to. A side without an entry cannot fortify.")]
	string m_sFactionKey;

	[Attribute("200", UIWidgets.EditBox, "Points the whole side shares.", params: "0 1000000 1")]
	int m_iBudget;

	[Attribute("", UIWidgets.EditBox, "Optional: name of an entity in the world. This side can then only place objects within Area Radius of it. Empty = anywhere.")]
	string m_sAreaEntityName;

	[Attribute("150", UIWidgets.EditBox, "Radius around the area entity, in metres.", params: "1 100000 1")]
	float m_fAreaRadius;
}

//------------------------------------------------------------------------------------
//! Server: one standing fortification
class CRF_FortifyPlaced
{
	IEntity m_Entity;
	int m_iBudgetIndex;
	int m_iObjectIndex;
	int m_iCost;
}

//------------------------------------------------------------------------------------
//! Server: one fortification still being built (timed builds)
class CRF_FortifyPending
{
	int m_iPlayerId;
	int m_iBudgetIndex;
	int m_iObjectIndex;
	bool m_bGreen;
	int m_iCost;
	IEntity m_Character;
	vector m_vTransform[4];
}
