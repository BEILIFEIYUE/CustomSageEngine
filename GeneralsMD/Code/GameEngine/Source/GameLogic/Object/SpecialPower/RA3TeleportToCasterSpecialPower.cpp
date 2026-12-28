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

// RA3TeleportToCasterSpecialPower.cpp -- a teleport (RA3TeleportToCasterSpecialPower.h)

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/RA3TeleportToCasterSpecialPower.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Module/RA3StoreObjectsSpecialPower.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3Orders.h"

//-------------------------------------------------------------------------------------------------
void RA3TeleportToCasterSpecialPowerModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3SpecialAbilityUpdateModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "TeleportMinRadius", INI::parseReal, nullptr, offsetof( RA3TeleportToCasterSpecialPowerModuleData, m_minRadius ) },
		{ "TeleportMaxRadius", INI::parseReal, nullptr, offsetof( RA3TeleportToCasterSpecialPowerModuleData, m_maxRadius ) },
		{ "TeleportTriggerFX", SageFXListStore::parseRA3FXList, nullptr, offsetof( RA3TeleportToCasterSpecialPowerModuleData, m_triggerFX ) },
		{ "TeleportTargetFX", SageFXListStore::parseRA3FXList, nullptr, offsetof( RA3TeleportToCasterSpecialPowerModuleData, m_targetFX ) },
		{ "TeleportKillInBadSpot", INI::parseBool, nullptr, offsetof( RA3TeleportToCasterSpecialPowerModuleData, m_killInBadSpot ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3TeleportToCasterSpecialPower::RA3TeleportToCasterSpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialAbilityUpdate( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3TeleportToCasterSpecialPower::~RA3TeleportToCasterSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
void RA3TeleportToCasterSpecialPower::onTriggered( Object *, const Coord3D &at )
{
	const RA3TeleportToCasterSpecialPowerModuleData *d = getRA3TeleportToCasterSpecialPowerModuleData();
	std::vector<ObjectID> who;
	if (!takeStored( who ))
		return;
	teleport( who, at );
	if (d->m_targetFX != nullptr)
		SageFXList::doFXPos( d->m_targetFX, &at );
}

//-------------------------------------------------------------------------------------------------
Bool RA3TeleportToCasterSpecialPower::takeStored( std::vector<ObjectID> &out )
{
	static const NameKeyType key = NAMEKEY( "RA3StoreObjectsSpecialPower" );
	for (BehaviorModule **m = getObject()->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
		{
			RA3StoreObjectsSpecialPower *store = static_cast<RA3StoreObjectsSpecialPower *>( *m );
			if (store->ra3Stored().empty())
				continue;
			out = store->ra3Stored();
			store->ra3ClearStore();
			return TRUE;
		}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3TeleportToCasterSpecialPower::teleport( const std::vector<ObjectID> &who, const Coord3D &at )
{
	const RA3TeleportToCasterSpecialPowerModuleData *d = getRA3TeleportToCasterSpecialPowerModuleData();
	FindPositionOptions options;
	options.minRadius = d->m_minRadius;
	options.maxRadius = d->m_maxRadius;
	const Real step = TWO_PI / (Real)who.size();
	Real angle = 0.0f;
	for (ObjectID id : who)
	{
		options.startAngle = angle;
		angle += step;
		Object *obj = TheGameLogic->findObjectByID( id );
		if (obj == nullptr || RA3WeaponStatuses::isOn( obj, "INSIDE_GARRISON" ) || RA3WeaponStatuses::isOn( obj, "CARRYING_FLAG" ))
			continue;
		if (d->m_triggerFX != nullptr)
			SageFXList::doFXObj( d->m_triggerFX, obj );
		Coord3D to = at;
		Real heading = obj->getOrientation();
		const Bool found = ThePartitionManager->findPositionAround( &at, &options, &to );
		if (found)
			heading = DETMATH_atan2f( to.y - at.y, to.x - at.x );
		else
			to = at;
		obj->setOrientation( heading );
		obj->setPosition( &to );
		if (RA3HordeContain *squad = RA3HordeContain::of( obj ))
			squad->membersTeleport( to, heading );
		if (AIUpdateInterface *ai = obj->getAI())
			RA3Orders::aiIdle( ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_PLAYER );
		if (d->m_triggerFX != nullptr)
			SageFXList::doFXObj( d->m_triggerFX, obj );
		if (!d->m_killInBadSpot)
			continue;
		const PathfindCell *cell = TheAI->pathfinder()->getCell( LAYER_GROUND, &to );
		const PathfindCell::CellType cellType = cell ? cell->getType() : PathfindCell::CELL_IMPASSABLE;
		const Bool cells20 = RA3Pathfinder::get() != nullptr && !RA3Pathfinder::get()->ra3Map10();
		const Int type = cells20 ? RA3Pathfinder::get()->ra3TypeAt( 1, to ) : 0;
		if (!found || (cells20 ? type < 0 || type == 1 || type == 2 || type == 5 || type == 6 || type == 7
			: cellType == PathfindCell::CELL_IMPASSABLE || cellType == PathfindCell::CELL_CLIFF || cellType == PathfindCell::CELL_WATER))
			obj->kill( DAMAGE_UNRESISTABLE, DEATH_NORMAL );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3TeleportToCasterSpecialPower::crc( Xfer *xfer )
{
	RA3SpecialAbilityUpdate::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3TeleportToCasterSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialAbilityUpdate::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3TeleportToCasterSpecialPower::loadPostProcess()
{
	RA3SpecialAbilityUpdate::loadPostProcess();
}
