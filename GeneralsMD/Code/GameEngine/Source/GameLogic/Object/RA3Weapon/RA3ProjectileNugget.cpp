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


// RA3ProjectileNugget.cpp -- see RA3ProjectileNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "GameLogic/RA3Weapon/RA3ProjectileNugget.h"
#include "GameLogic/RA3ConquerMetrics.h"

#include "Common/GlobalData.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"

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

void RA3ProjectileNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	m_weaponName.set(spec.targetName.c_str());
}

const RA3WeaponTemplate *RA3ProjectileNugget::warhead() const
{
	if (!m_weapon && TheWeaponStore)
		m_weapon = TheRA3WeaponStore->findRA3WeaponTemplate(m_weaponName);
	return m_weapon;
}

/// 7147E0 -> 7141F0 (E1): the widest of its warhead's, each by the same owner
Real RA3ProjectileNugget::reachAround(const RA3WeaponTemplate &weapon, const Object *owner) const
{
	Real widest = 0.0f;
	if (const RA3WeaponTemplate *carried = warhead())
		for (const RA3WeaponEffectNugget *effect : carried->getNuggets())
			widest = std::max(widest, effect->reachAround(*carried, widthByOwner() ? owner : nullptr));
	return widest;
}

/// (714810) its warhead's
Real RA3ProjectileNugget::estimateOnTemplate(const RA3ArmorTemplate *armor, const ThingTemplate *victim) const
{
	const RA3WeaponTemplate *const carried = m_weaponName.isNotEmpty() ? warhead() : nullptr;
	return carried ? RA3ConquerMetrics::shotDamage(carried, armor, victim) : 0.0f;
}

/// (0x79C3D0) its warhead's AntiMask and ForbiddenAntiMask take it (but for a weapon a black hole armor draws), and its warhead can target it.
/// (A ProjectileSelf weapon's warhead is asked nothing: all of the data's take whoever the weapon itself does)
Bool RA3ProjectileNugget::legalAgainst(const Object *source, const Object *victim, Int depth, Bool isForced) const
{
	const RA3WeaponTemplate *const m_warhead = m_weaponName.isNotEmpty() ? warhead() : nullptr;
	// its warhead's classes, and what the warhead can target
	if (!m_warhead)
		return TRUE;
	if (!RA3DrawnShot::Asks::now() && !RA3WeaponSet::antiMaskTakes(m_warhead->getAntiMask(), victim, m_warhead->getForbiddenAntiMask()))
		return FALSE;
	// (79C3D0, 713950, E1) whom its warhead affects. CSE_RA3_WARHEAD_AFFECTS_OLD=1: not asked
	const char *old = CSE_LOGIC_ENV("CSE_RA3_WARHEAD_AFFECTS_OLD");
	if (landsOwn() && !(old != nullptr && old[0] == '1') && source != nullptr && victim != nullptr && !weaponTakes(*m_warhead, source, victim, isForced))
		return FALSE;
	return depth >= MAX_WARHEAD_DEPTH || !m_warhead->hasRA3Nuggets() || m_warhead->ra3NuggetsAllow(victim, source, depth + 1, isForced);
}

/// 714850 (E1): its warhead's, added up; it asks nothing of its own of the victim
Real RA3ProjectileNugget::estimate(const RA3WeaponHitContext &hit, const Object *victim) const
{
	const RA3WeaponTemplate *its = m_weaponName.isNotEmpty() && hit.warheadDepth < MAX_WARHEAD_DEPTH ? warhead() : nullptr;
	return its != nullptr ? its->ra3EstimateNuggets(TheGameLogic->findObjectByID(hit.sourceID), victim, *hit.bonus) : 0.0f;
}

void RA3ProjectileNugget::expect(const RA3WeaponHitContext &hit, const Object *victim, ObjectID shot) const
{
	if (const RA3WeaponTemplate *its = m_weaponName.isNotEmpty() && hit.warheadDepth < MAX_WARHEAD_DEPTH ? warhead() : nullptr)
		its->ra3ExpectNuggets(hit, victim, shot);
}

RA3ProjectileNugget::Say RA3ProjectileNugget::sayAbout(const Object *victim, const Object *source, Int depth) const
{
	if (byFilter(m_specialObjectFilter, victim, source) == SAY_REFUSES)
		return SAY_REFUSES;
	if (!m_weapon && TheWeaponStore)
		m_weapon = TheRA3WeaponStore->findRA3WeaponTemplate(m_weaponName);
	return m_weapon && m_weapon->ra3EffectsRefuse(victim, source, depth + 1) ? SAY_REFUSES : SAY_ACCEPTS;
}

void RA3ProjectileNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	if (!m_weapon && TheWeaponStore)
		m_weapon = TheRA3WeaponStore->findRA3WeaponTemplate(m_weaponName);
	if (!m_weapon || hit.warheadDepth >= MAX_WARHEAD_DEPTH)
		return;
	if (m_specialObjectFilter.isSet() && hit.primaryVictimID != INVALID_ID)
	{
		const Object *victim = TheGameLogic->findObjectByID(hit.primaryVictimID);
		if (!victim || !m_specialObjectFilter.matches(victim, TheGameLogic->findObjectByID(hit.sourceID)))
			return;
	}
	RA3WeaponHitContext inner = hit;
	inner.weapon = m_weapon;
	inner.firedWeapon = hit.fired();
	inner.warheadDepth = hit.warheadDepth + 1;
	inner.isProjectileDetonation = TRUE;   // the warhead lands where the shot did
	inner.victimWord = nullptr;		// (a request of its own)
	// (R11.2 (8)) at a projectile's end, the weapon it carries: its warhead on the target it was fired at
	// (HitStoredTarget), or where the projectile is (RA3ProjectileEnd)
	const Bool hitStoredOld = (CSE_LOGIC_ENV("CSE_RA3_HITSTORED_OLD") && CSE_LOGIC_ENV("CSE_RA3_HITSTORED_OLD")[0] == '1');
	const RA3ProjectileEnd *end = hit.warheadDepth == 0 ? RA3ProjectileEnd::current() : nullptr;
	if (end && !hitStoredOld  && TheGlobalData->m_ra3Only)
	{
		Object *stored = end->m_storedTarget != INVALID_ID ? TheGameLogic->findObjectByID(end->m_storedTarget) : nullptr;
		// (7B0420, E1) dead or not, as long as it is there. CSE_RA3_HITSTORED_DEAD_OLD=1: a dead one is none
		const char *deadOld = CSE_LOGIC_ENV("CSE_RA3_HITSTORED_DEAD_OLD");
		const Bool deadToo = landsOwn() && !(deadOld != nullptr && deadOld[0] == '1');
		if (stored && !deadToo && stored->isEffectivelyDead())
			stored = nullptr;
		const RA3ObjectFilter *storedFilter = m_weapon->getRA3HitStoredFilter();
		if (stored && m_weapon->isRA3HitStoredTarget() &&
		    (!storedFilter || !storedFilter->isSet() || storedFilter->matches(stored, TheGameLogic->findObjectByID(hit.sourceID))))
		{
			inner.primaryVictimID = stored->getID();
			inner.impactPos = stored->getPosition();
		}
		// CustomSageEngine (rules 4, E269 12-16, the fifth cycle's no. 5: BRIDGE_PART_VICTIM; R52A-1 / -2, r52_result_A 1: 7ABC50 / 7B0420 write
		// the projectile's victim into the request's +0x1C when it passes 7192F0 (a bridge's part), 75A5D0 then moves the request
		// to the victim's place and 7BE800 hits it with no distance or shape test, E2; E251-D9: ours blasted where the shell was
		// with a radius of 1 and reached no part) the stored target a bridge's part of a shot counted direct (m_direct: fired at
		// it; scattered or missed too, Weapon.cpp): the warhead on it, at its place. CSE_RA3_BRIDGE_PART_VICTIM_OLD=1: where the
		// projectile is, as before
		else if (stored && end->m_direct && RA3ProjectileEnd::ra3BridgePartDirect(stored))
		{
			inner.primaryVictimID = stored->getID();
			inner.impactPos = stored->getPosition();
		}
		else if (end->m_at)
		{
			inner.primaryVictimID = INVALID_ID;
			inner.impactPos = end->m_at;
		}
		static const bool logEffects = getenv("CSE_RA3_EFFECTS") && getenv("CSE_RA3_EFFECTS")[0] == '1';
		if (logEffects)
			fprintf(stderr, "[ra3effects] frame %u warhead %s at a projectile's end: %s\n", TheGameLogic->getFrame(),
			        m_weapon->getName().str(), inner.primaryVictimID != INVALID_ID ? "on its stored target" : "where it is");
	}
	m_weapon->applyNuggets(inner);
}
