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

// RA3StealthDetectorUpdateOld.inl -- the detector before 1.12's 774B20 was read: Command & Conquer 3's, and Red Alert 3's with
// GGC_RA3_DETECTOR_SCAN_OLD=1. Included by RA3StealthDetectorUpdate.cpp.

#pragma once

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
} // namespace

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3StealthDetectorUpdate::updateOld()
{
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
