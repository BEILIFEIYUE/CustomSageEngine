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

// FILE: CC3ActionManager.h ////////////////////////////////////////////////////////////////////////
// Desc: Command & Conquer 3 / Kane's Wrath ActionManager derived from RA3ActionManager
//       (CC3 1.9 IDA 0x00497490..0x004975DE, 0x0049742A, 0x004949F9).
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Common/RA3ActionManager.h"

class CC3ActionManager : public RA3ActionManager
{
public:

	/// True when the primary loaded SAGE 2.0 game is CC3 / Kane's Wrath.
	static Bool isActive();

	virtual CanAttackResult getCanAttackObject(
		const Object *obj,
		const Object *objectToAttack,
		CommandSourceType commandSource,
		AbleToAttackType attackType ) override;
};
