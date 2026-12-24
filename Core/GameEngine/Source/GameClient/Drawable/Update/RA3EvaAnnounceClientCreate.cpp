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

#include "PreRTS.h"

#include "GameClient/Module/RA3EvaAnnounceClientCreate.h"
#include "Common/GameUtility.h"
#include "Common/INI.h"
#include "Common/Player.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3Eva.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3EvaAnnounceClientCreateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	ClientUpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] = {
		{"Owner", INI::parseAsciiString, nullptr, offsetof(RA3EvaAnnounceClientCreateModuleData, m_owner)},
		{"Ally", INI::parseAsciiString, nullptr, offsetof(RA3EvaAnnounceClientCreateModuleData, m_ally)},
		{"Enemy", INI::parseAsciiString, nullptr, offsetof(RA3EvaAnnounceClientCreateModuleData, m_enemy)},
		{"Delay", INI::parseUnsignedInt, nullptr, offsetof(RA3EvaAnnounceClientCreateModuleData, m_delay)},
		{"OnlyIfVisible", INI::parseBool, nullptr, offsetof(RA3EvaAnnounceClientCreateModuleData, m_onlyIfVisible)},
		{"CountAsFirstSighted", INI::parseBool, nullptr, offsetof(RA3EvaAnnounceClientCreateModuleData, m_countAsFirstSighted)},
		{nullptr, nullptr, nullptr, 0}};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3EvaAnnounceClientCreate::RA3EvaAnnounceClientCreate(Thing *thing, const ModuleData *moduleData)
	: ClientUpdateModule(thing, moduleData), m_firstFrame(0), m_done(FALSE)
{
}

//-------------------------------------------------------------------------------------------------
RA3EvaAnnounceClientCreate::~RA3EvaAnnounceClientCreate()
{
}

//-------------------------------------------------------------------------------------------------
void RA3EvaAnnounceClientCreate::clientUpdate()
{
	if (m_done)
		return;
	const Drawable *draw = getDrawable();
	const Object *obj = draw ? draw->getObject() : nullptr;
	if (!obj || !TheEva || !TheGameLogic || obj->isEffectivelyDead())
		return;
	const RA3EvaAnnounceClientCreateModuleData *d = getRA3EvaAnnounceClientCreateModuleData();
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (m_firstFrame == 0)
		m_firstFrame = frame > 0 ? frame : 1;
	if (frame < m_firstFrame + d->m_delay)
		return;
	m_done = TRUE;

	Player *local = rts::getObservedOrLocalPlayer();
	const Player *owner = obj->getControllingPlayer();
	if (!local || !owner)
		return;
	if (d->m_onlyIfVisible && obj->getShroudedStatus(local->getPlayerIndex()) > OBJECTSHROUD_PARTIAL_CLEAR)
		return;
	if (d->m_countAsFirstSighted)
		RA3Eva::get()->markRA3Sighted(obj->getID());
	const Relationship r = local->getRelationship(obj->getTeam());
	const AsciiString &what = local == owner ? d->m_owner : r == ALLIES ? d->m_ally : r == ENEMIES ? d->m_enemy : AsciiString::TheEmptyString;
	if (what.isNotEmpty())
		RA3Eva::get()->playRA3(what);
}

//-------------------------------------------------------------------------------------------------
void RA3EvaAnnounceClientCreate::crc(Xfer *xfer)
{
	ClientUpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3EvaAnnounceClientCreate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	ClientUpdateModule::xfer(xfer);
	xfer->xferBool(&m_done);
}

//-------------------------------------------------------------------------------------------------
void RA3EvaAnnounceClientCreate::loadPostProcess()
{
	ClientUpdateModule::loadPostProcess();
	m_firstFrame = 0;
}
