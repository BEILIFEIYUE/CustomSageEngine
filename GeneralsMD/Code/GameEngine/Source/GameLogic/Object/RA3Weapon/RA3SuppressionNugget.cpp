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


// RA3SuppressionNugget.cpp -- see RA3SuppressionNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/OpenCNCRules.h"
#include "GameLogic/RA3Weapon/RA3SuppressionNugget.h"

#include "Common/GlobalData.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/CC3SuppressionUpdate.h"
#include "GameLogic/Module/RA3SuppressionUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponEffect.h"

#include <cmath>
#include "WWMath/DetMath.h"	// the logic's transcendental functions
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

using namespace RA3WeaponVictims;

void RA3SuppressionNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
	m_amount = SageBinaryBinder::iniQuantizeNum(spec.amount);
	m_duration = SageBinaryBinder::iniQuantizeNum(spec.suppressionDurationSec);
}

/// 6F9D60 (E1): where the object is (at a place 6F9D90: there)
void RA3SuppressionNugget::strikeObject(const RA3WeaponHitContext &hit, Object *victim) const
{
	RA3WeaponHitContext at = hit;
	at.impactPos = victim->getPosition();
	executeOnImpact(at);
}

void RA3SuppressionNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	// OpenCNC (rules 4, E138 12-01, NBM-3 / NUG-1: 6F9D90, E2) Red Alert 3's: an entry for the firer's player where it hits
	// (RA3Suppression), no one reached here. GGC_RA3_SUPPRESSION_OLD=1: as below, as before
	if (RA3Suppression::on())
	{
		if (hit.impactPos != nullptr)
		{
			// (6F9D90 -> 6F9260's slot 56, E1) its radius by the AREA_OF_EFFECT of whose shot it is, not of the projectile.
			// GGC_RA3_SUPPRESS_SHOOTER_OLD=1: a projectile's own, none
			const char *old = GGC_LOGIC_ENV("GGC_RA3_SUPPRESS_SHOOTER_OLD");
			const Object *source = TheGameLogic->findObjectByID(hit.sourceID), *shooter = attackerOf(hit);
			const SageAttributeModifierPool *pool = shooter != source && landsOwn() && !(old != nullptr && old[0] == '1') ? SageAttributeModifierPool::of(shooter) : nullptr;
			RA3Suppression::addEntry(source, *hit.impactPos, pool != nullptr ? m_radius * pool->multiplier(SageAttributeModifierPool::AREA_OF_EFFECT) : m_radius,
				m_amount, m_duration);
		}
		return;
	}
	if (m_amount <= 0.0f || m_duration <= 0.0f)
		return;
	const Int f = (Int)ceilf(m_duration * LOGICFRAMES_PER_SECOND - 0.001f);
	const UnsignedInt frames = f > 0 ? (UnsignedInt)f : 1u;
	forEachVictim(hit, m_radius, m_specialObjectFilter, 360.0f, FALSE, [&](Object *victim, Real, Object *, ObjectID, const Coord3D *)
	{
		if (CC3SuppressionUpdate *s = CC3SuppressionUpdate::of(victim))
			s->suppress(m_amount, frames);
		else if (RA3SuppressionUpdate *rs = RA3SuppressionUpdate::of(victim))
			rs->suppress(m_amount, frames);
	});
}
