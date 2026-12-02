//! Resolve one optional, game-defined display size per explosive resource.
class GC_TelemetryExplosionSize
{
	protected ref map<ResourceName, float> m_Sizes = new map<ResourceName, float>();

	//------------------------------------------------------------------------------------------------
	float Read(IEntity source)
	{
		if (!source || !source.GetPrefabData())
			return -1;
		ResourceName prefab = source.GetPrefabData().GetPrefabName();
		float size;
		if (m_Sizes.Find(prefab, size))
			return size;
		if (m_Sizes.Count() >= 256)
			m_Sizes.Clear();
		size = Math.Min(ReadPrefab(prefab, 2), 256);
		m_Sizes.Insert(prefab, size);
		return size;
	}

	//------------------------------------------------------------------------------------------------
	protected float ReadPrefab(ResourceName prefab, int remainingLinks)
	{
		Resource resource = Resource.Load(prefab);
		if (!resource || !resource.IsValid())
			return -1;
		BaseContainer source = resource.GetResource().ToEntitySource();
		if (!source)
			return -1;
		BaseContainerList components = source.GetObjectArray("components");
		float size = -1;
		float decalScale;
		for (int i; components && i < components.Count(); i++)
		{
			BaseContainerList effects = components.Get(i).GetObjectArray("PROJECTILE_EFFECTS");
			for (int j; effects && j < effects.Count(); j++)
			{
				BaseContainer effect = effects.Get(j);
				float scale;
				if (effect.GetClassName() == "SpawnDecalEffect" && effect.Get("Scale", scale))
					decalScale = Math.Max(decalScale, scale);
				if (effect.GetClassName() == "ExplosionEffect" && remainingLinks > 0)
				{
					ResourceName warhead;
					if (effect.Get("EffectPrefab", warhead) && !warhead.IsEmpty())
						size = Math.Max(size, ReadPrefab(warhead, remainingLinks - 1));
				}
				BaseContainerList damage = effect.GetObjectArray("ExplosionEffects");
				for (int k; damage && k < damage.Count(); k++)
				{
					BaseContainer blast = damage.Get(k);
					// Fragmentation confirms an explosive payload. Its reach is separate from the blast visual.
					if (blast.GetClassName() == "ExplosionFragmentationEffect")
					{
						size = Math.Max(size, 0);
						continue;
					}
					int type;
					if (!blast.Get("DamageType", type) || type != EDamageType.EXPLOSIVE)
						continue;
					float distance;
					blast.Get("DamageDistance", distance);
					size = Math.Max(size, distance);
				}
			}
		}
		// Prefer the authored visual scale. The radius is a fallback for effects without a decal.
		if (size >= 0 && decalScale > 0)
			return 10 * decalScale;
		return size;
	}
}
