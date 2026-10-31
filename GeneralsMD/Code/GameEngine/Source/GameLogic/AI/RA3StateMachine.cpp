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

// RA3StateMachine.cpp -- see RA3StateMachine.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3StateMachine.h"

#include "Common/OpenCNCRules.h"

//-------------------------------------------------------------------------------------------------
RA3StateMachine::RA3StateMachine( Object *owner, AsciiString name ) : AIStateMachine( owner, name )
{
	// S2 (first half): AIStateMachine's states, unchanged. S3 replaces them here, one small window at a time.
}

//-------------------------------------------------------------------------------------------------
RA3StateMachine::~RA3StateMachine()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3StateMachine::usedFor( const Object *obj )
{
	return OpenCNCRules::ruleSetOf( obj ) == OpenCNCRules::RULESET_RA3;
}
