//! Canonical player-name styling for every GC Lobby presentation surface.
//! Administration is queried live from the base player manager and is never cached.
class GC_PlayerNamePresentation
{
	static void Apply(Widget nameWidget, int playerId)
	{
		if (!nameWidget)
			return;

		bool isAdmin = playerId > 0 && SCR_Global.IsAdmin(playerId);
		GC_LobbyManager manager = GC_LobbyManager.GetManager();
		int rgb = -1;
		if (manager)
			rgb = manager.GetNewGuyColor(playerId);
		nameWidget.SetColor(ResolveColor(isAdmin, rgb));
		ApplyGameMasterIcon(nameWidget, playerId);
	}

	//------------------------------------------------------------------------------------------------
	//! Optional lobby-row badge; native roles remain the only authority.
	static void ApplyGameMasterIcon(Widget nameWidget, int playerId)
	{
		if (!nameWidget || !nameWidget.GetParent())
			return;
		Widget icon = nameWidget.GetParent().FindAnyWidget("GameMasterIcon");
		if (!icon)
			return;

		PlayerManager players = GetGame().GetPlayerManager();
		bool isGameMaster = GC_LobbyManager.GetManager() && players && playerId > 0
			&& players.IsPlayerConnected(playerId) && players.HasPlayerRole(playerId, EPlayerRole.GAME_MASTER);
		icon.SetVisible(isGameMaster);
	}

	//------------------------------------------------------------------------------------------------
	//! Only confirmed New Guys override the player's normal role color.
	static Color ResolveColor(bool isAdmin, int rgb = -1)
	{
		if (rgb >= 0)
			return Color.FromSRGBA((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, 255);
		if (isAdmin)
			return GC_LobbyPalette.AdminName();
		return GC_LobbyPalette.Text();
	}
}
