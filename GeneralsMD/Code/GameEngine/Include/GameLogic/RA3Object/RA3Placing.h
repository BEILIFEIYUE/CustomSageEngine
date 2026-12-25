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

// FILE: RA3Placing.h //////////////////////////////////////////////////////////////////////////////
// Desc:   where a thing of Red Alert 3 is: put somewhere, turned, how high it is
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Common/Thing.h"

/** Red Alert 3's and Uprising's things, objects and drawables, use this in place of Thing's own (Thing::setPlacing). To a place with another
	* height only is to a place like any other: 1.12 has no way of its own for it (all go to 7E3D00), and the heights are asked again there.
	* GGC_RA3_PLACING_OLD=1: Thing's own */
class RA3Placing : public ThingPlacing
{
public:

	static void choose();		///< as the game's rules are known

	virtual void setPosition(Thing &thing, const Coord3D &at) const override;
	virtual void setOrientation(Thing &thing, Real angle) const override;
	virtual void setTransform(Thing &thing, const Matrix3D &transform) const override;
	virtual Real heightAboveTerrain(const Thing &thing) const override;
	virtual Real heightAboveTerrainOrWater(const Thing &thing) const override;

private:

	struct Before;
};
