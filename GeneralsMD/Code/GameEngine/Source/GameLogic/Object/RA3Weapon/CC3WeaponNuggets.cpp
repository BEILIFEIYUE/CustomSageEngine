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

// CC3WeaponNuggets.cpp -- Command & Conquer 3 1.9 WeaponEffectNugget subclasses:
//   - CC3ContainedObjectAttackNugget (0x625B09 -> 0x625AA0)
//   - CC3ScatterProjectileNugget (0x64ECC9 -> 0x6475D7)
//   - CC3InformationWarfareNugget (0x603AD8 -> 0x4C0493)

#include "PreRTS.h"

#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/RandomValue.h"
#include "Common/SageObjectImport.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectIter.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Weapon/CC3WeaponNuggets.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"

namespace
{
Bool cc3WeaponNuggetsActive()
{
	const char *old = CSE_LOGIC_ENV("CSE_CC3_WEAPON_NUGGETS_OLD");
	return !(old != nullptr && old[0] == '1');
}

// CC3 1.9 0x625AA0: recursively command carrier and its contained passengers to attack victim.
void orderContainedAndSelfToAttack(Object *carrier, Object *victim, Int depth)
{
	if (carrier == nullptr || victim == nullptr || carrier == victim || carrier->isEffectivelyDead() || depth > 4)
		return;

	if (carrier->isKindOf(KINDOF_CAN_ATTACK))
	{
		if (AIUpdateInterface *ai = carrier->getAIUpdateInterface())
			ai->aiAttackObject(victim, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
	}

	if (ContainModuleInterface *contain = carrier->getContain())
	{
		const ContainedItemsList *items = contain->getContainedItemsList();
		if (items != nullptr)
		{
			for (ContainedItemsList::const_iterator it = items->begin(); it != items->end(); ++it)
			{
				if (Object *passenger = *it)
					orderContainedAndSelfToAttack(passenger, victim, depth + 1);
			}
		}
	}
}
}

//-------------------------------------------------------------------------------------------------
void CC3ContainedObjectAttackNugget::strikeObject(const RA3WeaponHitContext &hit, Object *victim) const
{
	if (!cc3WeaponNuggetsActive() || victim == nullptr || TheGameLogic == nullptr)
		return;
	Object *source = TheGameLogic->findObjectByID(hit.sourceID);
	if (source == nullptr)
		source = const_cast<Object *>(attackerOf(hit));
	if (source != nullptr)
		orderContainedAndSelfToAttack(source, victim, 0);
}

//-------------------------------------------------------------------------------------------------
void CC3ContainedObjectAttackNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	if (!cc3WeaponNuggetsActive() || TheGameLogic == nullptr)
		return;
	ObjectID vid = hit.namedVictimID();
	if (vid == INVALID_ID)
		vid = hit.intendedVictimID;
	if (vid == INVALID_ID)
		return;
	Object *victim = TheGameLogic->findObjectByID(vid);
	if (victim != nullptr)
		strikeObject(hit, victim);
}

//-------------------------------------------------------------------------------------------------
void CC3ScatterProjectileNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	m_scatterMin = spec.minRadius;
	m_scatterMax = spec.radius >= spec.minRadius ? spec.radius : spec.minRadius;
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x64ECC9 -> 0x6475D7: deflect a BezierProjectile's endpoint by +-rand(ScatterMin, ScatterMax) on X/Y/Z.
void CC3ScatterProjectileNugget::scatterVictim(Object *victim) const
{
	if (victim == nullptr || victim->isEffectivelyDead())
		return;
	RA3BezierProjectileUpdate *bezier = RA3BezierProjectileUpdate::of(victim);
	if (bezier == nullptr)
		return;

	Coord3D end = bezier->getRA3Destination();
	const Real dx = GameLogicRandomValueReal(m_scatterMin, m_scatterMax);
	const Real dy = GameLogicRandomValueReal(m_scatterMin, m_scatterMax);
	const Real dz = GameLogicRandomValueReal(m_scatterMin, m_scatterMax);
	const Real sx = GameLogicRandomValue(0, 1) ? -1.0f : 1.0f;
	const Real sy = GameLogicRandomValue(0, 1) ? -1.0f : 1.0f;
	const Real sz = GameLogicRandomValue(0, 1) ? -1.0f : 1.0f;

	end.x += sx * dx;
	end.y += sy * dy;
	end.z += sz * dz;
	if (TheTerrainLogic != nullptr)
	{
		const Real groundZ = TheTerrainLogic->getGroundHeight(end.x, end.y);
		if (groundZ > end.z)
			end.z = groundZ;
	}

	RA3WeaponStatuses::set(victim, "DEFLECTED_BY_SPECIAL_POWER", TRUE);
	bezier->cc3ScatterDestination(end);
}

//-------------------------------------------------------------------------------------------------
void CC3ScatterProjectileNugget::strikeObject(const RA3WeaponHitContext & /*hit*/, Object *victim) const
{
	if (!cc3WeaponNuggetsActive() || victim == nullptr)
		return;
	scatterVictim(victim);
}

//-------------------------------------------------------------------------------------------------
void CC3ScatterProjectileNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	if (!cc3WeaponNuggetsActive() || TheGameLogic == nullptr)
		return;
	ObjectID vid = hit.namedVictimID();
	if (vid != INVALID_ID)
	{
		if (Object *victim = TheGameLogic->findObjectByID(vid))
		{
			if (takes(hit, victim))
				scatterVictim(victim);
		}
		return;
	}
	if (hit.impactPos != nullptr && ThePartitionManager != nullptr)
	{
		const Real scanRadius = hit.weapon != nullptr ? 300.0f : 0.0f;
		if (scanRadius > 0.0f)
		{
			SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(
				hit.impactPos, scanRadius, FROM_CENTER_3D);
			MemoryPoolObjectHolder hold(iter);
			for (Object *other = iter ? iter->first() : nullptr; other != nullptr; other = iter->next())
			{
				if (takes(hit, other))
					scatterVictim(other);
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void CC3InformationWarfareNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	m_infoWarMask = (UnsignedInt)spec.damageSubType;
	m_radarJamRadius = spec.radius;
	m_radarJamDurationSeconds = spec.suppressionDurationSec;
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x603AD8: apply RADAR_JAM (bit 1 = 0x02) or RESET_RADAR_* (bits 2..6 = 0x04..0x40).
void CC3InformationWarfareNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	if (!cc3WeaponNuggetsActive() || TheGameLogic == nullptr || m_infoWarMask == 0)
		return;

	const Object *source = attackerOf(hit);
	if (source == nullptr && hit.sourceID != INVALID_ID)
		source = TheGameLogic->findObjectByID(hit.sourceID);
	if (source == nullptr)
		return;

	Player *owner = source->getControllingPlayer();
	RA3Player *ra3Owner = RA3Player::of(owner);
	if (owner == nullptr || ra3Owner == nullptr)
		return;

	if ((m_infoWarMask & 0x02u) != 0)
	{
		const Coord3D pos = hit.impactPos != nullptr ? *hit.impactPos : *source->getPosition();
		const UnsignedInt now = TheGameLogic->getFrame();
		const UnsignedInt durFrames = m_radarJamDurationSeconds > 0.0f
			? (UnsignedInt)(m_radarJamDurationSeconds * (Real)LOGICFRAMES_PER_SECOND)
			: 0u;
		RA3Player::jamRA3Radar(owner, now + durFrames, pos, m_radarJamRadius);
	}

	if ((m_infoWarMask & 0x7Cu) != 0)
		ra3Owner->resetRA3RadarAttacks(m_infoWarMask);
}
