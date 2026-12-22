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

// RA3ReturnToProducerSpecialPower.cpp -- 1:1 module for ReturnToProducerSpecialPower.xsd

#include "PreRTS.h"

#include "Common/Xfer.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/Module/RA3ReturnToProducerSpecialPower.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
RA3ReturnToProducerSpecialPower::RA3ReturnToProducerSpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialPowerModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3ReturnToProducerSpecialPower::~RA3ReturnToProducerSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
void RA3ReturnToProducerSpecialPower::onTriggerSpecialPower( const Coord3D * )
{
	if (AIUpdateInterface *ai = getObject()->getAI())
		if (RA3JetAIUpdate *jet = RA3AIUpdateInterface::fromAI(ai)->getRA3JetAIUpdate())
			jet->ra3ReturnToBase();
}

//-------------------------------------------------------------------------------------------------
void RA3ReturnToProducerSpecialPower::crc( Xfer *xfer )
{
	RA3SpecialPowerModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3ReturnToProducerSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3ReturnToProducerSpecialPower::loadPostProcess()
{
	RA3SpecialPowerModule::loadPostProcess();
}
