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

#pragma once

#include "GameLogic/Module/UpdateModule.h"

//-------------------------------------------------------------------------------------------------
class RA3StructureSellUpdateModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_sellTime;        ///< frames
	UnsignedInt m_sellTimeR4 = ~0u;      ///< (S-A3) rules 4: the original's truncated frames (~0u: not given)
	AsciiString m_activeCondition; ///< the model condition while it is being sold

	RA3StructureSellUpdateModuleData() : m_sellTime(0) {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3StructureSellUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StructureSellUpdate, "RA3StructureSellUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3StructureSellUpdate, RA3StructureSellUpdateModuleData )

public:
	RA3StructureSellUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3StructureSellUpdate *of(const Object *obj);
	/// it is being sold (BuildAssistant::sellObject: the player's sell command); FALSE when it already is
	Bool begin();
	Bool isSelling() const { return m_doneFrame != 0; }
	static UnsignedInt refundOf(const Object *obj);	///< (544D10) what its sale would bring now
	static Bool diesAtOrder();	///< the sale is a death as it is ordered (GGC_RA3_SELL_STEPS_OLD=1: at its end)

	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }

private:
	// RA3StructureSellUpdateOld.inl
	Bool beginOld();
	UpdateSleepTime updateOld();

	UnsignedInt m_doneFrame;	///< when it is gone (0: not being sold)
};
