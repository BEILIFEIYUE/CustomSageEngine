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

// FILE: RA3WeaponTemplate.cpp /////////////////////////////////////////////////////////////////////
// Desc:   a SAGE 2 weapon template (Red Alert 3, Uprising, C&C3) and the store that makes them
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#define DEFINE_DEATH_NAMES

#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "Common/LogicSwitch.h"
#include "Common/OpenCNCRules.h"
#include "Common/crc.h"
#include "GameLogic/WeaponEffect.h"
#include "Common/CRCDebug.h"
#include "Common/GameAudio.h"
#include "Common/GameState.h"
#include "Common/INI.h"
#include "Common/PerfTimer.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ParticleSys.h"
#include "GameLogic/Damage.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Module/RA3MagneticEffectUpdate.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/LaserUpdate.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Module/SpecialPowerCompletionDie.h"
#include "GameLogic/Module/AssaultTransportAIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ZHWeapon.h"	// (createTemplate: a Generals game beside)
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/RA3TurretAI.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/Module/AssistedTargetingUpdate.h"
#include "GameLogic/Module/ProjectileStreamUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3ChargeWeaponUpdate.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "GameLogic/Module/RA3BuildingDestruction.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include <cmath>
#include "WWMath/DetMath.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameClient/RA3DrawableExtension.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

#define RATIONALIZE_ATTACK_RANGE
#define ATTACK_RANGE_IS_2D


#ifdef ATTACK_RANGE_IS_2D
	const DistanceCalculationType ATTACK_RANGE_CALC_TYPE = FROM_BOUNDINGSPHERE_2D;
#else
	const DistanceCalculationType ATTACK_RANGE_CALC_TYPE = FROM_BOUNDINGSPHERE_3D;
#endif


// damage is ALWAYS 3d
const DistanceCalculationType DAMAGE_RANGE_CALC_TYPE = FROM_BOUNDINGSPHERE_3D;


//-------------------------------------------------------------------------------------------------
RA3WeaponTemplateStore *TheRA3WeaponStore = nullptr;

//-------------------------------------------------------------------------------------------------
RA3WeaponTemplate::RA3WeaponTemplate() :
	m_clipReloadTimeMax(0),
	m_forbiddenAntiMask(0),
	m_ra3NuggetsGiven(FALSE),
	m_ra3MeleeWeapon(FALSE),
	m_ra3ScatterIndependently(FALSE),
	m_ra3ProjectileSelf(FALSE),
	m_ra3HitStoredTarget(FALSE),
	m_ra3ScaleRangeByAmmo(FALSE),
	m_ra3HitStoredFilter(nullptr),
	m_ra3FiringLoopSoundStopsOnReload(FALSE)
{
}

//-------------------------------------------------------------------------------------------------
RA3WeaponTemplate::~RA3WeaponTemplate()
{
}

//-------------------------------------------------------------------------------------------------
Weapon *RA3WeaponTemplate::createWeapon(WeaponSlotType wslot) const
{
	return newInstance(RA3Weapon)(this, wslot);
}

//-------------------------------------------------------------------------------------------------
WeaponTemplate *RA3WeaponTemplate::createCopy() const
{
	RA3WeaponTemplate *wt = newInstance(RA3WeaponTemplate);
	(*wt) = (*this);
	return wt;
}

//-------------------------------------------------------------------------------------------------
/*static*/ const RA3WeaponTemplate &RA3WeaponTemplate::of(const WeaponTemplate *t)
{
	if (const RA3WeaponTemplate *own = cast(t))
		return *own;
	static const RA3WeaponTemplate *const none = newInstance(RA3WeaponTemplate);
	return *none;
}

//-------------------------------------------------------------------------------------------------
RA3WeaponTemplateStore::RA3WeaponTemplateStore()
{
	TheRA3WeaponStore = this;
	WeaponSet::setCreator(RA3WeaponSet::create);
}

//-------------------------------------------------------------------------------------------------
/// a game without Zero Hour's data: every weapon is one of SAGE 2's; else (a Generals game with Red Alert 3's units beside) an INI
/// weapon is Zero Hour's
WeaponTemplate *RA3WeaponTemplateStore::createTemplate() const
{
	if (TheGlobalData->m_ra3Only)
		return newInstance(RA3WeaponTemplate);
	return newInstance(ZHWeaponTemplate);
}

//-------------------------------------------------------------------------------------------------
RA3WeaponTemplate *RA3WeaponTemplateStore::newRA3WeaponTemplate(const AsciiString &name)
{
	if (name.isEmpty())
		return nullptr;
	RA3WeaponTemplate *wt = newInstance(RA3WeaponTemplate);
	wt->m_name = name;
	wt->m_nameKey = TheNameKeyGenerator->nameToKey( name );
	m_weaponTemplateVector.push_back(wt);
	m_weaponTemplateHashMap[wt->m_nameKey] = wt;
	return wt;
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponTemplateStore::deleteAllDelayedDamage()
{
	m_delayed.clear();
}

//-------------------------------------------------------------------------------------------------
/** (S3-2, IDA round 11 11.5) the original draws a whole number of its frames between Min and Max, divides it by the rate
	of fire and truncates it; one of its frames is LOGICFRAMES_PER_SECOND / 15 of the engine's */
Int RA3WeaponTemplate::getRA3Frames(RA3Time which, Real rateOfFire, Bool shortest) const
{
	const UnsignedInt lo = m_ra3Times[which][0], hi = m_ra3Times[which][1];
	const Int drawn = (shortest || lo == hi) ? (Int)lo : GameLogicRandomValue((Int)lo, (Int)hi);
	const Int step = LOGICFRAMES_PER_SECOND >= 30 ? LOGICFRAMES_PER_SECOND / 15 : 1;
	// OpenCNC (rules 4, E92 11-30, AM-5; R42B-4: 6F8FE0 / 7BDF60 / 7136A0, E2) a rate of fire of 0 (the attribute modifiers' fold,
	// no least one now): 0 frames (the x87 truncation of the draw over 0; the cool down or reload over at once). The division as
	// before: the original's x87 is PC_24 (985060, r32 C; t42 E3), its quotient a float as ours. GGC_RA3_ATTRMOD_ZERO_OLD=1: as before
	if (rateOfFire == 0.0f && SageAttributeModifierPool::zeroOn())
		return 0;
	return (rateOfFire > 0.0f ? REAL_TO_INT_FLOOR(drawn / rateOfFire) : drawn) * step;
}

//-------------------------------------------------------------------------------------------------
Int RA3WeaponTemplate::getRA3PreAttackFrames(Real preAttackBonus) const
{
	const UnsignedInt lo = m_ra3Times[RA3_TIME_PREATTACK][0], hi = m_ra3Times[RA3_TIME_PREATTACK][1];
	const Int drawn = lo == hi ? (Int)lo : GameLogicRandomValue((Int)lo, (Int)hi);
	const Int step = LOGICFRAMES_PER_SECOND >= 30 ? LOGICFRAMES_PER_SECOND / 15 : 1;
	return (Int)(drawn * preAttackBonus) * step;
}

// OpenCNC (rules 4, E204 12-08, the damage leftovers 8f-1: VET_PROJECTILE) every RA3VetProjectile object named
static std::vector<AsciiString> &ra3VetNames()
{
	static std::vector<AsciiString> names;
	return names;
}
const std::vector<AsciiString> &RA3WeaponTemplate::ra3VetProjectileNames() { return ra3VetNames(); }

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R5.10): the projectiles of a weapon of several (RA3Projectile), each launched at the place its
	offset gives: the first is the one fireWeaponTemplate made, the others are made here. On the water, at its height */
//-------------------------------------------------------------------------------------------------
/// OpenCNC (Red Alert 3, IDA round 15, 15.1.5: 713BD0) where a miss lands: evenly within [0, radius] (not by the area;
/// nothing drawn at radius 0), at an object on the shooter's side of it (within 90 degrees either way of the direction
/// from it to the shooter), at a place anywhere round (the angle drawn even at radius 0). GGC_RA3_MISS_OLD=1: always
/// anywhere round, as Generals
static Bool ra3MissOld()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_MISS_OLD") && GGC_LOGIC_ENV("GGC_RA3_MISS_OLD")[0] == '1';
	return old;
}

static Real ra3MissOffset( Real radius, const Coord3D *shooter, const Coord3D *target, Bool atObject, Real &dx, Real &dy )
{
	const Real r = radius > 0.0f ? GameLogicRandomValueReal( 0, radius ) : 0.0f;
	Real a;
	if( atObject && shooter && target && !ra3MissOld() )
		a = DETMATH_atan2( shooter->y - target->y, shooter->x - target->x ) + GameLogicRandomValueReal( -PI / 2, PI / 2 );
	else
		a = GameLogicRandomValueReal( 0, 2 * PI );
	dx = r * Cos( a );
	dy = r * Sin( a );
	return r;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E204 12-08, the damage leftovers 8f-1: VET_PROJECTILE; NUG-4 / R44C-21: 6F9C50 reads the ProjectileNugget's +44 / +56,
/// E1 + E2) the projectile its shot `index` makes: the first RA3VetProjectile of that index whose VeterancyLevel (the game's enum: 0 REGULAR ..
/// 3 HEROIC, the RA3 layout's) is the shooter's (the original's "entry + 1 == the tracker's level", its tracker counting from 1: R44C-21, the
/// data's 46 all HEROIC, "as >="), else `normal` (one the engine has not got: normal too). A Red Alert 3 game of rules 4 and
/// GGC_RA3_VET_PROJECTILE_OLD not 1; else normal, as before. GGC_RA3_NUGGET_LOG=1: [nugget]
static Bool ra3VetProjectileOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_VET_PROJECTILE_OLD");
	return !(old != nullptr && old[0] == '1');
}

const ThingTemplate *RA3WeaponTemplate::ra3VetProjectile( const Object *sourceObj, Int index, const ThingTemplate *normal ) const
{
	if (m_ra3VetProjectiles.empty() || sourceObj == nullptr || !ra3VetProjectileOn())
		return normal;
	const Int level = (Int)sourceObj->getVeterancyLevel();
	for (const RA3VetProjectile &p : m_ra3VetProjectiles)
		if (p.m_index == index && p.m_level == level)
		{
			const ThingTemplate *tt = TheThingFactory->findTemplate(p.m_name, FALSE);
			if (RA3WeaponEffectNugget::nuggetLog())
				fprintf(stderr, "[nugget] frame %u %s: shot %d of %s %u: veteran projectile %s%s\n", TheGameLogic->getFrame(), m_name.str(), index,
						sourceObj->getTemplate()->getName().str(), (unsigned)sourceObj->getID(), p.m_name.str(), tt ? "" : " (not there: the normal one)");
			return tt ? tt : normal;
		}
	return normal;
}
void RA3WeaponTemplate::launchRA3Projectiles( const Object *sourceObj, Object *mainProjectile, const Coord3D *towards,
	const Coord3D *aim, WeaponSlotType wslot, Int specificBarrelToUse, const Object *victimObj ) const
{
	const Coord3D *src = sourceObj->getPosition();
	Real dx = towards ? towards->x - src->x : 0.0f, dy = towards ? towards->y - src->y : 0.0f;
	Real len = sqrtf(dx * dx + dy * dy);
	if (len < 1.0f)
	{
		dx = Cos(sourceObj->getOrientation());
		dy = Sin(sourceObj->getOrientation());
		len = 1.0f;
	}
	dx /= len;
	dy /= len;
	const VeterancyLevel v = sourceObj->getVeterancyLevel();
	Player *owningPlayer = sourceObj->getControllingPlayer();
	for (size_t i = 0; i < m_ra3Projectiles.size(); ++i)
	{
		const RA3Projectile &p = m_ra3Projectiles[i];
		Object *projectile = mainProjectile;
		if (i > 0)
		{
			const ThingTemplate *tt = TheThingFactory->findTemplate(p.m_name, FALSE);
			tt = ra3VetProjectile( sourceObj, (Int)i, tt );	// OpenCNC (rules 4, E204 12-08, 8f-1: VET_PROJECTILE) its veteran one
			if (!tt || !owningPlayer)
				continue;
			projectile = TheThingFactory->newObject(tt, owningPlayer->getDefaultTeam());
			projectile->setProducer(sourceObj);
		}
		if (!projectile)
			continue;
		Coord3D at;
		at.x = src->x + dx * p.m_x - dy * p.m_y;
		at.y = src->y + dy * p.m_x + dx * p.m_y;
		// (R5.11) without an AttackOffset: where the weapon aims, each but the first with a scatter of its own
		// (ScatterIndependently: the V4's MIRV)
		if (p.m_x == 0.0f && p.m_y == 0.0f && towards)
		{
			at = *towards;
			const char *rauCompatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
			const char *rauWpnOld = GGC_LOGIC_ENV("GGC_RAU_WEAPON_MISC_OLD");
			const Bool rauScatterGate = m_ra3FromUprising && RA3Pathfinder::ra3Rules4Game() &&
				!(rauCompatOld && rauCompatOld[0] == '1') && !(rauWpnOld && rauWpnOld[0] == '1');
			const Bool allowIndep = !rauScatterGate || victimObj == nullptr || m_ra3ScatterAlways;
			if (i > 0 && m_ra3ScatterIndependently && allowIndep && aim && m_scatterRadius > 0.0f)
			{
				// (IDA round 15, 15.1.5) on the shooter's side of an object
				Real ox, oy;
				ra3MissOffset(m_scatterRadius, src, aim, victimObj != nullptr, ox, oy);
				at.x = aim->x + ox;
				at.y = aim->y + oy;
			}
		}
		Real waterZ = 0.0f, seaZ = 0.0f;
		if (TheTerrainLogic->isUnderwater(at.x, at.y, &waterZ))
			at.z = waterZ;
		// (R5.13) one sent ahead from the sea, to a place beyond its edge (or the map's): along the sea's surface (the
		// Akula's ultra torpedoes, 5000 ahead: from a submarine under the surface they would pass under the ships)
		else if ((p.m_x != 0.0f || p.m_y != 0.0f) && TheTerrainLogic->isUnderwater(src->x, src->y, &seaZ))
			at.z = seaZ;
		else
			at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
		ProjectileUpdateInterface *pui = nullptr;
		for (BehaviorModule **u = projectile->getBehaviorModules(); *u; ++u)
			if ((pui = (*u)->getProjectileUpdateInterface()) != nullptr)
				break;
		// (GGC_RA3_EFFECTS=1: where each goes, in the log)
		static const bool logEffects = getenv("GGC_RA3_EFFECTS") && getenv("GGC_RA3_EFFECTS")[0] == '1';
		if (logEffects)
			fprintf(stderr, "[ra3effects] frame %u %s: projectile %u from %.1f %.1f %.1f to %.1f %.1f %.1f\n", TheGameLogic->getFrame(),
				m_name.str(), (unsigned)projectile->getID(), src->x, src->y, src->z, at.x, at.y, at.z);
		if (pui)
		{
			const char *barrelOld = GGC_LOGIC_ENV("GGC_RA3_PROJ_BARREL_OVERRIDE_OLD");
			const Bool useBarrelOverride = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
				!(barrelOld != nullptr && barrelOld[0] == '1') && p.m_barrelOverride >= 0;
			const Int barrelIdx = useBarrelOverride ? p.m_barrelOverride : specificBarrelToUse;
			pui->projectileLaunchAtObjectOrPosition(nullptr, &at, sourceObj, wslot, barrelIdx, this, m_projectileExhausts[v]);
			// (R11.2 (8)) what it was fired at, for its warheads with HitStoredTarget (RA3ProjectileEnd)
			pui->setStoredTarget(victimObj ? victimObj->getID() : INVALID_ID);
		}
		else
			projectile->setPosition(&at);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponTemplate::applyNuggets(const RA3WeaponHitContext &hit) const
{
	if (getProjectileTemplate() != nullptr && !hit.isProjectileDetonation)
	{
		DEBUG_CRASH(("projectile weapons should never get dealDamage called directly"));
		return;
	}
	if (!RA3WeaponEffectNugget::runAll(this, m_nuggets, m_ra3ImpactFX, hit))
		dealStandardDamage(hit.sourceID, hit.primaryVictimID, hit.impactPos, *hit.bonus, hit.isProjectileDetonation);
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponTemplate::ra3HasSplitEffects() const
{
	return getProjectileTemplate() == nullptr && RA3WeaponEffectNugget::splits(m_nuggets);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R11.5; IDA round 6, 6.5: the original's 0x713770, 0x6DED20): its range is AttackRange - 5
	(none when that is below 0), times the range modifier; its minimum range MinimumAttackRange - 5, at least 0 (not the
	engine's quarter of a pathfinding cell less). The original adds RangeBonus above RangeBonusMinHeight and has none
	beyond RestrictedHeightRange: no weapon in the data has those. Red Alert 3 and Uprising; GGC_RA3_RANGE_OLD=1: the
	engine's */
Bool ra3RangeRules()
{
	const Bool old = (GGC_LOGIC_ENV("GGC_RA3_RANGE_OLD") && GGC_LOGIC_ENV("GGC_RA3_RANGE_OLD")[0] == '1');
	return !old && TheGlobalData->m_ra3Only;
}

//-------------------------------------------------------------------------------------------------
Real RA3WeaponTemplate::getAttackRange(const WeaponBonus& bonus) const
{
	if (ra3RangeRules())
		return m_attackRange > 5.0f ? (m_attackRange - 5.0f) * bonus.getField(WeaponBonus::RANGE) : 0.0f;
#ifdef RATIONALIZE_ATTACK_RANGE
	// Note - undersize by 1/4 of a pathfind cell, so that the goal is not teetering on the edge
	// of firing range.  jba.
	const Real UNDERSIZE = PATHFIND_CELL_SIZE_F*0.25f;
	Real r = m_attackRange * bonus.getField(WeaponBonus::RANGE) - UNDERSIZE;
	if (r < 0.0f) r = 0.0f;
	return r;
#else
// fudge this a little to account for pathfinding roundoff & such
	const Real ATTACK_RANGE_FUDGE = 1.05f;
	return m_attackRange * bonus.getField(WeaponBonus::RANGE) * ATTACK_RANGE_FUDGE;
#endif
}

//-------------------------------------------------------------------------------------------------
Real RA3WeaponTemplate::getMinimumAttackRange() const
{
	if (ra3RangeRules())
		return getRA3MinimumAttackRange();
#ifdef RATIONALIZE_ATTACK_RANGE
	// Note - undersize by 1/4 of a pathfind cell, so that the goal is not teetering on the edge
	// of firing range.  jba.
	const Real UNDERSIZE = PATHFIND_CELL_SIZE_F*0.25f;
	Real r = m_minimumAttackRange - UNDERSIZE;
	if (r < 0.0f) r = 0.0f;
	return r;
#else
	return m_minimumAttackRange;
#endif
}

//-------------------------------------------------------------------------------------------------
Int RA3WeaponTemplate::getDelayBetweenShots(const WeaponBonus& bonus) const
{
	// yes, divide, not multiply; the larger the rate-of-fire bonus, the shorter
	// we want the delay time to be.
	Int delayToUse;
	if( m_minDelayBetweenShots == m_maxDelayBetweenShots )
		delayToUse = m_minDelayBetweenShots; // Random number thing doesn't like this case
	else
		delayToUse = GameLogicRandomValue( m_minDelayBetweenShots, m_maxDelayBetweenShots );

	Real bonusROF = bonus.getField(WeaponBonus::RATE_OF_FIRE);
	//CRCDEBUG_LOG(("WeaponTemplate::getDelayBetweenShots() - min:%d max:%d val:%d, bonusROF=%g/%8.8X",
		//m_minDelayBetweenShots, m_maxDelayBetweenShots, delayToUse, bonusROF, AS_INT(bonusROF)));

	if (bonusROF == 0.0f && SageAttributeModifierPool::zeroOn())	// (rules 4, E92 11-30, AM-5: a rate of fire 0, 0 frames)
		return 0;
	return REAL_TO_INT_FLOOR(delayToUse / bonusROF);
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponTemplate::postProcessLoad()
{
	if (!TheThingFactory)
	{
		DEBUG_CRASH(("you must call this after TheThingFactory is inited"));
		return;
	}
	m_projectileTmpl = m_projectileName.isEmpty() ? nullptr : TheThingFactory->findTemplate(m_projectileName);
	DEBUG_ASSERTCRASH(m_projectileTmpl || m_projectileName.isEmpty(), ("projectile %s not found!", m_projectileName.str()));
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponTemplate::applyEffects(const WeaponHit &hit) const
{
	if (getProjectileTemplate() != nullptr && !hit.isProjectileDetonation)
	{
		DEBUG_CRASH(("projectile weapons should never get dealDamage called directly"));
		return;
	}
	if (m_effects.empty())
	{
		dealStandardDamage(hit.sourceID, hit.victimID, hit.pos, *hit.bonus, hit.isProjectileDetonation);
		return;
	}
	for (size_t i = 0; i < m_effects.size(); ++i)
		m_effects[i]->apply(hit);
}

//-------------------------------------------------------------------------------------------------
/** a weapon without Red Alert 3's times (hasRA3Times) only: with them the delay is 7AD3E0's draw (getRA3Frames) */
Int RA3WeaponTemplate::getPreAttackDelay(const WeaponBonus& bonus) const
{
	return m_preAttackDelay * bonus.getField( WeaponBonus::PRE_ATTACK );
}

//-------------------------------------------------------------------------------------------------
/** (725950: +324 and a STRUCTURE: the two shapes must touch; 6FEBE0: +324 has no pitch limit; E1) the data's ContactWeapon: Red Alert 3's
	two kamikaze attacks (ranges 300 and 99999), not the Kirov's bombs (range 5) or a charge being stuck on (1, 10).
	GGC_RA3_CONTACT_FLAG_OLD=1: by its range, less than a pathfinding cell */
Bool RA3WeaponTemplate::isContactWeapon() const
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_CONTACT_FLAG_OLD");
	if (TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1'))
		return m_ra3ContactWeapon;
	const Real UNDERSIZE = PATHFIND_CELL_SIZE_F*0.25f;
	return (m_attackRange - UNDERSIZE) < PATHFIND_CELL_SIZE_F;
}

//-------------------------------------------------------------------------------------------------
Real RA3WeaponTemplate::estimateWeaponTemplateDamage(
	const Object *sourceObj,
	const Object *victimObj,
	const Coord3D* victimPos,
	const WeaponBonus& bonus
) const
{
	if (sourceObj == nullptr || (victimObj == nullptr && victimPos == nullptr))
	{
		DEBUG_CRASH(("bad args to estimate"));
		return 0.0f;
	}

	const Real damageAmount = getPrimaryDamage(bonus);
	if ( victimObj == nullptr )
		return damageAmount;

	// (7142D0 -> a DamageNugget's 75BA40 -> 78CDE0, 75B330 and the body's own estimate, E1) nothing special about a SHRUBBERY or an
	// empty building under a SNIPER: the nuggets' filters say whom they hurt. GGC_RA3_ESTIMATE_KINDS_OLD=1: Zero Hour's two exceptions
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ESTIMATE_KINDS_OLD");
	if ( !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() || (old != nullptr && old[0] == '1') )
	{
		if ( victimObj->isKindOf(KINDOF_SHRUBBERY) )
			return getDeathType() == DEATH_BURNED ? 1.0f : 0.0f;
		if ( victimObj->isKindOf( KINDOF_STRUCTURE ) && getDamageType() == DAMAGE_SNIPER &&
			victimObj->getContain() && victimObj->getContain()->getContainCount() == 0 )
			return 0.0f;
	}

	DamageInfoInput damageInfo;
	damageInfo.m_damageType = getDamageType();
	damageInfo.m_deathType = getDeathType();
	damageInfo.m_sourceID = sourceObj->getID();
	damageInfo.m_amount = damageAmount;
	return victimObj->estimateDamage(damageInfo);
}

//-------------------------------------------------------------------------------------------------
Int RA3WeaponTemplate::getClipReloadTime(const WeaponBonus& bonus) const
{
	// yes, divide, not multiply; the larger the rate-of-fire bonus, the shorter
	// we want the reload time to be.
	if (bonus.getField(WeaponBonus::RATE_OF_FIRE) == 0.0f && SageAttributeModifierPool::zeroOn())	// (rules 4, E92 11-30, AM-5)
		return 0;
	return REAL_TO_INT_FLOOR(m_clipReloadTime / bonus.getField(WeaponBonus::RATE_OF_FIRE));
}

//-------------------------------------------------------------------------------------------------
Int RA3WeaponTemplate::getClipReloadTimeForReload(const WeaponBonus& bonus) const
{
	// OpenCNC (S3-2): Red Alert 3's times: Reload alone (the shot's FiringDuration is added by privateFireWeapon)
	if (m_ra3TimesGiven)
		return getRA3Frames(RA3_TIME_RELOAD, bonus.getField(WeaponBonus::RATE_OF_FIRE));
	if (m_clipReloadTimeMax <= m_clipReloadTime)
		return getClipReloadTime(bonus);	// (no random number: Zero Hour's weapons)
	const Int reload = GameLogicRandomValue(m_clipReloadTime, m_clipReloadTimeMax);
	if (bonus.getField(WeaponBonus::RATE_OF_FIRE) == 0.0f && SageAttributeModifierPool::zeroOn())	// (rules 4, E92 11-30, AM-5)
		return 0;
	return REAL_TO_INT_FLOOR(reload / bonus.getField(WeaponBonus::RATE_OF_FIRE));
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponTemplate::shouldProjectileCollideWith(
	const Object* projectileLauncher,
	const Object* projectile,
	const Object* thingWeCollidedWith,
	ObjectID intendedVictimID	// could be INVALID_ID for a position-shot
) const
{
 	if (!projectile || !thingWeCollidedWith)
 		return false;

	// if it's our intended victim, we want to collide with it, regardless of any other considerations.
	if (intendedVictimID == thingWeCollidedWith->getID())
		return true;

 	if (projectileLauncher != nullptr)
 	{

 		// Don't hit your own launcher, ever.
 		if (projectileLauncher == thingWeCollidedWith)
 			return false;

 		// If our launcher is inside something, and that something is 'thingWeCollidedWith' we won't collide
 		const Object *launcherContainedBy = projectileLauncher->getContainedBy();
 		if( launcherContainedBy == thingWeCollidedWith )
 			return false;

 	}

	// horrible special case for airplanes sitting on airfields: the projectile might
	// "collide" with the airfield's (invisible) collision geometry when a resting plane
	// is targeted. we don't want this. special case it:
	if (thingWeCollidedWith->isKindOf(KINDOF_FS_AIRFIELD))
	{
		//
		// ok, so if we are an airfield, and our intended victim has a reserved space
		// with us, it "belongs" to us and collisions intended for it should not detonate
		// as a result of colliding with us.
		//
		// notes:
		//	-- we have already established that "thingWeCollidedWith" is not the intended victim (above)
		//	-- this does NOT verify that the plane is actually parked at the airfield; it might be elsewhere
		//			(but if it is, it's highly unlikely that this sort of collision could occur)
		//
		for (BehaviorModule** i = thingWeCollidedWith->getBehaviorModules(); *i; ++i)
		{
			ParkingPlaceBehaviorInterface* pp = (*i)->getParkingPlaceBehaviorInterface();
			if (pp != nullptr && pp->hasReservedSpace(intendedVictimID))
				return false;
		}
	}

	const char *collidesOld = GGC_LOGIC_ENV("GGC_RA3_PROJECTILE_COLLIDES_OLD");
	if (m_ra3CollidesWith >= 0 && !(collidesOld != nullptr && collidesOld[0] == '1'))
	{
		if ((m_ra3CollidesWith & collideBitsOf( projectile, thingWeCollidedWith )) == 0)
			return false;
		// a piece one walks on top of stops no shot at somebody who stands on such a layer
		const Object *target = TheGameLogic->findObjectByID( intendedVictimID );
		return !(target != nullptr && target->getLayer() > LAYER_GROUND && thingWeCollidedWith->isKindOf( KINDOF_WALK_ON_TOP_OF_WALL ));
	}

	// if something has a Sneaky Target offset, it is momentarily immune to being hit...
	// normally this shouldn't happen, but occasionally can by accident. so avoid it. (srj)
	const AIUpdateInterface* ai = thingWeCollidedWith->getAI();
	if (ai != nullptr && ai->getSneakyTargetingOffset(nullptr))
	{
		return false;
	}

	Int requiredMask = 0;

	Relationship r = projectile->getRelationship(thingWeCollidedWith);
	if (r == ALLIES) requiredMask = WEAPON_COLLIDE_ALLIES;
	else if (r == ENEMIES) requiredMask = WEAPON_COLLIDE_ENEMIES;

	if (thingWeCollidedWith->isKindOf(KINDOF_STRUCTURE))
	{
		if (thingWeCollidedWith->getControllingPlayer() == projectile->getControllingPlayer())
			requiredMask |= WEAPON_COLLIDE_CONTROLLED_STRUCTURES;
		else
			requiredMask |= WEAPON_COLLIDE_STRUCTURES;
	}
	if (thingWeCollidedWith->isKindOf(KINDOF_SHRUBBERY))					requiredMask |= WEAPON_COLLIDE_SHRUBBERY;
	if (thingWeCollidedWith->isKindOf(KINDOF_PROJECTILE))
	{
		const char *barrelOld = GGC_LOGIC_ENV("GGC_RA3_PROJ_BARREL_OVERRIDE_OLD");
		if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		    !(barrelOld != nullptr && barrelOld[0] == '1'))
		{
			Int projMask = WEAPON_COLLIDE_PROJECTILE;
			if (thingWeCollidedWith->isKindOf(KINDOF_SMALL_MISSILE))
				projMask |= WEAPON_COLLIDE_SMALL_MISSILES;
			if (thingWeCollidedWith->isKindOf(KINDOF_BALLISTIC_MISSILE))
				projMask |= WEAPON_COLLIDE_BALLISTIC_MISSILES;
			return (getProjectileCollideMask() & projMask) != 0;
		}
		requiredMask |= WEAPON_COLLIDE_PROJECTILE;
	}
	if (thingWeCollidedWith->getTemplate()->getFenceWidth() > 0)	requiredMask |= WEAPON_COLLIDE_WALLS;
	if (thingWeCollidedWith->isKindOf(KINDOF_SMALL_MISSILE))			requiredMask |= WEAPON_COLLIDE_SMALL_MISSILES;			//All missiles are also projectiles!
	if (thingWeCollidedWith->isKindOf(KINDOF_BALLISTIC_MISSILE))	requiredMask |= WEAPON_COLLIDE_BALLISTIC_MISSILES;	//All missiles are also projectiles!

	// if any in requiredMask are present in collidemask, do the collision. (srj)
	if ((getProjectileCollideMask() & requiredMask) != 0)
		return true;

	//DEBUG_LOG(("Rejecting projectile collision between %s and %s!",projectile->getTemplate()->getName().str(),thingWeCollidedWith->getTemplate()->getName().str()));
	return false;
}

//-------------------------------------------------------------------------------------------------
Int RA3WeaponTemplate::collideBitsOf( const Object *projectile, const Object *other ) const
{
	Int bits = 0;
	switch (projectile->getRelationship( other ))
	{
		case ALLIES: bits = RA3_COLLIDE_ALLIES; break;
		case ENEMIES: bits = RA3_COLLIDE_ENEMIES; break;
		case NEUTRAL: bits = RA3_COLLIDE_NEUTRAL; break;
	}
	if (other->isKindOf( KINDOF_STRUCTURE ))
		bits |= other->getControllingPlayer() == projectile->getControllingPlayer() ? RA3_COLLIDE_CONTROLLED_STRUCTURES : RA3_COLLIDE_STRUCTURES;
	if (other->isKindOf( KINDOF_SHRUBBERY ))
		bits |= RA3_COLLIDE_SHRUBBERY;
	if (other->isKindOf( KINDOF_PROJECTILE ))
		bits |= RA3_COLLIDE_PROJECTILES;
	if (other->getTemplate()->getFenceWidth() > 0)
		bits |= RA3_COLLIDE_WALLS;
	if (other->isKindOf( KINDOF_SMALL_MISSILE ))
		bits |= RA3_COLLIDE_SMALL_MISSILES;
	if (other->isKindOf( KINDOF_BALLISTIC_MISSILE ))
		bits |= RA3_COLLIDE_BALLISTIC_MISSILES;
	if (RA3GameObjectTemplate::of( other->getTemplate() ).hasKindOfBit( 12 ))		// MONSTER
		bits |= RA3_COLLIDE_MONSTERS;
	return bits;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4; round 24 D 24.8 (b) change 2): Red Alert 3's game with the physics or the state machine of rules 4,
	unless GGC_RA3_V4AIM_OLD=1 */
Bool ra3V4AimOn()
{
	if ( !TheGlobalData->m_ra3Only )
		return FALSE;
	if ( !(OpenCNCRules::has(OpenCNCRules::FEATURE_NEW_PHYSICS) || OpenCNCRules::has(OpenCNCRules::FEATURE_RA3_STATE_MACHINE)) )
		return FALSE;
	return !( GGC_LOGIC_ENV("GGC_RA3_V4AIM_OLD") && GGC_LOGIC_ENV("GGC_RA3_V4AIM_OLD")[0] == '1' );
}

/** OpenCNC (rules 4; round 24 D 24.8 (b) change 1, v424 E1 + data E2 + the recording test16-8 case D, E3): the
	original's projectile fired at an object goes to a contact point of the target's geometry (the gatehouse's one BOX,
	ContactPointGeneration STRUCTURE, Offset (0.3, -105.4): its kiosk), not to its position (6FDB80 is not on the
	weapon's way: E1). Stand-in (how STRUCTURE makes its contact points and which one the projectile takes are not in the
	exports, r25): the shape's centre, its Offset turned by the object's facing, its height's middle; with several
	shapes the centre of the box around them, at half the highest top. Objects without Red Alert 3 shapes: as Generals.
	Neither the V4's weapon nor its projectile has IgnoresContactPoints / IGNORE_CONTACT_POINTS (E2; we do not read
	them: a gap). GGC_RA3_V4AIM_OLD=1: FALSE */
Bool ra3AimAtGeometry( const Object *victim, Coord3D &out )
{
	if ( victim == nullptr || !ra3V4AimOn() )
		return FALSE;
	const std::vector<RA3GeometryShape> *shapes = RA3GeometryInfo::shapesOf(victim->getGeometryInfo());
	if ( shapes == nullptr || shapes->empty() )
		return FALSE;
	Real lox = FLT_MAX, hix = -FLT_MAX, loy = FLT_MAX, hiy = -FLT_MAX, top = 0.0f;
	for ( size_t i = 0; i < shapes->size(); ++i )
	{
		const RA3GeometryShape &s = (*shapes)[i];
		const Real rx = s.majorRadius;
		const Real ry = s.type == GEOMETRY_BOX ? s.minorRadius : s.majorRadius;
		if ( s.x - rx < lox ) lox = s.x - rx;
		if ( s.x + rx > hix ) hix = s.x + rx;
		if ( s.y - ry < loy ) loy = s.y - ry;
		if ( s.y + ry > hiy ) hiy = s.y + ry;
		if ( s.z + s.height > top ) top = s.z + s.height;
	}
	Real cx = 0.5f * ( lox + hix ), cy = 0.5f * ( loy + hiy ), cz = 0.5f * top;
	if ( shapes->size() == 1 )
	{
		const RA3GeometryShape &s = (*shapes)[0];
		cx = s.x;
		cy = s.y;
		cz = s.z + 0.5f * s.height;
	}
	const Real angle = victim->getOrientation();
	const Real c = Cos( angle ), sn = Sin( angle );
	out = *victim->getPosition();
	out.x += cx * c - cy * sn;
	out.y += cx * sn + cy * c;
	out.z += cz;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, round 25 D section 8 (b) step 1, E1: 747810 + 7B0040, 717190 / 9892A0 / 988D40, 7D8670) the contact
// point a projectile fired at an object goes to. The rule is the original's: a weapon with IgnoresContactPoints or a
// projectile with IGNORE_CONTACT_POINTS -> the victim's position (as Generals); a victim that is a STRUCTURE or IMMOBILE,
// or has contact points -> r = a logic random number (0..12345678); n points: 0 -> the innermost (none: the object's
// position), 1 -> it, 2 or more -> on segment r % (n - 1) at t = ((r >> 8) & 255) / 255 (t * p[i] + (1 - t) * p[i + 1]);
// z held to [0.1, 1] x the highest top of its shapes (a sphere's: its radius); a point in none of its shapes -> the first
// shape's centre (z + half its height); then a ray from the firer to it against the shapes: hit -> 1 inside the face it
// hits; none -> a random shape's centre at a third of its height, the ray again; none -> the victim's position; no ray
// for INFANTRY with exactly one point. Kept in the victim's frame (where it is when the shot is launched, and followed
// unless the victim is a STRUCTURE or IMMOBILE: 7D8670). Stand-ins: the points (one per shape whose
// ContactPointGeneration is not NONE: its centre; the original's are the asset compiler's: step 2 reads them); chosen
// when the projectile is launched (the original: on a new target, entering the pre-attack, before / after firing); the
// firer's position is its object's; no scale; USE_ATTACHPOS_ON_VICTIM / TARGET_OFFSET_ALONG_TARGET_VECTOR not read.
// GGC_RA3_CONTACT_POINT_OLD=1: FALSE (the shape's centre, ra3AimAtGeometry, as before); GGC_RA3_V4AIM_OLD=1 also FALSE
namespace
{
struct RA3CpShape
{
	GeometryType type;
	Real height, major, minor, x, y, z;
};

void ra3CpShapes( const Object *victim, std::vector<RA3CpShape> &out )
{
	const GeometryInfo &g = victim->getGeometryInfo();
	const std::vector<RA3GeometryShape> *shapes = RA3GeometryInfo::shapesOf(g);
	if ( shapes != nullptr && !shapes->empty() )
	{
		for ( size_t i = 0; i < shapes->size(); ++i )
		{
			const RA3GeometryShape &s = (*shapes)[i];
			const RA3CpShape c = { s.type, s.height, s.majorRadius, s.type == GEOMETRY_BOX ? s.minorRadius : s.majorRadius, s.x, s.y, s.z };
			out.push_back( c );
		}
		return;
	}
	const GeometryType t = g.getGeomType();
	const RA3CpShape c = { t, g.getMaxHeightAbovePosition(), g.getMajorRadius(), t == GEOMETRY_BOX ? g.getMinorRadius() : g.getMajorRadius(),
		0.0f, 0.0f, 0.0f };
	out.push_back( c );
}

Real ra3CpTop( const RA3CpShape &s )
{
	return s.type == GEOMETRY_SPHERE ? s.z + s.major : s.z + s.height;
}

void ra3CpCentre( const RA3CpShape &s, Real share, Coord3D &p )
{
	p.x = s.x;
	p.y = s.y;
	p.z = s.type == GEOMETRY_SPHERE ? s.z : s.z + share * s.height;
}

Bool ra3CpInside( const RA3CpShape &s, const Coord3D &p )
{
	const Real e = 0.001f;
	const Real dx = p.x - s.x, dy = p.y - s.y;
	if ( s.type == GEOMETRY_SPHERE )
	{
		const Real dz = p.z - s.z;
		return dx * dx + dy * dy + dz * dz <= s.major * s.major + e;
	}
	if ( p.z < s.z - e || p.z > s.z + s.height + e )
		return FALSE;
	if ( s.type == GEOMETRY_BOX )
		return fabs( dx ) <= s.major + e && fabs( dy ) <= s.minor + e;
	return dx * dx + dy * dy <= s.major * s.major + e;
}

/// where the segment a -> b first goes into the shape (t in 0..1) and the face's outward normal; FALSE when it does not
/// go in (or starts inside)
Bool ra3CpEnter( const RA3CpShape &s, const Coord3D &a, const Coord3D &b, Real &tHit, Coord3D &n )
{
	if ( ra3CpInside( s, a ) )
		return FALSE;
	const Real dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
	n.zero();
	if ( s.type == GEOMETRY_BOX )
	{
		const Real lo[3] = { s.x - s.major, s.y - s.minor, s.z }, hi[3] = { s.x + s.major, s.y + s.minor, s.z + s.height };
		const Real o[3] = { a.x, a.y, a.z }, d[3] = { dx, dy, dz };
		Real tEnter = 0.0f, tExit = 1.0f, sign = 0.0f;
		Int axis = -1;
		for ( Int k = 0; k < 3; ++k )
		{
			if ( fabs( d[k] ) < 1.0e-6f )
			{
				if ( o[k] < lo[k] || o[k] > hi[k] )
					return FALSE;
				continue;
			}
			Real t0 = ( lo[k] - o[k] ) / d[k], t1 = ( hi[k] - o[k] ) / d[k], sg = -1.0f;
			if ( t0 > t1 )
			{
				const Real tmp = t0;
				t0 = t1;
				t1 = tmp;
				sg = 1.0f;
			}
			if ( t0 > tEnter )
			{
				tEnter = t0;
				axis = k;
				sign = sg;
			}
			if ( t1 < tExit )
				tExit = t1;
			if ( tEnter > tExit )
				return FALSE;
		}
		if ( axis < 0 )
			return FALSE;
		tHit = tEnter;
		if ( axis == 0 ) n.x = sign; else if ( axis == 1 ) n.y = sign; else n.z = sign;
		return TRUE;
	}
	const Real ox = a.x - s.x, oy = a.y - s.y;
	if ( s.type == GEOMETRY_SPHERE )
	{
		const Real oz = a.z - s.z;
		const Real qa = dx * dx + dy * dy + dz * dz, qb = 2.0f * ( ox * dx + oy * dy + oz * dz );
		const Real qc = ox * ox + oy * oy + oz * oz - s.major * s.major, disc = qb * qb - 4.0f * qa * qc;
		if ( qa < 1.0e-9f || disc < 0.0f )
			return FALSE;
		const Real t = ( -qb - sqrtf( disc ) ) / ( 2.0f * qa );
		if ( t < 0.0f || t > 1.0f || s.major <= 0.0f )
			return FALSE;
		tHit = t;
		n.x = ( ox + t * dx ) / s.major;
		n.y = ( oy + t * dy ) / s.major;
		n.z = ( oz + t * dz ) / s.major;
		return TRUE;
	}
	// a cylinder: its side, then its two ends
	Real best = 2.0f;
	const Real qa = dx * dx + dy * dy;
	if ( qa > 1.0e-9f && s.major > 0.0f )
	{
		const Real qb = 2.0f * ( ox * dx + oy * dy ), qc = ox * ox + oy * oy - s.major * s.major, disc = qb * qb - 4.0f * qa * qc;
		if ( disc >= 0.0f )
		{
			const Real t = ( -qb - sqrtf( disc ) ) / ( 2.0f * qa );
			const Real z = a.z + t * dz;
			if ( t >= 0.0f && t <= 1.0f && z >= s.z && z <= s.z + s.height )
			{
				best = t;
				n.x = ( ox + t * dx ) / s.major;
				n.y = ( oy + t * dy ) / s.major;
				n.z = 0.0f;
			}
		}
	}
	if ( fabs( dz ) > 1.0e-6f )
	{
		const Real zc = dz > 0.0f ? s.z : s.z + s.height;
		const Real t = ( zc - a.z ) / dz;
		const Real px = ox + t * dx, py = oy + t * dy;
		if ( t >= 0.0f && t <= 1.0f && t < best && px * px + py * py <= s.major * s.major )
		{
			best = t;
			n.x = 0.0f;
			n.y = 0.0f;
			n.z = dz > 0.0f ? -1.0f : 1.0f;
		}
	}
	if ( best > 1.0f )
		return FALSE;
	tHit = best;
	return TRUE;
}

/// the ray from a to p against all the shapes: the nearest face hit -> p = 1 inside it; FALSE when none
Bool ra3CpRay( const std::vector<RA3CpShape> &shapes, const Coord3D &a, Coord3D &p )
{
	Real best = 2.0f;
	Coord3D bn;
	bn.zero();
	for ( size_t i = 0; i < shapes.size(); ++i )
	{
		Real t;
		Coord3D n;
		if ( ra3CpEnter( shapes[i], a, p, t, n ) && t < best )
		{
			best = t;
			bn = n;
		}
	}
	if ( best > 1.0f )
		return FALSE;
	Coord3D hit;
	hit.x = a.x + best * ( p.x - a.x ) - bn.x;
	hit.y = a.y + best * ( p.y - a.y ) - bn.y;
	hit.z = a.z + best * ( p.z - a.z ) - bn.z;
	p = hit;
	return TRUE;
}

void ra3CpToLocal( const Object *victim, const Coord3D &w, Coord3D &l )
{
	const Coord3D *pos = victim->getPosition();
	const Real angle = victim->getOrientation();
	const Real c = Cos( angle ), sn = Sin( angle );
	const Real dx = w.x - pos->x, dy = w.y - pos->y;
	l.x = dx * c + dy * sn;
	l.y = -dx * sn + dy * c;
	l.z = w.z - pos->z;
}
}

void ra3ContactLocalToWorld( const Object *victim, const Coord3D &local, Coord3D &world )
{
	const Coord3D *pos = victim->getPosition();
	const Real angle = victim->getOrientation();
	const Real c = Cos( angle ), sn = Sin( angle );
	world.x = pos->x + local.x * c - local.y * sn;
	world.y = pos->y + local.x * sn + local.y * c;
	world.z = pos->z + local.z;
}

Bool ra3PickContactPoint( const Coord3D *from, const Object *victim, const RA3WeaponTemplate *weapon, Bool projectileIgnores,
	Coord3D &local, Bool &fixed )
{
	if ( victim == nullptr || !ra3V4AimOn() )
		return FALSE;
	if ( GGC_LOGIC_ENV("GGC_RA3_CONTACT_POINT_OLD") && GGC_LOGIC_ENV("GGC_RA3_CONTACT_POINT_OLD")[0] == '1' )
		return FALSE;
	if ( ( weapon != nullptr && weapon->isRA3IgnoresContactPoints() ) || projectileIgnores )
		return FALSE;
	const std::vector<Coord3D> &points = RA3GeometryInfo::of(victim->getTemplate()).getContactPoints();
	fixed = victim->isKindOf( KINDOF_STRUCTURE ) || victim->isKindOf( KINDOF_IMMOBILE );
	// OpenCNC (rules 4, E275 12-18, TARGET_BONE: WC16-2, 747810 -> 725D90, E1 + E2) when target is a structure or immobile and the
	// weapon specifies PreferredTargetBone (AlliedBaseDefenseAdvancedPrismLink = FX_WeaponA), look up the public bone first; if found,
	// use it directly and skip the 0..12345678 random draw. GGC_RA3_TARGET_BONE_OLD=1: draw as before
	if ( fixed && weapon != nullptr && weapon->getRA3PreferredTargetBone().isNotEmpty() && RA3WeaponTemplate::ra3TargetBoneOn() )
	{
		Coord3D boneWorld;
		if ( victim->getSingleLogicalBonePosition( weapon->getRA3PreferredTargetBone().str(), &boneWorld, nullptr ) )
		{
			ra3CpToLocal( victim, boneWorld, local );
			return TRUE;
		}
	}
	const char *reacquireGeomOld = GGC_LOGIC_ENV("GGC_RA3_REACQUIRE_GEOM_CP_OLD");
	const Bool allowVehicleGeom = !(reacquireGeomOld != nullptr && reacquireGeomOld[0] == '1') && victim->isKindOf( KINDOF_VEHICLE );
	if ( !fixed && points.empty() && !allowVehicleGeom )
		return FALSE;
	std::vector<RA3CpShape> shapes;
	ra3CpShapes( victim, shapes );
	if ( points.empty() && shapes.empty() )
		return FALSE;
	const Int n = (Int)points.size();
	const Int r = GameLogicRandomValue( 0, 12345678 );
	Coord3D p;
	p.zero();
	if ( n == 1 )
		p = points[0];
	else if ( n >= 2 )
	{
		const Int i = r % ( n - 1 );
		const Real t = (Real)( ( r >> 8 ) & 255 ) / 255.0f;
		p.x = t * points[i].x + ( 1.0f - t ) * points[i + 1].x;
		p.y = t * points[i].y + ( 1.0f - t ) * points[i + 1].y;
		p.z = t * points[i].z + ( 1.0f - t ) * points[i + 1].z;
	}
	else if ( allowVehicleGeom && !shapes.empty() )
	{
		// Retail 0x00747810 -> 0x00717190: ContactPointGeneration="VEHICLE" generates spread points within geometry volume
		const RA3CpShape &sh = shapes[(size_t)(r % (Int)shapes.size())];
		const Real ux = ( (Real)( ( r >> 3 ) & 255 ) / 127.5f ) - 1.0f;
		const Real uy = ( (Real)( ( r >> 11 ) & 255 ) / 127.5f ) - 1.0f;
		const Real uz = 0.25f + 0.60f * ( (Real)( ( r >> 17 ) & 63 ) / 63.0f );
		const Real rx = sh.major > 0.0f ? sh.major * 0.6f : 5.0f;
		const Real ry = ( sh.type == GEOMETRY_BOX && sh.minor > 0.0f ) ? sh.minor * 0.6f : rx;
		p.x = sh.x + ux * rx;
		p.y = sh.y + uy * ry;
		p.z = sh.z + uz * ( sh.height > 0.0f ? sh.height : rx );
	}
	Real top = 0.0f;
	for ( size_t i = 0; i < shapes.size(); ++i )
		if ( ra3CpTop( shapes[i] ) > top )
			top = ra3CpTop( shapes[i] );
	if ( p.z < 0.1f * top )
		p.z = 0.1f * top;
	if ( p.z > top )
		p.z = top;
	Bool inside = FALSE;
	for ( size_t i = 0; i < shapes.size() && !inside; ++i )
		inside = ra3CpInside( shapes[i], p );
	if ( !inside && !shapes.empty() )
		ra3CpCentre( shapes[0], 0.5f, p );
	if ( from != nullptr && !shapes.empty() && !( victim->isKindOf( KINDOF_INFANTRY ) && n == 1 ) )
	{
		Coord3D a;
		ra3CpToLocal( victim, *from, a );
		if ( !ra3CpRay( shapes, a, p ) )
		{
			Coord3D q;
			ra3CpCentre( shapes[GameLogicRandomValue( 0, (Int)shapes.size() - 1 )], 1.0f / 3.0f, q );
			if ( ra3CpRay( shapes, a, q ) )
				p = q;
			else
				p.zero();
		}
	}
	local = p;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3WeaponTemplate::fireWeaponTemplate
(
	const Object *sourceObj,
	WeaponSlotType wslot,
	Int specificBarrelToUse,
	Object *victimObj,
	const Coord3D* victimPos,
	const WeaponBonus& bonus,
	Bool isProjectileDetonation,
	Bool ignoreRanges,
	Weapon *firingWeapon,
	ObjectID* projectileID,
	Bool inflictDamage
) const
{

	//-extraLogging
	#if defined(RTS_DEBUG)
		AsciiString targetStr;
		if( TheGlobalData->m_extraLogging )
		{
			if( victimObj )
				targetStr.format( "%s", victimObj->getTemplate()->getName().str() );
			else if( victimPos )
				targetStr.format( "%d,%d,%d", victimPos->x, victimPos->y, victimPos->z );
			else
				targetStr.format( "SELF." );

			DEBUG_LOG( ("%d - WeaponTemplate::fireWeaponTemplate() begin - %s attacking %s",
				TheGameLogic->getFrame(), sourceObj->getTemplate()->getName().str(), targetStr.str() ) );
		}
	#endif
	//end -extraLogging

	//CRCDEBUG_LOG(("WeaponTemplate::fireWeaponTemplate() from %s", DescribeObject(sourceObj).str()));
	DEBUG_ASSERTCRASH(specificBarrelToUse >= 0, ("specificBarrelToUse should no longer be -1"));

	if (sourceObj == nullptr || (victimObj == nullptr && victimPos == nullptr))
	{
		//-extraLogging
		#if defined(RTS_DEBUG)
			if( TheGlobalData->m_extraLogging )
				DEBUG_LOG( ("FAIL 1 (sourceObj %d == nullptr || (victimObj %d == nullptr && victimPos %d == nullptr)", sourceObj != 0, victimObj != 0, victimPos != 0) );
		#endif
		//end -extraLogging

		return 0;
	}

	DEBUG_ASSERTCRASH((m_primaryDamage > 0)  ||  (victimObj == nullptr), ("You can't really shoot a zero damage weapon at an Object.") );

	ObjectID sourceID = sourceObj->getID();
	const Coord3D* sourcePos = sourceObj->getPosition();

	Real distSqr;
	ObjectID victimID;
	TBridgeAttackInfo info;
	Coord3D victimPosStorage;
	if (victimObj)
	{
		DEBUG_ASSERTLOG(sourceObj != victimObj, ("*** firing weapon at self -- is this really what you want?"));
		victimPos = victimObj->getPosition();
		victimID = victimObj->getID();

		Coord3D sneakyOffset;
		const AIUpdateInterface* ai = victimObj->getAI();
		if (ai != nullptr && ai->getSneakyTargetingOffset(&sneakyOffset))
		{
			victimPosStorage = *victimPos;
			victimPosStorage.x += sneakyOffset.x;
			victimPosStorage.y += sneakyOffset.y;
			victimPosStorage.z += sneakyOffset.z;

			victimPos = &victimPosStorage;
			// for a sneaky offset, we always target a position rather than an object
			victimObj = nullptr;
			victimID = INVALID_ID;
			distSqr = ThePartitionManager->getDistanceSquared(sourceObj, victimPos, ATTACK_RANGE_CALC_TYPE);
		}
		else
		{
			if (victimObj->isKindOf(KINDOF_BRIDGE))
			{
				// Bridges are kind of oddball - they have 2 target points at either end.
				TheTerrainLogic->getBridgeAttackPoints(victimObj, &info);
				distSqr = ThePartitionManager->getDistanceSquared( sourceObj, &info.attackPoint1, ATTACK_RANGE_CALC_TYPE );
				victimPos = &info.attackPoint1;
 				Real distSqr2 = ThePartitionManager->getDistanceSquared( sourceObj, &info.attackPoint2, ATTACK_RANGE_CALC_TYPE );
				if (distSqr > distSqr2)
				{
					// Try the other one.
					distSqr = distSqr2;
					victimPos = &info.attackPoint2;
				}
			}
			else
			{
				distSqr = ThePartitionManager->getDistanceSquared(sourceObj, victimObj, ATTACK_RANGE_CALC_TYPE);
			}
		}
	}
	else
	{
		victimID = INVALID_ID;
		distSqr = ThePartitionManager->getDistanceSquared(sourceObj, victimPos, ATTACK_RANGE_CALC_TYPE);
	}

//	DEBUG_LOG(("WeaponTemplate::fireWeaponTemplate: firing weapon %s (source=%s, victim=%s)",
//		m_name.str(),sourceObj->getTemplate()->getName().str(),victimObj?victimObj->getTemplate()->getName().str():"null"));

	// OpenCNC (rules 4, E251 12-14, SHOT_NORANGE) GGC_RA3_SHOT_NORANGE_LOG=1: a shot the HEAD's test below would have made empty (prints only)
	static const Bool ra3NoRangeLog = getenv("GGC_RA3_SHOT_NORANGE_LOG") != nullptr && getenv("GGC_RA3_SHOT_NORANGE_LOG")[0] == '1';
	if (ignoreRanges && ra3NoRangeLog && RA3Weapon::ra3ShotNoRangeOn())
	{
		const Real ra3Max = getAttackRange(bonus), ra3Min = getMinimumAttackRange();
		if ((!isLeechRangeWeapon() && distSqr > sqr(ra3Max)) || (distSqr < sqr(ra3Min) && !isProjectileDetonation))
			fprintf(stderr, "[shotnorange] f%u %u %s %s: at %u %s, %.3f off, range %.3f / min %.3f%s: fired\n", TheGameLogic->getFrame(),
				(unsigned)sourceObj->getID(), sourceObj->getTemplate()->getName().str(), m_name.str(), victimObj ? (unsigned)victimObj->getID() : 0u,
				victimObj ? victimObj->getTemplate()->getName().str() : "a point", sqrtf(distSqr), ra3Max, ra3Min, isProjectileDetonation ? " (detonation)" : "");
	}
	//Only perform this check if the weapon isn't a leech range weapon (which can have unlimited range!)
	if( !ignoreRanges && !isLeechRangeWeapon() )
	{
		Real attackRangeSqr = sqr(getAttackRange(bonus));
		if (distSqr > attackRangeSqr)
		{
			//DEBUG_ASSERTCRASH(distSqr < 5*5 || distSqr < attackRangeSqr*1.2f, ("*** victim is out of range (%f vs %f) of this weapon -- why did we attempt to fire?",sqrtf(distSqr),sqrtf(attackRangeSqr)));

			//-extraLogging
			#if defined(RTS_DEBUG)
				if( TheGlobalData->m_extraLogging )
					DEBUG_LOG( ("FAIL 2 (distSqr %.2f > attackRangeSqr %.2f)", distSqr, attackRangeSqr ) );
			#endif
			//end -extraLogging

			return 0;
		}
	}

	if (!ignoreRanges)
	{
		Real minAttackRangeSqr = sqr(getMinimumAttackRange());
#ifdef RATIONALIZE_ATTACK_RANGE
		if (distSqr < minAttackRangeSqr && !isProjectileDetonation)
#else
		if (distSqr < minAttackRangeSqr-0.5f && !isProjectileDetonation)
#endif
		{
			DEBUG_ASSERTCRASH(distSqr > minAttackRangeSqr*0.8f, ("*** victim is closer than min attack range (%f vs %f) of this weapon -- why did we attempt to fire?",sqrtf(distSqr),sqrtf(minAttackRangeSqr)));

			//-extraLogging
			#if defined(RTS_DEBUG)
				if( TheGlobalData->m_extraLogging )
					DEBUG_LOG( ("FAIL 3 (distSqr %.2f< minAttackRangeSqr %.2f - 0.5f && !isProjectileDetonation %d)", distSqr, minAttackRangeSqr, isProjectileDetonation ) );
			#endif
			//end -extraLogging

			return 0;
		}
	}

	// (75BD90) its nuggets as it fires: what it fires at hears of it now, the beam of a weapon with a projectile
	if (!isProjectileDetonation)
		RA3WeaponEffectNugget::fireAll(this, m_nuggets, sourceObj, victimObj, victimPos, bonus);
	const char *hitLifeOldEnv = GGC_LOGIC_ENV("GGC_RA3_HIT_PARTICLE_LIFE_OLD");
	const Bool ra3HitLifeNew = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(hitLifeOldEnv != nullptr && hitLifeOldEnv[0] == '1');
	auto resolveWeaponFX = [&](VeterancyLevel v) -> const FXList *
	{
		const FXList *outFx = isProjectileDetonation ? getProjectileDetonateFX(v) : getFireFX(v);
		// Warheads imported at depth==0 store their detonation FX in FireFX without an EFF_FX entry in m_effects.
		if (!outFx && isProjectileDetonation && ra3HitLifeNew)
		{
			const FXList *fireFx = getFireFX(v);
			if (fireFx)
			{
				if (m_ra3ImpactFX == nullptr)
					outFx = fireFx;
			}
		}
		return outFx;
	};
	auto resolveRA3WeaponFX = [&]() -> const SageFXList *
	{
		if (!m_ra3FireFX)
			return nullptr;
		if (!isProjectileDetonation)
			return m_ra3FireFX;
		if (ra3HitLifeNew)
		{
			if (m_ra3ImpactFX == nullptr)
				return m_ra3FireFX;
		}
		return nullptr;
	};
	// call this even if FXList is null, because this also handles stuff like Gun Barrel Recoil
	if (sourceObj && sourceObj->getDrawable())
	{
		Coord3D targetPos;
		if( victimObj )
		{
			victimObj->getGeometryInfo().getCenterPosition( *victimObj->getPosition(), targetPos );
		}
		else
		{
			targetPos.set( *victimPos );
		}
		Real reAngle = getWeaponRecoilAmount();
		Real reDir = reAngle != 0.0f ? (DETMATH_atan2(victimPos->y - sourcePos->y, victimPos->x - sourcePos->x)) : 0.0f;
		VeterancyLevel v = sourceObj->getVeterancyLevel();
		const FXList* fx = resolveWeaponFX(v);
		const SageFXList* ra3Fx = resolveRA3WeaponFX();

		if ( TheGameLogic->getFrame() < firingWeapon->getSuspendFXFrame() )
		{
			fx = nullptr;
			ra3Fx = nullptr;
		}

		Bool handled;

		// TheSuperHackers @todo: Remove hardcoded KINDOF_MINE check and apply PlayFXWhenStealthed = Yes to the mine weapons instead.

		if (!sourceObj->isLogicallyVisible() &&									// if user watching cannot see us
			!sourceObj->isKindOf(KINDOF_MINE) &&								// and not a mine (which always do the FX, even if hidden)...
			!isPlayFXWhenStealthed() &&											// and not a weapon marked to playwhenstealthed
			!m_ra3UpdateBarrelConditions										// Uprising 0x786C90 +320: always update barrel model conditions
			)
		{
			handled = TRUE;		// then let's just pretend like we did the fx by returning true
		}
		else
		{
			if (m_ra3UpdateBarrelConditions)
			{
				const char *rauCompatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
				const char *rauWpnOld = GGC_LOGIC_ENV("GGC_RAU_WEAPON_MISC_OLD");
				if (!(rauCompatOld && rauCompatOld[0] == '1') && !(rauWpnOld && rauWpnOld[0] == '1'))
				{
					ModelConditionFlags clearBarrels, setBarrel;
					for (Int bi = 0; bi < 5; ++bi)
						clearBarrels.set((ModelConditionFlagType)(MODELCONDITION_WEAPONBARREL_01 + bi));
					const Int bIdx = specificBarrelToUse >= 0 ? (specificBarrelToUse % 5) : 0;
					setBarrel.set((ModelConditionFlagType)(MODELCONDITION_WEAPONBARREL_01 + bIdx));
					sourceObj->getDrawable()->clearAndSetModelConditionFlags(clearBarrels, setBarrel);
				}
			}
			handled = RA3DrawableExtension::handleWeaponFireFX(sourceObj->getDrawable(), wslot,
																															specificBarrelToUse,
																															fx,
																															getWeaponSpeed(),
																															reAngle,
																															reDir,
																															&targetPos,
																															getPrimaryDamageRadius(bonus),
																															ra3Fx
																															);
		}

		if (handled == false && (fx != nullptr || ra3Fx != nullptr))
		{
			// bah. just play it at the drawable's pos.
			//DEBUG_LOG(("*** WeaponFireFX not fully handled by the client"));
			const Coord3D* where = isContactWeapon() ? &targetPos : sourceObj->getDrawable()->getPosition();
			if (ra3Fx != nullptr)
				SageFXList::doFXPos(ra3Fx, where, sourceObj->getDrawable()->getTransformMatrix(), getWeaponSpeed(), &targetPos, getPrimaryDamageRadius(bonus));
			else
				FXList::doFXPos(fx, where, sourceObj->getDrawable()->getTransformMatrix(), getWeaponSpeed(), &targetPos, getPrimaryDamageRadius(bonus));
		}
	}
	else if (ra3HitLifeNew)
	{
		// Retail RA3 1.12 WeaponTemplate::fireWeaponTemplate (0x00786C90): logic-only OCL dummy spawners (no Drawable) and
		// world-position temp weapons still play their FireFX at sourcePos / targetPos.
		VeterancyLevel v = sourceObj ? sourceObj->getVeterancyLevel() : LEVEL_REGULAR;
		const FXList *fx = resolveWeaponFX(v);
		const SageFXList *ra3Fx = resolveRA3WeaponFX();
		if (firingWeapon && TheGameLogic->getFrame() < firingWeapon->getSuspendFXFrame())
		{
			fx = nullptr;
			ra3Fx = nullptr;
		}
		if (fx != nullptr || ra3Fx != nullptr)
		{
			Coord3D targetPos;
			if (victimObj)
				victimObj->getGeometryInfo().getCenterPosition(*victimObj->getPosition(), targetPos);
			else
				targetPos.set(*victimPos);
			const Coord3D *where = isContactWeapon() ? &targetPos : sourcePos;
			if (ra3Fx != nullptr)
				SageFXList::doFXPos(ra3Fx, where, sourceObj ? sourceObj->getTransformMatrix() : nullptr, getWeaponSpeed(), &targetPos, getPrimaryDamageRadius(bonus));
			else
				FXList::doFXPos(fx, where, sourceObj ? sourceObj->getTransformMatrix() : nullptr, getWeaponSpeed(), &targetPos, getPrimaryDamageRadius(bonus));
		}
	}

	// Now do the FireOCL if there is one
	if( sourceObj )
	{
		VeterancyLevel v = sourceObj->getVeterancyLevel();
		const ObjectCreationList *oclToUse = isProjectileDetonation ? getProjectileDetonationOCL(v) : getFireOCL(v);
		if( oclToUse )
			ObjectCreationList::create( oclToUse, sourceObj, nullptr );
	}

	Coord3D projectileDestination = *victimPos; //Need to copy this, as we have a pointer to their actual position
	Real scatterRadius = 0.0f;
	// OpenCNC: Red Alert 3's scatter radius against some objects (ScatterRadiusVsType) instead of ScatterRadius
	Real baseScatterRadius = m_scatterRadius;
	if( victimObj )
	{
		for( size_t i = 0; i < m_scatterVsType.size(); ++i )
		{
			if( m_scatterVsType[i].second && m_scatterVsType[i].second->matches(victimObj, sourceObj) )
			{
				baseScatterRadius = m_scatterVsType[i].first;
				break;
			}
		}
	}
	// OpenCNC (Red Alert 3, IDA round 15, 15.1.2-3: 6F9460 / 6F9550 / 747810): no scatter against infantry in the air; a
	// scatter is a miss at once (no roll for the hit chance); otherwise HitPercentage below 1 rolls once, a miss landing
	// at the target's middle (the angle drawn all the same). A miss is a place: an immediate weapon's damage there, not
	// on the object (unless centred on the shooter); a projectile sent there. (CanBeDodged with a body's DodgePercent:
	// none in the data.) GGC_RA3_MISS_OLD=1: none of it (Generals': the object still hit, the scatter all round)
	const Bool ra3Miss = TheGlobalData->m_ra3Only && !ra3MissOld();
	Bool ra3Missed = FALSE;
	if( ra3Miss && victimObj )
	{
		if( victimObj->isKindOf( KINDOF_INFANTRY ) && victimObj->isAirborneTarget() )
			baseScatterRadius = 0.0f;
		if( baseScatterRadius <= 0.0f && m_ra3HitPercentage < 1.0f && GameLogicRandomValueReal( 0.0f, 1.0f ) > m_ra3HitPercentage )
			ra3Missed = TRUE;
	}
	if( baseScatterRadius > 0.0f || ra3Missed || (m_infantryInaccuracyDist > 0.0f && victimObj && victimObj->isKindOf( KINDOF_INFANTRY )) )
	{
		// This weapon scatters, so clear the victimObj, as we are no longer shooting it directly,
		// and find a random point within the radius to shoot at as victimPos
		scatterRadius = baseScatterRadius;

		// if it's an object, aim at the center, not the ground part (srj)
		PathfindLayerEnum targetLayer = LAYER_GROUND;
		if( victimObj )
		{
			if( victimObj->isKindOf( KINDOF_STRUCTURE ) )
			{
				victimObj->getGeometryInfo().getCenterPosition(*victimObj->getPosition(), projectileDestination);
			}
			if( m_infantryInaccuracyDist > 0.0f && victimObj->isKindOf( KINDOF_INFANTRY ) )
			{
				//If we are firing a weapon that is considered inaccurate against infantry, then add it to
				//the scatter radius!
				scatterRadius += m_infantryInaccuracyDist;
			}
			targetLayer = victimObj->getLayer();
		}

		//victimObj = nullptr; // his position is already in victimPos, if he existed

		Coord3D firingOffset;
		firingOffset.zero();
		if( ra3Miss )
		{
			// (IDA round 15, 15.1.5) on the shooter's side of an object; a miss at radius 0: the target's middle
			ra3Missed = TRUE;
			if( scatterRadius <= 0.0f && victimObj )
				victimObj->getGeometryInfo().getCenterPosition( *victimObj->getPosition(), projectileDestination );
			scatterRadius = ra3MissOffset( scatterRadius, sourcePos, victimPos, victimObj != nullptr, firingOffset.x, firingOffset.y );
			// (GGC_RA3_MISS_LOG=1: each miss, and how far round from the way to the shooter it fell)
			static const Bool missLog = getenv("GGC_RA3_MISS_LOG") && getenv("GGC_RA3_MISS_LOG")[0] == '1';
			if( missLog )
			{
				Real off = 0.0f;
				if( scatterRadius > 0.0f && victimObj )
				{
					off = (DETMATH_atan2( firingOffset.y, firingOffset.x ) - DETMATH_atan2( sourcePos->y - victimPos->y, sourcePos->x - victimPos->x )) * 180.0f / PI;
					while( off > 180.0f ) off -= 360.0f;
					while( off < -180.0f ) off += 360.0f;
				}
				fprintf( stderr, "[ra3miss] f%u %s %s at %s: %.1f out, %.0f deg from the way to the shooter%s\n", TheGameLogic->getFrame(),
					m_name.str(), sourceObj ? sourceObj->getTemplate()->getName().str() : "-", victimObj ? victimObj->getTemplate()->getName().str() : "a place",
					scatterRadius, off, getProjectileTemplate() == nullptr ? " (immediate: damage there)" : "" );
			}
		}
		else
		{
		//Randomize the scatter radius (sometimes it can be more accurate than others)
		scatterRadius = GameLogicRandomValueReal( 0, scatterRadius );
		Real scatterAngleRadian = GameLogicRandomValueReal( 0, 2*PI );

		firingOffset.x = scatterRadius * Cos( scatterAngleRadian );
		firingOffset.y = scatterRadius * Sin( scatterAngleRadian );
		}

		projectileDestination.x += firingOffset.x;
		projectileDestination.y += firingOffset.y;
		// (a miss at radius 0 stays at the target's middle)
		if( !ra3Missed || scatterRadius > 0.0f )
		{

		//What's suddenly become crucially important is to FIRE at the ground at this location!!!
		//If we aim for the center point of our target and miss, the shot will go much farther than
		//we expect!
		// srj sez: we should actually fire at the layer the victim is on, if possible, in case it is on a bridge...
		projectileDestination.z = TheTerrainLogic->getLayerHeight( projectileDestination.x, projectileDestination.y, targetLayer );
		// OpenCNC (Red Alert 3, R5.13): over the sea, at its surface (where what floats is, and where a shell goes off:
		// Object::getHeightAboveTerrain); at the sea floor the shell would hit the water halfway and never reach a ship
		Real waterZ;
		if( TheGlobalData->m_ra3Only && targetLayer == LAYER_GROUND &&
		    TheTerrainLogic->isUnderwater( projectileDestination.x, projectileDestination.y, &waterZ ) && waterZ > projectileDestination.z )
			projectileDestination.z = waterZ;
		}
	}

	if (getProjectileTemplate() == nullptr || isProjectileDetonation)
	{
		// see if we need to be called back at a later point to deal the damage.
		Coord3D v;
		v.x = victimPos->x - sourcePos->x;
		v.y = victimPos->y - sourcePos->y;
		v.z = victimPos->z - sourcePos->z;
		// don't round the result; we WANT a fractional-frame-delay in this case.
		Real delayInFrames = (v.length() / getWeaponSpeed());
		// OpenCNC (rules 4, E248 12-13, BITE_SPLIT) a split flight's landing (RA3SelfProjectileUpdate::detonate): its warheads now, as the
		// original's ProjectileNugget warhead where its projectile goes off (t50a e-2: F+3, our landing frame)
		if (RA3BezierProjectileUpdate::ra3LandsNow())
			delayInFrames = 0.0f;

		ObjectID damageID = getDamageDealtAtSelfPosition() ? INVALID_ID : victimID;

		const Coord3D* damagePos = getDamageDealtAtSelfPosition() ? sourcePos : victimPos;
		// (IDA round 15, 15.1.5: 747810 / 75A5D0) Red Alert 3: a miss is a place, the damage there and not on the object
		// (centred on the shooter as ever)
		if( ra3Missed && !getDamageDealtAtSelfPosition() )
		{
			damageID = INVALID_ID;
			damagePos = &projectileDestination;
		}
		if (delayInFrames < 1.0f)
		{
			// go ahead and do it now
			//DEBUG_LOG(("WeaponTemplate::fireWeaponTemplate: firing weapon immediately!"));
			if( inflictDamage )
			{
				// (test9) Red Alert 3: centred on the shooter, the object fired at is still the one always reached (a
				// Peacekeeper force-firing at its own: the original hurts it and throws it down). GGC_RA3_SELFPOS_TARGET_OLD=1:
				// only RadiusDamageAffects, as before
				const Bool selfPosOld = GGC_LOGIC_ENV("GGC_RA3_SELFPOS_TARGET_OLD") && GGC_LOGIC_ENV("GGC_RA3_SELFPOS_TARGET_OLD")[0] == '1';
				// (IDA round 15, 15.6.3: 713950 / 6F9410) the original has no "the one fired at" rule: a forced attack
				// lets RadiusDamageAffects' relationships through for everything it reaches (the shooter itself still
				// only with SELF; the filters, the arc as ever). GGC_RA3_FORCED_RADIUS_OLD=1: the one fired at only, as
				// after test9
				const Bool forcedOld = GGC_LOGIC_ENV("GGC_RA3_FORCED_RADIUS_OLD") && GGC_LOGIC_ENV("GGC_RA3_FORCED_RADIUS_OLD")[0] == '1';
				const Bool ra3 = TheGlobalData->m_ra3Only;
				const ObjectID intendedID = getDamageDealtAtSelfPosition() && ra3 && !selfPosOld && (forcedOld || selfPosOld) ? victimID : INVALID_ID;
				const Bool forced = (ra3 && !selfPosOld && !forcedOld && sourceObj && sourceObj->getAI() &&
					sourceObj->getAI()->getAIStateType() == AI_FORCE_ATTACK_OBJECT) ||
					RA3WeaponSet::ra3IsSourceForceAttacking(sourceObj);
				// OpenCNC (rules 4, E48 11-27, M-31; R39-01 (a), E1 + t22g-2 E3: the Peacekeepers' shotgun hits on a building at
				// the building's position, the weapon's target) centred on the shooter, its damage has no victim: the object it
				// was fired at kept for where it lands on a building's pieces (RA3BuildingDestruction; data only)
				RA3BuildingDestruction::AimScope aim(this, sourceID, getDamageDealtAtSelfPosition() ? victimID : INVALID_ID);
				dealDamageInternal(sourceID, damageID, damagePos, bonus, isProjectileDetonation, intendedID, forced);
			}

			//-extraLogging
			#if defined(RTS_DEBUG)
				if( TheGlobalData->m_extraLogging )
					DEBUG_LOG( ("EARLY 4 (delayed damage applied now)") );
			#endif
			//end -extraLogging


			return TheGameLogic->getFrame();
		}
		else
		{
			UnsignedInt when = 0;
			if( TheRA3WeaponStore && inflictDamage )
			{
				UnsignedInt delayInWholeFrames = REAL_TO_INT_CEIL(delayInFrames);
				when = TheGameLogic->getFrame() + delayInWholeFrames;
				//DEBUG_LOG(("WeaponTemplate::fireWeaponTemplate: firing weapon in %d frames (= %d)!", delayInWholeFrames,when));
				TheRA3WeaponStore->setDelayedDamage(this, damagePos, when, sourceID, damageID, bonus);
			}

			//-extraLogging
			#if defined(RTS_DEBUG)
				if( TheGlobalData->m_extraLogging )
					DEBUG_LOG( ("EARLY 5 (delaying damage applied until frame %d)", when ) );
			#endif
			//end -extraLogging


			return when;
		}
	}
	else	// must be a projectile
	{
		Player *owningPlayer = sourceObj->getControllingPlayer(); //Need to know so missiles don't collide with firer
		// OpenCNC (rules 4, E204 12-08, 8f-1: VET_PROJECTILE) a veteran shooter's own projectile (ra3VetProjectile; the normal one as before)
		Object *projectile = TheThingFactory->newObject( ra3VetProjectile( sourceObj, 0, getProjectileTemplate() ), owningPlayer->getDefaultTeam() );
		projectile->setProducer(sourceObj);

		//If the player has battle plans (America Strategy Center), then apply those bonuses
		//to this object if applicable. Internally it validates certain kinds of objects.
		//When projectiles are created, weapon bonuses such as damage may get applied.
		if( owningPlayer->getNumBattlePlansActive() > 0 )
		{
			owningPlayer->applyBattlePlanBonusesForObject( projectile );
		}


		//Store the project ID in the object as the last projectile fired!
		if (projectileID)
			*projectileID = projectile->getID();

		// Notify special power tracking
		SpecialPowerCompletionDie *die = sourceObj->findSpecialPowerCompletionDie();
		if (die)
		{
			die->notifyScriptEngine();
			die = projectile->findSpecialPowerCompletionDie();
			if (die)
			{
				die->setCreator(INVALID_ID);
			}
		}
		else
		{
			die = projectile->findSpecialPowerCompletionDie();
			if (die)
			{
				die->setCreator(sourceObj->getID());
			}
		}

		ProjectileUpdateInterface* pui = nullptr;
		for (BehaviorModule** u = projectile->getBehaviorModules(); *u; ++u)
		{
			if ((pui = (*u)->getProjectileUpdateInterface()) != nullptr)
				break;
		}
		if (!m_ra3Projectiles.empty())
		{
			// OpenCNC (Red Alert 3, R5.10): several, each at its place
			launchRA3Projectiles( sourceObj, projectile, &projectileDestination, victimPos, wslot, specificBarrelToUse, victimObj );
		}
		else if (pui)
		{
			VeterancyLevel v = sourceObj->getVeterancyLevel();
			if( scatterRadius > 0.0f || ra3Missed )
			{
				//With a scatter radius, don't follow the victim (overriding the intent).
				// (OpenCNC, IDA round 15: a Red Alert 3 miss at radius 0 too: to the target's middle as it was)
				pui->projectileLaunchAtObjectOrPosition( nullptr, &projectileDestination, sourceObj, wslot, specificBarrelToUse, this, m_projectileExhausts[v] );
			}
			else
			{
				pui->projectileLaunchAtObjectOrPosition(victimObj, &projectileDestination, sourceObj, wslot, specificBarrelToUse, this, m_projectileExhausts[v]);
			}
			// OpenCNC (R11.2 (8)): what it was fired at, for its warheads with HitStoredTarget (RA3ProjectileEnd), whatever
			// its scatter
			pui->setStoredTarget(victimObj ? victimObj->getID() : INVALID_ID);
			// (rules 4, round 24 D 24.10 (d), E1: only the original's request at an object carries its victim, +28) fired
			// at an object and not scattered: its end may count the stored target as a direct hit (splashSpares)
			// OpenCNC (rules 4, E269 12-16, the fifth cycle's no. 5: BRIDGE_PART_VICTIM; R52A-4, 75A7B2-75A7D9, E2: a scattered or missed
			// request drops its victim, but not a bridge's part; the original's oddity, r52_result_A 17 no. 2: kept) fired at a bridge's
			// part: direct whatever its scatter. GGC_RA3_BRIDGE_PART_VICTIM_OLD=1: as before
			pui->setDirectShot(victimObj != nullptr && (!(scatterRadius > 0.0f || ra3Missed) || RA3ProjectileEnd::ra3BridgePartDirect(victimObj)));
		}
		else
		{
			//DEBUG_CRASH(("Projectiles should implement ProjectileUpdateInterface!"));
			// actually, this is ok, for things like Firestorm.... (srj)
			projectile->setPosition(&projectileDestination);
		}

		//If we're launching a missile at a unit with valid countermeasures, then communicate it
		if( projectile->isKindOf( KINDOF_SMALL_MISSILE ) && victimObj && victimObj->hasCountermeasures() )
		{
			const AIUpdateInterface *ai = victimObj->getAI();
			//Only allow jets not currently supersonic to launch countermeasures
			if( ai && ai->getCurLocomotorSetType() != LOCOMOTORSET_SUPERSONIC )
			{
				//This function will determine now whether or not the fired projectile will be diverted to
				//an available decoy flare.
				victimObj->reportMissileForCountermeasures( projectile );
			}

		}
		//-extraLogging
		#if defined(RTS_DEBUG)
			if( TheGlobalData->m_extraLogging )
				DEBUG_LOG( ("DONE") );
		#endif
		//end -extraLogging

		return 0;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponTemplate::dealDamageInternal(ObjectID sourceID, ObjectID victimID, const Coord3D *pos, const WeaponBonus& bonus, Bool isProjectileDetonation,
	ObjectID intendedID, Bool forced) const
{
	if (sourceID == 0)	// must have a source
		return;

	if (victimID == 0 && pos == nullptr)	// must have some sort of destination
		return;

	// what the weapon does where it hits: its nuggets or its Effect blocks, else its standard damage
	if (m_ra3NuggetsGiven)
	{
		RA3WeaponHitContext at;
		at.weapon = this;
		at.sourceID = sourceID;
		at.primaryVictimID = victimID;
		at.intendedVictimID = intendedID;
		at.isForcedAttack = forced;
		at.impactPos = pos;
		at.bonus = &bonus;
		at.isProjectileDetonation = isProjectileDetonation;
		applyNuggets(at);
		return;
	}
	WeaponHit hit;
	hit.weapon = this;
	hit.sourceID = sourceID;
	hit.victimID = victimID;
	hit.intendedID = intendedID;
	hit.forced = forced;
	hit.pos = pos;
	hit.bonus = &bonus;
	hit.isProjectileDetonation = isProjectileDetonation;
	hit.depth = 0;
	applyEffects(hit);
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponTemplate::dealStandardDamage(ObjectID sourceID, ObjectID victimID, const Coord3D *pos, const WeaponBonus& bonus, Bool isProjectileDetonation) const
{
	Object *source = TheGameLogic->findObjectByID(sourceID);	// might be null...

//DEBUG_LOG(("WeaponTemplate::dealDamageInternal: dealing damage %s at frame %d",m_name.str(),TheGameLogic->getFrame()));

	// if there's a specific victim, use it's pos (overriding the value passed in)
	Object *primaryVictim = victimID ? TheGameLogic->findObjectByID(victimID) : nullptr;	// might be null...
	if (primaryVictim)
	{
		pos = primaryVictim->getPosition();
	}

	DamageType damageType = getDamageType();
	DeathType deathType = getDeathType();
	ObjectStatusTypes damageStatusType = getDamageStatusType();
	if (getProjectileTemplate() == nullptr || isProjectileDetonation)
	{
		SimpleObjectIterator *iter;
		Object *curVictim;
		Real curVictimDistSqr;

		Real primaryRadius = getPrimaryDamageRadius(bonus);
		Real secondaryRadius = getSecondaryDamageRadius(bonus);
		Real primaryDamage = getPrimaryDamage(bonus);
		Real secondaryDamage = getSecondaryDamage(bonus);
		Int affects = getAffectsMask();

		DEBUG_ASSERTCRASH(secondaryRadius >= primaryRadius || secondaryRadius == 0.0f, ("secondary radius should be >= primary radius (or zero)"));

		Real primaryRadiusSqr = sqr(primaryRadius);
		Real radius = max(primaryRadius, secondaryRadius);
		if (radius > 0.0f)
		{
			iter = ThePartitionManager->iterateObjectsInRange(pos, radius, DAMAGE_RANGE_CALC_TYPE);
			curVictim = iter->firstWithNumeric(&curVictimDistSqr);
		}
		else
		{
			//DEBUG_ASSERTCRASH(primaryVictim != nullptr, ("weapons without radii should always pass in specific victims"));
			// check against victimID rather than primaryVictim, since we may have targeted a legitimate victim
			// that got killed before the damage was dealt... (srj)
			//DEBUG_ASSERTCRASH(victimID != 0, ("weapons without radii should always pass in specific victims"));
			iter = nullptr;
			curVictim = primaryVictim;
			curVictimDistSqr = 0.0f;

			if( affects & WEAPON_KILLS_SELF )
			{
				DamageInfo damageInfo;
				damageInfo.in.m_damageType = damageType;
				damageInfo.in.m_deathType = deathType;
				damageInfo.in.m_sourceID = sourceID;
				damageInfo.in.m_sourcePlayerMask = 0;
				damageInfo.in.m_damageStatusType = damageStatusType;
				damageInfo.in.m_amount = HUGE_DAMAGE_AMOUNT;
				source->attemptDamage( &damageInfo );
				return;
			}
		}
		MemoryPoolObjectHolder hold(iter);

		for (; curVictim != nullptr; curVictim = iter ? iter->nextWithNumeric(&curVictimDistSqr) : nullptr)
		{
			const char *riftColOld = GGC_LOGIC_ENV("GGC_RA3_CHRONO_RIFT_PHASE_COLLIDE_OLD");
			if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			    !(riftColOld != nullptr && riftColOld[0] == '1') && RA3WeaponStatuses::isOn(curVictim, "NOT_IN_WORLD"))
				continue;
			Bool killSelf = false;
			// OpenCNC (Red Alert 3, bridges, commit 4b; test15's C2): a Red Alert 3 bridge's part is hurt only as the shot's
			// target, not by another's blast (RA3BridgeBuilderBehavior::splashSpares; Generals: never)
			if (RA3BridgeBuilderBehavior::splashSpares(curVictim, victimID, INVALID_ID, damageType == DAMAGE_HEALING))
				continue;
			if (source != nullptr)
			{
				// anytime something is designated as the "primary victim" (ie, the direct target
				// of the weapon), we ignore all the "affects" flags.
				if (curVictim != primaryVictim)
				{

					if( (affects & WEAPON_KILLS_SELF) && source == curVictim )
					{
						killSelf = true;
					}
					else
					{

						// should object ever be allowed to damage themselves? methinks not...
						// exception: a few weapons allow this (eg, for suicide bombers).
						if( (affects & WEAPON_AFFECTS_SELF) == 0 )
						{
							// Remember that source is a missile for some units, and they don't want to injure them'selves' either
							if( source == curVictim || source->getProducerID() == curVictim->getID() )
							{
								//DEBUG_LOG(("skipping damage done to SELF..."));
								continue;
							}
						}

						if( affects & WEAPON_DOESNT_AFFECT_SIMILAR )
						{
							//This means we probably are affecting allies, but don't want to kill nearby members that are the same type as us.
							//A good example are a group of terrorists blowing themselves up. We don't want to cause a domino effect that kills
							//all of them.
							if( source->getTemplate()->isEquivalentTo(curVictim->getTemplate()) && source->getRelationship( curVictim ) == ALLIES )
							{
								continue;
							}
						}

						if ((affects & WEAPON_DOESNT_AFFECT_AIRBORNE) != 0 && curVictim->isSignificantlyAboveTerrain())
						{
							continue;
						}

						/*
							The idea here is: if its our ally(/enemies), AND it's not the direct target, AND the weapon doesn't
							do radius-damage to allies(/enemies)... skip it.
						*/
						Relationship r = curVictim->getRelationship(source);
						Int requiredMask;
						if (r == ALLIES)
							requiredMask = WEAPON_AFFECTS_ALLIES;
						else if (r == ENEMIES)
							requiredMask = WEAPON_AFFECTS_ENEMIES;
						else /* r == NEUTRAL */
							requiredMask = WEAPON_AFFECTS_NEUTRALS;

						if( !(affects & requiredMask) )
						{
							//Skip if we aren't affected by this weapon.
							continue;
						}
					}
				}
			}

			DamageInfo damageInfo;
			damageInfo.in.m_damageType = damageType;
			damageInfo.in.m_deathType = deathType;
			damageInfo.in.m_sourceID = sourceID;
			damageInfo.in.m_sourcePlayerMask = 0;
			damageInfo.in.m_damageStatusType = damageStatusType;

			Coord3D damageDirection;
			damageDirection.zero();
			if( curVictim && source )
			{
				damageDirection.set( *curVictim->getPosition() );
				damageDirection.sub( *source->getPosition() );
			}

			Real allowedAngle = getRadiusDamageAngle();
			if( allowedAngle < PI )
			{
				if( curVictim == nullptr  ||  source == nullptr )
					continue; // We are directional damage, but can't figure out our direction.  Just bail.

				// People can only be hit in a cone oriented as the firer is oriented
				Vector3 sourceVector = source->getTransformMatrix()->Get_X_Vector();
				Vector3 damageVector(damageDirection.x, damageDirection.y, damageDirection.z);
				sourceVector.Normalize();
				damageVector.Normalize();

				// These are now normalized, so the dot productis actually the Cos of the angle they form
				// A smaller Cos would mean a more obtuse angle
				if( Vector3::Dot_Product(sourceVector, damageVector) < Cos(allowedAngle) )
					continue;// Too far to the side, can't hurt them.
			}

			// Grab the vector between the source object causing the damage and the victim in order that we can
			// simulate a shockwave pushing objects around
			damageInfo.in.m_shockWaveAmount = m_shockWaveAmount;
			if (damageInfo.in.m_shockWaveAmount > 0.0f)
			{
				// Calculate the vector of the shockwave
				Coord3D shockWaveVector = damageDirection;

				// Guard against zero vector. Make vector straight up if that is the case
				if (fabs(shockWaveVector.x) < WWMATH_EPSILON &&
						fabs(shockWaveVector.y) < WWMATH_EPSILON &&
						fabs(shockWaveVector.z) < WWMATH_EPSILON)
				{
					shockWaveVector.z = 1.0f;
				}

				// Populate the damage information with the shockwave information
				damageInfo.in.m_shockWaveVector = shockWaveVector;
				damageInfo.in.m_shockWaveRadius = m_shockWaveRadius;
				damageInfo.in.m_shockWaveTaperOff = m_shockWaveTaperOff;
			}

      if (source && source->getControllingPlayer()) {
				damageInfo.in.m_sourcePlayerMask = source->getControllingPlayer()->getPlayerMask();
			}
			// note, don't bother with damage multipliers here...
			// that's handled internally by the attemptDamage() method.
			damageInfo.in.m_amount = (curVictimDistSqr <= primaryRadiusSqr) ? primaryDamage : secondaryDamage;

			if( killSelf )
			{
				//Deal enough damage to kill yourself. I thought about getting the current health and applying
				//enough unresistable damage to die... however it's possible that we have different types of
				//deaths based on damage type and/or the possibility to resist certain damage types and
				//surviving -- so instead, I'm blindly inflicting a very high value of the intended damage type.
				damageInfo.in.m_amount = HUGE_DAMAGE_AMOUNT;
				//BodyModuleInterface* body = curVictim->getBodyModule();
				//if( body )
				//{
				//	Real curVictimHealth = curVictim->getBodyModule()->getHealth();
				//	damageInfo.in.m_amount = __max( damageInfo.in.m_amount, curVictimHealth );
				//}
			}

			// if the damage-dealer is a projectile, designate the damage as done by its launcher, not the projectile.
			// this is much more useful for the AI...
			if (source && source->isKindOf(KINDOF_PROJECTILE))
			{
				for (BehaviorModule** u = source->getBehaviorModules(); *u; ++u)
				{
					ProjectileUpdateInterface* pui = (*u)->getProjectileUpdateInterface();
					if (pui != nullptr)
					{
						damageInfo.in.m_sourceID = pui->projectileGetLauncherID();
						break;
					}
				}
			}

			RA3DamageWeaponScope weaponScope(this);
			curVictim->attemptDamage(&damageInfo);
			//DEBUG_ASSERTLOG(damageInfo.out.m_noEffect, ("WeaponTemplate::dealDamageInternal: dealt to %s %08lx: attempted %f, actual %f (%f)",
			//	curVictim->getTemplate()->getName().str(),curVictim,
			//	damageInfo.in.m_amount, damageInfo.out.m_actualDamageDealt, damageInfo.out.m_actualDamageClipped));
		}
	}
	else
	{
		DEBUG_CRASH(("projectile weapons should never get dealDamage called directly"));
	}
}

//-------------------------------------------------------------------------------------------------
RA3WeaponTemplateStore::~RA3WeaponTemplateStore()
{
	m_delayed.clear();
	RA3WeaponEffectNugget::deleteAll();
	WeaponSet::setCreator(nullptr);
	TheRA3WeaponStore = nullptr;
}

/// (E222, TW1) the next temporary weapon made is StrafeAreaUpdate's state weapon (WeaponStore::RA3StateWeaponScope); (R50-28 (1)) an
/// ability's (WeaponStore::RA3AbilityWeaponScope)
static Bool s_ra3StateWeaponNext = FALSE;
static Bool s_ra3AbilityWeaponNext = FALSE;

RA3WeaponTemplateStore::RA3StateWeaponScope::RA3StateWeaponScope()
{
	s_ra3StateWeaponNext = TRUE;
}

RA3WeaponTemplateStore::RA3StateWeaponScope::~RA3StateWeaponScope()
{
	s_ra3StateWeaponNext = FALSE;
}

RA3WeaponTemplateStore::RA3AbilityWeaponScope::RA3AbilityWeaponScope()
{
	s_ra3AbilityWeaponNext = TRUE;
}

RA3WeaponTemplateStore::RA3AbilityWeaponScope::~RA3AbilityWeaponScope()
{
	s_ra3AbilityWeaponNext = FALSE;
}

/// (E222, TW1) a weapon createAndFireTempWeapon / createAndForceFireTempWeapon makes: temporary, unless the scope says it is
/// StrafeAreaUpdate's (that one only: a weapon its shot makes is temporary again); an ability's when its scope says so (that one only)
static void ra3MarkTempWeapon( Weapon *anyW, const Object *source )
{
	RA3Weapon *w = RA3Weapon::of(anyW);
	if (w == nullptr)
		return;
	if (s_ra3StateWeaponNext)
	{
		s_ra3StateWeaponNext = FALSE;
		if (ra3TempDrawsLog() && source != nullptr)
			fprintf(stderr, "[tempdraw] f%u %u %s %s: a state weapon (StrafeAreaUpdate's): its draws as before\n", TheGameLogic->getFrame(),
				(unsigned)source->getID(), source->getTemplate()->getName().str(), w->getName().str());
		return;
	}
	w->ra3SetTemp();
	if (s_ra3AbilityWeaponNext)
	{
		s_ra3AbilityWeaponNext = FALSE;
		w->ra3SetAbility();
	}
}
//-------------------------------------------------------------------------------------------------
void RA3WeaponTemplateStore::handleProjectileDetonation(const WeaponTemplate* wt, const Object *source, const Coord3D* pos, WeaponBonusConditionFlags extraBonusFlags, Bool inflictDamage )
{
	Weapon* w = allocateNewWeapon(wt, PRIMARY_WEAPON);
	if (RA3Weapon *ra3W = RA3Weapon::of(w))
		ra3W->ra3SetTemp();	// OpenCNC (rules 4, E222 12-12, 10'-b TW1) a temporary weapon (Weapon::ra3TempDrawsOn)
	w->loadAmmoNow(source);
	w->fireProjectileDetonationWeapon( source, pos, extraBonusFlags, inflictDamage );
	deleteInstance(w);
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponTemplateStore::createAndFireTempWeapon(const WeaponTemplate* wt, const Object *source, const Coord3D* pos)
{
	if (wt == nullptr)
		return;
	Weapon* w = allocateNewWeapon(wt, PRIMARY_WEAPON);
	ra3MarkTempWeapon(w, source);	// OpenCNC (rules 4, E222 12-12, 10'-b TW1 / R50-28) temporary, unless StrafeAreaUpdate's; an ability's
	w->loadAmmoNow(source);
	w->fireWeapon(source, pos);
	deleteInstance(w);
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponTemplateStore::createAndFireTempWeapon(const WeaponTemplate* wt, const Object *source, Object *target)
{
	//CRCDEBUG_LOG(("WeaponStore::createAndFireTempWeapon() for %s", DescribeObject(source)));
	if (wt == nullptr)
		return;
	Weapon* w = allocateNewWeapon(wt, PRIMARY_WEAPON);
	ra3MarkTempWeapon(w, source);	// OpenCNC (rules 4, E222 12-12, 10'-b TW1 / R50-28) temporary, unless StrafeAreaUpdate's; an ability's
	w->loadAmmoNow(source);
	w->fireWeapon(source, target);
	deleteInstance(w);
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponTemplateStore::createAndForceFireTempWeapon(const WeaponTemplate* wt, const Object *source, Object *target)
{
	if (wt == nullptr)
		return;
	Weapon* w = allocateNewWeapon(wt, PRIMARY_WEAPON);
	ra3MarkTempWeapon(w, source);	// OpenCNC (rules 4, E222 12-12, 10'-b TW1 / R50-28) temporary, unless StrafeAreaUpdate's; an ability's
	w->loadAmmoNow(source);
	w->forceFireWeaponAt(source, target);
	deleteInstance(w);
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponTemplateStore::createAndForceFireTempWeapon(const WeaponTemplate* wt, const Object *source, const Coord3D* pos)
{
	if (wt == nullptr)
		return;
	Weapon* w = allocateNewWeapon(wt, PRIMARY_WEAPON);
	ra3MarkTempWeapon(w, source);
	w->loadAmmoNow(source);
	w->forceFireWeapon(source, pos);
	deleteInstance(w);
}

//-------------------------------------------------------------------------------------------------
/** a delayed damage due: a nugget's own, or the weapon's (never as a projectile's detonation) */
/*static*/ void RA3WeaponTemplateStore::ra3DealDelayed(const DelayedDamage &d)
{
	auto deal = [&d]()
	{
		if (d.m_ra3Nugget == nullptr)
		{
			if (const RA3WeaponTemplate *own = RA3WeaponTemplate::cast(d.m_delayedWeapon))
				own->dealDamageInternal(d.m_delaySourceID, d.m_delayIntendedVictimID, &d.m_delayDamagePos, d.m_bonus, FALSE, INVALID_ID, d.m_ra3Forced);
			else
				dealDamageNow(d.m_delayedWeapon, d.m_delaySourceID, d.m_delayIntendedVictimID, &d.m_delayDamagePos, d.m_bonus);
			return;
		}
		RA3WeaponHitContext hit;
		hit.weapon = RA3WeaponTemplate::cast(d.m_delayedWeapon);
		hit.sourceID = d.m_delaySourceID;
		hit.primaryVictimID = d.m_delayIntendedVictimID;
		hit.isForcedAttack = d.m_ra3Forced;
		hit.impactPos = &d.m_delayDamagePos;
		hit.bonus = &d.m_bonus;
		d.m_ra3Nugget->deliver(hit, d.m_ra3HasFixed ? &d.m_ra3Fixed : nullptr);
	};
	if (d.m_ra3End)
	{
		RA3ProjectileEnd end(d.m_ra3StoredTarget, &d.m_ra3EndAt, d.m_ra3Direct);
		deal();
	}
	else
		deal();
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponTemplateStore::update()
{
	for (std::list<DelayedDamage>::iterator ddi = m_delayed.begin(); ddi != m_delayed.end(); )
	{
		UnsignedInt curFrame = TheGameLogic->getFrame();
		// OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD_PHASE) delivered at F+T+1's segment 1 (ra3DeliverRecords), not here
		if (curFrame >= ddi->m_delayDamageFrame && !ddi->m_ra3Record)
		{
			ra3DealDelayed(*ddi);
			ddi = m_delayed.erase(ddi);
		}
		else
		{
			++ddi;
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E222 12-12, the 10' leftovers 10'-b: DELAY_RECORD, E205-DDI) see Weapon.h */
//-------------------------------------------------------------------------------------------------
void RA3WeaponTemplateStore::ra3MarkLastRecord()
{
	if (m_delayed.empty())
		return;
	m_delayed.back().m_ra3Record = TRUE;
	m_delayed.back().m_ra3HitFrame = TheGameLogic->getFrame();
}

void RA3WeaponTemplateStore::ra3DeliverRecords( UnsignedInt now )
{
	for (std::list<DelayedDamage>::iterator ddi = m_delayed.begin(); ddi != m_delayed.end(); )
	{
		// 78E360: counted down from the next frame's segment 1, below 0 -> delivered: T frames after the hit at F+T+1 (t50e LD: 1.0 -> F+2)
		if (!ddi->m_ra3Record || now <= ddi->m_delayDamageFrame)
		{
			++ddi;
			continue;
		}
		if (RA3WeaponVictims::ra3DelayRecordLog())
		{
			fprintf(stderr, "[delayrec] f%u deliver %s: hit at f%u, due f%u + 1 (F+T+1, segment 1), %u victims fixed\n", now,
				ddi->m_delayedWeapon != nullptr ? ddi->m_delayedWeapon->getName().str() : "-", ddi->m_ra3HitFrame, ddi->m_delayDamageFrame,
				(unsigned)ddi->m_ra3Fixed.size());
			for (const RA3FixedVictim &v : ddi->m_ra3Fixed)
				if (v.id != INVALID_ID)
					fprintf(stderr, "[delayrec]   victim %u: rec %d amount %.2f\n", (unsigned)v.id, (int)v.rec, v.amount);
		}
		ra3DealDelayed(*ddi);
		ddi = m_delayed.erase(ddi);
	}
}

/*static*/ Bool RA3WeaponTemplateStore::ra3DdiSaveOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_DDI_SAVE_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/*static*/ Int RA3WeaponTemplateStore::ra3GameLogicVersion( Xfer *xfer, Int base )
{
	if (xfer->getXferMode() == XFER_SAVE)
		return ra3DdiSaveOn() ? 12 : base;
	if (xfer->getXferMode() == XFER_LOAD)
		return TheGlobalData->m_ra3Only ? 12 : base;	// (a version 12 save read back whatever the switch is now; 10 / 11 as before)
	return base;
}

/// (E222, DDI) GGC_RA3_DDI_SAVE_LOG=1: [ddisave] lines (prints only)
static Bool ra3DdiSaveLog()
{
	static const Bool on = getenv("GGC_RA3_DDI_SAVE_LOG") != nullptr && getenv("GGC_RA3_DDI_SAVE_LOG")[0] == '1';
	return on;
}

void RA3WeaponTemplateStore::ra3XferDelayed( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	UnsignedInt count = (UnsignedInt)m_delayed.size();
	xfer->xferUnsignedInt( &count );
	// one record: its weapon by name (the store's), where, when, who, the bonus, the projectile's end (R11.2 (8)), the victims fixed at the
	// hit (8f-2 DELAY_VICTIMS: the nugget as its index in the delayed weapon's nuggets, -1 none) and what the hit fixed of each (DELAY_RECORD)
	auto one = [xfer, loading, this]( DelayedDamage &d )
	{
		AsciiString name = d.m_delayedWeapon != nullptr ? d.m_delayedWeapon->getName() : AsciiString::TheEmptyString;
		xfer->xferAsciiString( &name );
		if (loading)
		{
			d.m_delayedWeapon = name.isEmpty() ? nullptr : findWeaponTemplate( name );
			if (d.m_delayedWeapon == nullptr)
				throw INI_INVALID_DATA;
		}
		xfer->xferCoord3D( &d.m_delayDamagePos );
		xfer->xferUnsignedInt( &d.m_delayDamageFrame );
		xfer->xferObjectID( &d.m_delaySourceID );
		xfer->xferObjectID( &d.m_delayIntendedVictimID );
		for (Int f = 0; f < WeaponBonus::FIELD_COUNT; ++f)
		{
			Real v = d.m_bonus.getField( (WeaponBonus::Field)f );
			xfer->xferReal( &v );
			d.m_bonus.setField( (WeaponBonus::Field)f, v );
		}
		xfer->xferBool( &d.m_ra3End );
		xfer->xferObjectID( &d.m_ra3StoredTarget );
		xfer->xferCoord3D( &d.m_ra3EndAt );
		xfer->xferBool( &d.m_ra3Direct );
		xfer->xferBool( &d.m_ra3HasFixed );
		xfer->xferBool( &d.m_ra3Record );
		xfer->xferUnsignedInt( &d.m_ra3HitFrame );
		UnsignedInt n = (UnsignedInt)d.m_ra3Fixed.size();
		xfer->xferUnsignedInt( &n );
		if (loading)
			d.m_ra3Fixed.resize( n );
		static const std::vector<const RA3WeaponEffectNugget*> none;
		const std::vector<const RA3WeaponEffectNugget*> &nuggets = RA3WeaponTemplate::cast(d.m_delayedWeapon) != nullptr ? RA3WeaponTemplate::of(d.m_delayedWeapon).m_nuggets : none;
		auto xferNugget = [&](const void *nugget) -> const RA3WeaponEffectNugget *
		{
			Int e = -1;
			for (size_t j = 0; !loading && j < nuggets.size(); ++j)
				if ((const void *)nuggets[j] == nugget)
					e = (Int)j;
			xfer->xferInt( &e );
			return e >= 0 && (size_t)e < nuggets.size() ? nuggets[(size_t)e] : nullptr;
		};
		d.m_ra3Nugget = xferNugget( d.m_ra3Nugget );
		for (UnsignedInt k = 0; k < n; ++k)
		{
			RA3FixedVictim &v = d.m_ra3Fixed[k];
			v.effect = xferNugget( v.effect );
			xfer->xferObjectID( &v.id );
			xfer->xferReal( &v.dist );
			xfer->xferCoord3D( &v.at );
			xfer->xferBool( &v.hasAt );
			xfer->xferInt( &v.rec );
			xfer->xferReal( &v.amount );
			xfer->xferCoord3D( &v.vel );
			xfer->xferReal( &v.wayX );
			xfer->xferReal( &v.wayY );
			xfer->xferBool( &v.ballistic );
		}
	};
	if (loading)
	{
		for (UnsignedInt k = 0; k < count; ++k)
		{
			DelayedDamage d{};
			one( d );
			m_delayed.push_back( d );
		}
	}
	else
	{
		for (DelayedDamage &d : m_delayed)
			one( d );
	}
	if (ra3DdiSaveLog())
	{
		fprintf(stderr, "[ddisave] f%u %s %u delayed damage records\n", TheGameLogic->getFrame(), loading ? "read" : "wrote", count);
		for (const DelayedDamage &d : m_delayed)
			fprintf(stderr, "[ddisave]   %s at %u from %u (%u victims fixed%s)\n", d.m_delayedWeapon ? d.m_delayedWeapon->getName().str() : "-",
				d.m_delayDamageFrame, (unsigned)d.m_delaySourceID, (unsigned)d.m_ra3Fixed.size(), d.m_ra3Record ? ", whole" : "");
	}
}

namespace
{
/// (E222, DDI; TEST-ONLY) an Xfer into / out of a byte buffer (ra3SaveRoundTrip): strings as XferSave / XferLoad write them
class RA3MemXfer : public Xfer
{
public:
	RA3MemXfer( std::vector<UnsignedByte> &buf, XferMode mode ) : m_buf( buf ), m_at( 0 ) { m_xferMode = mode; }
	virtual void open( AsciiString ) override {}
	virtual void close() override {}
	virtual Int beginBlock() override { return 0; }
	virtual void endBlock() override {}
	virtual void skip( Int ) override {}
	virtual void xferSnapshot( Snapshot * ) override {}
	virtual void xferAsciiString( AsciiString *s ) override
	{
		if (m_xferMode == XFER_SAVE && s->getLength() > 255)
			throw XFER_STRING_ERROR;
		UnsignedByte len = (UnsignedByte)(m_xferMode == XFER_SAVE ? s->getLength() : 0);
		xferUnsignedByte( &len );
		char text[256];
		if (m_xferMode == XFER_SAVE)
			xferImplementation( (void *)s->str(), len );
		else
		{
			xferImplementation( text, len );
			text[len] = 0;
			s->set( text );
		}
	}
	Bool atEnd() const { return m_at == m_buf.size(); }
protected:
	virtual void xferImplementation( void *data, Int n ) override
	{
		if (n <= 0)
			return;
		if (m_xferMode == XFER_SAVE)
		{
			const UnsignedByte *p = (const UnsignedByte *)data;
			m_buf.insert( m_buf.end(), p, p + n );
			return;
		}
		if (m_at + (size_t)n > m_buf.size())
			throw XFER_READ_ERROR;
		std::memcpy( data, &m_buf[m_at], (size_t)n );
		m_at += (size_t)n;
	}
	std::vector<UnsignedByte> &m_buf;
	size_t m_at;
};
} // namespace

Bool RA3WeaponTemplateStore::ra3SaveRoundTrip( Int &before, Int &after )
{
	std::vector<UnsignedByte> a, b;
	before = (Int)m_delayed.size();
	{
		RA3MemXfer s( a, XFER_SAVE );
		ra3XferDelayed( &s );
	}
	m_delayed.clear();
	Bool whole = TRUE;
	try
	{
		RA3MemXfer l( a, XFER_LOAD );
		ra3XferDelayed( &l );
		whole = l.atEnd();
	}
	catch (...)
	{
		whole = FALSE;
	}
	after = (Int)m_delayed.size();
	{
		RA3MemXfer s( b, XFER_SAVE );
		ra3XferDelayed( &s );
	}
	if (ra3DdiSaveLog())
		fprintf(stderr, "[ddisave] f%u round trip: %d written (%u bytes), %d read back, %s\n", TheGameLogic->getFrame(), before,
			(unsigned)a.size(), after, whole && a == b ? "the same" : "NOT the same");
	return whole && a == b;
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponTemplateStore::setDelayedDamage(const WeaponTemplate *weapon, const Coord3D* pos, UnsignedInt whichFrame, ObjectID sourceID, ObjectID victimID, const WeaponBonus& bonus)
{
	DelayedDamage wi;
	wi.m_delayedWeapon = weapon;
	wi.m_delayDamagePos = *pos;
	wi.m_delayDamageFrame = whichFrame;
	wi.m_delaySourceID = sourceID;
	wi.m_delayIntendedVictimID = victimID;
	wi.m_bonus = bonus;
	// (R11.2 (8)) at a projectile's end: kept for when it lands
	const RA3ProjectileEnd *end = RA3ProjectileEnd::current();
	wi.m_ra3End = end != nullptr;
	wi.m_ra3StoredTarget = end ? end->m_storedTarget : INVALID_ID;
	wi.m_ra3EndAt = end && end->m_at ? *end->m_at : *pos;
	wi.m_ra3Direct = end ? end->m_direct : FALSE;
	wi.m_ra3Forced = RA3WeaponSet::ra3IsSourceForceAttacking(TheGameLogic ? TheGameLogic->findObjectByID(sourceID) : nullptr);
	m_delayed.push_back(wi);
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponTemplateStore::bindFromSageBinary(const Sage::BinaryWeaponItem &item)
{
	const AsciiString name(item.name.c_str());
	RA3WeaponTemplate *weapon = const_cast<RA3WeaponTemplate *>(RA3WeaponTemplate::cast(findWeaponTemplatePrivate(TheNameKeyGenerator->nameToKey(name))));
	if (!weapon)
		weapon = newRA3WeaponTemplate(name);
	if (!weapon)
		return;

	weapon->m_primaryDamage = SageBinaryBinder::iniQuantizeNum(item.primaryDamage);
	weapon->m_primaryDamageRadius = SageBinaryBinder::iniQuantizeNum(item.primaryDamageRadius);
	if (item.attackRange > 0.0f)
		weapon->m_attackRange = SageBinaryBinder::iniQuantizeNum(item.attackRange);
	if (item.minimumAttackRange > 0.0f)
		weapon->m_minimumAttackRange = SageBinaryBinder::iniQuantizeNum(item.minimumAttackRange);
	if (item.hasAimDelta)
		weapon->m_aimDelta = SageBinaryBinder::degToRad(item.acceptableAimDeltaDeg);
	if (item.hasDamageAndDeathType)
	{
		if (!item.damageType.empty())
		{
			const Int bit = DamageTypeFlags::getSingleBitFromName(item.damageType.c_str());
			if (bit >= 0)
				weapon->m_damageType = (DamageType)bit;
		}
		if (!item.deathType.empty())
		{
			for (Int i = 0; TheDeathNames[i] != nullptr; ++i)
			{
				if (stricmp(item.deathType.c_str(), TheDeathNames[i]) == 0)
				{
					weapon->m_deathType = (DeathType)i;
					break;
				}
			}
		}
	}
	weapon->m_weaponSpeed = SageBinaryBinder::velocityToPerFrame(item.weaponSpeed);
	if (item.scaleWeaponSpeed)
	{
		weapon->m_isScaleWeaponSpeed = TRUE;
		weapon->m_minWeaponSpeed = SageBinaryBinder::velocityToPerFrame(item.minWeaponSpeed);
	}
	if (!item.projectileObject.empty())
	{
		weapon->m_projectileName.set(item.projectileObject.c_str());
		if (weapon->m_projectileName.isNone())
			weapon->m_projectileName.clear();
	}
	for (const Sage::BinaryWeaponItem::ProjectileEntry &pe : item.ra3Projectiles)
	{
		RA3WeaponTemplate::RA3Projectile p;
		p.m_name.set(pe.name.c_str());
		p.m_x = SageBinaryBinder::iniQuantizeNum(pe.x);
		p.m_y = SageBinaryBinder::iniQuantizeNum(pe.y);
		p.m_barrelOverride = pe.barrelOverride;
		weapon->m_ra3Projectiles.push_back(p);
	}
	for (const Sage::BinaryWeaponItem::VetProjectileEntry &vpe : item.ra3VetProjectiles)
	{
		RA3WeaponTemplate::RA3VetProjectile p;
		p.m_index = vpe.index;
		p.m_level = vpe.level;
		p.m_name.set(vpe.name.c_str());
		weapon->m_ra3VetProjectiles.push_back(p);
		ra3VetNames().push_back(p.m_name);
	}
	if (item.projectilesCollideNone)
		weapon->m_collideMask = 0;
	else
		weapon->m_ra3CollidesWith = item.ra3CollidesWith;
	weapon->m_affectsMask = (Int)(item.radiusDamageAffectsMask ? item.radiusDamageAffectsMask : 0x04u);
	if (item.hasAntiMask)
	{
		weapon->m_antiMask = (Int)item.antiMask;
		weapon->m_forbiddenAntiMask = (Int)item.forbiddenAntiMask;
	}

	if (!item.isSyntheticSubWeapon)
	{
		if (item.ra3MeleeWeapon)
			weapon->m_ra3MeleeWeapon = TRUE;
		if (item.ra3CanFireWhileMoving)
			weapon->m_ra3CanFireWhileMoving = TRUE;
		if (item.hasRA3ReAcquireDetail)
			weapon->m_ra3ReAcquire = item.ra3ReAcquireDetail;
		if (item.damageDealtAtSelfPosition)
			weapon->m_damageDealtAtSelfPosition = TRUE;
		if (item.ra3ProjectileSelf)
			weapon->m_ra3ProjectileSelf = TRUE;
		if (item.ra3ScaleRangeByAmmo)
			weapon->m_ra3ScaleRangeByAmmo = TRUE;
		if (item.ra3HitStoredTarget)
		{
			weapon->m_ra3HitStoredTarget = TRUE;
			if (!item.ra3HitStoredFilter.empty())
				weapon->m_ra3HitStoredFilter = WeaponEffect::createFilterFromSageString(item.ra3HitStoredFilter.c_str());
		}
		if (item.scatterRadius > 0.0f)
			weapon->m_scatterRadius = SageBinaryBinder::iniQuantizeNum(item.scatterRadius);
		if (item.ra3ScatterIndependently)
			weapon->m_ra3ScatterIndependently = TRUE;
		if (item.ra3FromUprising)
			weapon->m_ra3FromUprising = TRUE;
		if (item.ra3ScatterAlways)
			weapon->m_ra3ScatterAlways = TRUE;
		if (item.ra3ProjectileSelfUsesPathfinder)
			weapon->m_ra3ProjectileSelfUsesPathfinder = TRUE;
		if (item.ra3UpdateBarrelConditions)
			weapon->m_ra3UpdateBarrelConditions = TRUE;
		if (!item.ra3PreAttackWeapon.empty())
			weapon->m_ra3PreAttackWeaponName.set(item.ra3PreAttackWeapon.c_str());
		if (!item.ra3PreferredTargetBone.empty())
			weapon->m_ra3PreferredTargetBone.set(item.ra3PreferredTargetBone.c_str());
		for (const std::string &rs : item.ra3RequiredFiringStatuses)
			weapon->m_ra3RequiredFiringStatuses.push_back(AsciiString(rs.c_str()));
		for (const std::string &fs : item.ra3ForbiddenFiringStatuses)
			weapon->m_ra3ForbiddenFiringStatuses.push_back(AsciiString(fs.c_str()));
		if (item.ra3IgnoreTargetAsObstacle)
			weapon->m_ra3IgnoreTargetAsObstacle = TRUE;
		for (const std::string &im : item.ra3IncompatibleModifiers)
			weapon->m_ra3IncompatibleModifiers.push_back(AsciiString(im.c_str()));
		if (item.hasRA3HitPercentage)
			weapon->m_ra3HitPercentage = SageBinaryBinder::percentToReal(item.ra3HitPercentageFraction);
		if (item.ra3IgnoresContactPoints)
			weapon->m_ra3IgnoresContactPoints = TRUE;
		weapon->m_ra3PlayTargetDeadEva = item.ra3PlayTargetDeadEva ? TRUE : FALSE;
		for (const auto &sv : item.scatterRadiusVsType)
		{
			const Real r = SageBinaryBinder::iniQuantizeNum(sv.first);
			weapon->m_scatterVsType.push_back(std::make_pair(r, WeaponEffect::createFilterFromSageString(sv.second.c_str())));
		}
		if (item.ra3FiringDurationMs > 0)
			weapon->m_ra3FiringDuration = SageBinaryBinder::msToFramesDuration(item.ra3FiringDurationMs);
		weapon->m_minDelayBetweenShots = (Int)SageBinaryBinder::msToFramesDuration(item.delayBetweenShotsMinMs);
		weapon->m_maxDelayBetweenShots = (Int)SageBinaryBinder::msToFramesDuration(item.delayBetweenShotsMaxMs);
		if (item.clipSize > 0)
		{
			weapon->m_clipSize = item.clipSize;
			weapon->m_clipReloadTime = (Int)SageBinaryBinder::msToFramesDuration(item.clipReloadMinMs);
			weapon->m_clipReloadTimeMax = (Int)SageBinaryBinder::msToFramesDuration(item.clipReloadMaxMs);
			if (weapon->m_clipReloadTimeMax < weapon->m_clipReloadTime)
				weapon->m_clipReloadTimeMax = weapon->m_clipReloadTime;
			weapon->m_reloadType = (item.autoReloadsClip >= 0 && item.autoReloadsClip < WEAPON_RELOAD_COUNT)
				? (WeaponReloadType)item.autoReloadsClip
				: AUTO_RELOAD;
		}
		if (item.hasRA3Times)
		{
			for (Int i = 0; i < RA3WeaponTemplate::RA3_TIME_COUNT; ++i)
			{
				for (Int j = 0; j < 2; ++j)
					weapon->m_ra3Times[i][j] = item.ra3Times[i][j] > 0 ? (UnsignedInt)item.ra3Times[i][j] : 0u;
				if (weapon->m_ra3Times[i][1] < weapon->m_ra3Times[i][0])
					weapon->m_ra3Times[i][1] = weapon->m_ra3Times[i][0];
			}
			weapon->m_ra3TimesGiven = TRUE;
		}
		if (item.preAttackDelayMs > 0)
		{
			weapon->m_preAttackDelay = SageBinaryBinder::msToFramesDuration(item.preAttackDelayMs);
			weapon->m_prefireType = (item.preAttackType >= 0 && item.preAttackType < PREFIRE_COUNT)
				? (WeaponPrefireType)item.preAttackType
				: PREFIRE_PER_ATTACK;
			if (item.ra3PreAttackPer != 0)
				weapon->m_ra3PreAttackPer = item.ra3PreAttackPer;
		}
		if (!item.combinedAttackFilter.empty())
			weapon->m_combinedAttackFilter = WeaponEffect::createFilterFromSageString(item.combinedAttackFilter.c_str());
		if (item.ra3FinishAttackOnceStarted)
			weapon->m_ra3FinishAttack = TRUE;
		if (item.ra3AttackNeedsLineOfSight)
			weapon->m_ra3NeedsLineOfSight = TRUE;
		if (item.ra3LineOfSightFlag)
			weapon->m_ra3LineOfSightFlag = TRUE;
		if (item.ra3IgnoreWallRelationship)
			weapon->m_ra3IgnoreWallRelationship = TRUE;
		if (item.ra3HoldDuringReload)
			weapon->m_ra3HoldDuringReload = TRUE;
		if (item.ra3ForceEmptyEntireClip)
			weapon->m_ra3ForceEmptyClip = TRUE;
		if (item.ra3ReloadWhenAttackStops)
			weapon->m_ra3ReloadWhenStops = TRUE;
		if (item.ra3NotAttractedByMagnets)
			weapon->m_ra3NotAttracted = TRUE;
		if (item.ra3SyncAmmoOnActivate)
			weapon->m_ra3SyncAmmo = TRUE;
		if (item.ra3CapableOfFollowingWaypoints)
			weapon->m_ra3FollowsWaypoints = TRUE;
		if (item.ra3ChaseWeapon)
			weapon->m_ra3ChaseWeapon = TRUE;
		if (item.ra3InstantLoadClip)
			weapon->m_ra3InstantLoadClip = TRUE;
		if (item.ra3RangeBonusMinHeight != 0.0f)
			weapon->m_ra3RangeBonusMinHeight = SageBinaryBinder::iniQuantizeNum(item.ra3RangeBonusMinHeight);
		if (item.ra3RangeBonus != 0.0f)
			weapon->m_ra3RangeBonus = SageBinaryBinder::iniQuantizeNum(item.ra3RangeBonus);
		if (item.ra3RangeBonusPerFoot != 0.0f)
			weapon->m_ra3RangeBonusPerFoot = SageBinaryBinder::iniQuantizeNum(item.ra3RangeBonusPerFoot);
		if (item.ra3RestrictedHeightRange != 0.0f)
			weapon->m_ra3RestrictedHeightRange = SageBinaryBinder::iniQuantizeNum(item.ra3RestrictedHeightRange);
		if (item.ra3UseCenterForRangeCheck)
			weapon->m_ra3UseCenterForRange = TRUE;
		if (item.ra3ContactWeapon)
			weapon->m_ra3ContactWeapon = TRUE;
		weapon->m_ra3CheckStatusFlagsInRangeChecks = item.ra3CheckStatusFlagsInRangeChecks ? TRUE : FALSE;
		if (item.ra3HasAimDirection)
		{
			weapon->m_ra3HasAimDirection = TRUE;
			weapon->m_ra3AimDirection.x = SageBinaryBinder::iniQuantizeNum(item.ra3AimDirectionX);
			weapon->m_ra3AimDirection.y = SageBinaryBinder::iniQuantizeNum(item.ra3AimDirectionY);
			weapon->m_ra3AimDirection.z = SageBinaryBinder::iniQuantizeNum(item.ra3AimDirectionZ);
		}
		if (item.suspendFXDelayMs > 0)
			weapon->m_suspendFXDelay = SageBinaryBinder::msToFramesDuration(item.suspendFXDelayMs);

		auto bindAudio = [](const std::string &sndName, AudioEventRTS &ev)
		{
			if (sndName.empty())
				return;
			if (stricmp(sndName.c_str(), "NoSound") != 0)
				ev.setEventName(AsciiString(sndName.c_str()));
			if (TheAudio)
				TheAudio->getInfoForAudioEvent(&ev);
		};
		bindAudio(item.fireSound, weapon->m_fireSound);
		bindAudio(item.ra3FireSoundPerClip, weapon->m_ra3FireSoundPerClip);
		bindAudio(item.ra3FiringLoopSound, weapon->m_ra3FiringLoopSound);
		if (item.ra3FiringLoopSoundStopsOnReload)
			weapon->m_ra3FiringLoopSoundStopsOnReload = TRUE;
		if (!item.fireFX.empty())
		{
			weapon->m_ra3FireFX = TheSageFXListStore ? TheSageFXListStore->findFXList(item.fireFX.c_str()) : nullptr;
		}
		if (item.ra3NuggetsGiven)
			weapon->m_ra3NuggetsGiven = TRUE;
	}
	if (item.ra3RevealShroudOnFire)
		weapon->m_ra3RevealShroudOnFire = TRUE;
	weapon->m_ra3VirtualDamage = item.ra3VirtualDamage;

	for (const Sage::BinaryWeaponEffectSpec &es : item.effects)
		weapon->m_effects.push_back(WeaponEffect::createFromSageBinary(es));
	for (const Sage::BinaryRA3NuggetSpec &ns : item.ra3Nuggets)
		weapon->m_nuggets.push_back(RA3WeaponEffectNugget::create(ns));
	if (!item.ra3ImpactFX.empty())
		weapon->m_ra3ImpactFX = TheSageFXListStore ? TheSageFXListStore->findFXList(item.ra3ImpactFX.c_str()) : nullptr;
}

Bool RA3WeaponTemplate::ra3FireStatusOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_FIRE_STATUS_OLD");
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(old != nullptr && old[0] == '1');
}

Bool RA3WeaponTemplate::ra3TargetBoneOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TARGET_BONE_OLD");
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(old != nullptr && old[0] == '1');
}

Bool RA3WeaponTemplate::ra3TargetObstacleOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TARGET_OBSTACLE_OLD");
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(old != nullptr && old[0] == '1');
}

Bool RA3WeaponTemplate::ra3FiringStatusAllows( const Object *source ) const
{
	if (source == nullptr || !ra3FireStatusOn())
		return TRUE;
	for (size_t f = 0; f < m_ra3ForbiddenFiringStatuses.size(); ++f)
		if (RA3WeaponStatuses::isOnForWeaponSlot(source, m_ra3ForbiddenFiringStatuses[f].str()))
			return FALSE;
	for (size_t r = 0; r < m_ra3RequiredFiringStatuses.size(); ++r)
		if (!RA3WeaponStatuses::isOnForWeaponSlot(source, m_ra3RequiredFiringStatuses[r].str()))
			return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponTemplate::ra3ChoiceStatusAllows( const Object *source ) const
{
	const char *old = GGC_LOGIC_ENV("GGC_CC3_DEPLOYSTYLE_OLD");
	if (!m_ra3CheckStatusFlagsInRangeChecks && !(old != nullptr && old[0] == '1'))
		return TRUE;
	return ra3FiringStatusAllows( source );
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponTemplate::ra3Round14On()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_WEAPON14_OLD") && GGC_LOGIC_ENV("GGC_RA3_WEAPON14_OLD")[0] == '1';
	return !old;
}

//-------------------------------------------------------------------------------------------------
/** (R11.2 (3)) Red Alert 3 (and Uprising): a weapon cannot target what all of its effects that have a say refuse (the
	dogs' bite at a vehicle or a building, Tanya's pistols at a building, the sniper's rifle at a vehicle); an effect that
	acts on it, or has no filter, is enough. GGC_RA3_REACH_OLD=1, and the other games: never refused (as before).
	(R11.2 (4)) a weapon with the importer's RA3Nuggets: refused when none of its nuggets is legal against it and counts
	as an attack (WeaponNuggetCheck, the original's rule); GGC_RA3_LEGAL_OLD=1: by its effects, as R11.2 (3) */
Bool RA3WeaponTemplate::ra3EffectsRefuse(const Object *victim, const Object *source, Int depth, Bool isForced) const
{
	const Bool legalOld = GGC_LOGIC_ENV("GGC_RA3_LEGAL_OLD") && GGC_LOGIC_ENV("GGC_RA3_LEGAL_OLD")[0] == '1';
	// (R11.2 (5)) and before the nuggets, whom the weapon affects (its RadiusDamageAffects, the original's 0x713950): not
	// itself without SELF; an enemy only with ENEMIES; one like the shooter among its allies not with NOT_SIMILAR; one in
	// the air not with NOT_AIRBORNE (the Spectrum tower's link at an enemy). GGC_RA3_AFFECTS_OLD=1: not looked at
	const Bool affectsOld = GGC_LOGIC_ENV("GGC_RA3_AFFECTS_OLD") && GGC_LOGIC_ENV("GGC_RA3_AFFECTS_OLD")[0] == '1';
	const Bool hoverClickGate = RA3WeaponSet::ra3ForceAttackHoverClickOn() && !(source != nullptr && source->isKindOf(KINDOF_PROJECTILE));
	const Bool forced = hoverClickGate ? (RA3WeaponSet::ra3ForceAttackFriendOn() && isForced)
	                                   : RA3WeaponSet::ra3IsSourceForceAttacking(source, isForced);
	if (m_ra3NuggetsGiven && !legalOld  && victim  && depth <= 8  && !RA3WeaponSet::ra3ReachOld()  &&
	    TheGlobalData->m_ra3Only)
	{
		if (!affectsOld && depth == 0 && source)
		{
			const Int affects = getAffectsMask();
			if (source == victim && !(affects & WEAPON_AFFECTS_SELF))
				return TRUE;
			const Relationship r = source->getRelationship(victim);
			// OpenCNC (rules 4, Allies Playtest #4, GGC_RA3_FORCE_ATTACK_FRIEND_OLD: 0x713950 -> 0x6F9410 Mask_byCompare, E2)
			// when forced (lv1 & 1), Mask_byCompare returns true immediately, bypassing ALLIES / ENEMIES / NEUTRALS bits while
			// preserving SELF, NOT_SIMILAR, and NOT_AIRBORNE checks.
			if (!forced && r == ENEMIES && !(affects & WEAPON_AFFECTS_ENEMIES))
				return TRUE;
			// OpenCNC (rules 4, E272 12-18, FRIEND_WEAPON_TARGET: R52-79 = R52C-16, 713950 -> 6F9410, E2) an ally (other than self, handled
			// above) needs ALLIES in RadiusDamageAffects, so normal enemy-only weapons never get an attack cursor on friendlies
			if (!forced && source != victim && r == ALLIES && !(affects & WEAPON_AFFECTS_ALLIES) && RA3WeaponSet::ra3FriendWeaponTargetOn())
				return TRUE;
			if (r == ALLIES && (affects & WEAPON_DOESNT_AFFECT_SIMILAR) && source->getTemplate()->isEquivalentTo(victim->getTemplate()))
				return TRUE;
			if ((affects & WEAPON_DOESNT_AFFECT_AIRBORNE) && victim->isAirborneTarget())
				return TRUE;
		}
		return !ra3NuggetsAllow(victim, source, depth, forced);
	}
	if (!victim || m_nuggets.empty() || depth > 8 || RA3WeaponSet::ra3ReachOld())
		return FALSE;
	if (!TheGlobalData->m_ra3Only)
		return FALSE;
	return RA3WeaponEffectNugget::allRefuse(m_nuggets, victim, source, depth);
}

//-------------------------------------------------------------------------------------------------
/** (R11.2 (4)) whether one of its nuggets is legal against `victim` and counts as an attack (none: it can) */
//-------------------------------------------------------------------------------------------------
Bool RA3WeaponTemplate::ra3NuggetsAllow(const Object *victim, const Object *source, Int depth, Bool isForced) const
{
	return RA3WeaponEffectNugget::allowTarget(m_nuggets, victim, source, depth, isForced);
}
