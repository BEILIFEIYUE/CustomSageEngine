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

// SkirmishAI.h ///////////////////////////////////////////////////////////////////////////////////
// CustomSageEngine: a game's own skirmish AI, beside the engine's AIPlayer / AISkirmishPlayer and not derived from it. The
// original's Player (Red Alert 3 1.12) has both: +8Ch the engine's class, +90h the SkirmishAI (844850 makes them; 859D50
// updates the one, then the other). Player and AI know only this class; which game has which is in SkirmishAI.cpp.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Common/GameMemory.h"
#include "Common/Snapshot.h"
#include "GameLogic/Module/ProductionUpdate.h"	// ProductionID

class AIPlayer;
class Object;
class Player;
class RA3UpgradeTemplate;
class ThingTemplate;

class SkirmishAI : public MemoryPoolObject,
									 public Snapshot
{
	MEMORY_POOL_GLUE_ABC( SkirmishAI )

public:
	/// every logic frame, after the engine's class
	virtual void update() = 0;
	/// a unit of the player's came into existence (84D460: after the engine's class)
	virtual void onUnitProduced( Object *factory, Object *unit ) = 0;
	/// a structure of the player's was completed
	virtual void onStructureProduced( Object *factory, Object *structure ) = 0;
	/// a unit in the making was taken back (7993D0 -> 88E7F0, 88E7B0)
	virtual void onProductionCancelled( Object *factory, const ThingTemplate *what, ProductionID id ) {}
	/// a unit, a structure or an upgrade (then `what` is none) is done, but not out or put down yet (7BA770 -> 88E7B0, 88E6E0)
	virtual void onProductionFinished( Object *factory, const ThingTemplate *what, const RA3UpgradeTemplate *upgrade, ProductionID id ) {}
	/// something left that queue of the factory's, done or taken back: told when all the frame's updates are done (7243D0 -> 890BE0).
	/// queueType: MAIN_STRUCTURE, OTHER_STRUCTURE, INFANTRY, VEHICLE, AIRCRAFT, UPGRADE, WATERCRAFT
	virtual void onProductionLeft( Object *factory, const AsciiString &queueType ) {}

	/// the engine's class for a computer player (never nullptr): the game's version of it when it has one
	static AIPlayer *createEngineAI( Player *p, Bool skirmish );
	/// the game's own skirmish AI for a computer player; nullptr: he has none
	static SkirmishAI *create( Player *p );
};
