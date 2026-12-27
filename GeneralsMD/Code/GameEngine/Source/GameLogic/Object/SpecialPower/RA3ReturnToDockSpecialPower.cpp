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

// RA3ReturnToDockSpecialPower.cpp -- back to a refinery (RA3ReturnToDockSpecialPower.h)

#include "PreRTS.h"

#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/DockUpdate.h"
#include "GameLogic/Module/RA3ReturnToDockSpecialPower.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Module/RA3QueueDockBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Orders.h"

//-------------------------------------------------------------------------------------------------
RA3ReturnToDockSpecialPower::RA3ReturnToDockSpecialPower( Thing *thing, const ModuleData *moduleData ) : RA3SpecialPowerModule( thing, moduleData ) { }
RA3ReturnToDockSpecialPower::~RA3ReturnToDockSpecialPower() { }
void RA3ReturnToDockSpecialPower::crc( Xfer *xfer ) { RA3SpecialPowerModule::crc( xfer ); }
/** Xfer method: version 1, initial version */
void RA3ReturnToDockSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
}
void RA3ReturnToDockSpecialPower::loadPostProcess() { RA3SpecialPowerModule::loadPostProcess(); }

//-------------------------------------------------------------------------------------------------
/// (63150E, 7C9EB0) the order has the source of the last one it was given
void RA3ReturnToDockSpecialPower::doSpecialPower( UnsignedInt commandOptions )
{
	RA3SpecialPowerModule::doSpecialPower( commandOptions );
	AIUpdateInterface *ai = getObject()->getAI();
	if (ai == nullptr || getObject()->getControllingPlayer() == nullptr)
		return;
	const SupplyTruckAIInterface *truck = ai->getSupplyTruckAIInterface();
	const Bool loaded = truck != nullptr && truck->getNumberBoxes() > 0;
	Object *to = refinery( !loaded );
	if (to == nullptr)
		return;
	if (loaded)
	{
		{
			const RA3Orders::AsCommand asCommand;	// (7C9EB0 -> 787500)
			ai->aiDock( to, ai->getLastCommandSource() );
		}
		return;
	}
	Coord3D at;
	RA3QueueDockBehavior *queueDock = RA3QueueDockBehavior::isOld() ? nullptr : RA3QueueDockBehavior::of( to );
	DockUpdateInterface *dock = to->getDockUpdateInterface();
	if (queueDock != nullptr || dock != nullptr)
	{
		if (queueDock != nullptr)
			queueDock->getPlace( RA3QueueDockBehavior::PLACE_ENTER, at );
		else
			dock->getEnterPosition( getObject(), &at );
		{
			const RA3Orders::AsCommand asCommand;	// (7C9EB0 -> 787500)
			RA3Orders::aiMoveToPosition( ai, RA3Orders::ORIGIN_EFFECT, &at, ai->getLastCommandSource() );
		}
	}
}

//-------------------------------------------------------------------------------------------------
Object *RA3ReturnToDockSpecialPower::refinery( Bool ) const
{
	return TheGameLogic->findObjectByID( getObject()->getProducerID() );
}
