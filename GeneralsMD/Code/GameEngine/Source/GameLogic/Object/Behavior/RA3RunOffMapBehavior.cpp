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

#include "GameLogic/Module/RA3RunOffMapBehavior.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "Common/LogicSwitch.h"	// (rules 4, E47: initialStance)
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "WWMath/DetMath.h"

//=================================================================================================
// RA3RunOffMapBehavior (IDA 0x006D5260 / 0x007A2790)
//=================================================================================================
void RA3RunOffMapBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "RequiresSpecificTrigger", INI::parseBool,        nullptr, offsetof(RA3RunOffMapBehaviorModuleData, m_requiresSpecificTrigger) },
		{ "RunOffMapWaypointName",   INI::parseAsciiString, nullptr, offsetof(RA3RunOffMapBehaviorModuleData, m_waypointName) },
		{ "DieOnMap",                INI::parseBool,        nullptr, offsetof(RA3RunOffMapBehaviorModuleData, m_dieOnMap) },
		{ "FlyingOffMap",            INI::parseBool,        nullptr, offsetof(RA3RunOffMapBehaviorModuleData, m_flyingOffMap) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3RunOffMapBehavior::RA3RunOffMapBehavior( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	m_goalPos.zero();
	const RA3RunOffMapBehaviorModuleData *d = getRA3RunOffMapBehaviorModuleData();
	m_triggered = !d->m_requiresSpecificTrigger;
	setWakeFrame(getObject(), m_triggered ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER);
}

RA3RunOffMapBehavior::~RA3RunOffMapBehavior()
{
}

RA3RunOffMapBehavior *RA3RunOffMapBehavior::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3RunOffMapBehavior");
	return obj ? static_cast<RA3RunOffMapBehavior *>(obj->findUpdateModule(key)) : nullptr;
}

namespace
{
/// (7A2790 E1) it goes, or dies, in the frame it is told to. CSE_RA3_RUNOFFMAP_ONCE_OLD=1: by the module's own looks at it, as before
Bool ra3RunOffOnceOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_RUNOFFMAP_ONCE_OLD");
	if (!RA3Pathfinder::ra3Rules4Game() || (old != nullptr && old[0] == '1'))
		return FALSE;
	if (Sage::tiberiumGame())
		return RA3GameObjectTemplate::cc3KindOfModelCondOn();
	return TRUE;
}
} // namespace

/** (7A2790 E1) to the place given, else the data's waypoint, else 1000 ahead of where it faces, on the ground there. One that does not fly has to have a way
	there: with none it dies on the spot, a kill of whoever hurt it last. The order takes it past the edge and away (command 52) */
void RA3RunOffMapBehavior::leaveNow( const Coord3D *to )
{
	Object *obj = getObject();
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
	if (ai == nullptr)
		return;
	const RA3RunOffMapBehaviorModuleData *d = getRA3RunOffMapBehaviorModuleData();
	const Waypoint *named = d->m_waypointName.isNotEmpty() ? TheTerrainLogic->getWaypointByName(d->m_waypointName) : nullptr;
	if (to != nullptr)
		m_goalPos = *to;
	else if (named != nullptr)
		m_goalPos = *named->getLocation();
	else
	{
		const Real facing = obj->getOrientation();
		m_goalPos.x = obj->getPosition()->x + 1000.0f * DETMATH_cos(facing);
		m_goalPos.y = obj->getPosition()->y + 1000.0f * DETMATH_sin(facing);
		m_goalPos.z = TheTerrainLogic->getGroundHeight(m_goalPos.x, m_goalPos.y);
	}

	if (!d->m_flyingOffMap && !ai->isPathAvailable(&m_goalPos))
	{
		const DamageInfo *last = obj->getBodyModule() != nullptr ? obj->getBodyModule()->getLastDamageInfo() : nullptr;
		if (Object *killer = last != nullptr ? TheGameLogic->findObjectByID(last->in.m_sourceID) : nullptr)
			killer->scoreTheKill(obj);
		obj->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
		return;
	}
	if (d->m_flyingOffMap)
		ai->setCurLocomotorAllowInvalidPosition(TRUE);
	runOffMapTo(m_goalPos);
	const Int running = ModelConditionFlags::getSingleBitFromName("RUNNING_OFF_MAP");
	if (running >= 0)
		obj->setModelConditionState((ModelConditionFlagType)running);
}

void RA3RunOffMapBehavior::triggerRunOffMap()
{
	// (DieOnMap picks another order, 60, in the original: no module of Red Alert 3's or Uprising's data has it, and each of their 16 waits to be told,
	// RequiresSpecificTrigger: 6D5260, which sends the others off as they are made, never does)
	if (ra3RunOffOnceOn() && !getRA3RunOffMapBehaviorModuleData()->m_dieOnMap)
	{
		leaveNow();
		return;
	}
	m_triggered = TRUE;
	m_orderIssued = FALSE;
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

void RA3RunOffMapBehavior::runOffMapTo( const Coord3D &to )
{
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( getObject() );
	if (ai == nullptr)
		return;
	ai->moveToAndDelete( to, CMD_FROM_AI );
	RA3WeaponStatuses::set( getObject(), "FLEE_OFF_MAP", TRUE );
}

UpdateSleepTime RA3RunOffMapBehavior::update()
{
	Object *obj = getObject();
	if (!m_triggered || obj == nullptr || obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	if (!RA3Pathfinder::ra3Rules4Game() || (CSE_LOGIC_ENV("CSE_RAU_AI_FSM_OLD") && CSE_LOGIC_ENV("CSE_RAU_AI_FSM_OLD")[0] == '1'))
		return UPDATE_SLEEP_FOREVER;

	const RA3RunOffMapBehaviorModuleData *d = getRA3RunOffMapBehaviorModuleData();
	AIUpdateInterface *ai = obj->getAI();
	if (ai == nullptr)
		return UPDATE_SLEEP_FOREVER;

	if (!m_orderIssued)
	{
		const Bool cc3Parity = Sage::tiberiumGame() && RA3GameObjectTemplate::cc3KindOfModelCondOn();
		// CC3 1.9 0x0065BCDE (E2): non-DieOnMap dispatches moveToAndDelete + FLEE_OFF_MAP + RUNNING_OFF_MAP once
		if (cc3Parity && !d->m_dieOnMap && RA3AIUpdateInterface::of(obj) != nullptr)
		{
			leaveNow();
			m_orderIssued = TRUE;
			return UPDATE_SLEEP_FOREVER;
		}
		Bool foundWp = FALSE;
		if (d->m_waypointName.isNotEmpty() && TheTerrainLogic != nullptr)
		{
			if (const Waypoint *wp = TheTerrainLogic->getWaypointByName(d->m_waypointName))
			{
				m_goalPos = *wp->getLocation();
				foundWp = TRUE;
			}
		}
		if (!foundWp)
		{
			m_goalPos = *obj->getPosition();
			const Real orient = obj->getOrientation();
			m_goalPos.x += 1000.0f * DETMATH_cos(orient);
			m_goalPos.y += 1000.0f * DETMATH_sin(orient);
			if (cc3Parity && TheTerrainLogic != nullptr)
				m_goalPos.z = TheTerrainLogic->getGroundHeight(m_goalPos.x, m_goalPos.y);
		}
		if (cc3Parity && !d->m_flyingOffMap && !ai->isPathAvailable(&m_goalPos))
		{
			const DamageInfo *last = obj->getBodyModule() != nullptr ? obj->getBodyModule()->getLastDamageInfo() : nullptr;
			if (Object *killer = last != nullptr ? TheGameLogic->findObjectByID(last->in.m_sourceID) : nullptr)
				killer->scoreTheKill(obj);
			obj->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
			m_orderIssued = TRUE;
			return UPDATE_SLEEP_FOREVER;
		}
		obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNSELECTABLE));
		if (d->m_flyingOffMap)
			ai->setCurLocomotorAllowInvalidPosition(TRUE);
		ai->aiMoveToPosition(&m_goalPos, CMD_FROM_SCRIPT);
		if (cc3Parity)
		{
			RA3WeaponStatuses::set(obj, "FLEE_OFF_MAP", TRUE);
			const Int running = ModelConditionFlags::getSingleBitFromName("RUNNING_OFF_MAP");
			if (running >= 0)
				obj->setModelConditionState((ModelConditionFlagType)running);
		}
		m_orderIssued = TRUE;
		return UPDATE_SLEEP(3);
	}

	const Coord3D *pos = obj->getPosition();
	const Real dx = pos->x - m_goalPos.x;
	const Real dy = pos->y - m_goalPos.y;
	if (dx * dx + dy * dy <= 400.0f || ai->isIdle())
	{
		if (d->m_dieOnMap)
			obj->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
		else
			TheGameLogic->destroyObject(obj);
		return UPDATE_SLEEP_FOREVER;
	}
	return UPDATE_SLEEP(3);
}

void RA3RunOffMapBehavior::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

void RA3RunOffMapBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool(&m_triggered);
	xfer->xferBool(&m_orderIssued);
	xfer->xferCoord3D(&m_goalPos);
}

void RA3RunOffMapBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
