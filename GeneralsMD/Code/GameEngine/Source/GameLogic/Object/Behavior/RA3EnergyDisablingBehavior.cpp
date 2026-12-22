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

#include "GameLogic/Module/RA3EnergyDisablingBehavior.h"
#include "Common/Energy.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/SpecialPower.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
#include "GameLogic/Module/RA3LiftObjectUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/ToppleUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include <algorithm>
#include <cmath>
#include "WWMath/DetMath.h"

// =================================================================================================
// 11. RA3EnergyDisablingBehavior (EnergyDisablingBehavior, RAU 0x006F2700)
// =================================================================================================
RA3EnergyDisablingBehavior::RA3EnergyDisablingBehavior(Thing *thing, const ModuleData *moduleData)
	: CreateModule(thing, moduleData)
{
}

RA3EnergyDisablingBehavior::~RA3EnergyDisablingBehavior() {}

void RA3EnergyDisablingBehavior::applyDisable(Player *p, Bool disable)
{
	if (!p || !p->getEnergy())
		return;
	const char *infOld = GGC_LOGIC_ENV("GGC_RA3_INFILTRATE_HELPER_OLD");
	const Bool ra3Inf = TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(infOld != nullptr && infOld[0] == '1');
	const UnsignedInt myId = getObject() ? (UnsignedInt)getObject()->getID() : 0u;
	if (ra3Inf)
	{
		if (disable)
		{
			if (m_disabledPlayerIdx == p->getPlayerIndex())
				return;
			m_disabledPlayerIdx = p->getPlayerIndex();
			p->getEnergy()->addRA3EnergyDisabler(myId);
		}
		else if (m_disabledPlayerIdx == p->getPlayerIndex())
		{
			m_disabledPlayerIdx = -1;
			p->getEnergy()->removeRA3EnergyDisabler(myId);
		}
		return;
	}
	if (disable)
	{
		p->getEnergy()->setPowerSabotagedTillFrame(0x3FFFFFFFu);
		p->onPowerBrownOutChange(TRUE);
		m_disabledPlayerIdx = p->getPlayerIndex();
	}
	else if (m_disabledPlayerIdx == p->getPlayerIndex())
	{
		p->getEnergy()->setPowerSabotagedTillFrame(0);
		p->onPowerBrownOutChange(!p->getEnergy()->hasSufficientPower());
		m_disabledPlayerIdx = -1;
	}
}

void RA3EnergyDisablingBehavior::onCreate()
{
	applyDisable(getObject()->getControllingPlayer(), TRUE);
}

void RA3EnergyDisablingBehavior::onBuildComplete()
{
	if (!shouldDoOnBuildComplete())
		return;
	CreateModule::onBuildComplete();
	applyDisable(getObject()->getControllingPlayer(), TRUE);
}

void RA3EnergyDisablingBehavior::onCapture(Player *oldOwner, Player *newOwner)
{
	if (oldOwner)
		applyDisable(oldOwner, FALSE);
	if (newOwner)
		applyDisable(newOwner, TRUE);
}

void RA3EnergyDisablingBehavior::onDelete()
{
	if (m_disabledPlayerIdx >= 0 && ThePlayerList)
		applyDisable(ThePlayerList->getNthPlayer(m_disabledPlayerIdx), FALSE);
	CreateModule::onDelete();
}

void RA3EnergyDisablingBehavior::crc(Xfer *xfer) { CreateModule::crc(xfer); }
void RA3EnergyDisablingBehavior::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	CreateModule::xfer(xfer);
	xfer->xferInt(&m_disabledPlayerIdx);
}
void RA3EnergyDisablingBehavior::loadPostProcess() { CreateModule::loadPostProcess(); }

