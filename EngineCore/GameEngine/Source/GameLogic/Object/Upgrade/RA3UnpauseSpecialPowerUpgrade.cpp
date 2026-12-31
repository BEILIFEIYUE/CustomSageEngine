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

// RA3UnpauseSpecialPowerUpgrade.cpp -- SAGE 2.0 UnpauseSpecialPowerUpgrade

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3UnpauseSpecialPowerUpgrade.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"

//-------------------------------------------------------------------------------------------------
void RA3UnpauseSpecialPowerUpgradeModuleData::parseSpecialPower( INI *ini, void *, void *store, const void * )
{
	const char *name = ini->getNextToken();
	if (TheRA3SpecialPowerStore != nullptr && name != nullptr)
		*static_cast<const RA3SpecialPowerTemplate **>( store ) = TheRA3SpecialPowerStore->findSpecialPowerTemplate( name );
}

//-------------------------------------------------------------------------------------------------
void RA3UnpauseSpecialPowerUpgradeModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3UpgradeModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate",  RA3UnpauseSpecialPowerUpgradeModuleData::parseSpecialPower, nullptr, offsetof( RA3UnpauseSpecialPowerUpgradeModuleData, m_specialPower ) },
		{ "ObeyRechageOnTrigger",  INI::parseBool,                                             nullptr, offsetof( RA3UnpauseSpecialPowerUpgradeModuleData, m_obeyRecharge ) },
		{ "ObeyRechargeOnTrigger", INI::parseBool,                                             nullptr, offsetof( RA3UnpauseSpecialPowerUpgradeModuleData, m_obeyRecharge ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3UnpauseSpecialPowerUpgrade::RA3UnpauseSpecialPowerUpgrade( Thing *thing, const ModuleData *moduleData )
	: RA3UpgradeModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3UnpauseSpecialPowerUpgrade::~RA3UnpauseSpecialPowerUpgrade()
{
}

//-------------------------------------------------------------------------------------------------
void RA3UnpauseSpecialPowerUpgrade::upgradeImplementation()
{
	const RA3UnpauseSpecialPowerUpgradeModuleData *d = getRA3UnpauseSpecialPowerUpgradeModuleData();
	for (BehaviorModule **b = getObject()->getBehaviorModules(); *b; ++b)
	{
		RA3SpecialPowerModule *m = RA3SpecialPowerModule::fromBehavior( *b );
		if (m == nullptr || m->getSpecialPowerTemplate() != d->m_specialPower)
			continue;
		m->pauseCountdown( FALSE );
		if (!d->m_obeyRecharge)
			m->setReadyFrame( TheGameLogic->getFrame() );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3UnpauseSpecialPowerUpgrade::undoUpgrade()
{
	const RA3UnpauseSpecialPowerUpgradeModuleData *d = getRA3UnpauseSpecialPowerUpgradeModuleData();
	for (BehaviorModule **b = getObject()->getBehaviorModules(); *b; ++b)
		if (RA3SpecialPowerModule *m = RA3SpecialPowerModule::fromBehavior( *b ))
			if (m->getSpecialPowerTemplate() == d->m_specialPower)
				m->pauseCountdown( TRUE );
}

//-------------------------------------------------------------------------------------------------
void RA3UnpauseSpecialPowerUpgrade::crc( Xfer *xfer )
{
	RA3UpgradeModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3UnpauseSpecialPowerUpgrade::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3UpgradeModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3UnpauseSpecialPowerUpgrade::loadPostProcess()
{
	RA3UpgradeModule::loadPostProcess();
}
