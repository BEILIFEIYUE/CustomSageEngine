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
#include "Common/SageGame.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3InfiltratorContain.h"
#include "GameLogic/Module/RA3LiftObjectUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/Module/ToppleUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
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
	// (6E65C0, E1) no time set: in the frame it is made in. CSE_RA3_FIRST_UPDATE_OLD=1: the next
	if (!RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_FIRST_UPDATE_OLD")))
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

RA3UnitVisionBehavior::~RA3UnitVisionBehavior()
{
	clearSpied();
}

/// (72F0C0, 72F000, 71DA30 E1) CSE_RA3_UNITVISION_WATCH_OLD=1: every enemy's objects from the start, as before
Bool RA3UnitVisionBehavior::watchOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_UNITVISION_WATCH_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

void RA3UnitVisionBehavior::watch( Int playerIndex, const ThingTemplate *building )
{
	m_watched = playerIndex;
	m_filterFrom = building != nullptr ? building->getName() : AsciiString::TheEmptyString;
}

/** one bit an object for each player who looks through it, set and cleared outright: two watchers of one player do not add up, and the
	first to go takes the view from both (the original's). The filter asks as the watched player, not the viewer. The objects are the ones the filter takes now, not those it took before */
void RA3UnitVisionBehavior::lookThrough( Bool on )
{
	const Player *viewer = getObject()->getControllingPlayer();
	const Player *watched = m_watched >= 0 ? ThePlayerList->getNthPlayer(m_watched) : nullptr;
	const ThingTemplate *building = m_filterFrom.isNotEmpty() ? TheThingFactory->findTemplate(m_filterFrom) : nullptr;
	if (viewer == nullptr || watched == nullptr || building == nullptr)
		return;
	const RA3InfiltratorContainModuleData *data = nullptr;
	const ModuleInfo &modules = building->getBehaviorModuleInfo();
	for (Int i = 0; i < modules.getCount() && data == nullptr; ++i)
		data = dynamic_cast<const RA3InfiltratorContainModuleData *>(modules.getNthData(i));
	if (data == nullptr)
		return;

	const Int index = viewer->getPlayerIndex();
	for (Object *seen = TheGameLogic->getFirstObject(); seen != nullptr; seen = seen->getNextObject())
	{
		if (seen->getControllingPlayer() != watched || !data->m_units.matchesForPlayer(seen, watched))
			continue;
		const Bool set = (seen->getVisionSpiedMask() & (1 << index)) != 0;
		if (set != on)
			seen->setVisionSpied(on, index);
	}
}

void RA3UnitVisionBehavior::clearSpied()
{
	if (m_watched >= 0 && TheGameLogic != nullptr && watchOn())
	{
		lookThrough(FALSE);
		m_watched = -1;
	}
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
	if (watchOn())
	{
		lookThrough(TRUE);
		return UPDATE_SLEEP(std::max<UnsignedInt>(1, d->m_updateRate));
	}
	Player *owner = obs ? obs->getControllingPlayer() : nullptr;
	const char *infOld = CSE_LOGIC_ENV("CSE_RA3_INFILTRATE_HELPER_OLD");
	const Bool ra3Inf = TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(infOld != nullptr && infOld[0] == '1');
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
	XferVersion currentVersion = (xfer->getXferMode() == XFER_LOAD || m_watched >= 0) ? 3 : !m_spied.empty() ? 2 : 1;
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
		if (v >= 3)		// 3: the player watched and where the filter is from
		{
			xfer->xferInt(&m_watched);
			xfer->xferAsciiString(&m_filterFrom);
		}
	}
	else if (xfer->getXferMode() == XFER_LOAD)
	{
		m_spiedForPlayer = -1;
		m_spied.clear();
	}
}
void RA3UnitVisionBehavior::loadPostProcess() { UpdateModule::loadPostProcess(); }

