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
// RA3AutoHealBehavior.cpp -- 1:1 Red Alert 3 module for AutoHealBehavior.xsd
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/Thing.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Anim2D.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ParticleSys.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3AutoHealBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"

namespace
{
struct RA3AutoHealPlayerScanHelper
{
	KindOfMaskType m_kindOfToTest;
	KindOfMaskType m_forbiddenKindOf;
	Object *m_theHealer;
	ObjectPointerList *m_objectList;
	Bool m_skipSelfForHealing;
};

void checkForRA3AutoHeal(Object *testObj, void *userData)
{
	RA3AutoHealPlayerScanHelper *helper = static_cast<RA3AutoHealPlayerScanHelper *>(userData);
	ObjectPointerList *listToAddTo = helper->m_objectList;

	if (testObj->isEffectivelyDead())
		return;
	if (testObj->getControllingPlayer() != helper->m_theHealer->getControllingPlayer())
		return;
	if (testObj->isOffMap())
		return;
	if (helper->m_skipSelfForHealing && testObj == helper->m_theHealer)
		return;
	if (!testObj->isAnyKindOf(helper->m_kindOfToTest))
		return;
	if (testObj->isAnyKindOf(helper->m_forbiddenKindOf))
		return;
	if (testObj->getBodyModule()->getHealth() >= testObj->getBodyModule()->getMaxHealth())
		return;

	listToAddTo->push_back(testObj);
}

Bool ra3AutoHealTruncOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AUTOHEAL_TRUNC_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
} // namespace

//-------------------------------------------------------------------------------------------------
RA3AutoHealBehavior *RA3AutoHealBehavior::of(Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3AutoHealBehavior");
	return obj ? static_cast<RA3AutoHealBehavior *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3AutoHealBehavior::effectiveHealingDelay() const
{
	const RA3AutoHealBehaviorModuleData *d = getRA3AutoHealBehaviorModuleData();
	return d->m_healingDelayR4 != UINT_MAX && ra3AutoHealTruncOn() ? d->m_healingDelayR4 : d->m_healingDelay;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3AutoHealBehavior::effectiveStartHealingDelay() const
{
	const RA3AutoHealBehaviorModuleData *d = getRA3AutoHealBehaviorModuleData();
	return d->m_startHealingDelayR4 != UINT_MAX && ra3AutoHealTruncOn() ? d->m_startHealingDelayR4 : d->m_startHealingDelay;
}

//-------------------------------------------------------------------------------------------------
RA3AutoHealBehavior::RA3AutoHealBehavior(Thing *thing, const ModuleData *moduleData) : UpdateModule(thing, moduleData)
{
	const RA3AutoHealBehaviorModuleData *d = getRA3AutoHealBehaviorModuleData();

	m_radiusParticleSystemID = INVALID_PARTICLE_SYSTEM_ID;
	m_soonestHealFrame = 0;
	m_stopped = false;

	if (d->m_initiallyActive)
	{
		giveSelfUpgrade();
		UnsignedInt delay = effectiveHealingDelay();
		setWakeFrame(getObject(), UPDATE_SLEEP(GameLogicRandomValue(1, delay)));
	}
	else
	{
		setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
	}
}

//-------------------------------------------------------------------------------------------------
RA3AutoHealBehavior::~RA3AutoHealBehavior()
{
	if (m_radiusParticleSystemID != INVALID_PARTICLE_SYSTEM_ID)
		TheParticleSystemManager->destroyParticleSystemByID(m_radiusParticleSystemID);
}

//-------------------------------------------------------------------------------------------------
void RA3AutoHealBehavior::stopHealing()
{
	m_stopped = true;
	m_soonestHealFrame = FOREVER;
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
void RA3AutoHealBehavior::undoUpgrade()
{
	m_soonestHealFrame = 0;
	setUpgradeExecuted(FALSE);
}

//-------------------------------------------------------------------------------------------------
void RA3AutoHealBehavior::onDamage(DamageInfo * /*damageInfo*/)
{
	if (m_stopped)
		return;

	const RA3AutoHealBehaviorModuleData *d = getRA3AutoHealBehaviorModuleData();
	if (isUpgradeActive() && d->m_radius == 0.0f)
	{
		const UnsignedInt startDelay = effectiveStartHealingDelay();
		if (startDelay > 0)
		{
			setWakeFrame(getObject(), UPDATE_SLEEP(startDelay));
		}
		else if (TheGameLogic->getFrame() > m_soonestHealFrame)
		{
			setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
		}
	}
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3AutoHealBehavior::update()
{
	if (m_stopped)
		return UPDATE_SLEEP_FOREVER;

	Object *obj = getObject();
	const RA3AutoHealBehaviorModuleData *d = getRA3AutoHealBehaviorModuleData();
	const UnsignedInt healDelay = effectiveHealingDelay();

	if (!isUpgradeActive() || obj->isEffectivelyDead())
	{
		DEBUG_ASSERTCRASH(isUpgradeActive(), ("hmm, this should not be possible"));
		return UPDATE_SLEEP_FOREVER;
	}

	if (!d->m_ra3RequiredStatus.empty())
	{
		Bool on = FALSE;
		for (const AsciiString &st : d->m_ra3RequiredStatus)
			if (RA3WeaponStatuses::isOn(obj, st.str()))
				on = TRUE;
		if (!on)
			return UPDATE_SLEEP(healDelay > 0 ? healDelay : 1);
	}

	createEmitters();

	if (d->m_affectsWholePlayer)
	{
		ObjectPointerList objectsToHeal;
		Player *owningPlayer = getObject()->getControllingPlayer();
		if (owningPlayer)
		{
			RA3AutoHealPlayerScanHelper helper;
			helper.m_kindOfToTest = d->m_kindOf;
			helper.m_forbiddenKindOf = d->m_forbiddenKindOf;
			helper.m_objectList = &objectsToHeal;
			helper.m_theHealer = getObject();
			helper.m_skipSelfForHealing = d->m_skipSelfForHealing;

			owningPlayer->iterateObjects(checkForRA3AutoHeal, &helper);

			for (ObjectPointerListIterator iter = objectsToHeal.begin(); iter != objectsToHeal.end(); ++iter)
			{
				pulseHealObject(*iter);
			}
			objectsToHeal.clear();
		}
		return UPDATE_SLEEP(healDelay);
	}
	else if (d->m_radius == 0.0f)
	{
		BodyModuleInterface *body = obj->getBodyModule();
		if (body->getHealth() < body->getMaxHealth())
		{
			pulseHealObject(obj);
			return UPDATE_SLEEP(healDelay);
		}
		else
		{
			return UPDATE_SLEEP_FOREVER;
		}
	}
	else
	{
		PartitionFilterRelationship relationship(obj, PartitionFilterRelationship::ALLOW_ALLIES);
		PartitionFilterSameMapStatus filterMapStatus(obj);
		PartitionFilterAlive filterAlive;
		PartitionFilter *filters[] = { &relationship, &filterAlive, &filterMapStatus, nullptr };

		ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj->getPosition(), d->m_radius, FROM_CENTER_2D, filters);
		MemoryPoolObjectHolder hold(iter);
		for (obj = iter->first(); obj; obj = iter->next())
		{
			BodyModuleInterface *body = obj->getBodyModule();
			if (body->getHealth() < body->getMaxHealth())
			{
				if (obj->isAnyKindOf(d->m_kindOf) && !obj->isAnyKindOf(d->m_forbiddenKindOf))
				{
					if (!d->m_skipSelfForHealing || obj != getObject())
					{
						pulseHealObject(obj);

						if (d->m_singleBurst && TheGameLogic->getDrawIconUI())
						{
							if (TheAnim2DCollection && TheGlobalData->m_getHealedAnimationName.isEmpty() == FALSE)
							{
								Anim2DTemplate *animTemplate = TheAnim2DCollection->findTemplate(TheGlobalData->m_getHealedAnimationName);
								if (animTemplate)
								{
									Coord3D iconPosition;
									iconPosition.set(obj->getPosition()->x,
										obj->getPosition()->y,
										obj->getPosition()->z + obj->getGeometryInfo().getMaxHeightAbovePosition());
									TheInGameUI->addWorldAnimation(animTemplate, &iconPosition, WORLD_ANIM_FADE_ON_EXPIRE,
										TheGlobalData->m_getHealedAnimationDisplayTimeInSeconds,
										TheGlobalData->m_getHealedAnimationZRisePerSecond);
								}
							}
						}
					}
				}
			}
		}

		return UPDATE_SLEEP(d->m_singleBurst ? UPDATE_SLEEP_FOREVER : healDelay);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AutoHealBehavior::pulseHealObject(Object *obj)
{
	if (m_stopped)
		return;

	const RA3AutoHealBehaviorModuleData *data = getRA3AutoHealBehaviorModuleData();
	const Bool ra3BehaviorsNew = RA3Pathfinder::ra3Rules4Game() &&
		!(GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD") && GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD")[0] == '1');
	if (ra3BehaviorsNew && data->m_healOnlyIfNotInCombat && obj->getStatusBits().test(OBJECT_STATUS_IS_ATTACKING))
		return;
	if (ra3BehaviorsNew && data->m_healOnlyIfNotUnderAttack)
	{
		if (const BodyModuleInterface *body = obj->getBodyModule())
		{
			const UnsignedInt *lastTs = body->getLastDamageTimestamp();
			if (lastTs && *lastTs != 0 &&
				TheGameLogic->getFrame() < *lastTs + (effectiveStartHealingDelay() > 0 ? effectiveStartHealingDelay() : 30))
				return;
		}
	}

	if (data->m_radius == 0.0f)
		obj->attemptHealing(data->m_healingAmount, getObject());
	else
		obj->attemptHealingFromSoleBenefactor(data->m_healingAmount, getObject(), effectiveHealingDelay());

	ParticleSystem *system = TheParticleSystemManager->createParticleSystem(data->m_unitHealPulseParticleSystemTmpl);
	if (system)
	{
		system->setPosition(obj->getPosition());
	}

	m_soonestHealFrame = TheGameLogic->getFrame() + effectiveHealingDelay();
}

//-------------------------------------------------------------------------------------------------
void RA3AutoHealBehavior::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
	RA3UpgradeMux::upgradeMuxCRC(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3AutoHealBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);

	UpdateModule::xfer(xfer);
	RA3UpgradeMux::upgradeMuxXfer(xfer);
	xfer->xferUser(&m_radiusParticleSystemID, sizeof(ParticleSystemID));
	xfer->xferUnsignedInt(&m_soonestHealFrame);
	xfer->xferBool(&m_stopped);
}

//-------------------------------------------------------------------------------------------------
void RA3AutoHealBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
	RA3UpgradeMux::upgradeMuxLoadPostProcess();
}

//-------------------------------------------------------------------------------------------------
void RA3AutoHealBehavior::createEmitters()
{
	if (m_radiusParticleSystemID == INVALID_PARTICLE_SYSTEM_ID)
	{
		const RA3AutoHealBehaviorModuleData *d = getRA3AutoHealBehaviorModuleData();
		ParticleSystem *particleSystem = TheParticleSystemManager->createParticleSystem(d->m_radiusParticleSystemTmpl);
		if (particleSystem)
		{
			particleSystem->setPosition(getObject()->getPosition());
			m_radiusParticleSystemID = particleSystem->getSystemID();
		}
	}
}
