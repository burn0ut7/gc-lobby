#ifdef WORKBENCH
modded class GC_LobbyManager
{
	string GC_TestPlaybackMapInfo()
	{
		SCR_MapEntity mapEntity = SCR_MapEntity.GetMapInstance();
		if (!mapEntity)
			return "unavailable-map";
		return string.Format("world=%1 size=%2 offset=%3", GetGame().GetWorldFile(), mapEntity.Size(), mapEntity.Offset());
	}
}
#endif
