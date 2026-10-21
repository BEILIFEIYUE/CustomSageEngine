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

// RA3Construction.cpp -- Red Alert 3's construction yards and the buildings they put down (RA3Construction.h, R6.4)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/BuildAssistant.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/RA3Construction.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"

#include <cmath>

// --- RA3Buildability -----------------------------------------------------------------------------

void RA3BuildabilityModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "PlacementType", INI::parseAsciiString, nullptr, offsetof(RA3BuildabilityModuleData, m_placementType) },
		{ "QueueType", INI::parseAsciiString, nullptr, offsetof(RA3BuildabilityModuleData, m_queueType) },
		{ "Area", RA3BuildabilityModuleData::parseArea, nullptr, offsetof(RA3BuildabilityModuleData, m_areas) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

/// Area = <radius x> <radius y> <placement types...> [EXCEPT | ONLY <objects...>]
void RA3BuildabilityModuleData::parseArea(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	std::vector<Area> *areas = static_cast<std::vector<Area> *>(store);
	Area a;
	a.radiusX = INI::scanReal(ini->getNextToken());
	a.radiusY = INI::scanReal(ini->getNextToken());
	std::vector<AsciiString> *into = &a.types;
	for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
	{
		if (stricmp(token, "EXCEPT") == 0 || stricmp(token, "ONLY") == 0)
		{
			a.only = stricmp(token, "ONLY") == 0;
			into = &a.objects;
			continue;
		}
		into->push_back(AsciiString(token));
	}
	areas->push_back(a);
}

RA3Buildability::RA3Buildability( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

RA3Buildability::~RA3Buildability()
{
}

const RA3BuildabilityModuleData *RA3Buildability::dataOf(const ThingTemplate *t)
{
	if (!t)
		return nullptr;
	const ModuleInfo &mi = t->getBehaviorModuleInfo();
	for (Int i = 0; i < mi.getCount(); ++i)
		if (mi.getNthName(i).compareNoCase("RA3Buildability") == 0)
			return static_cast<const RA3BuildabilityModuleData *>(mi.getNthData(i));
	return nullptr;
}

Bool RA3Buildability::allows(const ThingTemplate *what, const AsciiString &placementType, const Coord3D &pos) const
{
	const Object *me = getObject();
	// (in its own frame: an oblong area lies along the building)
	const Real dx = pos.x - me->getPosition()->x, dy = pos.y - me->getPosition()->y;
	const Real c = cosf(-me->getOrientation()), s = sinf(-me->getOrientation());
	const Real lx = dx * c - dy * s, ly = dx * s + dy * c;
	for (const RA3BuildabilityModuleData::Area &a : getRA3BuildabilityModuleData()->m_areas)
	{
		if (a.radiusX <= 0 || a.radiusY <= 0)
			continue;
		if ((lx * lx) / (a.radiusX * a.radiusX) + (ly * ly) / (a.radiusY * a.radiusY) > 1.0f)
			continue;
		Bool typeOK = FALSE;
		for (const AsciiString &t : a.types)
			if (t.compareNoCase(placementType) == 0)
				typeOK = TRUE;
		if (!typeOK)
			continue;
		Bool listed = FALSE;
		for (const AsciiString &o : a.objects)
			if (o.compareNoCase(what->getName()) == 0)
				listed = TRUE;
		if (a.only ? !listed : listed)
			continue;
		return TRUE;
	}
	return FALSE;
}

namespace
{
struct PlaceQuery
{
	const ThingTemplate *what;
	AsciiString type;
	Coord3D pos;
	Bool ok;
};

void checkPlace(Object *obj, void *userData)
{
	PlaceQuery *q = static_cast<PlaceQuery *>(userData);
	if (q->ok || obj->isEffectivelyDead() || obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return;   // (Red Alert 3: a building gives no room to build until it has unpacked)
	static const NameKeyType key = NAMEKEY("RA3Buildability");
	const RA3Buildability *b = static_cast<const RA3Buildability *>(obj->findUpdateModule(key));
	if (b && b->allows(q->what, q->type, q->pos))
		q->ok = TRUE;
}
} // namespace

Bool RA3Buildability::canPlace(const ThingTemplate *what, const Coord3D &pos, const Player *player)
{
	const RA3BuildabilityModuleData *d = dataOf(what);
	if (!d || !player)
		return FALSE;
	PlaceQuery q = {what, d->m_placementType, pos, FALSE};
	player->iterateObjects(checkPlace, &q);
	return q.ok;
}

void RA3Buildability::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

void RA3Buildability::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}

void RA3Buildability::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

// --- RA3ConstructionQueue ------------------------------------------------------------------------

void RA3ConstructionQueueModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Queues", INI::parseAsciiStringVector, nullptr, offsetof(RA3ConstructionQueueModuleData, m_queues) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3ConstructionQueue::RA3ConstructionQueue( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	const std::vector<AsciiString> &queues = getRA3ConstructionQueueModuleData()->m_queues;
	m_slotCount = 0;
	for (size_t i = 0; i < queues.size() && m_slotCount < MAX_QUEUES; ++i)
	{
		m_slots[m_slotCount].queue = queues[i];
		m_slots[m_slotCount].what = nullptr;
		m_slots[m_slotCount].progress = 0;
		++m_slotCount;
	}
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

RA3ConstructionQueue::~RA3ConstructionQueue()
{
}

RA3ConstructionQueue *RA3ConstructionQueue::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3ConstructionQueue");
	return obj ? static_cast<RA3ConstructionQueue *>(obj->findUpdateModule(key)) : nullptr;
}

const char *RA3ConstructionQueue::start(const ThingTemplate *what)
{
	const RA3BuildabilityModuleData *d = RA3Buildability::dataOf(what);
	if (!what || !d)
		return "not a building";
	Slot *slot = nullptr;
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].queue.compareNoCase(d->m_queueType) == 0)
			slot = &m_slots[i];
	if (!slot)
		return "no queue for it";
	if (slot->what)
		return "its queue is busy";
	Object *yard = getObject();
	if (yard->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || yard->isDisabled())
		return "the yard is not working";
	if (!TheBuildAssistant->isPossibleToMakeUnit(yard, what))
		return "no command for it or a prerequisite missing";
	Player *player = yard->getControllingPlayer();
	const UnsignedInt cost = what->calcCostToBuild(player);
	if (cost > player->getMoney()->countMoney())
		return "not enough money";
	player->getMoney()->withdraw(cost);
	slot->what = what;
	slot->progress = 0;
	setWakeFrame(yard, UPDATE_SLEEP_NONE);
	return nullptr;
}

RA3ConstructionQueue::State RA3ConstructionQueue::stateOf(const ThingTemplate *what, Real *progress) const
{
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].what && what && m_slots[i].what->isEquivalentTo(what))
		{
			if (progress)
				*progress = m_slots[i].progress;
			return m_slots[i].progress >= 1.0f ? READY : BUILDING;
		}
	if (progress)
		*progress = 0;
	return NONE;
}

UpdateSleepTime RA3ConstructionQueue::update()
{
	Bool building = FALSE;
	Player *player = getObject()->getControllingPlayer();
	for (Int i = 0; i < m_slotCount; ++i)
	{
		Slot &s = m_slots[i];
		if (!s.what || s.progress >= 1.0f)
			continue;
		// (its BuildTime, slower at low power: ThingTemplate::calcTimeToBuild; none: at once)
		const Int frames = s.what->calcTimeToBuild(player);
		s.progress = frames <= 0 ? 1.0f : s.progress + 1.0f / frames;
		if (s.progress >= 1.0f)
			s.progress = 1.0f;
		else
			building = TRUE;
	}
	return building ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER;
}

const char *RA3ConstructionQueue::place(const ThingTemplate *what, const Coord3D &pos, Real angle, Object **placed)
{
	if (placed)
		*placed = nullptr;
	Slot *slot = nullptr;
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].what && what && m_slots[i].what->isEquivalentTo(what) && m_slots[i].progress >= 1.0f)
			slot = &m_slots[i];
	if (!slot)
		return "not built yet";
	Object *yard = getObject();
	Player *player = yard->getControllingPlayer();
	if (!RA3Buildability::canPlace(what, pos, player))
		return "not where the player may build";
	if (TheBuildAssistant->isLocationLegalToBuild(&pos, what, angle,
	                                              BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP,
	                                              yard, player) != LBC_OK)
		return "the ground is not free";
	// (as a dozer puts a building down: its place cleared -- shrubs gone, units told to move off --, under construction
	// from the start, so its power and the rest come when it is finished)
	TheBuildAssistant->clearForConstruction(what, &pos, angle, player);
	Object *obj = TheThingFactory->newObject(what, player->getDefaultTeam(), MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDER_CONSTRUCTION));
	obj->setProducer(yard);
	obj->setBuilder(yard);
	obj->setPosition(&pos);
	obj->setOrientation(angle);
	TheTerrainLogic->flattenTerrain(obj);
	Coord3D ground = pos;
	ground.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	obj->setPosition(&ground);
	TheAI->pathfinder()->addObjectToPathfindMap(obj);
	player->onStructureCreated(yard, obj);
	slot->what = nullptr;
	slot->progress = 0;
	if (RA3StructureUnpackUpdate *unpack = RA3StructureUnpackUpdate::of(obj))
		unpack->begin(yard);
	else
		RA3StructureUnpackUpdate::complete(obj, yard);
	if (placed)
		*placed = obj;
	return nullptr;
}

void RA3ConstructionQueue::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

/** Xfer method
	* Version Info:
	* 1: Initial version: each queue's building (its name) and how far it is */
void RA3ConstructionQueue::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferInt( &m_slotCount );
	for (Int i = 0; i < m_slotCount && i < MAX_QUEUES; ++i)
	{
		AsciiString name = m_slots[i].what ? m_slots[i].what->getName() : AsciiString::TheEmptyString;
		xfer->xferAsciiString( &m_slots[i].queue );
		xfer->xferAsciiString( &name );
		xfer->xferReal( &m_slots[i].progress );
		if (xfer->getXferMode() == XFER_LOAD)
			m_slots[i].what = name.isEmpty() ? nullptr : TheThingFactory->findTemplate(name);
	}
}

void RA3ConstructionQueue::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

// --- RA3StructureUnpackUpdate --------------------------------------------------------------------

void RA3StructureUnpackUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "UnpackTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3StructureUnpackUpdateModuleData, m_unpackTime) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3StructureUnpackUpdate::RA3StructureUnpackUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	m_active = FALSE;
	m_builder = INVALID_ID;
	m_frames = 0;
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

RA3StructureUnpackUpdate::~RA3StructureUnpackUpdate()
{
}

RA3StructureUnpackUpdate *RA3StructureUnpackUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3StructureUnpackUpdate");
	return obj ? static_cast<RA3StructureUnpackUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

void RA3StructureUnpackUpdate::begin(Object *builder, UnsignedInt frames)
{
	m_frames = frames;
	Object *obj = getObject();
	obj->setConstructionPercent(0.0f);
	if (BodyModuleInterface *body = obj->getBodyModule())
		body->internalChangeHealth(-body->getHealth() + 1.0f);
	obj->clearAndSetModelConditionFlags(MAKE_MODELCONDITION_MASK(MODELCONDITION_AWAITING_CONSTRUCTION),
	                                    MAKE_MODELCONDITION_MASK2(MODELCONDITION_PARTIALLY_CONSTRUCTED, MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED));
	m_active = TRUE;
	m_builder = builder ? builder->getID() : INVALID_ID;
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
}

UpdateSleepTime RA3StructureUnpackUpdate::update()
{
	if (!m_active)
		return UPDATE_SLEEP_FOREVER;
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	const UnsignedInt time = m_frames > 0 ? m_frames : getRA3StructureUnpackUpdateModuleData()->m_unpackTime;
	const Int frames = time > 0 ? (Int)time : 1;
	obj->setConstructionPercent(obj->getConstructionPercent() + 100.0f / frames);
	if (BodyModuleInterface *body = obj->getBodyModule())
		body->internalChangeHealth(body->getMaxHealth() / frames);
	if (obj->getConstructionPercent() < 100.0f)
		return UPDATE_SLEEP_NONE;
	m_active = FALSE;
	complete(obj, TheGameLogic->findObjectByID(m_builder));
	return UPDATE_SLEEP_FOREVER;
}

void RA3StructureUnpackUpdate::complete(Object *obj, Object *builder)
{
	obj->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDER_CONSTRUCTION));
	obj->clearModelConditionFlags(MAKE_MODELCONDITION_MASK3(MODELCONDITION_AWAITING_CONSTRUCTION,
	                                                        MODELCONDITION_PARTIALLY_CONSTRUCTED, MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED));
	obj->setConstructionPercent(CONSTRUCTION_COMPLETE);
	if (BodyModuleInterface *body = obj->getBodyModule())
		body->evaluateVisualCondition();
	if (Player *player = obj->getControllingPlayer())
	{
		player->onStructureConstructionComplete(builder, obj, FALSE);
		for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
			if (CreateModuleInterface *create = (*m)->getCreate())
				create->onBuildComplete();
	}
	obj->handlePartitionCellMaintenance();
	obj->updateUpgradeModules();
}

void RA3StructureUnpackUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

/** Xfer method
	* Version Info:
	* 1: Initial version: unpacking, who put it down, how long this time */
void RA3StructureUnpackUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_active );
	xfer->xferObjectID( &m_builder );
	xfer->xferUnsignedInt( &m_frames );
}

void RA3StructureUnpackUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
