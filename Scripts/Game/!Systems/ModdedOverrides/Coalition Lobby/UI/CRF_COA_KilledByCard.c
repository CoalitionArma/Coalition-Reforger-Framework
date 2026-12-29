//------------------------------------------------------------------------------------------------
//! The killer's emblem (made on the website, see CRF_Emblem) above the Lobby's killed-by card - added by the
//! CRF, so the Lobby's own card and layout stay as they are
modded class COA_KilledByCard
{
	protected static const ResourceName CRF_EMBLEM_LAYOUT = "{6B3E1A0C5D7F2E95}UI/layouts/Emblems/CRF_KillerEmblem.layout";
	protected static const float CRF_EMBLEM_SIZE = 96;	// KillerEmblem in that layout

	protected static Widget s_wCRFEmblem;
	protected static int s_iCRFEmblemPlayerId;		// whose emblem the card is waiting for
	protected static int s_iCRFShownTick;			// when the last card came up, 0 = none yet
	protected static const int CRF_SAME_DEATH_MS = 2000;	// a card older than this is from an earlier death

	//------------------------------------------------------------------------------------------------
	//! A card is up (COA_KilledByCard.GetOnShown, added by CRF_EmblemStore)
	static void CRF_OnCardShown(COA_SpectatorDamageReportEntry entry)
	{
		if (!s_wRoot)
			return;

		s_iCRFShownTick = System.GetTickCount();
		CRF_HoldUntilBlack();

		if (!s_wCRFEmblem)
			s_wCRFEmblem = GetGame().GetWorkspace().CreateWidgets(CRF_EMBLEM_LAYOUT, s_wRoot);

		if (s_wCRFEmblem)
			s_wCRFEmblem.SetVisible(false);

		s_iCRFEmblemPlayerId = 0;
		if (entry.m_iAttackerPlayerId <= 0 || entry.m_iAttackerPlayerId == entry.m_iVictimPlayerId)
		{
			Print(string.Format("[CRF_EmblemStore] Killed-by card: no player killer (attacker %1)", entry.m_iAttackerPlayerId), LogLevel.NORMAL);
			return;
		}

		// The server sends every player's emblem as they join (CRF_EmblemStore); one still on its way is
		// shown when it arrives
		s_iCRFEmblemPlayerId = entry.m_iAttackerPlayerId;
		string data;
		if (!CRF_EmblemStore.Get().Find(entry.m_iAttackerPlayerId, data))
		{
			Print(string.Format("[CRF_EmblemStore] Killed-by card: player %1 has no emblem cached", entry.m_iAttackerPlayerId), LogLevel.NORMAL);
			return;
		}

		Print(string.Format("[CRF_EmblemStore] Killed-by card: player %1, emblem %2", entry.m_iAttackerPlayerId, !data.IsEmpty()), LogLevel.NORMAL);
		CRF_OnEmblem(entry.m_iAttackerPlayerId, data);
	}

	//------------------------------------------------------------------------------------------------
	//! While the death sequence plays the card waits for the screen to be black, instead of covering the
	//! fall. Called by whichever comes second: the card or the sequence (CRF_DeathSequence.Start).
	static void CRF_HoldUntilBlack()
	{
		int waitMs = CRF_DeathSequence.GetMsUntilBlack();
		if (waitMs <= 0 || !s_wRoot || s_iCRFShownTick == 0 || System.GetTickCount() - s_iCRFShownTick > CRF_SAME_DEATH_MS)
			return;

		AnimateWidget.StopAllAnimations(s_wRoot);
		s_wRoot.SetOpacity(0);

		GetGame().GetCallqueue().Remove(FadeOut);
		GetGame().GetCallqueue().Remove(CRF_Reveal);
		GetGame().GetCallqueue().CallLater(CRF_Reveal, waitMs, false);
	}

	//------------------------------------------------------------------------------------------------
	protected static void CRF_Reveal()
	{
		if (!s_wRoot)
			return;

		AnimateWidget.Opacity(s_wRoot, 1, FADE_SPEED);
		GetGame().GetCallqueue().Remove(FadeOut);
		GetGame().GetCallqueue().CallLater(FadeOut, DISPLAY_MS, false);
	}

	//------------------------------------------------------------------------------------------------
	//! A player's emblem is known (CRF_EmblemStore) - shown if it's the killer on the card now
	static void CRF_OnEmblem(int playerId, string data)
	{
		if (!s_wCRFEmblem || playerId != s_iCRFEmblemPlayerId)
			return;

		s_wCRFEmblem.SetVisible(CRF_Emblem.Draw(s_wCRFEmblem, data, CRF_EMBLEM_SIZE));
	}
}
