/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/


// RA3DamageNugget.cpp -- see RA3DamageNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "GameLogic/RA3Weapon/RA3DamageNugget.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3ArmorTemplate.h"

#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3FXListBehavior.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3ActiveBody.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "GameLogic/Module/RA3BuildingDestruction.h"
#include "GameLogic/Module/RA3GrapplingHookUpdate.h"
#include "GameLogic/Module/RA3SecondaryObjectListenerModule.h"
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3AIData.h"
#include "GameLogic/Weapon.h"

#include <cmath>
#include "WWMath/DetMath.h"	// the logic's transcendental functions
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include <map>
#include <vector>

using namespace RA3WeaponVictims;

/// CustomSageEngine (rules 4, E153 12-05, package 9B: ARP-8 / R42B-26) CSE_RA3_RAWPCT_SCALAR_OLD (=1: as before)
static Bool ra3RawScalarOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_RAWPCT_SCALAR_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (DELAY_RECORD) the amount handed to deal() has its multipliers in
static Bool s_ra3DealScaled = FALSE;

Bool RA3DamageNugget::logDamage()
{
	static const bool on = getenv("CSE_RA3_DAMAGE") && getenv("CSE_RA3_DAMAGE")[0] == '1';
	return on;
}

/** (714620) Damage, by the first Scalar whose filter takes the kind (its relationships not asked; one with a RequiredUpgrade does not
	* count: the import leaves those out), by the armour's part for the DamageType */
Real RA3DamageNugget::estimateOnTemplate(const RA3ArmorTemplate *armor, const ThingTemplate *victim) const
{
	const Real byArmor = armor ? armor->coefficientForRA3Type(RA3ArmorTemplate::mapEngineDamageToRA3(m_damageType), TRUE, TRUE) : 1.0f;
	Real byScalar = 1.0f;
	if (victim)
		for (const RA3DamageScalar &s : m_scalars)
			if (s.filter.matchesTemplate(victim, nullptr, nullptr, TRUE))
			{
				byScalar = s.raw >= 0.0f ? s.raw : s.scalar;
				break;
			}
	return m_amount * byScalar * byArmor;
}

void RA3DamageNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	m_amount = SageBinaryBinder::iniQuantizeNum(spec.amount);
	m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
	if (spec.minRadius > 0.0f)
		m_minRadius = SageBinaryBinder::iniQuantizeNum(spec.minRadius);
	m_taperOff = SageBinaryBinder::iniQuantizeNum(spec.taperOff);
	if (spec.hasArc)
	{
		m_arc = SageBinaryBinder::iniQuantizeNum(spec.arcDeg);
		m_arcInverted = spec.arcInverted ? TRUE : FALSE;
	}
	if (!spec.secondFilter.empty())
		m_invalidStatus.parseString(spec.secondFilter.c_str());
	if (spec.hasMaxHeight)
		m_maxHeight = SageBinaryBinder::iniQuantizeNum(spec.maxHeight);
	if (spec.hasMaxHeightAboveTerrain)
		m_maxHeightAboveTerrain = SageBinaryBinder::iniQuantizeNum(spec.maxHeightAboveTerrain);
	bindDamageType(spec.damageType, m_damageType);
	bindDeathType(spec.deathType, m_deathType);
	if (spec.hasDamageFXType)
		m_damageFXType = spec.damageFXType;
	m_notifyOnKill = spec.notifyOnKill ? TRUE : FALSE;
	m_killShooter = spec.killShooter ? TRUE : FALSE;
	m_radiusAffectsBridges = spec.radiusAffectsBridges ? TRUE : FALSE;
	m_forceFXToVictim = spec.forceFXPosition ? TRUE : FALSE;
	m_notifyPreDamagePos = spec.notifyPreDamagePos ? TRUE : FALSE;
	m_underAttackEva.set(spec.underAttackEva.c_str());
	m_underAttackSilent = spec.underAttackSilent ? TRUE : FALSE;
	m_victimRevealer.set(spec.victimRevealer.c_str());
	m_subType = spec.damageSubType;
	for (const Sage::BinaryWeaponDamageScalarSpec &sc : spec.scalars)
	{
		RA3DamageScalar s;
		s.scalar = SageBinaryBinder::percentToReal(sc.scalarFraction);
		if (sc.hasRaw)
			s.raw = sc.ra3Raw;
		s.filter.parseString(sc.filter.c_str());
		m_scalars.push_back(std::move(s));
	}
}

/** (0x79C150) the damage it would do there is more than 0: Amount, times the first Scalar whose filter takes it, by the object's
	* armour for DamageType; healing a full-health one is nothing */
Bool RA3DamageNugget::legalAgainst(const Object *source, const Object *victim, Int, Bool) const
{
	// what it would do there: Amount, times the first Scalar that takes it, by the victim's armour (0x75B330,
	// ActiveBody 0x764DD0: healing one at full health is nothing)
	const Real amount = scaled(m_amount, victim, source);
	if (amount <= 0.0f)
		return FALSE;
	if (m_damageType == DAMAGE_HEALING)
	{
		const BodyModuleInterface *body = victim->getBodyModule();
		if (body && body->getHealth() >= body->getMaxHealth())
			return FALSE;
	}
	DamageInfoInput info;
	info.m_damageType = m_damageType;
	info.m_deathType = DEATH_NORMAL;
	info.m_sourceID = source->getID();
	info.m_amount = amount;
	return victim->estimateDamage(info) > 0.0f;
}

Real RA3DamageNugget::scaled(Real amount, const Object *victim, const Object *source) const
{
	for (const RA3DamageScalar &d : m_scalars)
		if (d.filter.matches(victim, source))
			return amount * (d.raw >= 0.0f && ra3RawScalarOn() ? d.raw : d.scalar);
	return amount;
}

/** 75BA40 (E1): what it would do to that object now: when it takes it, 75B330's damage without a way to fall off over, by the body's
	* own estimate */
Real RA3DamageNugget::estimate(const RA3WeaponHitContext &hit, const Object *victim) const
{
	if (!takes(hit, victim))
		return 0.0f;
	Object *source = TheGameLogic->findObjectByID(hit.sourceID);
	const ObjectID creditID = creditOf(source, hit.sourceID);
	DamageInfoInput info;
	info.m_damageType = m_damageType;
	info.m_deathType = m_deathType;
	info.m_sourceID = creditID;
	info.m_amount = multiplied(hit, scaled(m_amount, victim, attackerOf(hit)), m_damageType, source, creditID);
	return victim->estimateDamage(info);
}

/// 7147A0, 776950 (E1): each damage nugget of its warhead, whether that one takes the victim or not (the original's, kept).
/// CSE_RA3_EXPECT_ALL_OLD=1: only those that take it
void RA3DamageNugget::expect(const RA3WeaponHitContext &hit, const Object *victim, ObjectID shot) const
{
	const Bool all = RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_EXPECT_ALL_OLD"));
	RA3ActiveBody *body = all || takes(hit, victim) ? RA3ActiveBody::ra3Of(victim) : nullptr;
	if (body == nullptr)
		return;
	Object *source = TheGameLogic->findObjectByID(hit.sourceID);
	DamageInfoInput info;
	info.m_damageType = m_damageType;
	info.m_deathType = m_deathType;
	info.m_sourceID = creditOf(source, hit.sourceID);
	info.m_amount = multiplied(hit, scaled(m_amount, victim, attackerOf(hit)), m_damageType, source, info.m_sourceID);
	body->ra3ExpectHit(shot, info);
}

/** 75B330 (E1): the DAMAGE_MULT of whose shot it is; when he has none and is himself a projectile or one that hands its experience on to
	* its producer (KindOf 209: the attack drones), his producer's. Never both. CSE_RA3_DAMAGE_MULT_WHO_OLD=1: a projectile's shooter's on
	* top of its own, nobody else's producer's */
static Real producersShare(const Object *source, ObjectID creditID, ObjectID sourceID)
{
	const Int DAMAGE_MULT = SageAttributeModifierPool::DAMAGE_MULT;
	auto its = [DAMAGE_MULT](const Object *o, Real &fold) -> Bool
	{
		const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(o);
		return pool != nullptr && pool->fold(DAMAGE_MULT, fold);
	};
	const Bool shot = source->isKindOf(KINDOF_PROJECTILE) && creditID != sourceID;
	const Object *who = shot ? TheGameLogic->findObjectByID(creditID) : source;	// (its own is in the bonus already)
	Real fold = 1.0f;
	if (who == nullptr)
		return 1.0f;
	if (its(who, fold))
		return shot ? fold : 1.0f;
	static const Int s_passes = RA3GameObjectTemplate::kindOfBit("PASS_EXPERIENCE_TO_PRODUCER");
	if (!who->isKindOf(KINDOF_PROJECTILE) && !RA3GameObjectTemplate::of(who->getTemplate()).hasKindOfBit(s_passes))
		return 1.0f;
	return its(TheGameLogic->findObjectByID(who->getProducerID()), fold) ? fold : 1.0f;
}

Real RA3DamageNugget::multiplied(const RA3WeaponHitContext &hit, Real amount, DamageType damageType, Object *source, ObjectID creditID)
{
	// the shooter's damage bonus (Red Alert 3: its DAMAGE_MULT attribute modifiers, Weapon::computeBonus); a
	// projectile's: its launcher's
	if (hit.bonus)
		amount *= hit.bonus->getField(WeaponBonus::DAMAGE);
	// CustomSageEngine (rules 4, E145 12-04, the weapon package two: BHR-2; 7AD680, R45C-4, E2) the shot's damage multiplier (a premature
	// discharge's progress, an overcharge's charge: RA3Weapon::ra3FireScalarNow, 1 otherwise), not on healing
	if (damageType != DAMAGE_HEALING)
		amount *= RA3Weapon::ra3FireScalarNow();
	const char *whoOld = CSE_LOGIC_ENV("CSE_RA3_DAMAGE_MULT_WHO_OLD");
	if (Sage::isRedAlert3Family() && !(whoOld != nullptr && whoOld[0] == '1'))
		return source != nullptr ? amount * producersShare(source, creditID, hit.sourceID) : amount;
	if (source && source->isKindOf(KINDOF_PROJECTILE) && creditID != hit.sourceID)
		if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(TheGameLogic->findObjectByID(creditID)))
			amount *= pool->multiplier(SageAttributeModifierPool::DAMAGE_MULT);
	return amount;
}

/** 75B330 (E1): what the hurt effect goes by (60F310): the shot, and the point: that of the victim the weapon keeps its aim at (6FEDD0), else,
	* with ForceFXPositionToVictim, the victim's, else the place the shot is at. A shot on an object whose weapon keeps no aim has none */
static Bool showHitAt(RA3DamageHitScope &scope, const RA3WeaponHitContext &hit, const Object *victim, const Object *source, ObjectID creditID,
	Bool forceFXToVictim, Coord3D &where)
{
	const RA3ProjectileEnd *end = RA3ProjectileEnd::current();
	const Bool isShot = creditID != hit.sourceID || (source != nullptr && source->isKindOf(KINDOF_PROJECTILE)) ||
		(end != nullptr && end->m_ra3Shot == hit.sourceID);
	const RA3Weapon *firing = RA3Weapon::ra3FiringNow();
	Coord3D local, kept;
	Bool fixed = FALSE;
	const Coord3D *point = nullptr;
	if (firing != nullptr && firing->getTemplate() == hit.weapon && firing->ra3TakeAim(victim, local, fixed))
	{
		ra3ContactLocalToWorld(victim, local, kept);
		point = &kept;
	}
	else if (forceFXToVictim)
		point = victim->getPosition();
	else if (hit.primaryVictimID != victim->getID())
		point = hit.impactPos;
	scope.showAt(isShot ? hit.sourceID : INVALID_ID, point);
	if (point != nullptr)
		where = *point;
	return point != nullptr;
}

/// HIT_POINT: the building's pieces go by the point the hurt effect goes by. Before (=1): the object fired at by its position
static Bool hitPointOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_HIT_POINT_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

/// the damage a shot does where it lands (not a straight one), while it is dealt
static const DamageInfo *s_ofALandedShot = nullptr;

Bool RA3DamageNugget::isOfALandedShot(const DamageInfo *damageInfo)
{
	return damageInfo != nullptr && damageInfo == s_ofALandedShot;
}

void RA3DamageNugget::inflict(const RA3WeaponHitContext &hit, Object *victim, Real amount, DamageType damageType, DeathType deathType,
	Int damageFXType, Bool forceFXToVictim, Object *source, ObjectID creditID, DamageInfo &damageInfo)
{
	damageInfo.in.m_damageType = damageType;
	damageInfo.in.m_deathType = deathType;
	damageInfo.in.m_sourceID = creditID;
	damageInfo.in.m_sourcePlayerMask = (source && source->getControllingPlayer()) ? source->getControllingPlayer()->getPlayerMask() : 0;
	damageInfo.in.m_amount = amount;
	// CustomSageEngine (rules 4, E48 11-27, M-31; R39-01 (a), E1: 75B330, which fills every weapon damage nugget's DamageInfo, writes
	// its hit point +0x24 from the weapon's target (6FEDD0): on the object fired at, its point on that object (t22g-2, E3:
	// all 233 shotgun hits on a building at the building's position); a point fired at, that point; another object the
	// blast hurts: its own position when the weapon template's +150 says so, else the caller's point) where the damage
	// lands, for the building's pieces (RA3BuildingDestruction::onDamage): the object fired at (the target, or the intended
	// one of a shot centred on the shooter) at its position; any other victim, and a shot at the ground, at the hit's point
	// (+150 is ForceFXPositionToVictim, below). Read only by that module, under rules 4
	Coord3D hitAt;
	hitAt.zero();
	ObjectID aimedID = hit.primaryVictimID != INVALID_ID ? hit.primaryVictimID : hit.intendedVictimID;
	if (aimedID == INVALID_ID)
		aimedID = RA3BuildingDestruction::AimScope::aimedFor(hit.weapon, hit.sourceID);
	if (aimedID != INVALID_ID && victim->getID() == aimedID)
		hitAt = *victim->getPosition();
	// CustomSageEngine (rules 4, R40D-11; r40 D-cont 5, E1: 75B330's `victim && *(BYTE *)(nugget data + 0x96)`, by the XSD's order
	// ForceFXPositionToVictim (the name E0; E2: only GlobalData/Weapon.xml's SovietVacuumBomb / VacuumBombIncrementalWeapon set
	// it): another victim of its blast at its own position, not the hit's point. CSE_RA3_HIT_FORCEFX_OLD=1: as before
	else if (forceFXToVictim && RA3Pathfinder::ra3Rules4Game() &&
	         !(CSE_LOGIC_ENV("CSE_RA3_HIT_FORCEFX_OLD") && CSE_LOGIC_ENV("CSE_RA3_HIT_FORCEFX_OLD")[0] == '1'))
		hitAt = *victim->getPosition();
	else if (hit.impactPos)
		hitAt = *hit.impactPos;
	RA3DamageWeaponScope weaponScope(hit.weapon, hit.fired(), &damageInfo);
	RA3DamageHitScope ra3HitFX(damageFXType);
	Coord3D shownAt;
	shownAt.zero();
	const Bool shown = showHitAt(ra3HitFX, hit, victim, source, creditID, forceFXToVictim, shownAt);
	// HIT_POINT (75B330, 7BE800; E1): the point the weapon keeps on its target; a direct hit whose weapon keeps none has no point, and the
	// pieces then go by the world's origin (4D6FD0 leaves it 0). A weapon that hurts round its shooter: at what it was fired at (t22g-2, E3)
	if (hitPointOn() && (shown || hit.primaryVictimID == victim->getID()) && !(hit.primaryVictimID == INVALID_ID && victim->getID() == aimedID))
		hitAt = shownAt;
	RA3BuildingDestruction::HitScope hitScope(&damageInfo, hitAt);
	const DamageInfo *const landedBefore = s_ofALandedShot;
	s_ofALandedShot = hit.isProjectileDetonation ? &damageInfo : nullptr;
	victim->attemptDamage(&damageInfo);
	s_ofALandedShot = landedBefore;
	// CustomSageEngine (rules 4, E132 12-01, NBM-5; CSE_RA3_INFORM_TARGET_OLD) TrackIncomingWeaponFireBehavior's hit (74D930: that shooter's
	// incoming record off) and TrackDamage's (768FF0): both hear of any damage, from the body (RA3ActiveBody). Only with
	// CSE_RA3_TRACK_DAMAGE_OLD=1 from here, a damage nugget's alone
	if (RA3AI::informTargetNew() && !RA3AI::trackAnyDamage())
		// (74D930 compares the weapon as well, or the one that launched it: of a projectile that lands only the warhead is known here)
		RA3AI::noteDamage(victim, creditID, hit.isProjectileDetonation ? nullptr : hit.weapon, damageInfo.out.m_actualDamageDealt, !hit.isProjectileDetonation);
}

Bool RA3DamageNugget::leechesAtHit()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_LEECH_AT_HIT_OLD");
	return landsOwn() && !(old != nullptr && old[0] == '1');
}

/// 78E360 (E1): a delayed record is dealt when its frame comes, whatever the shooter does meanwhile. CSE_RA3_CRUSH_RECORD_OLD=1: the harpoon's
/// crush is not when the shooter no longer drags that one, as before (79C1F0, given for it then, is the GrapplingHookNugget's at the hit)
static Bool crushAsksHook()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_CRUSH_RECORD_OLD");
	return old != nullptr && old[0] == '1';
}

/// CSE_RA3_VICTIM_REVEAL_OLD=1: nothing, as before
void RA3DamageNugget::revealAttacker(const RA3WeaponHitContext &hit, const Object *victim) const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_VICTIM_REVEAL_OLD");
	if (m_victimRevealer.isEmpty() || !Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1'))
		return;
	const Object *attacker = attackerOf(hit);
	const ThingTemplate *what = attacker != nullptr && victim->getControllingPlayer() != nullptr ? TheThingFactory->findTemplate(m_victimRevealer) : nullptr;
	if (what == nullptr)
		return;
	const Coord3D at = *attacker->getPosition();
	if (Object *revealer = TheThingFactory->newObject(what, RA3Player::givenTeam(victim->getControllingPlayer())))
		revealer->setPosition(&at);
}

/// CSE_RA3_BLAST_HURT_FX_OLD=1: whoever a large blast hurts shows it
static Bool hidesHurtFX()
{
	return RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_BLAST_HURT_FX_OLD"));
}

void RA3DamageNugget::deal(const RA3WeaponHitContext &hit, Object *victim, Real amount, Real dist, Object *source, ObjectID creditID, Bool spareBridges) const
{
	// CustomSageEngine (rules 4, E222 12-12, 10'-b DELAY_RECORD) a record's amount handed on (its multipliers in) / one being recorded (kept, not
	// dealt): taken now, so what this damage sets off runs as itself
	const Bool ra3Scaled = s_ra3DealScaled;
	s_ra3DealScaled = FALSE;
	RA3FixedVictim *const ra3Rec = ra3RecordingNow();
	// CustomSageEngine (Red Alert 3, bridges, commit 4b; test15's C2, E3): a Red Alert 3 bridge's part is hurt only as the shot's
	// target, not by another's blast (RA3BridgeBuilderBehavior::splashSpares; CSE_RA3_BRIDGE_SPLASH_ON=1: as before).
	// (e13_dmgc) not for the original's LineDamage (726090 spares none of them: spareBridges FALSE)
	if (spareBridges && RA3BridgeBuilderBehavior::splashSpares(victim, hit.primaryVictimID, hit.intendedVictimID, m_damageType == DAMAGE_HEALING))
	{
		// CustomSageEngine (rules 4, round 26 D S-8, E1: 483DC0 10264 / 10294-10300; test16-8 A-C, E3; user 11-10: rules 4 only)
		// a blast whose nugget has RadiusAffectsBridges (+151) hurts a bridge's part too (the four bridge kinds, 75A5D0's
		// mask); without it the parts are spared, as before. Its readers are 7BE8D0 / 75B0F0 (IDA round 29 C 29.3.1, E1):
		// without it their blast's filter chain leaves out KindOf BRIDGE, BRIDGE_ENDCAP, BRIDGE_GATEHOUSE, BRIDGE_SEGMENT
		// (BEC7B0 + 5476F0, 7192F0's mask); here, where our blasts spare them. CSE_RA3_RADIUS_BRIDGES_OLD=1: always spared
		const Bool radiusOld = CSE_LOGIC_ENV("CSE_RA3_RADIUS_BRIDGES_OLD") && CSE_LOGIC_ENV("CSE_RA3_RADIUS_BRIDGES_OLD")[0] == '1';
		const Bool rules4 = CustomSageRules::has(CustomSageRules::FEATURE_NEW_PHYSICS) || CustomSageRules::has(CustomSageRules::FEATURE_RA3_STATE_MACHINE);
		if (radiusOld || !rules4 || !m_radiusAffectsBridges)
			return;
	}
	const Real ra3Unscaled = amount;	// CustomSageEngine (rules 4, E222 12-12, 10'-b DELAY_RECORD) (a record handed on: kept as it is)
	// (R11.2 (4)) the first DamageScalarDetails that takes it (the original: 0x75B330); CSE_RA3_SCALAR_OLD=1: all
	// that take it, one after the other
	const Bool scalarOld = CSE_LOGIC_ENV("CSE_RA3_SCALAR_OLD") && CSE_LOGIC_ENV("CSE_RA3_SCALAR_OLD")[0] == '1';
	const Object *const asked = scalarsAsk(hit, victim);
	for (const RA3DamageScalar &d : m_scalars)
		if (asked == nullptr || d.filter.matches(asked, source))
		{
			// (rules 4, E153 12-05, package 9B: ARP-8) the Scalar as the data holds it (the compiled n x 0.01f, 75B330's);
			// CSE_RA3_RAWPCT_SCALAR_OLD=1: the percent read back, as before
			amount *= (d.raw >= 0.0f && ra3RawScalarOn()) ? d.raw : d.scalar;
			if (!scalarOld)
				break;
		}
	amount = multiplied(hit, amount, m_damageType, source, creditID);
	// CustomSageEngine (rules 4, E222 12-12, 10'-b DELAY_RECORD: R49-14, 75B330 fills the amount whole at the hit, the armour at the frame (the
	// body's vt+16), E1) a record handed on: its amount as fixed; one being recorded: the amount kept, nothing dealt now
	if (ra3Scaled)
		amount = ra3Unscaled;
	if (ra3Rec != nullptr)
	{
		ra3Rec->rec = RA3FixedVictim::REC_DAMAGE;
		ra3Rec->amount = amount;
		revealAttacker(hit, victim);
		return;
	}
	if (crushAsksHook() && m_damageType == DAMAGE_CRUSH && hit.weapon != nullptr &&
	    strstr(hit.weapon->getName().str(), "HarpoonCrush") != nullptr)
	{
		const char *apocOld = CSE_LOGIC_ENV("CSE_RA3_APOC_HARPOON_REWRITE_OLD");
		if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		    !(apocOld != nullptr && apocOld[0] == '1'))
		{
			const Object *crushOwner = TheGameLogic->findObjectByID(creditID);
			const RA3GrapplingHookUpdate *gh = crushOwner ? RA3GrapplingHookUpdate::of(crushOwner) : nullptr;
			if (!gh || gh->getHooked() != victim->getID())
				return;
		}
	}
	beforeDealt(victim, amount, creditID);
	const Bool wasAlive = !victim->isEffectivelyDead();
	const Real maxHealth = victim->getBodyModule() ? victim->getBodyModule()->getMaxHealth() : 0.0f;
	DamageInfo damageInfo;
	// (75B330: +60, +130, +48) what is said of it
	damageInfo.in.m_underAttackEva = m_underAttackEva;
	damageInfo.in.m_underAttackSilent = m_underAttackEva.isEmpty() && m_underAttackSilent;
	damageInfo.in.m_subType = m_subType;
	const Bool bodyTells = m_notifyOnKill && creditID != INVALID_ID && RA3ActiveBody::ra3KillNoticeOn() && RA3ActiveBody::ra3Of(victim) != nullptr;
	{
		RA3ActiveBody::TellOfDeath tell(bodyTells ? creditID : INVALID_ID);
		RA3ShieldSphereUpdate::Blast blast(ra3BlastRadius(hit, m_radius), m_partitionFilterTestType);
		inflict(hit, victim, amount, m_damageType, m_deathType, largeBlastSeen() && hidesHurtFX() ? -1 : m_damageFXType, m_forceFXToVictim, source, creditID,
			damageInfo);
	}
	if (!ra3Scaled)		// (a record handed on: at the hit already)
		revealAttacker(hit, victim);
	if (creditID != INVALID_ID)
	{
		onDealt(creditID, damageInfo.out.m_actualDamageDealt, maxHealth);
		// (R5.10) the shooter hears of what it killed
		if (m_notifyOnKill && !bodyTells && wasAlive && victim->isEffectivelyDead())
			if (Object *shooter = TheGameLogic->findObjectByID(creditID))
				if (!shooter->isEffectivelyDead())
					RA3SecondaryObjectListenerModule::notifyKill(shooter, victim);
	}
	if (logDamage())
	{
		fprintf(stderr, "[ra3damage] frame %u %s: %s %.0f at %.1f (%s), %.1f dealt\n", TheGameLogic->getFrame(),
		        hit.weapon->getName().str(), victim->getTemplate()->getName().str(), amount, dist, getTypeName(),
		        damageInfo.out.m_actualDamageDealt);
		fflush(stderr);
	}
}

/** 742A60 (E1): the shot that goes off now has HIT_SHIELD_SPHERE and the shield's owner is still there: the blast hurts him alone.
	* CSE_RA3_SHIELD_BLAST_OLD=1: everybody in it, as before */
Object *RA3DamageNugget::shieldOwnerOf(const RA3WeaponHitContext &hit)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHIELD_BLAST_OLD");
	const RA3ProjectileEnd *end = RA3ProjectileEnd::current();
	if (!landsOwn() || (old != nullptr && old[0] == '1') || end == nullptr || !end->m_ra3ShotHitShield || end->m_ra3Shot != hit.sourceID)
		return nullptr;
	return TheGameLogic->findObjectByID(end->m_shieldOwner);
}

/// CSE_RA3_BLAST_FX_OLD=1 (display only): the ground's effect for every shot at a place, a shot's own never
static Bool showsBlast()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_BLAST_FX_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

/** 6F98D0, 742A60 (E1): a shot shows its own FXListBehavior's onTerrainCollision, one a shield caught the shield's; a weapon without a shot the
	* GroundDamageFX of its DamageFXType. (Not here: the request's +61, which a blast of more than 20 without an arc sets for the DamageFX of
	* those it hurts) */
void RA3DamageNugget::showBlast(const RA3WeaponHitContext &hit) const
{
	const Object *source = TheGameLogic->findObjectByID(hit.sourceID);
	if (source == nullptr || isDelivering())	// (a delayed one's was at the hit)
		return;
	if (source->isKindOf(KINDOF_PROJECTILE))
	{
		if (shieldOwnerOf(hit) != nullptr)
			RA3FXListBehavior::playShieldFX(source);
		else
			RA3FXListBehavior::playImpactFX(source);
		return;
	}
	const Object *target = hit.primaryVictimID != INVALID_ID ? TheGameLogic->findObjectByID(hit.primaryVictimID) : nullptr;
	const Coord3D *at = hit.impactPos != nullptr ? hit.impactPos : target != nullptr ? target->getPosition() : nullptr;
	if (at != nullptr && m_damageFXType >= 0)
		RA3ActiveBody::playGroundDamageFX(m_damageFXType, m_amount, source, *at);
}

/** 7AD830 (E1): the shooter hit by himself, killed whatever the Damage; with the DamageFXType's hurt effect. CSE_RA3_KILL_SHOOTER_OLD=1: a hit of
	* nobody's, without an effect */
void RA3DamageNugget::killShooter(const RA3WeaponHitContext &hit) const
{
	Object *shooter = TheGameLogic->findObjectByID(hit.sourceID);
	if (shooter == nullptr || shooter->isEffectivelyDead())
		return;
	if (!RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_KILL_SHOOTER_OLD")))
	{
		shooter->kill(m_damageType, m_deathType);
		return;
	}
	DamageInfo self;
	self.in.m_damageType = m_damageType;
	self.in.m_deathType = m_deathType;
	self.in.m_sourceID = shooter->getID();
	self.in.m_sourcePlayerMask = shooter->getControllingPlayer() != nullptr ? shooter->getControllingPlayer()->getPlayerMask() : 0;
	self.in.m_amount = scaled(m_amount, shooter, shooter);
	self.in.m_kill = TRUE;
	self.in.m_underAttackEva = m_underAttackEva;
	self.in.m_underAttackSilent = m_underAttackEva.isEmpty() && m_underAttackSilent;
	self.in.m_subType = m_subType;
	RA3DamageWeaponScope weaponScope(hit.weapon);
	RA3DamageHitScope shown(m_damageFXType);
	shooter->attemptDamage(&self);
}

void RA3DamageNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	if (m_killShooter)
	{
		killShooter(hit);
		return;
	}
	// (R11.2 (6)) Red Alert 3: only what the weapon can target (its RequiredAntiMask and ForbiddenAntiMask; the
	// original's DamageNugget, 0x7BE800 / 0x7BE8D0, asks each one what its 0x79C150 asks of a target, 0x7138F0 among
	// it): a bomb on the ground does not hurt what flies over it, the Desolator's radiation not a submerged
	// submarine. CSE_RA3_AREAANTI_OLD=1: everyone in its radius, as before
	const Bool areaAntiOld = CSE_LOGIC_ENV("CSE_RA3_AREAANTI_OLD") && CSE_LOGIC_ENV("CSE_RA3_AREAANTI_OLD")[0] == '1';
	const Bool byAnti = !areaAntiOld && hit.weapon  && TheGlobalData->m_ra3Only;
	// (rules 4, e11_dmg) the original's DamageNugget's ways (RA3DamageWays, ra3TaperedDamage)
	RA3DamageWays ways;
	const Bool rules4 = ra3DamageRules4();
	const Bool taperNew = rules4 && ra3TaperNew();
	Real blastRadius = m_radius;
	if (rules4)
	{
		blastRadius = ra3BlastRadius(hit, m_radius);
		ways.radiusNew = ra3RadiusTestNew();
		ways.arcNew = ra3DamageArcNew();
		ways.radius = blastRadius;
		ways.minRadius = m_minRadius;
		ways.testType = m_partitionFilterTestType;
		ways.invalidStatus = &m_invalidStatus;
		ways.maxHeight = m_maxHeight;
		ways.maxHeightAboveTerrain = m_maxHeightAboveTerrain;
		ways.shieldOwner = ways.radiusNew ? shieldOwnerOf(hit) : nullptr;
		ways.bridgesToo = m_radiusAffectsBridges;
	}
	const Bool largeBlast = rules4 && blastRadius > 20.0f && m_arc >= 0.99f * 360.0f && ways.shieldOwner == nullptr;
	forEachVictim(hit, m_radius, m_specialObjectFilter, m_arc, m_arcInverted,
	              [&](Object *victim, Real dist, Object *source, ObjectID creditID, const Coord3D *at)
	{
		// CustomSageEngine (rules 4, E222 12-12, 10'-b DELAY_RECORD: R49-14, the record whole at the hit, at the frame only the body's damage, E1)
		// a record handed on: its amount as fixed at the hit (refused then: nothing)
		if (const RA3FixedVictim *play = ra3TakePlaying())
		{
			if (play->rec == RA3FixedVictim::REC_DAMAGE)
			{
				s_ra3DealScaled = TRUE;
				deal(hit, victim, play->amount, dist, source, creditID);
				s_ra3DealScaled = FALSE;
			}
			return;
		}
		// (6F98D0: after the direct hit, before the blast)
		if (largeBlast && victim->getID() != hit.primaryVictimID)
			largeBlastSeen() = TRUE;
		// (7BE800, 7BE8D0: slot 1, 79C150, of each) and its armour lets some of it through
		const Bool shielded = victim == ways.shieldOwner;	// (742A60 asks nothing of him)
		if (shielded ? FALSE : landsOwn() ? !takes(hit, victim) : byAnti && !antiMaskTakes(hit.weapon, victim))
		{
			if (logDamage())
				fprintf(stderr, "[ra3damage] frame %u %s: not %s (what it can target)\n", TheGameLogic->getFrame(),
				        hit.weapon->getName().str(), victim->getTemplate()->getName().str());
			return;
		}
		// falling linearly from Amount at MinRadius to TaperOff at Radius
		Real amount = m_amount;
		if (taperNew)
			amount = ra3TaperedDamage(m_amount, m_taperOff, m_minRadius, blastRadius, victim, at, victim->getID() == hit.primaryVictimID);
		else if (m_radius > 0.0f && m_taperOff >= 0.0f)
		{
			Real f = m_radius > m_minRadius ? (dist - m_minRadius) / (m_radius - m_minRadius) : 0.0f;
			f = f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f;
			amount += (m_taperOff - m_amount) * f;
		}
		// (75B330, 995290) the blast has to reach the shield's owner for what his shield cannot take to go on to him
		const RA3ProjectileEnd::KeepsRest rest(shielded && at != nullptr && !ra3BlastReaches(m_partitionFilterTestType, victim, *at, std::max(1.0f, m_radius)));
		deal(hit, victim, amount, dist, source, creditID, !shielded);
	}, rules4 ? &ways : nullptr);
	if (largeBlast)
		largeBlastSeen() = TRUE;
	if (showsBlast())
	{
		// (7BE800, 7BE8D0) with an object only when it has a radius
		if (hit.primaryVictimID == INVALID_ID || m_radius > 0.0f)
			showBlast(hit);
		return;
	}
	if (hit.primaryVictimID == INVALID_ID && hit.impactPos != nullptr && m_damageFXType >= 0)
		RA3ActiveBody::playGroundDamageFX(m_damageFXType, m_amount, TheGameLogic->findObjectByID(hit.sourceID), *hit.impactPos);
}
