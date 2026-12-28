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

// RA3Visibility.cpp -- whether an object is hidden from a player (RA3Visibility.h)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/SageGame.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3SpecialDisguiseUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Invisibility.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Visibility.h"

namespace
{

Bool testsOn()
{
	if (RA3InvisibilityManager::cc3On())
		return TRUE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HIDDEN_TEST_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool hasCanAttackStealthed(const Object *obj)
{
	const RA3GameObjectTemplate &ext = RA3GameObjectTemplate::of(obj->getTemplate());
	if (RA3InvisibilityManager::cc3On())
	{
		const Int bit = RA3GameObjectTemplate::cc3KindOfModelCondOn()
			? RA3GameObjectTemplate::gameKindOfBit("CAN_ATTACK_STEALTHED")
			: RA3GameObjectTemplate::kindOfBit("CAN_ATTACK_STEALTHED");
		return ext.hasGameKindOfBit(bit);
	}
	return ext.hasKindOfBit(227);
}

/// invisible (+200: 0x800 STEALTH, 0x1000 CAMOUFLAGE; a prop's disguise is one, 7CA0D0) or its status 17 on. The engine's
/// STEALTHED of a disguised unit is ours alone
Bool isInvisible(const Object *obj)
{
	if (RA3InvisibilityManager::isInvisible(obj))
		return TRUE;
	if (!obj->testStatus(OBJECT_STATUS_DISGUISED))
		return RA3WeaponStatuses::has(obj, "STEALTHED");
	const RA3SpecialDisguiseUpdate *disguise = RA3SpecialDisguiseUpdate::of(obj);
	return disguise != nullptr && disguise->isDisguisedAsProp();
}

/// 718500 (E1): disguised, and what it looks like is not the player's enemy
Bool looksHarmless(const Object *obj, const Player *player)
{
	if (!obj->testStatus(OBJECT_STATUS_DISGUISED) || !obj->isDisguised())
		return FALSE;
	const Player *looks = ThePlayerList->getNthPlayer(obj->getDisguisedPlayerIndex());
	return looks != nullptr && player->getRelationship(RA3Player::givenTeam(looks)) != ENEMIES;
}

/// 6FB880 (E1): one with the KindOf 275 ATTACH_ATTACK (the Terror Drone) that sits on it. GGC_RA3_ATTACH_SEES_OLD=1: not asked
Bool sitsOn(const Object *source, const Object *victim)
{
	static const Int attachAttack = RA3GameObjectTemplate::kindOfBit("ATTACH_ATTACK");
	if (attachAttack < 0 || !RA3GameObjectTemplate::of(source->getTemplate()).hasKindOfBit(attachAttack) || Sage::tiberiumGame() ||
		!RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_ATTACH_SEES_OLD")))
		return FALSE;
	const RA3AttachUpdate *its = RA3AttachUpdate::of(source);
	return its != nullptr && its->getParentID() == victim->getID();
}

} // namespace

//-------------------------------------------------------------------------------------------------
/// 6FB820 (E1): what hides does not matter to it, nor to its own looking for targets: among others to one in the AGGRESSIVE stance (its StancesBehavior,
/// as 717540 asks it). GGC_RA3_AGGRESSIVE_SEES_OLD=1: the stance is not asked
Bool RA3Visibility::ignoresStealth(const Object *obj)
{
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
	if (ai != nullptr && ai->getRA3Stance() == RA3AIUpdateInterface::RA3_STANCE_AGGRESSIVE && !Sage::tiberiumGame() &&
		RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_AGGRESSIVE_SEES_OLD")))
		return TRUE;
	const Drawable *draw = obj->getDrawable();
	return obj->testStatus(OBJECT_STATUS_IGNORING_STEALTH) || RA3WeaponStatuses::isOn(obj, "INSIDE_GARRISON") ||
		RA3WeaponStatuses::isOn(obj, "CAN_ATTACK_WHILE_STEALTHED") ||
		(draw != nullptr && draw->getModelConditionFlags().test(MODELCONDITION_ATTACK_MOVING)) ||
		hasCanAttackStealthed(obj);	// (CAN_ATTACK_STEALTHED)
}

//-------------------------------------------------------------------------------------------------
/// 7FE520 (E1; r35_result_B (a) B 7): an invisible one, a prop's disguise too, does not
Bool RA3Visibility::looksForTargets(const Object *obj)
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_INVIS_NOSCAN_OLD");
	if ((!Sage::isRedAlert3Family() && !RA3InvisibilityManager::cc3On()) || !RA3Pathfinder::ra3Rules4Game() || (old != nullptr && old[0] == '1'))
		return TRUE;
	return !isInvisible(obj) || ignoresStealth(obj);
}

//-------------------------------------------------------------------------------------------------
/// 7185B0 (E1): statuses 100 INVISIBLE_DETECTED, 99 INVISIBLE_DETECTED_BY_FRIEND and 19 DETECTED off; 17 STEALTHED or 154
/// CAN_STEALTH_FROM_PRODUCER on; and not when a computer player sees it because it fired lately (7183F0: seesStealthed)
Bool RA3Visibility::hiddenFrom(const Object *target, const Player *player)
{
	if (player != nullptr && player->seesStealthed(target))
		return FALSE;
	static const Int invisibleDetected = RA3WeaponStatuses::statusIndex("INVISIBLE_DETECTED");
	static const Int detectedByFriend = RA3WeaponStatuses::statusIndex("INVISIBLE_DETECTED_BY_FRIEND");
	static const Int detected = RA3WeaponStatuses::statusIndex("DETECTED");
	static const Int stealthed = RA3WeaponStatuses::statusIndex("STEALTHED");
	static const Int fromProducer = RA3WeaponStatuses::statusIndex("CAN_STEALTH_FROM_PRODUCER");
	const Int seen[] = {invisibleDetected, detectedByFriend, detected};
	for (Int k = 0; k < 3; ++k)
		if (seen[k] >= 0 && RA3WeaponStatuses::isOn(target, seen[k]))
			return FALSE;
	if (testsOn())
		return isInvisible(target) || (fromProducer >= 0 && RA3WeaponStatuses::isOn(target, fromProducer));
	return (stealthed >= 0 && RA3WeaponStatuses::isOn(target, stealthed)) ||
		(fromProducer >= 0 && RA3WeaponStatuses::isOn(target, fromProducer));
}

//-------------------------------------------------------------------------------------------------
/// 718650 (E1) for the player's own eyes: how he stands to the player, not to the very team it is in (83B300). (Its transports with none but stealthed ones in them: the game has none)
Bool RA3Visibility::isSeenAsEnemy(const Object *target, const Player *player)
{
	return player->getRelationship(RA3Player::givenTeam(target->getControllingPlayer())) == ENEMIES && !looksHarmless(target, player) &&
		(!isInvisible(target) || target->testStatus(OBJECT_STATUS_DETECTED));
}

//-------------------------------------------------------------------------------------------------
Bool RA3Visibility::hiddenInScan(const Object *target, const Player *player)
{
	if (!testsOn())
		return hiddenFrom(target, player);
	return (looksHarmless(target, player) || (isInvisible(target) && !target->testStatus(OBJECT_STATUS_DETECTED))) &&
		!player->seesStealthed(target);
}

Bool RA3Visibility::hiddenInScan(const Object *target, const Object *viewer)
{
	const Player *player = viewer->getControllingPlayer();
	// 719810, 718650 (E1): the disguise first; a computer player sees through either what fired lately. (Its buildings with
	// none but stealthed ones in them: no unit of Red Alert 3's is a STEALTH_GARRISON)
	if (player != nullptr && testsOn())
		return hiddenInScan(target, player);
	if (target->testStatus(OBJECT_STATUS_STEALTHED) && !target->testStatus(OBJECT_STATUS_DETECTED))
	{
		if (!target->isKindOf(KINDOF_DISGUISER))
			return player == nullptr || !player->seesStealthed(target);
		if (!target->testStatus(OBJECT_STATUS_DISGUISED) || !target->isDisguised())
			return FALSE;
		// one that looks like an enemy's is no more hidden than that; like another's, it is
		const Player *looks = ThePlayerList->getNthPlayer(target->getDisguisedPlayerIndex());
		return player != nullptr && looks != nullptr && player->getRelationship(looks->getDefaultTeam()) != ENEMIES;
	}
	// a building with none but stealthed ones in it, not detected (the first: they all are, or none)
	const ContainModuleInterface *contain = target->getContain();
	if (contain == nullptr || contain->getContainedItemsList()->empty())
		return FALSE;
	const Player *apparent = contain->getApparentControllingPlayer(player);
	if (contain->getStealthUnitsContained() != contain->getContainCount())
		return FALSE;
	const Object *first = contain->getContainedItemsList()->front();
	return first != nullptr && !first->testStatus(OBJECT_STATUS_DETECTED) && apparent != nullptr &&
		viewer->getTeam()->getRelationship(apparent->getDefaultTeam()) == ENEMIES;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Visibility::preventsAttack(const Object *source, const Object *victim, Bool forced)
{
	const Player *player = source->getControllingPlayer();
	// 7AC770 (E1): an enemy that looks harmless, unless forced; then what is hidden, forced or not; neither to one that sits on it (7AC88D)
	if (player != nullptr && testsOn())
	{
		if (sitsOn(source, victim))
			return FALSE;
		if (!forced && source->getRelationship(victim) == ENEMIES && looksHarmless(victim, player))
			return TRUE;
		if (ignoresStealth(source) || (forced && player == victim->getControllingPlayer()))
			return FALSE;
		return hiddenFrom(victim, player);
	}
	if (source->testStatus(OBJECT_STATUS_IGNORING_STEALTH) || (forced && player == victim->getControllingPlayer()))
		return FALSE;
	// a forced attack may be made on what is disguised
	if (forced && victim->isKindOf(KINDOF_DISGUISER) && victim->testStatus(OBJECT_STATUS_DISGUISED))
		return FALSE;
	if (!victim->testStatus(OBJECT_STATUS_STEALTHED) || victim->testStatus(OBJECT_STATUS_DETECTED))
		return FALSE;
	if (!victim->isKindOf(KINDOF_DISGUISER))
		return player == nullptr || !player->seesStealthed(victim);
	if (!victim->isDisguised())
		return FALSE;
	const Player *looks = ThePlayerList->getNthPlayer(victim->getDisguisedPlayerIndex());
	return player != nullptr && looks != nullptr && player->getRelationship(looks->getDefaultTeam()) != ENEMIES;
}
