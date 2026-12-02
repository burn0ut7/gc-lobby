//! Additional observer on the shared warhead trigger. Native effects remain intact.
class GC_TelemetryExplosionEffect : BaseProjectileEffect
{
	//------------------------------------------------------------------------------------------------
	override void OnEffect(IEntity pHitEntity, inout vector outMat[3], IEntity damageSource, notnull Instigator instigator, string colliderName, float speed)
	{
		super.OnEffect(pHitEntity, outMat, damageSource, instigator, colliderName, speed);
		if (!Replication.IsServer())
			return;
		GC_LobbyGameMode mode = GC_LobbyGameMode.GetGameMode();
		if (!mode || !mode.IsPlaybackTelemetryEnabled() || mode.GetState() != SCR_EGameModeState.GAME)
			return;
		GC_SessionLogComponent logs = GC_SessionLogComponent.GetInstance();
		if (logs)
			logs.RecordExplosion(damageSource, outMat[0], outMat[2]);
	}
}
