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

#include "GameLogic/Module/RA3UnitVisionBehavior.h"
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
// 13. RA3UnitVisionBehavior (UnitVisionBehavior, RAU 0x007435B0)
// =================================================================================================
void RA3UnitVisionBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "UpdateRate", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3UnitVisionBehaviorModuleData, m_updateRate) },
		{ "UpdateRateFrames", INI::parseUnsignedInt, nullptr, offsetof(RA3UnitVisionBehaviorModuleData, m_updateRate) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3UnitVisionBehavior::RA3UnitVisionBehavior(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

RA3UnitVisionBehavior::~RA3UnitVisionBehavior()
{
	clearSpied();
}

void RA3UnitVisionBehavior::clearSpied()
{
	if (m_spiedForPlayer >= 0 && !m_spied.empty() && TheGameLogic)
	{
		for (ObjectID id : m_spied)
			if (Object *o = TheGameLogic->findObjectByID(id))
				o->setVisionSpied(FALSE, m_spiedForPlayer);
	}
	m_spied.clear();
	m_spiedForPlayer = -1;
}

void RA3UnitVisionBehavior::onDelete()
{
	clearSpied();
	UpdateModule::onDelete();
}

UpdateSleepTime RA3UnitVisionBehavior::update()
{
	const RA3UnitVisionBehaviorModuleData *d = getRA3UnitVisionBehaviorModuleData();
	Object *obs = getObject();
	Player *owner = obs ? obs->getControllingPlayer() : nullptr;
	const char *infOld = GGC_LOGIC_ENV("GGC_RA3_INFILTRATE_HELPER_OLD");
	const Bool ra3Inf = TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(infOld != nullptr && infOld[0] == '1');
	if (ra3Inf)
	{
		if (owner)
		{
			const Int pIdx = owner->getPlayerIndex();
			if (m_spiedForPlayer >= 0 && m_spiedForPlayer != pIdx)
				clearSpied();
			m_spiedForPlayer = pIdx;
			for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			{
				if (o->isEffectivelyDead() || o->isKindOf(KINDOF_PROJECTILE))
					continue;
				if (owner->getRelationship(o->getTeam()) == ENEMIES)
				{
					if (std::find(m_spied.begin(), m_spied.end(), o->getID()) == m_spied.end())
					{
						o->setVisionSpied(TRUE, pIdx);
						m_spied.push_back(o->getID());
					}
				}
			}
		}
		return UPDATE_SLEEP(std::max<UnsignedInt>(1, d->m_updateRate));
	}
	if (owner && ThePartitionManager)
	{
		const Int pIdx = owner->getPlayerIndex();
		const UnsignedInt dur = std::max<UnsignedInt>(2, d->m_updateRate + 2);
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (o->isEffectivelyDead() || o->isKindOf(KINDOF_PROJECTILE))
				continue;
			if (owner->getRelationship(o->getTeam()) == ENEMIES)
			{
				const Real r = std::max(50.0f, o->getShroudClearingRange());
				ThePartitionManager->doShroudReveal(o->getPosition()->x, o->getPosition()->y, r, owner->getPlayerMask());
				(void)pIdx;
				(void)dur;
			}
		}
	}
	return UPDATE_SLEEP(std::max<UnsignedInt>(1, d->m_updateRate));
}

void RA3UnitVisionBehavior::crc(Xfer *xfer) { UpdateModule::crc(xfer); }
void RA3UnitVisionBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = (xfer->getXferMode() == XFER_LOAD || !m_spied.empty()) ? 2 : 1;
	XferVersion v = currentVersion;
	xfer->xferVersion(&v, currentVersion);
	UpdateModule::xfer(xfer);
	if (v >= 2)
	{
		xfer->xferInt(&m_spiedForPlayer);
		UnsignedShort count = (UnsignedShort)m_spied.size();
		xfer->xferUnsignedShort(&count);
		if (xfer->getXferMode() == XFER_LOAD)
			m_spied.resize(count);
		for (UnsignedShort i = 0; i < count; ++i)
			xfer->xferObjectID(&m_spied[i]);
	}
	else if (xfer->getXferMode() == XFER_LOAD)
	{
		m_spiedForPlayer = -1;
		m_spied.clear();
	}
}
void RA3UnitVisionBehavior::loadPostProcess() { UpdateModule::loadPostProcess(); }

