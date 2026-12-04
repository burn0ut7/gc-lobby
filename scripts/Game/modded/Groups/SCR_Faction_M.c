modded class SCR_Faction
{
	override SCR_EntityCatalog GetFactionEntityCatalogOfType(EEntityCatalogType catalogType, bool printNotFound = true)
	{
		// Native catalog fallback searches request warnings even when a faction can omit the catalog in GC Lobby.
		if (printNotFound && GC_LobbyGameMode.GetGameMode())
			printNotFound = false;

		return super.GetFactionEntityCatalogOfType(catalogType, printNotFound);
	}
}
