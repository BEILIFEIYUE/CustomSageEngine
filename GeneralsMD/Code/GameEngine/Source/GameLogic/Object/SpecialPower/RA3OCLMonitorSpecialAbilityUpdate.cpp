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

// RA3OCLMonitorSpecialAbilityUpdate.cpp -- an ability that lasts as long as what its power has made (RA3OCLMonitorSpecialAbilityUpdate.h)

#include "PreRTS.h"

#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3OCLMonitorSpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3OCLMonitorUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
RA3OCLMonitorSpecialAbilityUpdate::RA3OCLMonitorSpecialAbilityUpdate( Thing *thing, const ModuleData *moduleData ) : RA3SpecialAbilityUpdate( thing, moduleData ) { }
RA3OCLMonitorSpecialAbilityUpdate::~RA3OCLMonitorSpecialAbilityUpdate() { }

//-------------------------------------------------------------------------------------------------
RA3OCLMonitorSpecialAbilityUpdate *RA3OCLMonitorSpecialAbilityUpdate::of( const Object *obj, const RA3SpecialPowerTemplate *power )
{
	static const NameKeyType key = NAMEKEY( "RA3OCLMonitorSpecialAbilityUpdate" );
	for (BehaviorModule **m = obj != nullptr ? obj->getBehaviorModules() : nullptr; m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
		{
			RA3OCLMonitorSpecialAbilityUpdate *monitor = static_cast<RA3OCLMonitorSpecialAbilityUpdate *>( *m );
			if (monitor->ra3IsForPower( power ))
				return monitor;
		}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/// (757370)
void RA3OCLMonitorSpecialAbilityUpdate::release()
{
	std::vector<ObjectID> made;
	made.swap( m_made );
	for (const ObjectID id : made)
		if (Object *o = TheGameLogic->findObjectByID( id ))
			RA3OCLMonitorUpdate::ra3Release( o );
}

//-------------------------------------------------------------------------------------------------
/// (757460)
Bool RA3OCLMonitorSpecialAbilityUpdate::initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *specialPowerTemplate,
	const Object *targetObj, const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions )
{
	const Bool done = RA3SpecialAbilityUpdate::initiateIntentToDoSpecialPower( specialPowerTemplate, targetObj, targetPos, way, commandOptions );
	release();
	return done;
}

//-------------------------------------------------------------------------------------------------
/// (7894B0)
UpdateSleepTime RA3OCLMonitorSpecialAbilityUpdate::update()
{
	for (size_t i = 0; i < m_made.size();)
	{
		const Object *o = TheGameLogic->findObjectByID( m_made[i] );
		if (o == nullptr || o->isEffectivelyDead() || RA3WeaponStatuses::isOn( o, "OCLMONITOR_COMPLETED_TASK" ))
			m_made.erase( m_made.begin() + i );
		else
			++i;
	}
	return RA3SpecialAbilityUpdate::update();
}

//-------------------------------------------------------------------------------------------------
/// (789450)
void RA3OCLMonitorSpecialAbilityUpdate::onDelete()
{
	release();
	RA3SpecialAbilityUpdate::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3OCLMonitorSpecialAbilityUpdate::crc( Xfer *xfer )
{
	RA3SpecialAbilityUpdate::crc( xfer );
	Int count = (Int)m_made.size();
	xfer->xferInt( &count );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method: version 1, initial version (7991C0) */
//-------------------------------------------------------------------------------------------------
void RA3OCLMonitorSpecialAbilityUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialAbilityUpdate::xfer( xfer );
	UnsignedShort count = (UnsignedShort)m_made.size();
	xfer->xferUnsignedShort( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		m_made.assign( count, INVALID_ID );
	for (ObjectID &id : m_made)
		xfer->xferObjectID( &id );
}
void RA3OCLMonitorSpecialAbilityUpdate::loadPostProcess() { RA3SpecialAbilityUpdate::loadPostProcess(); }
