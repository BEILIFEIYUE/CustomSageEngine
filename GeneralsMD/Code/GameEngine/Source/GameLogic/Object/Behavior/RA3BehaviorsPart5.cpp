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

// RA3BehaviorsPart5.cpp -- OpenCNC (Red Alert 3 & Uprising Behaviors Audit, Part 5)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#define DEFINE_DAMAGE_NAMES
#define DEFINE_DEATH_NAMES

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
#include "GameLogic/Module/RA3BehaviorsPart5.h"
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

namespace
{
void parseWeaponFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}
} // namespace

// =================================================================================================
// 1. RA3AddToLiftSpecialPower (AddObjectsToLiftUpdateSpecialPower, RAU 0x007D9010)
// =================================================================================================
void RA3AddToLiftSpecialPowerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	SpecialPowerModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "LiftObjectLinkID", INI::parseInt, nullptr, offsetof(RA3AddToLiftSpecialPowerModuleData, m_liftLinkId) },
		{ "StoreObjectsLinkID", INI::parseInt, nullptr, offsetof(RA3AddToLiftSpecialPowerModuleData, m_storeLinkId) },
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3AddToLiftSpecialPowerModuleData, m_radius) },
		{ "Filter", parseWeaponFilter, nullptr, offsetof(RA3AddToLiftSpecialPowerModuleData, m_filter) },
		{ "OCL", INI::parseObjectCreationList, nullptr, offsetof(RA3AddToLiftSpecialPowerModuleData, m_ocl) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3AddToLiftSpecialPower::RA3AddToLiftSpecialPower(Thing *thing, const ModuleData *moduleData)
	: SpecialPowerModule(thing, moduleData)
{
}

RA3AddToLiftSpecialPower::~RA3AddToLiftSpecialPower() {}

void RA3AddToLiftSpecialPower::executeAt(const Coord3D &center)
{
	const RA3AddToLiftSpecialPowerModuleData *d = getRA3AddToLiftSpecialPowerModuleData();
	Object *caster = getObject();
	if (!caster || caster->isEffectivelyDead())
		return;
	if (d->m_ocl)
		ObjectCreationList::create(d->m_ocl, caster, &center, &center, INVALID_ANGLE);

	RA3LiftObjectUpdate *liftMod = RA3LiftObjectUpdate::ofLink(caster, d->m_liftLinkId);
	if (!liftMod)
		return;

	Int liftedCount = 0;
	PartitionFilterAlive filterAlive;
	PartitionFilter *filters[] = { &filterAlive, nullptr };
	ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&center, d->m_radius, FROM_CENTER_2D, filters);
	MemoryPoolObjectHolder hold(iter);
	for (Object *u = iter->first(); u; u = iter->next())
	{
		if (u == caster || u->isEffectivelyDead() || u->isKindOf(KINDOF_STRUCTURE))
			continue;
		if (d->m_filter.isSet() && !d->m_filter.matches(u, caster))
			continue;
		liftMod->addAreaLifted(u);
		++liftedCount;
	}

	// RAU 0x007F8880: unpause/ready paired FlingStoredObjectsSpecialPower on caster
	if (liftedCount > 0)
	{
		for (BehaviorModule **m = caster->getBehaviorModules(); m && *m; ++m)
		{
			if (RA3FlingStoredSpecialPower *fling = dynamic_cast<RA3FlingStoredSpecialPower *>(*m))
			{
				if (fling->getLiftLinkId() == d->m_liftLinkId || fling->getStoreLinkId() == d->m_storeLinkId)
				{
					fling->pauseCountdown(FALSE);
					fling->setReadyFrame(TheGameLogic->getFrame());
				}
			}
		}
	}
}

void RA3AddToLiftSpecialPower::doSpecialPower(UnsignedInt commandOptions)
{
	if (getObject()->isDisabled())
		return;
	SpecialPowerModule::doSpecialPower(commandOptions);
	executeAt(*getObject()->getPosition());
}

void RA3AddToLiftSpecialPower::doSpecialPowerAtObject(Object *obj, UnsignedInt commandOptions)
{
	if (getObject()->isDisabled())
		return;
	SpecialPowerModule::doSpecialPowerAtObject(obj, commandOptions);
	executeAt(obj ? *obj->getPosition() : *getObject()->getPosition());
}

void RA3AddToLiftSpecialPower::doSpecialPowerAtLocation(const Coord3D *loc, Real angle, UnsignedInt commandOptions)
{
	if (getObject()->isDisabled())
		return;
	SpecialPowerModule::doSpecialPowerAtLocation(loc, angle, commandOptions);
	executeAt(loc ? *loc : *getObject()->getPosition());
}

void RA3AddToLiftSpecialPower::crc(Xfer *xfer) { SpecialPowerModule::crc(xfer); }
void RA3AddToLiftSpecialPower::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	SpecialPowerModule::xfer(xfer);
}
void RA3AddToLiftSpecialPower::loadPostProcess() { SpecialPowerModule::loadPostProcess(); }

// =================================================================================================
// 2. RA3FlingStoredSpecialPower (FlingStoredObjectsSpecialPower, RAU 0x007F3F60)
// =================================================================================================
void RA3FlingStoredSpecialPowerModuleData::parseObjectMap(INI *ini, void *, void *store, const void *)
{
	const char *src = ini->getNextToken();
	const char *dst = ini->getNextToken();
	if (src && dst)
		static_cast<std::vector<std::pair<AsciiString, AsciiString> > *>(store)->emplace_back(src, dst);
}

void RA3FlingStoredSpecialPowerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	SpecialPowerModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "LiftObjectLinkID", INI::parseInt, nullptr, offsetof(RA3FlingStoredSpecialPowerModuleData, m_liftLinkId) },
		{ "StoreObjectsLinkID", INI::parseInt, nullptr, offsetof(RA3FlingStoredSpecialPowerModuleData, m_storeLinkId) },
		{ "MinimumVelocity", INI::parseReal, nullptr, offsetof(RA3FlingStoredSpecialPowerModuleData, m_minVelocity) },
		{ "MaximumVelocity", INI::parseReal, nullptr, offsetof(RA3FlingStoredSpecialPowerModuleData, m_maxVelocity) },
		{ "ObjectMap", RA3FlingStoredSpecialPowerModuleData::parseObjectMap, nullptr, offsetof(RA3FlingStoredSpecialPowerModuleData, m_objectMap) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3FlingStoredSpecialPower::RA3FlingStoredSpecialPower(Thing *thing, const ModuleData *moduleData)
	: SpecialPowerModule(thing, moduleData)
{
}

RA3FlingStoredSpecialPower::~RA3FlingStoredSpecialPower() {}

void RA3FlingStoredSpecialPower::flingAllTo(const Coord3D &targetPos)
{
	const RA3FlingStoredSpecialPowerModuleData *d = getRA3FlingStoredSpecialPowerModuleData();
	Object *caster = getObject();
	if (!caster || caster->isEffectivelyDead())
		return;
	RA3LiftObjectUpdate *liftMod = RA3LiftObjectUpdate::ofLink(caster, d->m_liftLinkId);
	if (!liftMod)
		return;
	std::vector<ObjectID> ids;
	liftMod->takeAllLifted(ids);
	const Real loV = std::min(d->m_minVelocity, d->m_maxVelocity);
	const Real hiV = std::max(d->m_minVelocity, d->m_maxVelocity);

	for (ObjectID id : ids)
	{
		Object *victim = TheGameLogic->findObjectByID(id);
		if (!victim || victim->isEffectivelyDead())
			continue;

		// RAU 0x006FC2C0: optional <ObjectMap Source="..." Target="..."/> replacement before flinging
		const AsciiString &curName = victim->getTemplate()->getName();
		for (const auto &kv : d->m_objectMap)
		{
			if (curName.compareNoCase(kv.first) == 0)
			{
				if (const ThingTemplate *repTmpl = TheThingFactory->findTemplate(kv.second))
				{
					Team *tm = victim->getTeam();
					const Coord3D oldPos = *victim->getPosition();
					const Real oldOri = victim->getOrientation();
					const Real hpRatio = victim->getBodyModule() && victim->getBodyModule()->getMaxHealth() > 0.0f
						? (victim->getBodyModule()->getHealth() / victim->getBodyModule()->getMaxHealth())
						: 1.0f;
					const Real oldPurchasePrice = victim->getRA3PurchasePrice();
					Object *rep = TheThingFactory->newObject(repTmpl, tm);
					if (rep)
					{
						if (Object::ra3PurchasePriceOn())
							rep->setRA3PurchasePrice(oldPurchasePrice);
						rep->setPosition(&oldPos);
						rep->setOrientation(oldOri);
						if (BodyModuleInterface *rb = rep->getBodyModule())
							rb->internalChangeHealth((hpRatio - 1.0f) * rb->getMaxHealth());
						TheGameLogic->destroyObject(victim);
						victim = rep;
					}
				}
				break;
			}
		}

		// RAU 0x007F3F60: compute ballistic velocity toward targetPos with random speed in [MinimumVelocity, MaximumVelocity]
		const Real rawSpeed = loV < hiV ? GameLogicRandomValueReal(loV, hiV) : loV;
		const Real frameSpeed = std::max(5.0f, rawSpeed / (Real)LOGICFRAMES_PER_SECOND);
		RA3WeaponStatuses::set(victim, "FLUNG_INTO_AIR", TRUE);
		if (PhysicsBehavior *phys = victim->getPhysics())
		{
			phys->ra3SetReleaseHeldOnLand();
			if (!phys->ra3LaunchCurve(targetPos, 40.0f, frameSpeed, caster, nullptr))
			{
				Coord3D vel;
				vel.x = targetPos.x - victim->getPosition()->x;
				vel.y = targetPos.y - victim->getPosition()->y;
				const Real dist = std::max(1.0f, sqrtf(vel.x * vel.x + vel.y * vel.y));
				vel.x = vel.x / dist * frameSpeed;
				vel.y = vel.y / dist * frameSpeed;
				vel.z = 8.0f;
				phys->ra3LaunchWithVelocity(vel, caster, nullptr, TRUE);
			}
		}
		else
		{
			Coord3D land = targetPos;
			land.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(land.x, land.y) : land.z;
			if (TheTerrainLogic && Pathfinder::ra3LandingSurfaceKillOn())
			{
				Real waterZ = 0.0f;
				if (TheTerrainLogic->isUnderwater(land.x, land.y, &waterZ) && waterZ > land.z)
					land.z = waterZ;
			}
			victim->setPosition(&land);
			if (TheAI && !victim->isEffectivelyDead())
				TheAI->pathfinder()->ra3CheckLandingSurfaceOrKill(victim, caster ? caster->getID() : INVALID_ID, TRUE);
		}
	}
}

void RA3FlingStoredSpecialPower::doSpecialPower(UnsignedInt commandOptions)
{
	if (getObject()->isDisabled())
		return;
	SpecialPowerModule::doSpecialPower(commandOptions);
	flingAllTo(*getObject()->getPosition());
}

void RA3FlingStoredSpecialPower::doSpecialPowerAtObject(Object *obj, UnsignedInt commandOptions)
{
	if (getObject()->isDisabled())
		return;
	SpecialPowerModule::doSpecialPowerAtObject(obj, commandOptions);
	flingAllTo(obj ? *obj->getPosition() : *getObject()->getPosition());
}

void RA3FlingStoredSpecialPower::doSpecialPowerAtLocation(const Coord3D *loc, Real angle, UnsignedInt commandOptions)
{
	if (getObject()->isDisabled())
		return;
	SpecialPowerModule::doSpecialPowerAtLocation(loc, angle, commandOptions);
	flingAllTo(loc ? *loc : *getObject()->getPosition());
}

void RA3FlingStoredSpecialPower::crc(Xfer *xfer) { SpecialPowerModule::crc(xfer); }
void RA3FlingStoredSpecialPower::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	SpecialPowerModule::xfer(xfer);
}
void RA3FlingStoredSpecialPower::loadPostProcess() { SpecialPowerModule::loadPostProcess(); }

// =================================================================================================
// 3. RA3LureObjectsUpdate (LureObjectsUpdate, RAU 0x007FA1C0 / 0x007FA460 / 0x007F9150)
// =================================================================================================
void RA3LureObjectsUpdateModuleData::parseGuardOffset(INI *ini, void *, void *store, const void *)
{
	Coord3D c;
	INI::parseCoord3D(ini, nullptr, &c, nullptr);
	static_cast<std::vector<Coord3D> *>(store)->push_back(c);
}

void RA3LureObjectsUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "LureObjectLinkID", INI::parseInt, nullptr, offsetof(RA3LureObjectsUpdateModuleData, m_linkId) },
		{ "GuardRadiusMaxSqr", INI::parseReal, nullptr, offsetof(RA3LureObjectsUpdateModuleData, m_guardRadiusMaxSqr) },
		{ "GuardAttackRange", INI::parseReal, nullptr, offsetof(RA3LureObjectsUpdateModuleData, m_guardAttackRange) },
		{ "UpdateRate", INI::parseUnsignedInt, nullptr, offsetof(RA3LureObjectsUpdateModuleData, m_updateRate) },
		{ "GuardStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3LureObjectsUpdateModuleData, m_guardStatus) },
		{ "GuardMarkerObjectRef", INI::parseAsciiString, nullptr, offsetof(RA3LureObjectsUpdateModuleData, m_guardMarkerObject) },
		{ "GuardOffset", RA3LureObjectsUpdateModuleData::parseGuardOffset, nullptr, offsetof(RA3LureObjectsUpdateModuleData, m_guardOffsets) },
		{ "DisabledTypesToProcess", DisabledMaskType::parseFromINI, nullptr, offsetof(RA3LureObjectsUpdateModuleData, m_disabledTypesToProcess) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3LureObjectsUpdate::RA3LureObjectsUpdate(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

RA3LureObjectsUpdate::~RA3LureObjectsUpdate() {}

RA3LureObjectsUpdate *RA3LureObjectsUpdate::ofLink(const Object *obj, Int linkId)
{
	if (!obj)
		return nullptr;
	RA3LureObjectsUpdate *fallback = nullptr;
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
	{
		if (RA3LureObjectsUpdate *lu = dynamic_cast<RA3LureObjectsUpdate *>(*m))
		{
			if (!fallback)
				fallback = lu;
			if (lu->getLinkId() == linkId)
				return lu;
		}
	}
	return fallback;
}

void RA3LureObjectsUpdate::releaseEntry(LuredEntry &e)
{
	if (Object *marker = TheGameLogic->findObjectByID(e.markerId))
		TheGameLogic->destroyObject(marker);
	e.markerId = INVALID_ID;

	Object *v = TheGameLogic->findObjectByID(e.victimId);
	if (!v)
		return;

	const RA3LureObjectsUpdateModuleData *d = getRA3LureObjectsUpdateModuleData();
	for (const AsciiString &st : d->m_guardStatus)
	{
		if (RA3WeaponStatuses::statusIndex(st.str()) >= 0)
			RA3WeaponStatuses::set(v, st.str(), FALSE);
		const Int bit = ObjectStatusMaskType::getSingleBitFromName(st.str());
		if (bit >= 0)
			v->setStatus(MAKE_OBJECT_STATUS_MASK((ObjectStatusTypes)bit), FALSE);
	}
	RA3WeaponStatuses::set(v, "TEMPORARY_OWNER", FALSE);
	if (!v->isEffectivelyDead() && e.origTeam && v->getTeam() != e.origTeam)
	{
		v->defect(e.origTeam, 0);
		if (AIUpdateInterface *ai = v->getAI())
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
	}
}

void RA3LureObjectsUpdate::releaseAll()
{
	for (LuredEntry &e : m_lured)
		releaseEntry(e);
	m_lured.clear();
}

Bool RA3LureObjectsUpdate::addLuredVictim(Object *victim)
{
	Object *owner = getObject();
	const RA3LureObjectsUpdateModuleData *d = getRA3LureObjectsUpdateModuleData();
	if (!owner || owner->isEffectivelyDead() || !victim || victim->isEffectivelyDead() || victim == owner)
		return FALSE;
	if (victim->getTeam() == owner->getTeam())
		return FALSE;
	for (const LuredEntry &ex : m_lured)
		if (ex.victimId == victim->getID())
			return FALSE;

	const size_t maxSlots = d->m_guardOffsets.empty() ? 5 : d->m_guardOffsets.size();
	while (m_lured.size() >= maxSlots)
	{
		releaseEntry(m_lured.front());
		m_lured.erase(m_lured.begin());
	}

	LuredEntry entry;
	entry.victimId = victim->getID();
	entry.origTeam = victim->getTeam();
	victim->defect(owner->getTeam(), 0);
	RA3WeaponStatuses::set(victim, "TEMPORARY_OWNER", TRUE);
	for (const AsciiString &st : d->m_guardStatus)
	{
		if (RA3WeaponStatuses::statusIndex(st.str()) >= 0)
			RA3WeaponStatuses::set(victim, st.str(), TRUE);
		const Int bit = ObjectStatusMaskType::getSingleBitFromName(st.str());
		if (bit >= 0)
			victim->setStatus(MAKE_OBJECT_STATUS_MASK((ObjectStatusTypes)bit), TRUE);
	}

	if (!d->m_guardMarkerObject.isEmpty())
	{
		if (const ThingTemplate *mkTmpl = TheThingFactory->findTemplate(d->m_guardMarkerObject))
		{
			if (Object *mk = TheThingFactory->newObject(mkTmpl, owner->getTeam()))
			{
				mk->setPosition(victim->getPosition());
				entry.markerId = mk->getID();
			}
		}
	}

	m_lured.push_back(entry);
	setWakeFrame(owner, UPDATE_SLEEP(1));
	return TRUE;
}

UpdateSleepTime RA3LureObjectsUpdate::update()
{
	Object *owner = getObject();
	const RA3LureObjectsUpdateModuleData *d = getRA3LureObjectsUpdateModuleData();
	if (m_lured.empty())
		return UPDATE_SLEEP_FOREVER;

	// RAU 0x007FA1C0: if Yuriko dies or becomes disabled by an unprocessed disable type, release all lured units
	DisabledMaskType unhandledDis = owner->getDisabledFlags();
	unhandledDis.clear(d->m_disabledTypesToProcess);
	if (owner->isEffectivelyDead() || unhandledDis.any())
	{
		releaseAll();
		return UPDATE_SLEEP_FOREVER;
	}

	const Real c = DetMath::cos(owner->getOrientation());
	const Real s = DetMath::sin(owner->getOrientation());
	for (size_t i = 0; i < m_lured.size();)
	{
		Object *v = TheGameLogic->findObjectByID(m_lured[i].victimId);
		if (!v || v->isEffectivelyDead())
		{
			if (Object *mk = TheGameLogic->findObjectByID(m_lured[i].markerId))
				TheGameLogic->destroyObject(mk);
			m_lured.erase(m_lured.begin() + i);
			continue;
		}
		const Real dx = v->getPosition()->x - owner->getPosition()->x;
		const Real dy = v->getPosition()->y - owner->getPosition()->y;
		if (d->m_guardRadiusMaxSqr > 0.0f && (dx * dx + dy * dy) > d->m_guardRadiusMaxSqr)
		{
			releaseEntry(m_lured[i]);
			m_lured.erase(m_lured.begin() + i);
			continue;
		}
		if (Object *mk = TheGameLogic->findObjectByID(m_lured[i].markerId))
			mk->setPosition(v->getPosition());

		// Escort/guard formation slot around Yuriko
		if (AIUpdateInterface *ai = v->getAI())
		{
			if (!ai->isAttacking())
			{
				Coord3D off = { 30.0f, 0.0f, 0.0f };
				if (!d->m_guardOffsets.empty())
					off = d->m_guardOffsets[i % d->m_guardOffsets.size()];
				Coord3D goal;
				goal.x = owner->getPosition()->x + off.x * c - off.y * s;
				goal.y = owner->getPosition()->y + off.x * s + off.y * c;
				goal.z = owner->getPosition()->z;
				const Real gdx = goal.x - v->getPosition()->x, gdy = goal.y - v->getPosition()->y;
				if (gdx * gdx + gdy * gdy > 144.0f)
					RA3Orders::aiAttackMoveToPosition(ai, RA3Orders::ORIGIN_ABILITY, &goal, -1, CMD_FROM_AI);
			}
		}
		++i;
	}
	return m_lured.empty() ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP(std::max<UnsignedInt>(1, d->m_updateRate));
}

void RA3LureObjectsUpdate::onDelete()
{
	releaseAll();
	UpdateModule::onDelete();
}

void RA3LureObjectsUpdate::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
	UnsignedShort n = (UnsignedShort)m_lured.size();
	xfer->xferUnsignedShort(&n);
}
void RA3LureObjectsUpdate::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	UpdateModule::xfer(xfer);
	UnsignedShort count = (UnsignedShort)m_lured.size();
	xfer->xferUnsignedShort(&count);
	if (xfer->getXferMode() == XFER_LOAD)
		m_lured.resize(count);
	for (UnsignedShort i = 0; i < count; ++i)
	{
		xfer->xferObjectID(&m_lured[i].victimId);
		xfer->xferObjectID(&m_lured[i].markerId);
		TeamID tid = m_lured[i].origTeam ? m_lured[i].origTeam->getID() : TEAM_ID_INVALID;
		xfer->xferUser(&tid, sizeof(tid));
		if (xfer->getXferMode() == XFER_LOAD)
			m_lured[i].origTeam = (tid != TEAM_ID_INVALID && TheTeamFactory) ? TheTeamFactory->findTeamByID(tid) : nullptr;
	}
}
void RA3LureObjectsUpdate::loadPostProcess() { UpdateModule::loadPostProcess(); }

// =================================================================================================
// 4. RA3AddToLureSpecialPower (AddObjectsToLureUpdateSpecialPower, RAU 0x007FA760)
// =================================================================================================
void RA3AddToLureSpecialPowerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	SpecialPowerModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "LureObjectLinkID", INI::parseInt, nullptr, offsetof(RA3AddToLureSpecialPowerModuleData, m_lureLinkId) },
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3AddToLureSpecialPowerModuleData, m_radius) },
		{ "Filter", parseWeaponFilter, nullptr, offsetof(RA3AddToLureSpecialPowerModuleData, m_filter) },
		{ "OCL", INI::parseObjectCreationList, nullptr, offsetof(RA3AddToLureSpecialPowerModuleData, m_ocl) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3AddToLureSpecialPower::RA3AddToLureSpecialPower(Thing *thing, const ModuleData *moduleData)
	: SpecialPowerModule(thing, moduleData)
{
}

RA3AddToLureSpecialPower::~RA3AddToLureSpecialPower() {}

void RA3AddToLureSpecialPower::executeAt(const Coord3D &center, Object *explicitTarget)
{
	const RA3AddToLureSpecialPowerModuleData *d = getRA3AddToLureSpecialPowerModuleData();
	Object *caster = getObject();
	if (!caster || caster->isEffectivelyDead())
		return;
	if (d->m_ocl)
		ObjectCreationList::create(d->m_ocl, caster, &center, &center, INVALID_ANGLE);

	RA3LureObjectsUpdate *lureMod = RA3LureObjectsUpdate::ofLink(caster, d->m_lureLinkId);
	if (!lureMod)
		return;

	if (explicitTarget && d->m_radius <= 0.0f)
	{
		if (!d->m_filter.isSet() || d->m_filter.matches(explicitTarget, caster))
			lureMod->addLuredVictim(explicitTarget);
		return;
	}

	PartitionFilterAlive filterAlive;
	PartitionFilter *filters[] = { &filterAlive, nullptr };
	ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&center, std::max(1.0f, d->m_radius), FROM_CENTER_2D, filters);
	MemoryPoolObjectHolder hold(iter);
	for (Object *u = iter->first(); u; u = iter->next())
	{
		if (u == caster || u->isEffectivelyDead() || u->isKindOf(KINDOF_STRUCTURE))
			continue;
		if (d->m_filter.isSet() && !d->m_filter.matches(u, caster))
			continue;
		lureMod->addLuredVictim(u);
	}
}

void RA3AddToLureSpecialPower::doSpecialPower(UnsignedInt commandOptions)
{
	if (getObject()->isDisabled())
		return;
	SpecialPowerModule::doSpecialPower(commandOptions);
	executeAt(*getObject()->getPosition(), nullptr);
}

void RA3AddToLureSpecialPower::doSpecialPowerAtObject(Object *obj, UnsignedInt commandOptions)
{
	if (getObject()->isDisabled())
		return;
	SpecialPowerModule::doSpecialPowerAtObject(obj, commandOptions);
	executeAt(obj ? *obj->getPosition() : *getObject()->getPosition(), obj);
}

void RA3AddToLureSpecialPower::doSpecialPowerAtLocation(const Coord3D *loc, Real angle, UnsignedInt commandOptions)
{
	if (getObject()->isDisabled())
		return;
	SpecialPowerModule::doSpecialPowerAtLocation(loc, angle, commandOptions);
	executeAt(loc ? *loc : *getObject()->getPosition(), nullptr);
}

void RA3AddToLureSpecialPower::crc(Xfer *xfer) { SpecialPowerModule::crc(xfer); }
void RA3AddToLureSpecialPower::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	SpecialPowerModule::xfer(xfer);
}
void RA3AddToLureSpecialPower::loadPostProcess() { SpecialPowerModule::loadPostProcess(); }

// =================================================================================================
// 5. RA3ReactionFXOnDamage (ReactionFXOnDamage, RAU 0x007AAF80 / 0x007AB070 / 0x006E6630)
// =================================================================================================
void RA3ReactionFXOnDamageModuleData::parseTrigger(INI *ini, void *, void *store, const void *userData)
{
	TriggerEntry e;
	e.isHealing = (userData != nullptr);
	const char *thrTok = ini->getNextToken();
	const char *cdTok = ini->getNextToken();
	const char *rstTok = ini->getNextToken();
	const char *voiceTok = ini->getNextToken();
	const char *sndTok = ini->getNextToken();
	if (!thrTok || !cdTok || !rstTok || !voiceTok || !sndTok)
		return;
	e.percentDamagedThreshold = (Real)atof(thrTok);
	e.cooldownFrames = (UnsignedInt)atoi(cdTok);
	e.resetTimerWhenBlocked = atoi(rstTok) != 0;
	if (strcmp(voiceTok, "-") != 0)
		e.voiceName = voiceTok;
	if (strcmp(sndTok, "-") != 0)
		e.soundName = sndTok;
	e.sourceFilter.parse(ini);
	static_cast<std::vector<TriggerEntry> *>(store)->push_back(e);
}

void RA3ReactionFXOnDamageModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	DamageModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "DamageTrigger", RA3ReactionFXOnDamageModuleData::parseTrigger, nullptr, offsetof(RA3ReactionFXOnDamageModuleData, m_triggers) },
		{ "HealingTrigger", RA3ReactionFXOnDamageModuleData::parseTrigger, reinterpret_cast<const void *>(1), offsetof(RA3ReactionFXOnDamageModuleData, m_triggers) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3ReactionFXOnDamage::RA3ReactionFXOnDamage(Thing *thing, const ModuleData *moduleData)
	: DamageModule(thing, moduleData)
{
	m_readyFrames.assign(getRA3ReactionFXOnDamageModuleData()->m_triggers.size(), 0);
}

RA3ReactionFXOnDamage::~RA3ReactionFXOnDamage() {}

void RA3ReactionFXOnDamage::evaluate(Bool healing, const DamageInfo *damageInfo)
{
	if (!damageInfo)
		return;
	Object *owner = getObject();
	const BodyModuleInterface *body = owner ? owner->getBodyModule() : nullptr;
	if (!body || body->getMaxHealth() <= 0.0f)
		return;

	const Real maxHp = body->getMaxHealth();
	const Real curHp = body->getHealth();
	const Real prevHp = body->getPreviousHealth();
	const Real curPct = curHp / maxHp;
	const Real prevPct = prevHp / maxHp;
	const Object *src = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID);
	const UnsignedInt now = TheGameLogic->getFrame();
	const RA3ReactionFXOnDamageModuleData *d = getRA3ReactionFXOnDamageModuleData();

	for (size_t i = 0; i < d->m_triggers.size(); ++i)
	{
		const RA3ReactionFXOnDamageModuleData::TriggerEntry &t = d->m_triggers[i];
		if (t.isHealing != healing)
			continue;
		// RAU 0x006E6630: threshold 0 fires on any damage/heal; > 0 fires when health ratio crosses PercentDamagedThreshold
		if (t.percentDamagedThreshold > 0.0f)
		{
			if (!healing)
			{
				if (!(prevPct > t.percentDamagedThreshold && curPct <= t.percentDamagedThreshold))
					continue;
			}
			else
			{
				if (!(prevPct < t.percentDamagedThreshold && curPct >= t.percentDamagedThreshold))
					continue;
			}
		}
		if (t.sourceFilter.isSet() && src && !t.sourceFilter.matches(src, owner))
			continue;
		if (now < m_readyFrames[i])
		{
			if (t.resetTimerWhenBlocked)
				m_readyFrames[i] = now + t.cooldownFrames;
			continue;
		}
		m_readyFrames[i] = now + t.cooldownFrames;
		if (!t.soundName.isEmpty() && TheAudio)
		{
			AudioEventRTS ev(t.soundName, owner->getID());
			ev.setPosition(owner->getPosition());
			TheAudio->addAudioEvent(&ev);
		}
		if (!t.voiceName.isEmpty() && TheAudio)
		{
			const AudioEventRTS *perUnit = owner->getTemplate()->getPerUnitSound(t.voiceName);
			if (perUnit && !perUnit->getEventName().isEmpty())
			{
				AudioEventRTS ev = *perUnit;
				ev.setObjectID(owner->getID());
				ev.setPosition(owner->getPosition());
				TheAudio->addAudioEvent(&ev);
			}
		}
	}
}

void RA3ReactionFXOnDamage::onDamage(DamageInfo *damageInfo) { evaluate(FALSE, damageInfo); }
void RA3ReactionFXOnDamage::onHealing(DamageInfo *damageInfo) { evaluate(TRUE, damageInfo); }

void RA3ReactionFXOnDamage::crc(Xfer *xfer) { DamageModule::crc(xfer); }
void RA3ReactionFXOnDamage::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	DamageModule::xfer(xfer);
	UnsignedShort count = (UnsignedShort)m_readyFrames.size();
	xfer->xferUnsignedShort(&count);
	if (xfer->getXferMode() == XFER_LOAD)
		m_readyFrames.resize(count, 0);
	for (UnsignedShort i = 0; i < count; ++i)
		xfer->xferUnsignedInt(&m_readyFrames[i]);
}
void RA3ReactionFXOnDamage::loadPostProcess() { DamageModule::loadPostProcess(); }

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

// =================================================================================================
// 7. RA3DynamicsCollideBehavior (DamageDynamicsCollide, AudioDynamicsCollide, EnableDynamicsCollide)
// =================================================================================================
void RA3DynamicsCollideBehaviorModuleData::parseSoundBand(INI *ini, void *, void *store, const void *)
{
	const char *lo = ini->getNextToken();
	const char *hi = ini->getNextToken();
	const char *snd = ini->getNextToken();
	if (!lo || !hi || !snd)
		return;
	SoundBand b;
	b.minMagSqr = (Real)atof(lo);
	b.maxMagSqr = (Real)atof(hi);
	b.soundName = snd;
	static_cast<std::vector<SoundBand> *>(store)->push_back(b);
}

void RA3DynamicsCollideBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	CollideModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "HasDamage", INI::parseBool, nullptr, offsetof(RA3DynamicsCollideBehaviorModuleData, m_hasDamage) },
		{ "MaxMagnitude", INI::parseReal, nullptr, offsetof(RA3DynamicsCollideBehaviorModuleData, m_maxMagnitude) },
		{ "DamageAmount", INI::parseReal, nullptr, offsetof(RA3DynamicsCollideBehaviorModuleData, m_damageAmount) },
		{ "DamageRadius", INI::parseReal, nullptr, offsetof(RA3DynamicsCollideBehaviorModuleData, m_damageRadius) },
		{ "DamageType", INI::parseIndexList, DamageTypeFlags::getBitNames(), offsetof(RA3DynamicsCollideBehaviorModuleData, m_damageType) },
		{ "DeathType", INI::parseIndexList, TheDeathNames, offsetof(RA3DynamicsCollideBehaviorModuleData, m_deathType) },
		{ "KillSelfOnImpact", INI::parseBool, nullptr, offsetof(RA3DynamicsCollideBehaviorModuleData, m_killSelfOnImpact) },
		{ "DamageFilter", parseWeaponFilter, nullptr, offsetof(RA3DynamicsCollideBehaviorModuleData, m_damageFilter) },
		{ "HasAudio", INI::parseBool, nullptr, offsetof(RA3DynamicsCollideBehaviorModuleData, m_hasAudio) },
		{ "MinimumImpactVelocity", INI::parseReal, nullptr, offsetof(RA3DynamicsCollideBehaviorModuleData, m_minImpactVelocity) },
		{ "SoundBand", RA3DynamicsCollideBehaviorModuleData::parseSoundBand, nullptr, offsetof(RA3DynamicsCollideBehaviorModuleData, m_soundBands) },
		{ "EnableDynamicsOnCollide", INI::parseBool, nullptr, offsetof(RA3DynamicsCollideBehaviorModuleData, m_enableDynamicsOnCollide) },
		{ "Weight", INI::parseReal, nullptr, offsetof(RA3DynamicsCollideBehaviorModuleData, m_weight) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3DynamicsCollideBehavior::RA3DynamicsCollideBehavior(Thing *thing, const ModuleData *moduleData)
	: CollideModule(thing, moduleData)
{
}

RA3DynamicsCollideBehavior::~RA3DynamicsCollideBehavior() {}

void RA3DynamicsCollideBehavior::onCollide(Object *other, const Coord3D *, const Coord3D *)
{
	Object *obj = getObject();
	if (!obj || obj->isEffectivelyDead())
		return;
	const RA3DynamicsCollideBehaviorModuleData *d = getRA3DynamicsCollideBehaviorModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_lastImpactFrame == now)
		return;

	PhysicsBehavior *phys = obj->getPhysics();
	const Bool isFlung = RA3WeaponStatuses::isOn(obj, "FLUNG_INTO_AIR") || (phys && phys->ra3InFlight());

	// EnableDynamicsCollide (0x007900A0): simulated prop knocked away when hit by a moving vehicle/unit
	if (d->m_enableDynamicsOnCollide && !isFlung && other && !other->isKindOf(KINDOF_IMMOBILE) && !other->isKindOf(KINDOF_INFANTRY))
	{
		m_lastImpactFrame = now;
		if (phys)
		{
			Real dx = obj->getPosition()->x - other->getPosition()->x;
			Real dy = obj->getPosition()->y - other->getPosition()->y;
			const Real len = std::max(1.0f, sqrtf(dx * dx + dy * dy));
			Coord3D vel;
			vel.x = (dx / len) * 3.0f;
			vel.y = (dy / len) * 3.0f;
			vel.z = 2.0f;
			RA3WeaponStatuses::set(obj, "FLUNG_INTO_AIR", TRUE);
			phys->ra3LaunchWithVelocity(vel, other, nullptr, TRUE);
		}
		return;
	}

	if (!isFlung)
		return;

	m_lastImpactFrame = now;
	Real speed = phys ? phys->getVelocityMagnitude() * (Real)LOGICFRAMES_PER_SECOND : d->m_maxMagnitude;
	if (speed <= 0.0f)
		speed = d->m_maxMagnitude;

	// AudioDynamicsCollide (0x00718060)
	if (d->m_hasAudio && speed >= d->m_minImpactVelocity && TheAudio)
	{
		const Real magSqr = speed * speed;
		for (const RA3DynamicsCollideBehaviorModuleData::SoundBand &b : d->m_soundBands)
		{
			if (magSqr >= b.minMagSqr && magSqr <= b.maxMagSqr && !b.soundName.isEmpty())
			{
				AudioEventRTS ev(b.soundName, obj->getID());
				ev.setPosition(obj->getPosition());
				TheAudio->addAudioEvent(&ev);
				break;
			}
		}
	}

	// DamageDynamicsCollide (0x007E8CB0)
	if (d->m_hasDamage && d->m_damageAmount > 0.0f)
	{
		const Real maxMag = std::max(1.0f, d->m_maxMagnitude);
		const Real scale = std::min(speed, maxMag) / maxMag;
		DamageInfo dmg;
		dmg.in.m_damageType = d->m_damageType;
		dmg.in.m_deathType = d->m_deathType;
		dmg.in.m_sourceID = obj->getID();
		dmg.in.m_amount = d->m_damageAmount * scale;

		if (d->m_damageRadius > 0.0f)
		{
			PartitionFilterAlive filterAlive;
			PartitionFilter *filters[] = { &filterAlive, nullptr };
			ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj->getPosition(), d->m_damageRadius, FROM_CENTER_2D, filters);
			MemoryPoolObjectHolder hold(iter);
			for (Object *u = iter->first(); u; u = iter->next())
			{
				if (u == obj || u->isEffectivelyDead())
					continue;
				if (d->m_damageFilter.isSet() && !d->m_damageFilter.matches(u, obj))
					continue;
				u->attemptDamage(&dmg);
			}
		}
		else if (other && other != obj && !other->isEffectivelyDead())
		{
			if (!d->m_damageFilter.isSet() || d->m_damageFilter.matches(other, obj))
				other->attemptDamage(&dmg);
		}

		RA3WeaponStatuses::set(obj, "FLUNG_INTO_AIR", FALSE);
		if (d->m_killSelfOnImpact)
			obj->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
	}
	else if (other == nullptr)
	{
		RA3WeaponStatuses::set(obj, "FLUNG_INTO_AIR", FALSE);
	}
}

void RA3DynamicsCollideBehavior::crc(Xfer *xfer) { CollideModule::crc(xfer); }
void RA3DynamicsCollideBehavior::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	CollideModule::xfer(xfer);
	xfer->xferUnsignedInt(&m_lastImpactFrame);
}
void RA3DynamicsCollideBehavior::loadPostProcess() { CollideModule::loadPostProcess(); }

// =================================================================================================
// 8. RA3AttributeCrateCollide (AttributeCrateCollide, RandomCrateCollide, base CrateCollide)
// =================================================================================================
void RA3AttributeCrateCollideModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	CrateCollideModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Mode", INI::parseInt, nullptr, offsetof(RA3AttributeCrateCollideModuleData, m_mode) },
		{ "AttributeModifier", INI::parseAsciiString, nullptr, offsetof(RA3AttributeCrateCollideModuleData, m_attributeModifier) },
		{ "ApplyToSelf", INI::parseBool, nullptr, offsetof(RA3AttributeCrateCollideModuleData, m_applyToSelf) },
		{ "AllowAIPickup", INI::parseBool, nullptr, offsetof(RA3AttributeCrateCollideModuleData, m_allowAIPickup) },
		{ "AttributeCrateChance", INI::parseReal, nullptr, offsetof(RA3AttributeCrateCollideModuleData, m_attrChance) },
		{ "UnitCrateChance", INI::parseReal, nullptr, offsetof(RA3AttributeCrateCollideModuleData, m_unitChance) },
		{ "BombCrateChance", INI::parseReal, nullptr, offsetof(RA3AttributeCrateCollideModuleData, m_bombChance) },
		{ "HealCrateChance", INI::parseReal, nullptr, offsetof(RA3AttributeCrateCollideModuleData, m_healChance) },
		{ "MoneyCrateChance", INI::parseReal, nullptr, offsetof(RA3AttributeCrateCollideModuleData, m_moneyChance) },
		{ "ShroudCrateChance", INI::parseReal, nullptr, offsetof(RA3AttributeCrateCollideModuleData, m_shroudChance) },
		{ "VeterancyCrateChance", INI::parseReal, nullptr, offsetof(RA3AttributeCrateCollideModuleData, m_vetChance) },
		{ "RandomTemplates", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3AttributeCrateCollideModuleData, m_randomTemplates) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3AttributeCrateCollide::RA3AttributeCrateCollide(Thing *thing, const ModuleData *moduleData)
	: CrateCollide(thing, moduleData)
{
}

RA3AttributeCrateCollide::~RA3AttributeCrateCollide() {}

Bool RA3AttributeCrateCollide::isValidToExecute(const Object *other) const
{
	if (!CrateCollide::isValidToExecute(other))
		return FALSE;
	const RA3AttributeCrateCollideModuleData *d = getRA3AttributeCrateCollideModuleData();
	if (!d->m_allowAIPickup && other->getControllingPlayer() && other->getControllingPlayer()->getPlayerType() != PLAYER_HUMAN)
		return FALSE;
	return TRUE;
}

Bool RA3AttributeCrateCollide::executeCrateBehavior(Object *other)
{
	const RA3AttributeCrateCollideModuleData *d = getRA3AttributeCrateCollideModuleData();
	if (d->m_mode == RA3AttributeCrateCollideModuleData::MODE_ATTRIBUTE_CRATE)
	{
		Object *target = d->m_applyToSelf ? getObject() : other;
		if (target && !d->m_attributeModifier.isEmpty())
			if (RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(target))
				pool->add(d->m_attributeModifier);
		return TRUE;
	}
	if (d->m_mode == RA3AttributeCrateCollideModuleData::MODE_RANDOM_CRATE)
	{
		const char *crateOld = GGC_LOGIC_ENV("GGC_RA3_CRATE_PARITY_OLD");
		const Bool ra3Crate = TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(crateOld != nullptr && crateOld[0] == '1');
		const Real chances[7] = {
			d->m_attrChance, d->m_unitChance, d->m_bombChance, d->m_healChance,
			d->m_moneyChance, d->m_shroudChance, d->m_vetChance
		};
		Real total = 0.0f;
		for (int i = 0; i < 7; ++i)
			total += std::max(0.0f, chances[i]);
		int chosen = ra3Crate ? 1 : 4; // 7B20C0: default UnitCrate (1) when all weights are 0; old: MoneyCrate (4)
		if (total > 0.0f)
		{
			Real roll = GameLogicRandomValueReal(0.0f, total);
			for (int i = 0; i < 7; ++i)
			{
				roll -= std::max(0.0f, chances[i]);
				if (ra3Crate ? (roll < 0.0f) : (roll <= 0.0f))
				{
					chosen = i;
					break;
				}
			}
		}
		if (chosen >= 0 && (size_t)chosen < d->m_randomTemplates.size())
		{
			if (const ThingTemplate *tmpl = TheThingFactory->findTemplate(d->m_randomTemplates[chosen]))
			{
				Team *spawnTeam = (ra3Crate && other && other->getControllingPlayer())
					? other->getControllingPlayer()->getDefaultTeam()
					: getObject()->getTeam();
				if (Object *spawned = TheThingFactory->newObject(tmpl, spawnTeam))
				{
					spawned->setPosition(getObject()->getPosition());
					if (ra3Crate)
					{
						for (BehaviorModule **m = spawned->getBehaviorModules(); m && *m; ++m)
						{
							if (CollideModuleInterface *cm = (*m)->getCollide())
							{
								if (CrateCollide *cc = dynamic_cast<CrateCollide *>(*m))
								{
									cc->ra3ExecuteDirect(other);
									break;
								}
								(void)cm;
							}
						}
						TheGameLogic->destroyObject(spawned);
					}
					else
					{
						spawned->onCollide(other, getObject()->getPosition(), nullptr);
					}
				}
			}
		}
		return TRUE;
	}
	// MODE_BASE_CRATE (e.g. BombCrate -> ExecuteFX + KillOnPickup triggers CreateObjectDie / FireWeaponWhenDead!)
	if (d->m_killOnPickup)
	{
		getObject()->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
		return FALSE; // already killed cleanly so DieModules fire!
	}
	return TRUE;
}

void RA3AttributeCrateCollide::crc(Xfer *xfer) { CrateCollide::crc(xfer); }
void RA3AttributeCrateCollide::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	CrateCollide::xfer(xfer);
}
void RA3AttributeCrateCollide::loadPostProcess() { CrateCollide::loadPostProcess(); }

// =================================================================================================
// 9. RA3SpawnCrateUpdate (SpawnCrateUpdate, RAU 0x00784600 / 0x007849C0)
// =================================================================================================
void RA3SpawnCrateUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "MaxCrates", INI::parseInt, nullptr, offsetof(RA3SpawnCrateUpdateModuleData, m_maxCrates) },
		{ "CreateFrequency", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SpawnCrateUpdateModuleData, m_createFrequency) },
		{ "CrateLifetime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SpawnCrateUpdateModuleData, m_crateLifetime) },
		{ "MapExclusionMargin", INI::parseReal, nullptr, offsetof(RA3SpawnCrateUpdateModuleData, m_mapExclusionMargin) },
		{ "BlockingUnitRange", INI::parseReal, nullptr, offsetof(RA3SpawnCrateUpdateModuleData, m_blockingUnitRange) },
		{ "BlockingStartPositionRange", INI::parseReal, nullptr, offsetof(RA3SpawnCrateUpdateModuleData, m_blockingStartRange) },
		{ "DeleteExpiredCrates", INI::parseBool, nullptr, offsetof(RA3SpawnCrateUpdateModuleData, m_deleteExpiredCrates) },
		{ "CrateList", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SpawnCrateUpdateModuleData, m_crateList) },
		{ "BlockingFilter", parseWeaponFilter, nullptr, offsetof(RA3SpawnCrateUpdateModuleData, m_blockingFilter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3SpawnCrateUpdate::RA3SpawnCrateUpdate(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	const UnsignedInt freq = std::max<UnsignedInt>(1, getRA3SpawnCrateUpdateModuleData()->m_createFrequency);
	setWakeFrame(getObject(), UPDATE_SLEEP(freq));
}

RA3SpawnCrateUpdate::~RA3SpawnCrateUpdate() {}

UpdateSleepTime RA3SpawnCrateUpdate::update()
{
	const RA3SpawnCrateUpdateModuleData *d = getRA3SpawnCrateUpdateModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt freq = std::max<UnsignedInt>(1, d->m_createFrequency);
	const char *crateOld = GGC_LOGIC_ENV("GGC_RA3_CRATE_PARITY_OLD");
	const Bool ra3Crate = TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(crateOld != nullptr && crateOld[0] == '1');

	for (size_t i = 0; i < m_crates.size();)
	{
		Object *c = TheGameLogic->findObjectByID(m_crates[i].id);
		if (!c || c->isEffectivelyDead())
		{
			m_crates.erase(m_crates.begin() + i);
			continue;
		}
		const Bool expired = ra3Crate ? (now > m_crates[i].expireFrame) : (now >= m_crates[i].expireFrame);
		if (d->m_deleteExpiredCrates && m_crates[i].expireFrame != 0 && expired)
		{
			TheGameLogic->destroyObject(c);
			m_crates.erase(m_crates.begin() + i);
			continue;
		}
		++i;
	}

	if (!d->m_crateList.empty() && (Int)m_crates.size() < d->m_maxCrates && TheTerrainLogic)
	{
		Region3D extent;
		TheTerrainLogic->getExtent(&extent);
		const Real minX = extent.lo.x + d->m_mapExclusionMargin;
		const Real maxX = extent.hi.x - d->m_mapExclusionMargin;
		const Real minY = extent.lo.y + d->m_mapExclusionMargin;
		const Real maxY = extent.hi.y - d->m_mapExclusionMargin;
		if (maxX > minX && maxY > minY)
		{
			if (ra3Crate)
			{
				// OpenCNC (Phase 1B-3: 773890 / 7736F0, E1 + E2) draw (x, y) first, validate passable ground cell + start pos + units;
				// blocked -> retry next frame (return 1) without consuming CrateList draw
				Coord3D pos;
				pos.x = GameLogicRandomValueReal(minX, maxX);
				pos.y = GameLogicRandomValueReal(minY, maxY);
				pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
				Bool blocked = FALSE;
				if (TheAI && TheAI->pathfinder())
				{
					Coord3D cellCtr;
					if (!TheAI->pathfinder()->ra3NearestStand20(LOCOMOTORSURFACE_GROUND, 1u, pos, 0.0f, cellCtr))
						blocked = TRUE;
				}
				else if (TheTerrainLogic->isCliffCell(pos.x, pos.y) || TheTerrainLogic->isUnderwater(pos.x, pos.y))
				{
					blocked = TRUE;
				}
				if (!blocked && d->m_blockingStartRange > 0.0f)
				{
					const Real minSq = d->m_blockingStartRange * d->m_blockingStartRange;
					for (Int sp = 1; sp <= 16; ++sp)
					{
						AsciiString wpName;
						wpName.format("Player_%d_Start", sp);
						if (const Waypoint *wp = TheTerrainLogic->getWaypointByName(wpName))
						{
							const Coord3D *wpos = wp->getLocation();
							const Real dx = wpos->x - pos.x, dy = wpos->y - pos.y, dz = wpos->z - pos.z;
							if (dx * dx + dy * dy + dz * dz < minSq)
							{
								blocked = TRUE;
								break;
							}
						}
					}
				}
				if (!blocked && d->m_blockingUnitRange > 0.0f)
				{
					PartitionFilterAlive filterAlive;
					PartitionFilter *filters[] = { &filterAlive, nullptr };
					ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&pos, d->m_blockingUnitRange, FROM_CENTER_2D, filters);
					MemoryPoolObjectHolder hold(iter);
					for (Object *u = iter->first(); u; u = iter->next())
					{
						if (!d->m_blockingFilter.isSet() || d->m_blockingFilter.matches(u, getObject()))
						{
							blocked = TRUE;
							break;
						}
					}
				}
				if (blocked)
					return UPDATE_SLEEP(1);
				const Int idx = GameLogicRandomValue(0, (Int)d->m_crateList.size() - 1);
				if (const ThingTemplate *tmpl = TheThingFactory->findTemplate(d->m_crateList[idx]))
				{
					if (Object *cr = TheThingFactory->newObject(tmpl, getObject()->getTeam()))
					{
						cr->setPosition(&pos);
						cr->setOrientation(GameLogicRandomValueReal(0.0f, 2.0f * PI));
						SpawnedCrate sc;
						sc.id = cr->getID();
						sc.expireFrame = d->m_crateLifetime > 0 ? (now + d->m_crateLifetime) : 0;
						m_crates.push_back(sc);
					}
				}
				return UPDATE_SLEEP(freq);
			}
			const Int idx = GameLogicRandomValue(0, (Int)d->m_crateList.size() - 1);
			if (const ThingTemplate *tmpl = TheThingFactory->findTemplate(d->m_crateList[idx]))
			{
				Coord3D pos;
				pos.x = GameLogicRandomValueReal(minX, maxX);
				pos.y = GameLogicRandomValueReal(minY, maxY);
				pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
				Bool blocked = FALSE;
				if (d->m_blockingUnitRange > 0.0f)
				{
					PartitionFilterAlive filterAlive;
					PartitionFilter *filters[] = { &filterAlive, nullptr };
					ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&pos, d->m_blockingUnitRange, FROM_CENTER_2D, filters);
					MemoryPoolObjectHolder hold(iter);
					for (Object *u = iter->first(); u; u = iter->next())
					{
						if (!d->m_blockingFilter.isSet() || d->m_blockingFilter.matches(u, getObject()))
						{
							blocked = TRUE;
							break;
						}
					}
				}
				if (!blocked)
				{
					if (Object *cr = TheThingFactory->newObject(tmpl, getObject()->getTeam()))
					{
						cr->setPosition(&pos);
						SpawnedCrate sc;
						sc.id = cr->getID();
						sc.expireFrame = d->m_crateLifetime > 0 ? (now + d->m_crateLifetime) : 0;
						m_crates.push_back(sc);
					}
				}
			}
		}
	}
	return UPDATE_SLEEP(freq);
}

void RA3SpawnCrateUpdate::crc(Xfer *xfer) { UpdateModule::crc(xfer); }
void RA3SpawnCrateUpdate::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	UpdateModule::xfer(xfer);
	UnsignedShort count = (UnsignedShort)m_crates.size();
	xfer->xferUnsignedShort(&count);
	if (xfer->getXferMode() == XFER_LOAD)
		m_crates.resize(count);
	for (UnsignedShort i = 0; i < count; ++i)
	{
		xfer->xferObjectID(&m_crates[i].id);
		xfer->xferUnsignedInt(&m_crates[i].expireFrame);
	}
}
void RA3SpawnCrateUpdate::loadPostProcess() { UpdateModule::loadPostProcess(); }

// =================================================================================================
// 10. RA3DistributeEnergyBehavior (DistributeEnergyToAlliesBehavior, RAU 0x007C18C0 / 0x006E39B0)
// =================================================================================================
void RA3DistributeEnergyBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	CreateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "ComradePercentage", INI::parsePercentToReal, nullptr, offsetof(RA3DistributeEnergyBehaviorModuleData, m_comradePercentage) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3DistributeEnergyBehavior::RA3DistributeEnergyBehavior(Thing *thing, const ModuleData *moduleData)
	: CreateModule(thing, moduleData)
{
}

RA3DistributeEnergyBehavior::~RA3DistributeEnergyBehavior() {}

void RA3DistributeEnergyBehavior::revokeAll()
{
	if (!ThePlayerList)
		return;
	for (const auto &kv : m_granted)
	{
		if (Player *ally = ThePlayerList->getNthPlayer(kv.first))
			if (Energy *en = ally->getEnergy())
				en->adjustPower(kv.second, FALSE);
	}
	m_granted.clear();
}

void RA3DistributeEnergyBehavior::grantToAlliesOf(Player *owner)
{
	revokeAll();
	if (!owner || !ThePlayerList || owner == ThePlayerList->getNeutralPlayer())
		return;
	const char *infOld = GGC_LOGIC_ENV("GGC_RA3_INFILTRATE_HELPER_OLD");
	const Bool ra3Inf = TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(infOld != nullptr && infOld[0] == '1');
	const Int baseProd = getObject()->getTemplate()->getEnergyProduction();
	const Int bonus = ra3Inf
		? (Int)((Real)baseProd * getRA3DistributeEnergyBehaviorModuleData()->m_comradePercentage)
		: (Int)floorf((Real)baseProd * getRA3DistributeEnergyBehaviorModuleData()->m_comradePercentage + 0.5f);
	if (bonus <= 0)
		return;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (!p || p == owner || p == ThePlayerList->getNeutralPlayer())
			continue;
		const Bool isAlly = owner->getRelationship(p->getDefaultTeam()) == ALLIES &&
			(!ra3Inf || p->getRelationship(owner->getDefaultTeam()) == ALLIES);
		if (isAlly)
		{
			if (Energy *en = p->getEnergy())
			{
				en->adjustPower(bonus, TRUE);
				m_granted.emplace_back(i, bonus);
			}
		}
	}
}

void RA3DistributeEnergyBehavior::onBuildComplete()
{
	if (!shouldDoOnBuildComplete())
		return;
	CreateModule::onBuildComplete();
	grantToAlliesOf(getObject()->getControllingPlayer());
}

void RA3DistributeEnergyBehavior::onCapture(Player *, Player *newOwner)
{
	grantToAlliesOf(newOwner);
}

void RA3DistributeEnergyBehavior::onDelete()
{
	revokeAll();
	CreateModule::onDelete();
}

void RA3DistributeEnergyBehavior::crc(Xfer *xfer) { CreateModule::crc(xfer); }
void RA3DistributeEnergyBehavior::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	CreateModule::xfer(xfer);
	UnsignedShort count = (UnsignedShort)m_granted.size();
	xfer->xferUnsignedShort(&count);
	if (xfer->getXferMode() == XFER_LOAD)
		m_granted.resize(count);
	for (UnsignedShort i = 0; i < count; ++i)
	{
		xfer->xferInt(&m_granted[i].first);
		xfer->xferInt(&m_granted[i].second);
	}
}
void RA3DistributeEnergyBehavior::loadPostProcess() { CreateModule::loadPostProcess(); }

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

// =================================================================================================
// 12. RA3SelectiveVisibilityBehavior (SelectiveVisibilityBehavior, RAU 0x00730750 / 0x00716E90)
// =================================================================================================
void RA3SelectiveVisibilityBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "AllowedMask", INI::parseUnsignedInt, nullptr, offsetof(RA3SelectiveVisibilityBehaviorModuleData, m_allowedMask) },
		{ "UpdateRate", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SelectiveVisibilityBehaviorModuleData, m_updateRate) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3SelectiveVisibilityBehavior::RA3SelectiveVisibilityBehavior(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

RA3SelectiveVisibilityBehavior::~RA3SelectiveVisibilityBehavior() {}

UpdateSleepTime RA3SelectiveVisibilityBehavior::update()
{
	const RA3SelectiveVisibilityBehaviorModuleData *d = getRA3SelectiveVisibilityBehaviorModuleData();
	Object *obj = getObject();
	Drawable *draw = obj ? obj->getDrawable() : nullptr;
	if (draw && ThePlayerList)
	{
		const Player *localPlayer = ThePlayerList->getLocalPlayer();
		const Player *ownerPlayer = obj->getControllingPlayer();
		if (localPlayer && ownerPlayer)
		{
			UnsignedInt bit = 0;
			if (localPlayer == ownerPlayer)
				bit = (1u << 0) | (1u << 3); // ALLIES | SAME_PLAYER
			else
			{
				const Relationship rel = ownerPlayer->getRelationship(localPlayer->getDefaultTeam());
				if (rel == ALLIES)
					bit = (1u << 0);
				else if (rel == ENEMIES)
					bit = (1u << 1);
				else
					bit = (1u << 2);
			}
			draw->setDrawableHidden((d->m_allowedMask & bit) == 0);
		}
	}
	return UPDATE_SLEEP(std::max<UnsignedInt>(1, d->m_updateRate));
}

void RA3SelectiveVisibilityBehavior::crc(Xfer *xfer) { UpdateModule::crc(xfer); }
void RA3SelectiveVisibilityBehavior::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	UpdateModule::xfer(xfer);
}
void RA3SelectiveVisibilityBehavior::loadPostProcess() { UpdateModule::loadPostProcess(); }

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

// =================================================================================================
// 14. RA3AudioLoopUpgrade (AudioLoopUpgrade, RAU 0x006EB1C0 / 0x006EB2C0)
// =================================================================================================
void RA3AudioLoopUpgradeModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpgradeModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SoundToPlay", INI::parseAsciiString, nullptr, offsetof(RA3AudioLoopUpgradeModuleData, m_soundToPlay) },
		{ "KillAfterMS", INI::parseUnsignedInt, nullptr, offsetof(RA3AudioLoopUpgradeModuleData, m_killAfterMS) },
		{ "KillOnDeath", INI::parseBool, nullptr, offsetof(RA3AudioLoopUpgradeModuleData, m_killOnDeath) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3AudioLoopUpgrade::RA3AudioLoopUpgrade(Thing *thing, const ModuleData *moduleData)
	: UpgradeModule(thing, moduleData)
{
}

RA3AudioLoopUpgrade::~RA3AudioLoopUpgrade()
{
	stopSound();
}

void RA3AudioLoopUpgrade::stopSound()
{
	if (m_playingHandle != 0 && TheAudio)
	{
		TheAudio->removeAudioEvent(m_playingHandle);
		m_playingHandle = 0;
	}
}

void RA3AudioLoopUpgrade::upgradeImplementation()
{
	const RA3AudioLoopUpgradeModuleData *d = getRA3AudioLoopUpgradeModuleData();
	stopSound();
	if (!d->m_soundToPlay.isEmpty() && TheAudio)
	{
		AudioEventRTS ev(d->m_soundToPlay, getObject()->getID());
		ev.setPosition(getObject()->getPosition());
		m_playingHandle = TheAudio->addAudioEvent(&ev);
	}
}

void RA3AudioLoopUpgrade::ra3UndoUpgrade()
{
	stopSound();
}

void RA3AudioLoopUpgrade::onDelete()
{
	if (getRA3AudioLoopUpgradeModuleData()->m_killOnDeath)
		stopSound();
	UpgradeModule::onDelete();
}

void RA3AudioLoopUpgrade::crc(Xfer *xfer) { UpgradeModule::crc(xfer); }
void RA3AudioLoopUpgrade::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	UpgradeModule::xfer(xfer);
}
void RA3AudioLoopUpgrade::loadPostProcess() { UpgradeModule::loadPostProcess(); }

// =================================================================================================
// 15. RA3ActivatePowerOnCreate (ActivateSpecialPowerOnCreate, RAU 0x007200D0)
// =================================================================================================
void RA3ActivatePowerOnCreateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	CreateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate", INI::parseSpecialPowerTemplate, nullptr, offsetof(RA3ActivatePowerOnCreateModuleData, m_specialPowerTemplate) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3ActivatePowerOnCreate::RA3ActivatePowerOnCreate(Thing *thing, const ModuleData *moduleData)
	: CreateModule(thing, moduleData)
{
}

RA3ActivatePowerOnCreate::~RA3ActivatePowerOnCreate() {}

void RA3ActivatePowerOnCreate::onBuildComplete()
{
	if (!shouldDoOnBuildComplete())
		return;
	CreateModule::onBuildComplete();
	const SpecialPowerTemplate *sp = getRA3ActivatePowerOnCreateModuleData()->m_specialPowerTemplate;
	Object *obj = getObject();
	if (sp && obj)
	{
		if (SpecialPowerModuleInterface *spm = obj->getSpecialPowerModule(sp))
			spm->doSpecialPower(0);
	}
}

void RA3ActivatePowerOnCreate::crc(Xfer *xfer) { CreateModule::crc(xfer); }
void RA3ActivatePowerOnCreate::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	CreateModule::xfer(xfer);
}
void RA3ActivatePowerOnCreate::loadPostProcess() { CreateModule::loadPostProcess(); }
