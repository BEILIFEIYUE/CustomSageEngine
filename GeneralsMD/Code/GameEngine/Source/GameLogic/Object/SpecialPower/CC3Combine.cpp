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
// CC3Combine.cpp -- buzzers on Scrin vehicles (CC3Combine.h, multi-game 1.3.17c1)
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine


#include "Common/NameKeyGenerator.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CC3Combine.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here

namespace
{
void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

/// GGC_RA3_ABILITY=1: what combines with what, in the log
bool logCombine()
{
	static const bool on = getenv("GGC_RA3_ABILITY") && getenv("GGC_RA3_ABILITY")[0] == '1';
	return on;
}

/// from the edge of one to the edge of the other, on the ground
Real edgeDistance(const Object *a, const Object *b)
{
	const Real dx = a->getPosition()->x - b->getPosition()->x, dy = a->getPosition()->y - b->getPosition()->y;
	return sqrtf(dx * dx + dy * dy) - a->getGeometryInfo().getBoundingCircleRadius() - b->getGeometryInfo().getBoundingCircleRadius();
}
} // namespace

// ================================================================================================
// CC3CombineUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void CC3CombineUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate", INI::parseSpecialPowerTemplate, nullptr, offsetof(CC3CombineUpdateModuleData, m_specialPowerTemplate) },
		{ "Filter", parseFilter, nullptr, offsetof(CC3CombineUpdateModuleData, m_filter) },
		{ "CloseEnough", INI::parseReal, nullptr, offsetof(CC3CombineUpdateModuleData, m_closeEnough) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
CC3CombineUpdate::CC3CombineUpdate( Thing *thing, const ModuleData *moduleData )
	: SpecialPowerUpdateModule( thing, moduleData ), m_state(STATE_IDLE), m_target(INVALID_ID), m_nextMove(0),
	  m_savedStance(RA3AIUpdateInterface::UNIT_STANCE_GUARD)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
CC3CombineUpdate::~CC3CombineUpdate()
{
}

//-------------------------------------------------------------------------------------------------
CC3CombineUpdate *CC3CombineUpdate::of( const Object *obj )
{
	static const NameKeyType key = NAMEKEY("CC3CombineUpdate");
	return obj ? static_cast<CC3CombineUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool CC3CombineUpdate::mayCombineWith( const Object *vehicle ) const
{
	const CC3CombineUpdateModuleData *d = getCC3CombineUpdateModuleData();
	const Object *obj = getObject();
	if (vehicle == nullptr || vehicle == obj || vehicle->isEffectivelyDead() || obj->isEffectivelyDead() || vehicle->isContained())
		return FALSE;
	if (d->m_filter.isSet() && !d->m_filter.matches(vehicle, obj))
		return FALSE;
	const CC3UncombineSpecialPower *u = CC3UncombineSpecialPower::of(vehicle);
	return u != nullptr && u->getChild() == INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
/** At a vehicle it may combine with: off to it (not while it is combined) */
//-------------------------------------------------------------------------------------------------
Bool CC3CombineUpdate::initiateIntentToDoSpecialPower( const SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj,
	const Coord3D *, const Waypoint *, UnsignedInt )
{
	const CC3CombineUpdateModuleData *d = getCC3CombineUpdateModuleData();
	if (!specialPowerTemplate || specialPowerTemplate != d->m_specialPowerTemplate || m_state == STATE_COMBINED)
		return FALSE;
	if (!mayCombineWith(targetObj))
	{
		if (logCombine())
			fprintf(stderr, "[cc3combine] frame %u %s %u: not with %s\n", TheGameLogic->getFrame(), getObject()->getTemplate()->getName().str(),
			        (unsigned)getObject()->getID(), targetObj ? targetObj->getTemplate()->getName().str() : "nothing");
		return FALSE;
	}
	// (on its way it does not stop to fight: HOLD_FIRE till it has combined or given up, then its stance again)
	if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(getObject()))
	{
		if (m_state == STATE_IDLE)
			m_savedStance = ai->getUnitStance();
		ai->setUnitStance(RA3AIUpdateInterface::UNIT_STANCE_HOLD_FIRE);
	}
	m_state = STATE_APPROACH;
	m_target = targetObj->getID();
	m_nextMove = 0;
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void CC3CombineUpdate::setCombined( Object *vehicle, Bool on )
{
	Object *obj = getObject();
	RA3WeaponStatuses::set(obj, "COMBINED_ATTACHED", on);
	obj->setStatus(MAKE_OBJECT_STATUS_MASK3(OBJECT_STATUS_MASKED, OBJECT_STATUS_UNSELECTABLE, OBJECT_STATUS_NO_COLLISIONS), on);
	if (on)
	{
		obj->setModelConditionState(MODELCONDITION_COMBINED_CHILD);
		TheGameLogic->deselectObject(obj, PLAYERMASK_ALL, TRUE);
	}
	else
		obj->clearModelConditionState(MODELCONDITION_COMBINED_CHILD);
	if (vehicle != nullptr)
	{
		if (on)
			vehicle->setModelConditionState(MODELCONDITION_COMBINED_PARENT);
		else
			vehicle->clearModelConditionState(MODELCONDITION_COMBINED_PARENT);
		if (CC3UncombineSpecialPower *u = CC3UncombineSpecialPower::of(vehicle))
			u->setChild(on ? obj->getID() : INVALID_ID);
	}
	// (meanwhile it holds its position: what is in its weapon's range from the vehicle; after, its stance again)
	if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj))
	{
		if (!obj->isEffectivelyDead())
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI);
		ai->setUnitStance(on ? (Int)RA3AIUpdateInterface::UNIT_STANCE_HOLD_POSITION : m_savedStance);
	}
}

//-------------------------------------------------------------------------------------------------
void CC3CombineUpdate::combine( Object *vehicle )
{
	Object *obj = getObject();
	m_state = STATE_COMBINED;
	m_target = vehicle->getID();
	setCombined(vehicle, TRUE);
	obj->setPosition(vehicle->getPosition());
	obj->setOrientation(vehicle->getOrientation());
	if (SpecialPowerModuleInterface *spm = obj->getSpecialPowerModule(getCC3CombineUpdateModuleData()->m_specialPowerTemplate))
		spm->markSpecialPowerTriggered(vehicle->getPosition());
	if (logCombine())
		fprintf(stderr, "[cc3combine] frame %u %s %u combines with %s %u\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
		        (unsigned)obj->getID(), vehicle->getTemplate()->getName().str(), (unsigned)vehicle->getID());
}

//-------------------------------------------------------------------------------------------------
void CC3CombineUpdate::uncombine()
{
	if (m_state != STATE_COMBINED)
		return;
	Object *obj = getObject();
	Object *vehicle = TheGameLogic->findObjectByID(m_target);
	m_state = STATE_IDLE;
	m_target = INVALID_ID;
	setCombined(vehicle && !vehicle->isDestroyed() ? vehicle : nullptr, FALSE);
	if (vehicle != nullptr && !obj->isEffectivelyDead())
	{
		// (beside it, behind)
		Coord3D pos = *vehicle->getPosition();
		const Real out = vehicle->getGeometryInfo().getBoundingCircleRadius() + obj->getGeometryInfo().getBoundingCircleRadius();
		const Coord3D *dir = vehicle->getUnitDirectionVector2D();
		pos.x -= dir->x * out;
		pos.y -= dir->y * out;
		pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
		obj->setPosition(&pos);
	}
	if (logCombine())
		fprintf(stderr, "[cc3combine] frame %u %s %u lets go%s\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
		        (unsigned)obj->getID(), vehicle && !vehicle->isEffectivelyDead() ? "" : " (the vehicle is gone)");
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime CC3CombineUpdate::update()
{
	const CC3CombineUpdateModuleData *d = getCC3CombineUpdateModuleData();
	Object *obj = getObject();
	if (m_state == STATE_IDLE)
		return UPDATE_SLEEP_FOREVER;
	Object *vehicle = TheGameLogic->findObjectByID(m_target);
	if (m_state == STATE_COMBINED)
	{
		// dead or the vehicle gone or dead: it lets go
		if (obj->isEffectivelyDead() || vehicle == nullptr || vehicle->isEffectivelyDead())
		{
			uncombine();
			return UPDATE_SLEEP_FOREVER;
		}
		obj->setPosition(vehicle->getPosition());
		obj->setOrientation(vehicle->getOrientation());
		// (it does not go anywhere of itself: it would ask the vehicle to make way for it)
		if (AIUpdateInterface *ai = obj->getAI())
			if (ai->isMoving())
				RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI);
		return UPDATE_SLEEP_NONE;
	}
	// approaching: the vehicle gone, or no longer one to combine with: nothing more
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
	if (ai == nullptr || !mayCombineWith(vehicle))
	{
		m_state = STATE_IDLE;
		m_target = INVALID_ID;
		if (ai && !obj->isEffectivelyDead())
		{
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI);
			ai->setUnitStance(m_savedStance);
		}
		return UPDATE_SLEEP_FOREVER;
	}
	if (edgeDistance(obj, vehicle) <= d->m_closeEnough)
	{
		combine(vehicle);
		return UPDATE_SLEEP_NONE;
	}
	// (to it; again, after a second, when it has stopped short: the vehicle may move)
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_nextMove == 0 || (now >= m_nextMove && !ai->isMoving()))
	{
		Coord3D to = *vehicle->getPosition();
		RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_SQUAD, &to, CMD_FROM_AI);
		m_nextMove = now + LOGICFRAMES_PER_SECOND;
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void CC3CombineUpdate::onDelete()
{
	// (the vehicle no longer has it)
	if (m_state == STATE_COMBINED)
		if (Object *vehicle = TheGameLogic->findObjectByID(m_target))
			if (CC3UncombineSpecialPower *u = CC3UncombineSpecialPower::of(vehicle))
				if (u->getChild() == getObject()->getID())
				{
					u->setChild(INVALID_ID);
					vehicle->clearModelConditionState(MODELCONDITION_COMBINED_PARENT);
				}
	m_state = STATE_IDLE;
	SpecialPowerUpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void CC3CombineUpdate::crc( Xfer *xfer )
{
	SpecialPowerUpdateModule::crc( xfer );
	xfer->xferInt( &m_state );
	xfer->xferObjectID( &m_target );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void CC3CombineUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	SpecialPowerUpdateModule::xfer( xfer );
	xfer->xferInt( &m_state );
	xfer->xferObjectID( &m_target );
	xfer->xferUnsignedInt( &m_nextMove );
	xfer->xferInt( &m_savedStance );
}

//-------------------------------------------------------------------------------------------------
void CC3CombineUpdate::loadPostProcess()
{
	SpecialPowerUpdateModule::loadPostProcess();
}

// ================================================================================================
// CC3UncombineSpecialPower
// ================================================================================================

//-------------------------------------------------------------------------------------------------
CC3UncombineSpecialPower::CC3UncombineSpecialPower( Thing *thing, const ModuleData *moduleData )
	: SpecialPowerModule( thing, moduleData ), m_child(INVALID_ID)
{
}

//-------------------------------------------------------------------------------------------------
CC3UncombineSpecialPower::~CC3UncombineSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
CC3UncombineSpecialPower *CC3UncombineSpecialPower::of( const Object *obj )
{
	static const NameKeyType key = NAMEKEY("CC3UncombineSpecialPower");
	if (obj == nullptr)
		return nullptr;
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			return static_cast<CC3UncombineSpecialPower *>(*m);
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
ObjectID CC3UncombineSpecialPower::getChild() const
{
	const Object *child = m_child != INVALID_ID ? TheGameLogic->findObjectByID(m_child) : nullptr;
	const CC3CombineUpdate *c = CC3CombineUpdate::of(child);
	return child && !child->isEffectivelyDead() && c && c->getParent() == getObject()->getID() ? m_child : INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
void CC3UncombineSpecialPower::doSpecialPower( UnsignedInt commandOptions )
{
	DisabledMaskType dis = getObject()->getDisabledFlags();
	dis.set(DISABLED_HELD, 0);
	if (m_pausedCount > 0 || dis.any())
		return;
	SpecialPowerModule::doSpecialPower( commandOptions );
	if (Object *child = TheGameLogic->findObjectByID(getChild()))
		if (CC3CombineUpdate *c = CC3CombineUpdate::of(child))
			c->uncombine();
}

//-------------------------------------------------------------------------------------------------
void CC3UncombineSpecialPower::crc( Xfer *xfer )
{
	SpecialPowerModule::crc( xfer );
	xfer->xferObjectID( &m_child );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void CC3UncombineSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	SpecialPowerModule::xfer( xfer );
	xfer->xferObjectID( &m_child );
}

//-------------------------------------------------------------------------------------------------
void CC3UncombineSpecialPower::loadPostProcess()
{
	SpecialPowerModule::loadPostProcess();
}
