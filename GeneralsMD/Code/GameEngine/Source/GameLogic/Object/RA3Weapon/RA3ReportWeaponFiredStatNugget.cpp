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


// RA3ReportWeaponFiredStatNugget.cpp -- see RA3ReportWeaponFiredStatNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/OpenCNCRules.h"
#include "GameLogic/RA3Weapon/RA3ReportWeaponFiredStatNugget.h"

#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"

#include <cmath>
#include "WWMath/DetMath.h"	// the logic's transcendental functions
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

using namespace RA3WeaponVictims;

/// by player; begun anew when the frame goes back (another game)
static Int s_fired[MAX_PLAYER_COUNT];
static UnsignedInt s_lastFrame = 0;

/** STAND-IN: what the original does with the statistic (its online service's report) is not mapped; counted for each player, and
	* printed with GGC_RA3_NUGGET_LOG=1 */
void RA3ReportWeaponFiredStatNugget::onWeaponFired(const RA3WeaponTemplate *weapon, const Object *source, Object *, const Coord3D *, const WeaponBonus &) const
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < s_lastFrame)
		std::fill(s_fired, s_fired + MAX_PLAYER_COUNT, 0);
	s_lastFrame = now;
	const Player *player = source->getControllingPlayer();
	const Int index = player != nullptr ? player->getPlayerIndex() : -1;
	if (index < 0 || index >= MAX_PLAYER_COUNT)
		return;
	++s_fired[index];
	if (nuggetLog())
		fprintf(stderr, "[nugget] frame %u player %d fired %s (%d so far)\n", now, index, weapon->getName().str(), s_fired[index]);
}

Int RA3ReportWeaponFiredStatNugget::firedCount(Int playerIndex)
{
	return playerIndex >= 0 && playerIndex < MAX_PLAYER_COUNT ? s_fired[playerIndex] : 0;
}
