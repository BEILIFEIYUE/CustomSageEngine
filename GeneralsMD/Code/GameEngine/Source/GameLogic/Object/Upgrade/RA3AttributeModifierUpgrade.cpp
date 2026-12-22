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

#include "GameLogic/Module/RA3AttributeModifierUpgrade.h"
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

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierUpgradeModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3UpgradeModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "AttributeModifier", INI::parseAsciiString, nullptr, offsetof(RA3AttributeModifierUpgradeModuleData, m_attributeModifier) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3AttributeModifierUpgrade::RA3AttributeModifierUpgrade( Thing *thing, const ModuleData *moduleData ) : RA3UpgradeModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3AttributeModifierUpgrade::~RA3AttributeModifierUpgrade()
{
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierUpgrade::upgradeImplementation()
{
	if (RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(getObject()))
		pool->add(getRA3AttributeModifierUpgradeModuleData()->m_attributeModifier);
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierUpgrade::undoUpgrade()
{
	// OpenCNC (rules 4, E104 11-30, UG-4; R42C-14: 79AAF0, E1: run -> its model condition cleared, the modifier (data +0x24)
	// taken off by name (Obj_slot472OrFallback; STAND-IN our pool's remove: one layer under GGC_RA3_ATTRMOD_FOLD_OLD's new
	// way), not run). Object::removeUpgrade calls it only after a true resetUpgrade (it was run)
	if (RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(getObject()))
		pool->remove(getRA3AttributeModifierUpgradeModuleData()->m_attributeModifier);
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierUpgrade::crc( Xfer *xfer )
{
	RA3UpgradeModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierUpgrade::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3UpgradeModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierUpgrade::loadPostProcess()
{
	RA3UpgradeModule::loadPostProcess();
}

