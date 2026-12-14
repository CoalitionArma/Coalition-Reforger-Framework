//! Adds one sentence about the Command entries to the Lobby's radial menu tip for new players,
//! on missions that have the reinforcement wave component.
modded class COA_NewPlayerHints
{
	protected static const string CRF_COMMAND_TIP = "Leaders can also give commands there, such as calling in a reinforcement wave.";

	//! The Lobby's own Show and ShowNow read its GetText directly, so the mission start tip is shown from here
	override static void Show(string hintId, int delayMs = 0)
	{
		// Every other tip, and a mission without the component, goes through the Lobby's own Show
		if (hintId != MISSION_START || !CRF_LeaderRespawnWaveComponent.GetInstance())
		{
			super.Show(hintId, delayMs);
			return;
		}

		if (RplSession.Mode() == RplMode.Dedicated || COA_PlayerProfile.GetSessionCount() > MAX_SESSIONS || COA_PlayerProfile.HasSeenHint(hintId))
			return;

		GetGame().GetCallqueue().CallLater(CRF_ShowMissionStart, delayMs, false);
	}

	//! The Lobby's ShowNow, with the sentence added to its text
	protected static void CRF_ShowMissionStart()
	{
		string text = CRF_AddCommandTip(GetText(MISSION_START));
		COA_RplBroadcastManager broadcastManager = COA_RplBroadcastManager.GetInstance();
		if (text.IsEmpty() || !broadcastManager || COA_PlayerProfile.HasSeenHint(MISSION_START))
			return;

		COA_PlayerProfile.MarkHintSeen(MISSION_START);
		broadcastManager.RpcDo_SendHint("[Tip] " + text, -1, string.Empty);

		COA_PlayerControllerManager playerControllerManager = COA_PlayerControllerManager.GetInstance();
		if (playerControllerManager && playerControllerManager.m_wSavedHintWidget)
			playerControllerManager.m_wSavedHintWidget.SetZOrder(1000);
	}

	//! Before the chat line when the Lobby's text still has it, else at the end. Empty stays empty.
	protected static string CRF_AddCommandTip(string text)
	{
		if (text.IsEmpty())
			return text;

		int at = text.IndexOf(" Type /help");
		if (at < 0)
			return text + " " + CRF_COMMAND_TIP;

		return text.Substring(0, at) + " " + CRF_COMMAND_TIP + text.Substring(at, text.Length() - at);
	}
}
