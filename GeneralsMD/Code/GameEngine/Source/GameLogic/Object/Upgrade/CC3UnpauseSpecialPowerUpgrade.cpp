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

// CC3UnpauseSpecialPowerUpgrade.cpp -- Command & Conquer 3: a power of its object usable while it has an upgrade

#include "PreRTS.h"

#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CC3UnpauseSpecialPowerUpgrade.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
CC3UnpauseSpecialPowerUpgrade::CC3UnpauseSpecialPowerUpgrade( Thing *thing, const ModuleData *moduleData )
	: RA3UpgradeModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3UnpauseSpecialPowerUpgrade::~CC3UnpauseSpecialPowerUpgrade()
{
}

//-------------------------------------------------------------------------------------------------
void CC3UnpauseSpecialPowerUpgrade::upgradeImplementation()
{
	const CC3UnpauseSpecialPowerUpgradeModuleData *d = getCC3UnpauseSpecialPowerUpgradeModuleData();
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
void CC3UnpauseSpecialPowerUpgrade::undoUpgrade()
{
	const CC3UnpauseSpecialPowerUpgradeModuleData *d = getCC3UnpauseSpecialPowerUpgradeModuleData();
	for (BehaviorModule **b = getObject()->getBehaviorModules(); *b; ++b)
		if (RA3SpecialPowerModule *m = RA3SpecialPowerModule::fromBehavior( *b ))
			if (m->getSpecialPowerTemplate() == d->m_specialPower)
				m->pauseCountdown( TRUE );
}

//-------------------------------------------------------------------------------------------------
void CC3UnpauseSpecialPowerUpgrade::crc( Xfer *xfer )
{
	RA3UpgradeModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void CC3UnpauseSpecialPowerUpgrade::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3UpgradeModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void CC3UnpauseSpecialPowerUpgrade::loadPostProcess()
{
	RA3UpgradeModule::loadPostProcess();
}
