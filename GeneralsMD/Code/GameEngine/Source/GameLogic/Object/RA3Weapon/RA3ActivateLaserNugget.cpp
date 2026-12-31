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


// RA3ActivateLaserNugget.cpp -- see RA3ActivateLaserNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "GameLogic/RA3Weapon/RA3ActivateLaserNugget.h"

#include "Common/DrawModule.h"
#include "Common/GlobalData.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3LaserStateModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"

#include <cmath>
#include "WWMath/DetMath.h"	// the logic's transcendental functions
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

using namespace RA3WeaponVictims;

void RA3ActivateLaserNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	m_laserId = spec.beamId;
	m_lifetime = SageBinaryBinder::msToFramesDuration(spec.durationMs);
	m_seconds = (Real)spec.durationMs * 0.001f;
	if (spec.overShoot != 0.0f)
		m_overShoot = SageBinaryBinder::iniQuantizeNum(spec.overShoot);
	m_onlyIfInactive = spec.onlyIfInactive ? TRUE : FALSE;
	if (!spec.hitGroundFX.empty())
		m_hitGroundFX = TheSageFXListStore ? TheSageFXListStore->findFXList(spec.hitGroundFX.c_str()) : nullptr;
}

/** 7CF5E0 (E1): Lifetime in whole frames, the rest cut off, shorter by the shooter's RATE_OF_FIRE; and the last of them counts (7C3A40, 7C3B30, E1: it is
	* out once the frame is above the one it lasts to). CSE_RA3_LASER_TIME_OLD=1 (drawing only): rounded up, whatever his rate */
UnsignedInt RA3ActivateLaserNugget::beamFrames(const Object *shooter) const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_LASER_TIME_OLD");
	if (!Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1'))
		return m_lifetime;
	const Int frames = (Int)(LOGICFRAMES_PER_SECONDS_REAL * m_seconds);
	Real rate = 1.0f;
	const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(shooter);
	return 1 + (UnsignedInt)(pool != nullptr && pool->fold(SageAttributeModifierPool::RATE_OF_FIRE, rate) && rate > 0.0f ? (Int)((Real)frames / rate) : frames);
}

/// a weapon with a projectile: its beam as it fires (the shot itself lands elsewhere, later)
void RA3ActivateLaserNugget::onWeaponFired(const RA3WeaponTemplate *weapon, const Object *source, Object *victim, const Coord3D *targetPos, const WeaponBonus &bonus) const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_LASER_TARGET_BONE_ORDERING_OLD");
	if (weapon->getProjectileTemplate() == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() || (old != nullptr && old[0] == '1'))
		return;
	RA3WeaponHitContext hit;
	hit.weapon = weapon;
	hit.sourceID = source->getID();
	hit.primaryVictimID = victim ? victim->getID() : INVALID_ID;
	hit.impactPos = targetPos;
	hit.bonus = &bonus;
	if (landsOwn() && !(victim != nullptr ? takes(hit, victim) : takesPlace(hit)))	// (NUG-16: 75A5D0)
		return;
	executeOnImpact(hit);
}

void RA3ActivateLaserNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	Object *source = TheGameLogic->findObjectByID(hit.sourceID);
	if (!source)
		return;
	Object *victim = hit.primaryVictimID ? TheGameLogic->findObjectByID(hit.primaryVictimID) : nullptr;
	const char *laserOrdOld = CSE_LOGIC_ENV("CSE_RA3_LASER_TARGET_BONE_ORDERING_OLD");
	const Bool laserTargetNew = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(laserOrdOld != nullptr && laserOrdOld[0] == '1');
	const char *targetBone = nullptr;
	Coord3D localTarget = {0.0f, 0.0f, 0.0f};
	Bool hasLocalTarget = FALSE;
	Coord3D target;
	if (victim)
	{
		victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), target);
		if (laserTargetNew)
		{
			if (hit.weapon && hit.weapon->getRA3PreferredTargetBone().isNotEmpty())
			{
				targetBone = hit.weapon->getRA3PreferredTargetBone().str();
				Coord3D bonePos;
				if (victim->getSingleLogicalBonePosition(targetBone, &bonePos, nullptr))
					target = bonePos;
			}
			const RA3Weapon *firing = RA3Weapon::ra3FiringNow();
			Coord3D keptLocal;
			Bool keptFixed = FALSE;
			if (targetBone == nullptr && firing != nullptr && firing->getTemplate() == hit.weapon &&
				firing->ra3TakeAim(victim, keptLocal, keptFixed))
			{
				ra3ContactLocalToWorld(victim, keptLocal, target);
				localTarget = keptLocal;
				hasLocalTarget = TRUE;
			}
			else
			{
				Vector3 vLocal;
				Matrix3D::Inverse_Transform_Vector(*victim->getTransformMatrix(), Vector3(target.x, target.y, target.z), &vLocal);
				localTarget.x = vLocal.X;
				localTarget.y = vLocal.Y;
				localTarget.z = vLocal.Z;
				hasLocalTarget = TRUE;
			}
		}
	}
	else if (hit.impactPos)
	{
		target = *hit.impactPos;
		if (m_hitGroundFX)
			SageFXList::doFXPos(m_hitGroundFX, hit.impactPos);
	}
	else
		return;
	// Uprising SweepingLaserStateModule (0x7CE640): run SweepWeapon logic even in headless mode
	RA3LaserStateModule::activateLaser(source, m_laserId, target, m_lifetime, m_onlyIfInactive);
	Drawable *draw = source->getDrawable();
	if (!draw)
		return;
	// the slot of the weapon that fired (the beam starts at its bone)
	WeaponSlotType wslot = PRIMARY_WEAPON;
	for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
	{
		const Weapon *w = source->getWeaponInWeaponSlot((WeaponSlotType)i);
		if (w && RA3WeaponTemplate::cast(w->getTemplate()) == hit.weapon)
		{
			wslot = (WeaponSlotType)i;
			break;
		}
	}
	const Real widthScalar = RA3Weapon::ra3ChargeScalarOn() ? RA3Weapon::ra3FireScalarNow() : 1.0f;
	for (DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
		if (LaserBeamDrawInterface *li = (*dm)->getLaserBeamDrawInterface())
			li->activateLaser(m_laserId, wslot, victim ? victim->getID() : INVALID_ID, target, beamFrames(source), m_overShoot,
				m_onlyIfInactive, targetBone, hasLocalTarget ? &localTarget : nullptr, widthScalar);
}
