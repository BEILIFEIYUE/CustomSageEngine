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
// RA3OCNugget.cpp -- Standalone 1:1 base class for Red Alert 3 / Uprising
// ObjectCreationList nuggets.
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Object.h"
#include "GameLogic/RA3OCL/RA3OCNugget.h"

//-------------------------------------------------------------------------------------------------
RA3OCNugget::~RA3OCNugget() = default;

//-------------------------------------------------------------------------------------------------
/** The two of the base table (C1CE38, E1 + E2) that every kind of nugget but CreateObject has as they are: each asks the kind's own, the
	* fourth of the table (pure here). 6DE380: from an object to an object, each at its place, and either of them may be none */
//-------------------------------------------------------------------------------------------------
Object *RA3OCNugget::create(const Object *primary, const Object *secondary, UnsignedInt lifetimeFrames) const
{
	const Coord3D *const to = secondary != nullptr ? secondary->getPosition() : nullptr;
	if (primary == nullptr)
		return create(nullptr, nullptr, to, INVALID_ANGLE, lifetimeFrames);
	return create(primary, primary->getPosition(), to, INVALID_ANGLE, lifetimeFrames);
}

//-------------------------------------------------------------------------------------------------
/// 6DE3D0 (E1 + E2): what comes fourth is left out
//-------------------------------------------------------------------------------------------------
Object *RA3OCNugget::create(const Object *primaryObj, const Coord3D *primary, const Coord3D *secondary, Bool, UnsignedInt lifetimeFrames) const
{
	return create(primaryObj, primary, secondary, INVALID_ANGLE, lifetimeFrames);
}
