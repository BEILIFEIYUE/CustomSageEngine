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
#include "GameLogic/RA3Invisibility.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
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
#include "GameLogic/RA3Weapon/RA3ProjectileNugget.h"
#include "GameLogic/RA3Weapon/RA3ActivateLaserNugget.h"
#include "GameLogic/RA3Weapon/RA3DamageNugget.h"
#include "GameClient/Line2D.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include <string>
#include <cmath>
#include "WWMath/DetMath.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/Module/RA3ActiveBody.h"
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
	m_due.clear();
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

static Bool ra3ScatterWalkOn();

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
void RA3WeaponTemplate::launchRA3Projectiles( const Shot &shot, const Object *sourceObj, Object *mainProjectile, const Coord3D *towards,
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
	const Bool walks = towards && m_ra3ScatterIndependently && !m_ra3FromUprising && m_scatterRadius > 0.0f && ra3ScatterWalkOn();
	Coord3D walked;
	if (walks)
		walked = *towards;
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
			if (walks)
				at = walked = ra3StrayedFrom( walked );
			else if (i > 0 && m_ra3ScatterIndependently && allowIndep && aim && m_scatterRadius > 0.0f)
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
			ra3NoteOnItsWay( shot, i, projectile->getID() );
		}
		else
			projectile->setPosition(&at);
	}
	// (75A5D0) and each of its other nuggets steps on as well: drawn, though where those work stays the shot's aim here
	if (walks)
		for (const RA3WeaponEffectNugget *nugget : m_nuggets)
			if (!nugget->isProjectile())
				walked = ra3StrayedFrom( walked );
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponTemplate::applyNuggets(const RA3WeaponHitContext &hit) const
{
	if (getProjectileTemplate() != nullptr && !hit.isProjectileDetonation)
	{
		DEBUG_CRASH(("projectile weapons should never get dealDamage called directly"));
		return;
	}
	if (hit.isProjectileDetonation && hit.warheadDepth == 0 && getProjectileTemplate() != nullptr && ra3ShotNuggetsOn())
	{
		// (7B0420, 7ABC50) what goes off is the warhead: the weapon's other nuggets were done as it fired
		std::vector<const RA3WeaponEffectNugget *> carried;
		std::copy_if( m_nuggets.begin(), m_nuggets.end(), std::back_inserter( carried ), []( const RA3WeaponEffectNugget *n ) { return n->isProjectile() != FALSE; } );
		if (!carried.empty())
		{
			RA3WeaponEffectNugget::runAll( this, carried, m_ra3ImpactFX, hit );
			return;
		}
	}
	if (RA3WeaponEffectNugget::runAll(this, m_nuggets, m_ra3ImpactFX, hit))
		return;
	if (RA3WeaponEffectNugget::nuggetLog())
	{
		std::string kinds;
		for (const RA3WeaponEffectNugget *nugget : m_nuggets)
			kinds += std::string(" ") + nugget->getTypeName();
		fprintf(stderr, "[nugget] frame %u %s: none of its %d nuggets acts:%s\n", TheGameLogic->getFrame(), m_name.str(),
			(int)m_nuggets.size(), kinds.empty() ? " none" : kinds.c_str());
	}
	// (75A5D0, E1) a weapon does what its nuggets do and no more. NO_NUGGET: one without any (DummyWeaponWarhead, ConfettiWeapon, BlankWeapon);
	// STANDARD_DAMAGE: one with none that we can do. Before (=1), Command & Conquer 3's and Kane's Wrath's: Zero Hour's standard damage
	const char *old = m_nuggets.empty() ? GGC_LOGIC_ENV("GGC_RA3_NO_NUGGET_OLD") : GGC_LOGIC_ENV("GGC_RA3_STANDARD_DAMAGE_OLD");
	if (RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1'))
		return;
	dealStandardDamage(hit.sourceID, hit.primaryVictimID, hit.impactPos, *hit.bonus, hit.isProjectileDetonation);
}

//-------------------------------------------------------------------------------------------------
const RA3WeaponTemplate *RA3WeaponTemplate::ra3Warhead() const
{
	for (const RA3WeaponEffectNugget *nugget : m_nuggets)
		if (nugget->isProjectile())
			return static_cast<const RA3ProjectileNugget *>(nugget)->warhead();
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponTemplate::ra3ExpectNuggets(const RA3WeaponHitContext &hit, const Object *victim, ObjectID shot) const
{
	for (const RA3WeaponEffectNugget *n : m_nuggets)
		n->expect( hit, victim, shot );
}

//-------------------------------------------------------------------------------------------------
/// (7142D0, E1) and the weapon its WeaponAiHintInfo counts it as, added (ESTIMATE_HINT: the Athena cannon's). GGC_RA3_ESTIMATE_HINT_OLD=1: not
Real RA3WeaponTemplate::ra3EstimateNuggets(const Object *source, const Object *victim, const WeaponBonus &bonus) const
{
	const Real own = RA3WeaponEffectNugget::estimateAll(this, m_nuggets, source, victim, bonus);
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ESTIMATE_HINT_OLD");
	if (m_ra3CountsAsName.isEmpty() || !RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || (old != nullptr && old[0] == '1'))
		return own;
	const RA3WeaponTemplate *countsAs = TheRA3WeaponStore->findRA3WeaponTemplate(m_ra3CountsAsName);
	return countsAs != nullptr && countsAs != this ? own + countsAs->ra3EstimateNuggets(source, victim, bonus) : own;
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
/** (713770's first and last factor, E1) AttackRange less 5, at least 0, times the range bonus (its height and the clip's share:
	RA3Weapon::getRA3Reach). GGC_RA3_RANGE_OLD=1, and in Zero Hour's game: a quarter of a cell less, after the bonus */
Real RA3WeaponTemplate::getAttackRange(const WeaponBonus& bonus) const
{
	const Real more = bonus.getField( WeaponBonus::RANGE );
	if (ra3RangeRules())
		return max( 0.0f, m_attackRange - 5.0f ) * more;
	return max( 0.0f, m_attackRange * more - PATHFIND_CELL_SIZE_F * 0.25f );
}

//-------------------------------------------------------------------------------------------------
/// (6DED20, 725950, E1) MinimumAttackRange less 5, at least 0; else as getAttackRange
Real RA3WeaponTemplate::getMinimumAttackRange() const
{
	return ra3RangeRules() ? getRA3MinimumAttackRange() : max( 0.0f, m_minimumAttackRange - PATHFIND_CELL_SIZE_F * 0.25f );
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

	// ESTIMATE_SUM (7142D0, E1): each of its effects says what it would do to that one. Before (=1): the first damage alone
	const char *sumOld = GGC_LOGIC_ENV("GGC_RA3_ESTIMATE_SUM_OLD");
	if ( m_ra3NuggetsGiven && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !( sumOld != nullptr && sumOld[0] == '1' ) )
		return ra3EstimateNuggets( sourceObj, victimObj, bonus );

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

		// FLAME_BURNED (78C900, 78C800; E1): a shot whose nuggets, or its warhead's, do FLAME damage goes past what is BURNED, while its launcher
		// has a weapon. (No weapon of the data does FLAME.) GGC_RA3_FLAME_BURNED_OLD=1: it does not
		const char *flameOld = GGC_LOGIC_ENV("GGC_RA3_FLAME_BURNED_OLD");
		if (RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(flameOld != nullptr && flameOld[0] == '1') &&
				projectileLauncher->getCurrentWeapon() != nullptr && RA3WeaponStatuses::isOn( thingWeCollidedWith, "BURNED" ) &&
				ra3HitsWithFlame( projectileLauncher ))
			return false;

 	}

	// horrible special case for airplanes sitting on airfields: the projectile might
	// "collide" with the airfield's (invisible) collision geometry when a resting plane
	// is targeted. we don't want this. special case it:
	const char *collidesOld = GGC_LOGIC_ENV("GGC_RA3_PROJECTILE_COLLIDES_OLD");
	const Bool byData = m_ra3CollidesWith >= 0 && !(collidesOld != nullptr && collidesOld[0] == '1');
	const Int AIRFIELD_BIT = 36;
	if (byData ? RA3GameObjectTemplate::of( thingWeCollidedWith->getTemplate() ).hasKindOfBit( AIRFIELD_BIT ) : thingWeCollidedWith->isKindOf(KINDOF_FS_AIRFIELD))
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

	if (byData)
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
Bool RA3WeaponTemplate::ra3HitsWithFlame( const Object *holder, Int depth ) const
{
	for (const RA3WeaponEffectNugget *nugget : m_nuggets)
	{
		if (!nugget->upgradesHeld( holder ))
			continue;
		const RA3DamageNugget *hurts = dynamic_cast<const RA3DamageNugget *>( nugget );
		if (hurts != nullptr && hurts->m_damageType == DAMAGE_FLAME)
			return TRUE;
		const RA3WeaponTemplate *carried = nugget->isProjectile() ? static_cast<const RA3ProjectileNugget *>( nugget )->warhead() : nullptr;
		if (carried != nullptr && depth < RA3WeaponVictims::MAX_WARHEAD_DEPTH && carried->ra3HitsWithFlame( holder, depth + 1 ))
			return TRUE;
	}
	return FALSE;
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
	weapon's way: E1). Only the flights before 1.12's ask this (the Old.inl of the two projectile updates): the weapon chooses its
	contact point itself (747810, ra3PickContactPoint). The shape's centre, its Offset turned by the object's facing, its height's middle; with several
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
/// CONTACT_POINTS: Red Alert 3's own aim points (aimPointOn) of its own contact points (98C300, the importer)
static Bool ra3ContactPointsOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_CONTACT_POINTS_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !( old != nullptr && old[0] == '1' );
}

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
	if ( ra3ContactPointsOn() )		// (99A0B0) by its whole placing, a tilt too
	{
		Vector3 v;
		Matrix3D::Inverse_Transform_Vector( *victim->getTransformMatrix(), Vector3( w.x, w.y, w.z ), &v );
		l.x = v.X;
		l.y = v.Y;
		l.z = v.Z;
		return;
	}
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
	if ( ra3ContactPointsOn() )		// (6FEDD0)
	{
		Vector3 v;
		Matrix3D::Transform_Vector( *victim->getTransformMatrix(), Vector3( local.x, local.y, local.z ), &v );
		world.x = v.X;
		world.y = v.Y;
		world.z = v.Z;
		return;
	}
	const Coord3D *pos = victim->getPosition();
	const Real angle = victim->getOrientation();
	const Real c = Cos( angle ), sn = Sin( angle );
	world.x = pos->x + local.x * c - local.y * sn;
	world.y = pos->y + local.x * sn + local.y * c;
	world.z = pos->z + local.z;
}

#include "RA3WeaponTemplateOld.inl"

/** 747810 once the shot is no miss, with 717190, 9892A0 and 988D40 (E1): the point of that object it goes to, in the object's frame. Only of a
	STRUCTURE, an IMMOBILE, or one with contact points. PreferredTargetBone's place; else a random number, always drawn: one point is taken as
	it is; of more, a place on the way from one to the next; of none, 0.67 of its top; held within its shapes and [0.1, 1] of its top; a RUBBLE's
	top. Then, but for INFANTRY of one point, where the line from the shooter goes into a shape that has contact points, 1 inside; else the bone;
	else another random number, one of all its shapes, a third up it, where the line there goes into any; else its position */
static Bool aimPointOn( const Coord3D *from, const Object *victim, const RA3WeaponTemplate *weapon, Coord3D &local, Bool &fixed )
{
	const RA3GeometryInfo &geom = RA3GeometryInfo::of( victim->getTemplate() );
	const std::vector<Coord3D> &points = geom.getContactPoints();
	const Int count = (Int)points.size();
	fixed = victim->isKindOf( KINDOF_STRUCTURE ) || victim->isKindOf( KINDOF_IMMOBILE );
	if ( !fixed && count <= 0 )
		return FALSE;

	std::vector<RA3CpShape> shapes;
	ra3CpShapes( victim, shapes );
	Real top = 0.0f;
	for ( const RA3CpShape &s : shapes )
		top = max( top, ra3CpTop( s ) );

	Coord3D p, bone;
	const Bool onBone = weapon != nullptr && weapon->getRA3PreferredTargetBone().isNotEmpty() && RA3WeaponTemplate::ra3TargetBoneOn() &&
		victim->getSingleLogicalBonePosition( weapon->getRA3PreferredTargetBone().str(), &bone, nullptr );
	if ( onBone )
		ra3CpToLocal( victim, bone, p );
	else
	{
		const Int drawn = GameLogicRandomValue( 0, 12345678 );
		if ( count == 1 )
			p = points[0];
		else
		{
			p.set( 0.0f, 0.0f, 0.67f * top );
			if ( count >= 2 )
			{
				const Coord3D &one = points[drawn % ( count - 1 )], &next = points[drawn % ( count - 1 ) + 1];
				const Real share = (Real)( ( drawn >> 8 ) & 255 ) * 0.0039215689f;
				p.x = next.x * ( 1.0f - share ) + one.x * share;
				p.y = next.y * ( 1.0f - share ) + one.y * share;
				p.z = next.z * ( 1.0f - share ) + one.z * share;
			}
			p.z = min( p.z, top );
			if ( !shapes.empty() && std::none_of( shapes.begin(), shapes.end(), [&p]( const RA3CpShape &s ) { return ra3CpInside( s, p ) != FALSE; } ) )
				p.set( shapes[0].x, shapes[0].y, shapes[0].z + 0.5f * shapes[0].height );
			p.z = max( min( p.z, top ), 0.1f * top );
		}
		if ( victim->getBodyModule() != nullptr && victim->getBodyModule()->getDamageState() == BODY_RUBBLE )
			p.z = top;
	}
	local = p;
	if ( from == nullptr || ( victim->isKindOf( KINDOF_INFANTRY ) && count == 1 ) )
		return TRUE;

	// (986670) those of its active shapes that have contact points; their places are the data's, so all when a shape has gone since
	const std::vector<RA3GeometryInfo::AimShape> &all = geom.getAimShapes();
	std::vector<RA3CpShape> withPoints;
	size_t at = 0;
	for ( const RA3GeometryInfo::AimShape &s : all )
		if ( s.active && at++ < shapes.size() && s.points )
			withPoints.push_back( shapes[at - 1] );
	if ( at != shapes.size() )
		withPoints = shapes;
	Coord3D shooter;
	ra3CpToLocal( victim, *from, shooter );
	if ( ra3CpRay( withPoints, shooter, p ) )
	{
		local = p;
		return TRUE;
	}
	const Int choices = all.empty() ? (Int)shapes.size() : (Int)all.size();
	if ( onBone || choices <= 0 )
		return TRUE;
	const Int which = GameLogicRandomValue( 0, choices - 1 );
	if ( all.empty() )
		p.set( shapes[which].x, shapes[which].y, shapes[which].z + shapes[which].height * 0.33333334f );
	else
		p.set( all[which].at.x, all[which].at.y, all[which].at.z + all[which].height * 0.33333334f );
	if ( ra3CpRay( shapes, shooter, p ) )
		local = p;
	else
		local.zero();
	return TRUE;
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
	if ( ra3ContactPointsOn() && ( weapon == nullptr || !weapon->isRA3FromUprising() ) )
	{
		if ( !aimPointOn( from, victim, weapon, local, fixed ) )
			return FALSE;
		// (its last step) a weapon with ANTI_SUBMERGED: where there is water, not above its surface (860400: the height 861E80 gives the water)
		Coord3D place;
		Real water;
		ra3ContactLocalToWorld( victim, local, place );
		if ( weapon != nullptr && ( weapon->getAntiMask() & WEAPON_ANTI_SUBMERGED ) != 0 && TheTerrainLogic->isUnderwater( place.x, place.y, &water ) &&
				water <= place.z )
		{
			place.z = water;
			ra3CpToLocal( victim, place, local );
		}
		return TRUE;
	}
	return ra3PickContactPointOld( victim, from, weapon, local, fixed );
}

//-------------------------------------------------------------------------------------------------
/// one shot: who fires, at what, and where it lands
struct RA3WeaponTemplate::Shot
{
	const Object *source;
	Object *victim;							///< nullptr: at a place
	const Coord3D *at;					///< the victim's place (a bridge's nearer attack point), or the place
	const WeaponBonus &bonus;
	WeaponSlotType slot;
	Int barrel;
	Bool detonation;						///< a projectile's end, not a shot of the weapon itself
	TBridgeAttackInfo ends;
	Coord3D lands;
	Real strays = 0.0f;					///< how far from what it was fired at
	Bool missed = FALSE;
	const Weapon *weapon = nullptr;	///< the one that fires (its kept miss)
	Coord3D kept;						///< (6FEDD0) with onKept: the place or the point its weapon has settled on, where it is now
	Bool onKept = FALSE;
	Bool exact = FALSE;				///< SHOT_NUGGETS

	ObjectID victimID() const { return victim != nullptr ? victim->getID() : INVALID_ID; }
	Bool astray() const { return missed || strays > 0.0f; }
	/// where its effects are drawn to
	Coord3D drawnAt() const
	{
		if (astray())		// (settled before they are drawn: SHOT_ORDER)
			return lands;
		if (exact)		// (75A5D0's +44)
			return onKept ? kept : *at;
		Coord3D middle = *at;
		if (victim != nullptr)
			victim->getGeometryInfo().getCenterPosition( *victim->getPosition(), middle );
		return middle;
	}
};

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponTemplate::ra3PlaceStrays() const
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SCATTER_PLACE_OLD");
	return TheGlobalData->m_ra3Only && !m_ra3FromUprising && !ra3MissOld() && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() &&
		!( old != nullptr && old[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
Coord3D RA3WeaponTemplate::ra3StrayedFrom( const Coord3D &place ) const
{
	Real dx, dy;
	ra3MissOffset( m_scatterRadius, nullptr, nullptr, FALSE, dx, dy );
	Coord3D strayed = place;
	strayed.x += dx;
	strayed.y += dy;
	return strayed;
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponTemplate::ra3KeepsMisses() const
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_MISS_KEPT_OLD");
	return TheGlobalData->m_ra3Only && !m_ra3FromUprising && !ra3MissOld() && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() &&
		!( old != nullptr && old[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
/// (6F9460, E1) the first ScatterRadiusVsType whose filter takes it, else ScatterRadius; none against infantry in the air
Real RA3WeaponTemplate::ra3ScatterAt( const Object *source, const Object *victim ) const
{
	if (TheGlobalData->m_ra3Only && !ra3MissOld() && victim->isKindOf( KINDOF_INFANTRY ) && victim->isAirborneTarget())
		return 0.0f;
	for (const auto &vs : m_scatterVsType)
		if (vs.second && vs.second->matches( victim, source ))
			return vs.first;
	return m_scatterRadius;
}

//-------------------------------------------------------------------------------------------------
/** MISS_HEIGHT (713BD0's last steps, E1): a miss of one that moves along the ground, no MINE and not SUBMERGED, that falls where there is water
	is at the water's surface; any other as high as the object. Before (=1): always as high as the object */
static Bool ra3MissHeightOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_MISS_HEIGHT_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !( old != nullptr && old[0] == '1' );
}

static void setMissHeight( const Object &victim, Coord3D &lands )
{
	Real water;
	const AIUpdateInterface *ai = victim.getAI();
	if (!victim.isKindOf( KINDOF_MINE ) && ai != nullptr && ai->isDoingGroundMovement() && !RA3WeaponStatuses::isOn( &victim, "SUBMERGED" ) &&
			TheTerrainLogic->isUnderwater( lands.x, lands.y, &water ))
		lands.z = water;
}

//-------------------------------------------------------------------------------------------------
/** (6F9550, 713BD0; E1) in this order: HitPercentage's roll (only without a radius, and below 1), the way out (only with a radius), the angle,
	on the shooter's side. From the object's own place and as high as it. (CanBeDodged's roll: no body in the data has a DodgePercent) */
Bool RA3WeaponTemplate::ra3RollMiss( const Object *source, const Object *victim, Coord3D &lands ) const
{
	Real radius = ra3ScatterAt( source, victim );
	if (radius <= 0.0f && ( m_ra3HitPercentage >= 1.0f || GameLogicRandomValueReal( 0.0f, 1.0f ) < m_ra3HitPercentage ))
		return FALSE;
	const Bool exact = ra3MissHeightOn();
	if (exact && radius <= 0.0f)
		radius = m_scatterRadius;		// (713BD0 asks for the object's own only when there is one)
	Real dx, dy;
	lands = *victim->getPosition();
	ra3MissOffset( radius, source->getPosition(), &lands, TRUE, dx, dy );
	lands.x += dx;
	lands.y += dy;
	if (exact)
		setMissHeight( *victim, lands );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** SCATTER_WALK: with ScatterIndependently each of a shot's nuggets strays from where the one before it went, the first from the shot's aim, all
	round (75A5D0 keeps the strayed place as the next one's start: the original's oddity, kept). Before (=1), and Uprising's: each but the first
	from the aim */
static Bool ra3ScatterWalkOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SCATTER_WALK_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !ra3MissOld() && !( old != nullptr && old[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
/// the shot's target place; the square of the distance to it
Real RA3WeaponTemplate::aimShot( Shot &shot ) const
{
	auto dist = [&shot]( const auto *to ) { return ThePartitionManager->getDistanceSquared( shot.source, to, ATTACK_RANGE_CALC_TYPE ); };
	if (shot.victim == nullptr)
		return dist( shot.at );
	shot.at = shot.victim->getPosition();
	if (!shot.victim->isKindOf( KINDOF_BRIDGE ) || ra3ShotNuggetsOn())	// (75A5D0: at a bridge's place too)
		return dist( shot.victim );
	TheTerrainLogic->getBridgeAttackPoints( shot.victim, &shot.ends );
	const Real first = dist( &shot.ends.attackPoint1 ), second = dist( &shot.ends.attackPoint2 );
	shot.at = first > second ? &shot.ends.attackPoint2 : &shot.ends.attackPoint1;
	return min( first, second );
}

//-------------------------------------------------------------------------------------------------
/** the ranges asked again as it fires: only of a caller that has not asked (75A5D0 asks none: SHOT_NORANGE).
	GGC_RA3_SHOT_NORANGE_LOG=1: a shot this would have made empty (prints only) */
Bool RA3WeaponTemplate::shotReaches( const Shot &shot, Real distSqr, Bool ignoreRanges ) const
{
	static const Bool s_log = getenv("GGC_RA3_SHOT_NORANGE_LOG") != nullptr && getenv("GGC_RA3_SHOT_NORANGE_LOG")[0] == '1';
	if (ignoreRanges && !( s_log && RA3Weapon::ra3ShotNoRangeOn() ))
		return TRUE;
	const Real most = getAttackRange( shot.bonus ), least = getMinimumAttackRange();
	const Bool reaches = ( isLeechRangeWeapon() || distSqr <= sqr( most ) ) && ( shot.detonation || distSqr >= sqr( least ) );
	if (ignoreRanges && !reaches)
		fprintf(stderr, "[shotnorange] f%u %u %s %s: at %u %s, %.3f off, range %.3f / min %.3f%s: fired\n", TheGameLogic->getFrame(),
			(unsigned)shot.source->getID(), shot.source->getTemplate()->getName().str(), m_name.str(), (unsigned)shot.victimID(),
			shot.victim ? shot.victim->getTemplate()->getName().str() : "a point", sqrtf(distSqr), most, least, shot.detonation ? " (detonation)" : "");
	return ignoreRanges || reaches;
}

//-------------------------------------------------------------------------------------------------
static Bool isSet( const char *v )
{
	return v != nullptr && v[0] == '1';
}

//-------------------------------------------------------------------------------------------------
/** (75A5D0 with 6FBA30 and 6FDA40, E1) whether this player sees it fire: his own; one that is found (INVISIBLE_DETECTED, INVISIBLE_DETECTED_BY_FRIEND,
	DETECTED), whoever's it is; one that does not hide (INVISIBLE_STEALTH and INVISIBLE_CAMOUFLAGE, STEALTHED, CAN_STEALTH_FROM_PRODUCER). An ally's
	that hides and is not found is not seen. (Not here, for no data has them: a DISSIDENT of his own, and a look with AffectedByStealth false) */
static Bool isSeenToFire( const Object *source, const Drawable *draw )
{
	return source->isLocallyControlled() || RA3WeaponStatuses::isOn( source, "INVISIBLE_DETECTED" ) ||
		RA3WeaponStatuses::isOn( source, "INVISIBLE_DETECTED_BY_FRIEND" ) || source->testStatus( OBJECT_STATUS_DETECTED ) ||
		( !RA3InvisibilityManager::isInvisible( source ) && !draw->getModelConditionFlags().test( MODELCONDITION_INVISIBLE_CAMOUFLAGE ) &&
			!source->testStatus( OBJECT_STATUS_STEALTHED ) && !RA3WeaponStatuses::isOn( source, "CAN_STEALTH_FROM_PRODUCER" ) );
}

//-------------------------------------------------------------------------------------------------
/** its FireFX (a projectile's end: its detonation's, or the FireFX of a warhead without an impact FX): through the drawable's barrel, which
	recoils without any too, when the owner is seen; what that did not play, and one without a drawable, at the owner's place */
void RA3WeaponTemplate::drawShot( const Shot &shot, const Weapon *weapon ) const
{
	const char *lifeOld = GGC_LOGIC_ENV("GGC_RA3_HIT_PARTICLE_LIFE_OLD");
	const Bool lifeNew = TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !( lifeOld != nullptr && lifeOld[0] == '1' );
	const Object *source = shot.source;
	Drawable *draw = source->getDrawable();
	if (draw == nullptr && !lifeNew)
		return;

	const VeterancyLevel level = source->getVeterancyLevel();
	const FXList *fx = shot.detonation ? getProjectileDetonateFX( level ) : getFireFX( level );
	const Bool ownAtEnd = lifeNew && m_ra3ImpactFX == nullptr;
	if (fx == nullptr && shot.detonation && ownAtEnd)
		fx = getFireFX( level );
	const SageFXList *ra3Fx = !shot.detonation || ownAtEnd ? m_ra3FireFX : nullptr;
	// VETERAN_FX (6F9650, E1): from a HEROIC shooter FireVeteranFX, when there is one. (FireFlankFX never: 746A20 says no to all, E2)
	const char *vetOld = GGC_LOGIC_ENV("GGC_RA3_VETERAN_FX_OLD");
	if (ra3Fx != nullptr || !shot.detonation)
		if (m_ra3FireVeteranFX != nullptr && level == LEVEL_HEROIC && !( vetOld != nullptr && vetOld[0] == '1' ) && !Sage::tiberiumGame())
			ra3Fx = m_ra3FireVeteranFX;
	if (weapon != nullptr && TheGameLogic->getFrame() < weapon->getSuspendFXFrame())
	{
		fx = nullptr;
		ra3Fx = nullptr;
	}

	const Coord3D to = shot.drawnAt();
	const Real radius = getPrimaryDamageRadius( shot.bonus );
	// SHOT_FX_SPEED (6DCA10, E1): it is told the weapon's own WeaponSpeed, whatever its projectile's is, or without one
	const Real speed = ra3ShotNuggetsOn() && !isSet( GGC_LOGIC_ENV("GGC_RA3_SHOT_FX_SPEED_OLD") ) ? getRA3SpeedAsWritten() : getWeaponSpeed();
	if (draw != nullptr)
	{
		// (Uprising 0x786C90 +320) UpdateBarrelConditions: the barrel's condition, seen or not
		// SHOT_SEEN. GGC_RA3_SHOT_SEEN_OLD=1, and Uprising's, not read: Generals' rule, an ally's always, a mine's too
		const Bool seen = !m_ra3FromUprising && RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_SHOT_SEEN_OLD") ) ? isSeenToFire( source, draw )
			: source->isLogicallyVisible() || source->isKindOf( KINDOF_MINE );
		const Bool shown = seen || isPlayFXWhenStealthed() || m_ra3UpdateBarrelConditions;
		if (!shown)
			return;
		const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
		const char *miscOld = GGC_LOGIC_ENV("GGC_RAU_WEAPON_MISC_OLD");
		if (m_ra3UpdateBarrelConditions && !( compatOld && compatOld[0] == '1' ) && !( miscOld && miscOld[0] == '1' ))
		{
			ModelConditionFlags all, now;
			for (Int n = 0; n < 5; ++n)
				all.set( (ModelConditionFlagType)( MODELCONDITION_WEAPONBARREL_01 + n ) );
			now.set( (ModelConditionFlagType)( MODELCONDITION_WEAPONBARREL_01 + ( shot.barrel >= 0 ? shot.barrel % 5 : 0 ) ) );
			draw->clearAndSetModelConditionFlags( all, now );
		}
		const Coord3D *from = source->getPosition();
		const Real recoil = getWeaponRecoilAmount();
		const Real recoilDir = recoil != 0.0f ? DETMATH_atan2( shot.at->y - from->y, shot.at->x - from->x ) : 0.0f;
		if (RA3DrawableExtension::handleWeaponFireFX( draw, shot.slot, shot.barrel, fx, speed, recoil, recoilDir, &to, radius, ra3Fx ))
			return;
		// SHOT_FX_OBJECT (75A5D0 -> 4D44B0, 52A660, E1): what no barrel showed is the shooter's own, with its target when it did not go astray; only a
		// ContactWeapon's is at a place (4D4470). GGC_RA3_SHOT_FX_OBJECT_OLD=1, Uprising's: all at a place, nobody's
		if (ra3Fx != nullptr && !isContactWeapon() && !m_ra3FromUprising && RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_SHOT_FX_OBJECT_OLD") ))
		{
			SageFXList::doFXObj( ra3Fx, source, shot.astray() && !RA3ProjectileEnd::ra3BridgePartDirect( shot.victim ) ? nullptr : shot.victim );
			return;
		}
	}

	const Coord3D *where = isContactWeapon() ? &to : draw != nullptr ? draw->getPosition() : source->getPosition();
	const Matrix3D *turned = draw != nullptr ? draw->getTransformMatrix() : source->getTransformMatrix();
	if (ra3Fx != nullptr)
		SageFXList::doFXPos( ra3Fx, where, turned, speed, &to, radius );
	else if (fx != nullptr)
		FXList::doFXPos( fx, where, turned, speed, &to, radius );
}

//-------------------------------------------------------------------------------------------------
/** where it lands (6F9460, 6F9550, 747810, 713BD0; E1). A scatter radius (ScatterRadiusVsType's for that object, else ScatterRadius; none
	against infantry in the air) is a miss at once; without one HitPercentage is rolled against. A miss is a place: strayed from an object to
	the shooter's side, at radius 0 the object's middle. (CanBeDodged with a body's DodgePercent: none in the data.)
	At a place: nothing here, the weapon has moved the place already (SCATTER_PLACE: ra3PlaceStrays); before (=1): every weapon with a radius.
	GGC_RA3_MISS_OLD=1: Generals', all round and the object still hit */
void RA3WeaponTemplate::strayShot( Shot &shot ) const
{
	shot.lands = *shot.at;		// (its own: the victim may move)
	const Bool ra3Miss = TheGlobalData->m_ra3Only && !ra3MissOld();
	const Object *victim = shot.victim;
	const Bool infantry = victim != nullptr && victim->isKindOf( KINDOF_INFANTRY );
	const RA3Weapon *own = victim != nullptr && !shot.detonation && ra3Miss ? RA3Weapon::of( shot.weapon ) : nullptr;
	Coord3D kept;
	if (own != nullptr && own->ra3KeptMiss( victim, shot.missed, kept ))
	{
		// SHOT_KEPT (75A5D0, 6FEDD0; E1): what its weapon has settled on, a miss or a point of the object where that is now. It loses its target
		// when it scatters against it now, or has a HitPercentage, whatever it was then. Before (=1): when that was a miss
		const char *keptOld = GGC_LOGIC_ENV("GGC_RA3_SHOT_KEPT_OLD");
		if (ra3ShotNuggetsOn() && !( keptOld != nullptr && keptOld[0] == '1' ))
		{
			Coord3D local;
			Bool fixed;
			shot.onKept = shot.missed;
			if (!shot.missed && own->ra3TakeAim( victim, local, fixed ))
			{
				ra3ContactLocalToWorld( victim, local, kept );
				shot.onKept = TRUE;
			}
			shot.missed = shot.onKept && ( ra3ScatterAt( shot.source, victim ) != 0.0f || m_ra3HitPercentage != 1.0f );
			shot.kept = kept;
		}
		// (75A5D0) settled before: the place it goes to, however the victim has moved since
		if (shot.missed)
		{
			shot.lands = kept;
			shot.strays = sqrtf( sqr( kept.x - shot.at->x ) + sqr( kept.y - shot.at->y ) );
			logMiss( shot, kept.x - shot.at->x, kept.y - shot.at->y );
		}
		return;
	}

	Real radius = m_scatterRadius;
	if (victim != nullptr)
	{
		radius = ra3ScatterAt( shot.source, victim );
		if (ra3Miss)
		{
			shot.missed = radius <= 0.0f && m_ra3HitPercentage < 1.0f && GameLogicRandomValueReal( 0.0f, 1.0f ) > m_ra3HitPercentage;
		}
	}
	else if (ra3PlaceStrays())
		radius = 0.0f;
	const Real wider = infantry && m_infantryInaccuracyDist > 0.0f ? m_infantryInaccuracyDist : 0.0f;
	if (radius <= 0.0f && wider <= 0.0f && !shot.missed)
		return;
	radius += wider;

	if (victim != nullptr && ( victim->isKindOf( KINDOF_STRUCTURE ) || ( ra3Miss && radius <= 0.0f ) ))
		victim->getGeometryInfo().getCenterPosition( *victim->getPosition(), shot.lands );
	Real dx, dy;
	if (ra3Miss)
	{
		shot.missed = TRUE;
		shot.strays = ra3MissOffset( radius, shot.source->getPosition(), shot.at, victim != nullptr, dx, dy );
	}
	else
	{
		shot.strays = GameLogicRandomValueReal( 0, radius );
		const Real angle = GameLogicRandomValueReal( 0, 2 * PI );
		dx = shot.strays * Cos( angle );
		dy = shot.strays * Sin( angle );
	}
	shot.lands.x += dx;
	shot.lands.y += dy;
	logMiss( shot, dx, dy );
	if (shot.missed && shot.strays <= 0.0f)
		return;		// (it stays at the target's middle)

	// on the ground, or the bridge its target is on; over the sea at its surface (R5.13: where what floats is)
	const PathfindLayerEnum layer = victim != nullptr ? victim->getLayer() : LAYER_GROUND;
	shot.lands.z = TheTerrainLogic->getLayerHeight( shot.lands.x, shot.lands.y, layer );
	Real sea;
	if (TheGlobalData->m_ra3Only && layer == LAYER_GROUND && TheTerrainLogic->isUnderwater( shot.lands.x, shot.lands.y, &sea ))
		shot.lands.z = max( shot.lands.z, sea );
}

//-------------------------------------------------------------------------------------------------
/// GGC_RA3_MISS_LOG=1: each miss, and how far round from the way to the shooter it fell (prints only)
void RA3WeaponTemplate::logMiss( const Shot &shot, Real dx, Real dy ) const
{
	static const Bool s_log = getenv("GGC_RA3_MISS_LOG") && getenv("GGC_RA3_MISS_LOG")[0] == '1';
	if (!s_log || !shot.missed)
		return;
	const Coord3D *from = shot.source->getPosition();
	const Real round = shot.strays > 0.0f && shot.victim != nullptr
		? normalizeAngle( DETMATH_atan2( dy, dx ) - DETMATH_atan2( from->y - shot.at->y, from->x - shot.at->x ) ) * 180.0f / PI : 0.0f;
	Real water = 0.0f;
	const Bool wet = TheTerrainLogic->isUnderwater( shot.lands.x, shot.lands.y, &water );
	fprintf( stderr, "[ra3miss] f%u %s %s at %s: %.1f out, %.0f deg from the way to the shooter, at z %.1f (target %.1f, water %.1f%s)%s\n",
		TheGameLogic->getFrame(), m_name.str(), shot.source->getTemplate()->getName().str(),
		shot.victim ? shot.victim->getTemplate()->getName().str() : "a place", shot.strays, round, shot.lands.z, shot.at->z, water, wet ? "" : ": none",
		getProjectileTemplate() == nullptr ? " (immediate: damage there)" : "" );
}

/// (6FB7D0, E1) a forced attack: FORCE_ATTACKING, or its AI's order is one
static Bool firesByForce( const Object *source )
{
	const Bool byOrder = TheGlobalData->m_ra3Only && !isSet( GGC_LOGIC_ENV("GGC_RA3_SELFPOS_TARGET_OLD") ) &&
		!isSet( GGC_LOGIC_ENV("GGC_RA3_FORCED_RADIUS_OLD") );
	const AIUpdateInterface *ai = source->getAI();
	return ( byOrder && ai != nullptr && ai->getAIStateType() == AI_FORCE_ATTACK_OBJECT ) || RA3WeaponSet::ra3IsSourceForceAttacking( source );
}

//-------------------------------------------------------------------------------------------------
/** a weapon without a projectile, or a projectile's end: its hit, now or once it has covered the way at WeaponSpeed; the frame of it (0:
	none to come). DamageDealtAtSelfPosition: at the shooter, with no victim; a miss: at the place it fell */
UnsignedInt RA3WeaponTemplate::strikeShot( const Shot &shot, Bool inflictDamage ) const
{
	const Object *source = shot.source;
	const Bool atSelf = getDamageDealtAtSelfPosition();
	// (75A7B2: a miss keeps a bridge's part as its target, the original's oddity)
	const Bool missed = shot.missed && !( ra3ShotNuggetsOn() && RA3ProjectileEnd::ra3BridgePartDirect( shot.victim ) );
	// (one the weapon does not affect: a shot at the point it aimed at)
	const Bool atPoint = shot.onKept && !missed && !RA3WeaponEffectNugget::weaponTakes( *this, source, shot.victim, firesByForce( source ) );
	const Coord3D *place = atSelf ? source->getPosition() : missed ? &shot.lands : atPoint ? &shot.kept : shot.at;
	const ObjectID hitID = atSelf || missed || atPoint ? INVALID_ID : shot.victimID();

	Coord3D way = *shot.at;
	way.sub( *source->getPosition() );
	// OpenCNC (rules 4, E248 12-13, BITE_SPLIT) a split flight's landing (RA3SelfProjectileUpdate::detonate): its warheads now, as the
	// original's ProjectileNugget warhead where its projectile goes off (t50a e-2: F+3, our landing frame)
	const Real frames = RA3BezierProjectileUpdate::ra3LandsNow() ? 0.0f : way.length() / getWeaponSpeed();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (frames >= 1.0f)
	{
		if (!inflictDamage || TheRA3WeaponStore == nullptr)
			return 0;
		const UnsignedInt due = now + REAL_TO_INT_CEIL( frames );
		TheRA3WeaponStore->setDelayedDamage( this, place, due, source->getID(), hitID, shot.bonus );
		return due;
	}
	if (!inflictDamage)
		return now;

	// (IDA round 15, 15.6.3: 713950 / 6F9410) a forced attack lets RadiusDamageAffects' relationships through for all it reaches (the
	// shooter itself only with SELF). GGC_RA3_FORCED_RADIUS_OLD=1: for the one fired at only; GGC_RA3_SELFPOS_TARGET_OLD=1: for none
	const Bool forcedOld = isSet( GGC_LOGIC_ENV("GGC_RA3_FORCED_RADIUS_OLD") );
	const Bool ra3 = TheGlobalData->m_ra3Only && !isSet( GGC_LOGIC_ENV("GGC_RA3_SELFPOS_TARGET_OLD") );
	const Bool forced = firesByForce( source );
	const ObjectID intendedID = atSelf && ra3 && forcedOld ? shot.victimID() : INVALID_ID;
	// OpenCNC (rules 4, E48 11-27, M-31; R39-01 (a), E1 + t22g-2 E3: the Peacekeepers' shotgun hits on a building at
	// the building's position, the weapon's target) centred on the shooter, its damage has no victim: the object it
	// was fired at kept for where it lands on a building's pieces (RA3BuildingDestruction; data only)
	RA3BuildingDestruction::AimScope aim( this, source->getID(), atSelf ? shot.victimID() : INVALID_ID );
	dealDamageInternal( source->getID(), hitID, place, shot.bonus, shot.detonation, intendedID, forced );
	return now;
}

//-------------------------------------------------------------------------------------------------
/// a special power's shot: the scripts told of the power through the first object of it that can (the shooter, else its projectile)
static void ra3TellPowerOf( const Object *source, Object *projectile )
{
	SpecialPowerCompletionDie *own = source->findSpecialPowerCompletionDie();
	if (own != nullptr)
		own->notifyScriptEngine();
	if (SpecialPowerCompletionDie *its = projectile->findSpecialPowerCompletionDie())
		its->setCreator( own != nullptr ? INVALID_ID : source->getID() );
}

//-------------------------------------------------------------------------------------------------
/// only of a weapon with VirtualDamage that does not scatter against that object, and a shot that goes at it. Uprising's was not read
void RA3WeaponTemplate::ra3NoteOnItsWay( const Shot &shot, size_t which, ObjectID projectile ) const
{
	if (m_ra3VirtualDamage == 0 || m_ra3FromUprising || shot.victim == nullptr || shot.astray() || !RA3ActiveBody::ra3VirtualDamageOn() ||
		ra3ScatterAt( shot.source, shot.victim ) != 0.0f)
		return;
	RA3WeaponHitContext hit;
	hit.weapon = this;
	hit.sourceID = shot.source->getID();
	hit.primaryVictimID = shot.victimID();
	hit.isForcedAttack = TRUE;
	hit.impactPos = shot.victim->getPosition();
	hit.bonus = &shot.bonus;
	for (const RA3WeaponEffectNugget *n : m_nuggets)
		if (n->isProjectile() && which-- == 0)
		{
			n->expect( hit, shot.victim, projectile );
			return;
		}
}

//-------------------------------------------------------------------------------------------------
/// its projectile, made and sent: at the victim, or a miss and a scatter at the place it lands
void RA3WeaponTemplate::launchShot( const Shot &shot, ObjectID *projectileID ) const
{
	const Object *source = shot.source;
	// OpenCNC (rules 4, E204 12-08, 8f-1: VET_PROJECTILE) a veteran shooter's own projectile (ra3VetProjectile; the normal one as before)
	Object *projectile = TheThingFactory->newObject( ra3VetProjectile( source, 0, getProjectileTemplate() ), source->getControllingPlayer()->getDefaultTeam() );
	projectile->setProducer( source );
	if (projectileID != nullptr)
		*projectileID = projectile->getID();
	ra3TellPowerOf( source, projectile );

	if (!m_ra3Projectiles.empty())
	{
		// OpenCNC (Red Alert 3, R5.10): several, each at its place
		launchRA3Projectiles( shot, source, projectile, &shot.lands, shot.at, shot.slot, shot.barrel, shot.victim );
		return;
	}
	ProjectileUpdateInterface *flight = nullptr;
	for (BehaviorModule **m = projectile->getBehaviorModules(); flight == nullptr && *m != nullptr; ++m)
		flight = (*m)->getProjectileUpdateInterface();
	if (flight == nullptr)
	{
		projectile->setPosition( &shot.lands );		// (one that only stands there)
		return;
	}
	const Bool astray = shot.missed || shot.strays > 0.0f;
	flight->projectileLaunchAtObjectOrPosition( astray ? nullptr : shot.victim, &shot.lands, source, shot.slot, shot.barrel, this,
		m_projectileExhausts[source->getVeterancyLevel()] );
	// OpenCNC (R11.2 (8)): what it was fired at, for its warheads with HitStoredTarget (RA3ProjectileEnd), whatever its scatter
	flight->setStoredTarget( shot.victimID() );
	ra3NoteOnItsWay( shot, 0, projectile->getID() );
	// (rules 4, round 24 D 24.10 (d), E1: only the original's request at an object carries its victim, +28) its end may count the stored
	// target as a direct hit (splashSpares) unless it went astray; (E269, BRIDGE_PART_VICTIM; R52A-4, 75A7B2-75A7D9, E2) a bridge's part
	// is direct whatever its scatter: the original's oddity, kept. GGC_RA3_BRIDGE_PART_VICTIM_OLD=1: as before
	flight->setDirectShot( shot.victim != nullptr && ( !astray || RA3ProjectileEnd::ra3BridgePartDirect( shot.victim ) ) );
}

//-------------------------------------------------------------------------------------------------
/** SHOT_NUGGETS (75A5D0, E1): a weapon with a projectile does each of its nuggets as it fires, in the data's order: a ProjectileNugget sends its
	projectile, any other acts there and then; where the projectile goes off its warhead acts, alone. Before (=1), Uprising's: its beam and
	its notices as it fires, the projectiles together, and all its other nuggets (Suppression, WeaponOCL) where each projectile goes off */
Bool RA3WeaponTemplate::ra3ShotNuggetsOn() const
{
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !m_ra3FromUprising && !isSet( GGC_LOGIC_ENV("GGC_RA3_SHOT_NUGGETS_OLD") ) &&
		!isSet( GGC_LOGIC_ENV("GGC_RA3_SHOT_ORDER_OLD") );
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponTemplate::hasAttackOffset( size_t which ) const
{
	return which < m_ra3Projectiles.size() && ( m_ra3Projectiles[which].m_x != 0.0f || m_ra3Projectiles[which].m_y != 0.0f );
}

//-------------------------------------------------------------------------------------------------
/** where the line from one place to another first goes into the ground (5DF5F0 asks the terrain's picture the same; here by the logic's heights,
	the same on every machine). Between the lines and the diagonals of its cells the ground is flat */
static Bool goesIntoGround( const Coord3D &from, const Coord3D &to, const Region3D &map, Coord3D &at )
{
	Coord3D way = to;
	way.sub( from );
	std::vector<Real> cuts( 1, 1.0f );
	auto cross = [&cuts]( Real start, Real length )
	{
		if (length == 0.0f)
			return;
		const Int last = REAL_TO_INT_CEIL( max( start, start + length ) / PATHFIND_CELL_SIZE_F );
		for (Int line = REAL_TO_INT_FLOOR( min( start, start + length ) / PATHFIND_CELL_SIZE_F ); line <= last; ++line)
		{
			const Real share = ( line * PATHFIND_CELL_SIZE_F - start ) / length;
			if (share > 0.0f && share < 1.0f)
				cuts.push_back( share );
		}
	};
	cross( from.x, way.x );
	cross( from.y, way.y );
	cross( from.x + from.y, way.x + way.y );
	cross( from.x - from.y, way.x - way.y );
	std::sort( cuts.begin(), cuts.end() );

	Real before = 0.0f, above = from.z - TheTerrainLogic->getGroundHeight( from.x, from.y );
	for (const Real share : cuts)
	{
		const Real x = from.x + way.x * share, y = from.y + way.y * share;
		if (x < map.lo.x || x > map.hi.x || y < map.lo.y || y > map.hi.y)
			return FALSE;		// (no ground beyond it)
		const Real now = from.z + way.z * share - TheTerrainLogic->getGroundHeight( x, y );
		if (above >= 0.0f && now < 0.0f)
		{
			const Real hit = before + ( share - before ) * above / ( above - now );
			at.set( from.x + way.x * hit, from.y + way.y * hit, from.z + way.z * hit );
			return TRUE;
		}
		before = share;
		above = now;
	}
	return FALSE;
}

/** ATTACK_OFFSET (776C30, 999A80, 51C160; E2 + E1): x along the way to the place, up or down with it, and y to its left, level; from the
	shooter's own place, as the shooter stands. Where that way goes into the ground, there; else, off the map with its border (5C6360), where it
	leaves it, in whole numbers, as high as it was. Before (=1): level, off the map too, at the height of the water or the ground */
static Coord3D offsetGoal( const Object &source, const Coord3D &place, Real x, Real y )
{
	const Coord3D from = *source.getPosition();
	Coord3D way = place, goal;
	way.sub( from );
	if (way.x * way.x + way.y * way.y + way.z * way.z > 0.0001f)
	{
		way.normalize();
		const Real level = sqrtf( way.x * way.x + way.y * way.y );
		const Real c = level != 0.0f ? way.x / level : 1.0f, s = level != 0.0f ? way.y / level : 0.0f;
		goal.set( from.x + way.x * x - s * y, from.y + way.y * x + c * y, from.z + way.z * x );
	}
	else
	{
		Vector3 v;
		Matrix3D::Transform_Vector( *source.getTransformMatrix(), Vector3( x, y, 0.0f ), &v );
		goal.set( v.X, v.Y, v.Z );
	}

	Region3D map;
	TheTerrainLogic->getExtentIncludingBorder( &map );
	Coord3D stopped;
	if (goesIntoGround( from, goal, map, stopped ))
		return stopped;
	if (map.lo.x < goal.x && goal.x < map.hi.x && map.lo.y < goal.y && goal.y < map.hi.y)
		return goal;
	ICoord2D one = { (Int)from.x, (Int)from.y }, two = { (Int)goal.x, (Int)goal.y }, start, end;
	IRegion2D within;
	within.lo.x = (Int)map.lo.x;
	within.lo.y = (Int)map.lo.y;
	within.hi.x = (Int)map.hi.x;
	within.hi.y = (Int)map.hi.y;
	if (ClipLine2D( &one, &two, &start, &end, &within ))
	{
		goal.x = (Real)end.x;
		goal.y = (Real)end.y;
		return goal;
	}
	goal.x = min( max( goal.x, (Real)within.lo.x ), (Real)within.hi.x );
	goal.y = min( max( goal.y, (Real)within.lo.y ), (Real)within.hi.y );
	return goal;
}

//-------------------------------------------------------------------------------------------------
/** 776A20 at an object, 776C30 at a place (E1, E2): the projectile of that ProjectileNugget (6F9C50: a veteran's own), made for the shooter's
	player and sent; none made without a template, and one that cannot fly is removed. SHOT_TEAM: of the shooter's own team (its +504, a team's
	TeamRelationMap, 84E750: every team that is one has it), else its player's own. Before (=1): always its player's own */
Object *RA3WeaponTemplate::launchNugget( const Shot &shot, size_t which, Object *victim, const Coord3D &place ) const
{
	const Object *source = shot.source;
	const RA3Projectile *own = which < m_ra3Projectiles.size() ? &m_ra3Projectiles[which] : nullptr;
	const ThingTemplate *normal = own != nullptr && which > 0 ? TheThingFactory->findTemplate( own->m_name, FALSE ) : getProjectileTemplate();
	const ThingTemplate *made = ra3VetProjectile( source, (Int)which, normal );
	if (made == nullptr || source->getControllingPlayer() == nullptr)
		return nullptr;

	Coord3D goal = place;
	if (hasAttackOffset( which ) && !isSet( GGC_LOGIC_ENV("GGC_RA3_ATTACK_OFFSET_OLD") ) && !Sage::tiberiumGame())
		goal = offsetGoal( *source, place, own->m_x, own->m_y );
	else if (hasAttackOffset( which ))
	{
		const Coord3D *from = source->getPosition();
		Coord3D way = place;
		way.sub( *from );
		way.z = 0.0f;
		if (way.length() < 1.0f)
			way.set( Cos( source->getOrientation() ), Sin( source->getOrientation() ), 0.0f );
		way.normalize();
		goal.x = from->x + way.x * own->m_x - way.y * own->m_y;
		goal.y = from->y + way.y * own->m_x + way.x * own->m_y;
		if (!TheTerrainLogic->isUnderwater( goal.x, goal.y, &goal.z ) && !TheTerrainLogic->isUnderwater( from->x, from->y, &goal.z ))
			goal.z = TheTerrainLogic->getGroundHeight( goal.x, goal.y );
	}

	Team *team = const_cast<Object *>( source )->getTeam();
	if (team == nullptr || isSet( GGC_LOGIC_ENV("GGC_RA3_SHOT_TEAM_OLD") ))
		team = source->getControllingPlayer()->getDefaultTeam();
	Object *projectile = TheThingFactory->newObject( made, team );
	projectile->setProducer( source );
	ProjectileUpdateInterface *flight = nullptr;
	for (BehaviorModule **m = projectile->getBehaviorModules(); flight == nullptr && *m != nullptr; ++m)
		flight = (*m)->getProjectileUpdateInterface();
	if (flight == nullptr)
	{
		TheGameLogic->destroyObject( projectile );
		return nullptr;
	}
	const Bool barrels = own != nullptr && own->m_barrelOverride >= 0 && !isSet( GGC_LOGIC_ENV("GGC_RA3_PROJ_BARREL_OVERRIDE_OLD") );
	flight->projectileLaunchAtObjectOrPosition( shot.astray() ? nullptr : victim, &goal, source, shot.slot,
		barrels ? own->m_barrelOverride : shot.barrel, this, m_projectileExhausts[source->getVeterancyLevel()] );
	flight->setStoredTarget( victim != nullptr ? victim->getID() : INVALID_ID );
	flight->setDirectShot( victim != nullptr );
	if (victim != nullptr)
		ra3NoteOnItsWay( shot, which, projectile->getID() );
	return projectile;
}

//-------------------------------------------------------------------------------------------------
/** 75A5D0's last part (E1). On its target when it still has one and the weapon affects it (713950): each nugget that takes it, but a projectile
	with an AttackOffset (6F9C30) not at all. Else each that takes the place: the shooter's own (DamageDealtAtSelfPosition), where it went
	astray, the point it aimed at. With ScatterIndependently and no target it is asked once whether it strays (6F9550), then each goes on from
	where the one before it went. (Not here: 713B70, a CRUSH_VEHICLE weapon's word to a target its nugget does not take; none in the data) */
void RA3WeaponTemplate::fireNuggets( const Shot &shot, ObjectID *projectileID ) const
{
	const Object *source = shot.source;
	const Bool atSelf = getDamageDealtAtSelfPosition();
	const Bool astray = shot.astray();
	Coord3D place = atSelf ? *source->getPosition() : astray ? shot.lands : shot.onKept ? shot.kept : *shot.at;
	Object *victim = atSelf || ( astray && !RA3ProjectileEnd::ra3BridgePartDirect( shot.victim ) ) ? nullptr : shot.victim;
	const Bool walks = victim == nullptr && m_ra3ScatterIndependently &&
		( m_scatterRadius > 0.0f || ( m_ra3HitPercentage < 1.0f && GameLogicRandomValueReal( 0.0f, 1.0f ) >= m_ra3HitPercentage ) );
	const Bool forced = firesByForce( source );
	if (victim != nullptr && !RA3WeaponEffectNugget::weaponTakes( *this, source, victim, forced ))
		victim = nullptr;

	RA3WeaponHitContext hit;
	hit.weapon = this;
	hit.sourceID = source->getID();
	hit.primaryVictimID = victim != nullptr ? victim->getID() : INVALID_ID;
	hit.isForcedAttack = forced;
	hit.bonus = &shot.bonus;
	size_t projectiles = 0;
	for (const RA3WeaponEffectNugget *nugget : m_nuggets)
	{
		if (walks)
			place = ra3StrayedFrom( place );
		hit.impactPos = victim != nullptr ? shot.at : &place;
		const size_t which = projectiles;
		if (nugget->isProjectile())
			++projectiles;
		if (victim != nullptr ? !nugget->takes( hit, victim ) : !nugget->takesPlace( hit ))
			continue;
		if (!nugget->isProjectile())
		{
			const std::vector<const RA3WeaponEffectNugget *> alone( 1, nugget );
			if (dynamic_cast<const RA3ActivateLaserNugget *>( nugget ) == nullptr)	// (its beam is lit once, by runAll)
				RA3WeaponEffectNugget::fireAll( this, alone, source, victim, hit.impactPos, shot.bonus );
			RA3WeaponEffectNugget::runAll( this, alone, nullptr, hit );
			continue;
		}
		if (victim != nullptr && hasAttackOffset( which ))
			continue;
		const Object *sent = launchNugget( shot, which, victim, victim == nullptr ? place : astray ? shot.lands : *shot.at );
		if (sent != nullptr && projectileID != nullptr && *projectileID == INVALID_ID)
			*projectileID = sent->getID();
	}
}

//-------------------------------------------------------------------------------------------------
/** one shot (75A5D0, 75BD90; E1): its nuggets hear of it, its FX and FireOCL, then where it lands, then the hit or the projectile. The frame
	its hit is due; 0: none, or a projectile brings it */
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
	if (sourceObj == nullptr || ( victimObj == nullptr && victimPos == nullptr ))
		return 0;
	Shot shot = { sourceObj, victimObj, victimPos, bonus, wslot, specificBarrelToUse, isProjectileDetonation };
	shot.weapon = firingWeapon;
	const RA3DrawnShot drawn( firingWeapon != nullptr && victimObj != nullptr && RA3Weapon::orNone( firingWeapon ).ra3MarkTo( nullptr ) != INVALID_ID ?
		this : nullptr );
	shot.exact = ra3ShotNuggetsOn() && !isProjectileDetonation;
	const Real distSqr = aimShot( shot );
	if (!shotReaches( shot, distSqr, ignoreRanges ))
		return 0;

	// SHOT_ORDER (75A5D0, E1): whether it goes astray, then what is seen of it, then its effects, which know its target only when it does not go
	// astray and does not act at the shooter (DamageDealtAtSelfPosition). Uprising's was not read. Before (=1): the effects at the target
	// itself first, then what is seen, then the miss
	const char *orderOld = GGC_LOGIC_ENV("GGC_RA3_SHOT_ORDER_OLD");
	const Bool ordered = RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !m_ra3FromUprising && !( orderOld != nullptr && orderOld[0] == '1' );
	if (ordered)
		strayShot( shot );
	else if (!shot.detonation)
		RA3WeaponEffectNugget::fireAll( this, m_nuggets, sourceObj, victimObj, shot.at, bonus );
	drawShot( shot, firingWeapon );
	if (!shot.detonation && m_ra3NuggetsGiven && getProjectileTemplate() != nullptr && ra3ShotNuggetsOn())
	{
		ObjectID sent = INVALID_ID;
		fireNuggets( shot, &sent );
		if (projectileID != nullptr)
			*projectileID = sent;
		return 0;
	}
	if (ordered && !shot.detonation)
	{
		const Bool atSelf = getDamageDealtAtSelfPosition();
		RA3WeaponEffectNugget::fireAll( this, m_nuggets, sourceObj, atSelf || shot.astray() ? nullptr : victimObj,
			atSelf ? sourceObj->getPosition() : shot.astray() ? &shot.lands : shot.at, bonus );
	}
	const VeterancyLevel level = sourceObj->getVeterancyLevel();
	if (const ObjectCreationList *made = shot.detonation ? getProjectileDetonationOCL( level ) : getFireOCL( level ))
		ObjectCreationList::create( made, sourceObj, nullptr );

	if (!ordered)
		strayShot( shot );
	if (shot.detonation || getProjectileTemplate() == nullptr)
		return strikeShot( shot, inflictDamage );
	launchShot( shot, projectileID );
	return 0;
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

						if ((affects & WEAPON_DOESNT_AFFECT_AIRBORNE) != 0 && RA3ObjectExtension::isAirborne( curVictim ))	// (713950)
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
/// (79F930, 79F9F0, E1) a weapon made for one shot: marked, its clip full, fired, gone
template< class Mark, class Fire >
static void fireOnce( Weapon *weapon, const Object *source, Mark mark, Fire fire )
{
	mark( weapon );
	weapon->loadAmmoNow( source );
	fire( *weapon );
	deleteInstance( weapon );
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponTemplateStore::handleProjectileDetonation(const WeaponTemplate* wt, const Object *source, const Coord3D* pos, WeaponBonusConditionFlags extraBonusFlags, Bool inflictDamage )
{
	// OpenCNC (rules 4, E222 12-12, 10'-b TW1) a temporary weapon (Weapon::ra3TempDrawsOn)
	auto temporary = []( Weapon *w ) { if (RA3Weapon *own = RA3Weapon::of( w )) own->ra3SetTemp(); };
	fireOnce( allocateNewWeapon( wt, PRIMARY_WEAPON ), source, temporary,
		[&]( Weapon &w ) { w.fireProjectileDetonationWeapon( source, pos, extraBonusFlags, inflictDamage ); } );
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponTemplateStore::createAndFireTempWeapon(const WeaponTemplate* wt, const Object *source, const Coord3D* pos)
{
	if (wt != nullptr)	// OpenCNC (rules 4, E222 12-12, 10'-b TW1 / R50-28) temporary, unless StrafeAreaUpdate's; an ability's
		fireOnce( allocateNewWeapon( wt, PRIMARY_WEAPON ), source, [source]( Weapon *w ) { ra3MarkTempWeapon( w, source ); },
			[&]( Weapon &w ) { w.fireWeapon( source, pos ); } );
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponTemplateStore::createAndFireTempWeapon(const WeaponTemplate* wt, const Object *source, Object *target)
{
	if (wt != nullptr)	// OpenCNC (rules 4, E222 12-12, 10'-b TW1 / R50-28) temporary, unless StrafeAreaUpdate's; an ability's
		fireOnce( allocateNewWeapon( wt, PRIMARY_WEAPON ), source, [source]( Weapon *w ) { ra3MarkTempWeapon( w, source ); },
			[&]( Weapon &w ) { w.fireWeapon( source, target ); } );
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponTemplateStore::createAndForceFireTempWeapon(const WeaponTemplate* wt, const Object *source, Object *target)
{
	if (wt != nullptr)	// OpenCNC (rules 4, E222 12-12, 10'-b TW1 / R50-28) temporary, unless StrafeAreaUpdate's; an ability's
		fireOnce( allocateNewWeapon( wt, PRIMARY_WEAPON ), source, [source]( Weapon *w ) { ra3MarkTempWeapon( w, source ); },
			[&]( Weapon &w ) { w.forceFireWeaponAt( source, target ); } );
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponTemplateStore::createAndForceFireTempWeapon(const WeaponTemplate* wt, const Object *source, const Coord3D* pos)
{
	if (wt != nullptr)	// OpenCNC (rules 4, E222 12-12, 10'-b TW1 / R50-28) temporary, unless StrafeAreaUpdate's; an ability's
		fireOnce( allocateNewWeapon( wt, PRIMARY_WEAPON ), source, [source]( Weapon *w ) { ra3MarkTempWeapon( w, source ); },
			[&]( Weapon &w ) { w.forceFireWeapon( source, pos ); } );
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
/** what is due of the damage that is no record of its victim's body (those: 78E360, ra3DeliverRecords). None in Red Alert 3: a shot without a projectile hits
	as it is fired (75A5D0, E1; the importer gives it no WeaponSpeed) and a nugget's delay makes records (75B330). Command & Conquer 3's, and the ones of
	GGC_RA3_SPEED_OLD, GGC_RA3_DELAY_VICTIMS_OLD, GGC_RA3_DELAY_RECORD_OLD and GGC_RA3_DELAY_RECORD_PHASE_OLD */
void RA3WeaponTemplateStore::update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	for (std::list<DelayedDamage>::iterator next = m_delayed.begin(); next != m_delayed.end(); )
	{
		if (next->m_ra3Record || now < next->m_delayDamageFrame)
		{
			++next;
			continue;
		}
		ra3DealDelayed( *next );		// (it may queue more, at the end)
		next = m_delayed.erase( next );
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
	m_delayed.back().m_ra3Order = ra3TakeOrder();
}

/// (78E360) counted down once a frame, due below 0: T frames after the hit in the frame F + T + 1
void RA3WeaponTemplateStore::ra3TakeDueRecords( UnsignedInt now )
{
	for (std::list<DelayedDamage>::iterator next = m_delayed.begin(); next != m_delayed.end(); )
	{
		const std::list<DelayedDamage>::iterator record = next++;
		if (record->m_ra3Record && now > record->m_delayDamageFrame)
			m_due.splice( m_due.end(), m_delayed, record );
	}
}

void RA3WeaponTemplateStore::ra3DeliverRecordsTo( const Object *victim, UnsignedInt after, UnsignedInt upTo )
{
	for (const DelayedDamage &due : m_due)
	{
		if ((after != 0 && due.m_ra3Order <= after) || due.m_ra3Order > upTo)
			continue;
		std::vector<RA3FixedVictim> his;
		Bool any = FALSE;
		for (const RA3FixedVictim &v : due.m_ra3Fixed)
			if (v.id == INVALID_ID || v.id == victim->getID())	// (INVALID_ID: the mark of the nugget it is of)
			{
				his.push_back( v );
				any = any || v.id != INVALID_ID;
			}
		if (!any)
			continue;
		DelayedDamage one = due;
		one.m_ra3Fixed.swap( his );
		if (RA3WeaponVictims::ra3DelayRecordLog())
			fprintf( stderr, "[delayrec] f%u deliver %s to %u: hit at f%u, due f%u\n", TheGameLogic->getFrame(),
				one.m_delayedWeapon != nullptr ? one.m_delayedWeapon->getName().str() : "-", (unsigned)victim->getID(), one.m_ra3HitFrame, one.m_delayDamageFrame );
		ra3DealDelayed( one );
	}
}

void RA3WeaponTemplateStore::ra3DeliverOtherRecords()
{
	std::list<DelayedDamage> due;
	due.swap( m_due );
	for (const DelayedDamage &d : due)
		if (d.m_ra3Fixed.empty())
			ra3DealDelayed( d );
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
	XferVersion currentVersion = 2;		// 2: the order they were made in
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	if (version >= 2)
		xfer->xferUnsignedInt( &m_ra3LastOrder );
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	UnsignedInt count = (UnsignedInt)m_delayed.size();
	xfer->xferUnsignedInt( &count );
	// one record: its weapon by name (the store's), where, when, who, the bonus, the projectile's end (R11.2 (8)), the victims fixed at the
	// hit (8f-2 DELAY_VICTIMS: the nugget as its index in the delayed weapon's nuggets, -1 none) and what the hit fixed of each (DELAY_RECORD)
	auto one = [xfer, loading, version, this]( DelayedDamage &d )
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
		if (version >= 2)
			xfer->xferUnsignedInt( &d.m_ra3Order );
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
	weapon->m_ra3SpeedLow = SageBinaryBinder::velocityToPerFrame(item.ra3SpeedLow);
	weapon->m_ra3SpeedHigh = SageBinaryBinder::velocityToPerFrame(item.ra3SpeedHigh);
	weapon->m_ra3SpeedAsWritten = SageBinaryBinder::velocityToPerFrame(item.ra3SpeedAsWritten);
	weapon->m_ra3SpeedDrawn = item.ra3SpeedDrawn ? TRUE : FALSE;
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
		weapon->m_ra3IgnoreEnclosure = item.ra3IgnoreEnclosure ? TRUE : FALSE;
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
		weapon->m_ra3AimAside = item.ra3AimAside;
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
		if (!item.ra3FireVeteranFX.empty() && TheSageFXListStore != nullptr)
			weapon->m_ra3FireVeteranFX = TheSageFXListStore->findFXList(item.ra3FireVeteranFX.c_str());
		weapon->m_ra3CountsAsName.set(item.ra3CountsAsWeapon.c_str());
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
	// CHOICE_STATUS: Red Alert 3 asks them (6FEB30) of every weapon it chooses among or may attack with (79B8D0, 712FE0, 79A620; E1), whatever
	// CheckStatusFlagsInRangeChecks says. Before (=1, and Command & Conquer 3's and Kane's Wrath's): only with it
	const char *always = GGC_LOGIC_ENV("GGC_RA3_CHOICE_STATUS_OLD");
	if (RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(always != nullptr && always[0] == '1'))
		return ra3FiringStatusAllows( source );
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
/// AFFECTS_NEUTRAL: 713950 -> 6F9410 asks NEUTRALS of a weapon for a neutral as it asks ENEMIES for an enemy; a MINE that is IMMOBILE is taken
/// whoever's it is. Before (=1): never asked, so an ENEMIES weapon took a neutral
static Bool ra3AffectsNeutralOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AFFECTS_NEUTRAL_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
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
		// AFFECTS_WHOLE (747260 -> 713950, E1): all of 713950, as where it hits: no projectile without PROJECTILES, any MINE that is IMMOBILE, a
		// TARGETABLE thing, a wall with IGNORE_WALL_RELATIONSHIP. Before (=1), Uprising's: the part below
		const char *wholeOld = GGC_LOGIC_ENV("GGC_RA3_AFFECTS_WHOLE_OLD");
		if (!affectsOld && depth == 0 && source && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !m_ra3FromUprising &&
				!(wholeOld != nullptr && wholeOld[0] == '1'))
		{
			if (!RA3WeaponEffectNugget::weaponTakes(*this, source, victim, forced))
				return TRUE;
		}
		else if (!affectsOld && depth == 0 && source)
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
			if (!forced && source != victim && r == NEUTRAL && !(affects & WEAPON_AFFECTS_NEUTRALS) &&
				!(victim->isKindOf(KINDOF_MINE) && victim->isKindOf(KINDOF_IMMOBILE)) && ra3AffectsNeutralOn())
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
