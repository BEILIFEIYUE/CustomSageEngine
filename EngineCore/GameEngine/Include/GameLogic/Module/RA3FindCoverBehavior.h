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
// RA3FindCoverBehavior.h -- Red Alert 3 1.12 FindCoverBehavior
// (0xC21698 vtable, 0x7DFF20 create, 0x6E2630 xfer, 0x761C60 update,
// 0x74BAA0 exitCover, 0x703860 findCoverPos; CC3 1.9 0x66E8E5 create,
// 0x5CEFF6 xfer, 0x612F68 update, 0x5F68FB enterCover, 0x5F697B exitCover,
// 0x607412 findCoverPos, 0x60534D clearOnMove).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "GameLogic/Module/UpdateModule.h"

//-------------------------------------------------------------------------------------------------
class RA3FindCoverBehaviorModuleData : public UpdateModuleData
{
public:
	Real m_range = 0.0f;
	AsciiString m_modifier;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3FindCoverBehavior : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3FindCoverBehavior, "RA3FindCoverBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3FindCoverBehavior, RA3FindCoverBehaviorModuleData)

public:
	RA3FindCoverBehavior(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static RA3FindCoverBehavior *of(const Object *obj);
	static Bool retailFindCoverOn();

	Bool isInCover() const { return m_inCover; }
	ObjectID getCoverObjectID() const { return m_coverObjectID; }
	Real getCoverAngle() const { return m_coverAngle; }

	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;

private:
	void enterCover(Object *coverObj);
	void exitCover();

	Real m_coverAngle;
	ObjectID m_coverObjectID;
	Bool m_inCover;
	UnsignedInt m_nextCoverVerifyFrame;
};
