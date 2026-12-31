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

#include "GameLogic/Module/RA3GatherEjectUpdate.h"
#include "Common/GlobalData.h"	// (rules 4, E101 11-30, the garrison aura package)
#include "Common/LogicSwitch.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include <algorithm>
#include <cmath>
#include <map>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "Common/SageGame.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3LiftObjectUpdate.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/RA3Mover.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "WWMath/DetMath.h"

namespace
{
void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

Real distance2D(const Coord3D &a, const Coord3D &b)
{
	const Real dx = a.x - b.x, dy = a.y - b.y;
	return sqrtf(dx * dx + dy * dy);
}

const std::vector<Coord3D> &groupCells(Int slots)
{
	static std::map<Int, std::vector<Coord3D> > cache;
	std::vector<Coord3D> &cells = cache[slots];
	if (cells.empty())
	{
		const Real half = (slots - 1) * 0.5f;
		for (Int z = 0; z < slots; ++z)
			for (Int y = 0; y < slots; ++y)
				for (Int x = 0; x < slots; ++x)
				{
					Coord3D c;
					c.x = x - half;
					c.y = y - half;
					c.z = z - half;
					cells.push_back(c);
				}
		std::stable_sort(cells.begin(), cells.end(), [](const Coord3D &a, const Coord3D &b)
		{
			return a.x * a.x + a.y * a.y + a.z * a.z < b.x * b.x + b.y * b.y + b.z * b.z;
		});
	}
	return cells;
}
}

// ================================================================================================
// RA3GatherEjectUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3GatherEjectUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Lifetime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3GatherEjectUpdateModuleData, m_lifetime) },
		{ "Slots", INI::parseInt, nullptr, offsetof(RA3GatherEjectUpdateModuleData, m_slots) },
		{ "ScanTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3GatherEjectUpdateModuleData, m_scanTime) },
		{ "HeightOffGround", INI::parseReal, nullptr, offsetof(RA3GatherEjectUpdateModuleData, m_heightOffGround) },
		{ "EffectDistance", INI::parseReal, nullptr, offsetof(RA3GatherEjectUpdateModuleData, m_effectDistance) },
		{ "LiftOffGroundDistance", INI::parseReal, nullptr, offsetof(RA3GatherEjectUpdateModuleData, m_liftOffGroundDistance) },
		{ "GatherAcceleration", INI::parseReal, nullptr, offsetof(RA3GatherEjectUpdateModuleData, m_gatherAcceleration) },
		{ "RotationSpeed", INI::parseCoord3D, nullptr, offsetof(RA3GatherEjectUpdateModuleData, m_rotationSpeed) },
		{ "UnitSpacing", INI::parseCoord3D, nullptr, offsetof(RA3GatherEjectUpdateModuleData, m_unitSpacing) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3GatherEjectUpdateModuleData, m_filter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3GatherEjectUpdate::RA3GatherEjectUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_end(0), m_nextScan(0)
{
	const RA3GatherEjectUpdateModuleData *d = getRA3GatherEjectUpdateModuleData();
	m_end = TheGameLogic->getFrame() + (d->m_lifetime ? d->m_lifetime : 1);
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3GatherEjectUpdate::~RA3GatherEjectUpdate()
{
}

//-------------------------------------------------------------------------------------------------
/** The group crushed (crush: what was lifted into it dies), the others let go; what is left drops where it is */
//-------------------------------------------------------------------------------------------------
void RA3GatherEjectUpdate::release(Bool crush)
{
	const std::vector<Held> held = m_held;
	m_held.clear();
	for (const Held &h : held)
		if (Object *o = TheGameLogic->findObjectByID(h.id))
		{
			o->clearDisabled(DISABLED_HELD);
			RA3WeaponStatuses::set(o, "LIFTED_INTO_AIR", FALSE);
			if (crush && h.lifted && !o->isEffectivelyDead())
				o->kill();
			if (!o->isDestroyed())
			{
				Coord3D pos = *o->getPosition();
				pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
				if (RA3Pathfinder::ra3LandingSurfaceKillOn())
				{
					Real waterZ = 0.0f;
					if (TheTerrainLogic->isUnderwater(pos.x, pos.y, &waterZ) && waterZ > pos.z)
						pos.z = waterZ;
				}
				o->setPosition(&pos);
				// CustomSageEngine (rules 4, IDA displacement package 1: 0x7700B0 / 0x7B8C30 -> 0x757840 -> 0x7BA340 -> 0x70CEB0, E1 + E2)
				if (TheAI && !o->isEffectivelyDead())
					RA3Pathfinder::get()->ra3CheckLandingSurfaceOrKill(o, getObject()->getID(), TRUE);
			}
		}
}

//-------------------------------------------------------------------------------------------------
// the steps of 1.12
//-------------------------------------------------------------------------------------------------
namespace
{
/// (6F1D40, 7700B0, E1) the water's level, or the ground
Real surfaceUnder(const Coord3D &pos)
{
	Real water = 0.0f;
	return TheTerrainLogic->isUnderwater( pos.x, pos.y, &water ) ? water : TheTerrainLogic->getGroundHeight( pos.x, pos.y );
}

/** (70DFB0, 523A80, E2: two states, 144 and 231) what infantry stops showing as it gets to its place; it flails there. CSE_RA3_GATHER_POSES_OLD=1: all
	* from the one to the other */
static const ModelConditionFlags &posesThatEnd112()
{
	static const ModelConditionFlags two = []
	{
		ModelConditionFlags flags;
		flags.set( MODELCONDITION_DYING );
		flags.set( MODELCONDITION_SPLATTED );
		return flags;
	}();
	return two;
}

/// 144 to 231
const ModelConditionFlags &posesThatEnd()
{
	static const ModelConditionFlags all = []
	{
		const char *names = "DYING DYING_WASMOVING DYING_WASATTACKING WANDER WALKING CHARGING MOVING_OUT_OF_THE_WAY RUNNING_OFF_MAP COMING_OUT_OF_FACTORY "
			"ATTACK_MOVING DIVING SWOOPING MARCHING BACKING_UP CLIMBING RAPPELLING WADING SWIMMING SCALING_WALL SCALING_WALL_HORDE FLYING TAKING_OFF "
			"LANDING AWAITING_CONSTRUCTION PARTIALLY_CONSTRUCTED ACTIVELY_BEING_CONSTRUCTED UNIT_ACTIVELY_BEING_CONSTRUCTED ACTIVELY_CONSTRUCTING "
			"RADAR_EXTENDING RADAR_UPGRADED PANICKING AFLAME SMOLDERING BURNED BURNT_MODEL BURNT_TEXTURE BURNINGDEATH DOCKING DOCKING_BEGINNING "
			"DOCKING_ACTIVE DOCKING_RETURN DOCKING_MOVEBACK DOCKING_FILL DOCKING_EXTRACT DOCKING_ENDING DOCKING_PRE_DOCK HARVEST_PREPARATION "
			"HARVEST_ACTION CARRYING PASSENGER TRANSPORT_MOVING TRANSPORT_STOPPED SIEGE_CONTAIN JETAFTERBURNER JETEXHAUST PACKING PREPARING UNPACKING "
			"PACKING_TYPE_1 PACKING_TYPE_2 PACKING_TYPE_3 PACKING_TYPE_4 PACKING_TYPE_5 PACKING_TYPE_6 OVER_WATER POWER_PLANT_UPGRADED "
			"POWER_PLANT_UPGRADING BUILD_PLACEMENT_CURSOR PHANTOM_STRUCTURE FORMATION_PREVIEW WORLD_BUILDER DEBUG START_CAPTURE CANCEL_CAPTURE "
			"CAPTURING CAPTURED RAISING_FLAG CONTINUOUS_FIRE_SLOW CONTINUOUS_FIRE_MEAN CONTINUOUS_FIRE_FAST PREORDER SPECIAL_CHEERING IMPENDING_DOOM "
			"EATING STUNNED_FLAILING STUNNED STUNNED_STANDING_UP SPLATTED";
		ModelConditionFlags flags;
		AsciiString rest( names ), name;
		while (rest.nextToken( &name ))
		{
			const Int bit = ModelConditionFlags::getSingleBitFromName( name.str() );
			if (bit >= 0)
				flags.set( bit );
		}
		return flags;
	}();
	return all;
}

const Real HALF_PI = 1.5707964f;
} // namespace

/// CSE_RA3_GATHER_STEPS_OLD=1: as before. Uprising's eleven functions are the same, byte for byte but for the offsets in an object (E2: 7ED850,
/// 7EE420, 7D9A50, 7D56C0, 781E30, 7035F0, 7209E0, 720940, 7EDC90, 781A80, 781D00). CSE_RAU_GATHER_STEPS_OLD=1: Uprising's as before
/*static*/ Bool RA3GatherEjectUpdate::stepsAsOriginal()
{
	return RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_GATHER_STEPS_OLD") ) &&
		(Sage::currentGame() == Sage::Game::RedAlert3 || RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RAU_GATHER_STEPS_OLD") ));
}

/// CSE_RA3_GATHER_REST_OLD=1: it takes what is off the map too, a lifter it takes goes on lifting, and what it crushes stands still for its pieces
static Bool gathersAsOriginal()
{
	return RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_GATHER_REST_OLD") );
}

/// (6F1D90)
Bool RA3GatherEjectUpdate::holds( const Object *obj ) const
{
	for (const Cell &c : m_cells)
		if (c.id == obj->getID())
			return TRUE;
	return FALSE;
}

/** (770460, E1) any of the free ones in the smallest cube about the middle that has one: a draw, when there are more than one (600A80) */
RA3GatherEjectUpdate::Cell *RA3GatherEjectUpdate::freeCell()
{
	const Int n = getRA3GatherEjectUpdateModuleData()->m_slots, middle = n / 2;
	std::vector<Cell *> found;
	for (Int reach = 0; reach <= middle && found.empty(); ++reach)
		for (Int z = middle - reach; z <= middle + reach; ++z)
			for (Int y = middle - reach; y <= middle + reach; ++y)
				for (Int x = middle - reach; x <= middle + reach; ++x)
					if (x < n && y < n && z < n)
						if (Cell &c = m_cells[(z * n + y) * n + x]; c.id == INVALID_ID)
							found.push_back( &c );
	return found.empty() ? nullptr : found[found.size() > 1 ? GameLogicRandomValue( 0, (Int)found.size() - 1 ) : 0];
}

/// (70DF10) from here on it rises
void RA3GatherEjectUpdate::lift( Cell &cell, Object *obj )
{
	cell.state = RISING;
	cell.part = 0.0f;
	cell.start = *obj->getPosition();
	cell.from = *obj->getTransformMatrix();
	if (obj->isKindOf( KINDOF_INFANTRY ))
		obj->setModelConditionState( MODELCONDITION_STUNNED_FLAILING );
}

/** 1.12: disabled by TEMPORARILY_BUSY (4F81F0: neither its AI nor its weapons nor its physics run), for good or no more. Ours is a time of its AI's
	* (ra3StartFreeze); what has no AI, a TIME_BOMB, is PARALYZED: the same three stop */
static void setBusy( Object *obj, Bool busy )
{
	if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ))
	{
		if (busy)
			ai->ra3StartFreeze( FOREVER );
		else
			ai->ra3ClearFreeze();
	}
	else if (busy)
		obj->setDisabled( DISABLED_PARALYZED );
	else
		obj->clearDisabled( DISABLED_PARALYZED );
}

/// (7CCDB0, E1) it is told that it is thrown, hits nothing and does nothing until it is let go
void RA3GatherEjectUpdate::take( Cell &cell, Object *obj )
{
	cell.id = obj->getID();
	cell.noCollisions = obj->testStatus( OBJECT_STATUS_NO_COLLISIONS );
	cell.start = *obj->getPosition();
	if (obj->isAirborneTarget())
		lift( cell, obj );
	if (RA3GameObjectTemplate::isNamedKindOf( obj->getTemplate(), "CAN_TOPPLE" ))
		RA3WeaponStatuses::set( obj, "TOPPLING", TRUE );
	if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ))
		ai->ra3OnThrown();
	setBusy( obj, TRUE );
	if (gathersAsOriginal())
		if (RA3LiftObjectUpdate *lifts = RA3LiftObjectUpdate::of( obj ))
			lifts->onDisabledEdge( TRUE );		// (7AE860 -> 6DD630 -> 7DDB50: its modules are told; the AI's freeze tells none)
	obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_NO_COLLISIONS ) );
	if (obj->getAI() != nullptr)
		RA3Pathfinder::get()->removeGoal( obj );		// (69D5F0)
}

/** (7D54F0, E1) the nearest first, while there is a place. (1.12 cuts ScanTime to whole seconds before it makes frames of it: the 0.2 it has by
	* default is 0, and it looks every frame) */
void RA3GatherEjectUpdate::scan()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_nextScan)
		return;
	const RA3GatherEjectUpdateModuleData *d = getRA3GatherEjectUpdateModuleData();
	Object *me = getObject();
	m_nextScan = now + d->m_scanTime / LOGICFRAMES_PER_SECOND * LOGICFRAMES_PER_SECOND;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( me, d->m_effectDistance, FROM_CENTER_2D, nullptr, ITER_SORTED_NEAR_TO_FAR );
	MemoryPoolObjectHolder hold( iter );
	for (Object *obj = iter->first(); obj != nullptr; obj = iter->next())
	{
		if (obj == me || obj->isEffectivelyDead() || obj->testStatus( OBJECT_STATUS_MASKED ) || (d->m_filter.isSet() && !d->m_filter.matches( obj, me )) ||
			RA3WeaponStatuses::isOn( obj, "DO_NOT_PICK_ME" ) || holds( obj ))
			continue;
		if (gathersAsOriginal() && obj->isOffMap() != me->isOffMap())		// (BE8FDC: 6DE850)
			continue;
		if (Cell *cell = freeCell())
			take( *cell, obj );
	}
}

/** (70DFB0, E1) where it is on its way. The part it makes grows by GatherAcceleration a frame. (It is lifted while it has come less far than
	* LiftOffGroundDistance, which is at its first step; what 1.12 means, dragging along the ground first, never happens at 0.01 and 75) */
Coord3D RA3GatherEjectUpdate::placeOf( Cell &cell, Object *obj, const Coord3D &to )
{
	if (cell.state == IN_PLACE)
		return to;
	const RA3GatherEjectUpdateModuleData *d = getRA3GatherEjectUpdateModuleData();
	const Coord3D way = { to.x - cell.start.x, to.y - cell.start.y, to.z - cell.start.z };
	cell.speed += d->m_gatherAcceleration;
	cell.part += cell.speed;
	if (cell.part >= 1.0f)
	{
		cell.part = 1.0f;
		cell.state = IN_PLACE;
		if (obj->isKindOf( KINDOF_INFANTRY ))
		{
			ModelConditionFlags flails;
			flails.set( MODELCONDITION_STUNNED_FLAILING );
			obj->clearAndSetModelConditionFlags( RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_GATHER_POSES_OLD") ) ? posesThatEnd112() : posesThatEnd(), flails );
		}
	}
	Coord3D at = { cell.start.x + cell.part * way.x, cell.start.y + cell.part * way.y, cell.start.z + cell.part * way.z };
	if (cell.state == ON_THE_GROUND)
	{
		if (d->m_liftOffGroundDistance > cell.part * sqrtf( way.x * way.x + way.y * way.y + way.z * way.z ))
			lift( cell, obj );
		else
		{
			if (obj->isKindOf( KINDOF_INFANTRY ))
				obj->setModelConditionState( MODELCONDITION_STUNNED_FLAILING );
			at.z = surfaceUnder( at );
		}
	}
	return at;
}

/// (7700B0, 7B8C30, E1) to the ground under it, or the nearest place it may stand, 8 a frame, turning to a heading drawn
void RA3GatherEjectUpdate::drop( Object *obj, Bool dies )
{
	Coord3D to = *obj->getPosition();
	to.z = surfaceUnder( to );
	const AIUpdateInterface *ai = obj->getAI();
	if (ai != nullptr)
		RA3Pathfinder::get()->adjustGoalNearestRA3( obj, ai->getPathfindLocoProps(), &to );		// (691120)
	RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of( obj );
	if (physics == nullptr)
		return;
	const Real SPEED = 8.0f;
	if (dies)
		physics->ra3SetKillOnLand();
	physics->ra3DropOnto( to, SPEED );
	if (ai != nullptr)
		RA3Pathfinder::get()->updateGoalOfOrder( obj, &to, TheTerrainLogic->getLayerForDestination( &to ) );		// (6B30A0)
}

/// (7700B0, E1) its time over: what it still has falls, and lives
void RA3GatherEjectUpdate::letGo( Cell &cell, Object *obj )
{
	cell.id = INVALID_ID;
	setBusy( obj, FALSE );
	obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_NO_COLLISIONS ), cell.noCollisions );
	drop( obj, FALSE );
}

/// (78D0E0, E1) its locomotor's speed one step nearer to that, no faster than it can go: what its pieces go on with
static void speedToward( Object *obj, Real desired )
{
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	const RA3Locomotor *loco = ai != nullptr ? ai->getRA3CurLocomotor() : nullptr;
	RA3Mover *mover = loco != nullptr ? ai->getRA3Mover() : nullptr;
	if (mover == nullptr)
		return;
	Real speed = mover->getLoco().speed;
	speed = desired > speed ? std::min( speed + loco->ra3AccelPerStep( obj ), desired ) : desired;
	mover->getLoco().speed = std::max( 0.0f, std::min( speed, loco->ra3PaceNow( obj ) ) );
}

/// (7B8C30's first half, E1) infantry counts as killed now and falls to its death; the rest bursts there
void RA3GatherEjectUpdate::crush( Cell &cell, Object *obj )
{
	Object *me = getObject();
	cell.id = INVALID_ID;
	if (obj->isKindOf( KINDOF_INFANTRY ))
	{
		me->scoreTheKill( obj );
		if (RA3PhysicsBehavior::of( obj ) == nullptr)
		{
			TheGameLogic->destroyObject( obj );
			return;
		}
		setBusy( obj, FALSE );
		RA3WeaponStatuses::set( obj, "DO_NOT_PICK_ME", TRUE );
		drop( obj, TRUE );
		return;
	}
	const Real FLUNG = 20.0f;
	if (gathersAsOriginal())
		speedToward( obj, FLUNG );
	setBusy( obj, FALSE );
	DamageInfo fatal;
	fatal.in.m_damageType = DAMAGE_UNRESISTABLE;
	fatal.in.m_deathType = DEATH_SUPERNATURAL;
	fatal.in.m_sourceID = me->getID();
	fatal.in.m_amount = obj->getBodyModule()->getMaxHealth();
	fatal.in.m_kill = TRUE;
	obj->attemptDamage( &fatal );
}

/** (7B8C30, E1) one in its place: a draw a frame from a half to one, and once more of the time is over than that it is crushed. On its way both
	* how it lies and where it is go by the part it has made: the latter twice (99AF30 takes the start and what 70DFB0 says) */
void RA3GatherEjectUpdate::move( Cell &cell, Object *obj, const Coord3D &to, Real age )
{
	if (cell.state == IN_PLACE && age > GameLogicRandomValueReal( 0.5f, 1.0f ))
	{
		crush( cell, obj );
		return;
	}
	const Coord3D at = placeOf( cell, obj, to );
	Matrix3D m( true );
	m.Set_Translation( Vector3( at.x, at.y, at.z ) );
	if (cell.state != ON_THE_GROUND)
	{
		m.Rotate_Z( DetMath::sinf( m_spin.z ), DetMath::cosf( m_spin.z ) );
		m.Rotate_X( DetMath::sinf( m_spin.x ), DetMath::cosf( m_spin.x ) );
		m.Rotate_Y( DetMath::sinf( cell.pitch ), DetMath::cosf( cell.pitch ) );
		m.Rotate_Z( DetMath::sinf( cell.yaw ), DetMath::cosf( cell.yaw ) );
		if (cell.state == RISING)
		{
			Matrix3D now;
			Matrix3D::Lerp( cell.from, m, cell.part, now );
			m = now;
		}
	}
	obj->setTransformMatrix( &m );
}

/** (7D5680, E1) past its Lifetime all are let go and it dies. Else it looks for more, turns (about its z, then its x; RotationSpeed's y turns
	* nothing) and moves each to its place. The cube is not about the middle: the places go from -Slots / 2, whole ones on */
UpdateSleepTime RA3GatherEjectUpdate::step()
{
	const RA3GatherEjectUpdateModuleData *d = getRA3GatherEjectUpdateModuleData();
	Object *me = getObject();
	const Int n = d->m_slots;
	m_cells.resize( n * n * n );
	const UnsignedInt life = d->m_lifetime ? d->m_lifetime : 1;
	const Real age = (Real)(TheGameLogic->getFrame() + life - m_end) / (Real)life;
	if (age > 1.0f)
	{
		for (Cell &c : m_cells)
			if (Object *obj = c.id != INVALID_ID ? TheGameLogic->findObjectByID( c.id ) : nullptr)
				letGo( c, obj );
		me->kill();
		return UPDATE_SLEEP_FOREVER;
	}
	scan();
	m_spin.x += d->m_rotationSpeed.x;
	m_spin.y += d->m_rotationSpeed.y;
	m_spin.z += d->m_rotationSpeed.z;
	const Real sx = DetMath::sinf( m_spin.x ), cx = DetMath::cosf( m_spin.x ), sz = DetMath::sinf( m_spin.z ), cz = DetMath::cosf( m_spin.z );
	for (Int i = 0; i < (Int)m_cells.size(); ++i)
	{
		Cell &c = m_cells[i];
		if (c.id == INVALID_ID)
			continue;
		Object *obj = TheGameLogic->findObjectByID( c.id );
		if (obj == nullptr)
		{
			c.id = INVALID_ID;
			continue;
		}
		const Real first = -0.5f * (Real)n;
		const Real x = ((Real)(i % n) + first) * d->m_unitSpacing.x, y = ((Real)(i / n % n) + first) * d->m_unitSpacing.y,
			z = ((Real)(i / n / n) + first) * d->m_unitSpacing.z;
		if (!c.turned)
		{
			c.turned = TRUE;
			c.pitch = DetMath::atan2f( x, z ) + HALF_PI;
			c.yaw = DetMath::atan2f( y, x ) + HALF_PI;
		}
		const Coord3D *middle = me->getPosition();
		const Real level = y * cx - z * sx;
		const Coord3D to = { x * cz - level * sz + middle->x, x * sz + level * cz + middle->y, y * sx + z * cx + d->m_heightOffGround + middle->z };
		move( c, obj, to, age );
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3GatherEjectUpdate::update()
{
	if (stepsAsOriginal())
		return step();
	const RA3GatherEjectUpdateModuleData *d = getRA3GatherEjectUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now >= m_end || obj->isEffectivelyDead())
	{
		// its time is up: the group crushed, the others let go, it goes
		release(TRUE);
		if (!obj->isEffectivelyDead())
			TheGameLogic->destroyObject(obj);
		return UPDATE_SLEEP_FOREVER;
	}
	const std::vector<Coord3D> &cells = groupCells(std::max(1, std::min(d->m_slots, 10)));
	// the next ones, while it has room for them
	if (now >= m_nextScan)
	{
		m_nextScan = now + (d->m_scanTime ? d->m_scanTime : 1);
		if (m_held.size() < cells.size())
		{
			SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_effectDistance, FROM_CENTER_2D,
			                                                                       nullptr, ITER_SORTED_NEAR_TO_FAR);
			MemoryPoolObjectHolder hold(iter);
			for (Object *o = iter->first(); o && m_held.size() < cells.size(); o = iter->next())
			{
				if (o == obj || o->isEffectivelyDead() || o->isKindOf(KINDOF_STRUCTURE) || o->testStatus(OBJECT_STATUS_MASKED))
					continue;
				if (d->m_filter.isSet() && !d->m_filter.matches(o, obj))
					continue;
				if (RA3WeaponStatuses::isOn(o, "LIFTED_INTO_AIR") || o->isDisabledByType(DISABLED_HELD))
					continue;
				// the nearest free cell
				Int cell = 0;
				for (; cell < (Int)cells.size(); ++cell)
				{
					Bool taken = FALSE;
					for (const Held &other : m_held)
						if (other.cell == cell)
							taken = TRUE;
					if (!taken)
						break;
				}
				Held h;
				h.id = o->getID();
				h.cell = cell;
				m_held.push_back(h);
				o->setDisabled(DISABLED_HELD);
				if (AIUpdateInterface *ai = o->getAI())
					RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_POWER, CMD_FROM_AI);
			}
		}
	}
	// the group's middle, and how far it has turned
	Coord3D middle = *obj->getPosition();
	middle.z = TheTerrainLogic->getGroundHeight(middle.x, middle.y) + d->m_heightOffGround;
	const Real t = (Real)(now + (d->m_lifetime ? d->m_lifetime : 1) - m_end);
	const Real ax = d->m_rotationSpeed.x * t, ay = d->m_rotationSpeed.y * t, az = d->m_rotationSpeed.z * t;
	const Real cx = Cos(ax), sx = Sin(ax), cy = Cos(ay), sy = Sin(ay), cz = Cos(az), sz = Sin(az);
	for (size_t i = 0; i < m_held.size();)
	{
		Held &h = m_held[i];
		Object *o = TheGameLogic->findObjectByID(h.id);
		if (!o || o->isEffectivelyDead())
		{
			if (o)
			{
				o->clearDisabled(DISABLED_HELD);
				RA3WeaponStatuses::set(o, "LIFTED_INTO_AIR", FALSE);
			}
			m_held.erase(m_held.begin() + i);
			continue;
		}
		h.speed += d->m_gatherAcceleration;
		Coord3D pos = *o->getPosition();
		const Real gx = middle.x - pos.x, gy = middle.y - pos.y;
		const Real ground = sqrtf(gx * gx + gy * gy);
		if (!h.lifted && ground > d->m_liftOffGroundDistance)
		{
			// dragged along the ground
			const Real step = std::min(h.speed, ground - d->m_liftOffGroundDistance + 0.01f);
			pos.x += gx / ground * step;
			pos.y += gy / ground * step;
			pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
			o->setPosition(&pos);
			++i;
			continue;
		}
		if (!h.lifted)
		{
			h.lifted = TRUE;
			RA3WeaponStatuses::set(o, "LIFTED_INTO_AIR", TRUE);
		}
		// up into its cell, turning with the group (about x, then y, then z)
		const Coord3D &c = cells[h.cell < (Int)cells.size() ? h.cell : 0];
		const Real ox = c.x * d->m_unitSpacing.x, oy0 = c.y * d->m_unitSpacing.y, oz0 = c.z * d->m_unitSpacing.z;
		const Real oy = oy0 * cx - oz0 * sx, oz1 = oy0 * sx + oz0 * cx;
		const Real ox1 = ox * cy + oz1 * sy, oz = -ox * sy + oz1 * cy;
		Coord3D target;
		target.x = middle.x + ox1 * cz - oy * sz;
		target.y = middle.y + ox1 * sz + oy * cz;
		target.z = middle.z + oz;
		const Real dx = target.x - pos.x, dy = target.y - pos.y, dz = target.z - pos.z;
		const Real dist = sqrtf(dx * dx + dy * dy + dz * dz);
		if (dist <= h.speed)
			pos = target;
		else
		{
			pos.x += dx / dist * h.speed;
			pos.y += dy / dist * h.speed;
			pos.z += dz / dist * h.speed;
		}
		o->setPosition(&pos);
		++i;
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3GatherEjectUpdate::onDelete()
{
	release(FALSE);
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3GatherEjectUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: (R6.8 (3)) each one's cell, and whether it is lifted
	* 3: the places of 1.12's group, and how far it has turned */
//-------------------------------------------------------------------------------------------------
void RA3GatherEjectUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 3;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferUnsignedInt( &m_end );
	xfer->xferUnsignedInt( &m_nextScan );
	UnsignedShort n = (UnsignedShort)m_held.size();
	xfer->xferUnsignedShort( &n );
	if (xfer->getXferMode() == XFER_LOAD)
		m_held.resize(n);
	for (Held &h : m_held)
	{
		xfer->xferObjectID( &h.id );
		xfer->xferReal( &h.speed );
		if (version >= 2)
		{
			xfer->xferInt( &h.cell );
			xfer->xferBool( &h.lifted );
		}
	}
	if (version >= 3)
	{
		UnsignedShort places = (UnsignedShort)m_cells.size();
		xfer->xferUnsignedShort( &places );
		m_cells.resize( places );
		for (Cell &c : m_cells)
		{
			xfer->xferObjectID( &c.id );
			xfer->xferInt( &c.state );
			xfer->xferMatrix3D( &c.from );
			xfer->xferCoord3D( &c.start );
			xfer->xferReal( &c.pitch );
			xfer->xferReal( &c.yaw );
			xfer->xferReal( &c.speed );
			xfer->xferReal( &c.part );
			xfer->xferBool( &c.turned );
			xfer->xferBool( &c.noCollisions );
		}
		xfer->xferCoord3D( &m_spin );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3GatherEjectUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
