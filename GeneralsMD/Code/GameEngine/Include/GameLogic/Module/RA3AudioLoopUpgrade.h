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

#include "Common/AudioAffect.h"
#include "Common/AudioEventRTS.h"
#include "Common/DisabledTypes.h"
#include "Common/GameAudio.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/CollideModule.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/RA3UpgradeModule.h"
#include "GameLogic/WeaponEffect.h"

#include <utility>
#include <vector>

class FXList;
class ObjectCreationList;
class Team;


// =================================================================================================
// 14. RA3AudioLoopUpgrade (AudioLoopUpgrade, RAU 0x006EB1C0 / 0x006EB2C0)
// =================================================================================================
class RA3AudioLoopUpgradeModuleData : public RA3UpgradeModuleData
{
public:
	AsciiString m_soundToPlay;
	UnsignedInt m_killAfterMS = 0;
	Bool m_killOnDeath = TRUE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3AudioLoopUpgrade : public RA3UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3AudioLoopUpgrade, "RA3AudioLoopUpgrade")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3AudioLoopUpgrade, RA3AudioLoopUpgradeModuleData)

public:
	RA3AudioLoopUpgrade(Thing *thing, const ModuleData *moduleData);

	virtual void onDelete() override;
	virtual void undoUpgrade() override;

protected:
	virtual void upgradeImplementation() override;
	virtual Bool isSubObjectsUpgrade() override { return FALSE; }

private:
	void stopSound();
	AudioHandle m_playingHandle = 0;
};

