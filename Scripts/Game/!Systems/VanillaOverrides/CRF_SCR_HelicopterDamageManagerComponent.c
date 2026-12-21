//------------------------------------------------------------------------------------
// CRF helicopter crash survival.
//
// In vanilla a hard impact kills everyone on board and blows the helicopter up. With this, such an
// impact draws a survival chance between the two limits set on the game mode (category "CRF Helicopter
// Crashes"), and every occupant rolls against it.
//   - Somebody survives: the helicopter stays in one piece as a smoking wreck that can't fly. Survivors
//     get random injuries on their limbs and may be unconscious. The injuries are dealt as collision
//     damage, so ACE Medical works out pain, bleeding and impaired limbs from them. The wreck blows up later, once nobody is near it, so vehicle
//     respawns and game modes that wait for a destroyed vehicle still work.
//   - Nobody survives: the helicopter explodes as in vanilla.
// Lighter impacts and helicopters that are shot down in the air (hull destroyed) are left to vanilla.
//
// Server only, like vanilla's collision damage.
//------------------------------------------------------------------------------------
modded class SCR_HelicopterDamageManagerComponent
{
	//! Collision damage to the occupants from which the impact counts as a crash (a character has 100 health)
	protected static const float CRF_CRASH_DAMAGE = 100;

	//! A crash is over after this long without another impact (ms). Until then impacts do no damage
	protected static const float CRF_CRASH_SETTLE_TIME = 5000;

	//! Hull health left in a wreck with survivors
	protected static const float CRF_WRECK_HEALTH = 0.15;

	//! The wreck doesn't blow up while somebody alive is this close (m), checked again after the retry time (ms)
	protected static const float CRF_WRECK_SAFE_DISTANCE = 40;
	protected static const int CRF_WRECK_RETRY_TIME = 15000;

	//! Most damage the injuries of one survivor add up to. Limbs pass a good half of it on to resilience (100),
	//! so this much hurts and bleeds, but doesn't knock out a healthy character. That is up to the knockout chance
	protected static const float CRF_INJURY_MAX_DAMAGE = 100;

	//! Part of its health that an injured limb keeps at least
	protected static const float CRF_INJURY_MIN_LIMB_HEALTH = 0.1;

	protected float m_fCRF_CrashEndTime;

	// What vanilla's ProcessCollision wanted to do with the impact being processed
	protected bool m_bCRF_ProcessingImpact;
	protected bool m_bCRF_HullDestroyed;
	protected float m_fCRF_OccupantDamage;
	protected ref Instigator m_CRF_ImpactInstigator;

	//------------------------------------------------------------------------------------------------
	//! Lets vanilla work out the impact, holding back the damage to the occupants and a fatal hit to the hull
	override void ProcessCollision(notnull SCR_CollisionDamageContainer collision)
	{
		if (!CRF_IsCrashSurvivalEnabled())
		{
			super.ProcessCollision(collision);
			return;
		}

		if (CRF_IsCrashing())
		{
			CRF_ExtendCrash();
			return;
		}

		m_bCRF_HullDestroyed = false;
		m_fCRF_OccupantDamage = 0;
		m_CRF_ImpactInstigator = null;

		m_bCRF_ProcessingImpact = true;
		super.ProcessCollision(collision);
		m_bCRF_ProcessingImpact = false;

		Instigator instigator = m_CRF_ImpactInstigator;
		if (!instigator)
			instigator = Instigator.CreateInstigator(null);

		if (m_bCRF_HullDestroyed || m_fCRF_OccupantDamage >= CRF_CRASH_DAMAGE)
			CRF_ResolveCrash(instigator, m_bCRF_HullDestroyed);
		else if (m_fCRF_OccupantDamage > 0)
			HandlePassengerDamage(EDamageType.COLLISION, m_fCRF_OccupantDamage, instigator);
	}

	//------------------------------------------------------------------------------------------------
	override void HandlePassengerDamage(EDamageType damageType, float damage, notnull Instigator instigator)
	{
		if (m_bCRF_ProcessingImpact && damageType == EDamageType.COLLISION)
		{
			m_fCRF_OccupantDamage = damage;
			m_CRF_ImpactInstigator = instigator;
			return;
		}

		super.HandlePassengerDamage(damageType, damage, instigator);
	}

	//------------------------------------------------------------------------------------------------
	//! Stops collision damage that would destroy the hull
	override bool HijackDamageHandling(notnull BaseDamageContext damageContext)
	{
		if (super.HijackDamageHandling(damageContext))
			return true;

		HitZone hull = GetDefaultHitZone();
		if (!hull || damageContext.struckHitZone != hull || damageContext.damageType != EDamageType.COLLISION)
			return false;

		if (!CRF_IsCrashSurvivalEnabled())
			return false;

		if (CRF_IsCrashing())
			return true;

		if (hull.ComputeEffectiveDamage(damageContext, false) < hull.GetHealth())
			return false;

		if (m_bCRF_ProcessingImpact)
		{
			m_bCRF_HullDestroyed = true;
			if (!m_CRF_ImpactInstigator)
				m_CRF_ImpactInstigator = damageContext.instigator;

			return true;
		}

		// Collision damage from outside ProcessCollision, e.g. a modded rotor that passes its damage on
		Instigator instigator = damageContext.instigator;
		if (!instigator)
			instigator = Instigator.CreateInstigator(null);

		CRF_ResolveCrash(instigator, true);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected bool CRF_IsCrashSurvivalEnabled()
	{
		if (IsDestroyed() || !IsDamageHandlingEnabled())
			return false;

		HitZone hull = GetDefaultHitZone();
		if (!hull || hull.IsProxy())
			return false;

		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		return gamemode && gamemode.m_bHeliCrashSurvival;
	}

	//------------------------------------------------------------------------------------------------
	//! \return true from a crash with survivors until the wreck has come to rest
	protected bool CRF_IsCrashing()
	{
		return GetOwner().GetWorld().GetWorldTime() < m_fCRF_CrashEndTime;
	}

	//------------------------------------------------------------------------------------------------
	protected void CRF_ExtendCrash()
	{
		m_fCRF_CrashEndTime = GetOwner().GetWorld().GetWorldTime() + CRF_CRASH_SETTLE_TIME;
	}

	//------------------------------------------------------------------------------------------------
	//! Decides who lives and what happens to the helicopter
	protected void CRF_ResolveCrash(notnull Instigator instigator, bool hullDestroyed)
	{
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		if (!gamemode)
			return;

		float minChance = Math.Min(gamemode.m_iHeliCrashMinSurvivalChance, gamemode.m_iHeliCrashMaxSurvivalChance);
		float maxChance = Math.Max(gamemode.m_iHeliCrashMinSurvivalChance, gamemode.m_iHeliCrashMaxSurvivalChance);
		float chance = Math.RandomFloatInclusive(minChance, maxChance);

		array<ChimeraCharacter> occupants = {};
		CRF_GetLivingOccupants(GetOwner(), occupants);

		array<SCR_CharacterDamageManagerComponent> survivors = {};
		array<SCR_CharacterDamageManagerComponent> casualties = {};
		foreach (ChimeraCharacter occupant : occupants)
		{
			SCR_CharacterDamageManagerComponent damageManager = SCR_CharacterDamageManagerComponent.Cast(occupant.GetDamageManager());

			// Damage is off for players during safestart
			if (!damageManager || !damageManager.IsDamageHandlingEnabled())
				continue;

			if (Math.RandomFloat(0, 100) < chance)
				survivors.Insert(damageManager);
			else
				casualties.Insert(damageManager);
		}

		Print(string.Format("[CRF] Helicopter crash: %1 of %2 on board survive (chance %3 percent)", survivors.Count(), survivors.Count() + casualties.Count(), Math.Round(chance)));

		// Set first, so that nothing below can destroy the hull
		if (!survivors.IsEmpty())
			CRF_ExtendCrash();

		foreach (SCR_CharacterDamageManagerComponent casualty : casualties)
		{
			// The collision damage is what the cause of death is read from, Kill makes sure of it
			casualty.DamageRandomHitZones(CRF_CRASH_DAMAGE, EDamageType.COLLISION, instigator);
			if (!casualty.IsDestroyed())
				casualty.Kill(instigator);
		}

		if (survivors.IsEmpty())
		{
			if (hullDestroyed)
				Kill(instigator);

			return;
		}

		foreach (SCR_CharacterDamageManagerComponent survivor : survivors)
		{
			CRF_InjureSurvivor(survivor, gamemode.m_iHeliCrashKnockoutChance, instigator);
		}

		CRF_DisableHelicopter();

		if (gamemode.m_iHeliCrashWreckTime > 0)
		{
			GetGame().GetCallqueue().Remove(CRF_DestroyWreck);
			GetGame().GetCallqueue().CallLater(CRF_DestroyWreck, gamemode.m_iHeliCrashWreckTime * 1000, false);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Every part of the arms and legs (upper arm, forearm, hand, thigh, calf, foot) gets an injury of its own,
	//! from none to severe, with at least one proper wound. Then maybe a knockout
	protected void CRF_InjureSurvivor(notnull SCR_CharacterDamageManagerComponent damageManager, int knockoutChance, notnull Instigator instigator)
	{
		array<HitZone> limbs = {};
		array<EHitZoneGroup> limbGroups = {};
		limbGroups.Insert(ECharacterHitZoneGroup.LEFTARM);
		limbGroups.Insert(ECharacterHitZoneGroup.RIGHTARM);
		limbGroups.Insert(ECharacterHitZoneGroup.LEFTLEG);
		limbGroups.Insert(ECharacterHitZoneGroup.RIGHTLEG);
		damageManager.GetHitZonesOfGroups(limbGroups, limbs);

		// In random order, so that the limit doesn't always spare the same limbs
		float damageLeft = CRF_INJURY_MAX_DAMAGE;
		bool isWounded;
		while (!limbs.IsEmpty() && damageLeft > 0)
		{
			int index = limbs.GetRandomIndex();
			HitZone limb = limbs[index];
			limbs.Remove(index);

			float damage = limb.GetMaxHealth() * CRF_GetRandomInjury(!isWounded);
			damage = Math.Min(damage, damageLeft);
			damage = Math.Min(damage, limb.GetHealth() - limb.GetMaxHealth() * CRF_INJURY_MIN_LIMB_HEALTH);
			if (damage <= 0)
				continue;

			CRF_DamageLimb(damageManager, limb, damage, instigator);
			damageLeft -= damage;
			isWounded = true;
		}

		HitZone resilience = damageManager.GetResilienceHitZone();
		if (resilience && Math.RandomFloat(0, 100) < knockoutChance)
			damageManager.ForceUnconsciousness(resilience.GetDamageStateThreshold(ECharacterDamageState.STATE3));
	}

	//------------------------------------------------------------------------------------------------
	//! \param[in] forceWound never unhurt or just bruised
	//! \return damage to one part of a limb, as a share of its health
	protected float CRF_GetRandomInjury(bool forceWound)
	{
		float roll = Math.RandomFloat(0, 100);
		if (forceWound)
			roll = Math.RandomFloat(85, 100);

		// Unhurt
		if (roll < 65)
			return 0;

		// Bruise, doesn't bleed
		if (roll < 85)
			return Math.RandomFloat(0.1, 0.3);

		// Wound, bleeds on the upper arms and calves
		if (roll < 95)
			return Math.RandomFloat(0.35, 0.6);

		// Severe wound, bleeds nearly everywhere
		return Math.RandomFloat(0.65, 0.9);
	}

	//------------------------------------------------------------------------------------------------
	//! Same way as vanilla's fall damage. The collision effect starts the bleeding if the hit is hard enough for the limb
	protected void CRF_DamageLimb(notnull SCR_CharacterDamageManagerComponent damageManager, notnull HitZone limb, float damage, notnull Instigator instigator)
	{
		vector hitPosDirNorm[3];
		hitPosDirNorm[0] = damageManager.GetOwner().GetOrigin();

		// The limb takes its flat reduction off again
		SCR_DamageContext context = new SCR_DamageContext(EDamageType.COLLISION, damage + limb.GetDamageReduction(), hitPosDirNorm, damageManager.GetOwner(), limb, instigator, null, -1, -1);
		context.damageEffect = new SCR_CollisionDamageEffect();
		damageManager.HandleDamage(context);
	}

	//------------------------------------------------------------------------------------------------
	//! Leaves a smoking wreck: engines and gearbox destroyed, little hull health left
	protected void CRF_DisableHelicopter()
	{
		// Destroying a hit zone runs UpdateVehicleState, which goes through m_aVehicleHitZones itself
		array<HitZone> hitZones = {};
		hitZones.Copy(m_aVehicleHitZones);
		foreach (HitZone hitZone : hitZones)
		{
			if (SCR_EngineHitZone.Cast(hitZone) || SCR_GearboxHitZone.Cast(hitZone))
				hitZone.SetHealth(0);
		}

		HitZone hull = GetDefaultHitZone();
		if (hull.GetHealthScaled() > CRF_WRECK_HEALTH)
			hull.SetHealthScaled(CRF_WRECK_HEALTH);

		// Smoke fades by itself and does no damage. A burning helicopter keeps burning
		SCR_FlammableHitZone flammableHull = SCR_FlammableHitZone.Cast(hull);
		if (flammableHull && flammableHull.GetFireState() < SCR_EBurningState.SMOKING_HEAVY)
			flammableHull.SetFireState(SCR_EBurningState.SMOKING_HEAVY);
	}

	//------------------------------------------------------------------------------------------------
	protected void CRF_DestroyWreck()
	{
		// Repaired in the meantime: it is a working helicopter again
		if (IsDestroyed() || GetEngineFunctional())
			return;

		if (CRF_IsSomeoneNearWreck())
		{
			GetGame().GetCallqueue().CallLater(CRF_DestroyWreck, CRF_WRECK_RETRY_TIME, false);
			return;
		}

		Kill(GetInstigator());
	}

	//------------------------------------------------------------------------------------------------
	protected bool CRF_IsSomeoneNearWreck()
	{
		array<ChimeraCharacter> occupants = {};
		CRF_GetLivingOccupants(GetOwner(), occupants);
		if (!occupants.IsEmpty())
			return true;

		vector position = GetOwner().GetOrigin();
		PlayerManager playerManager = GetGame().GetPlayerManager();
		array<int> playerIds = {};
		playerManager.GetPlayers(playerIds);
		foreach (int playerId : playerIds)
		{
			ChimeraCharacter character = ChimeraCharacter.Cast(playerManager.GetPlayerControlledEntity(playerId));

			// Spectators control a character whose damage is off
			if (!character || !CRF_IsAlive(character) || !character.GetDamageManager().IsDamageHandlingEnabled())
				continue;

			if (vector.DistanceSq(position, character.GetOrigin()) < CRF_WRECK_SAFE_DISTANCE * CRF_WRECK_SAFE_DISTANCE)
				return true;
		}

		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! Goes through the child entities too: cargo seats and door guns are entities of their own
	protected void CRF_GetLivingOccupants(notnull IEntity entity, notnull array<ChimeraCharacter> occupants)
	{
		SCR_BaseCompartmentManagerComponent compartmentManager = SCR_BaseCompartmentManagerComponent.Cast(entity.FindComponent(SCR_BaseCompartmentManagerComponent));
		if (compartmentManager)
		{
			array<BaseCompartmentSlot> compartments = {};
			compartmentManager.GetCompartments(compartments);
			foreach (BaseCompartmentSlot compartment : compartments)
			{
				if (!compartment)
					continue;

				ChimeraCharacter occupant = ChimeraCharacter.Cast(compartment.GetOccupant());
				if (occupant && CRF_IsAlive(occupant) && !occupants.Contains(occupant))
					occupants.Insert(occupant);
			}
		}

		IEntity child = entity.GetChildren();
		while (child)
		{
			if (!ChimeraCharacter.Cast(child))
				CRF_GetLivingOccupants(child, occupants);

			child = child.GetSibling();
		}
	}

	//------------------------------------------------------------------------------------------------
	protected bool CRF_IsAlive(notnull ChimeraCharacter character)
	{
		SCR_DamageManagerComponent damageManager = character.GetDamageManager();
		return damageManager && !damageManager.IsDestroyed();
	}

	//------------------------------------------------------------------------------------------------
	void ~SCR_HelicopterDamageManagerComponent()
	{
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(CRF_DestroyWreck);
	}
}
