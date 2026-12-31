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

// CC3FlammableUpdate.cpp -- Command & Conquer 3 1.9 FlammableUpdate
// (0x66F6C5, 0x662537, 0x60CA34, 0x60CA8B, 0x667035, 0x60111B, 0x5C6FE5, 0x5D927A).

#include "PreRTS.h"

#include "Common/GameAudio.h"
#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CC3FlammableUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/TerrainLogic.h"

#include <algorithm>
#include <vector>

namespace
{
// CC3 1.9 0x46BD8F(seconds, 0): truncate seconds * 15.0f to whole logic frames.
UnsignedInt wholeFrames(Real seconds)
{
	return seconds > 0.0f ? (UnsignedInt)(seconds * LOGICFRAMES_PER_SECOND) : 0;
}
}

//-------------------------------------------------------------------------------------------------
void CC3FlammableUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "BurnedDelaySeconds", INI::parseReal, nullptr, offsetof(CC3FlammableUpdateModuleData, m_burnedDelaySeconds) },
		{ "AflameDurationSeconds", INI::parseReal, nullptr, offsetof(CC3FlammableUpdateModuleData, m_aflameDurationSeconds) },
		{ "AflameDamageAmount", INI::parseInt, nullptr, offsetof(CC3FlammableUpdateModuleData, m_aflameDamageAmount) },
		{ "AflameDamageDelaySeconds", INI::parseReal, nullptr, offsetof(CC3FlammableUpdateModuleData, m_aflameDamageDelaySeconds) },
		{ "BurningSoundName", INI::parseAsciiString, nullptr, offsetof(CC3FlammableUpdateModuleData, m_burningSoundName) },
		{ "FlameDamageLimit", INI::parseReal, nullptr, offsetof(CC3FlammableUpdateModuleData, m_flameDamageLimit) },
		{ "FlameDamageExpirationSeconds", INI::parseReal, nullptr, offsetof(CC3FlammableUpdateModuleData, m_flameDamageExpirationSeconds) },
		{ "RunToWaterDepth", INI::parseReal, nullptr, offsetof(CC3FlammableUpdateModuleData, m_runToWaterDepth) },
		{ "RunToWaterSearchRadius", INI::parseReal, nullptr, offsetof(CC3FlammableUpdateModuleData, m_runToWaterSearchRadius) },
		{ "RunToWaterSearchIncrement", INI::parseReal, nullptr, offsetof(CC3FlammableUpdateModuleData, m_runToWaterSearchIncrement) },
		{ "AnyDamageType", INI::parseBool, nullptr, offsetof(CC3FlammableUpdateModuleData, m_anyDamageType) },
		{ "DamageType", DamageTypeFlags::parseSingleBitFromINI, nullptr, offsetof(CC3FlammableUpdateModuleData, m_damageType) },
		{ "FireFXBone", INI::parseAsciiString, nullptr, offsetof(CC3FlammableUpdateModuleData, m_fireFXBone) },
		{ "FireFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(CC3FlammableUpdateModuleData, m_fireFX) },
		{ "CustomAnim", CC3FlammableUpdateModuleData::parseCustomAnim, nullptr, offsetof(CC3FlammableUpdateModuleData, m_customAnim) },
		{ "SetBurnedStatus", INI::parseBool, nullptr, offsetof(CC3FlammableUpdateModuleData, m_setBurnedStatus) },
		{ "SwapModelWhenAflame", INI::parseBool, nullptr, offsetof(CC3FlammableUpdateModuleData, m_swapModelWhenAflame) },
		{ "SwapModelWhenQuenched", INI::parseBool, nullptr, offsetof(CC3FlammableUpdateModuleData, m_swapModelWhenQuenched) },
		{ "SwapTextureWhenAflame", INI::parseBool, nullptr, offsetof(CC3FlammableUpdateModuleData, m_swapTextureWhenAflame) },
		{ "SwapTextureWhenQuenched", INI::parseBool, nullptr, offsetof(CC3FlammableUpdateModuleData, m_swapTextureWhenQuenched) },
		{ "BurnContained", INI::parseBool, nullptr, offsetof(CC3FlammableUpdateModuleData, m_burnContained) },
		{ "RunToWater", INI::parseBool, nullptr, offsetof(CC3FlammableUpdateModuleData, m_runToWater) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
void CC3FlammableUpdateModuleData::parseCustomAnim(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	RA3UpgradeMuxData::CustomAnim *anim = static_cast<RA3UpgradeMuxData::CustomAnim *>(store);
	const char *name = ini->getNextToken();
	anim->condition = ModelConditionFlags::getSingleBitFromName(name);
	anim->frames = INI::scanUnsignedInt(ini->getNextToken());
}

//-------------------------------------------------------------------------------------------------
CC3FlammableUpdate::CC3FlammableUpdate(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	m_flameDamageRemaining = getCC3FlammableUpdateModuleData()->m_flameDamageLimit;
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
CC3FlammableUpdate::~CC3FlammableUpdate()
{
	stopBurningSound();
}

//-------------------------------------------------------------------------------------------------
CC3FlammableUpdate *CC3FlammableUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("CC3FlammableUpdate");
	return obj ? static_cast<CC3FlammableUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x662537 / 0x667035: non-aircraft standing in water cannot ignite and quench on entry.
Bool CC3FlammableUpdate::isStandingInWater() const
{
	const Object *me = getObject();
	if (me == nullptr || me->isKindOf(KINDOF_AIRCRAFT) || TheTerrainLogic == nullptr)
		return FALSE;
	const Coord3D *pos = me->getPosition();
	return TheTerrainLogic->isUnderwater(pos->x, pos->y);
}

//-------------------------------------------------------------------------------------------------
Bool CC3FlammableUpdate::wouldIgnite() const
{
	const Object *me = getObject();
	if (me == nullptr || isStandingInWater())
		return FALSE;
	return m_status == CC3_FS_NORMAL &&
	       !me->testStatus(OBJECT_STATUS_AFLAME) &&
	       !me->testStatus(OBJECT_STATUS_BURNED);
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x60CA8B: ignite into CC3_FS_AFLAME, set AFLAME status & model condition, start sound & FX.
void CC3FlammableUpdate::tryToIgnite()
{
	if (m_status != CC3_FS_NORMAL)
		return;

	Object *me = getObject();
	const CC3FlammableUpdateModuleData *d = getCC3FlammableUpdateModuleData();
	if (me == nullptr)
		return;

	me->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_AFLAME));
	RA3WeaponStatuses::set(me, "AFLAME", TRUE);
	me->setModelConditionState(MODELCONDITION_AFLAME);

	startBurningSound();

	m_status = CC3_FS_AFLAME;
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt aflameFrames = wholeFrames(d->m_aflameDurationSeconds);
	m_aflameEndFrame = aflameFrames != 0 ? (now + aflameFrames) : 0x3FFFFFFFu;

	const UnsignedInt burnedFrames = wholeFrames(d->m_burnedDelaySeconds);
	m_burnedEndFrame = burnedFrames != 0 ? (now + burnedFrames) : 0;

	const UnsignedInt damageFrames = wholeFrames(d->m_aflameDamageDelaySeconds);
	m_damageEndFrame = damageFrames != 0 ? (now + damageFrames) : 0;

	if (d->m_fireFX != nullptr)
	{
		Coord3D fxPos = *me->getPosition();
		if (d->m_fireFXBone.isNotEmpty() && me->getDrawable() != nullptr)
		{
			Coord3D bonePos;
			if (me->getSingleLogicalBonePosition(d->m_fireFXBone.str(), &bonePos, nullptr))
				fxPos = bonePos;
		}
		SageFXList::doFXPos(d->m_fireFX, &fxPos);
	}

	if (d->m_customAnim.condition >= 0 && d->m_customAnim.frames > 0)
	{
		d->m_customAnim.show(me, TRUE);
		m_customAnimEndFrame = now + d->m_customAnim.frames;
	}
	else
	{
		m_customAnimEndFrame = d->m_runToWater ? (now + 1) : 0;
	}

	setWakeFrame(me, UPDATE_SLEEP(1));
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x60111B: quench active flames, optionally setting OBJECT_STATUS_BURNED & SMOLDERING.
void CC3FlammableUpdate::quench()
{
	Object *me = getObject();
	const CC3FlammableUpdateModuleData *d = getCC3FlammableUpdateModuleData();
	if (me == nullptr)
		return;

	m_status = me->testStatus(OBJECT_STATUS_BURNED) ? CC3_FS_BURNED : CC3_FS_NORMAL;
	m_aflameEndFrame = 0;
	m_burnedEndFrame = 0;
	m_damageEndFrame = 0;
	m_runningToWater = FALSE;

	if (d->m_setBurnedStatus)
	{
		me->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_BURNED));
		RA3WeaponStatuses::set(me, "BURNED", TRUE);
		me->setModelConditionState(MODELCONDITION_SMOLDERING);
		m_status = CC3_FS_BURNED;
	}

	stopBurningSound();
	me->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_AFLAME));
	RA3WeaponStatuses::set(me, "AFLAME", FALSE);
	me->clearModelConditionState(MODELCONDITION_AFLAME);
	setWakeFrame(me, calcSleepTime());
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x662537: accumulate matching damage within FlameDamageExpiration window; ignite at <= 0.
void CC3FlammableUpdate::onDamage(DamageInfo *damageInfo)
{
	if (damageInfo == nullptr)
		return;

	if (damageInfo->out.m_actualDamageDealt > 0.0f)
		m_flameSource = damageInfo->in.m_sourceID;

	Object *me = getObject();
	const CC3FlammableUpdateModuleData *d = getCC3FlammableUpdateModuleData();
	if (me == nullptr || isStandingInWater())
		return;

	if (!d->m_anyDamageType && damageInfo->in.m_damageType != d->m_damageType)
		return;

	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt expFrames = wholeFrames(d->m_flameDamageExpirationSeconds);
	if (now > expFrames && (now - expFrames) > m_lastFlameDamageDealt)
		m_flameDamageRemaining = d->m_flameDamageLimit;
	m_lastFlameDamageDealt = now;

	if (me->testStatus(OBJECT_STATUS_AFLAME) || me->testStatus(OBJECT_STATUS_BURNED))
		return;

	m_flameDamageRemaining -= damageInfo->out.m_actualDamageDealt;
	if (m_flameDamageRemaining <= 0.0f)
	{
		m_flameDamageRemaining = 0.0f;
		tryToIgnite();

		if (ContainModuleInterface *contain = me->getContain())
		{
			if (d->m_burnContained)
			{
				const ContainedItemsList *items = contain->getContainedItemsList();
				if (items != nullptr && !items->empty())
				{
					std::vector<ObjectID> passengerIDs;
					for (Object *pass : *items)
						if (pass != nullptr)
							passengerIDs.push_back(pass->getID());

					DamageInfo burnInfo;
					burnInfo.in.m_damageType = DAMAGE_FLAME;
					burnInfo.in.m_deathType = DEATH_BURNED;
					burnInfo.in.m_sourceID = me->getID();
					burnInfo.in.m_amount = (Real)std::max(1, d->m_aflameDamageAmount / 2);
					for (ObjectID pid : passengerIDs)
						if (Object *pass = TheGameLogic->findObjectByID(pid))
							pass->attemptDamage(&burnInfo);
				}
			}
			else
			{
				contain->orderAllPassengersToExit(CMD_FROM_AI, FALSE);
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x60CA34: while AFLAME, healing restores m_flameDamageRemaining and quenches at limit.
void CC3FlammableUpdate::onHealing(DamageInfo *damageInfo)
{
	Object *me = getObject();
	const CC3FlammableUpdateModuleData *d = getCC3FlammableUpdateModuleData();
	if (me == nullptr || damageInfo == nullptr || !me->testStatus(OBJECT_STATUS_AFLAME))
		return;

	if (m_flameDamageRemaining < d->m_flameDamageLimit)
	{
		m_flameDamageRemaining += damageInfo->in.m_amount;
		if (m_flameDamageRemaining >= d->m_flameDamageLimit)
		{
			quench();
			m_flameDamageRemaining = d->m_flameDamageLimit;
		}
	}
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x667035: periodic aflame damage ticks, burned delay transition, water/duration quench.
UpdateSleepTime CC3FlammableUpdate::update()
{
	Object *me = getObject();
	const CC3FlammableUpdateModuleData *d = getCC3FlammableUpdateModuleData();
	if (me == nullptr || me->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;

	const UnsignedInt now = TheGameLogic->getFrame();

	if (m_customAnimEndFrame != 0 && now >= m_customAnimEndFrame)
	{
		m_customAnimEndFrame = 0;
		if (d->m_customAnim.condition >= 0 && d->m_customAnim.frames > 0)
			d->m_customAnim.show(me, FALSE);
		if (d->m_runToWater && me->getAI() != nullptr && TheTerrainLogic != nullptr)
		{
			const Coord3D *pos = me->getPosition();
			const Real radius = d->m_runToWaterSearchRadius;
			const Real step = std::max(10.0f, d->m_runToWaterSearchIncrement);
			Coord3D bestPos = *pos;
			Real bestDistSqr = 1.0e14f;
			Bool found = FALSE;
			for (Real x = (Real)(Int)(pos->x - radius); x <= pos->x + radius; x = (Real)(Int)(x + step))
			{
				for (Real y = (Real)(Int)(pos->y - radius); y <= pos->y + radius; y = (Real)(Int)(y + step))
				{
					Real waterZ = 0.0f;
					if (TheTerrainLogic->isUnderwater(x, y, &waterZ))
					{
						const Real depth = waterZ - TheTerrainLogic->getGroundHeight(x, y);
						if (depth > d->m_runToWaterDepth)
						{
							const Real dx = pos->x - x, dy = pos->y - y;
							const Real d2 = dx * dx + dy * dy;
							if (d2 < bestDistSqr)
							{
								bestDistSqr = d2;
								bestPos.x = x;
								bestPos.y = y;
								bestPos.z = pos->z;
								found = TRUE;
							}
						}
					}
				}
			}
			if (found)
			{
				m_runningToWater = TRUE;
				RA3Orders::aiMoveToPosition(me->getAI(), RA3Orders::ORIGIN_EFFECT, &bestPos, CMD_FROM_AI);
			}
		}
	}

	if (isStandingInWater())
	{
		quench();
		return calcSleepTime();
	}

	if (m_status != CC3_FS_AFLAME)
		return calcSleepTime();

	if (m_damageEndFrame != 0 && now >= m_damageEndFrame)
	{
		const UnsignedInt delayFrames = wholeFrames(d->m_aflameDamageDelaySeconds);
		m_damageEndFrame = delayFrames != 0 ? (now + delayFrames) : 0;
		doAflameDamage();
		if (me->isEffectivelyDead())
			return UPDATE_SLEEP_FOREVER;
	}

	if (m_burnedEndFrame != 0 && now >= m_burnedEndFrame)
	{
		m_burnedEndFrame = 0;
		if (d->m_setBurnedStatus)
		{
			me->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_BURNED));
			RA3WeaponStatuses::set(me, "BURNED", TRUE);
			me->setModelConditionState(MODELCONDITION_SMOLDERING);
		}
	}

	if (m_aflameEndFrame != 0 && now >= m_aflameEndFrame)
	{
		quench();
	}

	return calcSleepTime();
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x5C6FE5: sleep until earliest of m_aflameEndFrame, m_burnedEndFrame, m_damageEndFrame.
UpdateSleepTime CC3FlammableUpdate::calcSleepTime() const
{
	if (m_runningToWater || m_customAnimEndFrame != 0)
		return UPDATE_SLEEP(1);
	if (m_status != CC3_FS_AFLAME)
		return UPDATE_SLEEP_FOREVER;

	const UnsignedInt now = TheGameLogic->getFrame();
	UnsignedInt earliest = m_aflameEndFrame;
	if (earliest == 0 || earliest <= now)
		return UPDATE_SLEEP_FOREVER;
	if (m_burnedEndFrame != 0 && m_burnedEndFrame < earliest && m_burnedEndFrame > now)
		earliest = m_burnedEndFrame;
	if (m_damageEndFrame != 0 && m_damageEndFrame < earliest && m_damageEndFrame > now)
		earliest = m_damageEndFrame;
	return UPDATE_SLEEP(earliest - now);
}

//-------------------------------------------------------------------------------------------------
void CC3FlammableUpdate::doAflameDamage()
{
	const CC3FlammableUpdateModuleData *d = getCC3FlammableUpdateModuleData();
	if (d->m_aflameDamageAmount <= 0)
		return;

	DamageInfo info;
	info.in.m_damageType = DAMAGE_FLAME;
	info.in.m_deathType = DEATH_BURNED;
	info.in.m_sourceID = m_flameSource;
	info.in.m_amount = (Real)d->m_aflameDamageAmount;
	getObject()->attemptDamage(&info);
}

//-------------------------------------------------------------------------------------------------
void CC3FlammableUpdate::startBurningSound()
{
	const CC3FlammableUpdateModuleData *d = getCC3FlammableUpdateModuleData();
	if (d->m_burningSoundName.isEmpty() || TheAudio == nullptr)
		return;
	AudioEventRTS audio(d->m_burningSoundName, getObject()->getID());
	m_audioHandle = TheAudio->addAudioEvent(&audio);
}

//-------------------------------------------------------------------------------------------------
void CC3FlammableUpdate::stopBurningSound()
{
	if (m_audioHandle != 0 && TheAudio != nullptr)
	{
		TheAudio->removeAudioEvent(m_audioHandle);
		m_audioHandle = 0;
	}
}

//-------------------------------------------------------------------------------------------------
void CC3FlammableUpdate::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
	Int st = (Int)m_status;
	xfer->xferInt(&st);
	xfer->xferUnsignedInt(&m_aflameEndFrame);
	xfer->xferUnsignedInt(&m_burnedEndFrame);
	xfer->xferUnsignedInt(&m_damageEndFrame);
	xfer->xferReal(&m_flameDamageRemaining);
	xfer->xferUnsignedInt(&m_lastFlameDamageDealt);
	xfer->xferObjectID(&m_flameSource);
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x5D927A: xfer version 1.
void CC3FlammableUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);

	Int st = (Int)m_status;
	xfer->xferInt(&st);
	m_status = (CC3FlammabilityStatusType)st;

	xfer->xferUnsignedInt(&m_aflameEndFrame);
	xfer->xferUnsignedInt(&m_burnedEndFrame);
	xfer->xferUnsignedInt(&m_damageEndFrame);
	xfer->xferReal(&m_flameDamageRemaining);
	xfer->xferUnsignedInt(&m_lastFlameDamageDealt);
	xfer->xferUnsignedInt(&m_customAnimEndFrame);
	xfer->xferBool(&m_runningToWater);
	xfer->xferObjectID(&m_flameSource);
}

//-------------------------------------------------------------------------------------------------
void CC3FlammableUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
