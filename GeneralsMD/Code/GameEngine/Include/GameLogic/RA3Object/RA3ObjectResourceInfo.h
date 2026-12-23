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

// FILE: RA3ObjectResourceInfo.h ///////////////////////////////////////////////////////////////////
// Desc:   what a SAGE 2 object costs and gives back (XSD ObjectResourceInfo), its build cost and time for a player
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

class Player;
class ThingTemplate;

//-------------------------------------------------------------------------------------------------
/** BuildCost and BuildTime are the ThingTemplate's (getBuildCost, getBuildTime) */
//-------------------------------------------------------------------------------------------------
class RA3ObjectResourceInfo
{
	friend class SageBinaryBinder;
	friend class RA3GameObjectTemplate;

public:

	static const RA3ObjectResourceInfo &of(const ThingTemplate *tt);

	/// RefundValue (the refineries, the Soviet bunker), what RA3StructureSellUpdate gives back; 0: none given
	UnsignedInt getRefundValue() const { return m_refundValue; }

	/// (0x007DF7E0) a build cost's factor with the player's protocols and red alert
	static Real scaleCostFactor(const Player *player, Real factor);
	/// a build time's factor with the player's protocols
	static Real scaleTimeFactor(const Player *player, Real factor);
	/// (0x007DF870) a build time in frames with the player's handicap
	static Int applyBuildSpeed(const Player *player, Int frames);

private:

	UnsignedInt m_refundValue = 0;
};
