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
// RA3StealthDetectorUpdate.cpp -- 1:1 Red Alert 3 module for
// StealthDetectorUpdate.xsd
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/BitFlagsIO.h"
#include "Common/GameUtility.h"
#include "Common/LogicSwitch.h"
#include "Common/MiscAudio.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Radar.h"
#include "Common/SageGame.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/Eva.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ParticleSys.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3SpecialDisguiseUpdate.h"
#include "GameLogic/Module/RA3StealthDetectorUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/CC3Stealth.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Invisibility.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"

namespace
{
class PartitionFilterRA3StealthedOrStealthGarrisoned : public PartitionFilter
{
public:
	PartitionFilterRA3StealthedOrStealthGarrisoned() {}

	virtual Bool allow(Object *objOther) override
	{
		if (!objOther)
			return FALSE;
		if (objOther->getStatusBits().test(OBJECT_STATUS_STEALTHED))
			return TRUE;
		ContainModuleInterface *contain = objOther->getContain();
		if (contain && contain->isGarrisonable() && contain->getStealthUnitsContained())
			return TRUE;
		return FALSE;
	}

#if defined(RTS_DEBUG)
	virtual const char *debugGetName() override { return "PartitionFilterRA3StealthedOrStealthGarrisoned"; }
#endif
};

Bool ra3ScanOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_DETECTOR_SCAN_OLD");
	return Sage::isRedAlert3Family() && RA3InvisibilityManager::on() && !(old != nullptr && old[0] == '1');
}

/// what a scan finds: disguised, invisible, or marked as detected
Bool isFind(const Object *obj)
{
	return RA3InvisibilityManager::isInvisible(obj) || RA3InvisibilityManager::isDetected(obj);
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3StealthDetectorUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] =
	{
		{ "DetectionRate", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3StealthDetectorUpdateModuleData, m_updateRate) },
		{ "DetectionRange", INI::parseReal, nullptr, offsetof(RA3StealthDetectorUpdateModuleData, m_detectionRange) },
		{ "InitiallyDisabled", INI::parseBool, nullptr, offsetof(RA3StealthDetectorUpdateModuleData, m_initiallyDisabled) },
		{ "PingSound", INI::parseAudioEventRTS, nullptr, offsetof(RA3StealthDetectorUpdateModuleData, m_pingSound) },
		{ "LoudPingSound", INI::parseAudioEventRTS, nullptr, offsetof(RA3StealthDetectorUpdateModuleData, m_loudPingSound) },
		{ "IRBeaconParticleSysName", INI::parseParticleSystemTemplate, nullptr, offsetof(RA3StealthDetectorUpdateModuleData, m_IRBeaconParticleSysTmpl) },
		{ "IRParticleSysName", INI::parseParticleSystemTemplate, nullptr, offsetof(RA3StealthDetectorUpdateModuleData, m_IRParticleSysTmpl) },
		{ "IRBrightParticleSysName", INI::parseParticleSystemTemplate, nullptr, offsetof(RA3StealthDetectorUpdateModuleData, m_IRBrightParticleSysTmpl) },
		{ "IRGridParticleSysName", INI::parseParticleSystemTemplate, nullptr, offsetof(RA3StealthDetectorUpdateModuleData, m_IRGridParticleSysTmpl) },
		{ "IRParticleSysBone", INI::parseAsciiString, nullptr, offsetof(RA3StealthDetectorUpdateModuleData, m_IRParticleSysBone) },
		{ "ExtraRequiredKindOf", KindOfMaskType::parseFromINI, nullptr, offsetof(RA3StealthDetectorUpdateModuleData, m_extraDetectKindof) },
		{ "ExtraForbiddenKindOf", KindOfMaskType::parseFromINI, nullptr, offsetof(RA3StealthDetectorUpdateModuleData, m_extraDetectKindofNot) },
		{ "CanDetectWhileGarrisoned", INI::parseBool, nullptr, offsetof(RA3StealthDetectorUpdateModuleData, m_canDetectWhileGarrisoned) },
		{ "CanDetectWhileContained", INI::parseBool, nullptr, offsetof(RA3StealthDetectorUpdateModuleData, m_canDetectWhileTransported) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3StealthDetectorUpdate *RA3StealthDetectorUpdate::of(Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3StealthDetectorUpdate");
	return obj ? static_cast<RA3StealthDetectorUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
RA3StealthDetectorUpdate::RA3StealthDetectorUpdate(Thing *thing, const ModuleData *moduleData) : UpdateModule(thing, moduleData)
{
	const RA3StealthDetectorUpdateModuleData *data = getRA3StealthDetectorUpdateModuleData();
	m_enabled = !data->m_initiallyDisabled;
	setWakeFrame(getObject(), m_enabled ? UPDATE_SLEEP(GameLogicRandomValue(1, data->m_updateRate)) : UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3StealthDetectorUpdate::~RA3StealthDetectorUpdate()
{
}

//-------------------------------------------------------------------------------------------------
void RA3StealthDetectorUpdate::setSDEnabled(Bool enabled)
{
	m_enabled = enabled;
	setWakeFrame(getObject(), m_enabled ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
/** 774B20 (E1). Each scan every enemy in range, hidden or not, loses its disguise (753BB0) and may not be invisible till past the next
	(4F9A00). Twelve scans in a row without an invisible one: from then on only a look at four times the time and twice the range,
	till it sees something hidden; that one it only wakes by, the scan after finds it. Nothing is announced; the pings and
	particles are drawn only with an IRGridParticleSys, which none of the data has */
UpdateSleepTime RA3StealthDetectorUpdate::scan()
{
	const RA3StealthDetectorUpdateModuleData *data = getRA3StealthDetectorUpdateModuleData();
	Object *self = getObject();
	if (self->isEffectivelyDead() || self->testStatus(OBJECT_STATUS_SOLD) || RA3WeaponStatuses::isOn(self, "CLONED"))
		return UPDATE_SLEEP_FOREVER;
	if (self->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || RA3WeaponStatuses::isOn(self, "PHANTOM_STRUCTURE"))
		return UPDATE_SLEEP_NONE;

	const UnsignedInt period = data->m_updateRate > 0 ? data->m_updateRate : 1;
	const UnsignedInt sleep = m_drowsy ? 4 * period : period;
	const Object *containedBy = self->getContainedBy();
	const ContainModuleInterface *contain = containedBy != nullptr ? containedBy->getContain() : nullptr;
	if (contain != nullptr && !(contain->isGarrisonable() ? data->m_canDetectWhileGarrisoned : data->m_canDetectWhileTransported))
		return UPDATE_SLEEP(sleep);

	PartitionFilterRelationship filterEnemies(self, PartitionFilterRelationship::ALLOW_ENEMIES);	// (C1CBCC, 6DE610)
	PartitionFilterSameMapStatus filterMapStatus(self);
	PartitionFilterAcceptByKindOf filterKindof(data->m_extraDetectKindof, data->m_extraDetectKindofNot);
	PartitionFilter *filters[] = { &filterEnemies, &filterMapStatus, &filterKindof, nullptr };
	Real range = data->m_detectionRange > 0.0f ? data->m_detectionRange : self->getVisionRange();
	if (m_drowsy)
		range *= 2.0f;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(self, range, FROM_CENTER_2D, filters);
	MemoryPoolObjectHolder hold(iter);

	if (m_drowsy)
	{
		for (const Object *them = iter->first(); them; them = iter->next())
			if (!RA3GameObjectTemplate::of(them->getTemplate()).hasKindOfBit(229) && (them->testStatus(OBJECT_STATUS_DISGUISED) || isFind(them)))
			{
				m_drowsy = FALSE;
				m_misses = 0;
				return UPDATE_SLEEP(period);
			}
		return UPDATE_SLEEP(sleep);
	}

	Bool found = FALSE;
	for (Object *them = iter->first(); them; them = iter->next())
	{
		if (RA3GameObjectTemplate::of(them->getTemplate()).hasKindOfBit(229))	// (CANNOT_BE_DETECTED)
			continue;
		if (them->testStatus(OBJECT_STATUS_DISGUISED))
			if (RA3SpecialDisguiseUpdate *disguise = RA3SpecialDisguiseUpdate::of(them))
				disguise->ra3Undisguise();
		RA3InvisibilityManager::detect(them, self, period + 1);
		if (isFind(them))
			found = TRUE;
	}
	if (found)
		m_misses = 0;
	else if (++m_misses >= 12)
		m_drowsy = TRUE;
	return UPDATE_SLEEP(period);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3StealthDetectorUpdate::update()
{
	if (ra3ScanOn())
		return scan();
	const RA3StealthDetectorUpdateModuleData *data = getRA3StealthDetectorUpdateModuleData();
	Object *self = getObject();

	if (self->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	if (self->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return UPDATE_SLEEP_NONE;
	if (self->testStatus(OBJECT_STATUS_SOLD))
		return UPDATE_SLEEP_FOREVER;

	Object *containedBy = self->getContainedBy();
	if (containedBy)
	{
		ContainModuleInterface *contain = containedBy->getContain();
		if (contain)
		{
			if (contain->isGarrisonable())
			{
				if (!data->m_canDetectWhileGarrisoned)
					return UPDATE_SLEEP(data->m_updateRate);
			}
			else if (!data->m_canDetectWhileTransported)
			{
				return UPDATE_SLEEP(data->m_updateRate);
			}
		}
	}

	PartitionFilterRA3StealthedOrStealthGarrisoned filterStealthOrStealthGarrisoned;
	PartitionFilterRelationship filterTeam(self, PartitionFilterRelationship::ALLOW_ENEMIES | PartitionFilterRelationship::ALLOW_NEUTRAL);
	PartitionFilterAcceptByKindOf filterKindof(data->m_extraDetectKindof, data->m_extraDetectKindofNot);
	PartitionFilterSameMapStatus filterMapStatus(getObject());
	PartitionFilter *filters[] = {
		&filterStealthOrStealthGarrisoned,
		&filterTeam,
		&filterKindof,
		&filterMapStatus,
		nullptr
	};

	Real visionRange = self->getVisionRange();
	if (data->m_detectionRange > 0.0f)
		visionRange = data->m_detectionRange;
	Bool foundSomeone = FALSE;

	const char *ra3DetectOld = GGC_LOGIC_ENV("GGC_RA3_CANNOT_DETECT_OLD");
	const Bool ra3Skip229 = !(ra3DetectOld != nullptr && ra3DetectOld[0] == '1') && RA3Pathfinder::ra3Rules4Game();

	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(self, visionRange, FROM_CENTER_2D, filters);
	MemoryPoolObjectHolder hold(iter);
	for (Object *them = iter->first(); them; them = iter->next())
	{
		if (them->isEffectivelyDead())
			continue;
		if (ra3Skip229 && RA3GameObjectTemplate::of(them->getTemplate()).hasKindOfBit(229))
			continue;

		const Bool stealth = CC3Stealth::has(them);
		RA3SpecialDisguiseUpdate *ra3Disguise = stealth ? nullptr : RA3SpecialDisguiseUpdate::of(them);
		const Bool fieldStealth = (!stealth && !ra3Disguise) ? RA3WeaponStatuses::hasFieldInvisibilityGrant(them) : FALSE;
		if (stealth || ra3Disguise || fieldStealth)
		{
			foundSomeone = TRUE;
			if (them->testStatus(OBJECT_STATUS_DETECTED) == FALSE)
			{
				if (rts::getObservedOrLocalPlayer() == self->getControllingPlayer() &&
					self->getRelationship(them) != ALLIES)
				{
					Bool doFeedback = TheRadar->tryEvent(RADAR_EVENT_STEALTH_DISCOVERED, them->getPosition());
					if (doFeedback)
					{
						static AudioEventRTS discoveredSound = TheAudio->getMiscAudio()->m_stealthDiscoveredSound;
						discoveredSound.setPlayerIndex(self->getControllingPlayer()->getPlayerIndex());
						TheAudio->addAudioEvent(&discoveredSound);
						TheInGameUI->message(TheGameText->fetch("MESSAGE:StealthDiscovered"));

						EvaMessage message = CC3Stealth::getEnemyDetectionEva(them);
						if (message != EVA_Invalid && TheEva != nullptr)
							TheEva->setShouldPlay(message);
					}
				}

				if (rts::getObservedOrLocalPlayer() == them->getControllingPlayer() &&
					self->getRelationship(them) != ALLIES)
				{
					Bool doFeedback = TRUE;
					if (them->isKindOf(KINDOF_MINE) || them->isKindOf(KINDOF_BOOBY_TRAP) || them->isKindOf(KINDOF_DEMOTRAP))
						doFeedback = TheRadar->tryEvent(RADAR_EVENT_STEALTH_NEUTRALIZED, them->getPosition());
					else
						TheRadar->createEvent(them->getPosition(), RADAR_EVENT_STEALTH_NEUTRALIZED);

					if (doFeedback)
					{
						static AudioEventRTS neutralizedSound = TheAudio->getMiscAudio()->m_stealthNeutralizedSound;
						neutralizedSound.setPlayerIndex(them->getControllingPlayer()->getPlayerIndex());
						TheAudio->addAudioEvent(&neutralizedSound);
						TheInGameUI->message(TheGameText->fetch("MESSAGE:StealthNeutralized"));

						EvaMessage message = CC3Stealth::getOwnDetectionEva(them);
						if (message != EVA_Invalid && TheEva != nullptr)
							TheEva->setShouldPlay(message);
					}
				}
			}

			if (stealth)
				CC3Stealth::markAsDetected(them, data->m_updateRate + 1);
			else if (ra3Disguise)
				ra3Disguise->markAsDetected(data->m_updateRate + 1);
			else
				RA3WeaponStatuses::markFieldInvisibilityDetected(them, data->m_updateRate + 1);

			Drawable *theirDraw = them->getDrawable();
			if (theirDraw && !them->isKindOf(KINDOF_MINE))
				theirDraw->setSecondMaterialPassOpacity(1.0f);

			if (data->m_IRGridParticleSysTmpl)
			{
				ParticleSystem *sys = TheParticleSystemManager->createParticleSystem(data->m_IRGridParticleSysTmpl);
				if (sys)
				{
					Coord3D gridPosition = *them->getPosition();
					gridPosition.z = self->getPosition()->z + 17;
					gridPosition.x -= static_cast<Int>(gridPosition.x) % 12;
					gridPosition.y -= static_cast<Int>(gridPosition.y) % 12;
					sys->setPosition(&gridPosition);
				}
			}
		}
		else
		{
			ContainModuleInterface *contain = them->getContain();
			if (contain && contain->isGarrisonable() && contain->getStealthUnitsContained())
			{
				for (ContainedItemsList::const_iterator it = contain->getContainedItemsList()->begin(); it != contain->getContainedItemsList()->end(); ++it)
				{
					Object *rider = *it;
					const Bool riderStealth = CC3Stealth::has(rider);
					RA3SpecialDisguiseUpdate *riderDisguise = riderStealth ? nullptr : RA3SpecialDisguiseUpdate::of(rider);
					const Bool riderFieldStealth = (!riderStealth && !riderDisguise) ? RA3WeaponStatuses::hasFieldInvisibilityGrant(rider) : FALSE;
					if (riderStealth || riderDisguise || riderFieldStealth)
					{
						foundSomeone = TRUE;
						if (self->getControllingPlayer() != rider->getControllingPlayer() && self->getRelationship(rider) != ALLIES)
						{
							if (riderStealth)
								CC3Stealth::markAsDetected(rider, data->m_updateRate + 2);
							else if (riderDisguise)
								riderDisguise->markAsDetected(data->m_updateRate + 2);
							else
								RA3WeaponStatuses::markFieldInvisibilityDetected(rider, data->m_updateRate + 2);
						}
					}
				}
			}
		}
	}

	const Player *localPlayer = rts::getObservedOrLocalPlayer();
	if (localPlayer && self->getShroudedStatus(localPlayer->getPlayerIndex()) <= OBJECTSHROUD_PARTIAL_CLEAR)
	{
		if (self->testStatus(OBJECT_STATUS_STEALTHED) == FALSE || self->getControllingPlayer() == localPlayer)
		{
			Drawable *myDraw = self->getDrawable();
			Coord3D bonePosition = { -1.66f, 5.5f, 15.0f };
			if (myDraw)
				myDraw->getPristineBonePositions(data->m_IRParticleSysBone.str(), 0, &bonePosition, nullptr, 1);

			const ParticleSystemTemplate *pingTemplate = foundSomeone ? data->m_IRBrightParticleSysTmpl : data->m_IRParticleSysTmpl;
			ParticleSystem *sys = TheParticleSystemManager->createParticleSystem(pingTemplate);
			if (sys)
			{
				if (myDraw)
					sys->attachToDrawable(myDraw);
				else
					sys->attachToObject(self);
				sys->setPosition(&bonePosition);
			}

			sys = TheParticleSystemManager->createParticleSystem(data->m_IRBeaconParticleSysTmpl);
			if (sys)
			{
				if (myDraw)
					sys->attachToDrawable(myDraw);
				else
					sys->attachToObject(self);
				sys->setPosition(&bonePosition);
			}

			AudioEventRTS IRPingSound = foundSomeone ? data->m_loudPingSound : data->m_pingSound;
			IRPingSound.setObjectID(self->getID());
			TheAudio->addAudioEvent(&IRPingSound);
		}
	}

	return UPDATE_SLEEP(data->m_updateRate);
}

//-------------------------------------------------------------------------------------------------
void RA3StealthDetectorUpdate::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3StealthDetectorUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 2;	// 2: the misses
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);

	UpdateModule::xfer(xfer);
	xfer->xferBool(&m_enabled);
	if (version >= 2)
	{
		xfer->xferBool(&m_drowsy);
		xfer->xferUnsignedInt(&m_misses);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3StealthDetectorUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
