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
// RA3CrateCollide.cpp -- Red Alert 3's 1:1 module and base class for
// CrateCollide.xsd (ShroudCrate & BombCrate, retail 0x0079FB00 / 0x006E5240).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/RA3CrateCollide.h"

#include "Common/BitFlagsIO.h"
#include "Common/GameAudio.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/Xfer.h"
#include "GameClient/Anim2D.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3PlayerTech.h"

namespace
{
void parsePickupPlayerTech(INI *ini, void *, void *store, const void *)
{
	const char *tok = ini->getNextToken();
	*static_cast<const RA3PlayerTech **>(store) =
		(tok && TheRA3PlayerTechStore) ? TheRA3PlayerTechStore->findPlayerTech(tok) : nullptr;
}
}

//-------------------------------------------------------------------------------------------------
RA3CrateCollideModuleData::RA3CrateCollideModuleData()
{
	m_isForbidOwnerPlayer = FALSE;
	m_executeAnimationDisplayTimeInSeconds = 0.0f;
	m_executeAnimationZRisePerSecond = 0.0f;
	m_executeAnimationFades = TRUE;
	m_isBuildingPickup = FALSE;
	m_isHumanOnlyPickup = FALSE;
	m_allowMultiPickup = (RETAIL_COMPATIBLE_CRC != 0 || PRESERVE_MULTI_CRATE_PICKUP != 0);
	m_executeFX = nullptr;
	m_executeAudioEvent = AsciiString::TheEmptyString;
	m_killOnPickup = TRUE;
	m_pickupScience = nullptr;
	m_executionAnimationTemplate = AsciiString::TheEmptyString;
}

//-------------------------------------------------------------------------------------------------
void RA3CrateCollideModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	CollideModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] =
	{
		{ "RequiredKindOf", KindOfMaskType::parseFromINI, nullptr, offsetof(RA3CrateCollideModuleData, m_kindof) },
		{ "ForbiddenKindOf", KindOfMaskType::parseFromINI, nullptr, offsetof(RA3CrateCollideModuleData, m_kindofnot) },
		{ "ForbidOwnerPlayer", INI::parseBool, nullptr, offsetof(RA3CrateCollideModuleData, m_isForbidOwnerPlayer) },
		{ "BuildingPickup", INI::parseBool, nullptr, offsetof(RA3CrateCollideModuleData, m_isBuildingPickup) },
		{ "HumanOnly", INI::parseBool, nullptr, offsetof(RA3CrateCollideModuleData, m_isHumanOnlyPickup) },
		{ "AllowMultiPickup", INI::parseBool, nullptr, offsetof(RA3CrateCollideModuleData, m_allowMultiPickup) },
		{ "PickupScience", parsePickupPlayerTech, nullptr, offsetof(RA3CrateCollideModuleData, m_pickupScience) },
		{ "ExecuteFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3CrateCollideModuleData, m_executeFX) },
		{ "ExecuteAudioEvent", INI::parseAsciiString, nullptr, offsetof(RA3CrateCollideModuleData, m_executeAudioEvent) },
		{ "KillOnPickup", INI::parseBool, nullptr, offsetof(RA3CrateCollideModuleData, m_killOnPickup) },
		{ "ExecuteAnimation", INI::parseAsciiString, nullptr, offsetof(RA3CrateCollideModuleData, m_executionAnimationTemplate) },
		{ "ExecuteAnimationTime", INI::parseReal, nullptr, offsetof(RA3CrateCollideModuleData, m_executeAnimationDisplayTimeInSeconds) },
		{ "ExecuteAnimationZRise", INI::parseReal, nullptr, offsetof(RA3CrateCollideModuleData, m_executeAnimationZRisePerSecond) },
		{ "ExecuteAnimationFades", INI::parseBool, nullptr, offsetof(RA3CrateCollideModuleData, m_executeAnimationFades) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3CrateCollide::RA3CrateCollide(Thing *thing, const ModuleData *moduleData)
	: CollideModule(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3CrateCollide::~RA3CrateCollide()
{
}

//-------------------------------------------------------------------------------------------------
void RA3CrateCollide::onCollide(Object *other, const Coord3D *, const Coord3D *)
{
	const RA3CrateCollideModuleData *modData = getRA3CrateCollideModuleData();
	if (isValidToExecute(other))
	{
		if (executeCrateBehavior(other))
		{
			if (modData->m_executeFX != nullptr)
				SageFXList::doFXObj(modData->m_executeFX, other);

			if (!modData->m_executeAudioEvent.isEmpty() &&
			    modData->m_executeAudioEvent.compareNoCase("nosound") != 0 &&
			    TheAudio != nullptr)
			{
				AudioEventRTS ev(modData->m_executeAudioEvent, getObject()->getID());
				ev.setPosition(getObject()->getPosition());
				TheAudio->addAudioEvent(&ev);
			}

			if (modData->m_killOnPickup)
				TheGameLogic->destroyObject(getObject());
		}

		if (TheAnim2DCollection &&
		    !modData->m_executionAnimationTemplate.isEmpty() &&
		    TheGameLogic->getDrawIconUI())
		{
			Anim2DTemplate *animTemplate = TheAnim2DCollection->findTemplate(modData->m_executionAnimationTemplate);
			TheInGameUI->addWorldAnimation(
				animTemplate,
				getObject()->getPosition(),
				WORLD_ANIM_FADE_ON_EXPIRE,
				modData->m_executeAnimationDisplayTimeInSeconds,
				modData->m_executeAnimationZRisePerSecond);
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3CrateCollide::isValidToExecute(const Object *other) const
{
	if (other == nullptr)
		return FALSE;
	if (other->isNeutralControlled())
		return FALSE;

	const RA3CrateCollideModuleData *md = getRA3CrateCollideModuleData();
	const Bool validBuildingAttempt = md->m_isBuildingPickup && other->isKindOf(KINDOF_STRUCTURE);

	if (other->getAIUpdateInterface() == nullptr && !validBuildingAttempt)
		return FALSE;
	if (!other->isKindOfMulti(md->m_kindof, md->m_kindofnot))
		return FALSE;
	if (other->isEffectivelyDead())
		return FALSE;
	if (getObject()->isAboveTerrain() && !validBuildingAttempt)
		return FALSE;

#if !RETAIL_COMPATIBLE_CRC
	if (getObject()->isDestroyed() && !md->m_allowMultiPickup)
		return FALSE;
#endif

	if (md->m_isForbidOwnerPlayer && (getObject()->getControllingPlayer() == other->getControllingPlayer()))
		return FALSE;
	if (md->m_isHumanOnlyPickup && other->getControllingPlayer() && (other->getControllingPlayer()->getPlayerType() != PLAYER_HUMAN))
		return FALSE;
	if ((md->m_pickupScience != nullptr) && other->getControllingPlayer() && !RA3Player::of(other->getControllingPlayer())->hasRA3Tech(md->m_pickupScience))
		return FALSE;
	if (other->isKindOf(KINDOF_PARACHUTE))
		return FALSE;

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3CrateCollide::executeCrateBehavior(Object *other)
{
	const RA3CrateCollideModuleData *d = getRA3CrateCollideModuleData();
	if (d->m_killOnPickup)
	{
		// Retail CrateCollide: adopt collector's team before dying so CreateObjectDie (e.g. OCL_ShroudCrateRevealer)
		// spawns on the collector's team, while BombCrate's FireWeaponWhenDead explodes at the crate's position.
		if (other != nullptr && other->getTeam() != nullptr)
			getObject()->setTeam(other->getTeam());
		getObject()->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
		return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3CrateCollide::crc(Xfer *xfer)
{
	CollideModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3CrateCollide::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	CollideModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3CrateCollide::loadPostProcess()
{
	CollideModule::loadPostProcess();
}
