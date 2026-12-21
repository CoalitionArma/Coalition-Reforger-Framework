class CRF_RaidGamemodeComponentClass: SCR_BaseGameModeComponentClass
{
}
 
class CRF_RaidGamemodeComponent: SCR_BaseGameModeComponent
{
	// ------------------------------------------------------------------ attrs
	[Attribute("50", UIWidgets.EditBox, "Percentage of total supply that must be destroyed to trigger an attacker victory.")]
	float m_fWinThresholdPercent;
 
	[Attribute("BLUFOR", UIWidgets.EditBox, "Faction key of the attacking side.")]
	string m_sAttackingSide;
 
	[Attribute("OPFOR", UIWidgets.EditBox, "Faction key of the defending side.")]
	string m_sDefendingSide;

	[Attribute("1", UIWidgets.CheckBox, "Enable/disable map markers for raid targets.")]
	bool m_bEnableMapMarkers;

	// ----------------------------------------------------------------- state
	protected static CRF_RaidGamemodeComponent m_sInstance;

	// Registered items — populated during EOnInit across all RaidItemComponents
	protected ref array<CRF_RaidItemComponent> m_aRegisteredItems = {};

	// Supply totals — m_iTotalSupply is finalized on the first destruction event
	protected int  m_iTotalSupply		= 0;
	protected int  m_iDestroyedSupply	= 0;
	protected bool m_bTotalsReady		= false;
	protected bool m_bVictoryTriggered	= false;

	// Vanilla tasks (CRF_ObjectiveTasks): attackers "Destroy N% of the supplies", defenders "Protect the supplies"
	protected ref map<string, string> m_mTaskIds = new map<string, string>();

	// Client-side HUD state
	protected Widget m_wCurrentAlert;
	protected int    m_iWidgetGeneration = 0;   // used to cancel stale fade callbacks
 
	// --------------------------------------------------------------- ctor/dtor
	void CRF_RaidGamemodeComponent(IEntityComponentSource src, IEntity ent, IEntity parent)
	{
		m_sInstance = this;
	}
 
	void ~CRF_RaidGamemodeComponent(IEntityComponentSource src, IEntity ent, IEntity parent)
	{
		if (m_sInstance == this)
			m_sInstance = null;

		m_wCurrentAlert = null;
	}
 
	// ---------------------------------------------------------------- static
	static CRF_RaidGamemodeComponent GetInstance()
	{
		return m_sInstance;
	}

	static bool GetEnableMapMarkers()
	{
		if (!m_sInstance)
			return true; // Default to true if instance not available
		return m_sInstance.m_bEnableMapMarkers;
	}
 
	// --------------------------------------------------------------- init
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
 
		#ifndef WORKBENCH
		if (!System.IsConsoleApp())
			return;
		#endif
 
		SetEventMask(owner, EntityEvent.INIT);
	}
 
	override void EOnInit(IEntity owner)
	{
		super.EOnInit(owner);
		// Supply total is finalized lazily on the first destruction event. The tasks go up once the
		// round is live (polled: the safestart manager may not exist yet this early).
		GetGame().GetCallqueue().CallLater(WaitForRoundLive, 1000, true);
	}

	// ---------------------------------------------------------------- tasks
	protected void WaitForRoundLive()
	{
		COA_SafestartManager safestartManager = COA_SafestartManager.GetInstance();
		if (safestartManager && !safestartManager.IsRoundLive())
			return;

		GetGame().GetCallqueue().Remove(WaitForRoundLive);
		CreateTasks();
	}

	protected void CreateTasks()
	{
		string threshold = Math.Round(m_fWinThresholdPercent).ToString();

		string attackId = CRF_ObjectiveTasks.MakeId("Raid", "Destroy", m_sAttackingSide);
		string attackName = string.Format("Destroy %1%% of the supplies", threshold);
		string attackDescription = string.Format("Destroy marked enemy equipment and supplies until %1%% of their total value is gone.", threshold);
		if (CRF_ObjectiveTasks.Create(attackId, m_sAttackingSide, attackName, attackDescription, CRF_ObjectiveTasks.ICON_DESTROY, SCR_ETaskState.FAILED))
			m_mTaskIds.Set(m_sAttackingSide, attackId);

		string defendId = CRF_ObjectiveTasks.MakeId("Raid", "Protect", m_sDefendingSide);
		string defendDescription = string.Format("Keep the enemy from destroying %1%% of your marked equipment and supplies.", threshold);
		if (CRF_ObjectiveTasks.Create(defendId, m_sDefendingSide, "Protect the supplies", defendDescription, CRF_ObjectiveTasks.ICON_PROTECT, SCR_ETaskState.COMPLETED))
			m_mTaskIds.Set(m_sDefendingSide, defendId);
	}

	//! Both tasks show how close the attackers are to the threshold
	protected void UpdateTasks(float destroyedPercent)
	{
		if (m_fWinThresholdPercent <= 0)
			return;

		foreach (string faction, string id : m_mTaskIds)
			CRF_ObjectiveTasks.SetProgress(id, destroyedPercent / m_fWinThresholdPercent);
	}

	override void OnDelete(IEntity owner)
	{
		if (GetGame())
		{
			GetGame().GetCallqueue().Remove(FadeAlert);
			GetGame().GetCallqueue().Remove(DeleteAlert);
			GetGame().GetCallqueue().Remove(WaitForRoundLive);
		}

		ClearAlert();
		m_aRegisteredItems.Clear();

		if (m_sInstance == this)
			m_sInstance = null;

		super.OnDelete(owner);
	}
 
	// ---------------------------------------------------------- registration api
	// Called by each CRF_RaidItemComponent during its own EOnInit.
	void RegisterRaidItem(CRF_RaidItemComponent item)
	{
		if (!item || m_aRegisteredItems.Contains(item))
			return;
 
		m_aRegisteredItems.Insert(item);
	}

	void UnregisterRaidItem(CRF_RaidItemComponent item)
	{
		if (item)
			m_aRegisteredItems.RemoveItem(item);
	}
 
	// ---------------------------------------------------------- supply totalling
	// Called once, on the first destruction event, to lock in the total.
	// By the time a player can destroy anything the scenario is fully loaded,
	// so every item will have already called RegisterRaidItem().
	protected void FinalizeSupplyTotal()
	{
		m_iTotalSupply = 0;
		foreach (CRF_RaidItemComponent item : m_aRegisteredItems)
		{
			if (item)
				m_iTotalSupply += item.GetSupplyValue();
		}
 
		m_bTotalsReady = true;
		Print(string.Format("[CRF_Raid] Supply pool finalized on first destruction: %1 total supply across %2 registered items.",
			m_iTotalSupply, m_aRegisteredItems.Count()));
	}
 
	// ----------------------------------------------------------- destruction api
	// Called by CRF_RaidItemComponent when its entity reaches EDamageState.DESTROYED.
	void OnItemDestroyed(CRF_RaidItemComponent item)
	{
		if (!item || m_bVictoryTriggered)
			return;

		// Lost before safestart ended: it leaves the pool instead of counting for the attackers
		COA_SafestartManager safestartManager = COA_SafestartManager.GetInstance();
		if (safestartManager && !safestartManager.IsRoundLive())
		{
			m_aRegisteredItems.RemoveItem(item);
			Print(string.Format("[CRF_Raid] %1 was lost before the round went live: removed from the supply pool.", item.GetOwner()), LogLevel.WARNING);
			return;
		}

		// Finalize the supply total on the very first destruction if not yet done.
		// This is more reliable than a fixed startup delay on slow-loading servers.
		if (!m_bTotalsReady)
			FinalizeSupplyTotal();
 
		m_iDestroyedSupply += item.GetSupplyValue();
 
		if (m_iTotalSupply == 0)
		{
			Print("[CRF_Raid] WARNING: Total supply is 0 after finalization — check that RaidItemComponents registered correctly.", LogLevel.WARNING);
			return;
		}
 
		float destroyedPercent = (float)m_iDestroyedSupply / (float)m_iTotalSupply * 100.0;
 
		// Broadcast HUD update to all clients
		Rpc(RpcDo_ShowDestructionUpdate, destroyedPercent);
		UpdateTasks(destroyedPercent);

		// Check win condition
		if (destroyedPercent >= m_fWinThresholdPercent && !m_bVictoryTriggered)
		{
			m_bVictoryTriggered = true;
			CRF_ObjectiveTasks.Resolve(m_mTaskIds, m_sAttackingSide);
			Rpc(RpcDo_BroadcastMessage, string.Format("Attackers have destroyed enough equipment! %1%% destroyed — attacker victory!",
				Math.Round(destroyedPercent).ToString()));
		}
	}
 
	// ---------------------------------------------------------------- RPCs
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_BroadcastMessage(string message)
	{
		SCR_PopUpNotification notification = SCR_PopUpNotification.GetInstance();
		if (notification)
			notification.PopupMsg(message);
	}
 
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_ShowDestructionUpdate(float destroyedPercent)
	{
		// Clean up any existing alert widget
		if (m_wCurrentAlert)
			ClearAlert();
 
		m_iWidgetGeneration++;
		int thisGeneration = m_iWidgetGeneration;
 
		if (!GetGame() || !GetGame().GetWorkspace())
			return;

		m_wCurrentAlert = GetGame().GetWorkspace().CreateWidgets("{66DCB94B8F932419}UI/layouts/HUD/Raid/RaidPopUp.layout");
		if (!m_wCurrentAlert)
			return;
 
		m_wCurrentAlert.SetOpacity(0);
		AnimateWidget.Opacity(m_wCurrentAlert, 1, 0.5);
 
		// "X% / Y%" label
		TextWidget labelWidget = TextWidget.Cast(m_wCurrentAlert.FindWidget("TotalAdded"));
		if (labelWidget)
			labelWidget.SetText(string.Format("%1%% / %2%%",
				Math.Round(destroyedPercent).ToString(),
				Math.Round(m_fWinThresholdPercent).ToString()));
 
		// Progress bar scaled so 100% full = win threshold reached
		ProgressBarWidget progressWidget = ProgressBarWidget.Cast(m_wCurrentAlert.FindWidget("Progress"));
		if (progressWidget)
		{
			float barPercent = 0;
			if (m_fWinThresholdPercent > 0)
				barPercent = destroyedPercent / m_fWinThresholdPercent * 100.0;
			progressWidget.SetCurrent(Math.Clamp(barPercent, 0, 100));
		}
 
		// Fade out after 5 seconds, but only if no newer alert has appeared
		GetGame().GetCallqueue().CallLater(FadeAlert, 5000, false, thisGeneration);
	}
 
	// --------------------------------------------------------------- helpers
	protected void FadeAlert(int generation)
	{
		// A newer alert has since been shown — let that one manage its own fade
		if (generation != m_iWidgetGeneration || !m_wCurrentAlert)
			return;
 
		AnimateWidget.Opacity(m_wCurrentAlert, 0, 1.0);
		GetGame().GetCallqueue().CallLater(DeleteAlert, 1100, false, generation);
	}
 
	protected void DeleteAlert(int generation)
	{
		if (generation != m_iWidgetGeneration || !m_wCurrentAlert)
			return;
 
		ClearAlert();
	}

	protected void ClearAlert()
	{
		Widget alert = m_wCurrentAlert;
		m_wCurrentAlert = null;
		m_iWidgetGeneration++;

		if (!alert)
			return;

		AnimateWidget.StopAllAnimations(alert);
		alert.RemoveFromHierarchy();
	}

	//------------------------------------------------------------------------------------------------
	//! Admin menu, Mission Settings tab (see COA_MissionSettings)
	override void COA_GetMissionSettings(notnull COA_MissionSettings settings)
	{
		super.COA_GetMissionSettings(settings);

		settings.SetGroup("Raid");
		settings.AddFloat("m_fWinThresholdPercent", "Win threshold (%)", m_fWinThresholdPercent);
	}

	//------------------------------------------------------------------------------------------------
	override bool COA_SetMissionSetting(string name, float value)
	{
		switch (name)
		{
			case "m_fWinThresholdPercent": m_fWinThresholdPercent = value; return true;
		}

		return super.COA_SetMissionSetting(name, value);
	}
}
