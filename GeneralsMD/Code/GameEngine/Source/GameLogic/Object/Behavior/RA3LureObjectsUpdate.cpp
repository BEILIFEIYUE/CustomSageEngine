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

#include "GameLogic/Module/RA3LureObjectsUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
#include "GameLogic/RA3Locomotor.h"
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
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3LiftObjectUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/ToppleUpdate.h"
#include "GameLogic/Object.h"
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

/// 0x6E9DF0: the first with that link; link 0: the first one
RA3LureObjectsUpdate *RA3LureObjectsUpdate::ofLink(const Object *obj, Int linkId)
{
	if (!obj)
		return nullptr;
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if (RA3LureObjectsUpdate *lu = dynamic_cast<RA3LureObjectsUpdate *>(*m))
			if (linkId == 0 || lu->getLinkId() == linkId)
				return lu;
	return nullptr;
}

/// 0x721440: the place of the one in that slot; none for a slot too many
Coord3D RA3LureObjectsUpdate::guardOffset(size_t slot) const
{
	const std::vector<Coord3D> &offsets = getRA3LureObjectsUpdateModuleData()->m_guardOffsets;
	if (slot < offsets.size())
		return offsets[slot];
	Coord3D none;
	none.zero();
	return none;
}

/// CSE_RAU_LURE_HOME_OLD=1: an ability goes on, and those in him stay
static Bool lureHomeOld()
{
	const char *old = CSE_LOGIC_ENV("CSE_RAU_LURE_HOME_OLD");
	return old != nullptr && old[0] == '1';
}

/// 0x7F9150: let go: its own team again (0x7F7DF0), GuardStatus off, its own speed, no place, idle; its marker destroyed. The others
/// then take the places in order (0x753430)
void RA3LureObjectsUpdate::releaseEntry(size_t index)
{
	const LuredEntry e = m_lured[index];
	std::vector<ObjectID> inside;	// (0x7F7DF0, its container's +244: 7D3B10 of 1.12) who is in him and was lured
	const RA3LureObjectsUpdateModuleData *d = getRA3LureObjectsUpdateModuleData();
	if (Object *v = TheGameLogic->findObjectByID(e.victimId))
	{
		if (RA3WeaponStatuses::isOn(v, "TEMPORARILY_DEFECTED"))
		{
			RA3WeaponStatuses::set(v, "TEMPORARILY_DEFECTED", FALSE);
			if (e.tookTeam)
				v->restoreOriginalTeam();
			if (!lureHomeOld())
			{
				if (v->getContain() != nullptr && v->getContain()->getContainedItemsList() != nullptr)
					for (const Object *rider : *v->getContain()->getContainedItemsList())
						inside.push_back(rider->getID());
				// (0x73BE40 when status 73 is on)
				if (v->getAI() != nullptr && RA3WeaponStatuses::isOn(v, "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING"))
				{
					RA3SpecialAbilityUpdate::ra3CancelForFreeze(v);
					RA3ToggleAbilityUpdate::ra3FlowCancelForFreeze(v);
				}
			}
		}
		for (const AsciiString &st : d->m_guardStatus)
			RA3WeaponStatuses::setByData(v, st.str(), FALSE);
		if (AIUpdateInterface *ai = v->getAI())
		{
			RA3AIUpdateInterface *ra3 = RA3AIUpdateInterface::fromAI(ai);
			if (RA3Locomotor *loco = ra3->getRA3CurLocomotor())
				loco->setRAUSpeedOverride(-1.0f);
			Coord3D none;
			none.zero();
			ra3->setRAUGuardOffset(none);
			if (!v->isEffectivelyDead())
				RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_PLAYER);
		}
	}
	if (Object *marker = TheGameLogic->findObjectByID(e.markerId))
		TheGameLogic->destroyObject(marker);
	m_lured.erase(m_lured.begin() + index);
	for (size_t i = 0; i < m_lured.size(); ++i)
		if (Object *o = TheGameLogic->findObjectByID(m_lured[i].victimId))
			if (AIUpdateInterface *ai = o->getAI())
				if (i < d->m_guardOffsets.size())
					RA3AIUpdateInterface::fromAI(ai)->setRAUGuardOffset(guardOffset(i));
	for (const ObjectID id : inside)
		if (Object *rider = TheGameLogic->findObjectByID(id))
			sendHome(rider);
}

Bool RA3LureObjectsUpdate::isLured(const Object *unit)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_DEFECTOR_HOME_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1') && RA3WeaponStatuses::isOn(unit, "TEMPORARILY_DEFECTED");
}

void RA3LureObjectsUpdate::sendHome(Object *unit)
{
	if (!isLured(unit))
		return;
	for (Object *obj = TheGameLogic->getFirstObject(); obj != nullptr; obj = obj->getNextObject())
		for (BehaviorModule **m = obj->getBehaviorModules(); m != nullptr && *m != nullptr; ++m)
			if (RA3LureObjectsUpdate *lure = dynamic_cast<RA3LureObjectsUpdate *>(*m))
				for (size_t i = 0; i < lure->m_lured.size(); ++i)
					if (lure->m_lured[i].victimId == unit->getID())
					{
						lure->releaseEntry(i);
						return;
					}
	RA3WeaponStatuses::set(unit, "TEMPORARILY_DEFECTED", FALSE);
	unit->restoreOriginalTeam();
}

void RA3LureObjectsUpdate::releaseAll()
{
	while (!m_lured.empty())
		releaseEntry(0);
}

/// 0x7FA460. Not the original's 0x701DA0 (status 125: a SpiderHoleUpdate's toggle switched off): no unit it can take has one
void RA3LureObjectsUpdate::addLuredVictim(Object *victim)
{
	Object *owner = getObject();
	const RA3LureObjectsUpdateModuleData *d = getRA3LureObjectsUpdateModuleData();
	if (!victim || victim == owner)
		return;
	for (const LuredEntry &ex : m_lured)
		if (ex.victimId == victim->getID())
			return;
	AIUpdateInterface *ai = victim->getAI();
	if (!ai)
		return;

	LuredEntry entry;
	entry.victimId = victim->getID();
	// its owner's team for now, its own one kept (0x7B4E00 -> 0x7A3440, not a defection)
	if (owner->getTeam() && !RA3WeaponStatuses::isOn(victim, "TEMPORARILY_DEFECTED") && victim->getTeam() != owner->getTeam())
	{
		RA3WeaponStatuses::set(victim, "TEMPORARILY_DEFECTED", TRUE);
		victim->setTemporaryTeam(owner->getTeam());
		entry.tookTeam = TRUE;
	}
	for (const AsciiString &st : d->m_guardStatus)
		RA3WeaponStatuses::setByData(victim, st.str(), TRUE);
	while (!m_lured.empty() && m_lured.size() >= d->m_guardOffsets.size())
		releaseEntry(0);
	// 0x753360: the marker, told to take it (0x7511A0: its AttachUpdate)
	if (!d->m_guardMarkerObject.isEmpty())
		if (const ThingTemplate *mkTmpl = TheThingFactory->findTemplate(d->m_guardMarkerObject))
			if (Object *mk = TheThingFactory->newObject(mkTmpl, victim->getTeam()))
			{
				mk->setPosition(victim->getPosition());
				mk->setOrientation(victim->getOrientation());
				if (RA3AttachUpdate *attach = RA3AttachUpdate::of(mk))
					attach->ra3Assign(victim);
				entry.markerId = mk->getID();
			}
	m_lured.push_back(entry);
	RA3AIUpdateInterface *ra3 = RA3AIUpdateInterface::fromAI(ai);
	ra3->setRAUGuardAttackRange(d->m_guardAttackRange);
	ra3->setRAUGuardOffset(guardOffset(m_lured.size() - 1));
	ra3->rauGuardObject(owner);
	setWakeFrame(owner, UPDATE_SLEEP(1));
}

/// 0x7FA1C0: each kept at the owner's top speed and 1 more a frame, unless its own is higher; let go: all while the owner has
/// NO_SPECIAL_ABILITY (status 6), one gone, dead, not of the owner's team any more or further than GuardRadiusMaxSqr
UpdateSleepTime RA3LureObjectsUpdate::update()
{
	const Object *owner = getObject();
	const RA3LureObjectsUpdateModuleData *d = getRA3LureObjectsUpdateModuleData();
	if (m_lured.empty())
		return UPDATE_SLEEP_FOREVER;
	auto topSpeed = [](const Object *o) -> Real {
		const AIUpdateInterface *ai = o->getAI();
		const RA3Locomotor *loco = ai ? RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor() : nullptr;
		return loco ? loco->getRA3TopSpeed(o->getBodyModule() ? o->getBodyModule()->getDamageState() : BODY_PRISTINE) : 0.0f;
	};
	const Real ownerSpeed = topSpeed(owner) + 1.0f;
	const Bool none = RA3WeaponStatuses::isOn(owner, "NO_SPECIAL_ABILITY");
	std::vector<ObjectID> gone;
	for (const LuredEntry &e : m_lured)
	{
		Object *v = TheGameLogic->findObjectByID(e.victimId);
		Bool keep = !none && v && !v->isEffectivelyDead() && v->getTeam() == owner->getTeam();
		if (keep)
		{
			const Real dy = v->getPosition()->y - owner->getPosition()->y;
			const Real dx = v->getPosition()->x - owner->getPosition()->x;
			keep = dy * dy + dx * dx <= d->m_guardRadiusMaxSqr;
		}
		if (!keep)
		{
			gone.push_back(e.victimId);
			continue;
		}
		if (AIUpdateInterface *ai = v->getAI())
			if (RA3Locomotor *loco = RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor())
				loco->setRAUSpeedOverride(std::max(topSpeed(v), ownerSpeed));
	}
	for (ObjectID id : gone)
		for (size_t i = 0; i < m_lured.size(); ++i)
			if (m_lured[i].victimId == id)
			{
				releaseEntry(i);
				break;
			}
	return UPDATE_SLEEP(std::max<UnsignedInt>(1, d->m_updateRate));
}

void RA3LureObjectsUpdate::onDelete()
{
	if (!TheGameLogic->isClearingGameData())
		releaseAll();	// (0x7FA120)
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
	const XferVersion currentVersion = 2;	// 2: whether it took the owner's team, in place of the team it had
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);
	UnsignedShort count = (UnsignedShort)m_lured.size();
	xfer->xferUnsignedShort(&count);
	if (xfer->getXferMode() == XFER_LOAD)
		m_lured.resize(count);
	for (UnsignedShort i = 0; i < count; ++i)
	{
		xfer->xferObjectID(&m_lured[i].victimId);
		xfer->xferObjectID(&m_lured[i].markerId);
		if (version >= 2)
			xfer->xferBool(&m_lured[i].tookTeam);
		else
		{
			TeamID had = TEAM_ID_INVALID;
			xfer->xferUser(&had, sizeof(had));
			m_lured[i].tookTeam = had != TEAM_ID_INVALID;
		}
	}
}
void RA3LureObjectsUpdate::loadPostProcess() { UpdateModule::loadPostProcess(); }

