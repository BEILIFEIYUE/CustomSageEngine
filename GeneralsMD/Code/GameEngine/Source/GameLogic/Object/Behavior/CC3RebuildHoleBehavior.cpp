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
// CC3RebuildHoleBehavior.cpp -- Command & Conquer 3 1.9 RebuildHoleBehavior
// (0x66ED65 / 0x5D02A9 ctor, 0x5F7B34 dtor, 0x5F7B93 newWorkerRespawnProcess,
// 0x65B8F2 update, 0x5F7C19 startRebuildProcess, 0x5F7CFA onDie, 0x5F7D56 xfer).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/BuildAssistant.h"
#include "Common/GameState.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CC3GettingBuiltBehavior.h"
#include "GameLogic/Module/CC3RebuildHoleBehavior.h"
#include "GameLogic/Module/RA3CompositeStructureInfoModule.h"
#include "GameLogic/Module/RA3SlavedUpdate.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"

namespace
{

/// 0x6023FA (CC3 E2): transfers hole's SlavedUpdate master (and CompositeStructureInfoModule link)
/// to the newly reconstructed object.
void transferHoleMaster(const Object *hole, Object *reconstructed)
{
	if (hole == nullptr || reconstructed == nullptr || TheGameLogic == nullptr)
		return;
	const RA3SlavedUpdate *holeSlaved = RA3SlavedUpdate::of(hole);
	if (holeSlaved == nullptr || holeSlaved->getSlaverID() == INVALID_ID)
		return;
	Object *master = TheGameLogic->findObjectByID(holeSlaved->getSlaverID());
	if (master == nullptr)
		return;
	if (RA3SlavedUpdate *dstSlaved = RA3SlavedUpdate::of(reconstructed))
		dstSlaved->onEnslave(master);
	if (RA3CompositeStructureInfoModule *comp = RA3CompositeStructureInfoModule::of(master))
	{
		if (comp->matchesTemplate(reconstructed->getTemplate()))
			comp->addChild(reconstructed->getID());
	}
}

} // namespace

//-------------------------------------------------------------------------------------------------
void CC3RebuildHoleBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "WorkerTemplate", INI::parseAsciiString, nullptr, offsetof(CC3RebuildHoleBehaviorModuleData, m_workerTemplateName) },
		{ "WorkerRespawnDelaySeconds", INI::parseReal, nullptr, offsetof(CC3RebuildHoleBehaviorModuleData, m_workerRespawnDelaySeconds) },
		{ "HoleHealthRegenPercentPerSecond", INI::parsePercentToReal, nullptr, offsetof(CC3RebuildHoleBehaviorModuleData, m_holeHealthRegenPercentPerSecond) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
CC3RebuildHoleBehavior::CC3RebuildHoleBehavior(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
/// 0x5F7B34 (CC3 E2): destroys spawned worker if still alive.
CC3RebuildHoleBehavior::~CC3RebuildHoleBehavior()
{
	if (m_workerID != INVALID_ID && TheGameLogic != nullptr)
	{
		if (Object *worker = TheGameLogic->findObjectByID(m_workerID))
			TheGameLogic->destroyObject(worker);
		m_workerID = INVALID_ID;
	}
}

//-------------------------------------------------------------------------------------------------
CC3RebuildHoleBehavior *CC3RebuildHoleBehavior::of(const Object *obj)
{
	if (obj == nullptr)
		return nullptr;
	static const NameKeyType key = NAMEKEY("CC3RebuildHoleBehavior");
	return static_cast<CC3RebuildHoleBehavior *>(obj->findUpdateModule(key));
}

//-------------------------------------------------------------------------------------------------
/// 0x5F7B93 (CC3 E2): destroys existing worker if provided, schedules m_workerRespawnFrame =
/// now + WorkerRespawnDelay, and unmasks the hole + clears UNATTACKABLE.
void CC3RebuildHoleBehavior::newWorkerRespawnProcess(Object *existingWorker)
{
	const CC3RebuildHoleBehaviorModuleData *d = getCC3RebuildHoleBehaviorModuleData();
	if (existingWorker != nullptr && TheGameLogic != nullptr)
		TheGameLogic->destroyObject(existingWorker);
	m_workerID = INVALID_ID;

	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	const Int delayFrames = (Int)(d->m_workerRespawnDelaySeconds * (Real)LOGICFRAMES_PER_SECOND);
	m_workerRespawnFrame = now + (UnsignedInt)(delayFrames > 0 ? delayFrames : 1);

	Object *hole = getObject();
	if (hole != nullptr)
	{
		hole->maskObject(FALSE);
		RA3WeaponStatuses::set(hole, "UNATTACKABLE", FALSE);
	}
}

//-------------------------------------------------------------------------------------------------
/// 0x5F7C19 (CC3 E2): records rebuild template & spawner ID and begins respawn countdown.
void CC3RebuildHoleBehavior::startRebuildProcess(const ThingTemplate *rebuild, ObjectID spawnerID)
{
	m_rebuildTemplate = rebuild;
	m_spawnerObjectID = spawnerID;
	if (spawnerID != INVALID_ID && TheGameLogic != nullptr)
	{
		if (const Object *spawner = TheGameLogic->findObjectByID(spawnerID))
			m_spawnerPurchasePrice = RA3ObjectExtension::purchasePrice(spawner);
	}
	Object *worker = (m_workerID != INVALID_ID && TheGameLogic != nullptr) ? TheGameLogic->findObjectByID(m_workerID) : nullptr;
	newWorkerRespawnProcess(worker);
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
/// 0x65B8F2 (CC3 E2): 1-second tick handling workerless or worker-assisted reconstruction,
/// attacker transfer, hole health regeneration, and DEATH_FADED hole cleanup on completion.
UpdateSleepTime CC3RebuildHoleBehavior::update()
{
	const CC3RebuildHoleBehaviorModuleData *d = getCC3RebuildHoleBehaviorModuleData();
	Object *hole = getObject();
	if (hole == nullptr || hole->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;

	Object *worker = nullptr;
	Object *reconstructing = nullptr;

	if (m_workerID != INVALID_ID)
	{
		worker = TheGameLogic->findObjectByID(m_workerID);
		if (worker == nullptr)
			newWorkerRespawnProcess(nullptr);
	}

	if (m_reconstructingID != INVALID_ID)
	{
		reconstructing = TheGameLogic->findObjectByID(m_reconstructingID);
		if (reconstructing == nullptr)
		{
			newWorkerRespawnProcess(worker);
			worker = nullptr;
			m_reconstructingID = INVALID_ID;
		}
	}

	const UnsignedInt now = TheGameLogic->getFrame();
	if (worker == nullptr && m_workerRespawnFrame != 0 && now >= m_workerRespawnFrame)
	{
		m_workerRespawnFrame = 0;
		if (m_rebuildTemplate == nullptr)
			return UPDATE_SLEEP_FOREVER;

		if (!d->m_workerTemplateName.isEmpty())
		{
			if (m_workerTemplate == nullptr && TheThingFactory != nullptr)
				m_workerTemplate = TheThingFactory->findTemplate(d->m_workerTemplateName);
			if (m_workerTemplate != nullptr)
				worker = TheThingFactory->newObject(m_workerTemplate, hole->getTeam());
			if (worker != nullptr)
			{
				worker->setPosition(hole->getPosition());
				m_workerID = worker->getID();
				if (AIUpdateInterface *ai = worker->getAIUpdateInterface())
				{
					if (reconstructing == nullptr)
					{
						if (TheAI && TheAI->pathfinder())
							TheAI->pathfinder()->removeObjectFromPathfindMap(hole);
						reconstructing = ai->construct(
							m_rebuildTemplate, hole->getPosition(), hole->getOrientation(),
							hole->getControllingPlayer(), TRUE);
						if (reconstructing == nullptr)
							return UPDATE_SLEEP_FOREVER;
					}
					else
					{
						ai->aiResumeConstruction(reconstructing, CMD_FROM_AI);
					}
				}
				worker->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNSELECTABLE));
			}
		}
		else
		{
			// 0x65B9AE..0x65BA4B (CC3 E2): workerless self-reconstruction at the hole's spot
			if (TheAI && TheAI->pathfinder())
				TheAI->pathfinder()->removeObjectFromPathfindMap(hole);
			Player *owner = hole->getControllingPlayer();
			reconstructing = TheThingFactory->newObject(
				m_rebuildTemplate, hole->getTeam(), MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDER_CONSTRUCTION));
			if (reconstructing == nullptr)
				return UPDATE_SLEEP_FOREVER;

			Coord3D pos = *hole->getPosition();
			if (TheTerrainLogic != nullptr)
				pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
			reconstructing->setPosition(&pos);
			reconstructing->setOrientation(hole->getOrientation());
			if (TheAI && TheAI->pathfinder())
				TheAI->pathfinder()->addObjectToPathfindMap(reconstructing);
			if (owner != nullptr)
				owner->onStructureCreated(hole, reconstructing);

			if (CC3GettingBuiltBehavior *gb = CC3GettingBuiltBehavior::of(reconstructing))
			{
				if (BodyModuleInterface *rBody = reconstructing->getBodyModule())
					rBody->internalChangeHealth(1.0f - rBody->getHealth());
				gb->setInstantBuild(TRUE);
				gb->startBuilding(TRUE);
			}
			else if (RA3StructureUnpackUpdate *unpack = RA3StructureUnpackUpdate::of(reconstructing))
			{
				unpack->begin(hole, 0, RA3StructureUnpackUpdate::RA3_FULLHP_OTHER);
			}
			else
			{
				RA3StructureUnpackUpdate::complete(reconstructing, hole);
			}

			ModelConditionFlags clearMc, setMc;
			setMc.set(MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED);
			setMc.set(MODELCONDITION_PARTIALLY_CONSTRUCTED);
			reconstructing->clearAndSetModelConditionFlags(clearMc, setMc);
		}

		if (reconstructing != nullptr)
		{
			for (Object *obj = TheGameLogic->getFirstObject(); obj != nullptr; obj = obj->getNextObject())
			{
				if (AIUpdateInterface *ai = obj->getAI())
					ai->transferAttack(hole->getID(), reconstructing->getID());
			}
			m_reconstructingID = reconstructing->getID();
			reconstructing->setProducer(hole);
			if (m_spawnerPurchasePrice > 0.0f)
				RA3ObjectExtension::setPurchasePrice(reconstructing, m_spawnerPurchasePrice);
			else if (Player *owner = hole->getControllingPlayer())
				RA3ObjectExtension::setPurchasePrice(reconstructing, (Real)m_rebuildTemplate->calcCostToBuild(owner));
		}

		hole->maskObject(TRUE);
		RA3WeaponStatuses::set(hole, "UNATTACKABLE", TRUE);
	}

	const UnsignedInt sleepFrames = LOGICFRAMES_PER_SECOND;
	BodyModuleInterface *body = hole->getBodyModule();
	if (body != nullptr && d->m_holeHealthRegenPercentPerSecond > 0.0f && body->getHealth() < body->getMaxHealth())
	{
		// 0x65BC35..0x65BC59 (CC3 E2): heals (HoleHealthRegenPercentPerSecond / sleepFrames) * curMaxHealth per tick
		DamageInfo healingInfo;
		healingInfo.in.m_amount = (d->m_holeHealthRegenPercentPerSecond / (Real)sleepFrames) * body->getMaxHealth();
		healingInfo.in.m_sourceID = hole->getID();
		healingInfo.in.m_damageType = DAMAGE_HEALING;
		healingInfo.in.m_deathType = DEATH_NONE;
		body->attemptHealing(&healingInfo);
	}

	if (reconstructing != nullptr)
	{
		const Bool sold = reconstructing->testStatus(OBJECT_STATUS_SOLD);
		const Bool underConstruction = reconstructing->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION);
		if (sold || !underConstruction)
		{
			const CC3GettingBuiltBehavior *gb = CC3GettingBuiltBehavior::of(reconstructing);
			if (sold || gb == nullptr || !reconstructing->isEffectivelyDead())
			{
				if (TheScriptEngine != nullptr && !hole->getName().isEmpty())
					TheScriptEngine->transferObjectName(hole->getName(), reconstructing);
				if (worker != nullptr)
				{
					TheGameLogic->destroyObject(worker);
					m_workerID = INVALID_ID;
				}
				transferHoleMaster(hole, reconstructing);
				m_reconstructingID = INVALID_ID;
				// 0x65BCC7..0x65BCCF (CC3 E2): kill with DAMAGE_UNRESISTABLE + DEATH_FADED so DestroyDie(FADED) removes hole cleanly
				hole->kill(DAMAGE_UNRESISTABLE, DEATH_FADED);
				return UPDATE_SLEEP_FOREVER;
			}
		}
	}

	return UPDATE_SLEEP(sleepFrames);
}

//-------------------------------------------------------------------------------------------------
/// 0x5F7CFA (CC3 E2): cleans up spawned worker if any; leaves hole death handling to its DieModules
/// (DestroyDie on FADED vs SlowDeath on normal/suicided deaths).
void CC3RebuildHoleBehavior::onDie(const DamageInfo * /*damageInfo*/)
{
	if (m_workerID != INVALID_ID && TheGameLogic != nullptr)
	{
		if (Object *worker = TheGameLogic->findObjectByID(m_workerID))
			TheGameLogic->destroyObject(worker);
		m_workerID = INVALID_ID;
	}
}

//-------------------------------------------------------------------------------------------------
void CC3RebuildHoleBehavior::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void CC3RebuildHoleBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);

	xfer->xferObjectID(&m_workerID);
	xfer->xferObjectID(&m_reconstructingID);
	xfer->xferObjectID(&m_spawnerObjectID);
	xfer->xferUnsignedInt(&m_workerRespawnFrame);

	AsciiString workerTemplateName = m_workerTemplate ? m_workerTemplate->getName() : AsciiString::TheEmptyString;
	xfer->xferAsciiString(&workerTemplateName);
	if (xfer->getXferMode() == XFER_LOAD)
		m_workerTemplate = (!workerTemplateName.isEmpty() && TheThingFactory) ? TheThingFactory->findTemplate(workerTemplateName) : nullptr;

	AsciiString rebuildTemplateName = m_rebuildTemplate ? m_rebuildTemplate->getName() : AsciiString::TheEmptyString;
	xfer->xferAsciiString(&rebuildTemplateName);
	if (xfer->getXferMode() == XFER_LOAD)
		m_rebuildTemplate = (!rebuildTemplateName.isEmpty() && TheThingFactory) ? TheThingFactory->findTemplate(rebuildTemplateName) : nullptr;

	xfer->xferReal(&m_spawnerPurchasePrice);
	xfer->xferBool(&m_transferBombs);
}

//-------------------------------------------------------------------------------------------------
void CC3RebuildHoleBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
