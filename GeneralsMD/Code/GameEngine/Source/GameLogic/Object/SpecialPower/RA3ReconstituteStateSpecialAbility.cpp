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

#include "GameLogic/Module/RA3ReconstituteStateSpecialAbility.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3StoreCurrentStateUpdate.h"
#include "Common/LogicSwitch.h"
#include "Common/Xfer.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "Common/SageGame.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/RA3ObjectStatuses.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3EncloseUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"

namespace
{
Bool ra3ReconstituteRestoreOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TIMEBELT_RESTORE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// CSE_RA3_TIMEBELT_LAND_OLD=1: the ground's height alone, and it lives wherever it comes back to, as before
Bool ra3BeltLandsOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TIMEBELT_LAND_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

/// (7D42E0, 866350, 85B3A0 E1) not onto the stored place itself but the nearest free one, within 1000 of it, under water too: one logic
/// draw, the search's first angle. Nothing is searched for when it has not moved. CSE_RA3_TIMEBELT_SPOT_OLD=1: the stored place, as before
/// CSE_RA3_TIMEBELT_STATE_OLD=1: it keeps its statuses, its layer is worked out from the place, as before
Bool ra3BeltStateOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TIMEBELT_STATE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

Coord3D ra3PlaceToReturnTo( const Object *obj, const Coord3D &stored, Int storedLayer, Bool *cannotStand )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TIMEBELT_SPOT_OLD");
	const Coord3D *now = obj->getPosition();
	if ((old != nullptr && old[0] == '1') || (stored.x == now->x && stored.y == now->y && stored.z == now->z))
		return stored;
	FindPositionOptions search;
	search.flags = FPF_IGNORE_WATER;
	search.maxRadius = 1000.0f;
	Coord3D place = stored;
	ThePartitionManager->findPositionAround(&stored, &search, &place);
	if (ra3BeltLandsOn())
	{
		// (7D42E0 E1) on the surface it was on, a bridge or the ground; higher only when it was higher, and never over water: there
		// it is on the bottom
		const PathfindLayerEnum layer = storedLayer != 0 && ra3BeltStateOn() ? (PathfindLayerEnum)storedLayer :
			TheTerrainLogic->getLayerForDestination(&stored);
		place.z = TheTerrainLogic->getLayerHeight(place.x, place.y, layer);
		if (stored.z > place.z && !TheTerrainLogic->isUnderwater(place.x, place.y))
			place.z = stored.z;
		if (cannotStand != nullptr)
			if (AIUpdateInterface *ai = const_cast<Object *>(obj)->getAI())
				*cannotStand = !RA3Pathfinder::get()->ra3PointTakes(obj, place, (Int)layer, ai->getIgnoredObstacleID());	// (69BB70 E1)
		return place;
	}
	// (one stored above the ground there keeps its height)
	const Real ground = TheTerrainLogic->getGroundHeight(place.x, place.y);
	place.z = stored.z > ground ? stored.z : ground;
	return place;
}
} // namespace

void RA3ReconstituteStateSpecialAbilityModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	static const FieldParse dataFieldParse[] =
	{
		{ "UpdateModuleId", INI::parseAsciiString, nullptr, offsetof(RA3ReconstituteStateSpecialAbilityModuleData, m_updateModuleId) },
		{ "TimeStepsBack", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3ReconstituteStateSpecialAbilityModuleData, m_stepsBack) },
		{ "LeaveFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3ReconstituteStateSpecialAbilityModuleData, m_leaveFX) },
		{ "ReturnFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3ReconstituteStateSpecialAbilityModuleData, m_returnFX) },
		{ "Modifier", INI::parseAsciiString, nullptr, offsetof(RA3ReconstituteStateSpecialAbilityModuleData, m_modifier) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
	RA3SpecialAbilityUpdateModuleData::buildFieldParse(p);
}

RA3ReconstituteStateSpecialAbility::RA3ReconstituteStateSpecialAbility( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialAbilityUpdate( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

RA3ReconstituteStateSpecialAbility::~RA3ReconstituteStateSpecialAbility() {}

#include "RA3ReconstituteStateSpecialAbilityOld.inl"

//-------------------------------------------------------------------------------------------------
Bool RA3ReconstituteStateSpecialAbility::initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *power, const Object *target, const Coord3D *at,
	const Waypoint *way, UnsignedInt options )
{
	return ownMachine() ? RA3SpecialAbilityUpdate::initiateIntentToDoSpecialPower( power, target, at, way, options ) : goBackOld( power );
}

//-------------------------------------------------------------------------------------------------
/** (7D42E0) the ability's trigger; LeavePositionFX; then all its module has kept of it from TimeStepsBack ago: its health, its facing, its statuses
	* gone, its layer, its place, or the nearest free one. Where it could not stand it dies, and is put there all the same. More than 5 over the
	* surface there, or coming from more than 5 higher, it falls from that place (771420 with no speed), and in the first case is told to come down
	* (command 89). The dome at that place has it now (7C9DE0). PostReconstituteAttributeModifier; ReturnPositionFX. It is told nothing else: its
	* command is given back */
void RA3ReconstituteStateSpecialAbility::trigger()
{
	RA3SpecialAbilityUpdate::trigger();
	const RA3ReconstituteStateSpecialAbilityModuleData *d = getRA3ReconstituteStateSpecialAbilityModuleData();
	Object *obj = getObject();
	if( d->m_leaveFX != nullptr )
		SageFXList::doFXPos( d->m_leaveFX, obj->getPosition() );
	RA3StoreCurrentStateUpdate *store = RA3StoreCurrentStateUpdate::of( obj, d->m_updateModuleId );
	const RA3StoreCurrentStateUpdate::Snapshot *kept = store != nullptr ? store->findSnapshotStepsBack( d->m_stepsBack ) : nullptr;
	if( kept == nullptr )
		return;
	const RA3StoreCurrentStateUpdate::Snapshot then = *kept;

	BodyModuleInterface *body = obj->getBodyModule();
	if( body != nullptr && then.health != body->getHealth() )
		body->internalChangeHealth( then.health - body->getHealth() );
	obj->setOrientation( then.facing );
	RA3WeaponStatuses::takeAllOff( obj );
	if( then.layer != 0 && then.layer != (Int)obj->getLayer() )
		obj->setLayer( (PathfindLayerEnum)then.layer );

	Coord3D place = then.pos;
	Bool falls = FALSE, comesDown = FALSE;
	const Coord3D *now = obj->getPosition();
	if( place.x != now->x || place.y != now->y || place.z != now->z )
	{
		FindPositionOptions search;
		search.flags = FPF_IGNORE_WATER;
		search.maxRadius = 1000.0f;
		ThePartitionManager->findPositionAround( &then.pos, &search, &place );
		if( const AIUpdateInterface *ai = obj->getAI() )
			if( !RA3Pathfinder::get()->ra3PointTakes( obj, place, (Int)obj->getLayer(), ai->getIgnoredObstacleID() ) )	// (69BB70 E1)
				obj->kill( DAMAGE_UNRESISTABLE, DEATH_NORMAL );
		place.z = TheTerrainLogic->getLayerHeight( place.x, place.y, obj->getLayer() );
		// (85B9D0) off the bridges the sea's surface where it is higher. CSE_RA3_RETURN_WATER_OLD=1: the ground under it
		Real sea = 0.0f;
		const Bool water = TheTerrainLogic->isUnderwater( place.x, place.y, &sea );
		if( water && sea > place.z && obj->getLayer() <= LAYER_GROUND && RA3PhysicsBehavior::ra3Own( CSE_LOGIC_ENV("CSE_RA3_RETURN_WATER_OLD") ) )
			place.z = sea;
		if( then.pos.z > place.z && !water )
		{
			falls = comesDown = then.pos.z - place.z > 5.0f;
			place.z = then.pos.z;
		}
		else
		{
			// (7D45C2-7D45DB, E2) higher than where it was then, not than the ground there. CSE_RA3_RETURN_FALL_OLD=1: than the ground
			const Bool old = !RA3PhysicsBehavior::ra3Own( CSE_LOGIC_ENV("CSE_RA3_RETURN_FALL_OLD") );
			falls = !water && now->z - ( old ? place.z : then.pos.z ) > 5.0f;
		}
	}
	obj->setPosition( &place );
	RA3AttachUpdate::placedAtOnce( obj );		// (7D42E0 -> 745940)
	if( falls && obj->getPhysics() != nullptr )
	{
		Coord3D still;
		still.zero();
		obj->setDisabledUntil( DISABLED_FREEFALL, FOREVER );
		RA3PhysicsBehavior::ra3Throw( obj, still );
	}
	if( comesDown && obj->getAI() != nullptr && !obj->isEffectivelyDead() )
		if( RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ) )
			if( !ai->ra3UnderChute() )
				ai->ra3ComeDownByChute( ai->getLastCommandSource() );
	RA3EncloseUpdate::isPut( obj );
	if( d->m_modifier.isNotEmpty() )
		if( SageAttributeModifierPool *pool = SageAttributeModifierPool::of( obj ) )
			pool->add( d->m_modifier );
	if( d->m_returnFX != nullptr )
		SageFXList::doFXPos( d->m_returnFX, obj->getPosition() );
}

void RA3ReconstituteStateSpecialAbility::crc( Xfer *xfer )
{
	if( ownMachine() )
		RA3SpecialAbilityUpdate::crc( xfer );
	else
		UpdateModule::crc( xfer );
}

/** Version Info:
	* 1: Initial version
	* 2: the ability it is, whole */
void RA3ReconstituteStateSpecialAbility::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	if (version >= 2)
		RA3SpecialAbilityUpdate::xfer( xfer );
	else
		UpdateModule::xfer( xfer );
}
void RA3ReconstituteStateSpecialAbility::loadPostProcess() { RA3SpecialAbilityUpdate::loadPostProcess(); }
