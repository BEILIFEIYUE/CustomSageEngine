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
#include "Common/RA3Player.h"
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
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3UpgradeTemplate.h"

namespace
{
Bool ra3ScanOn()
{
	if (RA3InvisibilityManager::cc3On())
		return TRUE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_DETECTOR_SCAN_OLD");
	return Sage::isRedAlert3Family() && RA3InvisibilityManager::on() && !(old != nullptr && old[0] == '1');
}

/// (774B20's first filter, BE8FCC) the dying are not found. GGC_RA3_DETECT_DEAD_OLD=1: they are, and keep it awake
Bool asksAlive()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_DETECT_DEAD_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// what a scan finds: disguised, invisible, or marked as detected
Bool isFind(const Object *obj)
{
	return RA3InvisibilityManager::isInvisible(obj) || RA3InvisibilityManager::isDetected(obj);
}

Bool cannotBeDetected(const Object *obj)
{
	const RA3GameObjectTemplate &ext = RA3GameObjectTemplate::of(obj->getTemplate());
	if (RA3InvisibilityManager::cc3On())
	{
		const Int bit = RA3GameObjectTemplate::cc3KindOfModelCondOn()
			? RA3GameObjectTemplate::gameKindOfBit("CANNOT_BE_DETECTED")
			: RA3GameObjectTemplate::kindOfBit("CANNOT_BE_DETECTED");
		return ext.hasGameKindOfBit(bit);
	}
	return ext.hasKindOfBit(229);
}

/// CC3 62404B (E2): RequiredUpgrade check
Bool hasRequiredDetectorUpgrade(const Object *self, const AsciiString &name)
{
	if (name.isEmpty())
		return TRUE;
	const RA3UpgradeTemplate *u = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(name) : nullptr;
	if (u == nullptr)
		return FALSE;
	if (RA3ObjectExtension::hasUpgrade(self, u))
		return TRUE;
	const Player *p = self->getControllingPlayer();
	return p != nullptr && RA3Player::of(p)->hasRA3UpgradeComplete(u);
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3StealthDetectorUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	p.add(RA3UpgradeMuxData::getFieldParse(), offsetof(RA3StealthDetectorUpdateModuleData, m_upgradeMuxData));

	static const FieldParse dataFieldParse[] =
	{
		{ "RequiredUpgrade", INI::parseAsciiString, nullptr, offsetof(RA3StealthDetectorUpdateModuleData, m_requiredUpgrade) },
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

#include "RA3StealthDetectorUpdateOld.inl"

//-------------------------------------------------------------------------------------------------
RA3StealthDetectorUpdate *RA3StealthDetectorUpdate::of(Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3StealthDetectorUpdate");
	return obj ? static_cast<RA3StealthDetectorUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
/// (710AF0, E1) the first scan by chance within the first DetectionRate, one draw; asleep, and no draw, when InitiallyDisabled
RA3StealthDetectorUpdate::RA3StealthDetectorUpdate(Thing *thing, const ModuleData *moduleData) : UpdateModule(thing, moduleData)
{
	const RA3StealthDetectorUpdateModuleData *data = getRA3StealthDetectorUpdateModuleData();
	m_enabled = !data->m_initiallyDisabled;
	UpdateSleepTime first = UPDATE_SLEEP_FOREVER;
	if (m_enabled)
		first = UPDATE_SLEEP(GameLogicRandomValue(1, data->m_updateRate));
	setWakeFrame(getObject(), first);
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
	particles are drawn only with an IRGridParticleSys, which none of the data has; nor RequiredUpgrade (75D460), not asked here */
UpdateSleepTime RA3StealthDetectorUpdate::scan()
{
	const RA3StealthDetectorUpdateModuleData *data = getRA3StealthDetectorUpdateModuleData();
	Object *self = getObject();
	// (in 774B20's order) a clone finds nothing, ever; a phantom building waits, though it counts as dead; the dead stop; one that is being
	// built waits, though it is sold; the sold stop. GGC_RA3_DETECT_ORDER_OLD=1: the dead and the sold first
	const char *orderOld = GGC_LOGIC_ENV("GGC_RA3_DETECT_ORDER_OLD");
	const Bool endedFirst = orderOld != nullptr && orderOld[0] == '1';
	const Bool dead = self->isEffectivelyDead(), sold = self->testStatus(OBJECT_STATUS_SOLD);
	if (RA3WeaponStatuses::isOn(self, "CLONED") || (endedFirst && (dead || sold)))
		return UPDATE_SLEEP_FOREVER;
	if (RA3WeaponStatuses::isOn(self, "PHANTOM_STRUCTURE"))
		return UPDATE_SLEEP_NONE;
	if (dead)
		return UPDATE_SLEEP_FOREVER;
	if (self->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return UPDATE_SLEEP_NONE;
	if (sold)
		return UPDATE_SLEEP_FOREVER;

	const UnsignedInt period = data->m_updateRate > 0 ? data->m_updateRate : 1;
	if (!m_enabled)
		return UPDATE_SLEEP_FOREVER;
	if (RA3InvisibilityManager::cc3On() && !hasRequiredDetectorUpgrade(self, data->m_requiredUpgrade))
		return UPDATE_SLEEP(period);
	const UnsignedInt sleep = m_drowsy ? 4 * period : period;
	const Object *containedBy = self->getContainedBy();
	const ContainModuleInterface *contain = containedBy != nullptr ? containedBy->getContain() : nullptr;
	if (contain != nullptr && !(contain->isGarrisonable() ? data->m_canDetectWhileGarrisoned : data->m_canDetectWhileTransported))
		return UPDATE_SLEEP(sleep);

	PartitionFilterAlive filterAlive;
	PartitionFilterRelationship filterEnemies(self, PartitionFilterRelationship::ALLOW_ENEMIES);	// (C1CBCC, 6DE610)
	PartitionFilterSameMapStatus filterMapStatus(self);
	PartitionFilterAcceptByKindOf filterKindof(data->m_extraDetectKindof, data->m_extraDetectKindofNot);
	PartitionFilter *filters[] = { asksAlive() ? (PartitionFilter *)&filterAlive : &filterEnemies, &filterEnemies, &filterMapStatus, &filterKindof, nullptr };
	Real range = data->m_detectionRange > 0.0f ? data->m_detectionRange : self->getVisionRange();
	if (m_drowsy)
		range *= 2.0f;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(self, range, FROM_CENTER_2D, filters);
	MemoryPoolObjectHolder hold(iter);

	if (m_drowsy)
	{
		for (const Object *them = iter->first(); them; them = iter->next())
			if (!cannotBeDetected(them) && (them->testStatus(OBJECT_STATUS_DISGUISED) || isFind(them)))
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
		if (cannotBeDetected(them))	// (CANNOT_BE_DETECTED)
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
/// GGC_RA3_DETECTOR_SCAN_OLD=1, and Command & Conquer 3: Generals' scan
UpdateSleepTime RA3StealthDetectorUpdate::update()
{
	return ra3ScanOn() ? scan() : updateOld();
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
