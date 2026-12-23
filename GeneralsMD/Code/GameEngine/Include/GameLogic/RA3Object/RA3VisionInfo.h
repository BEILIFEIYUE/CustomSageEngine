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
// Desc:   what a SAGE 2 object sees beyond a ThingTemplate's ranges (XSD VisionInfo)
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

class ThingTemplate;

//-------------------------------------------------------------------------------------------------
/** VisionRange and ShroudClearingRange are the ThingTemplate's (friend_calcVisionRange, friend_calcShroudClearingRange) */
//-------------------------------------------------------------------------------------------------
class RA3VisionInfo
{
	friend class SageBinaryBinder;
	friend class RA3GameObjectTemplate;

public:

	static const RA3VisionInfo &of(const ThingTemplate *tt);

	/// its target chooser's multiple of the vision for the second scan (max(1, its ObjectVisionRange ranges)); 1: none given
	Real getScanMultiplier() const { return m_scanMultiplier; }

private:

	Real m_scanMultiplier = 1.0f;
};
