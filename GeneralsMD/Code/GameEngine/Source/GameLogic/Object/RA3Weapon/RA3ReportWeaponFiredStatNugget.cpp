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
#include "Common/CustomSageRules.h"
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

/// one of the numbers of each player's statistics (player +496, its +232); begun anew when the frame goes back: another game
static struct
{
	Int fired[MAX_PLAYER_COUNT];
	UnsignedInt frame;
} s_stat;

/** 6F9CB0 -> 839950 (E1): one more for the player of the one who fired it, and nothing else. No rule of the game reads the number */
void RA3ReportWeaponFiredStatNugget::onWeaponFired(const RA3WeaponTemplate *weapon, const Object *source, Object *, const Coord3D *, const WeaponBonus &) const
{
	const Player *owner = source != nullptr ? source->getControllingPlayer() : nullptr;
	if (owner == nullptr)
		return;
	const UnsignedInt before = s_stat.frame;
	s_stat.frame = TheGameLogic->getFrame();
	if (s_stat.frame < before)
		for (Int &fired : s_stat.fired)
			fired = 0;
	const Int count = ++s_stat.fired[owner->getPlayerIndex()];
	if (nuggetLog())
		fprintf(stderr, "[nugget] frame %u player %d fired %s (%d so far)\n", s_stat.frame, owner->getPlayerIndex(), weapon->getName().str(), count);
}

Int RA3ReportWeaponFiredStatNugget::firedCount(Int playerIndex)
{
	return playerIndex >= 0 && playerIndex < MAX_PLAYER_COUNT ? s_stat.fired[playerIndex] : 0;
}
