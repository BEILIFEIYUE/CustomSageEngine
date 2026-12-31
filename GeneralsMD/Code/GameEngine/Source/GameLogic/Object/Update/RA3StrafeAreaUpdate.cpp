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

#include "PreRTS.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include "GameLogic/Module/RA3StrafeAreaUpdate.h"
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"
#include "GameLogic/Module/RA3StrafeChooser.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/Module/RA3RunOffMapBehavior.h"
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include <cmath>
#include <cstdio>	// CustomSageEngine (rules 4, E203 12-07, 8c BOMBARD_DRAW) its [drawenter] log
#include <set>
#include "WWMath/DetMath.h"	// CustomSageEngine (M1): the logic's transcendental functions
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "Common/GlobalData.h"	// CustomSageEngine (rules 4, E146 12-04) the curve's switch
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3ShapeTest.h"	// CustomSageEngine (rules 4, E212 12-08, 9-5) the chooser's SPHERE
#include "Common/StateMachine.h"	// CustomSageEngine (rules 4, E224 12-11, L1 SQUEEZE_KILL) the victim's machine reset when it is let go
#include "Common/ThingFactory.h"	// (E224) the arm objects
#include "GameLogic/RA3Locomotor.h"	// (E224) the pull's speed factor
#include "GameLogic/RA3Mover.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include <algorithm>	// (E224) the waiting list's sort
#include "Common/Player.h"	// CustomSageEngine (rules 4, E241 12-13, BOMBARD_PLAYER_STORE) the player's store
#include "Common/GameState.h"	// CustomSageEngine (rules 4, E257 12-14, STORE_CONSUME) no store taken while a save is loaded
#include "GameLogic/Module/RA3AttachUpdate.h"	// (E257, SUCK_DESTROY) what is attached to a lifted object goes with it
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"

namespace
{
void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

Real groundUnder(const Coord3D &p)
{
	return TheTerrainLogic->getGroundHeight(p.x, p.y);
}

} // namespace

static Real ra3Step6FAF10(Real d, Real speed, Real delta, Real time, Real easing)
{
	const Real left = fabs(d);
	Real v = speed;
	if (easing >= 0.0f)
	{
		const Real most = (easing < 1.0f ? easing : 1.0f) * left;
		if (most < v)
			v = most;
	}
	if (v == 0.0f || left <= delta)
	{
		Real frames = ceilf(time * 15.0f);
		if (frames <= 0.0001f)
			frames = 1.0f;
		return d / frames;
	}
	return d < 0.0f ? -v : v;
}


// ================================================================================================
// RA3StrafeAreaUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3StrafeAreaUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Weapon", INI::parseAsciiString, nullptr, offsetof(RA3StrafeAreaUpdateModuleData, m_weaponName) },
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3StrafeAreaUpdateModuleData, m_radius) },
		{ "PreattackDistance", INI::parseReal, nullptr, offsetof(RA3StrafeAreaUpdateModuleData, m_preattackDistance) },
		{ "UseTargetChooser", INI::parseBool, nullptr, offsetof(RA3StrafeAreaUpdateModuleData, m_useTargetChooser) },
		{ "ChooserFilter", parseFilter, nullptr, offsetof(RA3StrafeAreaUpdateModuleData, m_chooserFilter) },
		{ "RandomPositionOnOverflow", INI::parseBool, nullptr, offsetof(RA3StrafeAreaUpdateModuleData, m_randomPositionOnOverflow) },
		{ "RA3FleeStraightAhead", INI::parseBool, nullptr, offsetof(RA3StrafeAreaUpdateModuleData, m_ra3FleeStraightAhead) },	// (rules 4, E133 12-01)
		// CustomSageEngine (rules 4, E212 12-08, 9-5 STRAFE_DIVE) MinRadius, DivingFloor, TargetJitterOffset (the importer's)
		{ "RA3MinRadius", INI::parseReal, nullptr, offsetof(RA3StrafeAreaUpdateModuleData, m_ra3MinRadius) },
		{ "RA3DivingFloor", INI::parseReal, nullptr, offsetof(RA3StrafeAreaUpdateModuleData, m_ra3DivingFloor) },
		{ "RA3JitterOffset", INI::parseReal, nullptr, offsetof(RA3StrafeAreaUpdateModuleData, m_ra3JitterOffset) },
		// CustomSageEngine (rules 4, E236 12-12, L5 9-5 STRAFE_NOIDLE) Options' CANNOT_IDLE (the importer's)
		{ "RA3CannotIdle", INI::parseBool, nullptr, offsetof(RA3StrafeAreaUpdateModuleData, m_ra3CannotIdle) },
		{ "RA3ShotsPerFrame", INI::parseInt, nullptr, offsetof(RA3StrafeAreaUpdateModuleData, m_ra3ShotsPerFrame) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3StrafeAreaUpdate::RA3StrafeAreaUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_phase(IDLE), m_dirX(1), m_dirY(0), m_height(0), m_speed(1), m_index(0), m_fleeFrames(0)
{
	m_center.zero();
	m_ra3Flee = FALSE;	// (rules 4, E133 12-01)
	m_ra3FleeAt.zero();
	m_aim.zero();
	m_ra3Start.zero();	// (rules 4, E212 12-08)
	m_ra3PullStart.zero();
	m_ra3Height = 0.0f;
	m_ra3Fired = FALSE;
	m_ra3FirePending = FALSE;	// (rules 4, E247 12-13)
	m_shotAt.zero();
	setWakeFrame(getObject(), waitsAwake() ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER);
}

/// (724BB4: from the next frame on; 6F6757: with nothing to do it looks again in the next, E2) so its place among the updates is its module's, which says
/// which of two planes asks first in the same frame. CSE_RA3_FIRST_WAKE_OLD=1: it sleeps till it is sent, then comes last
Bool RA3StrafeAreaUpdate::waitsAwake()
{
	return ownFlight() && RA3ObjectExtension::looksWhenMade();
}

//-------------------------------------------------------------------------------------------------
RA3StrafeAreaUpdate::~RA3StrafeAreaUpdate()
{
	deleteInstance( m_weapon );
}

//-------------------------------------------------------------------------------------------------
RA3StrafeAreaUpdate *RA3StrafeAreaUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3StrafeAreaUpdate");
	return obj ? static_cast<RA3StrafeAreaUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E133 12-01, BTN-2's logic half: r44_result_A-cont 8.4) see RA3PlayerPowers.h: 85BC70 as read (E2): b
	strictly inside; d = b - a; |dx| >= 1e-4 and |dy| > 1e-4: r = dx / dy, q = dy / dx, dy > 0 the top (x = (hi.y - b.y) r + b.x
	within [lo.x, hi.x]), dx > 0 the right, dy < 0 the bottom, dx < 0 the left, none: FALSE; |dy| <= 1e-4: |dx| > 1e-4 -> (dx <= 0 ?
	lo.x : hi.x, a.y), else FALSE; |dx| < 1e-4: |dy| >= 1e-4 -> (a.x, dy <= 0 ? lo.y : hi.y), else FALSE */
//-------------------------------------------------------------------------------------------------
Bool RA3StrafeAreaUpdate::ra3ClipRayToPlayable(Coord3D *out, const Coord3D &a, const Coord3D &b)
{
	if (out == nullptr || TheTerrainLogic == nullptr)
		return FALSE;
	Region3D ext;
	TheTerrainLogic->getMaximumPathfindExtent(&ext);		// (5C61A0, E1: what all the map's boundaries hold together)
	const Real lox = ext.lo.x, loy = ext.lo.y, hix = ext.hi.x, hiy = ext.hi.y;
	auto hit = [out](Real x, Real y) -> Bool
	{
		out->set(x, y, TheTerrainLogic->getGroundHeight(x, y));
		return TRUE;
	};
	if (!(b.x > lox && hix > b.x && b.y > loy && hiy > b.y))
		return FALSE;
	const Real dx = b.x - a.x, dy = b.y - a.y;
	if (fabsf(dx) >= 1e-4f)
	{
		if (fabsf(dy) > 1e-4f)
		{
			const Real r = dx / dy, q = dy / dx;
			if (dy > 0.0f)
			{
				const Real x = (hiy - b.y) * r + b.x;
				if (x >= lox && hix >= x)
					return hit(x, hiy);
			}
			if (dx > 0.0f)
			{
				const Real y = (hix - b.x) * q + b.y;
				if (y >= loy && hiy >= y)
					return hit(hix, y);
			}
			if (dy < 0.0f)
			{
				const Real x = (loy - b.y) * r + b.x;
				if (x >= lox && hix >= x)
					return hit(x, loy);
			}
			if (dx < 0.0f)
			{
				const Real y = (lox - b.x) * q + b.y;
				if (y >= loy && hiy >= y)
					return hit(lox, y);
			}
			return FALSE;
		}
		if (fabsf(dx) > 1e-4f)
			return hit(dx <= 0.0f ? lox : hix, a.y);
		return FALSE;
	}
	if (fabsf(dy) >= 1e-4f)
		return hit(a.x, dy <= 0.0f ? loy : hiy);
	return FALSE;
}

Bool RA3StrafeAreaUpdate::s_ra3PathLineMade = FALSE;	// (rules 4, E133 12-01)

//-------------------------------------------------------------------------------------------------
Bool RA3StrafeAreaUpdate::ra3DiveOn()
{
	// CustomSageEngine (rules 4, E212 12-08, the 12-07 order's 9-5: R48B-4 fsq48 4-6, E1)
	const char *v = CSE_LOGIC_ENV("CSE_RA3_STRAFE_DIVE_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool RA3StrafeAreaUpdate::ra3ChooserOn()
{
	// CustomSageEngine (rules 4, E212 12-08, the 12-07 order's 9-5: R48B-4 fsq48 3, E1)
	const char *v = CSE_LOGIC_ENV("CSE_RA3_STRAFE_CHOOSER_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool RA3StrafeAreaUpdate::ra3SquadOn()
{
	// CustomSageEngine (rules 4, E259 12-14, the fourth cycle's no. 9 STRAFE_SQUAD: R51-74 = R51TE-1..-3, E3)
	const char *v = CSE_LOGIC_ENV("CSE_RA3_STRAFE_SQUAD_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
// CustomSageEngine (rules 4, E270 12-16, the fifth cycle's no. 6: R52-26 = R52B-2 / -3 / -4) see the header; each under STRAFE_SQUAD's new way
Bool RA3StrafeAreaUpdate::s_ra3SecondaryMade = FALSE;

Bool RA3StrafeAreaUpdate::ra3SquadWorldOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_STRAFE_INTER_WORLD_OLD");
	return ra3SquadOn() && !(v != nullptr && v[0] == '1');
}

Bool RA3StrafeAreaUpdate::ra3SquadClaimOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_STRAFE_CLAIM_OLD");
	return ra3SquadOn() && !(v != nullptr && v[0] == '1');
}

namespace
{
/// CustomSageEngine (rules 4, E212 12-08, 9-5) CSE_RA3_STRAFE_LOG=1: [ra3strafe] (prints only; diag/e212/tools/chkstrafe.py)
Bool ra3StrafeLog()
{
	static const Bool on = getenv("CSE_RA3_STRAFE_LOG") && getenv("CSE_RA3_STRAFE_LOG")[0] == '1';
	return on;
}

} // namespace

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E236 12-12, the third cycle's L5 9-5 STRAFE_NOIDLE: R50-18 = R50D-36; 721AD0 = the AI's command 5 "stop" (its vt+140):
	* 721B15 finds the module by the name "StrafeAreaUpdate" (6DD950), 721B3A `mov ecx,[eax+34h]; shr ecx,3; not cl; test cl,1`: with
	* Options bit 3 CANNOT_IDLE it returns at once, no idle, no command bits cleared; the bit's only reader (a scan of the .text), E2) the
	* Final Squadron's planes (JapanFinalSquadronAircraft: CANNOT_IDLE, selectable) fly on when told to stop. A Red Alert 3 game of rules 4,
	* CSE_RA3_STRAFE_NOIDLE_OLD not 1. (E260 12-14, the 51st round's: R51-59 = R51E-95, every stop (command 5: 54B0A0's 57 callers, the
	* scripts' 590E11 and the dash's 7C8B60 among them, and 7AF220) goes through 787500 -> the AI's vt+140 = 721AD0, E2 + E1: our one gate at
	* AICMD_IDLE (AIUpdate.cpp) takes every source, made final) */
//-------------------------------------------------------------------------------------------------
Bool RA3StrafeAreaUpdate::ra3IgnoresIdle(const Object *obj)
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_STRAFE_NOIDLE_OLD");
	if (old != nullptr && old[0] == '1')
		return FALSE;
	const RA3StrafeAreaUpdate *u = of(obj);
	if (u == nullptr || !u->getRA3StrafeAreaUpdateModuleData()->m_ra3CannotIdle)
		return FALSE;
	if (ra3StrafeLog())
		fprintf(stderr, "[ra3strafe] frame %u plane %u stop not taken (CANNOT_IDLE)\n", TheGameLogic->getFrame(), (unsigned)obj->getID());
	return TRUE;
}

#include "RA3StrafeAreaUpdateOld.inl"

//-------------------------------------------------------------------------------------------------
/// 1.12's way: CSE_RA3_STRAFE_FLIGHT_OLD=1: the bodies of RA3StrafeAreaUpdateOld.inl
Bool RA3StrafeAreaUpdate::ownFlight()
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_STRAFE_FLIGHT_OLD" );
	return TheGlobalData->m_ra3Only && !Sage::tiberiumGame() && RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

static Real flatDistance( const Coord3D &a, const Coord3D &b )
{
	return sqrtf( ( a.x - b.x ) * ( a.x - b.x ) + ( a.y - b.y ) * ( a.y - b.y ) );
}

/// a model condition of Red Alert 3's by its name
static void setLook( Object *obj, const char *name, Bool on )
{
	const Int bit = ModelConditionFlags::getSingleBitFromName( name );
	if( bit < 0 )
		return;
	if( on )
		obj->setModelConditionState( (ModelConditionFlagType)bit );
	else
		obj->clearModelConditionState( (ModelConditionFlagType)bit );
}

static RA3Locomotor *flightOf( Object *obj )
{
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	if( ai != nullptr && !ai->hasCurLocomotor() )
		ai->chooseLocomotorSet( LOCOMOTORSET_NORMAL );
	return ai != nullptr ? ai->getRA3CurLocomotor() : nullptr;
}

//-------------------------------------------------------------------------------------------------
/** (740DF0, 6F69C0, E1) it is sent at its point `aim`; the place all of its squad is sent at is `center`. Afterwards it goes on to where the line from
	* here through its point leaves the map (FLEE_STRAIGHT_AHEAD), else to the point of the edge nearest its point. With
	* DO_NOT_AVOID_TALLBUILDING and its point at a tall building (6A2A70) it flies into that instead, with the status of that name on */
void RA3StrafeAreaUpdate::strafe( const Coord3D &center, const Coord3D &aim, Real dirX, Real dirY, Real height, Int index, const Coord3D *from )
{
	Object *obj = getObject();
	if( !ownFlight() || flightOf( obj ) == nullptr )
	{
		strafeOld( center, aim, dirX, dirY, height, index, from );
		return;
	}
	m_center = center;
	m_aim = aim;
	if( !getRA3StrafeAreaUpdateModuleData()->m_ra3FleeStraightAhead || !ra3ClipRayToPlayable( &m_ra3FleeAt, *obj->getPosition(), aim ) )
		m_ra3FleeAt = TheTerrainLogic->findClosestEdgePoint( &aim );
	obj->setOrientation( DETMATH_atan2f( dirY, dirX ) );
	m_flight = COMING;
	const Object *into = getRA3StrafeAreaUpdateModuleData()->m_ra3IntoTallBuildings && RA3Pathfinder::get() != nullptr ?
		RA3Pathfinder::get()->ra3TallBuildingAtEnd( *obj->getPosition(), m_aim ) : nullptr;
	m_into = into != nullptr ? into->getID() : INVALID_ID;
	if( into != nullptr )
	{
		m_flight = INTO_IT;
		RA3WeaponStatuses::set( obj, "DO_NOT_AVOID_TALLBUILDING", TRUE );
	}
	obj->getAI()->aiMoveToPosition( &m_aim, CMD_FROM_AI );
	setWakeFrame( obj, UPDATE_SLEEP_NONE );
}

//-------------------------------------------------------------------------------------------------
/// the weapon it has for as long as it lives (7020A0): its rounds and its times are kept from shot to shot
RA3Weapon *RA3StrafeAreaUpdate::ownWeapon()
{
	const AsciiString &name = getRA3StrafeAreaUpdateModuleData()->m_weaponName;
	const WeaponTemplate *what = m_weapon == nullptr && name.isNotEmpty() ? TheWeaponStore->findWeaponTemplate( name ) : nullptr;
	if( what != nullptr )
	{
		m_weapon = TheWeaponStore->allocateNewWeapon( what, PRIMARY_WEAPON );
		m_weapon->loadAmmoNow( getObject() );
	}
	return RA3Weapon::of( m_weapon );
}

//-------------------------------------------------------------------------------------------------
/// (6F66D0, E1) every frame, while it lives: first its weapon, what it was told the frame before; then where it is on its way
UpdateSleepTime RA3StrafeAreaUpdate::update()
{
	Object *obj = getObject();
	const Bool waits = m_flight == NOT_OWN && m_phase == IDLE && waitsAwake();
	if( m_flight == NOT_OWN && !waits )
		return updateOld();
	if( obj->isEffectivelyDead() || obj->getAI() == nullptr || m_flight == GONE )
		return UPDATE_SLEEP_FOREVER;
	if( m_ra3FirePending )
	{
		m_ra3FirePending = FALSE;
		shoot();
	}
	switch( m_flight )
	{
		case COMING:
			comes();
			break;
		case OVER_IT:
			strafes();
			break;
		case CLIMBING:
			climbs();
			break;
		case LEAVING:
			leaves();
			break;
		case INTO_IT:
			fliesInto();
			break;
		case HITS_IT:
			hits();
			break;
		default:
			break;
	}
	return m_flight == GONE ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/// (799BD0, E1) within PreattackDistance of its point: it attacks, IS_ATTACKING; a target chooser gives it another point
void RA3StrafeAreaUpdate::comes()
{
	Object *obj = getObject();
	if( getRA3StrafeAreaUpdateModuleData()->m_preattackDistance < flatDistance( *obj->getPosition(), m_aim ) )
		return;
	setLook( obj, "ATTACKING", TRUE );
	RA3WeaponStatuses::set( obj, "IS_ATTACKING", TRUE );
	m_flight = OVER_IT;
	m_ra3Start = *obj->getPosition();
	Object *victim = nullptr;
	ra3SeedChoice( m_aim, victim );
}

//-------------------------------------------------------------------------------------------------
/** (799CC0, 6F6830, 6F6780, E1) it dives, half a wave over the way from PreattackDistance to Radius, down to DivingFloor. Its weapon, ready and in reach
	* (from the middle, or less its own radius, on the ground; not nearer than MinimumAttackRange unless it fights for a building), is told of the point, up to
	* half TargetJitterOffset off each way (two draws), on the water or the ground; it fires in the next frame. Within Radius of its point, or past it and
	* nearer its way out: it goes there. (SecondaryWeaponName, fired in the same frame: in no data) */
void RA3StrafeAreaUpdate::strafes()
{
	const RA3StrafeAreaUpdateModuleData *d = getRA3StrafeAreaUpdateModuleData();
	Object *obj = getObject();
	const Coord3D pos = *obj->getPosition();
	const Real away = flatDistance( pos, m_aim );
	RA3Locomotor *flight = flightOf( obj );
	if( d->m_ra3DivingFloor > 0.0001f && flight != nullptr )
	{
		flight->restorePreferredHeightFromTemplate();
		const Real half = ( flight->getRA3SpeedHeightOffset() + flight->getPreferredHeight() - d->m_ra3DivingFloor ) * 0.5f;
		const Real wave = DETMATH_cosf( flatDistance( pos, m_ra3Start ) * PI / ( d->m_preattackDistance - d->m_radius ) );
		flight->setPreferredHeight( wave * half + half + d->m_ra3DivingFloor );
	}

	RA3Weapon *weapon = ownWeapon();
	if( weapon != nullptr && !m_ra3FirePending && weapon->getStatus() == READY_TO_FIRE )
	{
		const Real off = weapon->ra3Template()->isRA3UseCenterForRangeCheck() ? away : std::max( away - obj->getGeometryInfo().getBoundingCircleRadius(), 0.0f );
		const Real reach = weapon->getRA3Reach( obj, m_aim.z - pos.z ) - 5.0f;
		// (+132, bit 7: the status 39. No weapon of a plane that strafes has a MinimumAttackRange)
		const Real least = RA3WeaponStatuses::isOn( obj, "CONTESTING_BUILDING" ) ? 0.0f : std::max( weapon->ra3Template()->getMinimumAttackRange() - 5.0f, 0.0f );
		if( least * least - 1.0f <= off * off && reach * reach >= off * off )
		{
			m_shotAt = m_aim;
			const Real jitter = d->m_ra3JitterOffset;
			if( jitter > 0.0001f )
			{
				m_shotAt.x += GameLogicRandomValueReal( 0.0f, jitter ) - jitter * 0.5f;
				m_shotAt.y += GameLogicRandomValueReal( 0.0f, jitter ) - jitter * 0.5f;
			}
			Real water = 0.0f;
			// (799CC0, E1) the water's top, else the ground or the deck of the bridge it is on. CSE_RA3_CURVE_DECK_OLD=1: a bridge does not count
			if( TheTerrainLogic->isUnderwater( m_shotAt.x, m_shotAt.y, &water ) )
				m_shotAt.z = water;
			else if( RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_CURVE_DECK_OLD") ) )
				m_shotAt.z = TheTerrainLogic->getLayerHeight( m_shotAt.x, m_shotAt.y, TheTerrainLogic->getHighestLayerForDestination( &m_shotAt, TRUE ) );
			else
				m_shotAt.z = groundUnder( m_shotAt );
			m_ra3FirePending = TRUE;
		}
	}

	const Real facing = obj->getOrientation();
	const Bool past = DETMATH_cosf( facing ) * ( pos.x - m_aim.x ) + DETMATH_sinf( facing ) * ( pos.y - m_aim.y ) >= 0.0f;
	if( d->m_radius <= away && !( away > flatDistance( pos, m_ra3FleeAt ) && past ) )
		return;
	setLook( obj, "ATTACKING", FALSE );
	RA3WeaponStatuses::set( obj, "IS_ATTACKING", FALSE );
	RA3WeaponStatuses::set( obj, "OCLMONITOR_COMPLETED_TASK", TRUE );
	setLook( obj, "RELOADING_A", TRUE );
	m_ra3PullStart = pos;
	m_flight = CLIMBING;
	obj->getAI()->aiMoveToPosition( &m_ra3FleeAt, CMD_FROM_AI );
}

//-------------------------------------------------------------------------------------------------
/// (790D80) one shot at that point, no range asked. A plane that is its own projectile is flown there by its RA3BezierProjectileUpdate, to its end
void RA3StrafeAreaUpdate::shoot()
{
	RA3Weapon *weapon = ownWeapon();
	if( weapon == nullptr )
		return;
	RA3BezierProjectileUpdate *dives = weapon->ra3Template()->isRA3ProjectileSelf() ? RA3BezierProjectileUpdate::of( getObject() ) : nullptr;
	if( dives == nullptr )
	{
		weapon->setMaxShotCount( std::max( getRA3StrafeAreaUpdateModuleData()->m_ra3ShotsPerFrame, 1 ) );
		weapon->fireWeapon( getObject(), &m_shotAt );
	}
	else if( dives->launch( weapon->getTemplate(), nullptr, m_shotAt ) )
		m_flight = GONE;
}

//-------------------------------------------------------------------------------------------------
/** (710E30, 6F68D0, E1) up again, the other half of the wave, from DivingFloor (from its height without one) over the way Radius - MinRadius. Over when it
	* is as good as up or that way is behind it, further than PreattackDistance from its point, within Radius of its way out, or standing */
void RA3StrafeAreaUpdate::climbs()
{
	const RA3StrafeAreaUpdateModuleData *d = getRA3StrafeAreaUpdateModuleData();
	Object *obj = getObject();
	const Coord3D pos = *obj->getPosition();
	RA3Locomotor *flight = flightOf( obj );
	if( flight != nullptr )
	{
		flight->restorePreferredHeightFromTemplate();
		const Real full = flight->getRA3SpeedHeightOffset() + flight->getPreferredHeight(), gone = flatDistance( pos, m_ra3PullStart );
		const Real floor = d->m_ra3DivingFloor > 0.0001f ? d->m_ra3DivingFloor : full, half = ( full - floor ) * 0.5f, over = d->m_radius - d->m_ra3MinRadius;
		const Real height = floor + half + DETMATH_cosf( ( gone / over + 1.0f ) * PI ) * half;
		if( fabsf( full - height ) < 1.0f || gone > over )
			m_flight = LEAVING;
		else
			flight->setPreferredHeight( height );
	}
	const Real dz = pos.z - m_aim.z, away = flatDistance( pos, m_aim );
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	const RA3Mover *moves = ai != nullptr ? ai->getRA3Mover() : nullptr;		// (710E30: +884, +540, its +56: the speed of its steps)
	if( away * away + dz * dz > d->m_preattackDistance * d->m_preattackDistance || d->m_radius > flatDistance( pos, m_ra3FleeAt ) ||
		flight == nullptr || moves == nullptr || moves->getLoco().speed <= 0.1f )
		m_flight = LEAVING;
}

//-------------------------------------------------------------------------------------------------
/// (758EB0, 740F40, E1) at the building, 0.98 of its radius and 40 from its middle: the end. The building gone meanwhile: to its point as any other
void RA3StrafeAreaUpdate::fliesInto()
{
	const Object *building = TheGameLogic->findObjectByID( m_into );
	if( building == nullptr || building->isEffectivelyDead() )
	{
		m_into = INVALID_ID;
		m_flight = COMING;
		// (758F55 -> 4D44E0(it, 197), E2) it keeps clear of tall buildings again. CSE_RA3_STRAFE_TALL_OLD=1: it does not
		if( RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_STRAFE_TALL_OLD") ) )
			RA3WeaponStatuses::set( getObject(), "DO_NOT_AVOID_TALLBUILDING", FALSE );
	}
	else if( flatDistance( *building->getPosition(), *getObject()->getPosition() ) <= ( building->getGeometryInfo().getBoundingCircleRadius() + 40.0f ) * 0.98f )
		m_flight = HITS_IT;
}

//-------------------------------------------------------------------------------------------------
/// (order 60, 76DE60: to a place, and dead there, 824FE0; the place it is given is its own, E1) a kill of whoever hurt it last
void RA3StrafeAreaUpdate::hits()
{
	Object *obj = getObject();
	m_flight = GONE;
	const DamageInfo *last = obj->getBodyModule() != nullptr ? obj->getBodyModule()->getLastDamageInfo() : nullptr;
	if( Object *killer = last != nullptr ? TheGameLogic->findObjectByID( last->in.m_sourceID ) : nullptr )
		killer->scoreTheKill( obj );
	obj->kill( DAMAGE_UNRESISTABLE, DEATH_NORMAL );
}

//-------------------------------------------------------------------------------------------------
/// (710F00, E1) at its own height again, and over the edge: its RunOffMapBehavior takes it there and away
void RA3StrafeAreaUpdate::leaves()
{
	Object *obj = getObject();
	if( RA3Locomotor *flight = flightOf( obj ) )
		flight->restorePreferredHeightFromTemplate();
	if( RA3RunOffMapBehavior *off = RA3RunOffMapBehavior::of( obj ) )
		off->leaveTo( m_ra3FleeAt );
	setLook( obj, "RELOADING_A", FALSE );
	m_flight = GONE;
}


//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E212 12-08, 9-5 STRAFE_CHOOSER: R48B-4 3; 799BD0 / 78A630, E1) its target at its Preattack frame: with
	* UseTargetChooser (Options bit 1) the first object within 1.0 of the place (+120: m_center; CIRCLE: its bounding circle in XY), not
	* itself, that has a chooser (RA3StrafeChooser) that gives one: that one's place now (`victim` it) or a point; none gives: `at`
	* unchanged. Without the option: `at` unchanged. (The query's order would tell between two choosers within 1.0 of the place: a strike has one) */
// (E249 12-13, the third cycle's group 2 no. 20 L9: t50e fs = r50_trace_result-cont R50T-23, E3: 3 vehicles and 2 infantry: a table of
// 3 (no infantry), given 1 / 2 / 3 / 1 / 2 in the order the planes come; one vehicle: the first two at it (its place then), the last
// three random points within 50) the chooser's way (R48B-4, E1) E3 (the comment only)
//-------------------------------------------------------------------------------------------------
void RA3StrafeAreaUpdate::ra3SeedChoice(Coord3D &at, Object *&victim)
{
	const RA3StrafeAreaUpdateModuleData *d = getRA3StrafeAreaUpdateModuleData();
	Object *obj = getObject();
	victim = nullptr;
	if (!d->m_useTargetChooser)
		return;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&m_center, 1.0f + 100.0f, FROM_BOUNDINGSPHERE_2D, nullptr, ITER_FASTEST);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		// (BE8FCC, E1) nor a dead one. CSE_RA3_STRAFE_SEED_OLD=1: a dead one too
		if (o == obj || (o->isEffectivelyDead() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_STRAFE_SEED_OLD"))))
			continue;
		const Real dx = o->getPosition()->x - m_center.x, dy = o->getPosition()->y - m_center.y;
		const Real reach = 1.0f + o->getGeometryInfo().getBoundingCircleRadius();
		if (dx * dx + dy * dy > reach * reach)
			continue;
		RA3StrafeChooser *c = RA3StrafeChooser::of(o);
		if (c != nullptr && c->pick(obj, at, victim))
		{
			if (ra3StrafeLog())
				fprintf(stderr, "[ra3strafe] frame %u plane %u chooser %u gives %u at %.2f %.2f %.2f\n", TheGameLogic->getFrame(),
						(unsigned)obj->getID(), (unsigned)o->getID(), victim ? (unsigned)victim->getID() : 0u, at.x, at.y, at.z);
			return;
		}
	}
	if (ra3StrafeLog())
		fprintf(stderr, "[ra3strafe] frame %u plane %u chooser none\n", TheGameLogic->getFrame(), (unsigned)obj->getID());
}

//-------------------------------------------------------------------------------------------------
void RA3StrafeAreaUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: (rules 4, E133 12-01) m_ra3Flee, m_ra3FleeAt
	* 3: (rules 4, E212 12-08, 9-5 STRAFE_DIVE) m_ra3Start, m_ra3PullStart, m_ra3Height, m_ra3Fired */
// (4: rules 4 games only, E247 12-13, STRAFE_FIRE_FRAME: m_ra3FirePending; 3 elsewhere, as RA3SecondaryDamageTracker's)
// (5: rules 4 games only, E259 12-14, STRAFE_SQUAD: m_ra3Steps; 3 elsewhere)
//-------------------------------------------------------------------------------------------------
void RA3StrafeAreaUpdate::xfer( Xfer *xfer )
{
	const XferVersion currentVersion = (XferVersion)((xfer->getXferMode() == XFER_LOAD || RA3Pathfinder::ra3Rules4Game()) ? 7 : 3);	// (E247 12-13; E259 12-14: 5; its own flight: 6; the tall building: 7)
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferInt( &m_phase );
	xfer->xferCoord3D( &m_center );
	xfer->xferCoord3D( &m_aim );
	xfer->xferReal( &m_dirX );
	xfer->xferReal( &m_dirY );
	xfer->xferReal( &m_height );
	xfer->xferReal( &m_speed );
	xfer->xferInt( &m_index );
	xfer->xferUnsignedInt( &m_fleeFrames );
	if( version >= 2 )
	{
		xfer->xferBool( &m_ra3Flee );
		xfer->xferCoord3D( &m_ra3FleeAt );
	}
	if( version >= 3 )
	{
		xfer->xferCoord3D( &m_ra3Start );
		xfer->xferCoord3D( &m_ra3PullStart );
		xfer->xferReal( &m_ra3Height );
		xfer->xferBool( &m_ra3Fired );
	}
	if( version >= 4 )
		xfer->xferBool( &m_ra3FirePending );	// (rules 4, E247 12-13)
	if( version >= 5 )
		xfer->xferInt( &m_ra3Steps );	// (rules 4, E259 12-14, STRAFE_SQUAD)
	if( version >= 6 )
	{
		xfer->xferInt( &m_flight );
		xfer->xferCoord3D( &m_shotAt );
		Bool armed = m_weapon != nullptr;
		xfer->xferBool( &armed );
		if( armed && ownWeapon() != nullptr )
			xfer->xferSnapshot( m_weapon );
	}
	if( version >= 7 )
		xfer->xferObjectID( &m_into );
}

//-------------------------------------------------------------------------------------------------
void RA3StrafeAreaUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

