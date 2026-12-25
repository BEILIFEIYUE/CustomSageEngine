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

// FILE: RA3TeamState.h
// Desc: a team of a Red Alert 3 map from frame to frame: when its scripts are run (1.12's 842910)

#pragma once

#include "Common/GameType.h"

class Team;

class RA3TeamState
{
public:
	/** FALSE: not Red Alert 3's, or GGC_RA3_TEAM_STATE_OLD=1: Team::updateState's own way. Otherwise than there:
		- a team its computer player still makes is not begun: no script of its yet;
		- an enemy is looked for every 8th frame, each team on its own; things INERT or MOVE_ONLY are none; the last one's death is "all clear";
		- its members count as long as they are there, the dying ones too, for its "destroyed" */
	static Bool update( Team *team );
	/// (847F90) everybody inside its members comes out at once, as its player is out of the game
	static void empty( const Team *team );
private:
	static void begin( Team *team );
	static Bool seesEnemy( const Team *team );
	static Bool isIdle( const Team *team, Bool &anyone );
};
