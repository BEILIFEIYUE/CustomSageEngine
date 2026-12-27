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

// RA3Visibility.h -- whether an object is hidden (stealthed, disguised) from a player: Red Alert 3's tests, for the games
// that run on its rules. 7185B0 (a target already chosen), 719810 -> 718650 (a scan's candidate), 7AC770 (may it be
// attacked).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/GameType.h"

class Object;
class Player;

//-------------------------------------------------------------------------------------------------
class RA3Visibility
{
public:
	/// 7185B0: the target is hidden from the player (its orders let go of it)
	static Bool hiddenFrom(const Object *target, const Player *player);
	/// 719810: a scan of the viewer's leaves the candidate out
	static Bool hiddenInScan(const Object *target, const Object *viewer);
	/// the same for a player who looks with none of his (C202E4 is made of him, 888310)
	static Bool hiddenInScan(const Object *target, const Player *player);
	/// 718650 with 1: one of an enemy of the player that is not hidden from him
	static Bool isSeenAsEnemy(const Object *target, const Player *player);
	/// 7AC770: hidden, so that the source may not attack it
	static Bool preventsAttack(const Object *source, const Object *victim, Bool forced);
	/// 6FB820: stealth does not matter to it
	static Bool ignoresStealth(const Object *obj);
	/// 7FE520: whether its own invisibility lets it look for targets by itself
	static Bool looksForTargets(const Object *obj);
};
