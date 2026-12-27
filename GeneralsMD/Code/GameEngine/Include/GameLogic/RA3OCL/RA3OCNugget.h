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

// ---------------------------------------------------------------------------
// RA3OCNugget.h -- Standalone 1:1 polymorphic base class for Red Alert 3 /
// Uprising ObjectCreationList nuggets (AssetTypeObjectCreationList.xsd,
// retail OCNugget base). Completely decoupled from Zero Hour ObjectCreationNugget.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/GameType.h"

#include <vector>

class Object;
class RA3ObjectCreationList;

//-------------------------------------------------------------------------------------------------
// Retail 0x00790AD0 OCL nugget execution kind order:
//   CreateObject = 0, FireWeapon = 1, Attack = 2, FlingObject = 3, StrafeArea = 4, ParabolicCurve = 5
//-------------------------------------------------------------------------------------------------
enum RA3OCNuggetOrderKind
{
	RA3_OCNUGGET_CREATE_OBJECT   = 0,
	RA3_OCNUGGET_FIRE_WEAPON     = 1,
	RA3_OCNUGGET_ATTACK          = 2,
	RA3_OCNUGGET_FLING_OBJECT    = 3,
	RA3_OCNUGGET_STRAFE_AREA     = 4,
	RA3_OCNUGGET_PARABOLIC_CURVE = 5
};

//-------------------------------------------------------------------------------------------------
class RA3OCNugget
{
public:
	RA3OCNugget() = default;
	virtual ~RA3OCNugget();

	virtual Object *create(const Object *primaryObj, const Coord3D *primary, const Coord3D *secondary, Real angle, UnsignedInt lifetimeFrames = 0) const = 0;
	virtual Object *create(const Object *primary, const Object *secondary, UnsignedInt lifetimeFrames = 0) const;
	virtual Object *create(const Object *primaryObj, const Coord3D *primary, const Coord3D *secondary, Bool createOwner, UnsignedInt lifetimeFrames = 0) const;

	/// (714970, 6FDF40, E2) a weapon's shot at a place: the original hands over that place alone. from: where one that does not make its objects at the
	/// target makes them, the shooter's place (7CFE10)
	virtual Object *createForShotAt(const Object *shooter, const Coord3D &from, const Coord3D &place, Real angle) const
	{
		return create(shooter, &from, &place, angle);
	}

	virtual Int orderKind() const { return RA3_OCNUGGET_CREATE_OBJECT; }
	virtual void collectLaterObjects(std::vector<AsciiString> &out) const { (void)out; }
};
