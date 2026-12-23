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


// RA3DOTNugget.cpp -- see RA3DOTNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/OpenCNCRules.h"
#include "GameLogic/RA3Weapon/RA3DOTNugget.h"

#include "Common/GlobalData.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3DOTManager.h"
#include "GameLogic/Weapon.h"

#include <cmath>
#include "WWMath/DetMath.h"	// the logic's transcendental functions
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

using namespace RA3WeaponVictims;

void RA3DOTNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	RA3DamageNugget::bind(spec);
	m_interval = SageBinaryBinder::msToFramesDuration(spec.intervalMs);
	if (spec.ra3Frames1 >= 0)
		m_intervalFrames = spec.ra3Frames1;
	if (spec.hasDuration)
		m_duration = SageBinaryBinder::msToFramesDuration(spec.durationMs);
	if (spec.ra3Frames2 >= 0)
		m_durationFrames = spec.ra3Frames2;
	m_removeIfHealed = spec.removeIfHealed ? TRUE : FALSE;
}

void RA3DOTNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	forEachVictim(hit, m_radius, m_specialObjectFilter, 360.0f, FALSE, [&](Object *victim, Real, Object *, ObjectID creditID, const Coord3D *)
	{
		// OpenCNC (rules 4, E204 12-08, 8f-1: NUGGET_FRAMES; R44C-16, 7ADAAF / 7ADB0F E2) its frames truncated (0.1 s: 1, before 2)
		const Bool r4 = nuggetFramesOn();
		const UnsignedInt interval = r4 && m_intervalFrames > 0 ? (UnsignedInt)m_intervalFrames : m_interval;
		const UnsignedInt duration = r4 && m_durationFrames >= 0 ? (UnsignedInt)m_durationFrames : m_duration;
		if (nuggetLog())
			fprintf(stderr, "[nugget] frame %u DOT on %s %u: every %u frames for %u\n", TheGameLogic->getFrame(),
					victim->getTemplate()->getName().str(), (unsigned)victim->getID(), interval, duration);
		RA3DOTManager::addDamageOverTime(victim, m_amount, interval, duration, creditID, (Int)m_damageType, (Int)m_deathType, m_removeIfHealed);
	});
}
