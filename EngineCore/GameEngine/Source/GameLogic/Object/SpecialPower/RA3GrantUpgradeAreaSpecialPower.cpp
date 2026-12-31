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

// RA3GrantUpgradeAreaSpecialPower.cpp -- SAGE 2.0 GrantUpgradeAreaOfEffectSpecialPower and StealthUpgrade

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/Xfer.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/RA3GrantUpgradeAreaSpecialPower.h"
#include "GameLogic/Module/StealthUpdate.h"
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

//-------------------------------------------------------------------------------------------------
RA3StealthUpgrade::RA3StealthUpgrade( Thing *thing, const ModuleData *moduleData ) : RA3UpgradeModule( thing, moduleData ) { }
RA3StealthUpgrade::~RA3StealthUpgrade() { }
void RA3StealthUpgrade::crc( Xfer *xfer ) { RA3UpgradeModule::crc( xfer ); }
void RA3StealthUpgrade::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3UpgradeModule::xfer( xfer );
}
void RA3StealthUpgrade::loadPostProcess() { RA3UpgradeModule::loadPostProcess(); }

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x603158 / 0x603165 (E1 + E2): directly toggles OBJECT_STATUS_CAN_STEALTH.
// CSE_CC3_STEALTH_UPGRADE_OLD=1 or CSE_CC3_INVISIBILITY_OLD=1: preserves legacy StealthUpdate::receiveGrant fallback.
void RA3StealthUpgrade::canStealth( Bool on )
{
	const char *suOld = CSE_LOGIC_ENV("CSE_CC3_STEALTH_UPGRADE_OLD");
	const char *invOld = CSE_LOGIC_ENV("CSE_CC3_INVISIBILITY_OLD");
	if ((suOld != nullptr && suOld[0] == '1') || (invOld != nullptr && invOld[0] == '1'))
	{
		StealthUpdate *stealth = getObject()->getStealth();
		if (stealth != nullptr && stealth->isGrantedBySpecialPower())
		{
			stealth->receiveGrant( on, 0 );
			return;
		}
	}
	getObject()->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_CAN_STEALTH ), on );
}
