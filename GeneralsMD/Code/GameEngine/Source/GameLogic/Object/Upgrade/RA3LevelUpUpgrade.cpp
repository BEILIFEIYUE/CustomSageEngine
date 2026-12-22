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
#include "Common/Upgrade.h"
#include "Common/Xfer.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/AIPathfind.h"	// (rules 4, E91 11-29, GD-5: Pathfinder::ra3Rules4Game)
#include "Common/LogicSwitch.h"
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
void RA3LevelUpUpgrade::upgradeImplementation()
{
	// done before the levels come: a level change runs the upgrade modules again (Object::onVeterancyLevelChanged),
	// and this one would gain its levels once more
	setUpgradeExecuted(true);
	const RA3LevelUpUpgradeModuleData *d = getRA3LevelUpUpgradeModuleData();
	ExperienceTracker *xp = getObject()->getExperienceTracker();
	if (!xp || !xp->isTrainable())
		return;
	// Red Alert 3's rank is the engine's level + 1
	const Int rank = (Int)xp->getVeterancyLevel() + 1;
	Int levels = d->m_levelsToGain;
	if (rank + levels > d->m_levelCap)
		levels = d->m_levelCap - rank;
	if (levels > 0)
		xp->gainExpForLevel(levels, FALSE);
}

//-------------------------------------------------------------------------------------------------
void RA3LevelUpUpgrade::crc( Xfer *xfer )
{
	RA3UpgradeModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3LevelUpUpgrade::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3UpgradeModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3LevelUpUpgrade::loadPostProcess()
{
	RA3UpgradeModule::loadPostProcess();
}

