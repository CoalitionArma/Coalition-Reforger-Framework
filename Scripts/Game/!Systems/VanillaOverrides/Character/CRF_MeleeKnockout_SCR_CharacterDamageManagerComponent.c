//! Hitting a character with a firearm that has no bayonet fitted (a butt stroke) only knocks them out.
modded class SCR_CharacterDamageManagerComponent
{
	override bool HijackDamageHandling(notnull BaseDamageContext damageContext)
	{
		if (!CRF_IsKnockoutMelee(damageContext))
			return super.HijackDamageHandling(damageContext);

		HitZone struckHitZone = damageContext.struckHitZone;
		HitZone resilienceHitZone = GetResilienceHitZone();
		if (!struckHitZone || !resilienceHitZone || struckHitZone.GetMaxHealth() <= 0)
			return true;

		float damage = struckHitZone.ComputeEffectiveDamage(damageContext, false);
		if (damage <= 0)
			return true;

		// TRUE damage, like vanilla's ForceUnconsciousness
		float share = Math.Clamp(damage / struckHitZone.GetMaxHealth(), 0, 1);
		resilienceHitZone.HandleDamage(resilienceHitZone.GetMaxHealth() * share, EDamageType.TRUE, null);
		UpdateConsciousness();

		return true;
	}

	//! A direct melee hit from a firearm with no bayonet on it
	protected bool CRF_IsKnockoutMelee(notnull BaseDamageContext damageContext)
	{
		// The effect check leaves out barbed wire and blisters, which also deal MELEE damage
		if (damageContext.damageType != EDamageType.MELEE || !SCR_MeleeDamageEffect.Cast(damageContext.damageEffect))
			return false;

		// SCR_MeleeComponent sets the bayonet as the source when one is fitted
		IEntity source = damageContext.damageSource;
		if (!source || source.FindComponent(SCR_BayonetComponent))
			return false;

		BaseWeaponComponent weapon = BaseWeaponComponent.Cast(source.FindComponent(BaseWeaponComponent));
		if (!weapon || !weapon.GetCurrentMuzzle())
			return false;

		if (!GetPermitUnconsciousness())
			return false;

		BaseGameMode gameMode = GetGame().GetGameMode();
		if (gameMode && gameMode.FindComponent(CRF_GunGame))
			return false;

		return true;
	}
}
