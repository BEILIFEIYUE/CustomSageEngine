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
// RA3PowerUpdate.cpp -- Red Alert 3 1.12 PowerUpdate (0x7E06A0 create,
// 0x7BA6C0 -> 0x7BA560 update, 0x702AC0 disabled mask, 0x6F47F0 xfer;
// CC3 1.9 0x66F1CA create, 0x60D226 -> 0x60D194 update, 0x5DA4C4 xfer).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include <algorithm>

#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3PowerUpdate.h"
#include "GameLogic/Object.h"

namespace
{
/// 0x46BD8F (CC3 E2) / 0x4D45D0 (RA3 E2): single-precision trunc(seconds * LOGICFRAMES_PER_SECOND).
UnsignedInt secondsToFramesTrunc(Real seconds)
{
	if (seconds <= 0.0f)
		return 0;
	const Int frames = (Int)(seconds * (Real)LOGICFRAMES_PER_SECOND);
	return frames > 0 ? (UnsignedInt)frames : 0;
}
}

//-------------------------------------------------------------------------------------------------
void RA3PowerUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "UpdatePeriodSeconds", INI::parseReal, nullptr, offsetof(RA3PowerUpdateModuleData, m_updatePeriodSeconds) },
		{ "ReloadTimeSeconds", INI::parseReal, nullptr, offsetof(RA3PowerUpdateModuleData, m_reloadTimeSeconds) },
		{ "DurationSeconds", INI::parseReal, nullptr, offsetof(RA3PowerUpdateModuleData, m_durationSeconds) },
		{ "Type", INI::parseInt, nullptr, offsetof(RA3PowerUpdateModuleData, m_type) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3PowerUpdate::RA3PowerUpdate(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	// 0x66F1CA (CC3 E2): wakes in 1 frame after creation
	setWakeFrame(getObject(), UPDATE_SLEEP(1));
}

//-------------------------------------------------------------------------------------------------
RA3PowerUpdate::~RA3PowerUpdate()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3PowerUpdate::powerUpdateOn()
{
	if (Sage::tiberiumGame())
	{
		const char *old = GGC_LOGIC_ENV("GGC_CC3_POWER_UPDATE_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	if (Sage::isRedAlert3Family())
	{
		const char *old = GGC_LOGIC_ENV("GGC_RA3_POWER_UPDATE_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// 0x60D226 -> 0x60D194 (CC3 E2) / 0x7BA6C0 -> 0x7BA560 (RA3 E2)
UpdateSleepTime RA3PowerUpdate::update()
{
	if (!powerUpdateOn())
		return UPDATE_SLEEP_FOREVER;

	Object *obj = getObject();
	const RA3PowerUpdateModuleData *d = getRA3PowerUpdateModuleData();
	if (obj == nullptr || obj->isEffectivelyDead() || d->m_type != RA3PowerUpdateModuleData::POWER_UPDATE_BACKUP_GENERATOR)
		return UPDATE_SLEEP_FOREVER;

	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt empUntil = obj->isDisabledByType(DISABLED_EMP) ? obj->getDisabledUntil(DISABLED_EMP) : 0;

	if (empUntil > now && m_reloadReadyFrame <= now)
	{
		m_savedEmpUntilFrame = empUntil;
		obj->clearDisabled(DISABLED_EMP);
		m_activeUntilFrame = now + secondsToFramesTrunc(d->m_durationSeconds);
		m_reloadReadyFrame = now + secondsToFramesTrunc(d->m_reloadTimeSeconds);
	}

	if (m_activeUntilFrame <= now && m_savedEmpUntilFrame > now)
	{
		const UnsignedInt curEmpUntil = obj->isDisabledByType(DISABLED_EMP) ? obj->getDisabledUntil(DISABLED_EMP) : 0;
		const UnsignedInt restoreUntil = std::max(m_savedEmpUntilFrame, curEmpUntil);
		obj->setDisabledUntil(DISABLED_EMP, restoreUntil);
	}

	const UnsignedInt periodFrames = std::max<UnsignedInt>(1, secondsToFramesTrunc(d->m_updatePeriodSeconds));
	return UPDATE_SLEEP(periodFrames);
}

//-------------------------------------------------------------------------------------------------
void RA3PowerUpdate::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
/// 0x5DA4C4 (CC3 E2) / 0x6F47F0 (RA3 E2)
void RA3PowerUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);

	xfer->xferUnsignedInt(&m_activeUntilFrame);
	xfer->xferUnsignedInt(&m_reloadReadyFrame);
	xfer->xferUnsignedInt(&m_savedEmpUntilFrame);
}

//-------------------------------------------------------------------------------------------------
void RA3PowerUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
