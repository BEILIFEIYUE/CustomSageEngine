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

// FILE: CC3WeaponSet.cpp //////////////////////////////////////////////////////////////////////////
// Desc: Command & Conquer 3 / Kane's Wrath weapon target legality & friendly-fire command gate,
//       derived from RA3WeaponSet and strictly isolated from Red Alert 3 settings.
//
// CC3 1.9 IDA E1/E2 Evidence:
//   - 0x00645BDF..0x00645D33 (Object::getAbleToAttackSpecificObject):
//       rejects source with ObjectStatus[5] NO_ATTACK (+0x7C bit 5), delegates HORDE (KindOf[111])
//       to its speaker's WeaponSet, calls 0x00644587, and for IMMOBILE (KindOf[4]) objects enforces
//       0x00580930 (PartitionFilterLineOfSight for ATTACK_NEEDS_LINE_OF_SIGHT / CAN_SHOOT_OVER_WALLS).
//   - 0x00644587..0x00644817 (WeaponSet::getAbleToAttackSpecificObject):
//       In CC3 Weapon.xml / AssetTypeWeaponTemplate.xsd, RadiusDamageAffects defaults to
//       "ALLIES ENEMIES NEUTRALS" (0x0E; 349/389 weapons include ALLIES) so warhead AOE splash and
//       Ctrl force-fire deal friendly-fire damage in 0x006263D7 (WeaponEffectNugget::isValidTarget).
//       Plain player attack commands (CMD_FROM_PLAYER, !(attackType & 1)) NEVER reach 0x006263D7 on
//       non-enemies because 0x00644587 intercepts them beforehand at two engine gates:
//         1) 0x006446A5..0x00644709: unless (rel == NEUTRAL && victim has KindOf[52] LINKED_TO_FLAG),
//            if rel != ENEMIES && !forced && !(rel == ALLIES && victim has KindOf[3] ALLY_TARGETABLE)
//            && commandSource == CMD_FROM_PLAYER && !victim->testScriptStatusBit(SCRIPT_TARGETABLE),
//            returns ATTACKRESULT_NOT_POSSIBLE (0).
//         2) 0x006447A6..0x006447F6: if !forced && victim->getContain() reports an apparent
//            controlling player whose relationship to source->getTeam() is != ENEMIES &&
//            commandSource == CMD_FROM_PLAYER && !victim->testScriptStatusBit(SCRIPT_TARGETABLE),
//            returns ATTACKRESULT_NOT_POSSIBLE (0).
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3Weapon/CC3WeaponSet.h"

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/SageGame.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3OpenContain.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Visibility.h"

namespace
{

Bool hasCC3Kind(const Object *obj, const char *name)
{
	if (obj == nullptr || obj->getTemplate() == nullptr)
		return FALSE;
	const RA3GameObjectTemplate &ext = RA3GameObjectTemplate::of(obj->getTemplate());
	const Int gameBit = RA3GameObjectTemplate::gameKindOfBit(name);
	if (gameBit >= 0 && ext.hasGameKindOfBit(gameBit))
		return TRUE;
	const Int bit = RA3GameObjectTemplate::kindOfBit(name);
	return bit >= 0 && ext.hasKindOf() && ext.hasKindOfBit(bit);
}

/// CC3 1.9 0x00644610..0x00644629 & 0x00644748..0x006447A5: an enclosed/masked rider inside a container
/// can only be targeted by another unit contesting the exact same building (or attached to it).
Bool cc3MayReachEnclosed(const Object *source, const Object *victim)
{
	if (RA3AttachUpdate::ra3ToldToTake(source, victim))
		return TRUE;
	const Object *victimContainer = victim->getContainedBy();
	if (victimContainer == nullptr || victimContainer->getContain() == nullptr)
		return FALSE;
	return source->getContainedBy() == victimContainer &&
		RA3WeaponStatuses::isOn(source, "CONTESTING_BUILDING") &&
		RA3WeaponStatuses::isOn(victim, "CONTESTING_BUILDING");
}

Bool cc3ShutByHolder(const Object *victim)
{
	const Object *in = victim->getContainedBy();
	if (in == nullptr || victim->isKindOf(KINDOF_MINE))
		return FALSE;
	if (in->getContain() != nullptr && in->getContain()->isEnclosingContainerFor(victim))
		return TRUE;
	const RA3OpenContain *holder = dynamic_cast<const RA3OpenContain *>(in->findContainingModule(victim));
	const std::vector<AsciiString> *statuses = holder != nullptr ? holder->getStatusOfContained() : nullptr;
	if (statuses != nullptr)
		for (const AsciiString &status : *statuses)
			if (status.compare("UNSELECTABLE") == 0 || status.compare("ENCLOSED") == 0)
				return TRUE;
	return FALSE;
}

/// CC3 1.9 0x00645D04..0x00645D24 -> 0x00580930: IMMOBILE attackers with KindOf[61] ATTACK_NEEDS_LINE_OF_SIGHT
/// or KindOf[219] CAN_SHOOT_OVER_WALLS test PartitionFilterLineOfSight against victim.
Bool cc3ImmobileLineOfSightPasses(const Object *source, const Object *victim)
{
	if (!source->isKindOf(KINDOF_IMMOBILE) || victim == nullptr)
		return TRUE;
	const RA3GameObjectTemplate &kinds = RA3GameObjectTemplate::of(source->getTemplate());
	const Bool needsLos = source->isKindOf(KINDOF_ATTACK_NEEDS_LINE_OF_SIGHT) || hasCC3Kind(source, "ATTACK_NEEDS_LINE_OF_SIGHT");
	const Bool shootOverWalls = kinds.hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_CAN_SHOOT_OVER_WALLS);
	if (!needsLos && !shootOverWalls)
		return TRUE;
	PartitionFilterLineOfSight filterLos(source);
	return filterLos.allow(const_cast<Object *>(victim));
}

} // namespace

//-------------------------------------------------------------------------------------------------
/*static*/ Bool CC3WeaponSet::isActive()
{
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only && Sage::tiberiumGame() && RA3Pathfinder::ra3Rules4Game();
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool CC3WeaponSet::weaponTargetOn()
{
	if (!isActive())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_CC3_WEAPON_TARGET_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
CanAttackResult CC3WeaponSet::getAbleToAttackSpecificObject(
	AbleToAttackType attackType,
	const Object *source,
	const Object *victim,
	CommandSourceType commandSource,
	WeaponSlotType specificSlot ) const
{
	if (!weaponTargetOn())
		return RA3WeaponSet::getAbleToAttackSpecificObject(attackType, source, victim, commandSource, specificSlot);

	// CC3 1.9 0x00645BF1 (NO_ATTACK on source) & 0x0064458E..0x006445EB (non-null, alive, not destroyed,
	// source != victim, victim not ObjectStatus[51] NOT_IN_WORLD).
	if (source == nullptr || victim == nullptr || source == victim)
		return ATTACKRESULT_NOT_POSSIBLE;
	if (source->isEffectivelyDead() || victim->isEffectivelyDead() ||
		source->isDestroyed() || victim->isDestroyed())
		return ATTACKRESULT_NOT_POSSIBLE;
	if (source->testStatus(OBJECT_STATUS_NO_ATTACK) || RA3WeaponStatuses::isOn(source, "NO_ATTACK"))
		return ATTACKRESULT_NOT_POSSIBLE;
	if (RA3WeaponStatuses::isOn(victim, "NOT_IN_WORLD"))
		return ATTACKRESULT_NOT_POSSIBLE;

	// CC3 1.9 0x00644610..0x00644663: MASKED / enclosed container, KindOf[56] UNATTACKABLE,
	// ObjectStatus[60] UNATTACKABLE, and ObjectStatus[26] NO_ATTACK_FROM_AI for CMD_FROM_AI.
	if (victim->isKindOf(KINDOF_UNATTACKABLE) || hasCC3Kind(victim, "UNATTACKABLE") ||
		RA3WeaponStatuses::isOn(victim, "UNATTACKABLE"))
		return ATTACKRESULT_NOT_POSSIBLE;
	if ((victim->testStatus(OBJECT_STATUS_MASKED) || RA3WeaponStatuses::isOn(victim, "ENCLOSED") || cc3ShutByHolder(victim)) &&
		!cc3MayReachEnclosed(source, victim))
		return ATTACKRESULT_NOT_POSSIBLE;
	if (commandSource == CMD_FROM_AI &&
		(victim->testStatus(OBJECT_STATUS_NO_ATTACK_FROM_AI) || RA3WeaponStatuses::isOn(victim, "NO_ATTACK_FROM_AI")))
		return ATTACKRESULT_NOT_POSSIBLE;

	// CC3 1.9 0x00644664..0x006446A3: stealth / disguise visibility gate (allows same-owner forced attack).
	const Bool forced = isForcedAttack(attackType);
	if (RA3Visibility::preventsAttack(source, victim, forced))
		return ATTACKRESULT_NOT_POSSIBLE;

	// CC3 1.9 0x006446A5..0x00644709: Direct Relationship Gate.
	// Intercepts plain player orders (CMD_FROM_PLAYER, !forced) against ALLIES and NEUTRALS BEFORE
	// weapon RadiusDamageAffects is consulted, except NEUTRAL + LINKED_TO_FLAG, ALLIES + ALLY_TARGETABLE,
	// or map-script OBJECT_STATUS_SCRIPT_TARGETABLE.
	const Relationship rel = source->getRelationship(victim);
	const Bool neutralFlagLink = (rel == NEUTRAL && hasCC3Kind(victim, "LINKED_TO_FLAG"));
	if (!neutralFlagLink)
	{
		if (rel != ENEMIES &&
			!forced &&
			!(rel == ALLIES && hasCC3Kind(victim, "ALLY_TARGETABLE")) &&
			commandSource == CMD_FROM_PLAYER &&
			!victim->testScriptStatusBit(OBJECT_STATUS_SCRIPT_TARGETABLE))
		{
			return ATTACKRESULT_NOT_POSSIBLE;
		}
	}

	// CC3 1.9 0x006447A6..0x006447F6: Garrison Apparent Controlling Player Gate.
	if (!forced)
	{
		const ContainModuleInterface *victimContain = victim->getContain();
		const Player *apparent = victimContain != nullptr
			? victimContain->getApparentControllingPlayer(source->getControllingPlayer())
			: nullptr;
		if (apparent != nullptr &&
			source->getTeam() != nullptr &&
			source->getTeam()->getRelationship(apparent->getDefaultTeam()) != ENEMIES &&
			commandSource == CMD_FROM_PLAYER &&
			!victim->testScriptStatusBit(OBJECT_STATUS_SCRIPT_TARGETABLE))
		{
			return ATTACKRESULT_NOT_POSSIBLE;
		}
	}

	// CC3 1.9 0x006447F8..0x0064480C & 0x00645D04..0x00645D24
	const CanAttackResult can = getAbleToUseWeaponAgainstTarget(
		attackType, source, victim, victim->getPosition(), commandSource, specificSlot);
	if (can != ATTACKRESULT_NOT_POSSIBLE && !cc3ImmobileLineOfSightPasses(source, victim))
		return ATTACKRESULT_NOT_POSSIBLE;
	return can;
}
