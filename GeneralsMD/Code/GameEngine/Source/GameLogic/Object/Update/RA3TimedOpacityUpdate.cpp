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
// RA3TimedOpacityUpdate.cpp -- 1:1 module for TimedOpacityUpdate.xsd
// (retail TimedOpacityUpdate ctor 0x006F7830, hash 0xFB57AB87).
// ---------------------------------------------------------------------------

#include "PreRTS.h"
#include "Common/LogicSwitch.h"

#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3TimedOpacityUpdate.h"
#include "GameLogic/Object.h"
#include "GameClient/RA3DrawableExtension.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

/// CSE_RA3_OPACITY_STEPS_OLD=1: see-through at once, and by the clock, not by its update
static Bool ownSteps()
{
	return RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_OPACITY_STEPS_OLD"));
}

//-------------------------------------------------------------------------------------------------
void RA3TimedOpacityUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "ModuleId", INI::parseAsciiString,         nullptr, offsetof(RA3TimedOpacityUpdateModuleData, m_moduleId) },
		{ "Opacity",  INI::parseReal,                nullptr, offsetof(RA3TimedOpacityUpdateModuleData, m_opacity) },
		{ "Duration", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3TimedOpacityUpdateModuleData, m_durationFrames) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3TimedOpacityUpdate::RA3TimedOpacityUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	setWakeFrame( getObject(), UPDATE_SLEEP_FOREVER );
}

//-------------------------------------------------------------------------------------------------
RA3TimedOpacityUpdate::~RA3TimedOpacityUpdate()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3TimedOpacityUpdate::triggerByModuleId( Object *obj, const AsciiString &moduleId, Bool deactivate )
{
	if (obj == nullptr || moduleId.isEmpty())
		return FALSE;
	const Bool timedOpacityOld = CSE_LOGIC_ENV("CSE_RA3_TIMED_OPACITY_OLD") && CSE_LOGIC_ENV("CSE_RA3_TIMED_OPACITY_OLD")[0] == '1';
	if (timedOpacityOld)
		return FALSE;
	static const NameKeyType key = NAMEKEY("RA3TimedOpacityUpdate");
	Bool matched = FALSE;
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
	{
		if ((*m)->getModuleNameKey() != key)
			continue;
		RA3TimedOpacityUpdate *to = static_cast<RA3TimedOpacityUpdate *>(*m);
		if (to->getRA3TimedOpacityUpdateModuleData()->m_moduleId.compareNoCase(moduleId) == 0)
		{
			to->triggerOpacity(deactivate);
			matched = TRUE;
		}
	}
	return matched;
}

//-------------------------------------------------------------------------------------------------
/// (7098A0, E1) the ability only wakes it, for the next frame, or, deactivated, puts it to sleep as it is
void RA3TimedOpacityUpdate::triggerOpacity( Bool deactivate )
{
	if (ownSteps())
	{
		setWakeFrame(getObject(), deactivate ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP_NONE);
		return;
	}
	const RA3TimedOpacityUpdateModuleData *md = getRA3TimedOpacityUpdateModuleData();
	Drawable *draw = getObject()->getDrawable();
	if (deactivate || md->m_durationFrames == 0)
	{
		m_expireFrame = 0;
		if (draw != nullptr)
			RA3DrawableExtension::setTimedOpacity(draw, 1.0f, 0);
		setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
		return;
	}
	m_expireFrame = TheGameLogic->getFrame() + md->m_durationFrames;
	if (draw != nullptr)
		RA3DrawableExtension::setTimedOpacity(draw, md->m_opacity, m_expireFrame);
	setWakeFrame(getObject(), UPDATE_SLEEP(md->m_durationFrames));
}

//-------------------------------------------------------------------------------------------------
/// (6DB330, E1) by turns: see-through for Duration, and as it was, asleep. Woken once more in between it is as it was at once; it does not come back while its
/// object is disabled
UpdateSleepTime RA3TimedOpacityUpdate::update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (ownSteps())
	{
		const RA3TimedOpacityUpdateModuleData *d = getRA3TimedOpacityUpdateModuleData();
		const UnsignedInt TILL_TOLD = 0xFFFFFFFFu;
		const Bool over = m_expireFrame != 0;
		const UnsignedInt lasts = d->m_durationFrames > 0 ? d->m_durationFrames : 1;
		m_expireFrame = over ? 0 : now + lasts;
		if (Drawable *draw = getObject()->getDrawable())
			RA3DrawableExtension::setTimedOpacity(draw, over ? 1.0f : d->m_opacity, over ? 0 : TILL_TOLD);
		return over ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP(lasts);
	}
	if (m_expireFrame == 0 || now >= m_expireFrame)
	{
		m_expireFrame = 0;
		return UPDATE_SLEEP_FOREVER;
	}
	return UPDATE_SLEEP(m_expireFrame - now);
}

//-------------------------------------------------------------------------------------------------
void RA3TimedOpacityUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3TimedOpacityUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferUnsignedInt( &m_expireFrame );
}

//-------------------------------------------------------------------------------------------------
void RA3TimedOpacityUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
