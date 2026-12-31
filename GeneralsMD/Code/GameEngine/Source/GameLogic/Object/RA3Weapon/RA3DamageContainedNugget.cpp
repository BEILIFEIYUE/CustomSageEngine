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


// RA3DamageContainedNugget.cpp -- see RA3DamageContainedNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "GameLogic/RA3Weapon/RA3DamageContainedNugget.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"

#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3FXListBehavior.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/Weapon.h"

#include <cmath>
#include "WWMath/DetMath.h"	// the logic's transcendental functions
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Orders.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

using namespace RA3WeaponVictims;

void RA3DamageContainedNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	m_amount = SageBinaryBinder::iniQuantizeNum(spec.amount);
	m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
	m_maxUnits = spec.maxUnits;
	bindDamageType(spec.damageType, m_damageType);
	bindDeathType(spec.deathType, m_deathType);
	if (!spec.secondFilter.empty())
		m_damageObjectFilter.parseString(spec.secondFilter.c_str());
}

/// (79C070, E1) as any nugget (78CDE0: its damage on the building itself is not asked); no clone's; a garrison that can be cleared, with a living one in it DamageObjectFilter takes
Bool RA3DamageContainedNugget::legalAgainst(const Object *source, const Object *victim, Int depth, Bool isForced) const
{
	if (!blastOn())
		return legalAgainstOld(source, victim);
	if (victim == nullptr || source == nullptr || (!landsOwn() && !RA3DamageNugget::legalAgainst(source, victim, depth, isForced)) ||
	    RA3WeaponStatuses::isOn(source, "CLONED"))
		return FALSE;
	const ContainModuleInterface *contain = victim->getContain();
	const ContainedItemsList *inside = contain != nullptr && !contain->isImmuneToClearBuildingAttacks() ? contain->getContainedItemsList() : nullptr;
	if (inside != nullptr)
		for (const Object *rider : *inside)
			if (!rider->isEffectivelyDead() && takesRider(rider, source))
				return TRUE;
	return FALSE;
}

Bool RA3DamageContainedNugget::takesRider(const Object *rider, const Object *source) const
{
	return !m_damageObjectFilter.isSet() || m_damageObjectFilter.matches(rider, source);
}

/// CSE_RA3_CONTAINED_BLAST_OLD=1: anything that holds somebody; the dead are left in it
Bool RA3DamageContainedNugget::blastOn()
{
	return RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_CONTAINED_BLAST_OLD"));
}

/// 7BE5A0: the object alone, whatever the Radius
void RA3DamageContainedNugget::strikeObject(const RA3WeaponHitContext &hit, Object *victim) const
{
	Object *source = TheGameLogic->findObjectByID(hit.sourceID);
	hurtInside(hit, victim, source, creditOf(source, hit.sourceID));
}

/** 75B0F0 (E1): the GARRISON ones about the place (the radius at least 1), but the shooter without SELF, UNATTACKABLE and INERT ones, each
	* that it takes and that is not too high or too near, as if the shot were on it */
void RA3DamageContainedNugget::strikePlace(const RA3WeaponHitContext &hit) const
{
	if (hit.impactPos == nullptr)
		return;
	// (742A60) a shield stopped the shot: its damage is the shield owner's alone. What the shield can not take goes on to him when the blast reaches him (995290)
	if (Object *owner = RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_SHIELD_CONTAINED_OLD")) ? shieldOwnerOf(hit) : nullptr)
	{
		Object *shot = TheGameLogic->findObjectByID(hit.sourceID);
		const RA3ProjectileEnd::KeepsRest rest(!ra3BlastReaches(m_partitionFilterTestType, owner, *hit.impactPos, std::max(1.0f, m_radius)));
		deal(hit, owner, m_amount, 0.0f, shot, creditOf(shot, hit.sourceID), FALSE);
		RA3FXListBehavior::playShieldFX(shot);	// (6E2FB0)
		return;
	}
	const Object *shooter = attackerOf(hit), *from = TheGameLogic->findObjectByID(hit.sourceID);
	const Bool self = hit.weapon != nullptr && (hit.weapon->getAffectsMask() & WEAPON_AFFECTS_SELF) != 0;
	static const Int s_garrison = RA3GameObjectTemplate::kindOfBit("GARRISON");
	const Real r = ra3BlastRadius(hit, m_radius);
	const ObjectID passedOver = hit.primaryVictimID == INVALID_ID ? hit.namedVictimID() : INVALID_ID;	// (75B0F0: not who the request names)
	for (Object *o : ra3AllWithin(*hit.impactPos, r > 1.0f ? r : 1.0f, m_partitionFilterTestType))
	{
		if (passedOver != INVALID_ID && o->getID() == passedOver)
			continue;
		if ((o == shooter && !self) || o->isKindOf(KINDOF_UNATTACKABLE) || o->isKindOf(KINDOF_INERT) ||
				!RA3GameObjectTemplate::of(o->getTemplate()).hasKindOfBit(s_garrison) || !takes(hit, o) ||
				!ra3HeightsAllow(m_maxHeight, m_maxHeightAboveTerrain, from, o))
			continue;
		const Real dx = o->getPosition()->x - hit.impactPos->x, dy = o->getPosition()->y - hit.impactPos->y;
		if (m_minRadius <= 0.0f || m_minRadius * m_minRadius <= dx * dx + dy * dy)
			strikeObject(hit, o);
	}
}

/// (7BE5A0, E1) of a garrison that can be cleared the first MaxUnitsToDamage living ones DamageObjectFilter takes. (WindowBlastFX at its points: all
/// data has FX_None)
void RA3DamageContainedNugget::hurtInside(const RA3WeaponHitContext &hit, Object *container, Object *source, ObjectID creditID) const
{
	ContainModuleInterface *contain = container->getContain();
	if (contain == nullptr || source == nullptr || RA3WeaponStatuses::isOn(source, "CLONED") || !contain->isGarrisonable() ||
	    contain->isImmuneToClearBuildingAttacks() || contain->getContainedItemsList() == nullptr)
		return;
	const std::vector<Object *> riders(contain->getContainedItemsList()->begin(), contain->getContainedItemsList()->end());
	Int hurt = 0;
	for (Object *rider : riders)
	{
		if (hurt >= m_maxUnits)
			break;
		if (rider->isEffectivelyDead() || !takesRider(rider, source))
			continue;
		++hurt;
		hurtRider(hit, container, rider, source, creditID);
	}
}

void RA3DamageContainedNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	if (!blastOn())
	{
		executeOnImpactOld(hit);
		return;
	}
	forEachVictim(hit, m_radius, m_specialObjectFilter, 360.0f, FALSE, [&](Object *container, Real, Object *source, ObjectID creditID, const Coord3D *)
	{
		hurtInside(hit, container, source, creditID);
	});
}

/// (7BE360, E1) its damage; whom it kills comes out with one health left, flies away from the building (1.5 a frame, up 1) and dies as he lands. Two
/// random numbers for each
void RA3DamageContainedNugget::hurtRider(const RA3WeaponHitContext &hit, Object *container, Object *rider, Object *source, ObjectID creditID) const
{
	deal(hit, rider, m_amount, 0.0f, source, creditID);
	if (!rider->isEffectivelyDead())
		return;
	if (rider->getContainedBy() == container)
		container->getContain()->removeFromContain(rider, FALSE);
	BodyModuleInterface *body = rider->getBodyModule();
	body->internalChangeHealth(1.0f - body->getHealth());
	rider->setEffectivelyDead(FALSE);
	rider->handlePartitionCellMaintenance();
	if (AIUpdateInterface *ai = rider->getAIUpdateInterface())
		{
			const RA3Orders::AsCommand asCommand;	// (7BE360 -> 787500)
			ai->aiIdle(CMD_FROM_AI);
		}
	RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of(rider);
	if (physics == nullptr)
		return;
	const Coord3D *from = container->getPosition(), *at = rider->getPosition();
	Coord3D way;
	way.set(at->x - from->x, at->y - from->y, 0.0f);
	if (way.x * way.x + way.y * way.y >= 0.0001f)
		way.normalize();
	else
		way.set(1.0f, 0.0f, 0.0f);
	way.x += GameLogicRandomValueReal(-0.25f, 0.25f);
	way.y += GameLogicRandomValueReal(-0.25f, 0.25f);
	way.set(way.x * 1.5f, way.y * 1.5f, 1.0f);
	physics->ra3LaunchWithVelocity(way, nullptr, nullptr, FALSE);
	physics->setAllowToFall(TRUE);
	if (RA3PhysicsBehavior::ra3Own(CSE_LOGIC_ENV("CSE_RA3_THROWN_STUNNED_OLD")))	// (757950) =1: not stunned
		physics->setStunned(TRUE);
	physics->ra3SetKillOnLand();
	rider->setModelConditionState(MODELCONDITION_FREEFALL);
}

// as before CSE_RA3_CONTAINED_BLAST_OLD
Bool RA3DamageContainedNugget::legalAgainstOld(const Object *source, const Object *victim) const
{
	// one of those inside it passes Inside
	const ContainModuleInterface *contain = victim->getContain();
	if (!contain)
		return FALSE;
	const ContainedItemsList *items = contain->getContainedItemsList();
	if (!items)
		return FALSE;
	for (const Object *in : *items)
		if (in && (!m_damageObjectFilter.isSet() || m_damageObjectFilter.matches(in, source)))
			return TRUE;
	return FALSE;
}

void RA3DamageContainedNugget::executeOnImpactOld(const RA3WeaponHitContext &hit) const
{
	forEachVictim(hit, m_radius, m_specialObjectFilter, 360.0f, FALSE, [&](Object *container, Real, Object *source, ObjectID creditID, const Coord3D *)
	{
		ContainModuleInterface *contain = container->getContain();
		const ContainedItemsList *items = contain ? contain->getContainedItemsList() : nullptr;
		if (!items)
			return;
		std::vector<Object *> hurt;
		for (Object *o : *items)
			if ((Int)hurt.size() < m_maxUnits && !o->isEffectivelyDead() && m_damageObjectFilter.matches(o, source))
				hurt.push_back(o);
		for (Object *o : hurt)
		{
			DamageInfo damageInfo;
			damageInfo.in.m_damageType = m_damageType;
			damageInfo.in.m_deathType = m_deathType;
			damageInfo.in.m_sourceID = creditID;
			damageInfo.in.m_sourcePlayerMask = (source && source->getControllingPlayer()) ? source->getControllingPlayer()->getPlayerMask() : 0;
			damageInfo.in.m_amount = m_amount * (hit.bonus ? hit.bonus->getField(WeaponBonus::DAMAGE) : 1.0f);
			RA3DamageWeaponScope weaponScope(hit.weapon);
			o->attemptDamage(&damageInfo);
		}
	});
}
