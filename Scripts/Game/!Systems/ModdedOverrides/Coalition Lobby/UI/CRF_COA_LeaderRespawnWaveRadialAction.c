//! Adds "Call Reinforcement wave" to the player radial menu, in its own Command category, for the leader who holds
//! their side's waves (CRF_LeaderRespawnWaveComponent). Missions without the component never show it.
modded class COA_UtilityRadialActions
{
	// Player-facing text. Every sentence a player reads from this file is here.
	protected static const string CRF_WAVE_ENTRY = "Call Reinforcement wave";
	protected static const string CRF_WAVE_ENTRY_READY = "Call Reinforcement wave (%1)";
	protected static const string CRF_WAVE_ENTRY_NONE = "Reinforcement wave (0 available)";
	protected static const string CRF_WAVE_ENTRY_COOLDOWN = "Reinforcement wave (%1): ready in %2 s";
	protected static const string CRF_WAVE_ENTRY_HELD_BY = "Reinforcement wave (%1): held by %2";
	protected static const string CRF_WAVE_ENTRY_NO_LEADER = "Reinforcement wave (%1): no leader up";
	protected static const string CRF_WAVE_DIALOG_TITLE = "Call Reinforcement Wave";
	protected static const string CRF_WAVE_DIALOG_NOBODY_DEAD = "Nobody on %F is dead. Calling now only brings back destroyed vehicles. Call anyway?";
	protected static const string CRF_WAVE_DIALOG_CONFIRM = "Bring back every dead player on %F now? This uses one of your side's waves.";

	protected ref SCR_SelectionMenuEntry m_LeaderRespawnWave;
	protected string m_sLeaderRespawnWaveBlocked;	//!< why the entry does nothing right now, empty when it works
	protected int m_iLeaderRespawnWaveSide = -1;	//!< the side the open confirmation is for

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		COA_PlayerRadialMenuManager radialMenu = COA_PlayerRadialMenuManager.Cast(owner.FindComponent(COA_PlayerRadialMenuManager));
		if (!radialMenu)
			return;

		m_LeaderRespawnWave = new SCR_SelectionMenuEntry();
		m_LeaderRespawnWave.SetId("support_leader_respawn_wave");
		m_LeaderRespawnWave.SetName(CRF_WAVE_ENTRY);
		m_LeaderRespawnWave.SetIconFromDeafaultImageSet("players");	// the game's own spelling
		radialMenu.RegisterEntry("Command", m_LeaderRespawnWave);
	}

	//------------------------------------------------------------------------------------------------
	//! Runs when the radial menu opens. The menu leaves out disabled entries, so "hidden" is disabled,
	//! and "can't right now" stays enabled with the reason as its name.
	override protected void UpdateAvailability()
	{
		super.UpdateAvailability();

		if (!m_LeaderRespawnWave)
			return;

		CRF_LeaderRespawnWaveComponent leaderWaves = CRF_LeaderRespawnWaveComponent.GetInstance();
		if (!leaderWaves)
		{
			m_LeaderRespawnWave.Enable(false);
			return;
		}

		int side;
		int playerId = SCR_PlayerController.GetLocalPlayerId();
		CRF_ELeaderRespawnWaveState state = leaderWaves.GetCallState(playerId, side);
		if (state == CRF_ELeaderRespawnWaveState.NOT_HOLDER)
			side = leaderWaves.GetWaveSide(playerId);

		m_LeaderRespawnWave.Enable(side >= 0 && leaderWaves.IsLive());
		if (!m_LeaderRespawnWave.IsEnabled())
			return;

		m_sLeaderRespawnWaveBlocked = string.Empty;
		if (state == CRF_ELeaderRespawnWaveState.NOT_HOLDER)
		{
			// The rest of the side sees who holds the waves, from the replicated holder
			int holder = leaderWaves.GetHolder(side);
			if (holder > 0)
				m_sLeaderRespawnWaveBlocked = string.Format(CRF_WAVE_ENTRY_HELD_BY, leaderWaves.GetWavesHeld(side), leaderWaves.PlayerLabel(holder));
			else
				m_sLeaderRespawnWaveBlocked = string.Format(CRF_WAVE_ENTRY_NO_LEADER, leaderWaves.GetWavesHeld(side));

			m_LeaderRespawnWave.SetName(m_sLeaderRespawnWaveBlocked);
			return;
		}

		if (state == CRF_ELeaderRespawnWaveState.READY)
		{
			m_LeaderRespawnWave.SetName(string.Format(CRF_WAVE_ENTRY_READY, leaderWaves.GetWavesHeld(side)));
			return;
		}

		if (state == CRF_ELeaderRespawnWaveState.NO_WAVES)
			m_sLeaderRespawnWaveBlocked = CRF_WAVE_ENTRY_NONE;
		else
			m_sLeaderRespawnWaveBlocked = string.Format(CRF_WAVE_ENTRY_COOLDOWN, leaderWaves.GetWavesHeld(side), leaderWaves.GetCooldownRemaining(side));

		m_LeaderRespawnWave.SetName(m_sLeaderRespawnWaveBlocked);
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnPerformAction(SCR_SelectionMenuEntry entry)
	{
		if (entry != m_LeaderRespawnWave)
		{
			super.OnPerformAction(entry);
			return;
		}

		if (!m_sLeaderRespawnWaveBlocked.IsEmpty())
			return;

		// Only a holder who can call right now gets the dialog
		int side = -1;
		CRF_LeaderRespawnWaveComponent leaderWaves = CRF_LeaderRespawnWaveComponent.GetInstance();
		if (!leaderWaves || leaderWaves.GetCallState(SCR_PlayerController.GetLocalPlayerId(), side) != CRF_ELeaderRespawnWaveState.READY)
			return;

		// Vanilla OK / Cancel dialog with our own text
		SCR_ConfigurableDialogUi dialog = SCR_CommonDialogs.CreateDialog("scenario_restart");
		if (!dialog)
			return;

		dialog.SetTitle(CRF_WAVE_DIALOG_TITLE);

		// The server refuses the call if the caller has changed side by the time they confirm
		m_iLeaderRespawnWaveSide = side;

		// A wave also brings back the side's destroyed vehicles, so a call with nobody dead still works
		if (leaderWaves.CountDead(side) == 0)
			dialog.SetMessage(CRF_LeaderRespawnWaveComponent.WithSide(CRF_WAVE_DIALOG_NOBODY_DEAD, side));
		else
			dialog.SetMessage(CRF_LeaderRespawnWaveComponent.WithSide(CRF_WAVE_DIALOG_CONFIRM, side));
		dialog.m_OnConfirm.Insert(OnLeaderRespawnWaveConfirmed);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnLeaderRespawnWaveConfirmed(SCR_ConfigurableDialogUi dialog)
	{
		COA_PlayerRplToAuthorityManager authorityManager = COA_PlayerRplToAuthorityManager.GetInstance();
		if (authorityManager)
			authorityManager.RequestLeaderRespawnWave(m_iLeaderRespawnWaveSide);
	}
}

//! Gives the radial menu's Command category its icon. The Lobby builds each category with the default
//! icon and has no way to set one, so it is set here once the menu is built, each time it opens.
//! Any entry registered under "Command" by any feature gets the same category.
modded class COA_PlayerRadialMenuManager
{
	//------------------------------------------------------------------------------------------------
	override protected void BuildMenu()
	{
		super.BuildMenu();

		if (!m_RadialMenu)
			return;

		foreach (SCR_SelectionMenuEntry entry : m_RadialMenu.GetEntries())
		{
			if (entry && entry.GetId() == "Command")
			{
				// The game's "Commanding" radial icon, redrawn to fill its cell like the other category icons
				entry.SetIcon("{9DA1E6D890B2C6E9}UI/Images/Icons/CRF_RadialCommand.edds");
				return;
			}
		}
	}
}
