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

// RA3GrantUpgradeAreaSpecialPower.cpp -- upgrades for what is round a place (RA3GrantUpgradeAreaSpecialPower.h)

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3GrantUpgradeAreaSpecialPower.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3UpgradeTemplate.h"

//-------------------------------------------------------------------------------------------------
static void parseFilter( INI *ini, void *, void *store, const void * )
{
	static_cast<RA3ObjectFilter *>( store )->parse( ini );
}

//-------------------------------------------------------------------------------------------------
void RA3GrantUpgradeAreaSpecialPowerModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3SpecialPowerModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "Radius", INI::parseReal, nullptr, offsetof( RA3GrantUpgradeAreaSpecialPowerModuleData, m_radius ) },
		{ "AcceptObjectFilter", parseFilter, nullptr, offsetof( RA3GrantUpgradeAreaSpecialPowerModuleData, m_filter ) },
		{ "UpgradeTemplate", INI::parseAsciiStringVector, nullptr, offsetof( RA3GrantUpgradeAreaSpecialPowerModuleData, m_upgrades ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3GrantUpgradeAreaSpecialPower::RA3GrantUpgradeAreaSpecialPower( Thing *thing, const ModuleData *moduleData ) : RA3SpecialPowerModule( thing, moduleData ) { }
RA3GrantUpgradeAreaSpecialPower::~RA3GrantUpgradeAreaSpecialPower() { }
void RA3GrantUpgradeAreaSpecialPower::crc( Xfer *xfer ) { RA3SpecialPowerModule::crc( xfer ); }
/** Xfer method: version 1, initial version */
void RA3GrantUpgradeAreaSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
}
void RA3GrantUpgradeAreaSpecialPower::loadPostProcess() { RA3SpecialPowerModule::loadPostProcess(); }

//-------------------------------------------------------------------------------------------------
/// (61927C, 7848C0) each one it has not got
void RA3GrantUpgradeAreaSpecialPower::grant( Object *obj ) const
{
	for (const AsciiString &name : getRA3GrantUpgradeAreaSpecialPowerModuleData()->m_upgrades)
	{
		const RA3UpgradeTemplate *upgrade = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade( name ) : nullptr;
		if (upgrade != nullptr && !RA3ObjectExtension::hasUpgrade( obj, upgrade ))
			RA3ObjectExtension::giveUpgrade( obj, upgrade );
	}
}

//-------------------------------------------------------------------------------------------------
/// (640F30, 7C7E50) that one alone, whatever it is
void RA3GrantUpgradeAreaSpecialPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	RA3SpecialPowerModule::doSpecialPowerAtObject( obj, commandOptions );
	if (obj != nullptr)
		grant( obj );
}

//-------------------------------------------------------------------------------------------------
/// (630A9B, 7C7E80) what the filter takes and is alive within Radius (from centre to centre, flat)
void RA3GrantUpgradeAreaSpecialPower::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	RA3SpecialPowerModule::doSpecialPowerAtLocation( loc, angle, commandOptions );
	if (loc == nullptr)
		return;
	const RA3GrantUpgradeAreaSpecialPowerModuleData *d = getRA3GrantUpgradeAreaSpecialPowerModuleData();
	PartitionFilterAlive alive;
	PartitionFilter *filters[] = { &alive, nullptr };
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( loc, d->m_radius, FROM_CENTER_2D, filters );
	MemoryPoolObjectHolder hold( iter );
	for (Object *obj = iter->first(); obj != nullptr; obj = iter->next())
		if (d->m_filter.matches( obj, getObject() ))
			grant( obj );
}
