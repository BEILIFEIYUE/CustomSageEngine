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
// RA3HealContain.h -- Red Alert 3 1.12 HealContain (0x7E00A0 create,
// 0x71F3F0 isValidContainerFor, 0x750560 onContaining, 0x7C5CD0 update,
// 0x71F2E0 doHeal, 0x71D390 disabled mask, 0x7C5DE0 xfer; CC3 1.9 0x66E993,
// 0x5FBE70, 0x5FBD27, 0x668F2D, 0x5FBD45, 0x62E720, 0x63FEF6, 0x65F00A).
// ---------------------------------------------------------------------------

#pragma once

#include <map>

#include "Common/INI.h"
#include "GameLogic/Module/RA3HordeContainers.h"

class Object;
class Thing;

//-------------------------------------------------------------------------------------------------
class RA3HealContainModuleData : public RA3HordeGarrisonContainModuleData
{
public:
	Real m_timeForFullHealSeconds = 0.0f;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3HealContain : public RA3HordeGarrisonContain
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3HealContain, "RA3HealContain")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3HealContain, RA3HealContainModuleData)

public:
	RA3HealContain(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static Bool healContainOn();
	static RA3HealContain *of(const Object *obj);

	virtual Bool isHealContain() const override { return TRUE; }
	virtual DisabledMaskType getDisabledTypesToProcess() const override
	{
		return MAKE_DISABLED_MASK2(DISABLED_EMP, DISABLED_UNDERPOWERED);
	}

	virtual Bool isValidContainerFor(const Object *obj, Bool checkCapacity) const override;
	virtual void onContaining(Object *obj, Bool wasSelected) override;
	virtual void onRemoving(Object *obj) override;
	virtual UpdateSleepTime update() override;

protected:
	virtual Bool needsHealing(const Object *obj) const;
	virtual Bool tryHealRider(Object *rider, UnsignedInt requiredFrames, UnsignedInt now);

	UnsignedInt m_healStartFrame = 0; ///< (+2012 in CC3 1.9: incremented each disabled tick)
	std::map<ObjectID, UnsignedInt> m_riderEnterFrames;
};
