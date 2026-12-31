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

#include "PreRTS.h"

#include "GameLogic/Module/RA3LevelUpUpgrade.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/AIPathfind.h"	// (rules 4, E91 11-29, GD-5: RA3Pathfinder::ra3Rules4Game)
#include "Common/LogicSwitch.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

void RA3LevelUpUpgradeModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3UpgradeModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "LevelsToGain", INI::parseInt, nullptr, offsetof(RA3LevelUpUpgradeModuleData, m_levelsToGain) },
		{ "LevelCap", INI::parseInt, nullptr, offsetof(RA3LevelUpUpgradeModuleData, m_levelCap) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3LevelUpUpgrade::RA3LevelUpUpgrade( Thing *thing, const ModuleData *moduleData ) : RA3UpgradeModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3LevelUpUpgrade::~RA3LevelUpUpgrade()
{
}

//-------------------------------------------------------------------------------------------------
/// (775AD0, E1) and only below LevelCap: one at the cap keeps it for later
Bool RA3LevelUpUpgrade::wouldUpgrade(const RA3UpgradeMaskType &keyMask) const
{
	if (RA3UpgradeMuxData::ownSteps())
	{
		const RA3ExperienceTracker *tracker = RA3ObjectExtension::experienceTracker(getObject());
		if (tracker == nullptr || tracker->getCurrentRank() >= getRA3LevelUpUpgradeModuleData()->m_levelCap)
			return FALSE;
	}
	return RA3UpgradeModule::wouldUpgrade(keyMask);
}

//-------------------------------------------------------------------------------------------------
/// (775A90 -> 75C200, E1) LevelsToGain, no further than LevelCap. Done before they come: our level change runs the upgrade modules
/// again (Object::onVeterancyLevelChanged), and this one would gain its levels once more
void RA3LevelUpUpgrade::upgradeImplementation()
{
	setUpgradeExecuted(TRUE);
	const RA3LevelUpUpgradeModuleData *d = getRA3LevelUpUpgradeModuleData();
	RA3ExperienceTracker *tracker = RA3ObjectExtension::experienceTracker(getObject());
	if (tracker == nullptr || !tracker->isTrainable())
		return;
	const Int levels = std::min<Int>(d->m_levelsToGain, d->m_levelCap - tracker->getCurrentRank());
	if (levels >= 1)
		tracker->gainExpForLevel(levels, FALSE);
}

//-------------------------------------------------------------------------------------------------
void RA3LevelUpUpgrade::crc( Xfer *xfer )
{
	RA3UpgradeModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/// (6F8130, E1) its version, and what every upgrade module saves
void RA3LevelUpUpgrade::xfer( Xfer *xfer ) { xferPlain(xfer); }

//-------------------------------------------------------------------------------------------------
void RA3LevelUpUpgrade::loadPostProcess()
{
	RA3UpgradeModule::loadPostProcess();
}

