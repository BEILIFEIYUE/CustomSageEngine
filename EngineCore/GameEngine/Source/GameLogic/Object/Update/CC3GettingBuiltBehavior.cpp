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

// CC3GettingBuiltBehavior.cpp -- Command & Conquer 3 1.9 GettingBuiltBehavior
// (0x66E105, 0x6075FC, 0x6655D5, 0x613025, 0x6132F9, 0x5CF57E, 0x65A8E0,
// 0x5F6C97, 0x665274, 0x65ABB1, 0x65AA82, 0x5C02DE, 0x5C0364, 0x5CF52A,
// 0x5F6D3D, 0x5E360F, 0x5F6E15, 0x65A715, 0x5F71BB).

#include "PreRTS.h"

#include <algorithm>
#include <cmath>

#include "Common/AudioEventRTS.h"
#include "Common/BuildAssistant.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/SageGame.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/CC3GettingBuiltBehavior.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/Weapon.h"

namespace
{

static Bool cc3GettingBuiltRuntimeOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_CC3_GETTINGBUILT_OLD");
	return Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

static void parseRebuildCostPercent(INI *ini, void *, void *store, const void *)
{
	Real *arr = static_cast<Real *>(store);
	for (Int i = 0; i < BODYDAMAGETYPE_COUNT; ++i)
	{
		const char *tok = ini->getNextTokenOrNull();
		if (tok == nullptr)
			break;
		arr[i] = INI::scanReal(tok);
	}
}

static void parseDisallowRebuildFilter(INI *ini, void *instance, void *store, const void *)
{
	WeaponObjectFilter *f = static_cast<WeaponObjectFilter *>(store);
	if (RA3GameObjectTemplate::cc3KindOfModelCondOn())
		f->setGameKindsAlways();
	f->parse(ini);
	f->setGameKindsAlways();
	static_cast<CC3GettingBuiltBehaviorModuleData *>(instance)->m_hasDisallowRebuildFilter = TRUE;
}

static Bool hasCC3Kind(const ThingTemplate *tmpl, const char *kindName)
{
	if (tmpl == nullptr)
		return FALSE;
	const Int bit = RA3GameObjectTemplate::cc3KindOfModelCondOn()
		? RA3GameObjectTemplate::gameKindOfBit(kindName)
		: RA3GameObjectTemplate::kindOfBit(kindName);
	return RA3GameObjectTemplate::of(tmpl).hasGameKindOfBit(bit);
}

} // namespace

//-------------------------------------------------------------------------------------------------
CC3GettingBuiltBehaviorModuleData::CC3GettingBuiltBehaviorModuleData()
{
	for (Int i = 0; i < BODYDAMAGETYPE_COUNT; ++i)
		m_rebuildCostPercent[i] = 0.5f;
}

//-------------------------------------------------------------------------------------------------
void CC3GettingBuiltBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "WorkerTemplate", INI::parseAsciiString, nullptr, offsetof(CC3GettingBuiltBehaviorModuleData, m_workerTemplate) },
		{ "EvilWorkerTemplate", INI::parseAsciiString, nullptr, offsetof(CC3GettingBuiltBehaviorModuleData, m_evilWorkerTemplate) },
		{ "SpawnTimerSeconds", INI::parseReal, nullptr, offsetof(CC3GettingBuiltBehaviorModuleData, m_spawnTimerSeconds) },
		{ "HealWeapon", INI::parseWeaponTemplate, nullptr, offsetof(CC3GettingBuiltBehaviorModuleData, m_healWeapon) },
		{ "RebuildTimeSeconds", INI::parseReal, nullptr, offsetof(CC3GettingBuiltBehaviorModuleData, m_rebuildTimeSeconds) },
		{ "DisallowRebuildRange", INI::parseReal, nullptr, offsetof(CC3GettingBuiltBehaviorModuleData, m_disallowRebuildRange) },
		{ "RebuildCostPercent", parseRebuildCostPercent, nullptr, offsetof(CC3GettingBuiltBehaviorModuleData, m_rebuildCostPercent) },
		{ "SelfBuildingLoop", INI::parseAsciiString, nullptr, offsetof(CC3GettingBuiltBehaviorModuleData, m_selfBuildingLoop) },
		{ "SelfRepairFromDamageLoop", INI::parseAsciiString, nullptr, offsetof(CC3GettingBuiltBehaviorModuleData, m_selfRepairFromDamageLoop) },
		{ "SelfRepairFromRubbleLoop", INI::parseAsciiString, nullptr, offsetof(CC3GettingBuiltBehaviorModuleData, m_selfRepairFromRubbleLoop) },
		{ "DisallowRebuildFilter", parseDisallowRebuildFilter, nullptr, offsetof(CC3GettingBuiltBehaviorModuleData, m_disallowRebuildFilter) },
		{ "TestFaction", INI::parseBool, nullptr, offsetof(CC3GettingBuiltBehaviorModuleData, m_testFaction) },
		{ "RebuildWhenDead", INI::parseBool, nullptr, offsetof(CC3GettingBuiltBehaviorModuleData, m_rebuildWhenDead) },
		{ "UseSpawnTimerWithoutWorker", INI::parseBool, nullptr, offsetof(CC3GettingBuiltBehaviorModuleData, m_useSpawnTimerWithoutWorker) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
/// 5F6B7E (E2)
CC3GettingBuiltBehavior::CC3GettingBuiltBehavior(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	m_linkedObjects.clear();
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
/// 665228 (E2)
CC3GettingBuiltBehavior::~CC3GettingBuiltBehavior()
{
	Object *obj = getObject();
	if (obj != nullptr && m_spawnedWorker && TheGameLogic != nullptr)
	{
		const ObjectID prodId = obj->getProducerID();
		if (prodId != INVALID_ID && prodId != obj->getID())
		{
			if (Object *worker = TheGameLogic->findObjectByID(prodId))
				worker->kill();
		}
	}
	stopLoopSound();
	m_linkedObjects.clear();
}

//-------------------------------------------------------------------------------------------------
CC3GettingBuiltBehavior *CC3GettingBuiltBehavior::of(const Object *obj)
{
	if (obj == nullptr)
		return nullptr;
	static const NameKeyType key = NAMEKEY("CC3GettingBuiltBehavior");
	if (UpdateModule *u = obj->findUpdateModule(key))
		return static_cast<CC3GettingBuiltBehavior *>(u);
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void CC3GettingBuiltBehavior::stopLoopSound()
{
	if (m_loopSound != AHSV_NoSound && TheAudio != nullptr)
		TheAudio->removeAudioEvent(m_loopSound);
	m_loopSound = AHSV_NoSound;
}

//-------------------------------------------------------------------------------------------------
void CC3GettingBuiltBehavior::startLoopSound()
{
	stopLoopSound();
	if (TheAudio == nullptr)
		return;
	const CC3GettingBuiltBehaviorModuleData *d = getCC3GettingBuiltBehaviorModuleData();
	const AsciiString &soundName = m_isRepairingFromDead
		? d->m_selfRepairFromRubbleLoop
		: (m_isRepairingFromAlive ? d->m_selfRepairFromDamageLoop : d->m_selfBuildingLoop);
	if (soundName.isEmpty())
		return;
	Object *obj = getObject();
	if (obj == nullptr)
		return;
	AudioEventRTS ev(soundName, obj->getID());
	m_loopSound = TheAudio->addAudioEvent(&ev);
}

//-------------------------------------------------------------------------------------------------
const ThingTemplate *CC3GettingBuiltBehavior::resolveWorkerTemplate(const Player * /*player*/) const
{
	const CC3GettingBuiltBehaviorModuleData *d = getCC3GettingBuiltBehaviorModuleData();
	if (TheThingFactory == nullptr)
		return nullptr;
	if (!d->m_workerTemplate.isEmpty())
		return TheThingFactory->findTemplate(d->m_workerTemplate);
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/// 6075FC (E2): WALL_SEGMENT or workerless/wall-worker WALL_HUB starts building free on creation; LOADED_FROM_MAP marks completed
void CC3GettingBuiltBehavior::onObjectCreated()
{
	UpdateModule::onObjectCreated();
	if (!cc3GettingBuiltRuntimeOn())
		return;
	Object *obj = getObject();
	if (obj == nullptr)
		return;

	const ThingTemplate *workerTmpl = resolveWorkerTemplate(obj->getControllingPlayer());
	const ThingTemplate *myTmpl = obj->getTemplate();
	const Bool isSeg = hasCC3Kind(myTmpl, "WALL_SEGMENT");
	const Bool isHub = hasCC3Kind(myTmpl, "WALL_HUB");
	if (isSeg || (isHub && (workerTmpl == nullptr || hasCC3Kind(workerTmpl, "WALL_SEGMENT") || hasCC3Kind(workerTmpl, "WALL_HUB"))))
	{
		startBuilding(TRUE);
	}

	if (RA3WeaponStatuses::isOn(obj, "LOADED_FROM_MAP"))
		m_hasEverCompleted = TRUE;
}

//-------------------------------------------------------------------------------------------------
/// 6655D5 (E2)
void CC3GettingBuiltBehavior::onDelete()
{
	UpdateModule::onDelete();
	stopLoopSound();
}

//-------------------------------------------------------------------------------------------------
/// 5CF57E (E2): m_totalBuildFrames = max(1, frames(RebuildTimeSeconds))
void CC3GettingBuiltBehavior::recalcRebuildFrames()
{
	const CC3GettingBuiltBehaviorModuleData *d = getCC3GettingBuiltBehaviorModuleData();
	const Int frames = (Int)(d->m_rebuildTimeSeconds * (Real)LOGICFRAMES_PER_SECOND);
	m_totalBuildFrames = frames >= 1 ? (UnsignedInt)frames : 1u;
}

//-------------------------------------------------------------------------------------------------
/// 5C02DE (E2): cost * healthRatio * PercentOfBuildCostToRebuildInfo[damageState]
Real CC3GettingBuiltBehavior::getRebuildCost(const Player *player) const
{
	const Object *obj = getObject();
	if (obj == nullptr || obj->getTemplate() == nullptr)
		return 0.0f;
	Real cost = (Real)obj->getTemplate()->calcCostToBuild(player);
	const BodyModuleInterface *body = obj->getBodyModule();
	if (body != nullptr)
	{
		const Real maxHp = body->getMaxHealth();
		if (maxHp > 0.0f)
			cost *= (body->getHealth() / maxHp);
		const BodyDamageType st = body->getDamageState();
		const CC3GettingBuiltBehaviorModuleData *d = getCC3GettingBuiltBehaviorModuleData();
		if (st >= BODY_PRISTINE && st < BODYDAMAGETYPE_COUNT)
			cost *= d->m_rebuildCostPercent[st];
	}
	return cost;
}

//-------------------------------------------------------------------------------------------------
/// 5C0364 (E2)
Bool CC3GettingBuiltBehavior::canAffordRebuild(const Player *player) const
{
	if (player == nullptr || player->getMoney() == nullptr)
		return FALSE;
	const UnsignedInt avail = player->getMoney()->countMoney();
	const Int needed = (Int)std::ceil((double)getRebuildCost(player));
	return (Int)avail >= needed;
}

//-------------------------------------------------------------------------------------------------
Bool CC3GettingBuiltBehavior::isRebuildBlockedByNearbyObjects() const
{
	const CC3GettingBuiltBehaviorModuleData *d = getCC3GettingBuiltBehaviorModuleData();
	if (d->m_disallowRebuildRange <= 0.0f || !d->m_hasDisallowRebuildFilter || ThePartitionManager == nullptr)
		return FALSE;
	Object *obj = const_cast<Object *>(getObject());
	if (obj == nullptr)
		return FALSE;
	PartitionFilterAlive alive;
	PartitionFilter *filters[] = { &alive, nullptr };
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_disallowRebuildRange, FROM_BOUNDINGSPHERE_2D, filters);
	MemoryPoolObjectHolder hold(iter);
	for (Object *other = iter->first(); other != nullptr; other = iter->next())
	{
		if (other == obj || other->isEffectivelyDead())
			continue;
		if (d->m_disallowRebuildFilter.matches(other, obj))
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// 5CF52A (E2)
Bool CC3GettingBuiltBehavior::canStartRebuild() const
{
	if (m_isActivelyBuilding)
		return FALSE;
	const Object *obj = getObject();
	const BodyModuleInterface *body = obj ? obj->getBodyModule() : nullptr;
	if (body == nullptr)
		return FALSE;
	const CC3GettingBuiltBehaviorModuleData *d = getCC3GettingBuiltBehaviorModuleData();
	if (d->m_spawnTimerSeconds >= 0.0f)
	{
		if (body->getDamageState() != BODY_RUBBLE)
			return FALSE;
	}
	else
	{
		const Real maxHp = body->getMaxHealth();
		if (maxHp <= 0.0f || (body->getHealth() / maxHp) >= 1.0f)
			return FALSE;
	}
	return !isRebuildBlockedByNearbyObjects();
}

//-------------------------------------------------------------------------------------------------
/// 613025 (E2)
Bool CC3GettingBuiltBehavior::startBuilding(Bool isFreeBuild)
{
	Object *obj = const_cast<Object *>(getObject());
	if (obj == nullptr)
		return FALSE;
	Player *player = obj->getControllingPlayer();
	if (player == nullptr || (!isFreeBuild && !canAffordRebuild(player)))
		return FALSE;

	BodyModuleInterface *body = obj->getBodyModule();
	const Real maxHp = body ? body->getMaxHealth() : 0.0f;
	const Real curHp = body ? body->getHealth() : 0.0f;
	const Real frac = maxHp > 0.0f ? (curHp / maxHp) : 1.0f;

	m_isFreeBuild = isFreeBuild;
	m_rebuildTotalCost = (Int)getRebuildCost(player);
	m_startHealthFraction = frac;
	m_isActivelyBuilding = TRUE;

	if (m_totalBuildFrames == 0)
	{
		const Int buildFrames = obj->getTemplate() ? obj->getTemplate()->calcTimeToBuild(player) : 1;
		m_totalBuildFrames = buildFrames >= 1 ? (UnsignedInt)buildFrames : 1u;
	}

	m_isRepairingFromDead = obj->isEffectivelyDead();
	if (m_isRepairingFromDead)
	{
		if (TheAI != nullptr && TheAI->pathfinder() != nullptr)
			TheAI->pathfinder()->addObjectToPathfindMap(obj);
	}

	if (m_isInstantBuild)
	{
		obj->setConstructionPercent(CONSTRUCTION_COMPLETE);
	}
	else
	{
		if (m_isRepairingFromDead)
			obj->setConstructionPercent(0.0f);
		RA3WeaponStatuses::set(obj, "PENDING_CONSTRUCTION", FALSE);
		if (m_isRepairingFromAlive)
			obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDERGOING_REPAIR), TRUE);
	}

	if (m_isRepairingFromDead || m_isInstantBuild)
	{
		obj->setEffectivelyDead(FALSE);
		m_isRepairingFromAlive = FALSE;
	}
	else
	{
		obj->setConstructionPercent(frac * 100.0f);
	}

	if (m_isRepairingFromDead || (!m_isRepairingFromAlive && !m_isInstantBuild))
	{
		obj->clearAndSetModelConditionFlags(
			MAKE_MODELCONDITION_MASK(MODELCONDITION_AWAITING_CONSTRUCTION),
			MAKE_MODELCONDITION_MASK2(MODELCONDITION_PARTIALLY_CONSTRUCTED, MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED));
	}

	m_healWeaponFired = FALSE;
	obj->clearModelConditionFlags(MAKE_MODELCONDITION_MASK3(
		MODELCONDITION_RUBBLE,
		MODELCONDITION_DYING,
		MODELCONDITION_POST_COLLAPSE));

	obj->setProducer(obj);
	m_spawnedWorker = FALSE;
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
	startLoopSound();

	if (body != nullptr && m_isInstantBuild)
		body->internalChangeHealth(maxHp - body->getHealth());

	obj->setEffectivelyDead(FALSE);
	m_needsCompletionCheck = TRUE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// 6132F9 (E2)
Bool CC3GettingBuiltBehavior::spawnWorkerAndStartBuilding(Bool isFreeBuild)
{
	if (hasNoWorkerTemplate())
		return startBuilding(isFreeBuild);

	Object *obj = getObject();
	Player *player = obj ? obj->getControllingPlayer() : nullptr;
	if (obj == nullptr || player == nullptr)
		return FALSE;

	const ThingTemplate *workerTmpl = resolveWorkerTemplate(player);
	if (workerTmpl == nullptr || TheThingFactory == nullptr)
		return FALSE;

	Object *worker = TheThingFactory->newObject(workerTmpl, player->getDefaultTeam());
	if (worker == nullptr)
		return FALSE;

	worker->setPosition(obj->getPosition());
	worker->setProducer(obj);
	obj->setProducer(worker);
	m_spawnedWorker = TRUE;

	if (obj->isEffectivelyDead())
	{
		obj->setEffectivelyDead(FALSE);
		obj->setConstructionPercent(0.0f);
		RA3WeaponStatuses::set(obj, "PENDING_CONSTRUCTION", FALSE);
		obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDER_CONSTRUCTION), TRUE);
		obj->clearModelConditionFlags(MAKE_MODELCONDITION_MASK3(
			MODELCONDITION_RUBBLE,
			MODELCONDITION_DYING,
			MODELCONDITION_POST_COLLAPSE));
		obj->setModelConditionState(MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED);
	}

	if (AIUpdateInterface *ai = worker->getAIUpdateInterface())
	{
		if (obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			ai->aiResumeConstruction(obj, CMD_FROM_AI);
		else
			ai->aiRepair(obj, CMD_FROM_AI);
	}

	m_needsCompletionCheck = TRUE;
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// 5F6C97 (E2)
void CC3GettingBuiltBehavior::pauseBuilding()
{
	if (!m_isActivelyBuilding)
		return;
	Object *obj = getObject();
	m_isActivelyBuilding = FALSE;
	if (obj != nullptr)
	{
		obj->clearModelConditionFlags(MAKE_MODELCONDITION_MASK2(
			MODELCONDITION_PARTIALLY_CONSTRUCTED,
			MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED));
		obj->clearStatus(MAKE_OBJECT_STATUS_MASK2(
			OBJECT_STATUS_UNDERGOING_REPAIR,
			OBJECT_STATUS_UNDER_CONSTRUCTION));
	}
	m_isFreeBuild = FALSE;
	m_moneySpentSoFar = 0;
	m_rebuildTotalCost = 0;
	m_startHealthFraction = 0.0f;
	stopLoopSound();
}

//-------------------------------------------------------------------------------------------------
/// 65A8E0 (E2)
void CC3GettingBuiltBehavior::stopBuilding(Object *canceller)
{
	Object *obj = getObject();
	if (m_isActivelyBuilding)
	{
		m_isActivelyBuilding = FALSE;
		if (obj != nullptr)
		{
			obj->setConstructionPercent(CONSTRUCTION_COMPLETE);
			obj->clearStatus(MAKE_OBJECT_STATUS_MASK2(
				OBJECT_STATUS_UNDERGOING_REPAIR,
				OBJECT_STATUS_UNDER_CONSTRUCTION));
			obj->clearModelConditionFlags(MAKE_MODELCONDITION_MASK3(
				MODELCONDITION_AWAITING_CONSTRUCTION,
				MODELCONDITION_PARTIALLY_CONSTRUCTED,
				MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED));
			if (obj->getProducerID() == obj->getID())
			{
				obj->setProducer(nullptr);
				m_spawnedWorker = FALSE;
			}
		}
		m_isFreeBuild = FALSE;
		m_moneySpentSoFar = 0;
		m_rebuildTotalCost = 0;
		m_startHealthFraction = 0.0f;
	}
	else if (obj != nullptr && hasNoWorkerTemplate() && canceller != nullptr && TheGameLogic != nullptr)
	{
		if (obj->getProducerID() == canceller->getID() && canceller->getID() != obj->getID())
			canceller->kill();
	}
	stopLoopSound();
	m_isRepairingFromDead = FALSE;
}

//-------------------------------------------------------------------------------------------------
/// 65AA82 (E2): returns TRUE when waiting on or retiring an external worker/timer
Bool CC3GettingBuiltBehavior::checkWorkerAndTimer(Real frameSeconds)
{
	const CC3GettingBuiltBehaviorModuleData *d = getCC3GettingBuiltBehaviorModuleData();
	Object *obj = const_cast<Object *>(getObject());
	if (obj == nullptr)
		return FALSE;

	// 6652B1..6652D6: when SpawnTimer >= 0 and UseSpawnTimerWithoutWorker (or dead with RebuildWhenDead), count down m_spawnTimerRemaining
	if (m_spawnTimerRemaining > 0.0f)
	{
		m_spawnTimerRemaining -= frameSeconds;
		if (m_spawnTimerRemaining > 0.0f)
			return TRUE;
		m_spawnTimerRemaining = 0.0f;
		if (!m_isActivelyBuilding && (d->m_useSpawnTimerWithoutWorker || !hasNoWorkerTemplate()))
			spawnWorkerAndStartBuilding(TRUE);
	}

	if (m_workerRetreating)
	{
		const ObjectID prodId = obj->getProducerID();
		if (prodId != INVALID_ID && prodId != obj->getID() && TheGameLogic != nullptr)
		{
			if (Object *worker = TheGameLogic->findObjectByID(prodId))
			{
				AIUpdateInterface *ai = worker->getAIUpdateInterface();
				if (ai == nullptr || ai->isIdle())
				{
					if (m_spawnedWorker)
					{
						worker->setModelConditionState(MODELCONDITION_RUNNING_OFF_MAP);
						worker->kill();
					}
					obj->setProducer(nullptr);
				}
				else
				{
					return TRUE;
				}
			}
		}
		m_workerRetreating = FALSE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// 65ABB1 (E2): finishes build/repair when instant or health >= maxHealth and constructionPercent >= 100 (or -1)
void CC3GettingBuiltBehavior::checkCompletion()
{
	Object *obj = getObject();
	BodyModuleInterface *body = obj ? obj->getBodyModule() : nullptr;
	if (obj == nullptr || body == nullptr || !m_needsCompletionCheck)
		return;

	if (!m_isInstantBuild && body->getHealth() < body->getMaxHealth())
		return;

	const Real pct = obj->getConstructionPercent();
	if (pct < 100.0f && pct != (Real)CONSTRUCTION_COMPLETE)
		return;

	Object *worker = (TheGameLogic != nullptr && obj->getProducerID() != INVALID_ID)
		? TheGameLogic->findObjectByID(obj->getProducerID())
		: nullptr;
	if (worker != nullptr && worker != obj && worker->isKindOf(KINDOF_DOZER))
	{
		if (m_spawnedWorker)
		{
			if (AIUpdateInterface *ai = worker->getAIUpdateInterface())
				ai->aiMoveToPosition(obj->getPosition(), CMD_FROM_AI);
			m_workerRetreating = TRUE;
		}
		else
		{
			obj->setProducer(nullptr);
		}
	}
	else
	{
		m_spawnedWorker = FALSE;
	}

	if (!m_isInstantBuild || !obj->isKindOf(KINDOF_COMMANDCENTER))
		obj->clearModelConditionFlags(MAKE_MODELCONDITION_MASK2(MODELCONDITION_DAMAGED, MODELCONDITION_REALLY_DAMAGED));

	obj->clearModelConditionFlags(MAKE_MODELCONDITION_MASK3(
		MODELCONDITION_AWAITING_CONSTRUCTION,
		MODELCONDITION_PARTIALLY_CONSTRUCTED,
		MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED));
	obj->clearStatus(MAKE_OBJECT_STATUS_MASK2(
		OBJECT_STATUS_UNDERGOING_REPAIR,
		OBJECT_STATUS_UNDER_CONSTRUCTION));

	if (m_isActivelyBuilding)
		stopBuilding(nullptr);

	m_hasEverCompleted = TRUE;
	m_spawnTimerRemaining = getCC3GettingBuiltBehaviorModuleData()->m_spawnTimerSeconds;
	m_isInstantBuild = FALSE;
	m_needsCompletionCheck = FALSE;
}

//-------------------------------------------------------------------------------------------------
/// 665274 (E2)
UpdateSleepTime CC3GettingBuiltBehavior::update()
{
	if (!cc3GettingBuiltRuntimeOn())
		return UPDATE_SLEEP_FOREVER;

	Object *obj = getObject();
	if (obj == nullptr)
		return UPDATE_SLEEP_FOREVER;

	// If RA3StructureUnpackUpdate is currently driving the initial unpack timer (e.g. 1.5s wall hub placement),
	// let RA3StructureUnpackUpdate finish its unpack window without double-ramping health or clearing UNDER_CONSTRUCTION early.
	if (const RA3StructureUnpackUpdate *unpack = RA3StructureUnpackUpdate::of(obj))
	{
		if (unpack->isActive())
			return UPDATE_SLEEP_NONE;
	}

	const CC3GettingBuiltBehaviorModuleData *d = getCC3GettingBuiltBehaviorModuleData();
	const Bool deadNow = obj->isEffectivelyDead();
	if (m_wasDeadState != deadNow && d->m_rebuildWhenDead)
	{
		m_wasDeadState = deadNow;
		m_spawnTimerRemaining = d->m_spawnTimerSeconds;
		if (deadNow)
			m_workerRetreating = TRUE;
	}

	const Bool waitingOnTimerOrWorker = checkWorkerAndTimer(1.0f / (Real)LOGICFRAMES_PER_SECOND);

	// 6652EC..665339: external non-WALL_HUB producer (dozer) drives construction externally
	Bool externalDozerBuilding = FALSE;
	const ObjectID prodId = obj->getProducerID();
	if (prodId != INVALID_ID && prodId != obj->getID() && !m_isRepairingFromAlive && TheGameLogic != nullptr)
	{
		if (const Object *prod = TheGameLogic->findObjectByID(prodId))
		{
			if (!hasCC3Kind(prod->getTemplate(), "WALL_HUB"))
				externalDozerBuilding = TRUE;
		}
	}

	if (deadNow)
	{
		if (m_isActivelyBuilding)
			pauseBuilding();
		checkCompletion();
		return waitingOnTimerOrWorker ? UPDATE_SLEEP_NONE : UPDATE_SLEEP(LOGICFRAMES_PER_SECOND);
	}

	if (m_isActivelyBuilding && !externalDozerBuilding)
	{
		if (m_isInstantBuild || !waitingOnTimerOrWorker)
		{
			if (!m_healWeaponFired && obj->getConstructionPercent() >= 75.0f)
			{
				m_healWeaponFired = TRUE;
				if (d->m_healWeapon != nullptr && TheWeaponStore != nullptr)
					TheWeaponStore->createAndFireTempWeapon(d->m_healWeapon, obj, obj->getPosition());
			}

			if (BodyModuleInterface *body = obj->getBodyModule())
			{
				const Real maxHp = body->getMaxHealth();
				const UnsignedInt totalFrames = m_totalBuildFrames > 0 ? m_totalBuildFrames : 1u;
				const Real stepHp = maxHp / (Real)totalFrames;

				// 665405..665493: WALL_SEGMENT crossing 20% maxHealth registers obstacle in pathfind map
				if (hasCC3Kind(obj->getTemplate(), "WALL_SEGMENT"))
				{
					const Real threshold = maxHp * 0.2f;
					const Real beforeHp = body->getHealth();
					if (beforeHp < threshold && beforeHp + stepHp >= threshold)
					{
						if (TheAI != nullptr && TheAI->pathfinder() != nullptr)
						{
							TheAI->pathfinder()->removeObjectFromPathfindMap(obj);
							TheAI->pathfinder()->addObjectToPathfindMap(obj);
						}
					}
				}

				if (body->getHealth() < maxHp)
					body->internalChangeHealth(stepHp);

				if (maxHp > 0.0f)
					obj->setConstructionPercent((body->getHealth() / maxHp) * 100.0f);

				// 6654B7..665585: incremental rebuild cost deduction when !m_isFreeBuild
				if (!m_isFreeBuild && m_startHealthFraction < 1.0f && maxHp > 0.0f)
				{
					if (Player *player = obj->getControllingPlayer())
					{
						const Real curFrac = body->getHealth() / maxHp;
						const Real denom = 1.0f - m_startHealthFraction;
						const Real targetFloat = ((curFrac - m_startHealthFraction) / denom) * (Real)m_rebuildTotalCost;
						const Int targetSpent = std::min(m_rebuildTotalCost, (Int)std::ceil((double)targetFloat));
						if (targetSpent > m_moneySpentSoFar && player->getMoney() != nullptr)
						{
							const UnsignedInt delta = (UnsignedInt)(targetSpent - m_moneySpentSoFar);
							if (player->getMoney()->countMoney() < delta)
							{
								pauseBuilding();
							}
							else
							{
								m_moneySpentSoFar += (Int)delta;
								player->getMoney()->withdraw(delta, TRUE);
							}
						}
					}
				}
			}

			checkCompletion();
		}
		return UPDATE_SLEEP_NONE;
	}

	if (waitingOnTimerOrWorker)
		return UPDATE_SLEEP_NONE;

	checkCompletion();
	return UPDATE_SLEEP(LOGICFRAMES_PER_SECOND);
}

//-------------------------------------------------------------------------------------------------
/// 5F6C77 (E2)
void CC3GettingBuiltBehavior::setDelayFrames(UnsignedInt frames)
{
	setWakeFrame(getObject(), frames > 0 ? UPDATE_SLEEP(frames) : UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
/// 5F6D3D (E2)
void CC3GettingBuiltBehavior::addLinkedObject(const Object *other)
{
	if (other == nullptr)
		return;
	const ObjectID id = other->getID();
	for (const LinkedWallEntry &e : m_linkedObjects)
	{
		if (e.id == id)
			return;
	}
	LinkedWallEntry entry;
	entry.id = id;
	entry.pos = *other->getPosition();
	entry.angle = other->getOrientation();
	m_linkedObjects.push_back(entry);
}

//-------------------------------------------------------------------------------------------------
/// 5E360F (E2)
Bool CC3GettingBuiltBehavior::hasLinkedObject(ObjectID id) const
{
	const Object *obj = getObject();
	if (obj != nullptr && id == obj->getID())
		return FALSE;
	for (const LinkedWallEntry &e : m_linkedObjects)
	{
		if (e.id == id)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// 5F6D91 (E2): 0=alive, 1=out of range, 2=missing, 3=dead
Int CC3GettingBuiltBehavior::getLinkedObjectState(Int index, LinkedWallEntry *outEntry) const
{
	if (index < 0 || index >= (Int)m_linkedObjects.size())
		return 1;
	const LinkedWallEntry &e = m_linkedObjects[index];
	if (e.id == INVALID_ID || TheGameLogic == nullptr)
		return 2;
	const Object *other = TheGameLogic->findObjectByID(e.id);
	if (other == nullptr)
		return 2;
	if (outEntry != nullptr)
		*outEntry = e;
	return other->isEffectivelyDead() ? 3 : 0;
}

//-------------------------------------------------------------------------------------------------
/// 5F70E6 (E2)
Bool CC3GettingBuiltBehavior::isPartOfWallGroupActivelyBuilding() const
{
	const Object *obj = getObject();
	if (obj == nullptr || !obj->isEffectivelyDead() || !canStartRebuild())
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// 5F6FC7 (E2)
Real CC3GettingBuiltBehavior::getWallGroupRebuildCost(const Player *player) const
{
	const Object *obj = getObject();
	if (obj == nullptr || !obj->isEffectivelyDead())
		return 0.0f;
	return canStartRebuild() ? getRebuildCost(player) : 0.0f;
}

//-------------------------------------------------------------------------------------------------
/// 5C039F (E2)
Bool CC3GettingBuiltBehavior::canAffordWallGroupRebuild(const Player *player) const
{
	if (player == nullptr || player->getMoney() == nullptr)
		return FALSE;
	const UnsignedInt avail = player->getMoney()->countMoney();
	const Int needed = (Int)std::ceil((double)getWallGroupRebuildCost(player));
	return (Int)avail >= needed;
}

//-------------------------------------------------------------------------------------------------
/// 5F6EF0 (E2)
void CC3GettingBuiltBehavior::startWallGroupBuilding(Bool isFreeBuild)
{
	Object *obj = getObject();
	if (obj != nullptr && obj->isEffectivelyDead())
		startBuilding(isFreeBuild);
}

//-------------------------------------------------------------------------------------------------
/// 5F6E15 (E2)
Bool CC3GettingBuiltBehavior::canCancelLinkedWall() const
{
	const Object *obj = getObject();
	if (obj == nullptr || m_linkedObjects.empty() || !hasCC3Kind(obj->getTemplate(), "WALL_HUB"))
		return FALSE;
	const ObjectID prodId = obj->getProducerID();
	if (prodId == INVALID_ID)
		return FALSE;
	if (obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !m_isRepairingFromDead && !m_isRepairingFromAlive && !m_spawnedWorker)
		return TRUE;
	if (TheGameLogic == nullptr)
		return FALSE;
	for (const LinkedWallEntry &e : m_linkedObjects)
	{
		if (e.id <= prodId || e.id == INVALID_ID)
			continue;
		const Object *seg = TheGameLogic->findObjectByID(e.id);
		const CC3GettingBuiltBehavior *segGb = of(seg);
		if (seg != nullptr && segGb != nullptr && !segGb->isRepairingFromDead() && !segGb->isRepairingFromAlive() &&
		    seg->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		{
			return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// 65A715 (E2)
void CC3GettingBuiltBehavior::cancelLinkedWall()
{
	if (!canCancelLinkedWall() || TheGameLogic == nullptr)
		return;
	Object *obj = getObject();
	Player *player = obj ? obj->getControllingPlayer() : nullptr;
	if (obj == nullptr || player == nullptr)
		return;
	const ObjectID prodId = obj->getProducerID();
	if (prodId == INVALID_ID)
		return;

	for (const LinkedWallEntry &e : m_linkedObjects)
	{
		if (e.id <= prodId || e.id == INVALID_ID)
			continue;
		Object *seg = TheGameLogic->findObjectByID(e.id);
		if (seg == nullptr)
			continue;
		if (seg->isEffectivelyDead())
		{
			TheGameLogic->destroyObject(seg);
			continue;
		}
		CC3GettingBuiltBehavior *segGb = of(seg);
		if (segGb != nullptr && hasCC3Kind(seg->getTemplate(), "WALL_HUB") && e.id > obj->getID())
		{
			segGb->cancelLinkedWall();
			continue;
		}
		if (!RA3WeaponStatuses::isOn(seg, "BUILD_BEING_CANCELED") && (!m_spawnedWorker || e.id > obj->getID()))
		{
			if (player->getMoney() != nullptr && seg->getTemplate() != nullptr)
				player->getMoney()->deposit((UnsignedInt)seg->getTemplate()->calcCostToBuild(player), TRUE);
			RA3WeaponStatuses::set(seg, "BUILD_BEING_CANCELED", TRUE);
			if (seg->getConstructionPercent() > 7.5f)
			{
				seg->kill();
				RA3WeaponStatuses::set(seg, "BUILD_BEING_CANCELED", FALSE);
			}
			else
			{
				TheGameLogic->destroyObject(seg);
			}
		}
	}
	m_spawnedWorker = FALSE;
	m_linkedObjects.clear();
}

//-------------------------------------------------------------------------------------------------
void CC3GettingBuiltBehavior::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
/// 5F71BB (E2): version 10
void CC3GettingBuiltBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 10;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);

	xfer->xferBool(&m_workerRetreating);
	xfer->xferReal(&m_spawnTimerRemaining);
	xfer->xferBool(&m_wasDeadState);
	xfer->xferBool(&m_isActivelyBuilding);
	xfer->xferBool(&m_hasEverCompleted);
	if (version >= 2)
	{
		xfer->xferUnsignedInt(&m_totalBuildFrames);
		xfer->xferBool(&m_healWeaponFired);
	}
	if (version >= 3)
	{
		xfer->xferBool(&m_isRepairingFromDead);
		xfer->xferBool(&m_isInstantBuild);
	}
	if (version >= 4)
		xfer->xferInt(&m_moneySpentSoFar);
	if (version >= 5)
		xfer->xferBool(&m_spawnedWorker);
	if (version >= 7)
	{
		Int count = (Int)m_linkedObjects.size();
		xfer->xferInt(&count);
		if (xfer->getXferMode() == XFER_LOAD)
			m_linkedObjects.assign(count > 0 ? (size_t)count : 0u, LinkedWallEntry());
		for (Int i = 0; i < count; ++i)
		{
			xfer->xferObjectID(&m_linkedObjects[i].id);
			xfer->xferCoord3D(&m_linkedObjects[i].pos);
			xfer->xferReal(&m_linkedObjects[i].angle);
		}
	}
	if (version >= 8)
		xfer->xferBool(&m_needsCompletionCheck);
	if (version >= 9)
		xfer->xferBool(&m_isRepairingFromAlive);
	if (version >= 10)
	{
		xfer->xferBool(&m_isFreeBuild);
		xfer->xferInt(&m_rebuildTotalCost);
		xfer->xferReal(&m_startHealthFraction);
	}
}

//-------------------------------------------------------------------------------------------------
void CC3GettingBuiltBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
