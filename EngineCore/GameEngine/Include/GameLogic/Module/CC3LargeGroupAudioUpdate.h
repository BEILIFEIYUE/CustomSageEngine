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
// CC3LargeGroupAudioUpdate.h -- Command & Conquer 3 1.9 LargeGroupAudioUpdate
// (LargeGroupAudioUpdate.xsd, BehaviorModule in <Behaviors>; IDA 0x66FFD3 ctor,
// 0x643673 init, 0x6208CB update, 0x5C737C sleep delay, 0x6015FB xfer).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class CC3LargeGroupAudioUpdateModuleData : public UpdateModuleData
{
public:
	Int m_framesBetweenUpdatesMin = 3;
	Int m_framesBetweenUpdatesVariation = 2;
	Int m_unitWeight = 1;
	std::vector<UnsignedInt> m_largeGroupKeys;

	CC3LargeGroupAudioUpdateModuleData() = default;
	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseKeyAppend(INI *ini, void *instance, void *store, const void *userData);
};

//-------------------------------------------------------------------------------------------------
class CC3LargeGroupAudioUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3LargeGroupAudioUpdate, "CC3LargeGroupAudioUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(CC3LargeGroupAudioUpdate, CC3LargeGroupAudioUpdateModuleData)

public:
	CC3LargeGroupAudioUpdate(Thing *thing, const ModuleData *moduleData);

	virtual void onObjectCreated() override;
	virtual void onDelete() override;
	virtual UpdateSleepTime update() override;

private:
	UpdateSleepTime nextSleepTime() const;
	void notifyClientGroupAudio(Bool active);

	Bool m_registered = FALSE;
};
