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
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3LiftObjectUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/ToppleUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3ArmorTemplateSet.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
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
		{ "ShapeNames", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3GateOpenAndCloseBehaviorModuleData, m_shapeNames) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

/// CSE_RA3_GATE_MODULE_OLD=1: the gate as it was: friends open it by touching it, it closes by itself, no script reaches it
static Bool gateNew()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_GATE_MODULE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old && old[0] == '1');
}

RA3GateOpenAndCloseBehavior::RA3GateOpenAndCloseBehavior(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	const RA3GateOpenAndCloseBehaviorModuleData *d = getRA3GateOpenAndCloseBehaviorModuleData();
	m_wantOpen = d->m_openByDefault;
	m_openPercent = m_wantOpen ? 100.0f : 0.0f;
	m_passable = m_wantOpen;
	if (gateNew())
	{
		// (6E31B0) all the way open or closed; its shapes and its look follow at its first update
		m_state = d->m_openByDefault ? GATE_IS_OPEN : GATE_IS_CLOSED;
		m_openPercent = 100.0f;
		m_startFrame = TheGameLogic->getFrame();
	}
	setWakeFrame(getObject(), gateNew() ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER);
}

RA3GateOpenAndCloseBehavior::~RA3GateOpenAndCloseBehavior() {}

static Bool ra3GateClosedGeomOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_GATE_CLOSED_GEOM_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old && old[0] == '1');
}

/*static*/ RA3GateOpenAndCloseBehavior *RA3GateOpenAndCloseBehavior::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3GateOpenAndCloseBehavior");
	return obj && gateNew() ? static_cast<RA3GateOpenAndCloseBehavior *>(obj->findUpdateModule(key)) : nullptr;
}

// 6D47F0
void RA3GateOpenAndCloseBehavior::requestOpen(Bool wanted)
{
	m_openRequests = std::max(m_openRequests, 0) + (wanted ? 1 : -1);
}

void RA3GateOpenAndCloseBehavior::start(GateState state)
{
	clearTheWay();
	m_state = state;
	m_ready = FALSE;
	m_openPercent = 0.0f;
	m_startFrame = TheGameLogic->getFrame();
	static const Bool s_log = getenv("CSE_RA3_SCRIPT_TRACE") != nullptr;
	if (s_log)
		fprintf(stderr, "[gate] f%u %s '%s' %s\n", m_startFrame, getObject()->getTemplate()->getName().str(), getObject()->getName().str(),
			state == GATE_IS_OPENING ? "opens" : "closes");
}

void RA3GateOpenAndCloseBehavior::open()
{
	if (m_ready && !isOpen())
		start(GATE_IS_OPENING);
}

void RA3GateOpenAndCloseBehavior::close()
{
	if (m_ready && isOpen())
		start(GATE_IS_CLOSING);
}

/** 77C090: who stands in front of the gate is told to make way (command 48, from the AI), but for those doing so already.
	In front: a box as wide and as deep as the circle around the gate, ahead of it by 0.66 of the circle around that box;
	what is behind the gate stays. Not the dead, what has no AI, IMMOBILE, INERT, WALK_ON_TOP_OF_WALL (nor a HORDE_MEMBER,
	a status we do not have) */
void RA3GateOpenAndCloseBehavior::clearTheWay() const
{
	Object *gate = const_cast<Object *>(getObject());
	const Real r = gate->getTemplate()->getTemplateGeometryInfo().getBoundingCircleRadius();
	const Real height = 30.0f;
	const Real circle = sqrtf(r * r + r * r);
	const Real sphere = sqrtf(circle * circle + height * 0.5f * height * 0.5f);
	const GeometryInfo box(GEOMETRY_BOX, FALSE, height, r, r);
	const Coord3D *dir = gate->getUnitDirectionVector2D();
	Coord3D c = *gate->getPosition();
	c.x += dir->x * 0.66f * circle;
	c.y += dir->y * 0.66f * circle;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&c, 1.1f * sphere, FROM_BOUNDINGSPHERE_3D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		AIUpdateInterface *ai = o->getAI();
		if (o == gate || !ai || o->isEffectivelyDead() || o->isKindOf(KINDOF_IMMOBILE) || o->isKindOf(KINDOF_INERT)
			|| o->isKindOf(KINDOF_WALK_ON_TOP_OF_WALL))
			continue;
		if (!ThePartitionManager->geomCollidesWithGeom(&c, box, gate->getOrientation(), o->getPosition(), o->getGeometryInfo(), o->getOrientation()))
			continue;
		if (!ai->isMovingAwayFrom(gate))
			ai->aiMoveAwayFromUnit(gate, CMD_FROM_AI);
	}
}

/// 989730: GeometriesForOpen are there only while it is open, GeometriesForClosed only while it is closed. FALSE: none is left
Bool RA3GateOpenAndCloseBehavior::setShapesOfState()
{
	const RA3GateOpenAndCloseBehaviorModuleData *d = getRA3GateOpenAndCloseBehaviorModuleData();
	const auto has = [](const std::vector<AsciiString> &names, const AsciiString &name)
		{ return std::find(names.begin(), names.end(), name) != names.end(); };
	std::vector<Bool> kept;
	for (const AsciiString &name : d->m_shapeNames)
		// one in both lists: off when open, on when closed (the second list is done last)
		kept.push_back(m_shapes == SHAPES_OPEN ? !has(d->m_geometriesForClosed, name)
			: has(d->m_geometriesForClosed, name) || !has(d->m_geometriesForOpen, name));
	Object *obj = getObject();
	GeometryInfo geom = obj->getGeometryInfo();
	const Bool any = RA3GeometryInfo::withShapes(obj->getTemplate()->getTemplateGeometryInfo(), kept, geom);
	if (any)
		obj->setGeometryInfo(geom);
	// (none left: our geometry cannot be empty; nothing collides with it then)
	obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_COLLISIONS), !any);
	return any;
}

/// 7A1120 (open), 792A60 (closed)
void RA3GateOpenAndCloseBehavior::takeShapes(GateShapes wanted)
{
	if (m_shapes == wanted)
		return;
	clearTheWay();
	Object *obj = getObject();
	TheAI->pathfinder()->removeObjectFromPathfindMap(obj);
	m_shapes = wanted;
	RA3ArmorTemplateSet::setObjectFlag(obj, RA3_ARMORSET_UNBESIEGEABLE, wanted == SHAPES_OPEN);	// 10: set when open
	if (setShapesOfState())
		TheAI->pathfinder()->addObjectToPathfindMap(obj);
}

/// 701F90: it keeps looking as if it were opening (or closing) once it is there
void RA3GateOpenAndCloseBehavior::showDoor(Bool opening)
{
	const ModelConditionFlagType on = opening ? MODELCONDITION_DOOR_1_OPENING : MODELCONDITION_DOOR_1_CLOSING;
	const ModelConditionFlagType off = opening ? MODELCONDITION_DOOR_1_CLOSING : MODELCONDITION_DOOR_1_OPENING;
	Object *obj = getObject();
	const Drawable *draw = obj->getDrawable();
	if (!draw || !draw->getModelConditionFlags().test(on) || draw->getModelConditionFlags().test(off))
		obj->clearAndSetModelConditionState(off, on);
}

/** 7A1120, every frame. The sounds of its data are never played: the original only stops the one of +72, which nothing
	starts (the doors' own sounds are their ModelConditionAudioLoopClientBehavior's) */
void RA3GateOpenAndCloseBehavior::updateGate()
{
	const RA3GateOpenAndCloseBehaviorModuleData *d = getRA3GateOpenAndCloseBehaviorModuleData();
	Object *obj = getObject();
	if (m_justLoaded)
	{
		m_justLoaded = FALSE;
		if (obj->testStatus(OBJECT_STATUS_NO_COLLISIONS))
			TheAI->pathfinder()->removeObjectFromPathfindMap(obj);	// loading put every object there
	}
	if (obj->isEffectivelyDead())
	{
		if (m_state != GATE_IS_OPEN)
		{
			m_state = GATE_IS_OPENING;
			m_openPercent = 100.0f;
		}
		takeShapes(SHAPES_OPEN);
		m_ready = FALSE;
		return;
	}
	const Bool built = !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION);
	if (!built)
		m_ready = FALSE;
	if (m_openRequests >= 0 && m_ready && isOpen() != hasOpenRequests())
	{
		if (isOpen())
			close();
		else
			open();
		if (m_openRequests == 0)
			m_openRequests = -1;
	}
	const Bool opening = m_state == GATE_IS_OPENING || m_state == GATE_IS_OPEN;
	if (m_state == GATE_IS_OPENING || m_state == GATE_IS_CLOSING)
	{
		m_openPercent = (Real)(TheGameLogic->getFrame() - m_startFrame) / (Real)d->m_resetFrames * 100.0f;	// (of its way, closing too)
		if (m_openPercent >= 100.0f)
			m_state = opening ? GATE_IS_OPEN : GATE_IS_CLOSED;
		if (m_openPercent > (opening ? d->m_percentOpenForPathing : 100.0f - d->m_percentOpenForPathing))
			takeShapes(opening ? SHAPES_OPEN : SHAPES_CLOSED);
		m_ready = FALSE;
	}
	else
	{
		m_openPercent = 100.0f;
		m_ready = built;
		takeShapes(opening ? SHAPES_OPEN : SHAPES_CLOSED);
	}
	showDoor(opening);
}

/// 6E32B0
Bool RA3GateOpenAndCloseBehavior::wouldLikeToCollideWith(const Object *other) const
{
	return gateNew() && m_shapes == SHAPES_CLOSED && other && !other->isKindOf(KINDOF_IMMOBILE) && other->getLayer() == LAYER_GROUND;
}

void RA3GateOpenAndCloseBehavior::onObjectCreated()
{
	if (gateNew())
		return;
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
	// CustomSageEngine (rules 4, Phase 1B-2: GateOpenAndCloseBehavior 0x7A1120 -> 0x77C090, E1/E2)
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
	if (!gateNew())
		return updateOld();
	updateGate();
	return UPDATE_SLEEP_NONE;
}

UpdateSleepTime RA3GateOpenAndCloseBehavior::updateOld()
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

/// 72C3A0: with RepelCollidingUnits a unit on the ground that runs into the closed gate is told to get away from it, but for
/// one that is on its way to it, or after it
void RA3GateOpenAndCloseBehavior::onCollide(Object *other, const Coord3D *, const Coord3D *)
{
	if (!gateNew())
	{
		onCollideOld(other);
		return;
	}
	if (!getRA3GateOpenAndCloseBehaviorModuleData()->m_repelCollidingUnits || !wouldLikeToCollideWith(other))
		return;
	Object *gate = getObject();
	AIUpdateInterface *ai = other->getAI();
	if (!ai || ai->getGoalObject() == gate || ai->getCurrentVictim() == gate || ai->isMovingAwayFrom(gate))
		return;
	ai->aiMoveAwayFromUnit(gate, CMD_FROM_AI);
}

void RA3GateOpenAndCloseBehavior::onCollideOld(Object *other)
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
	XferVersion v = 2;
	xfer->xferVersion(&v, 2);
	UpdateModule::xfer(xfer);
	xfer->xferReal(&m_openPercent);
	xfer->xferBool(&m_wantOpen);
	xfer->xferBool(&m_passable);
	xfer->xferUnsignedInt(&m_autoCloseFrame);
	if (v >= 2)
	{
		xfer->xferUser(&m_state, sizeof(m_state));
		xfer->xferUser(&m_shapes, sizeof(m_shapes));
		xfer->xferBool(&m_ready);
		xfer->xferUnsignedInt(&m_startFrame);
		xfer->xferInt(&m_openRequests);
	}
}
void RA3GateOpenAndCloseBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
	m_justLoaded = TRUE;
}

