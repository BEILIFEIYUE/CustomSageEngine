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
// RA3PowerUpdate.h -- Red Alert 3 1.12 PowerUpdate (0x7E06A0 create,
// 0x7BA6C0 -> 0x7BA560 update, 0x702AC0 disabled mask, 0x6F47F0 xfer;
// CC3 1.9 0x66F1CA create, 0x60D226 -> 0x60D194 update, 0x5EA298 disabled mask,
// 0x5DA4C4 xfer).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/INI.h"
#include "GameLogic/Module/UpdateModule.h"

class Thing;

//-------------------------------------------------------------------------------------------------
class RA3PowerUpdateModuleData : public UpdateModuleData
{
public:
	enum PowerUpdateType
	{
		POWER_UPDATE_BACKUP_GENERATOR = 0,
		POWER_UPDATE_INVALID = 1
	};

	Real m_updatePeriodSeconds = 1.0f;
	Real m_reloadTimeSeconds = 0.0f;
	Real m_durationSeconds = 0.0f;
	Int m_type = POWER_UPDATE_INVALID;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3PowerUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3PowerUpdate, "RA3PowerUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3PowerUpdate, RA3PowerUpdateModuleData)

public:
	RA3PowerUpdate(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static Bool powerUpdateOn();

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return MAKE_DISABLED_MASK(DISABLED_EMP); }
	virtual UpdateSleepTime update() override;

protected:
	UnsignedInt m_reloadReadyFrame = 0;   ///< (+40 in CC3 1.9)
	UnsignedInt m_activeUntilFrame = 0;   ///< (+44 in CC3 1.9)
	UnsignedInt m_savedEmpUntilFrame = 0; ///< (+48 in CC3 1.9)
};
