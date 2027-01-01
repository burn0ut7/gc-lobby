//! One ammunition aggregation path for persisted players and transient AI totals.
class GC_StatsAmmunition
{
	static string Prefab(IEntity entity)
	{
		if (entity)
		{
			EntityPrefabData data = entity.GetPrefabData();
			if (data)
				return data.GetPrefabName();
		}
		return string.Empty;
	}

	//------------------------------------------------------------------------------------------------
	//! Resolve once for ammunition, damage attribution, the session log and optional playback.
	static bool Record(GC_MissionStatsComponent owner, GC_StatsAssignment assignment, BaseWeaponComponent weapon, IEntity projectile, bool persistent, bool matchProjectile, GC_SessionEvent shot = null)
	{
		string projectilePrefab = Prefab(projectile);
		string magazinePrefab;
		string weaponPrefab;
		if (weapon)
		{
			weaponPrefab = Prefab(weapon.GetOwner());
			BaseMagazineComponent magazine = weapon.GetCurrentMagazine();
			if (magazine)
				magazinePrefab = Prefab(magazine.GetOwner());
		}
		if (shot)
		{
			shot.m_sProjectile = projectilePrefab;
			shot.m_sMagazine = magazinePrefab;
			shot.m_sWeapon = weaponPrefab;
		}
		GC_StatsAssignment report;
		if (matchProjectile)
			report = assignment;
		owner.ObserveProjectile(weaponPrefab, projectile, persistent && shot && shot.m_sType == "shot", report, projectilePrefab);
		if (!assignment)
			return false;
		foreach (GC_StatsAmmo existing : assignment.m_aAmmo)
		{
			if (existing.m_sProjectile == projectilePrefab && existing.m_sMagazine == magazinePrefab && existing.m_sWeapon == weaponPrefab)
			{
				existing.m_iRounds++;
				return true;
			}
		}
		if (assignment.m_aAmmo.Count() >= 128)
		{
			if (persistent)
				owner.MarkIncomplete();
			return false;
		}
		if (persistent && !owner.AllocateAmmoType())
			return false;
		GC_StatsAmmo ammo = new GC_StatsAmmo();
		ammo.m_sProjectile = projectilePrefab;
		ammo.m_sMagazine = magazinePrefab;
		ammo.m_sWeapon = weaponPrefab;
		ammo.m_iRounds = 1;
		assignment.m_aAmmo.Insert(ammo);
		return true;
	}
}
