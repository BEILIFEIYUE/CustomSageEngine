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
#include "Common/RA3GlobalSettings1C.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectResourceInfo.h"

//-------------------------------------------------------------------------------------------------
/*static*/ const RA3ObjectResourceInfo &RA3ObjectResourceInfo::of(const ThingTemplate *tt)
{
	return RA3GameObjectTemplate::of(tt).getResourceInfo();
}

//-------------------------------------------------------------------------------------------------
/*static*/ Real RA3ObjectResourceInfo::scaleCostFactor(const Player *player, Real factor)
{
	const Real bonus = player->getRA3ProductionBonus(0);	// the protocols' (none in Generals)
	if (bonus != 0.0f)
		factor *= 1 + bonus;
	factor *= player->getRA3ProductionCostScale();	// the red alert's
	return factor;
}

//-------------------------------------------------------------------------------------------------
/*static*/ Real RA3ObjectResourceInfo::scaleTimeFactor(const Player *player, Real factor)
{
	const Real bonus = player->getRA3ProductionBonus(1);
	if (bonus != 0.0f)
		factor *= 1 + bonus;
	return factor;
}

//-------------------------------------------------------------------------------------------------
/*static*/ Int RA3ObjectResourceInfo::applyBuildSpeed(const Player *player, Int frames)
{
	return RA3GlobalSettings1C::applyHandicapBuildSpeed(frames, player);
}
