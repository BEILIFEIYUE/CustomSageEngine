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
// CC3FXList.h -- Command & Conquer 3 / Kane's Wrath Manifest v5 FXList and
// 364B-base polymorphic CC3*FXNugget hierarchy (CC3 1.9 IDA 0x00473DEC,
// 0x0047898E, 0x00488008, 0x00493A0A, 0x0047441A, 0x004748BA), derived from
// SageFXList and the RA3*FXNugget base classes.
// ---------------------------------------------------------------------------

#pragma once

#include "GameClient/RA3FXList/SageFXList.h"

class CC3FXList : public SageFXList
{
public:
	static bool isCC3Asset(const Sage::Asset &a);

	virtual void initFromAsset(const Sage::Asset &a) override;
};
