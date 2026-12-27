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

#include "GameClient/Module/RA3EvaAnnounceSpecialPowerReadyClientUpdate.h"
#include "Common/GameUtility.h"
#include "Common/INI.h"
#include "Common/Player.h"
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3Eva.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

//-------------------------------------------------------------------------------------------------
void RA3EvaAnnounceSpecialPowerReadyClientUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	ClientUpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] = {
		{"Owner", INI::parseAsciiString, nullptr, offsetof(RA3EvaAnnounceSpecialPowerReadyClientUpdateModuleData, m_owner)},
		{"Ally", INI::parseAsciiString, nullptr, offsetof(RA3EvaAnnounceSpecialPowerReadyClientUpdateModuleData, m_ally)},
		{"Enemy", INI::parseAsciiString, nullptr, offsetof(RA3EvaAnnounceSpecialPowerReadyClientUpdateModuleData, m_enemy)},
		{"SpecialPowerTemplate", RA3SpecialPowerStore::parseRA3SpecialPowerTemplateINI, nullptr, offsetof(RA3EvaAnnounceSpecialPowerReadyClientUpdateModuleData, m_specialPower)},
		{"JustMonitorPercentReady", INI::parseBool, nullptr, offsetof(RA3EvaAnnounceSpecialPowerReadyClientUpdateModuleData, m_justMonitorPercentReady)},
		{"CheckPlayerPowerVisibility", INI::parseBool, nullptr, offsetof(RA3EvaAnnounceSpecialPowerReadyClientUpdateModuleData, m_checkPlayerPowerVisibility)},
		{nullptr, nullptr, nullptr, 0}};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3EvaAnnounceSpecialPowerReadyClientUpdate::RA3EvaAnnounceSpecialPowerReadyClientUpdate(Thing *thing, const ModuleData *moduleData)
	: ClientUpdateModule(thing, moduleData), m_wasReady(-1)
{
}

//-------------------------------------------------------------------------------------------------
RA3EvaAnnounceSpecialPowerReadyClientUpdate::~RA3EvaAnnounceSpecialPowerReadyClientUpdate()
{
}

//-------------------------------------------------------------------------------------------------
/// GGC_RA3_EVA_POWER_READY_OLD=1 (and Command & Conquer 3, Kane's Wrath): nothing of a dead object, nothing of a neutral one, said without a place
static Bool powerReadyAsOriginal()
{
	static const Bool s_old = getenv("GGC_RA3_EVA_POWER_READY_OLD") != nullptr && getenv("GGC_RA3_EVA_POWER_READY_OLD")[0] == '1';
	return !s_old && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame();
}

//-------------------------------------------------------------------------------------------------
/** (71CF70, 71CF00, E1) a player's power is on show while he has its technology and none that takes it away; the buildings it needs are not asked
	* for here. GGC_RA3_EVA_POWER_SHOWN_OLD=1: only while he may use it, so that a new construction yard has it announced again */
static Bool powerShownAsOriginal()
{
	static const Bool s_old = getenv("GGC_RA3_EVA_POWER_SHOWN_OLD") != nullptr && getenv("GGC_RA3_EVA_POWER_SHOWN_OLD")[0] == '1';
	return !s_old && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame();
}

//-------------------------------------------------------------------------------------------------
/** 8794A0, 878810 (E1): as its power becomes ready (it counts as ready when it is made): its owner hears AnnouncementEventOwner, his
	* allies the Ally one, all others the Enemy one, from where the object is */
void RA3EvaAnnounceSpecialPowerReadyClientUpdate::clientUpdate()
{
	const Drawable *draw = getDrawable();
	const Object *obj = draw ? draw->getObject() : nullptr;
	const Bool original = powerReadyAsOriginal();
	if (!obj || !TheEva || !TheGameLogic || (!original && obj->isEffectivelyDead()))
		return;
	const RA3EvaAnnounceSpecialPowerReadyClientUpdateModuleData *d = getRA3EvaAnnounceSpecialPowerReadyClientUpdateModuleData();
	if (!d->m_specialPower)
		return;

	const RA3SpecialPowerModule *sp = RA3ObjectExtension::specialPowerModule(obj, d->m_specialPower);
	if (!sp)
		return;
	Bool ready = d->m_justMonitorPercentReady ? sp->getPercentReady() >= 1.0f : sp->isReady();
	if (ready && d->m_checkPlayerPowerVisibility && TheRA3SpecialPowerStore &&
	    !(powerShownAsOriginal() ? d->m_specialPower->playerTechAllows(obj->getControllingPlayer()) :
	      TheRA3SpecialPowerStore->canUseSpecialPower(const_cast<Object *>(obj), d->m_specialPower)))
		ready = FALSE;
	const Bool say = m_wasReady == 0 && ready;
	m_wasReady = ready ? 1 : 0;
	if (!say)
		return;

	Player *local = rts::getObservedOrLocalPlayer();
	const Player *owner = obj->getControllingPlayer();
	if (!local || !owner)
		return;
	const Relationship r = local->getRelationship(obj->getTeam());
	const AsciiString &what = local == owner ? d->m_owner : r == ALLIES ? d->m_ally : r == ENEMIES || original ? d->m_enemy : AsciiString::TheEmptyString;
	if (what.isNotEmpty())
		RA3Eva::get()->playRA3(what, original ? draw->getPosition() : nullptr);
}

//-------------------------------------------------------------------------------------------------
void RA3EvaAnnounceSpecialPowerReadyClientUpdate::crc(Xfer *xfer)
{
	ClientUpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3EvaAnnounceSpecialPowerReadyClientUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	ClientUpdateModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3EvaAnnounceSpecialPowerReadyClientUpdate::loadPostProcess()
{
	ClientUpdateModule::loadPostProcess();
	m_wasReady = -1;
}
