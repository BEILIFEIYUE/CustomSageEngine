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

// RA3HelicopterSlowDeathBehavior.cpp -- Red Alert 3 1.12 (0x703E10) / CC3 1.9
// (0x66EDE3, 0x665640, 0x65AF02, 0x5E36B6) HelicopterSlowDeathBehavior.

#include "PreRTS.h"

#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/RandomValue.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3HelicopterSlowDeathBehavior.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"
#include "GameLogic/TerrainLogic.h"
#include "WWMath/matrix3d.h"

#include <cmath>

//-------------------------------------------------------------------------------------------------
RA3HelicopterSlowDeathBehaviorModuleData::RA3HelicopterSlowDeathBehaviorModuleData()
{
	m_spiralOrbitTurnRate = (140.0f * PI / 180.0f) / (Real)LOGICFRAMES_PER_SECOND;
	m_spiralOrbitForwardSpeed = 0.0f;
	m_spiralOrbitForwardSpeedDamping = 1.0f;
	m_minSelfSpin = (100.0f * PI / 180.0f) / (Real)LOGICFRAMES_PER_SECOND;
	m_maxSelfSpin = (300.0f * PI / 180.0f) / (Real)LOGICFRAMES_PER_SECOND;
	m_selfSpinUpdateDelay = 0.0f;
	m_selfSpinUpdateAmount = 0.0f;
	m_fallHowFast = 0.5f;
	m_maxBraking = 99999.0f;
}

//-------------------------------------------------------------------------------------------------
void RA3HelicopterSlowDeathBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SlowDeathBehaviorModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SpiralOrbitTurnRate", INI::parseAngularVelocityReal, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_spiralOrbitTurnRate) },
		{ "SpiralOrbitForwardSpeed", INI::parseVelocityReal, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_spiralOrbitForwardSpeed) },
		{ "SpiralOrbitForwardSpeedDamping", INI::parseReal, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_spiralOrbitForwardSpeedDamping) },
		{ "MinSelfSpin", INI::parseAngularVelocityReal, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_minSelfSpin) },
		{ "MaxSelfSpin", INI::parseAngularVelocityReal, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_maxSelfSpin) },
		{ "SelfSpinUpdateDelay", INI::parseDurationReal, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_selfSpinUpdateDelay) },
		{ "SelfSpinUpdateAmount", INI::parseAngularVelocityReal, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_selfSpinUpdateAmount) },
		{ "FallHowFast", INI::parsePercentToReal, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_fallHowFast) },
		{ "MaxBraking", INI::parseAccelerationReal, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_maxBraking) },
		{ "SoundDeathLoop", INI::parseAsciiString, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_soundDeathLoop) },
		{ "MinBladeFlyOffDelay", INI::parseDurationReal, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_minBladeFlyOffDelay) },
		{ "MaxBladeFlyOffDelay", INI::parseDurationReal, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_maxBladeFlyOffDelay) },
		{ "BladeObjectName", INI::parseAsciiString, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_bladeObjectName) },
		{ "BladeBoneName", INI::parseAsciiString, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_bladeBoneName) },
		{ "FXBlade", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_fxBlade) },
		{ "OCLBlade", RA3ObjectCreationListStore::parseRA3ObjectCreationList, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_oclBlade) },
		{ "FXHitGround", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_fxHitGround) },
		{ "OCLHitGround", RA3ObjectCreationListStore::parseRA3ObjectCreationList, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_oclHitGround) },
		{ "FXFinalBlowUp", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_fxFinalBlowUp) },
		{ "OCLFinalBlowUp", RA3ObjectCreationListStore::parseRA3ObjectCreationList, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_oclFinalBlowUp) },
		{ "DelayFromGroundToFinalDeath", INI::parseDurationReal, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_delayFromGroundToFinalDeath) },
		{ "FinalRubbleObject", INI::parseAsciiString, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_finalRubbleObject) },
		{ "OCLEjectPilot", RA3ObjectCreationListStore::parseRA3ObjectCreationList, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_oclEjectPilot) },
		{ "AttachParticle", INI::parseAsciiString, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_attachParticleName) },
		{ "AttachParticleBone", INI::parseAsciiString, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_attachParticleBone) },
		{ "AttachParticleLoc", INI::parseCoord3D, nullptr, offsetof(RA3HelicopterSlowDeathBehaviorModuleData, m_attachParticleLoc) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3HelicopterSlowDeathBehavior::RA3HelicopterSlowDeathBehavior(Thing *thing, const ModuleData *moduleData)
	: RA3SlowDeathBehavior(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3HelicopterSlowDeathBehavior::~RA3HelicopterSlowDeathBehavior()
{
	stopDeathSound();
}

//-------------------------------------------------------------------------------------------------
void RA3HelicopterSlowDeathBehavior::stopDeathSound()
{
	if (TheAudio != nullptr && m_deathSound.isCurrentlyPlaying())
	{
		TheAudio->removeAudioEvent(m_deathSound.getPlayingHandle());
		m_deathSound.setPlayingHandle(0);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3HelicopterSlowDeathBehavior::onDelete()
{
	stopDeathSound();
	RA3SlowDeathBehavior::onDelete();
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x665640 / RA3 1.12 0x703E10: initialize downward spiral, self spin, blade timer, and locomotor gravity.
void RA3HelicopterSlowDeathBehavior::beginSlowDeath(const DamageInfo *damageInfo)
{
	RA3SlowDeathBehavior::beginSlowDeath(damageInfo);

	Object *obj = getObject();
	if (obj == nullptr)
		return;

	if (Drawable *draw = obj->getDrawable())
		draw->stopAmbientSound();

	const RA3HelicopterSlowDeathBehaviorModuleData *d = getRA3HelicopterSlowDeathBehaviorModuleData();
	if (d->m_soundDeathLoop.isNotEmpty() && TheAudio != nullptr)
	{
		stopDeathSound();
		m_deathSound.setEventName(d->m_soundDeathLoop);
		m_deathSound.setObjectID(obj->getID());
		m_deathSound.setPlayingHandle(TheAudio->addAudioEvent(&m_deathSound));
	}

	const Real minBlade = d->m_minBladeFlyOffDelay > 0.0f ? d->m_minBladeFlyOffDelay : 0.0f;
	const Real maxBlade = d->m_maxBladeFlyOffDelay > minBlade ? d->m_maxBladeFlyOffDelay : minBlade;
	m_bladeFlyOffFrame = (UnsignedInt)GameLogicRandomValueReal(minBlade, maxBlade);

	m_orbitDirection = 1;
	m_forwardAngle = obj->getOrientation();
	m_forwardSpeed = d->m_spiralOrbitForwardSpeed;
	m_selfSpin = d->m_minSelfSpin;
	m_selfSpinTowardsMax = TRUE;
	m_lastSelfSpinUpdateFrame = 0;
	m_hitGroundFrame = 0;
	m_verticalSpeed = 0.0f;

	if (AIUpdateInterface *ai = obj->getAIUpdateInterface())
	{
		if (Locomotor *loco = ai->getCurLocomotor())
		{
			const Real grav = TheGlobalData != nullptr ? TheGlobalData->m_gravity : -1.0f;
			loco->setMaxLift(-grav * (1.0f - d->m_fallHowFast));
			loco->setMaxBraking(d->m_maxBraking);
		}
	}

	if (d->m_oclEjectPilot != nullptr && obj->getVeterancyLevel() > LEVEL_REGULAR)
		RA3ObjectCreationList::create(d->m_oclEjectPilot, obj, nullptr);
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x65AF02 / RA3 1.12 0x703E10: step spiral descent, self-spin oscillation, blade detachment, ground hit, and final blowup.
UpdateSleepTime RA3HelicopterSlowDeathBehavior::update()
{
	RA3SlowDeathBehavior::update();
	if (!isSlowDeathActivated())
		return UPDATE_SLEEP_NONE;

	Object *obj = getObject();
	if (obj == nullptr)
		return UPDATE_SLEEP_NONE;

	const RA3HelicopterSlowDeathBehaviorModuleData *d = getRA3HelicopterSlowDeathBehaviorModuleData();
	const UnsignedInt now = TheGameLogic != nullptr ? TheGameLogic->getFrame() : 0;

	if (m_hitGroundFrame == 0)
	{
		Matrix3D xform = *obj->getTransformMatrix();
		xform.Rotate_Z((Real)m_orbitDirection * m_selfSpin);
		obj->setTransformMatrix(&xform);

		const UnsignedInt delayFrames = d->m_selfSpinUpdateDelay > 0.0f ? (UnsignedInt)d->m_selfSpinUpdateDelay : 0;
		if (delayFrames > 0 && now - m_lastSelfSpinUpdateFrame >= delayFrames)
		{
			if (m_selfSpinTowardsMax)
			{
				m_selfSpin += d->m_selfSpinUpdateAmount;
				if (m_selfSpin > d->m_maxSelfSpin)
				{
					m_selfSpin = d->m_maxSelfSpin;
					m_selfSpinTowardsMax = FALSE;
				}
			}
			else
			{
				m_selfSpin -= d->m_selfSpinUpdateAmount;
				if (m_selfSpin < d->m_minSelfSpin)
				{
					m_selfSpin = d->m_minSelfSpin;
					m_selfSpinTowardsMax = TRUE;
				}
			}
			m_lastSelfSpinUpdateFrame = now;
		}

		Coord3D force;
		force.x = cosf(m_forwardAngle) * m_forwardSpeed;
		force.y = sinf(m_forwardAngle) * m_forwardSpeed;
		force.z = 0.0f;

		PhysicsBehavior *phys = obj->getPhysics();
		if (phys != nullptr && RA3PhysicsBehavior::ra3KeepsForces())
		{
			phys->applyMotiveForce(&force);
		}
		else
		{
			const Real grav = TheGlobalData != nullptr ? TheGlobalData->m_gravity : -1.0f;
			m_verticalSpeed += grav * d->m_fallHowFast;
			Coord3D pos = *obj->getPosition();
			pos.x += force.x;
			pos.y += force.y;
			pos.z += m_verticalSpeed;
			obj->setPosition(&pos);
		}

		m_forwardAngle += (Real)m_orbitDirection * d->m_spiralOrbitTurnRate;
		m_forwardSpeed *= d->m_spiralOrbitForwardSpeedDamping;

		if (m_bladeFlyOffFrame != 0)
		{
			--m_bladeFlyOffFrame;
			if (m_bladeFlyOffFrame == 0)
			{
				Coord3D bladePos = *obj->getPosition();
				if (Drawable *draw = obj->getDrawable())
				{
					if (d->m_bladeBoneName.isNotEmpty())
						draw->getPristineBonePositions(d->m_bladeBoneName.str(), 0, &bladePos, nullptr, 1);
				}
				if (d->m_fxBlade != nullptr)
					SageFXList::doFXPos(d->m_fxBlade, &bladePos);
				if (d->m_oclBlade != nullptr)
					RA3ObjectCreationList::create(d->m_oclBlade, obj, &bladePos, nullptr, (Bool)TRUE);
			}
		}

		const Coord3D *pos = obj->getPosition();
		const Real groundZ = TheTerrainLogic != nullptr
			? TheTerrainLogic->getLayerHeight(pos->x, pos->y, obj->getLayer())
			: 0.0f;
		if (pos->z <= groundZ + 1.0f)
		{
			m_hitGroundFrame = now != 0 ? now : 1;
			if (d->m_fxHitGround != nullptr)
				SageFXList::doFXObj(d->m_fxHitGround, obj);
			if (d->m_oclHitGround != nullptr)
				RA3ObjectCreationList::create(d->m_oclHitGround, obj, nullptr);

			if (AIUpdateInterface *ai = obj->getAIUpdateInterface())
			{
				if (Locomotor *loco = ai->getCurLocomotor())
					loco->setCloseEnoughDist(0.0f);
			}
			obj->setModelConditionState(MODELCONDITION_SPECIAL_DAMAGED);
			stopDeathSound();
		}
	}

	if (m_hitGroundFrame != 0)
	{
		if ((Real)(now - m_hitGroundFrame) > d->m_delayFromGroundToFinalDeath)
		{
			if (d->m_fxFinalBlowUp != nullptr)
				SageFXList::doFXObj(d->m_fxFinalBlowUp, obj);
			if (d->m_oclFinalBlowUp != nullptr)
				RA3ObjectCreationList::create(d->m_oclFinalBlowUp, obj, nullptr);

			if (d->m_finalRubbleObject.isNotEmpty() && TheThingFactory != nullptr)
			{
				if (const ThingTemplate *rubbleTmpl = TheThingFactory->findTemplate(d->m_finalRubbleObject))
				{
					Object *rubble = TheThingFactory->newObject(rubbleTmpl, obj->getTeam());
					if (rubble != nullptr)
						rubble->setTransformMatrix(obj->getTransformMatrix());
				}
			}

			if (TheGameLogic != nullptr)
				TheGameLogic->destroyObject(obj);
		}
	}

	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3HelicopterSlowDeathBehavior::crc(Xfer *xfer)
{
	RA3SlowDeathBehavior::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x5E36B6: serialize spiral/spin/blade/ground state.
void RA3HelicopterSlowDeathBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3SlowDeathBehavior::xfer(xfer);

	xfer->xferInt(&m_orbitDirection);
	xfer->xferReal(&m_forwardAngle);
	xfer->xferReal(&m_forwardSpeed);
	xfer->xferReal(&m_selfSpin);
	xfer->xferBool(&m_selfSpinTowardsMax);
	xfer->xferUnsignedInt(&m_lastSelfSpinUpdateFrame);
	xfer->xferUnsignedInt(&m_bladeFlyOffFrame);
	xfer->xferUnsignedInt(&m_hitGroundFrame);
	xfer->xferReal(&m_verticalSpeed);
}

//-------------------------------------------------------------------------------------------------
void RA3HelicopterSlowDeathBehavior::loadPostProcess()
{
	RA3SlowDeathBehavior::loadPostProcess();
}
