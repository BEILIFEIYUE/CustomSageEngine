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
// RA3CaptureBehavior.h -- Red Alert 3 1.12 CaptureBehavior
// (0xC211A0 vtable, 0x7DFC20 create, 0x6D4390 xfer, 0x7B1180 onCapture;
// CC3 1.9 0x66E2D9 create, 0x5BFCCD xfer, 0x651997 onCapture).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "GameLogic/Module/BehaviorModule.h"

//-------------------------------------------------------------------------------------------------
class RA3CaptureBehaviorModuleData : public BehaviorModuleData
{
public:
	UnsignedInt m_grantMoney = 0;
	Bool m_grantMoneyOneTime = FALSE;
	AsciiString m_slaved;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3CaptureBehavior : public BehaviorModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3CaptureBehavior, "RA3CaptureBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3CaptureBehavior, RA3CaptureBehaviorModuleData)

public:
	RA3CaptureBehavior(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static RA3CaptureBehavior *of(const Object *obj);
	static Bool retailCaptureOrderOn();

	virtual void onCapture(Player *oldOwner, Player *newOwner) override;

private:
	Bool m_granted;
};
