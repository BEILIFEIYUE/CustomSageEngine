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

// FILE: RA3EvaAnnounceClientUpdate.cpp ///////////////////////////////////////////////////////////
// OpenCNC (Red Alert 3, R6.8 (2)): what the announcer says about an object (RA3EvaAnnounceClientUpdate.h).
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h" // This must go first in EVERY cpp file in the GameEngine

#include "GameClient/Module/RA3EvaAnnounceClientUpdate.h"

#include "Common/GameUtility.h"
#include "Common/INI.h"
#include "Common/Player.h"
#include "Common/SpecialPower.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/Eva.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3EvaAnnounceClientUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	ClientUpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] = {
		{"Owner", INI::parseAsciiString, nullptr, offsetof(RA3EvaAnnounceClientUpdateModuleData, m_owner)},
		{"Ally", INI::parseAsciiString, nullptr, offsetof(RA3EvaAnnounceClientUpdateModuleData, m_ally)},
		{"Enemy", INI::parseAsciiString, nullptr, offsetof(RA3EvaAnnounceClientUpdateModuleData, m_enemy)},
		{"SpecialPowerTemplate", INI::parseSpecialPowerTemplate, nullptr, offsetof(RA3EvaAnnounceClientUpdateModuleData, m_specialPower)},
		{"JustMonitorPercentReady", INI::parseBool, nullptr, offsetof(RA3EvaAnnounceClientUpdateModuleData, m_justMonitorPercentReady)},
		{"CheckPlayerPowerVisibility", INI::parseBool, nullptr, offsetof(RA3EvaAnnounceClientUpdateModuleData, m_checkPlayerPowerVisibility)},
		{"Delay", INI::parseUnsignedInt, nullptr, offsetof(RA3EvaAnnounceClientUpdateModuleData, m_delay)},
		{"OnlyIfVisible", INI::parseBool, nullptr, offsetof(RA3EvaAnnounceClientUpdateModuleData, m_onlyIfVisible)},
		{"CountAsFirstSighted", INI::parseBool, nullptr, offsetof(RA3EvaAnnounceClientUpdateModuleData, m_countAsFirstSighted)},
		{nullptr, nullptr, nullptr, 0}};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3EvaAnnounceClientUpdate::RA3EvaAnnounceClientUpdate(Thing *thing, const ModuleData *moduleData) :
	ClientUpdateModule(thing, moduleData), m_wasReady(-1), m_firstFrame(0), m_done(FALSE)
{
}

//-------------------------------------------------------------------------------------------------
RA3EvaAnnounceClientUpdate::~RA3EvaAnnounceClientUpdate()
{
}

//-------------------------------------------------------------------------------------------------
void RA3EvaAnnounceClientUpdate::clientUpdate()
{
	const Drawable *draw = getDrawable();
	const Object *obj = draw ? draw->getObject() : nullptr;
	if (!obj || !TheEva || !TheGameLogic || obj->isEffectivelyDead())
		return;
	const RA3EvaAnnounceClientUpdateModuleData *d = getRA3EvaAnnounceClientUpdateModuleData();
	const UnsignedInt frame = TheGameLogic->getFrame();

	Bool say = FALSE;
	if (d->m_specialPower)
	{
		// its power becomes ready (not on the first look: it was so from the start)
		const SpecialPowerModuleInterface *sp = obj->getSpecialPowerModule(d->m_specialPower);
		if (!sp)
			return;
		Bool ready = d->m_justMonitorPercentReady ? sp->getPercentReady() >= 1.0f : sp->isReady();
		if (ready && d->m_checkPlayerPowerVisibility && TheSpecialPowerStore &&
		    !TheSpecialPowerStore->canUseSpecialPower(const_cast<Object *>(obj), d->m_specialPower))
			ready = FALSE;
		say = m_wasReady == 0 && ready;
		m_wasReady = ready ? 1 : 0;
	}
	else
	{
		// once, Delay frames after it is there
		if (m_done)
			return;
		if (m_firstFrame == 0)
			m_firstFrame = frame > 0 ? frame : 1;
		if (frame < m_firstFrame + d->m_delay)
			return;
		m_done = TRUE;
		say = TRUE;
	}
	if (!say)
		return;

	Player *local = rts::getObservedOrLocalPlayer();
	const Player *owner = obj->getControllingPlayer();
	if (!local || !owner)
		return;
	if (d->m_onlyIfVisible && obj->getShroudedStatus(local->getPlayerIndex()) > OBJECTSHROUD_PARTIAL_CLEAR)
		return;
	if (!d->m_specialPower && d->m_countAsFirstSighted)
		TheEva->markRA3Sighted(obj->getID());
	const Relationship r = local->getRelationship(obj->getTeam());
	const AsciiString &what = local == owner ? d->m_owner : r == ALLIES ? d->m_ally : r == ENEMIES ? d->m_enemy : AsciiString::TheEmptyString;
	if (what.isNotEmpty())
		TheEva->playRA3(what);
}

//-------------------------------------------------------------------------------------------------
void RA3EvaAnnounceClientUpdate::crc(Xfer *xfer)
{
	ClientUpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
// after a load it looks again (nothing said for what was so before)
void RA3EvaAnnounceClientUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	ClientUpdateModule::xfer(xfer);
	xfer->xferBool(&m_done);
}

//-------------------------------------------------------------------------------------------------
void RA3EvaAnnounceClientUpdate::loadPostProcess()
{
	ClientUpdateModule::loadPostProcess();
	m_wasReady = -1;
	m_firstFrame = 0;
}
