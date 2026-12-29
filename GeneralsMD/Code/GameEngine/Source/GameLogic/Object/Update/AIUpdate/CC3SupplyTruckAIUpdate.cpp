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

// CC3SupplyTruckAIUpdate.cpp -- Command & Conquer 3 / Kane's Wrath SAGE 2.0 derived harvester AI

#include "PreRTS.h"

#include "GameLogic/Module/CC3AIUpdateInterface.h"
#include "GameLogic/Module/CC3SupplyTruckAIUpdate.h"

//-------------------------------------------------------------------------------------------------
CC3SupplyTruckAIUpdate::CC3SupplyTruckAIUpdate( Thing *thing, const ModuleData *moduleData )
	: RA3SupplyTruckAIUpdate( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3SupplyTruckAIUpdate::~CC3SupplyTruckAIUpdate()
{
}

//-------------------------------------------------------------------------------------------------
AIStateMachine *CC3SupplyTruckAIUpdate::makeStateMachine()
{
	if (AIStateMachine *sm = CC3AIUpdateInterface::makeCC3EnterStateMachine( getObject(), getModuleData(), m_calls ))
		return sm;
	return RA3SupplyTruckAIUpdate::makeStateMachine();
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime CC3SupplyTruckAIUpdate::update()
{
	RA3SupplyTruckAIUpdate::update();
	CC3AIUpdateInterface::updateCC3CalledTransport( this, getObject(), getStateMachine(),
		+[]( RA3AIUpdateInterface *s, CommandSourceType src ) { static_cast<CC3SupplyTruckAIUpdate *>( s )->setLastCommandSource( src ); },
		m_calls, UPDATE_SLEEP_NONE );
	return UPDATE_SLEEP_NONE;
}
