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
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include <algorithm>
#include "GameClient/Drawable.h"
#include "GameClient/RA3Eva.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Pathfinder.h"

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
		{"UseObjectsPosition", INI::parseBool, nullptr, offsetof(RA3EvaAnnounceClientCreateModuleData, m_useObjectsPosition)},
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
/// GGC_RA3_EVA_ANNOUNCE_CREATE_OLD=1 (and Command & Conquer 3, Kane's Wrath): nothing of a dead object or a neutral one, seen by its shroud alone
static Bool announceAsOriginal()
{
	static const Bool s_old = getenv("GGC_RA3_EVA_ANNOUNCE_CREATE_OLD") != nullptr && getenv("GGC_RA3_EVA_ANNOUNCE_CREATE_OLD")[0] == '1';
	return !s_old && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame();
}

//-------------------------------------------------------------------------------------------------
/** 878630 (E1): once, its delay after it was made: with OnlyIfVisible not of one hidden, by the shroud (its two seconds later: the
	* drawable's own mark) or by stealth. Its owner hears AnnouncementEventOwner, his allies the Ally one, all others the Enemy one */
void RA3EvaAnnounceClientCreate::clientUpdate()
{
	if (m_done)
		return;
	Drawable *draw = getDrawable();
	const Object *obj = draw ? draw->getObject() : nullptr;
	const Bool original = announceAsOriginal();
	if (!obj || !TheEva || !TheGameLogic || (!original && obj->isEffectivelyDead()))
		return;
	const RA3EvaAnnounceClientCreateModuleData *d = getRA3EvaAnnounceClientCreateModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_firstFrame == 0)
		m_firstFrame = now > 0 ? now : 1;
	// (877550, E1) two frames later at least, and not before frame 7
	if (original ? std::max(m_firstFrame + std::max(d->m_delay, 2u), 7u) > now : m_firstFrame + d->m_delay > now)
		return;
	m_done = TRUE;

	Player *listener = rts::getObservedOrLocalPlayer();
	if (!listener || !obj->getControllingPlayer())
		return;
	if (d->m_onlyIfVisible)
	{
		const Bool hidden = original ? draw->getFullyObscuredByShroud() || draw->isDrawableEffectivelyHidden()
			: obj->getShroudedStatus(listener->getPlayerIndex()) > OBJECTSHROUD_PARTIAL_CLEAR;
		if (hidden)
			return;
	}
	if (d->m_countAsFirstSighted)
		RA3Eva::get()->markRA3Sighted(obj->getID());

	const AsciiString *event = &d->m_owner;
	if (listener != obj->getControllingPlayer())
	{
		const Relationship to = listener->getRelationship(obj->getTeam());
		if (to == NEUTRAL && !original)
			return;
		event = to == ALLIES ? &d->m_ally : &d->m_enemy;
	}
	if (event->isNotEmpty())
		RA3Eva::get()->playRA3(*event, d->m_useObjectsPosition ? obj->getPosition() : nullptr);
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
