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
// RA3LifetimeUpdate.cpp -- 1:1 Red Alert 3 module for LifetimeUpdate.xsd
// ---------------------------------------------------------------------------

#include "PreRTS.h"
#include "GameClient/Drawable.h"

#define DEFINE_DEATH_NAMES
#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/NameKeyGenerator.h"
#include "Common/RandomValue.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3LifetimeUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Object.h"

namespace
{
/// (6F31B0, 7AAFB0 E1) the warning sounds counted back from the closing one. GGC_RA3_LIFETIME_COUNTDOWN_OLD=1: the closing one is
/// among the data's number, as before
Bool ra3CountdownBackOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_LIFETIME_COUNTDOWN_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

/// (6F3370, 6F33A0, 7AAFB0, 723840, E1 + E2) what is disabled does not grow older. GGC_RA3_LIFETIME_PAUSE_OLD=1: its time runs on, and it
/// dies as soon as it is well again
Bool pausesDisabled()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_LIFETIME_PAUSE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3LifetimeUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "MinLifetime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3LifetimeUpdateModuleData, m_minFrames) },
		{ "MaxLifetime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3LifetimeUpdateModuleData, m_maxFrames) },
		{ "RA3DeathType", INI::parseIndexList, TheDeathNames, offsetof(RA3LifetimeUpdateModuleData, m_deathType) },
		{ "MinLifetimeR4", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3LifetimeUpdateModuleData, m_minFramesR4) },
		{ "MaxLifetimeR4", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3LifetimeUpdateModuleData, m_maxFramesR4) },
		{ "RA3LifetimeDeathNone", INI::parseBool, nullptr, offsetof(RA3LifetimeUpdateModuleData, m_deathNone) },
		{ "RA3IgnoreProjectileState", INI::parseBool, nullptr, offsetof(RA3LifetimeUpdateModuleData, m_ignoreProjectileState) },
		{ "RA3CountdownSound", INI::parseAsciiString, nullptr, offsetof(RA3LifetimeUpdateModuleData, m_countdownSound) },
		{ "RA3CountdownCompleteSound", INI::parseAsciiString, nullptr, offsetof(RA3LifetimeUpdateModuleData, m_countdownCompleteSound) },
		{ "RA3CountdownCompleteLeadFrames", INI::parseUnsignedInt, nullptr, offsetof(RA3LifetimeUpdateModuleData, m_countdownCompleteLeadFrames) },
		{ "RA3CountdownIntervalFrames", INI::parseUnsignedInt, nullptr, offsetof(RA3LifetimeUpdateModuleData, m_countdownIntervalFrames) },
		{ "RA3CountdownPlays", INI::parseInt, nullptr, offsetof(RA3LifetimeUpdateModuleData, m_countdownPlays) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3LifetimeUpdate *RA3LifetimeUpdate::of(Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3LifetimeUpdate");
	return obj ? static_cast<RA3LifetimeUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3LifetimeUpdate *RA3LifetimeUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3LifetimeUpdate");
	return obj ? static_cast<const RA3LifetimeUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
RA3LifetimeUpdate::RA3LifetimeUpdate(Thing *thing, const ModuleData *moduleData) : UpdateModule(thing, moduleData)
{
	const RA3LifetimeUpdateModuleData *d = getRA3LifetimeUpdateModuleData();
	m_dieFrame = 0;
	UnsignedInt delay;
	if (getObject()->isKindOf(KINDOF_HULK) && TheGameLogic->getHulkMaxLifetimeOverride() != -1)
	{
		delay = calcSleepDelay(TheGameLogic->getHulkMaxLifetimeOverride(), TheGameLogic->getHulkMaxLifetimeOverride());
	}
	else
	{
		const char *lifetimeTruncOld = GGC_LOGIC_ENV("GGC_RA3_LIFETIME_TRUNC_OLD");
		if (d->m_minFramesR4 != UINT_MAX && d->m_maxFramesR4 != UINT_MAX && RA3Pathfinder::ra3Rules4Game() &&
			!(lifetimeTruncOld != nullptr && lifetimeTruncOld[0] == '1'))
			delay = calcSleepDelay(d->m_minFramesR4, d->m_maxFramesR4);
		else
			delay = calcSleepDelay(d->m_minFrames, d->m_maxFrames);
	}

	m_countdownRemaining = d->m_countdownPlays;
	if (ra3CountdownBackOn())
	{
		if (m_countdownRemaining > 0)
			planCountdown();
		setWakeFrame(getObject(), UPDATE_SLEEP(framesToNextEvent()));
	}
	else if (m_countdownRemaining > 0 && (!d->m_countdownSound.isEmpty() || !d->m_countdownCompleteSound.isEmpty()))
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		const UnsignedInt wake = scheduleNextCountdown(now);
		setWakeFrame(getObject(), UPDATE_SLEEP(wake < delay ? wake : delay));
	}
	else
	{
		setWakeFrame(getObject(), UPDATE_SLEEP(delay));
	}
}

//-------------------------------------------------------------------------------------------------
RA3LifetimeUpdate::~RA3LifetimeUpdate()
{
}

//-------------------------------------------------------------------------------------------------
void RA3LifetimeUpdate::setLifetimeRange(UnsignedInt minFrames, UnsignedInt maxFrames)
{
	const RA3LifetimeUpdateModuleData *d = getRA3LifetimeUpdateModuleData();
	UnsignedInt delay = calcSleepDelay(minFrames, maxFrames);
	const Bool countdownOn = RA3Pathfinder::ra3Rules4Game() &&
		!(GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD") && GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD")[0] == '1');
	m_countdownRemaining = countdownOn ? d->m_countdownPlays : 0;
	m_nextCountdownFrame = 0;
	if (ra3CountdownBackOn())
	{
		if (m_countdownRemaining > 0)
			planCountdown();
		setWakeFrame(getObject(), UPDATE_SLEEP(framesToNextEvent()));
	}
	else if (m_countdownRemaining > 0 && (!d->m_countdownSound.isEmpty() || !d->m_countdownCompleteSound.isEmpty()))
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		const UnsignedInt wake = scheduleNextCountdown(now);
		setWakeFrame(getObject(), UPDATE_SLEEP(wake < delay ? wake : delay));
	}
	else
	{
		setWakeFrame(getObject(), UPDATE_SLEEP(delay));
	}
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3LifetimeUpdate::calcSleepDelay(UnsignedInt minFrames, UnsignedInt maxFrames)
{
	// (6F3300 E1) one draw between the two, a zero counts as one frame; the birth and the death frame are kept
	const UnsignedInt drawn = GameLogicRandomValue(minFrames, maxFrames);
	const UnsignedInt life = drawn != 0 ? drawn : 1;
	m_startFrame = TheGameLogic ? TheGameLogic->getFrame() : 0;
	m_dieFrame = m_startFrame + life;
	return life;
}

//-------------------------------------------------------------------------------------------------
/** (6F31B0 E1) the closing sound is due the lead before the death; ahead of it, one interval apart, as many warnings as still fit, at
	most the data's number. The next of them that is later than this frame, or none (0): also when the lead is longer than what is left */
void RA3LifetimeUpdate::planCountdown()
{
	const RA3LifetimeUpdateModuleData *d = getRA3LifetimeUpdateModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt lead = d->m_countdownCompleteLeadFrames;
	m_nextCountdownFrame = 0;
	if (d->m_countdownSound.isEmpty() && d->m_countdownCompleteSound.isEmpty())
		return;
	if (m_dieFrame < now || m_dieFrame - now < lead)
		return;

	const UnsignedInt closing = m_dieFrame - lead;
	const UnsignedInt interval = d->m_countdownIntervalFrames > 0 ? d->m_countdownIntervalFrames : 1;
	UnsignedInt warnings = (closing - now) / interval;
	if (d->m_countdownPlays > 0 && warnings > (UnsignedInt)d->m_countdownPlays)
		warnings = d->m_countdownPlays;
	if (closing - warnings * interval == now)
	{
		if (warnings == 0)
			return;		// (this frame's is the closing one)
		--warnings;
	}
	m_nextCountdownFrame = closing - warnings * interval;
}

//-------------------------------------------------------------------------------------------------
/// (6DA410 E1) the frames to the next sound or to the death, whichever is sooner
UnsignedInt RA3LifetimeUpdate::framesToNextEvent() const
{
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt toDeath = m_dieFrame - now;
	const UnsignedInt toSound = m_nextCountdownFrame != 0 ? m_nextCountdownFrame - now : toDeath;
	return toSound < toDeath ? toSound : toDeath;
}

//-------------------------------------------------------------------------------------------------
Real RA3LifetimeUpdate::getLifetimeProgress() const
{
	if (!TheGameLogic || m_dieFrame <= m_startFrame)
		return 1.0f;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now >= m_dieFrame)
		return 1.0f;
	if (now <= m_startFrame)
		return 0.0f;
	return static_cast<Real>(now - m_startFrame) / static_cast<Real>(m_dieFrame - m_startFrame);
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3LifetimeUpdate::scheduleNextCountdown(UnsignedInt now)
{
	const RA3LifetimeUpdateModuleData *d = getRA3LifetimeUpdateModuleData();
	if (m_countdownRemaining <= 0)
	{
		m_nextCountdownFrame = 0;
		return m_dieFrame > now ? (m_dieFrame - now) : 1;
	}
	const UnsignedInt completeFrame = m_dieFrame > d->m_countdownCompleteLeadFrames
		? (m_dieFrame - d->m_countdownCompleteLeadFrames)
		: now;
	const UnsignedInt spanBeforeComplete = static_cast<UnsignedInt>(m_countdownRemaining - 1) * d->m_countdownIntervalFrames;
	m_nextCountdownFrame = completeFrame > spanBeforeComplete ? (completeFrame - spanBeforeComplete) : now;
	if (m_nextCountdownFrame < now)
		m_nextCountdownFrame = now;
	return m_nextCountdownFrame > now ? (m_nextCountdownFrame - now) : 1;
}

//-------------------------------------------------------------------------------------------------
/** (6DD630 -> 6F3370, 6DD670 -> 6F33A0, E2) any kind that comes on stops its time, any that goes lets it run on, though another may
	* still be there */
void RA3LifetimeUpdate::ra3NoteDisabled(Object *obj, DisabledType, Bool on)
{
	RA3LifetimeUpdate *its = pausesDisabled() ? of(obj) : nullptr;
	if (its == nullptr)
		return;
	its->m_paused = on;
	its->setWakeFrame(obj, on ? UPDATE_SLEEP(1) : its->m_dieFrame > TheGameLogic->getFrame() ? UPDATE_SLEEP(its->framesToNextEvent()) : UPDATE_SLEEP(1));
}

//-------------------------------------------------------------------------------------------------
/// (723840, E2: 1 to 4 of its kinds) it is looked at while paralyzed, held or without power by an EMP; of the others its time stands still
/// all the same, for want of an update, but what was to happen meanwhile happens when they end
DisabledMaskType RA3LifetimeUpdate::getDisabledTypesToProcess() const
{
	return pausesDisabled() ? MAKE_DISABLED_MASK4(DISABLED_SUBDUED, DISABLED_EMP, DISABLED_HELD, DISABLED_PARALYZED) :
		UpdateModule::getDisabledTypesToProcess();
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3LifetimeUpdate::update()
{
	const RA3LifetimeUpdateModuleData *ld = getRA3LifetimeUpdateModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_paused)		// (7AAFB0) a frame later, both
	{
		++m_dieFrame;
		if (m_nextCountdownFrame != 0)
			++m_nextCountdownFrame;
		return UPDATE_SLEEP(1);
	}
	if (ra3CountdownBackOn() && m_nextCountdownFrame != 0 && now >= m_nextCountdownFrame)
	{
		// (7AAFB0 E1) a warning while more than the lead is left, else the closing sound; then the next is planned
		const Bool warning = now + ld->m_countdownCompleteLeadFrames < m_dieFrame;
		const AsciiString &name = warning ? ld->m_countdownSound : ld->m_countdownCompleteSound;
		if (!name.isEmpty() && TheAudio)
		{
			AudioEventRTS ev(name, getObject()->getID());
			ev.setPosition(getObject()->getPosition());
			TheAudio->addAudioEvent(&ev);
		}
		planCountdown();
		if (m_dieFrame > now)
			return UPDATE_SLEEP(framesToNextEvent());
	}
	else if (m_nextCountdownFrame != 0 && now >= m_nextCountdownFrame)
	{
		const Bool isFinal = (now + ld->m_countdownCompleteLeadFrames >= m_dieFrame) || (m_countdownRemaining <= 1);
		const AsciiString &sndName = isFinal && !ld->m_countdownCompleteSound.isEmpty()
			? ld->m_countdownCompleteSound
			: ld->m_countdownSound;
		if (!sndName.isEmpty() && TheAudio)
		{
			AudioEventRTS ev(sndName, getObject()->getID());
			ev.setPosition(getObject()->getPosition());
			TheAudio->addAudioEvent(&ev);
		}
		--m_countdownRemaining;
		if (isFinal || m_countdownRemaining <= 0)
		{
			m_nextCountdownFrame = 0;
			m_countdownRemaining = 0;
		}
		else
		{
			m_nextCountdownFrame = now + (ld->m_countdownIntervalFrames > 0 ? ld->m_countdownIntervalFrames : 1);
		}
		if (m_dieFrame > now)
		{
			const UnsignedInt toDie = m_dieFrame - now;
			if (m_nextCountdownFrame > now && (m_nextCountdownFrame - now) < toDie)
				return UPDATE_SLEEP(m_nextCountdownFrame - now);
			return UPDATE_SLEEP(toDie);
		}
	}

	if (!ld->m_ignoreProjectileState && RA3Pathfinder::ra3Rules4Game() &&
		!(GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD") && GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD")[0] == '1'))
	{
		// (7AAFB0, E1: the model condition THROWN_PROJECTILE, nothing else in the air.) GGC_RA3_LIFETIME_THROWN_OLD=1: whatever flies
		const char *thrownOld = GGC_LOGIC_ENV("GGC_RA3_LIFETIME_THROWN_OLD");
		const Bool byLook = !Sage::tiberiumGame() && !(thrownOld != nullptr && thrownOld[0] == '1');
		const Drawable *look = getObject()->getDrawable();
		const RA3PhysicsBehavior *phys = RA3PhysicsBehavior::of(getObject());
		if (byLook ? look != nullptr && look->getModelConditionFlags().test(MODELCONDITION_THROWN_PROJECTILE) : phys != nullptr && phys->ra3InFlight())
			return UPDATE_SLEEP(1);
	}

	DeathType ra3Death = ld->m_deathType;
	if (ld->m_deathNone && RA3Pathfinder::ra3Rules4Game())
	{
		const char *noneOld = GGC_LOGIC_ENV("GGC_RA3_LIFETIME_NONE_OLD");
		if (!(noneOld != nullptr && noneOld[0] == '1'))
			ra3Death = DEATH_NONE;
	}
	getObject()->kill(DAMAGE_UNRESISTABLE, ra3Death);
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3LifetimeUpdate::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3LifetimeUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;		// 2: the sounds to come; 3: when it was made, and whether its time stands still
	if (xfer->getXferMode() == XFER_LOAD || (xfer->getXferMode() == XFER_SAVE && pausesDisabled()))
		currentVersion = 3;
	else if (xfer->getXferMode() == XFER_SAVE && (m_countdownRemaining != 0 || m_nextCountdownFrame != 0))
		currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);

	UpdateModule::xfer(xfer);
	xfer->xferUnsignedInt(&m_dieFrame);
	if (version >= 2)
	{
		xfer->xferInt(&m_countdownRemaining);
		xfer->xferUnsignedInt(&m_nextCountdownFrame);
	}
	if (version >= 3)
	{
		xfer->xferUnsignedInt(&m_startFrame);
		xfer->xferBool(&m_paused);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3LifetimeUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
