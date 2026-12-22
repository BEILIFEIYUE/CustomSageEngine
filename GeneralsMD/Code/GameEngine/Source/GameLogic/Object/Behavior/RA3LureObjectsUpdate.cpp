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

