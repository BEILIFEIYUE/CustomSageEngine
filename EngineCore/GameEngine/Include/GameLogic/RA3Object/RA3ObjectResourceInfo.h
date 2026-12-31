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
/** RA3GameObjectTemplate::applyToEngine gives the cost and the time to the ThingTemplate */
//-------------------------------------------------------------------------------------------------
class RA3ObjectResourceInfo
{
	friend class SageBinaryBinder;
	friend class RA3GameObjectTemplate;

public:

	static const RA3ObjectResourceInfo &of(const ThingTemplate *tt);

	/// RefundValue (the refineries, the Soviet bunker), what RA3StructureSellUpdate gives back; 0: none given
	UnsignedInt getRefundValue() const { return m_refundValue; }

	/// the first BuildCost of the data (template +772)
	Int getBuildCost() const { return m_buildCost; }
	/// BuildTime in seconds; 0: made where it is put down
	Real getBuildTime() const { return m_buildTime; }

	/// who asks for a cost or a time: the original has the production modifiers from the building that makes it, and none for
	/// a computer player's estimates (0x007DF7E0 and 0x007DF870 with no producer)
	enum Producer { WITH_PRODUCER, NO_PRODUCER };
	/// (0x007DF7E0) the cost for a player with the protocols and the red alert, cut to a whole number once;
	/// base: another cost in place of its own (0x00547140: an upgrade's, with this object's discounts)
	Int calcCost(const Player *player, Producer producer, Int base = -1) const;
	/// (0x007DF870) the time in whole seconds: BuildTime, with the protocols, by the energy's rate and with the handicap, each
	/// step cut to a whole second
	Int calcSeconds(const Player *player, Producer producer) const;

private:

	Int m_buildCost = 0;
	Real m_buildTime = 0.0f;
	UnsignedInt m_refundValue = 0;
};
