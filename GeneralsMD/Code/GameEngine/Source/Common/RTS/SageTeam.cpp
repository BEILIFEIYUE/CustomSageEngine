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

// FILE: SageTeam.cpp
// Desc: see SageTeam.h

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/RA3Team.h"
#include "Common/SageTeam.h"
#include "GameLogic/RA3Scripts.h"

//-------------------------------------------------------------------------------------------------
SageTeam::SageTeam( TeamPrototype *proto, TeamID id ) : ZHTeam( proto, id )
{
}

SageTeam::~SageTeam()
{
	if (RA3Scripts::ownsTeamScripts())
		RA3Scripts::notifyTeamDestroyed( this );
}

void SageTeam::updateState()
{
	if (RA3Team::stepsOwnWay())
		RA3Team::step( this );
	else
		ZHTeam::updateState();
}

void SageTeam::updateGenericScripts()
{
	if (RA3Scripts::ownsTeamScripts())
		RA3Scripts::updateGenericScripts( this );
	else
		ZHTeam::updateGenericScripts();
}

Object *SageTeam::getTeamTargetObject()
{
	return RA3Team::targetsOwnWay() ? RA3Team::target( this ) : ZHTeam::getTeamTargetObject();
}

void SageTeam::runScript( const AsciiString &name )
{
	if (RA3Scripts::ownsTeamScripts())
		RA3Scripts::runTeamScript( name, this );
	else
		ZHTeam::runScript( name );
}

//-------------------------------------------------------------------------------------------------
SageTeamPrototype::SageTeamPrototype( TeamFactory *tf, const AsciiString &name, Player *ownerPlayer, Bool isSingleton, Dict *d, TeamPrototypeID id ) :
	ZHTeamPrototype( tf, name, ownerPlayer, isSingleton, d, id )
{
}

SageTeamPrototype::~SageTeamPrototype()
{
}

Bool SageTeamPrototype::hasProductionActions()
{
	return RA3Scripts::ownsTeamScripts() ? RA3Scripts::productionConditionHasActions( this ) : ZHTeamPrototype::hasProductionActions();
}

void SageTeamPrototype::runProductionActions( Team *team )
{
	if (RA3Scripts::ownsTeamScripts())
		RA3Scripts::runProductionActions( this, team );
	else
		ZHTeamPrototype::runProductionActions( team );
}

Bool SageTeamPrototype::evaluateProductionCondition()
{
	return RA3Scripts::ownsTeamScripts() ? RA3Scripts::evaluateProductionCondition( this ) : ZHTeamPrototype::evaluateProductionCondition();
}
