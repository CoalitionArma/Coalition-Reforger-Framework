//------------------------------------------------------------------------------------
// CRF_RespawnWaveEventComponent: a mission maker's own respawn wave trigger, no scripting
//
// Put it on any object that can be destroyed (it has a damage manager) or on a trigger entity
// (SCR_BaseTriggerEntity and its children). When the object is destroyed, or a player sets off the
// trigger, a side's leader gets one respawn wave.
//
// Needs CRF_LeaderRespawnWaveComponent on the COA_Lobby gamemode entity; without it this logs one
// warning and does nothing. Server only: two event handlers, no frame event, no timer.
//------------------------------------------------------------------------------------
[ComponentEditorProps(category: "CRF Respawn Wave", description: "Gives a side's leader a respawn wave when this object is destroyed or this trigger is set off")]
class CRF_RespawnWaveEventComponentClass : ScriptComponentClass {}

class CRF_RespawnWaveEventComponent : ScriptComponent
{
	[Attribute("0", UIWidgets.ComboBox, "The side whose leader gets the wave when this object is destroyed or this trigger is set off.", enums: {ParamEnum("Every side", "0"), ParamEnum("BLUFOR", "1"), ParamEnum("OPFOR", "2"), ParamEnum("INDFOR", "4"), ParamEnum("CIV", "8")}, category: "Respawn Wave")]
	protected int m_iSide;

	[Attribute("0", UIWidgets.ComboBox, "On a trigger only: whose players set it off. Only players count, never AI or vehicles.", enums: {ParamEnum("Any player", "0"), ParamEnum("BLUFOR", "1"), ParamEnum("OPFOR", "2"), ParamEnum("INDFOR", "4"), ParamEnum("CIV", "8")}, category: "Respawn Wave: trigger areas only")]
	protected int m_iActivatedBy;

	[Attribute("0", UIWidgets.ComboBox, "On a trigger only: once, or again every time a player sets it off.", enums: {ParamEnum("Once", "0"), ParamEnum("Every time", "1")}, category: "Respawn Wave: trigger areas only")]
	protected int m_iRepeat;

	[Attribute("", UIWidgets.EditBox, "Leave empty: the wave is given straight away.\nOr type a name: nothing is given here, and the rules on CRF_LeaderRespawnWaveComponent with Event \"Custom event\" and this name count it instead (for example a wave for every 3 objects destroyed).", category: "Respawn Wave")]
	protected string m_sEventName;

	protected SCR_DamageManagerComponent m_DamageManager;
	protected bool m_bDone;
	protected static bool s_bWarned;

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		SetEventMask(owner, EntityEvent.INIT);
	}

	override void EOnInit(IEntity owner)
	{
		super.EOnInit(owner);

		if (!GetGame().InPlayMode() || !Replication.IsServer())
			return;

		m_DamageManager = SCR_DamageManagerComponent.Cast(owner.FindComponent(SCR_DamageManagerComponent));
		if (m_DamageManager)
			m_DamageManager.GetOnDamageStateChanged().Insert(OnDamageStateChanged);

		SCR_BaseTriggerEntity trigger = SCR_BaseTriggerEntity.Cast(owner);
		if (trigger)
			trigger.GetOnActivate().Insert(OnTriggerActivate);

		if (!m_DamageManager && !trigger)
			Print(string.Format("[CRF_RespawnWaveEvent] %1 can not be destroyed and is not a trigger: this component does nothing on it.", owner.GetName()), LogLevel.WARNING);
	}

	override void OnDelete(IEntity owner)
	{
		if (m_DamageManager)
			m_DamageManager.GetOnDamageStateChanged().Remove(OnDamageStateChanged);

		SCR_BaseTriggerEntity trigger = SCR_BaseTriggerEntity.Cast(owner);
		if (trigger)
			trigger.GetOnActivate().Remove(OnTriggerActivate);

		super.OnDelete(owner);
	}

	protected void OnDamageStateChanged(EDamageState state)
	{
		if (state == EDamageState.DESTROYED)
			Happen();
	}

	protected void OnTriggerActivate(IEntity ent)
	{
		if (m_bDone && m_iRepeat == 0)
			return;

		int playerId = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(ent);
		if (playerId <= 0)
			return;

		if (m_iActivatedBy != 0)
		{
			int side = CRF_LeaderRespawnWaveComponent.SIDES.Find(CRF_RadioTransmissionEvents.GetPlayerFactionKey(playerId));
			if (side < 0 || (m_iActivatedBy & (1 << side)) == 0)
				return;
		}

		Happen();
	}

	//! The object was destroyed or the trigger was set off
	void Happen()
	{
		if (m_bDone && m_iRepeat == 0)
			return;

		CRF_LeaderRespawnWaveComponent waves = CRF_LeaderRespawnWaveComponent.GetInstance();
		if (!waves)
		{
			if (!s_bWarned)
				Print("[CRF_RespawnWaveEvent] No CRF_LeaderRespawnWaveComponent on the COA_Lobby gamemode entity: respawn wave triggers do nothing.", LogLevel.WARNING);

			s_bWarned = true;
			return;
		}

		// Before the round is live nothing is given, so a "Once" trigger is not used up by it
		if (!CRF_LeaderRespawnWaveComponent.TakesOverAutoWaves())
			return;

		m_bDone = true;

		if (m_sEventName.IsEmpty())
		{
			waves.GiveWaves(m_iSide);
			return;
		}

		// m_iSide is one bit of CRF_ELeaderRespawnWaveSide, or 0 for every side
		FactionKey side;
		for (int i = 0; i < 4; i++)
		{
			if (m_iSide == (1 << i))
				side = CRF_LeaderRespawnWaveComponent.SIDES[i];
		}

		CRF_GamemodeEvents.Fire(m_sEventName, side);
	}
}
