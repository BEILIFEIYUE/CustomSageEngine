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

// CC3InvisibilityUpdate.cpp -- Command & Conquer 3 1.9 InvisibilityUpdate
// (0x60141E, 0x601526, 0x6203F6, 0x62044B, 0x60CD94, 0x60CE0D, 0x6207F5)

#include "PreRTS.h"

#include <cmath>
#include <cstring>

#include "Common/BitFlagsIO.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/CC3InvisibilityUpdate.h"
#include "GameLogic/Module/RA3CompositeStructureInfoModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3UpgradeTemplate.h"

namespace
{

void parseBroadcastFilter(INI *ini, void *instance, void *store, const void *)
{
	WeaponObjectFilter *f = static_cast<WeaponObjectFilter *>(store);
	if (RA3GameObjectTemplate::cc3KindOfModelCondOn())
		f->setGameKindsAlways();
	f->parse(ini);
	f->setGameKindsAlways();
	static_cast<CC3InvisibilityUpdateModuleData *>(instance)->m_hasBroadcastFilter = TRUE;
}

void parseCC3Options(INI *ini, void *, void *store, const void *)
{
	UnsignedInt &mask = *static_cast<UnsignedInt *>(store);
	mask = 0;
	for (const char *tok = ini->getNextTokenOrNull(); tok != nullptr; tok = ini->getNextTokenOrNull())
	{
		if (stricmp(tok, "STARTS_ACTIVE") == 0)
			mask |= CC3InvisibilityUpdateModuleData::OPT_STARTS_ACTIVE;
		else if (stricmp(tok, "BROADCAST") == 0)
			mask |= CC3InvisibilityUpdateModuleData::OPT_BROADCAST;
		else if (stricmp(tok, "BROADCAST_INVERSE") == 0)
			mask |= CC3InvisibilityUpdateModuleData::OPT_BROADCAST_INVERSE;
	}
}

void parseNuggetOptions(INI *ini, void *, void *store, const void *)
{
	UnsignedInt &mask = *static_cast<UnsignedInt *>(store);
	mask = 0;
	for (const char *tok = ini->getNextTokenOrNull(); tok != nullptr; tok = ini->getNextTokenOrNull())
	{
		if (stricmp(tok, "ALLOW_NEAR_TREES") == 0)
			mask |= RA3InvisibilityTemplate::OPT_ALLOW_NEAR_TREES;
		else if (stricmp(tok, "DETECTED_BY_FRIENDLIES") == 0)
			mask |= RA3InvisibilityTemplate::OPT_DETECTED_BY_FRIENDLIES;
		else if (stricmp(tok, "DISCONTINUE_WHEN_REVEALED") == 0)
			mask |= RA3InvisibilityTemplate::OPT_DISCONTINUE_WHEN_REVEALED;
		else if (stricmp(tok, "UNTOGGLE_HIDDEN_WHEN_LEAVING_STEALTH") == 0)
			mask |= RA3InvisibilityTemplate::OPT_UNTOGGLE_HIDDEN_WHEN_LEAVING_STEALTH;
	}
}

void parseNuggetStatuses(INI *ini, void *, void *store, const void *)
{
	std::vector<Int> &dst = *static_cast<std::vector<Int> *>(store);
	dst.clear();
	for (const char *tok = ini->getNextTokenOrNull(); tok != nullptr; tok = ini->getNextTokenOrNull())
	{
		if (stricmp(tok, "NONE") == 0)
			continue;
		const Int idx = RA3WeaponStatuses::statusIndex(tok);
		if (idx >= 0)
			dst.push_back(idx);
	}
}

void parseNuggetConditions(INI *ini, void *, void *store, const void *)
{
	ModelConditionFlags &dst = *static_cast<ModelConditionFlags *>(store);
	dst.clear();
	for (const char *tok = ini->getNextTokenOrNull(); tok != nullptr; tok = ini->getNextTokenOrNull())
	{
		if (stricmp(tok, "NONE") == 0)
			continue;
		const Int bit = ModelConditionFlags::getSingleBitFromName(tok);
		if (bit >= 0)
			dst.set(bit, 1);
	}
}

void parseNuggetWeaponSets(INI *ini, void *, void *store, const void *)
{
	WeaponSetFlags &dst = *static_cast<WeaponSetFlags *>(store);
	dst.clear();
	for (const char *tok = ini->getNextTokenOrNull(); tok != nullptr; tok = ini->getNextTokenOrNull())
	{
		if (stricmp(tok, "NONE") == 0)
			continue;
		const Int bit = WeaponSetFlags::getSingleBitFromName(tok);
		if (bit >= 0)
			dst.set(bit, 1);
	}
}

void parseInvisType(INI *ini, void *, void *store, const void *)
{
	const char *tok = ini->getNextToken();
	*static_cast<Int *>(store) = (tok != nullptr && stricmp(tok, "CAMOUFLAGE") == 0) ? 1 : 0;
}

} // namespace

//-------------------------------------------------------------------------------------------------
CC3InvisibilityUpdateModuleData::CC3InvisibilityUpdateModuleData()
{
	m_nugget.initCC3Defaults();
}

//-------------------------------------------------------------------------------------------------
void CC3InvisibilityUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3InvisibilityUpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Options", parseCC3Options, nullptr, offsetof(CC3InvisibilityUpdateModuleData, m_options) },
		{ "BroadcastRange", INI::parseReal, nullptr, offsetof(CC3InvisibilityUpdateModuleData, m_broadcastRange) },
		{ "OpacityMin", INI::parsePercentToReal, nullptr, offsetof(CC3InvisibilityUpdateModuleData, m_opacityMin) },
		{ "OpacityMax", INI::parsePercentToReal, nullptr, offsetof(CC3InvisibilityUpdateModuleData, m_opacityMax) },
		{ "BroadcastFilter", parseBroadcastFilter, nullptr, offsetof(CC3InvisibilityUpdateModuleData, m_broadcastFilter) },
		{ "RequiresUpgrade", INI::parseAsciiStringVectorAppend, nullptr, offsetof(CC3InvisibilityUpdateModuleData, m_requiresUpgrades) },
		{ "NuggetName", INI::parseAsciiString, nullptr, offsetof(CC3InvisibilityUpdateModuleData, m_nugget.m_name) },
		{ "ForbiddenConditions", parseNuggetConditions, nullptr, offsetof(CC3InvisibilityUpdateModuleData, m_nugget.m_forbiddenConditions) },
		{ "ForbiddenConditionExceptions", parseNuggetConditions, nullptr, offsetof(CC3InvisibilityUpdateModuleData, m_nugget.m_forbiddenConditionExceptions) },
		{ "ForbiddenWeaponSets", parseNuggetWeaponSets, nullptr, offsetof(CC3InvisibilityUpdateModuleData, m_nugget.m_forbiddenWeaponSets) },
		{ "ForbiddenStatus", parseNuggetStatuses, nullptr, offsetof(CC3InvisibilityUpdateModuleData, m_nugget.m_forbiddenStatus) },
		{ "HintDetectableStates", parseNuggetStatuses, nullptr, offsetof(CC3InvisibilityUpdateModuleData, m_nugget.m_hintDetectableStates) },
		{ "EnteringStealthFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(CC3InvisibilityUpdateModuleData, m_nugget.m_enteringStealthFX) },
		{ "LeavingStealthFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(CC3InvisibilityUpdateModuleData, m_nugget.m_leavingStealthFX) },
		{ "NoStealthForAttackWindow", INI::parseReal, nullptr, offsetof(CC3InvisibilityUpdateModuleData, m_nugget.m_noStealthForAttackWindow) },
		{ "CamouflageDetectorOverride", INI::parseReal, nullptr, offsetof(CC3InvisibilityUpdateModuleData, m_nugget.m_camouflageDetectorOverride) },
		{ "InvisibilityType", parseInvisType, nullptr, offsetof(CC3InvisibilityUpdateModuleData, m_nugget.m_invisibilityType) },
		{ "NuggetOptions", parseNuggetOptions, nullptr, offsetof(CC3InvisibilityUpdateModuleData, m_nugget.m_options) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
/// 60141E (E2): sets CAN_STEALTH from STARTS_ACTIVE, staggers first wake by id % period, caches CIVILIAN_BUILDING && GARRISON
CC3InvisibilityUpdate::CC3InvisibilityUpdate(Thing *thing, const ModuleData *moduleData)
	: RA3InvisibilityUpdate(thing, moduleData, TRUE)
{
	const CC3InvisibilityUpdateModuleData *d = getCC3InvisibilityUpdateModuleData();
	if (!d->m_nugget.m_name.isEmpty())
		RA3InvisibilityManager::registerInlineTemplate(&d->m_nugget);

	Object *obj = getObject();
	const Bool active = (d->m_options & CC3InvisibilityUpdateModuleData::OPT_STARTS_ACTIVE) != 0;
	obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_CAN_STEALTH), active);

	const Int rawFrames = (Int)ceilf((Real)LOGICFRAMES_PER_SECOND * d->m_updatePeriodSeconds);
	const UnsignedInt frames = rawFrames > 0 ? (UnsignedInt)rawFrames : 0u;
	UnsignedInt id = (UnsignedInt)obj->getID();
	if (id == 0)
		id = 1u;
	const UnsignedInt rem = frames != 0 ? (id % frames) : 1u;
	setWakeFrame(obj, rem > 0 ? UPDATE_SLEEP(rem) : UPDATE_SLEEP_NONE);

	const RA3GameObjectTemplate &ext = RA3GameObjectTemplate::of(obj->getTemplate());
	const Bool gameBits = RA3GameObjectTemplate::cc3KindOfModelCondOn();
	const Int civBit = gameBits ? RA3GameObjectTemplate::gameKindOfBit("CIVILIAN_BUILDING") : RA3GameObjectTemplate::kindOfBit("CIVILIAN_BUILDING");
	const Int garBit = gameBits ? RA3GameObjectTemplate::gameKindOfBit("GARRISON") : RA3GameObjectTemplate::kindOfBit("GARRISON");
	m_isCivilianGarrison = ext.hasGameKindOfBit(civBit) && ext.hasGameKindOfBit(garBit);
}

//-------------------------------------------------------------------------------------------------
/// 6203F6 (E2)
CC3InvisibilityUpdate::~CC3InvisibilityUpdate()
{
	clearBroadcastRecipients();
}

//-------------------------------------------------------------------------------------------------
/// 601526 (E2): sets CAN_STEALTH from STARTS_ACTIVE and wakes next frame
void CC3InvisibilityUpdate::onObjectCreated()
{
	const CC3InvisibilityUpdateModuleData *d = getCC3InvisibilityUpdateModuleData();
	const Bool active = (d->m_options & CC3InvisibilityUpdateModuleData::OPT_STARTS_ACTIVE) != 0;
	getObject()->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_CAN_STEALTH), active);
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
/// 60CD94 (E2): clears CAN_STEALTH, IGNORING_STEALTH and CAN_STEALTH_FROM_PRODUCER on every recipient we granted them to
void CC3InvisibilityUpdate::clearBroadcastRecipients()
{
	if (TheGameLogic != nullptr)
	{
		for (ObjectID id : m_recipients)
		{
			if (id == INVALID_ID)
				continue;
			if (Object *o = TheGameLogic->findObjectByID(id))
			{
				o->clearStatus(MAKE_OBJECT_STATUS_MASK2(OBJECT_STATUS_CAN_STEALTH, OBJECT_STATUS_IGNORING_STEALTH));
				RA3WeaponStatuses::set(o, "CAN_STEALTH_FROM_PRODUCER", FALSE);
			}
		}
	}
	m_recipients.clear();
}

//-------------------------------------------------------------------------------------------------
/// 60CE0D (E2): every listed RequiresUpgrade must be present on the object or its controlling player
Bool CC3InvisibilityUpdate::hasRequiredUpgrades() const
{
	const CC3InvisibilityUpdateModuleData *d = getCC3InvisibilityUpdateModuleData();
	if (d->m_requiresUpgrades.empty())
		return TRUE;
	const Object *obj = getObject();
	const Player *player = obj->getControllingPlayer();
	for (const AsciiString &name : d->m_requiresUpgrades)
	{
		const RA3UpgradeTemplate *u = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(name) : nullptr;
		if (u == nullptr)
			return FALSE;
		if (!RA3ObjectExtension::hasUpgrade(obj, u) &&
		    !(player != nullptr && RA3Player::of(player)->hasRA3UpgradeComplete(u)))
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// 62044B (E2): self stealth (620727), BROADCAST field (620511), and BROADCAST_INVERSE proximity stealth (6206BA)
UpdateSleepTime CC3InvisibilityUpdate::update()
{
	const CC3InvisibilityUpdateModuleData *d = getCC3InvisibilityUpdateModuleData();
	Object *obj = getObject();
	if (obj == nullptr)
		return UPDATE_SLEEP_FOREVER;

	const Int rawFrames = (Int)ceilf((Real)LOGICFRAMES_PER_SECOND * d->m_updatePeriodSeconds);
	const UnsignedInt period = rawFrames > 1 ? (UnsignedInt)rawFrames : 1u;

	if (obj->isEffectivelyDead())
	{
		clearBroadcastRecipients();
		return UPDATE_SLEEP(period);
	}

	if (!hasRequiredUpgrades() || !RA3InvisibilityManager::cc3On())
		return UPDATE_SLEEP(period);

	if (!d->m_hasBroadcastFilter || d->m_broadcastRange == 0.0f)
	{
		// 620727 (E2): self stealth; structures and civilian garrisons keep their external CAN_STEALTH gate
		if (!m_isCivilianGarrison && !obj->isKindOf(KINDOF_STRUCTURE))
			obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_CAN_STEALTH), TRUE);
		RA3WeaponStatuses::set(obj, "CAN_STEALTH_FROM_PRODUCER", FALSE);

		if (Object *squad = RA3HordeMemberUpdate::squadOf(obj))
		{
			RA3WeaponStatuses::set(squad, "CAN_STEALTH_FROM_PRODUCER", FALSE);
			const Drawable *memberDraw = obj->getDrawable();
			const Drawable *squadDraw = squad->getDrawable();
			const Bool memberStealthed = memberDraw != nullptr && memberDraw->getModelConditionFlags().test(MODELCONDITION_INVISIBLE_STEALTH);
			const Bool squadStealthed = squadDraw != nullptr && squadDraw->getModelConditionFlags().test(MODELCONDITION_INVISIBLE_STEALTH);
			if (memberStealthed && !squadStealthed)
			{
				squad->setModelConditionState(MODELCONDITION_INVISIBLE_STEALTH);
				squad->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_STEALTHED), TRUE);
			}
			else if (!memberStealthed && squadStealthed)
			{
				squad->clearModelConditionState(MODELCONDITION_INVISIBLE_STEALTH);
				if (!squad->testStatus(OBJECT_STATUS_DISGUISED))
					squad->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_STEALTHED));
			}
		}

		RA3InvisibilityManager::addCC3(obj, &d->m_nugget, period, d->m_opacityMin, d->m_opacityMax);
		return UPDATE_SLEEP(period);
	}

	// 6204CD (E2): IN_STASIS pauses broadcast and broadcast-inverse
	if (RA3WeaponStatuses::isOn(obj, "IN_STASIS"))
		return UPDATE_SLEEP(period);

	PartitionFilterAlive alive;
	PartitionFilter *filters[] = { &alive, nullptr };

	if ((d->m_options & CC3InvisibilityUpdateModuleData::OPT_BROADCAST) != 0)
	{
		// 620511 (E2): clear previous recipients first, then scan non-horde-member objects in BroadcastRange
		clearBroadcastRecipients();
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_broadcastRange, FROM_CENTER_2D, filters);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o != nullptr; o = iter->next())
		{
			if (o->isEffectivelyDead() || RA3HordeMemberUpdate::squadOf(o) != nullptr)
				continue;
			if (!d->m_broadcastFilter.matches(o, obj))
				continue;

			if (!o->testStatus(OBJECT_STATUS_CAN_STEALTH))
			{
				m_recipients.push_back(o->getID());
				o->setStatus(MAKE_OBJECT_STATUS_MASK2(OBJECT_STATUS_CAN_STEALTH, OBJECT_STATUS_IGNORING_STEALTH), TRUE);
			}
			else if (RA3WeaponStatuses::isOn(o, "CAN_STEALTH_FROM_PRODUCER"))
			{
				m_recipients.push_back(o->getID());
				o->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_IGNORING_STEALTH), TRUE);
				RA3WeaponStatuses::set(o, "CAN_STEALTH_FROM_PRODUCER", FALSE);
				if (RA3HordeContain *horde = RA3HordeContain::of(o))
				{
					for (Int i = 0; i < horde->getMemberCount(); ++i)
					{
						if (Object *m = TheGameLogic->findObjectByID(horde->getMember(i)))
						{
							RA3WeaponStatuses::set(m, "CAN_STEALTH_FROM_PRODUCER", FALSE);
							m->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_CAN_STEALTH));
						}
					}
				}
			}

			RA3InvisibilityManager::addCC3(o, &d->m_nugget, period, d->m_opacityMin, d->m_opacityMax);
			// 0x626198 (CC3 E2): cloaking a composite hub structure also grants stealth to its children
			if (o->isKindOf(KINDOF_STRUCTURE))
			{
				if (const RA3CompositeStructureInfoModule *comp = RA3CompositeStructureInfoModule::of(o))
				{
					for (ObjectID cid : comp->getChildren())
					{
						Object *child = TheGameLogic->findObjectByID(cid);
						if (child == nullptr || child->isEffectivelyDead())
							continue;
						if (!child->testStatus(OBJECT_STATUS_CAN_STEALTH))
						{
							m_recipients.push_back(child->getID());
							child->setStatus(MAKE_OBJECT_STATUS_MASK2(OBJECT_STATUS_CAN_STEALTH, OBJECT_STATUS_IGNORING_STEALTH), TRUE);
						}
						RA3InvisibilityManager::addCC3(child, &d->m_nugget, period, d->m_opacityMin, d->m_opacityMax);
					}
				}
			}
		}
		return UPDATE_SLEEP(period);
	}

	if ((d->m_options & CC3InvisibilityUpdateModuleData::OPT_BROADCAST_INVERSE) != 0)
	{
		// 6206BA (E2): stealth self only while at least one matching object (e.g. Tiberium) is within BroadcastRange
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_broadcastRange, FROM_CENTER_2D, filters);
		MemoryPoolObjectHolder hold(iter);
		Bool found = FALSE;
		for (Object *o = iter->first(); o != nullptr; o = iter->next())
		{
			if (!o->isEffectivelyDead() && d->m_broadcastFilter.matches(o, obj))
			{
				found = TRUE;
				break;
			}
		}
		if (!found)
		{
			if (obj->testStatus(OBJECT_STATUS_CAN_STEALTH))
				obj->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_CAN_STEALTH));
			return UPDATE_SLEEP(period);
		}
		if (!obj->testStatus(OBJECT_STATUS_CAN_STEALTH))
			obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_CAN_STEALTH), TRUE);
		RA3InvisibilityManager::addCC3(obj, &d->m_nugget, period, d->m_opacityMin, d->m_opacityMax);
	}

	return UPDATE_SLEEP(period);
}

//-------------------------------------------------------------------------------------------------
void CC3InvisibilityUpdate::crc(Xfer *xfer)
{
	RA3InvisibilityUpdate::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
/// 6207F5 (E2)
void CC3InvisibilityUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3InvisibilityUpdate::xfer(xfer);

	UnsignedShort count = (UnsignedShort)m_recipients.size();
	xfer->xferUnsignedShort(&count);
	if (xfer->getXferMode() == XFER_LOAD)
		m_recipients.assign(count, INVALID_ID);
	for (UnsignedShort i = 0; i < count; ++i)
		xfer->xferObjectID(&m_recipients[i]);
}

//-------------------------------------------------------------------------------------------------
void CC3InvisibilityUpdate::loadPostProcess()
{
	RA3InvisibilityUpdate::loadPostProcess();
}
