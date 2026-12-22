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

#include "GameLogic/Module/RA3GateOpenAndCloseBehavior.h"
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
// 6. RA3GateOpenAndCloseBehavior (GateOpenAndCloseBehavior, RAU 0x006F3330 / 0x00776920 / 0x007407D0)
// =================================================================================================
void RA3GateOpenAndCloseBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "ResetFrames", INI::parseUnsignedInt, nullptr, offsetof(RA3GateOpenAndCloseBehaviorModuleData, m_resetFrames) },
		{ "PercentOpenForPathing", INI::parseReal, nullptr, offsetof(RA3GateOpenAndCloseBehaviorModuleData, m_percentOpenForPathing) },
		{ "OpenByDefault", INI::parseBool, nullptr, offsetof(RA3GateOpenAndCloseBehaviorModuleData, m_openByDefault) },
		{ "RepelCollidingUnits", INI::parseBool, nullptr, offsetof(RA3GateOpenAndCloseBehaviorModuleData, m_repelCollidingUnits) },
		{ "SoundOpeningGateLoop", INI::parseAsciiString, nullptr, offsetof(RA3GateOpenAndCloseBehaviorModuleData, m_soundOpeningLoop) },
		{ "SoundClosingGateLoop", INI::parseAsciiString, nullptr, offsetof(RA3GateOpenAndCloseBehaviorModuleData, m_soundClosingLoop) },
		{ "SoundFinishedOpeningGate", INI::parseAsciiString, nullptr, offsetof(RA3GateOpenAndCloseBehaviorModuleData, m_soundFinishedOpen) },
		{ "SoundFinishedClosingGate", INI::parseAsciiString, nullptr, offsetof(RA3GateOpenAndCloseBehaviorModuleData, m_soundFinishedClose) },
		{ "GeometriesForOpen", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3GateOpenAndCloseBehaviorModuleData, m_geometriesForOpen) },
		{ "GeometriesForClosed", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3GateOpenAndCloseBehaviorModuleData, m_geometriesForClosed) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3GateOpenAndCloseBehavior::RA3GateOpenAndCloseBehavior(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	const RA3GateOpenAndCloseBehaviorModuleData *d = getRA3GateOpenAndCloseBehaviorModuleData();
	m_wantOpen = d->m_openByDefault;
	m_openPercent = m_wantOpen ? 100.0f : 0.0f;
	m_passable = m_wantOpen;
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

RA3GateOpenAndCloseBehavior::~RA3GateOpenAndCloseBehavior() {}

static Bool ra3GateClosedGeomOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_GATE_CLOSED_GEOM_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old && old[0] == '1');
}

void RA3GateOpenAndCloseBehavior::onObjectCreated()
{
	if (m_wantOpen)
	{
		applyPassableState(TRUE);
		if (ra3GateClosedGeomOn() && TheAI && TheAI->pathfinder())
			TheAI->pathfinder()->removeObjectFromPathfindMap(getObject());
	}
	else if (ra3GateClosedGeomOn() && TheAI && TheAI->pathfinder())
	{
		TheAI->pathfinder()->addObjectToPathfindMap(getObject());
	}
}

void RA3GateOpenAndCloseBehavior::playSound(const AsciiString &sndName)
{
	if (!sndName.isEmpty() && TheAudio)
	{
		AudioEventRTS ev(sndName, getObject()->getID());
		ev.setPosition(getObject()->getPosition());
		TheAudio->addAudioEvent(&ev);
	}
}

void RA3GateOpenAndCloseBehavior::applyPassableState(Bool passable)
{
	if (m_passable == passable)
		return;
	m_passable = passable;
	Object *obj = getObject();
	obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_COLLISIONS), passable);
	// OpenCNC (rules 4, Phase 1B-2: GateOpenAndCloseBehavior 0x7A1120 -> 0x77C090, E1/E2)
	if (ra3GateClosedGeomOn() && TheAI && TheAI->pathfinder())
	{
		if (passable)
		{
			TheAI->pathfinder()->removeObjectFromPathfindMap(obj);
		}
		else
		{
			const RA3GateOpenAndCloseBehaviorModuleData *d = getRA3GateOpenAndCloseBehaviorModuleData();
			if (d->m_repelCollidingUnits && ThePartitionManager)
			{
				const Coord3D *gp = obj->getPosition();
				const Real gr = obj->getGeometryInfo().getBoundingCircleRadius();
				SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(gp, gr + 25.0f, FROM_BOUNDINGSPHERE_2D);
				MemoryPoolObjectHolder hold(iter);
				for (Object *u = iter->first(); u; u = iter->next())
				{
					if (u == obj || u->isEffectivelyDead() || u->isKindOf(KINDOF_IMMOBILE) || u->isKindOf(KINDOF_STRUCTURE) || u->isAirborneTarget())
						continue;
					if (!ThePartitionManager->isColliding(obj, u))
						continue;
					Coord3D up = *u->getPosition();
					Real dx = up.x - gp->x, dy = up.y - gp->y;
					Real dist = sqrtf(dx * dx + dy * dy);
					const Real pushTo = gr + u->getGeometryInfo().getBoundingCircleRadius() + 2.0f;
					if (dist < 0.01f)
					{
						const Real ang = obj->getOrientation() + PI * 0.5f;
						dx = Cos(ang);
						dy = Sin(ang);
						dist = 1.0f;
					}
					if (dist < pushTo)
					{
						up.x = gp->x + dx / dist * pushTo;
						up.y = gp->y + dy / dist * pushTo;
						if (TheTerrainLogic)
							up.z = TheTerrainLogic->getGroundHeight(up.x, up.y);
						u->setPosition(&up);
					}
				}
			}
			TheAI->pathfinder()->addObjectToPathfindMap(obj);
		}
	}
}

void RA3GateOpenAndCloseBehavior::setGateWantOpen(Bool wantOpen)
{
	const RA3GateOpenAndCloseBehaviorModuleData *d = getRA3GateOpenAndCloseBehaviorModuleData();
	Object *obj = getObject();
	if (m_wantOpen != wantOpen)
	{
		m_wantOpen = wantOpen;
		if (wantOpen)
		{
			obj->clearModelConditionState(MODELCONDITION_DOOR_1_CLOSING);
			obj->setModelConditionState(MODELCONDITION_DOOR_1_OPENING);
			playSound(d->m_soundOpeningLoop);
		}
		else
		{
			obj->clearModelConditionState(MODELCONDITION_DOOR_1_OPENING);
			obj->clearModelConditionState(MODELCONDITION_DOOR_1_WAITING_OPEN);
			obj->setModelConditionState(MODELCONDITION_DOOR_1_CLOSING);
			playSound(d->m_soundClosingLoop);
		}
	}
	if (wantOpen)
		m_autoCloseFrame = TheGameLogic->getFrame() + std::max<UnsignedInt>(15, d->m_resetFrames * 2);
	setWakeFrame(obj, UPDATE_SLEEP(1));
}

UpdateSleepTime RA3GateOpenAndCloseBehavior::update()
{
	const RA3GateOpenAndCloseBehaviorModuleData *d = getRA3GateOpenAndCloseBehaviorModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;

	const Real step = 100.0f / (Real)std::max<UnsignedInt>(1, d->m_resetFrames);
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_wantOpen)
	{
		if (m_openPercent < 100.0f)
		{
			m_openPercent = std::min(100.0f, m_openPercent + step);
			if (m_openPercent >= d->m_percentOpenForPathing)
				applyPassableState(TRUE);
			if (m_openPercent >= 100.0f)
			{
				obj->clearModelConditionState(MODELCONDITION_DOOR_1_OPENING);
				obj->setModelConditionState(MODELCONDITION_DOOR_1_WAITING_OPEN);
				playSound(d->m_soundFinishedOpen);
			}
			return UPDATE_SLEEP(1);
		}
		if (!d->m_openByDefault && m_autoCloseFrame != 0 && now >= m_autoCloseFrame)
		{
			setGateWantOpen(FALSE);
			return UPDATE_SLEEP(1);
		}
		return (!d->m_openByDefault && m_autoCloseFrame > now) ? UPDATE_SLEEP(m_autoCloseFrame - now) : UPDATE_SLEEP_FOREVER;
	}
	else
	{
		if (m_openPercent > 0.0f)
		{
			m_openPercent = std::max(0.0f, m_openPercent - step);
			if (m_openPercent < d->m_percentOpenForPathing)
				applyPassableState(FALSE);
			if (m_openPercent <= 0.0f)
			{
				obj->clearModelConditionState(MODELCONDITION_DOOR_1_CLOSING);
				playSound(d->m_soundFinishedClose);
				return UPDATE_SLEEP_FOREVER;
			}
			return UPDATE_SLEEP(1);
		}
		return UPDATE_SLEEP_FOREVER;
	}
}

void RA3GateOpenAndCloseBehavior::onCollide(Object *other, const Coord3D *, const Coord3D *)
{
	if (!other || other->isEffectivelyDead() || other->isKindOf(KINDOF_PROJECTILE))
		return;
	Object *gate = getObject();
	const RA3GateOpenAndCloseBehaviorModuleData *d = getRA3GateOpenAndCloseBehaviorModuleData();
	// Friendly/allied mobile units automatically open non-neutral gates on approach; otherwise repel if closed
	if (!gate->isNeutralControlled() && gate->getRelationship(other) == ALLIES)
	{
		setGateWantOpen(TRUE);
		return;
	}
	if (!m_passable && d->m_repelCollidingUnits && !other->isKindOf(KINDOF_IMMOBILE))
	{
		Coord3D p = *other->getPosition();
		Real dx = p.x - gate->getPosition()->x;
		Real dy = p.y - gate->getPosition()->y;
		const Real len = sqrtf(dx * dx + dy * dy);
		if (len > 0.01f)
		{
			p.x += (dx / len) * 2.0f;
			p.y += (dy / len) * 2.0f;
			other->setPosition(&p);
		}
	}
}

void RA3GateOpenAndCloseBehavior::crc(Xfer *xfer) { UpdateModule::crc(xfer); }
void RA3GateOpenAndCloseBehavior::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	UpdateModule::xfer(xfer);
	xfer->xferReal(&m_openPercent);
	xfer->xferBool(&m_wantOpen);
	xfer->xferBool(&m_passable);
	xfer->xferUnsignedInt(&m_autoCloseFrame);
}
void RA3GateOpenAndCloseBehavior::loadPostProcess() { UpdateModule::loadPostProcess(); }

