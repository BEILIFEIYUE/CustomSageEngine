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
#include <vector>

//-------------------------------------------------------------------------------------------------
// RA3EmotionTrackerUpdate -- 1:1 module for EmotionTrackerUpdate.xsd (0x00756AA0 / 0x0073C500)
//-------------------------------------------------------------------------------------------------
class RA3EmotionTrackerUpdateModuleData : public UpdateModuleData
{
public:
	std::vector<AsciiString> m_emotions;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3EmotionTrackerUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3EmotionTrackerUpdate, "RA3EmotionTrackerUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3EmotionTrackerUpdate, RA3EmotionTrackerUpdateModuleData )

public:
	RA3EmotionTrackerUpdate( Thing *thing, const ModuleData *moduleData );

	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override;
	virtual Int getUpdatePhaseSlot() const override;

	static Bool ra3TriggerEmotion(Object *obj, Int emotionType);
	static Bool ra3IsEmotionPreventingPlayerCommands(const Object *obj);
	static Int ra3ActiveEmotionIndex(const Object *obj);
	/// (8234F0, E1) its AI's temporary state was cut short: over with an emotion that has an AI state
	static void ra3TemporaryStateCut(const Object *obj);

private:
	void endEmotion();

	Int m_activeIdx = -1;
	UnsignedInt m_until = 0;
	Bool m_preventPlayerCmds = FALSE;
	AsciiString m_addedMod;
	std::vector<UnsignedInt> m_cooldownUntil;
};
