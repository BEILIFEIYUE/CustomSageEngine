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

// RA3PartitionManager.cpp -- see RA3PartitionManager.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <cmath>

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/SageEnums.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3MovementSpecialPower.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3PartitionManager.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/ZHPartitionManager.h"

//-------------------------------------------------------------------------------------------------
PartitionManager *PartitionManager::create()
{
	if (TheGlobalData && TheGlobalData->m_ra3Only)
		return NEW RA3PartitionManager;
	return NEW ZHPartitionManager;
}

//-------------------------------------------------------------------------------------------------
Bool PartitionFilterRA3AutoAcquire::appliesTo(const Object *shooter)
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AUTOACQ_KIND_OLD");
	return shooter != nullptr && RA3GameObjectTemplate::of(shooter->getTemplate()).hasKindOf() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-----------------------------------------------------------------------------
PartitionFilterRA3AutoAcquire::PartitionFilterRA3AutoAcquire(const Object *shooter) :
	m_on(appliesTo(shooter)),
	m_shooterMay(false),
	m_notAutoBit(-1),
	m_byAIBit(-1)
{
	if (!m_on)
		return;
	// the bits and the status's index, once for each game's tables (Sage::KindOfNames / ObjectStatusNames are the current
	// game's: Common/SageGame.h selectGame)
	static const Sage::EnumName *s_kinds = nullptr;
	static const Sage::EnumName *s_statuses = nullptr;
	static Int s_notAuto = -1, s_byAI = -1, s_forceAttackMoving = -1;
	if (s_kinds != Sage::KindOfNames)
	{
		s_kinds = Sage::KindOfNames;
		s_notAuto = RA3GameObjectTemplate::kindOfBit("NOT_AUTOACQUIRABLE");
		s_byAI = RA3GameObjectTemplate::kindOfBit("AUTO_ACQUIRABLE_BY_AI");
	}
	if (s_statuses != Sage::ObjectStatusNames)
	{
		s_statuses = Sage::ObjectStatusNames;
		s_forceAttackMoving = RA3WeaponStatuses::statusIndex("FORCE_ATTACK_MOVING");
	}
	m_notAutoBit = s_notAuto;
	m_byAIBit = s_byAI;
	// 717540: AGGRESSIVE (the StancesBehavior's +0x38 == 1: our AI keeps the stance its StancesBehavior sets, GUARD without
	// one) or status 143 (STAND-IN: nothing sets it yet, r41_result_C part 2, 5-1: the force attack-move) or the scripts' allowance
	// (Object +0x4DD, the player's +0x109)
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(shooter);
	m_shooterMay = (ai != nullptr && ai->getRA3Stance() == RA3AIUpdateInterface::RA3_STANCE_AGGRESSIVE)
		|| RA3WeaponStatuses::isOn(shooter, s_forceAttackMoving) || RA3Scripts::mayAutoAcquire(shooter);
}

//-----------------------------------------------------------------------------
Bool PartitionFilterRA3AutoAcquire::allow( Object *other )
{
	// C1CC34 (6FE340: KindOf 128 not set -> taken) or, with the allowance, BEF940 (6DE760: 230 set -> taken, else 128 set ->
	// refused)
	const ThingTemplate *t = other->getTemplate();
	if (!RA3GameObjectTemplate::of(t).hasKindOfBit(m_notAutoBit))
		return true;
	return m_shooterMay && RA3GameObjectTemplate::of(t).hasKindOfBit(m_byAIBit);
}

//-------------------------------------------------------------------------------------------------
Bool RA3PartitionManager::isTiberium( const Object *obj )
{
	const RA3GameObjectTemplate &t = RA3GameObjectTemplate::of( obj->getTemplate() );
	return t.hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_HARVESTABLE ) || t.hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_TIBERIUM_FIELD );
}

//-------------------------------------------------------------------------------------------------
PartitionFilter *RA3PartitionManager::newAutoAcquireFilter( const Object *shooter ) const
{
	return PartitionFilterRA3AutoAcquire::appliesTo( shooter ) ? NEW PartitionFilterRA3AutoAcquire( shooter ) : nullptr;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4; IDA round 28 A 6.6, e4_r28): Red Alert 3's contact manager reports the pair from farther off
/// (RA3Push::contactBound: the shapes swept along their steps); their shapes apart, only their physics' onCollide
/// (the push's response, RA3Push::onCollide), each way. GGC_RA3_CONTACT_BOUND_OLD=1: not
Bool RA3PartitionManager::isNearContact( Object *a, Object *b ) const
{
	return RA3Push::contactBound( a, b );
}

void RA3PartitionManager::onNearContact( Object *ra, Object *rb ) const
{
	Coord3D loc = *ra->getPosition(), nrm = *rb->getPosition();
	loc.x = (loc.x + nrm.x) * 0.5f;
	loc.y = (loc.y + nrm.y) * 0.5f;
	loc.z = (loc.z + nrm.z) * 0.5f;
	nrm.x -= ra->getPosition()->x;
	nrm.y -= ra->getPosition()->y;
	nrm.z = 0.0f;
	const Real len = (Real)sqrt( (double)(nrm.x * nrm.x + nrm.y * nrm.y) );
	if (len > 0.0f)
	{
		nrm.x /= len;
		nrm.y /= len;
	}
	onContact( ra, rb );
	ra->getPhysics()->onCollide( rb, &loc, &nrm );
	nrm.x = -nrm.x;
	nrm.y = -nrm.y;
	nrm.z = -nrm.z;
	if (!ra->isDestroyed() && !rb->isDestroyed() && rb->getPhysics() != nullptr)
		rb->getPhysics()->onCollide( ra, &loc, &nrm );
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E258 12-14, RAM_COLLIDE_FIRE: R51-68, 7C8940 the MovementSpecialPower's collide interface, E2) a ram's
/// contact, each way (nothing unless a ram is armed: RA3MovementAbilityUpdate::ra3OnContact)
void RA3PartitionManager::onContact( Object *a, Object *b ) const
{
	RA3MovementSpecialPower::ra3OnContact( a, b );
	RA3MovementSpecialPower::ra3OnContact( b, a );
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E269 12-16, the fifth cycle's no. 5: RAM_CONTACT_PAIR; R52A-7, D0_result 3-B) the armed rams' own pairs the
/// cells did not bring into the list (nothing while no ram is armed, or with GGC_RA3_RAM_CONTACT_PAIR_OLD=1)
void RA3PartitionManager::afterContacts() const
{
	RA3MovementSpecialPower::ra3SweepRams();
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E88 11-29, R41C-5; 8642C0's filter (refuses KindOf 105), E2; 72E6C0, E1) findPositionAround's object test does
/// not see an object of IGNORED_IN_FINDPOSITIONAROUND (105: the Nanoswarm Hive's dome). GGC_RA3_FINDPOS_IGNORE_OLD=1: it does,
/// as before
Bool RA3PartitionManager::isNoBlocker( const Object *obj )
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_FINDPOS_IGNORE_OLD");
	return !(v != nullptr && v[0] == '1') && RA3Pathfinder::ra3Rules4Game() && RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfBit( 105 );
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, the dock package) its last rules-4 user, the dock's line, takes its bones now: noted once if a
/// rules-4 game still gets here (a contact weapon's spot, after isPathAvailable; Generals' dozers)
/// (GZ5 B, rules 4) by 6AF940, as the original asks last (8649FE); GGC_RA3_GZ_QUICK2_OLD=1: Generals' zones' quick path, noted once
Bool RA3PartitionManager::mayReach( const Object *obj, const AIUpdateInterface *ai, const Coord3D &pos ) const
{
	if( !RA3Pathfinder::ra3GZQuick2New() )
	{
		Pathfinder::GZTag gzTag( Pathfinder::GZT_PARTITION );	// (GZ5 gzreads)
		TheAI->pathfinder()->gzNoted( "PartitionManager::findPositionAround's quick path" );
		return TheAI->pathfinder()->clientSafeQuickDoesPathExist( ai->getPathfindLocoProps(), obj->getPosition(), &pos );
	}
	return RA3Pathfinder::get()->ra3QuickReach( "findPositionAround", obj, ai->getPathfindLocoProps(), obj->getPosition(), &pos );
}

//-------------------------------------------------------------------------------------------------
/// (995260, 992920, E1) the cells stay when the map's border is switched, only their region changes: they hold all of its areas
void RA3PartitionManager::getGridExtent( Region3D *extent ) const
{
	if (RA3Scripts::mapBordersOn())
		TheTerrainLogic->getMaximumPathfindExtent( extent );
	else
		TheTerrainLogic->getExtent( extent );
}

//-------------------------------------------------------------------------------------------------
/// (8645F0, E1: after its query) the caller's own two objects and those its flags leave out do not count; a unit is KindOf INFANTRY
/// or VEHICLE there (and CAVALRY, which nothing has). The original asks about the one that is to path there last of all
Bool RA3PartitionManager::isInTheWay( const Object *obj, const FindPositionOptions &options ) const
{
	if( obj == options.ignoreObject || isNoBlocker( obj ) )
		return FALSE;
	if( options.relationshipObject != nullptr )
	{
		const Bool enemy = options.relationshipObject->getRelationship( obj ) == ENEMIES;
		if( !enemy && BitIsSet( options.flags, FPF_IGNORE_TIBERIUM ) && isTiberium( obj ) )
			return FALSE;
		if( BitIsSet( options.flags, enemy ? FPF_IGNORE_ENEMY_UNITS : FPF_IGNORE_ALLY_OR_NEUTRAL_UNITS ) &&
			(obj->isKindOf( KINDOF_INFANTRY ) || obj->isKindOf( KINDOF_VEHICLE )) )
			return FALSE;
		if( BitIsSet( options.flags, enemy ? FPF_IGNORE_ENEMY_STRUCTURES : FPF_IGNORE_ALLY_OR_NEUTRAL_STRUCTURES ) &&
			obj->isKindOf( KINDOF_STRUCTURE ) )
			return FALSE;
	}
	return obj != options.sourceToPathToDest;
}

//-------------------------------------------------------------------------------------------------
/// 8645F0 (E1): its height (the ground's, or with the flag the highest layer's and 1 more) near enough the centre's, no cliff, no
/// impassable cell (690540), the water as the flags want it, nothing within 5 (KindOf 105 let through), the way there (6AF940).
/// Not the original's: FPF_CLEAR_CELLS_ONLY (its flag 0x100 lets a cliff through instead; what its callers give is not read).
/// As the original (and Zero Hour): FPF_WATER_ONLY never finds a place, for what is under water is refused next
Bool RA3PartitionManager::tryPosition( const Coord3D &center, Real dist, Real angle, const FindPositionOptions &options, Coord3D *result )
{
	Coord3D pos;
	pos.x = dist * Cos( angle ) + center.x;
	pos.y = dist * Sin( angle ) + center.y;
	PathfindLayerEnum layer = LAYER_GROUND;
	if( BitIsSet( options.flags, FPF_USE_HIGHEST_LAYER ) )
	{
		pos.z = 99999.0f;
		layer = TheTerrainLogic->getHighestLayerForDestination( &pos );
		pos.z = TheTerrainLogic->getLayerHeight( pos.x, pos.y, layer );
		if( layer != LAYER_GROUND )
			pos.z += 1.0f;
	}
	else
	{
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y );
	}
	if( fabs( pos.z - center.z ) > options.maxZDelta )
		return FALSE;
	if( TheTerrainLogic->isCliffCell( pos.x, pos.y ) && layer == LAYER_GROUND )
		return FALSE;

	const PathfindCell *cell = TheAI->pathfinder()->getCell( layer, REAL_TO_INT_FLOOR( pos.x / PATHFIND_CELL_SIZE ),
		REAL_TO_INT_FLOOR( pos.y / PATHFIND_CELL_SIZE ) );
	if( cell == nullptr || cell->getType() == PathfindCell::CELL_IMPASSABLE )
		return FALSE;
	if( BitIsSet( options.flags, FPF_CLEAR_CELLS_ONLY ) && cell->getType() != PathfindCell::CELL_CLEAR )
		return FALSE;

	if( !BitIsSet( options.flags, FPF_IGNORE_WATER ) )
	{
		const Bool underWater = TheTerrainLogic->isUnderwater( pos.x, pos.y ) && layer == LAYER_GROUND;
		if( underWater || BitIsSet( options.flags, FPF_WATER_ONLY ) )
			return FALSE;
	}

	if( !BitIsSet( options.flags, FPF_IGNORE_ALL_OBJECTS ) )
	{
		GeometryInfo geometry( GEOMETRY_SPHERE, TRUE, 5.0f, 5.0f, 5.0f );
		ObjectIterator *iter = iteratePotentialCollisions( &pos, geometry, angle, true );
		MemoryPoolObjectHolder hold( iter );
		for( Object *them = iter->first(); them; them = iter->next() )
		{
			if( isInTheWay( them, options ) )
				return FALSE;
		}
	}

	if( options.sourceToPathToDest != nullptr )
	{
		const AIUpdateInterface *ai = options.sourceToPathToDest->getAIUpdateInterface();
		if( ai && !mayReach( options.sourceToPathToDest, ai, pos ) )
			return FALSE;
	}
	*result = pos;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// 866350 (E1; CB1E0C = 5, CB1E18 = 2 pi): a centre off the map as it is; else ring by ring, 5 apart, each from the start angle out to
/// both sides, one try on the first
Bool RA3PartitionManager::findPositionAround( const Coord3D *center, const FindPositionOptions *options, Coord3D *result )
{
	if( center == nullptr || result == nullptr || options == nullptr )
		return FALSE;
	Region3D extent;
	TheTerrainLogic->getMaximumPathfindExtent( &extent );
	if( !extent.containsWithin( center->asCoord2D() ) )
	{
		*result = *center;
		return TRUE;
	}
	const Real startAngle = options->startAngle == RANDOM_START_ANGLE ? GameLogicRandomValueReal( 0.0f, TWO_PI ) : options->startAngle;
	const Real ringSpacing = 5.0f;
	for( Real dist = options->minRadius; dist <= options->maxRadius; dist += ringSpacing )
	{
		const Real angleSpacing = dist == options->minRadius ? TWO_PI : (ringSpacing / (dist + 1.0f)) * (TWO_PI / 6.0f);
		const Int samples = REAL_TO_INT_CEIL( (TWO_PI / angleSpacing) / 2.0f );
		for( Int i = 0; i < samples; ++i )
		{
			if( tryPosition( *center, dist, startAngle + angleSpacing * i, *options, result ) )
				return TRUE;
			if( i != 0 && tryPosition( *center, dist, startAngle - angleSpacing * i, *options, result ) )
				return TRUE;
		}
	}
	return FALSE;
}
