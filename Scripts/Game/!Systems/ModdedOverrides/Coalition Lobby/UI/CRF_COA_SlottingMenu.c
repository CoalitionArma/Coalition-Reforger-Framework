modded class COA_SlottingMenu
{
	// Admin BALANCE SLOTS / RESET buttons (CRF_SlotBalancer)
	protected static const ResourceName CRF_BALANCE_SLOTS_LAYOUT = "{EA18A89623929C36}UI/layouts/Menus/Slotting/CRF_BalanceSlots.layout";
	protected Widget m_wCRFBalanceSlots;

    /**
	 * Called when the menu is opened
	 * Initializes UI elements and sets up event listeners
	 */
	override void OnMenuOpen()
	{
		super.OnMenuOpen();

		// Don't open this menu on dedicated servers
		if (RplSession.Mode() == RplMode.Dedicated) {
			Close();
			return;
		}

		CreateBalanceSlotsButtons();

		// Fetch community tags + ranks and register for updates when they arrive
		CRF_CommunityTagManager tagMgr = CRF_CommunityTagManager.GetInstance();
		if (tagMgr)
		{
			tagMgr.FetchPlayerInfo();
			tagMgr.GetOnPlayerInfoUpdated().Remove(RefreshTagsAndRanks);
			tagMgr.GetOnPlayerInfoUpdated().Insert(RefreshTagsAndRanks);
			tagMgr.GetOnPlayerRosterChanged().Remove(OnPlayerRosterChanged);
			tagMgr.GetOnPlayerRosterChanged().Insert(OnPlayerRosterChanged);
		}
    }

	/**
	 * Called when menu is closed
	 */
	override void OnMenuClose()
	{
		super.OnMenuClose();

		CRF_CommunityTagManager tagMgr = CRF_CommunityTagManager.GetInstance();
		if (tagMgr)
		{
			tagMgr.GetOnPlayerInfoUpdated().Remove(RefreshTagsAndRanks);
			tagMgr.GetOnPlayerRosterChanged().Remove(OnPlayerRosterChanged);
		};

		m_wCRFBalanceSlots = null;
    }

	//------------------------------------------------------------------------------------------------
	override void OnMenuUpdate(float tDelta)
	{
		super.OnMenuUpdate(tDelta);

		UpdateBalanceSlotsButtons();
	}

	//------------------------------------------------------------------------------------------------
	protected void CreateBalanceSlotsButtons()
	{
		Widget strip = m_wRoot.FindAnyWidget("AdminStrip");
		if (!strip)
			return;

		m_wCRFBalanceSlots = GetGame().GetWorkspace().CreateWidgets(CRF_BALANCE_SLOTS_LAYOUT, strip);
		if (!m_wCRFBalanceSlots)
			return;

		SCR_ButtonBaseComponent balanceButton = FindBalanceSlotsButton("BalanceButton");
		if (balanceButton)
			balanceButton.m_OnClicked.Insert(OnBalanceSlotsClicked);

		SCR_ButtonBaseComponent resetButton = FindBalanceSlotsButton("ResetButton");
		if (resetButton)
			resetButton.m_OnClicked.Insert(OnResetBalanceClicked);

		UpdateBalanceSlotsButtons();
	}

	//------------------------------------------------------------------------------------------------
	protected SCR_ButtonBaseComponent FindBalanceSlotsButton(string widgetName)
	{
		ButtonWidget button = ButtonWidget.Cast(m_wCRFBalanceSlots.FindAnyWidget(widgetName));
		if (!button)
			return null;

		return SCR_ButtonBaseComponent.Cast(button.FindHandler(SCR_ButtonBaseComponent));
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateBalanceSlotsButtons()
	{
		if (!m_wCRFBalanceSlots || !m_Gamemode)
			return;

		bool show = m_Gamemode.m_GamemodeState < COA_EGamemodeState.GAME
			&& CRF_SlotBalancer.HasValidRatio(m_Gamemode)
			&& SCR_Global.IsAdmin(SCR_PlayerController.GetLocalPlayerId());

		if (m_wCRFBalanceSlots.IsVisible() != show)
			m_wCRFBalanceSlots.SetVisible(show);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnBalanceSlotsClicked()
	{
		RequestBalanceSlots(false);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnResetBalanceClicked()
	{
		RequestBalanceSlots(true);
	}

	//------------------------------------------------------------------------------------------------
	protected void RequestBalanceSlots(bool reset)
	{
		if (!SCR_Global.IsAdmin(SCR_PlayerController.GetLocalPlayerId()))
			return;

		COA_PlayerRplToAuthorityManager authorityManager = COA_PlayerRplToAuthorityManager.GetInstance();
		if (authorityManager)
			authorityManager.RequestBalanceSlots(reset);
	}

	//------------------------------------------------------------------------------------------------
	//! Uses the balancer's split so the readout matches; the Lobby's integer division showed 3 : 2 for 9 players at 3:2
	private override void UpdateRatioCalculation(int playerCount)
	{
		EditBoxWidget leftBox = EditBoxWidget.Cast(GetCachedWidget("RatioBox1"));
		EditBoxWidget rightBox = EditBoxWidget.Cast(GetCachedWidget("RatioBox2"));
		TextWidget finalText = TextWidget.Cast(GetCachedWidget("Final"));
		if (!leftBox || !rightBox || !finalText)
			return;

		int leftRatio = leftBox.GetText().ToInt();
		int rightRatio = rightBox.GetText().ToInt();
		if (leftRatio < 0 || rightRatio < 0 || leftRatio + rightRatio == 0)
			return;

		int leftPlayers, rightPlayers;
		CRF_SlotBalancer.GetTargets(playerCount, leftRatio, rightRatio, leftPlayers, rightPlayers);
		finalText.SetText(leftPlayers.ToString() + " : " + rightPlayers.ToString());
	}

	/**
	 * Updates the slot display UI with current data
	 * Shows available slots for the selected faction
	 */
	//! Lightweight refresh — updates only tag and rank widgets on already-displayed list items.
	//! Called when the async tag/rank fetch completes; avoids a full rebuild of the slot list.
	protected void RefreshTagsAndRanks()
	{
		CRF_CommunityTagManager tagMgr = CRF_CommunityTagManager.GetInstance();
		if (!tagMgr)
			return;

		map<int, ref COA_SlotData> slotMap = COA_SlottingManager.GetInstance().GetSlotMap();

		// Update slot list
		for (int i = 0; i < m_cSlotListBoxComponent.GetItemCount(); i++)
		{
			COA_ListBoxElementComponent elem = m_cSlotListBoxComponent.GetCRFElementComponent(i);
			if (!elem)
				continue;
			COA_SlotData slotData;
			if (!slotMap.Find(elem.m_iSlotId, slotData) || !slotData)
				continue;
			int playerId = slotData.GetSlotCurrentPlayerId();
			if (playerId <= 0)
				continue;
			elem.SetTagText(tagMgr.GetPlayerTag(playerId));
			elem.SetRankChevron(tagMgr.GetPlayerXp(playerId), tagMgr.GetPlayerRankTrack(playerId));
		}

		// Update ORBAT list
		for (int i = 0; i < m_cOrbatListBoxComponent.GetItemCount(); i++)
		{
			COA_ListBoxElementComponent elem = m_cOrbatListBoxComponent.GetCRFElementComponent(i);
			if (!elem)
				continue;
			COA_SlotData slotData;
			if (!slotMap.Find(elem.m_iSlotId, slotData) || !slotData)
				continue;
			int playerId = slotData.GetSlotCurrentPlayerId();
			if (playerId <= 0)
				continue;
			elem.SetTagText(tagMgr.GetPlayerTag(playerId));
			elem.SetRankChevron(tagMgr.GetPlayerXp(playerId), tagMgr.GetPlayerRankTrack(playerId));
		}

		// Update unslotted players list
		// Use m_iPlayerId stored on each element — avoids fragile index-order matching.
		for (int i = 0; i < m_cUnslotPlayerListBoxComponent.GetItemCount(); i++)
		{
			SCR_ListBoxElementComponent comp = m_cUnslotPlayerListBoxComponent.GetElementComponent(i);
			COA_ListBoxElementComponent crfComp = COA_ListBoxElementComponent.Cast(comp);
			if (!crfComp || crfComp.m_iPlayerId <= 0)
				continue;
			crfComp.SetTagText(tagMgr.GetPlayerTag(crfComp.m_iPlayerId));
			crfComp.SetRankChevron(tagMgr.GetPlayerXp(crfComp.m_iPlayerId), tagMgr.GetPlayerRankTrack(crfComp.m_iPlayerId));
		}

		// Player names carry the admin-only lead count (WithLeadCount), which is baked in when a row
		// is built - rebuild both player lists once so newly arrived counts show
		m_sPlayerListSignature = "";
		UpdateUnslottedPlayersList();
	}


	//------------------------------------------------------------------------------------------------
	override protected void OnSlotRowBuilt(int slotIndex, COA_SlotData slotData)
	{
		super.OnSlotRowBuilt(slotIndex, slotData);
		COA_GamemodeManager.ApplySlotIconColor(m_cSlotListBoxComponent, slotIndex, slotData.GetSlotId());
		ApplyTagAndRank(m_cSlotListBoxComponent.GetCRFElementComponent(slotIndex), slotData.GetSlotCurrentPlayerId());
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnOrbatRowBuilt(int orbatIndex, COA_SlotData slotData)
	{
		super.OnOrbatRowBuilt(orbatIndex, slotData);
		COA_GamemodeManager.ApplySlotIconColor(m_cOrbatListBoxComponent, orbatIndex, slotData.GetSlotId());
		ApplyTagAndRank(m_cOrbatListBoxComponent.GetCRFElementComponent(orbatIndex), slotData.GetSlotCurrentPlayerId());
	}

	//------------------------------------------------------------------------------------------------
	override protected string GetPlayerListName(int playerId, string name)
	{
		return WithLeadCount(playerId, super.GetPlayerListName(playerId, name));
	}

	//------------------------------------------------------------------------------------------------
	override protected void OnPlayerRowBuilt(COA_ListBoxElementComponent elem, int playerId)
	{
		super.OnPlayerRowBuilt(elem, playerId);
		ApplyTagAndRank(elem, playerId);
	}

	//------------------------------------------------------------------------------------------------
	//! Community tag and rank chevron of a row's player; empty rows show neither
	//! \param[in] elem
	//! \param[in] playerId
	protected void ApplyTagAndRank(COA_ListBoxElementComponent elem, int playerId)
	{
		if (!elem)
			return;

		string tag;
		int xp = -1;
		string track = "enlisted";
		CRF_CommunityTagManager tagManager = CRF_CommunityTagManager.GetInstance();
		if (tagManager && playerId > 0)
		{
			tag = tagManager.GetPlayerTag(playerId);
			xp = tagManager.GetPlayerXp(playerId);
			track = tagManager.GetPlayerRankTrack(playerId);
		}

		elem.SetTagText(tag);
		elem.SetRankChevron(xp, track);
	}

	/**
	 * For admins and moderators, appends how many rounds the player has led a squad or higher
	 * (from the website's ORBAT history) to help with handing out leadership slots.
	 */
	protected string WithLeadCount(int playerId, string playerName)
	{
		CRF_CommunityTagManager tagManager = CRF_CommunityTagManager.GetInstance();
		if (!tagManager)
			return playerName;

		COA_PermissionManager permissionManager = COA_PermissionManager.GetInstance();
		if (!SCR_Global.IsAdmin(SCR_PlayerController.GetLocalPlayerId()) && !(permissionManager && permissionManager.IsModerator()))
			return playerName;

		int leads = tagManager.GetPlayerLeadCount(playerId);
		if (leads <= 0)
			return playerName;

		return string.Format("%1  ·  Led %2", playerName, leads);
	}
}