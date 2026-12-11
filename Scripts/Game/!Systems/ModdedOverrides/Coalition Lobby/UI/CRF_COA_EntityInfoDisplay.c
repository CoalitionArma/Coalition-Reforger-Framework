//------------------------------------------------------------------------------------------------
//! The spectated player's emblem (made on the website, see CRF_Emblem) beside the Lobby's follow-mode
//! card, while spectating someone directly - added by the CRF, so the Lobby's card and layout stay as
//! they are. Same emblem cache as the killed-by card (CRF_EmblemStore).
modded class COA_EntityInfoDisplay
{
	protected static const ResourceName CRF_SPECTATOR_EMBLEM_LAYOUT = "{2224FAB10746C1E0}UI/layouts/Emblems/CRF_SpectatorEmblem.layout";
	protected static const float CRF_SPECTATOR_EMBLEM_SIZE = 80;	// SpectatorEmblem in that layout

	protected Widget m_wCRFEmblem;
	// What is drawn now: the spectator menu updates the card constantly, and drawing rebuilds every layer
	protected int m_iCRFEmblemPlayerId;
	protected string m_sCRFEmblemData;
	protected IEntity m_CRFEmblemLoggedEntity;	// one log line per followed entity

	//------------------------------------------------------------------------------------------------
	override void UpdateEntityInfoDisplay(IEntity specEntity)
	{
		super.UpdateEntityInfoDisplay(specEntity);
		CRF_UpdateEmblem(specEntity);
	}

	//------------------------------------------------------------------------------------------------
	//! Same lookup as the Lobby's card: the controlling player, else whoever holds the character's slot
	//! (a body nobody controls any more)
	protected int CRF_GetSpectatedPlayerId(IEntity specEntity)
	{
		if (!specEntity)
			return 0;

		int playerId = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(specEntity);
		if (playerId > 0)
			return playerId;

		RplComponent rpl = RplComponent.Cast(specEntity.FindComponent(RplComponent));
		COA_SlottingManager slottingManager = COA_SlottingManager.GetInstance();
		if (!rpl || !slottingManager)
			return 0;

		COA_SlotData slotData = slottingManager.GetSlotDataFromCharacter(rpl.Id());
		if (!slotData)
			return 0;

		return slotData.GetSlotCurrentPlayerId();
	}

	//------------------------------------------------------------------------------------------------
	//! The emblem sits left of the card, outside its bounds, so it is a sibling of the card (placed from
	//! the card's own slot) and never a child that the card could clip
	protected bool CRF_CreateEmblem()
	{
		if (!m_wEntityInfoDisplay)
			return false;

		Widget parent = m_wEntityInfoDisplay.GetParent();
		if (!parent)
			return false;

		m_wCRFEmblem = GetGame().GetWorkspace().CreateWidgets(CRF_SPECTATOR_EMBLEM_LAYOUT, parent);
		if (!m_wCRFEmblem)
			return false;

		// The layout's position is its offset from the card's top left corner
		vector anchor = FrameSlot.GetAnchorMin(m_wEntityInfoDisplay);
		FrameSlot.SetAnchorMin(m_wCRFEmblem, anchor[0], anchor[1]);
		FrameSlot.SetAnchorMax(m_wCRFEmblem, anchor[0], anchor[1]);
		FrameSlot.SetPos(m_wCRFEmblem, FrameSlot.GetPosX(m_wEntityInfoDisplay) + FrameSlot.GetPosX(m_wCRFEmblem), FrameSlot.GetPosY(m_wEntityInfoDisplay) + FrameSlot.GetPosY(m_wCRFEmblem));
		FrameSlot.SetSize(m_wCRFEmblem, CRF_SPECTATOR_EMBLEM_SIZE, CRF_SPECTATOR_EMBLEM_SIZE);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void CRF_UpdateEmblem(IEntity specEntity)
	{
		int playerId = CRF_GetSpectatedPlayerId(specEntity);

		string data;
		bool cached = playerId > 0 && CRF_EmblemStore.Get().Find(playerId, data);

		if (specEntity != m_CRFEmblemLoggedEntity)
		{
			m_CRFEmblemLoggedEntity = specEntity;
			if (specEntity)
				Print(string.Format("[CRF_EmblemStore] Spectator card: player %1, cached %2, emblem %3", playerId, cached, !data.IsEmpty()), LogLevel.NORMAL);
		}

		// Not following a player, or they have no emblem (yet: the store fills in as players join)
		if (!cached || data.IsEmpty())
		{
			if (m_wCRFEmblem)
				m_wCRFEmblem.SetVisible(false);

			m_iCRFEmblemPlayerId = 0;
			m_sCRFEmblemData = string.Empty;
			return;
		}

		if (playerId == m_iCRFEmblemPlayerId && data == m_sCRFEmblemData)
			return;

		if (!m_wCRFEmblem && !CRF_CreateEmblem())
			return;

		m_iCRFEmblemPlayerId = playerId;
		m_sCRFEmblemData = data;
		m_wCRFEmblem.SetVisible(CRF_Emblem.Draw(m_wCRFEmblem, data, CRF_SPECTATOR_EMBLEM_SIZE));
	}
}
