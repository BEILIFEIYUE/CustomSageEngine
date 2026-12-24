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

// FILE: RA3ObjectResourceInfo.cpp /////////////////////////////////////////////////////////////////
// Desc:   what a SAGE 2 object costs and gives back (XSD ObjectResourceInfo), its build cost and time for a player
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/RA3GlobalSettings1C.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectResourceInfo.h"

//-------------------------------------------------------------------------------------------------
/*static*/ const RA3ObjectResourceInfo &RA3ObjectResourceInfo::of(const ThingTemplate *tt)
{
	return RA3GameObjectTemplate::of(tt).getResourceInfo();
}

/// (0x0083EFD0) 1 and a player's bonuses for the cost (0) or the time (1), never under 0
static Real productionFactor(const Player *player, Int which)
{
	const Real factor = RA3Player::of(player)->getRA3ProductionBonus(which) + 1.0f;
	return factor < 0.0f ? 0.0f : factor;
}

//-------------------------------------------------------------------------------------------------
Int RA3ObjectResourceInfo::calcCost(const Player *player, Producer producer, Int base) const
{
	if (base == -1)
		base = m_buildCost;
	if (!player || producer == NO_PRODUCER)
		return base;
	const Real factor = productionFactor(player, 0) * RA3Player::of(player)->getRA3ProductionCostScale();	// the red alert's
	return (Int)(Real)((Real)base * factor);
}

//-------------------------------------------------------------------------------------------------
Int RA3ObjectResourceInfo::calcSeconds(const Player *player, Producer producer) const
{
	Int seconds = (Int)m_buildTime;
	if (!player)
		return seconds;
	if (producer == WITH_PRODUCER)
		seconds = (Int)((double)productionFactor(player, 1) * (double)seconds);
	seconds = (Int)((Real)seconds / RA3Player::of(player)->ra3PowerRate());
	return RA3GlobalSettings1C::applyHandicapBuildSpeed(seconds, player);
}
