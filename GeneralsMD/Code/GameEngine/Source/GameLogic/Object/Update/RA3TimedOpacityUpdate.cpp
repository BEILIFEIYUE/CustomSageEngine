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
	const Bool timedOpacityOld = GGC_LOGIC_ENV("GGC_RA3_TIMED_OPACITY_OLD") && GGC_LOGIC_ENV("GGC_RA3_TIMED_OPACITY_OLD")[0] == '1';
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
void RA3TimedOpacityUpdate::triggerOpacity( Bool deactivate )
{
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
UpdateSleepTime RA3TimedOpacityUpdate::update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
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
