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
// CrateCollide.xsd (ShroudCrate & BombCrate, 1.12: vtable C30CE0, collide table C30BA0).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/RA3CrateCollide.h"

#include "Common/BitFlagsIO.h"
#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/LogicSwitch.h"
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
#include "GameLogic/RA3CollectState.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3ExperienceLevelTemplate.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <algorithm>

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

#include "RA3CrateCollideOld.inl"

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
/// (7A32F0, E1) whoever may have it and gets something from it: the effect is shown at him, the crate is taken, and dies its own
/// death (what its death modules leave is the crate's own player's). KillOnPickup is Uprising's: 1.12 always kills it
void RA3CrateCollide::onCollide(Object *other, const Coord3D *loc, const Coord3D *normal)
{
	if (!ownEffect())
	{
		onCollideOld(other, loc, normal);
		return;
	}
	if (!isValidToExecute(other) || !executeCrateBehavior(other))
		return;

	const RA3CrateCollideModuleData *d = getRA3CrateCollideModuleData();
	if (d->m_executeFX != nullptr)
		SageFXList::doFXObj(d->m_executeFX, other);
	if (d->m_killOnPickup)
	{
		m_taken = TRUE;
		getObject()->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
	}
}

//-------------------------------------------------------------------------------------------------
/// (6E6D30, E1) in its order; the last: only one that was sent to fetch it (RA3CollectState), not whoever comes by. Not here: a
/// CREEP unit takes none unless its player's side is a PLAYABLE one (83BCF0); no Red Alert 3 unit is a CREEP
Bool RA3CrateCollide::isValidToExecute(const Object *other) const
{
	if (!ownPickup())
		return isValidToExecuteOld(other);

	const Object *crate = getObject();
	const RA3CrateCollideModuleData *d = getRA3CrateCollideModuleData();
	if (other == nullptr || m_taken || other->isNeutralControlled())
		return FALSE;
	if (RA3WeaponStatuses::isOn(other, "CLONED") || RA3GameObjectTemplate::isNamedKindOf(other->getTemplate(), "HORDE"))
		return FALSE;

	const Bool building = d->m_isBuildingPickup && other->isKindOf(KINDOF_STRUCTURE);
	if (!building && other->getAIUpdateInterface() == nullptr)
		return FALSE;
	if (!other->isKindOfMulti(d->m_kindof, d->m_kindofnot))
		return FALSE;
	if (other->isEffectivelyDead() || crate->isEffectivelyDead())
		return FALSE;
	if (!building && crate->isAboveTerrain())
		return FALSE;

	const Player *player = other->getControllingPlayer();
	if (d->m_isForbidOwnerPlayer && crate->getControllingPlayer() == player)
		return FALSE;
	if (player != nullptr && player->getPlayerType() != PLAYER_HUMAN)
	{
		// (4D4590) IsHumanOnlyPickupInSinglePlayerCampaign: on in the XSD, off in no data
		if (d->m_isHumanOnlyPickup || RA3ExperienceLevelStore::isCurrentGameSinglePlayer())
			return FALSE;
	}
	if (d->m_pickupScience != nullptr && player != nullptr && !RA3Player::of(player)->hasRA3Tech(d->m_pickupScience))
		return FALSE;		// Uprising's PickupScience
	if (crate->isDestroyed())
		return FALSE;
	return !RA3Collect::on() || std::find(m_expected.begin(), m_expected.end(), other->getID()) != m_expected.end();
}

//-------------------------------------------------------------------------------------------------
/// each time it is told, once more (765D40 does not look whether it is there)
void RA3CrateCollide::expect(ObjectID id)
{
	m_expected.push_back(id);
}

//-------------------------------------------------------------------------------------------------
void RA3CrateCollide::forget(ObjectID id)
{
	const std::vector<ObjectID>::iterator it = std::find(m_expected.begin(), m_expected.end(), id);
	if (it != m_expected.end())
		m_expected.erase(it);
}

//-------------------------------------------------------------------------------------------------
/// (6D5D20, E1) the plain crate (ShroudCrate, BombCrate) only makes its sound: the rest is its death's
Bool RA3CrateCollide::executeCrateBehavior(Object *other)
{
	if (!ownEffect())
		return executeCrateBehaviorOld(other);
	soundFor(other);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3CrateCollide::soundFor(const Object *other) const
{
	const AsciiString &name = getRA3CrateCollideModuleData()->m_executeAudioEvent;
	if (other == nullptr || TheAudio == nullptr || name.isEmpty() || name.compareNoCase("nosound") == 0)
		return;
	AudioEventRTS event(name, other->getID());
	TheAudio->addAudioEvent(&event);
}

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_CRATE_PICKUP_OLD=1: Generals' conditions; no clones, hordes or campaign computers kept out
/*static*/ Bool RA3CrateCollide::ownPickup()
{
	return RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_CRATE_PICKUP_OLD"));
}

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_CRATE_EFFECT_OLD=1: Generals' crate effects and sounds, the crate joins the collector's team before it dies, and the
/// one a RandomCrate becomes is taken away without its death
/*static*/ Bool RA3CrateCollide::ownEffect()
{
	return RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_CRATE_EFFECT_OLD"));
}

//-------------------------------------------------------------------------------------------------
/// (6E6ED0, 6E6F80 -> 84CA30, E1) as an income of the kind 10: by the player's scale, under his cap, what is below 1 kept for the next; what
/// he got counts as earned. CSE_RA3_CRATE_INCOME_OLD=1: straight into his money, all of it counted
/*static*/ UnsignedInt RA3CrateCollide::payFor(Player *player, UnsignedInt money)
{
	const Int CRATE_INCOME = 10;
	UnsignedInt got = money;
	if (RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_CRATE_INCOME_OLD")))
		got = RA3Player::of(player)->earn(money, CRATE_INCOME);
	else
		player->getMoney()->deposit(money);
	player->getScoreKeeper()->addMoneyEarned(got);
	return got;
}

//-------------------------------------------------------------------------------------------------
void RA3CrateCollide::crc(Xfer *xfer)
{
	CollideModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3CrateCollide::xfer(Xfer *xfer)
{
	// (765D70, E1) the base, taken, the ones on their way. Version 2: taken; 3: they
	XferVersion v = 3;
	xfer->xferVersion(&v, 3);
	CollideModule::xfer(xfer);
	if (v >= 2)
		xfer->xferBool(&m_taken);
	if (v >= 3)
	{
		UnsignedShort count = (UnsignedShort)m_expected.size();
		xfer->xferUnsignedShort(&count);
		m_expected.resize(count, INVALID_ID);
		for (ObjectID &id : m_expected)
			xfer->xferObjectID(&id);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3CrateCollide::loadPostProcess()
{
	CollideModule::loadPostProcess();
}
