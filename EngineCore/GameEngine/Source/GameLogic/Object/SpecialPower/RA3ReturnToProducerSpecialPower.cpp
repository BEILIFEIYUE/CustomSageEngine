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
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/GameLogic.h"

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
/// CSE_RA3_RECALL_POWER_OLD=1, and Command & Conquer 3's games: it returns by itself, once the power goes off
static Bool ownSteps()
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_RECALL_POWER_OLD" );
	return TheGlobalData->m_ra3Only && !Sage::tiberiumGame() && RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

/// (7550B0) the airfield it landed at last, or the nearest that takes it; nullptr: none, or it is at one. CSE_RA3_JET_FIELD_OLD=1: what made it
static Object *homeOf( const Object *aircraft )
{
	const RA3JetAIUpdate *jet = RA3JetAIUpdate::of( aircraft );
	if( jet != nullptr && RA3JetAIUpdate::ra3OwnFields() )
		return jet->ra3Home();
	AIUpdateInterface *ai = const_cast<AIUpdateInterface *>( aircraft->getAI() );
	const Bool flies = ai != nullptr && RA3AIUpdateInterface::fromAI( ai )->getRA3JetAIUpdate() != nullptr;
	return flies ? TheGameLogic->findObjectByID( aircraft->getProducerID() ) : nullptr;
}

/// (737850) only with an airfield to return to
Bool RA3ReturnToProducerSpecialPower::ra3CanUse( const Coord3D *at ) const
{
	return RA3SpecialPowerModule::ra3CanUse( at ) && ( !ownSteps() || homeOf( getObject() ) != nullptr );
}

/// (7CA050) it is told to go into its airfield, the machine's order; then the power goes off. Without an airfield neither
void RA3ReturnToProducerSpecialPower::doSpecialPower( UnsignedInt commandOptions )
{
	if( ownSteps() )
	{
		Object *home = homeOf( getObject() );
		if( home == nullptr )
			return;
		{
			const RA3Orders::AsCommand asCommand;	// (7CA050 -> 787500)
			RA3Orders::aiEnter( getObject()->getAI(), RA3Orders::ORIGIN_EFFECT, home, CMD_FROM_AI );
		}
	}
	RA3SpecialPowerModule::doSpecialPower( commandOptions );
}

void RA3ReturnToProducerSpecialPower::onTriggerSpecialPower( const Coord3D * )
{
	if( ownSteps() )
		return;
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
