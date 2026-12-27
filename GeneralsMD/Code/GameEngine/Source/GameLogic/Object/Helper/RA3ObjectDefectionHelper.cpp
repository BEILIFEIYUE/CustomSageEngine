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
// RA3ObjectDefectionHelper.cpp -- 1:1 module for ObjectDefectionHelper.xsd
// (retail ObjectDefectionHelper ctor 0x00709370, hash 0x18A4208F).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/MiscAudio.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3ObjectDefectionHelper.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3ObjectDefectionHelperModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
}

//-------------------------------------------------------------------------------------------------
RA3ObjectDefectionHelper::RA3ObjectDefectionHelper( Thing *thing, const ModuleData *moduleData )
	: ObjectHelper( thing, moduleData )
{
	setWakeFrame( getObject(), UPDATE_SLEEP_FOREVER );
}

//-------------------------------------------------------------------------------------------------
RA3ObjectDefectionHelper::~RA3ObjectDefectionHelper()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ObjectDefectionHelper::update()
{
	// (6E9FB0, E1) till its time is over, it fires or it dies
	Object *obj = getObject();
	if (!m_isDefected || !obj->getIsUndetectedDefector())
	{
		m_isDefected = FALSE;
		return UPDATE_SLEEP_FOREVER;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool over = now >= m_defectionEndFrame;
	Drawable *draw = m_show ? obj->getDrawable() : nullptr;
	if (over || obj->isEffectivelyDead() || obj->testStatus( OBJECT_STATUS_IS_FIRING_WEAPON ))
	{
		obj->friend_setUndetectedDefector( FALSE );
		m_isDefected = FALSE;
		if (over && draw)
		{
			const RGBColor white = { 1, 1, 1 };
			draw->flashAsSelected( &white );
			playSound( TheAudio->getMiscAudio()->m_defectorTimerDingSound );
		}
		return UPDATE_SLEEP_FOREVER;
	}
	if (draw)
	{
		const Bool lit = ((Int)m_phase & 1) != 0;
		m_phase += 0.5f * (1.0f - (Real)(m_defectionEndFrame - now) / (10 * LOGICFRAMES_PER_SECOND));
		if (lit && ((Int)m_phase & 1) == 0)
		{
			draw->flashAsSelected();
			playSound( TheAudio->getMiscAudio()->m_defectorTimerTickSound );
		}
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectDefectionHelper::playSound( AudioEventRTS sound )
{
	sound.setObjectID( getObject()->getID() );
	TheAudio->addAudioEvent( &sound );
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectDefectionHelper::start( UnsignedInt frames, Bool show )
{
	m_isDefected = getObject()->getIsUndetectedDefector();
	if (!m_isDefected)
	{
		setWakeFrame( getObject(), UPDATE_SLEEP_FOREVER );
		return;
	}
	m_defectionStartFrame = TheGameLogic->getFrame();
	m_defectionEndFrame = m_defectionStartFrame + frames;
	m_phase = 0.0f;
	m_show = show;
	setWakeFrame( getObject(), UPDATE_SLEEP_NONE );
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectDefectionHelper::crc( Xfer *xfer )
{
	ObjectHelper::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectDefectionHelper::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;	// 2: its flashing
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	ObjectHelper::xfer( xfer );
	xfer->xferUnsignedInt( &m_defectionStartFrame );
	xfer->xferUnsignedInt( &m_defectionEndFrame );
	xfer->xferBool( &m_isDefected );
	if (version >= 2)
	{
		xfer->xferReal( &m_phase );
		xfer->xferBool( &m_show );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectDefectionHelper::loadPostProcess()
{
	ObjectHelper::loadPostProcess();
}
