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

// RA3Invisibility.h -- Red Alert 3's InvisibilityManager (GameLogic +0x18C; 4EEC90): the objects that have a reason to be
// invisible (a Mirage tank's field; a building's InvisibilityBehavior), looked at once a frame before every module. A reason
// is an InvisibilityTemplate and how long it lasts. Also where a detector's look at an object is kept (4F9A00).
// Red Alert 3 and Uprising. GGC_RA3_INVIS_MANAGER_OLD=1: RA3WeaponStatuses' field state, as before.
// ---------------------------------------------------------------------------

#pragma once

#include <vector>

#include "Common/AsciiString.h"
#include "Common/GameType.h"

class Object;
class Xfer;

//-------------------------------------------------------------------------------------------------
/// an InvisibilityTemplate asset (4832C0). Red Alert 3's all are of the type STEALTH, without options, FX, an attack window
/// or conditions of their own: those are not read
struct RA3InvisibilityTemplate
{
	AsciiString m_name;
	std::vector<Int> m_forbiddenStatus;			///< +124: visible while it has one of them
	std::vector<Int> m_requiredStatus;			///< +204: if any, visible without one of them
	Bool m_forbidsWeaponStates = TRUE;			///< +4: the 15 weapon model conditions, the default
};

//-------------------------------------------------------------------------------------------------
class RA3InvisibilityManager
{
public:
	static Bool on();

	static const RA3InvisibilityTemplate *find(const AsciiString &name);	///< nullptr: the game's data have none

	static void add(Object *obj, const RA3InvisibilityTemplate *why, UnsignedInt frames);	///< 4F98B0; 0: for good
	static Bool detect(Object *obj, const Object *by, UnsignedInt frames);	///< 4F9A00; TRUE: it was invisible until now
	static void update();																						///< 4EEC90

	static Bool isInvisible(const Object *obj);		///< 6FDA40 (the model condition INVISIBLE_STEALTH)
	static Bool isDetected(const Object *obj);		///< 6FDA20 (the statuses 99, 100)

	static void xfer(Xfer *xfer, const Object *obj);	///< the object's record
	static void reset();
};
