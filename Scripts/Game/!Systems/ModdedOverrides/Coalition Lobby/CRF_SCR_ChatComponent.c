//------------------------------------------------------------------------------------------------
// Chat for the desktop app's Admin page (CRF_AdminLink). A dedicated server has no script hook that is known to see
// chat, so every client passes on its own messages as they come back to it. Private messages stay private.
//------------------------------------------------------------------------------------------------
modded class SCR_ChatComponent
{
	//------------------------------------------------------------------------------------------------
	override void OnNewMessage(string msg, int channelId, int senderId)
	{
		super.OnNewMessage(msg, channelId, senderId);

		// Commands start with #, and #login has the admin password in it
		if (msg.IsEmpty() || msg.StartsWith("#") || senderId <= 0 || senderId != SCR_PlayerController.GetLocalPlayerId())
			return;

		COA_PlayerRplToAuthorityManager authorityManager = COA_PlayerRplToAuthorityManager.GetInstance();
		if (authorityManager)
			authorityManager.CRF_ReportChat(CRF_GetChatKind(channelId), msg);
	}

	//------------------------------------------------------------------------------------------------
	//! \return the kind as CRF_AdminLink.OnChat takes it
	protected string CRF_GetChatKind(int channelId)
	{
		ScriptedChatEntity chat = ScriptedChatEntity.Cast(GetGame().GetChat());
		if (!chat)
			return "all";

		BaseChatChannel channel = chat.GetChannel(channelId);
		if (FactionChatChannel.Cast(channel))
			return "side";

		if (GroupChatChannel.Cast(channel))
			return "group";

		if (LocalChatChannel.Cast(channel))
			return "near";

		if (VehicleChatChannel.Cast(channel))
			return "vehicle";

		return "all";
	}
}
