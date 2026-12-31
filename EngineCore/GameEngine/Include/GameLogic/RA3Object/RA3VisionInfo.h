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

// FILE: RA3VisionInfo.h ///////////////////////////////////////////////////////////////////////////
// Desc:   how far a SAGE 2 object sees (XSD VisionInfo)
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

class ThingTemplate;

//-------------------------------------------------------------------------------------------------
/** RA3GameObjectTemplate::applyToEngine gives the ranges to the ThingTemplate. The original's height bonus (0x006FCA80:
	VisionBonusPercentPerFoot, template +728) is 0 in all of the games' objects and is not here */
//-------------------------------------------------------------------------------------------------
class RA3VisionInfo
{
	friend class SageBinaryBinder;
	friend class RA3GameObjectTemplate;

public:

	static const RA3VisionInfo &of(const ThingTemplate *tt);

	Real getVisionRange() const { return m_visionRange; }
	/// negative: the vision range
	Real getShroudClearingRange() const { return m_shroudClearingRange; }
	/// how high its eyes are over it (717F70)
	Real getShroudClearingHeight() const { return m_shroudClearingHeight; }
	/// its target chooser's multiple of the vision for the second scan (max(1, its ObjectVisionRange ranges)); 1: none given
	Real getScanMultiplier() const { return m_scanMultiplier; }

private:

	Real m_visionRange = 0.0f;
	Real m_shroudClearingRange = -1.0f;
	Real m_shroudClearingHeight = 50.0f;
	Real m_scanMultiplier = 1.0f;
};
