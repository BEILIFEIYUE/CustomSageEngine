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

// CC3StoreObjectsSpecialPower.cpp -- Command & Conquer 3: what is at a place, remembered (CC3StoreObjectsSpecialPower.h)

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/CC3StoreObjectsSpecialPower.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"

#include <algorithm>

//-------------------------------------------------------------------------------------------------
void CC3StoreObjectsSpecialPowerModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3SpecialAbilityUpdateModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "CC3Radius", INI::parseReal, nullptr, offsetof( CC3StoreObjectsSpecialPowerModuleData, m_radius ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
CC3StoreObjectsSpecialPower::CC3StoreObjectsSpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialAbilityUpdate( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3StoreObjectsSpecialPower::~CC3StoreObjectsSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
CC3StoreObjectsSpecialPower *CC3StoreObjectsSpecialPower::withStored( const Object *obj )
{
	static const NameKeyType key = NAMEKEY( "CC3StoreObjectsSpecialPower" );
	for (BehaviorModule **m = obj ? obj->getBehaviorModules() : nullptr; m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
		{
			CC3StoreObjectsSpecialPower *store = static_cast<CC3StoreObjectsSpecialPower *>( *m );
			if (!store->m_stored.empty())
				return store;
		}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void CC3StoreObjectsSpecialPower::onTriggered( Object *, const Coord3D &at )
{
	const CC3StoreObjectsSpecialPowerModuleData *d = getCC3StoreObjectsSpecialPowerModuleData();
	const RA3SpecialPowerTemplate *power = d->m_specialPowerTemplate;
	Object *user = getObject();
	m_stored.clear();
	PartitionFilterSameMapStatus filterMap( user );
	PartitionFilterAlive filterAlive;
	PartitionFilter *filters[] = { &filterAlive, &filterMap, nullptr };
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( &at, d->m_radius, FROM_CENTER_2D, filters, ITER_SORTED_NEAR_TO_FAR );
	MemoryPoolObjectHolder hold( iter );
	for (Object *o = iter->first(); o != nullptr; o = iter->next())
	{
		if (o == user || o->testStatus( OBJECT_STATUS_UNSELECTABLE ))
			continue;
		if (power != nullptr && ( ( power->getRA3ObjectFilter() != nullptr && !power->getRA3ObjectFilter()->matches( o, user ) ) ||
		    !power->ra3TargetAllows( o ) ))
			continue;
		if (Object *squad = RA3HordeMemberUpdate::squadOf( o ))
			o = squad;
		if (std::find( m_stored.begin(), m_stored.end(), o->getID() ) == m_stored.end())
			m_stored.push_back( o->getID() );
	}
}

//-------------------------------------------------------------------------------------------------
void CC3StoreObjectsSpecialPower::crc( Xfer *xfer )
{
	RA3SpecialAbilityUpdate::crc( xfer );
	for (ObjectID &id : m_stored)
		xfer->xferObjectID( &id );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void CC3StoreObjectsSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialAbilityUpdate::xfer( xfer );
	UnsignedInt count = (UnsignedInt)m_stored.size();
	xfer->xferUnsignedInt( &count );
	m_stored.resize( count, INVALID_ID );
	for (ObjectID &id : m_stored)
		xfer->xferObjectID( &id );
}

//-------------------------------------------------------------------------------------------------
void CC3StoreObjectsSpecialPower::loadPostProcess()
{
	RA3SpecialAbilityUpdate::loadPostProcess();
}
