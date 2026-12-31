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


// RA3TintObjectsNugget.cpp -- see RA3TintObjectsNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "GameLogic/RA3Weapon/RA3TintObjectsNugget.h"

#include "Common/GlobalData.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"

#include <cmath>
#include "WWMath/DetMath.h"	// the logic's transcendental functions
#include "GameClient/RA3DrawableExtension.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

using namespace RA3WeaponVictims;

void RA3TintObjectsNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
	m_preColorSec = SageBinaryBinder::iniQuantizeNum(spec.preColorSec);
	m_postColorSec = SageBinaryBinder::iniQuantizeNum(spec.postColorSec);
	m_sustainedColorSec = SageBinaryBinder::iniQuantizeNum(spec.sustainedColorSec);
	m_frequency = SageBinaryBinder::iniQuantizeNum(spec.frequency);
	m_amplitude = SageBinaryBinder::iniQuantizeNum(spec.amplitude);
	m_tintColor.red = SageBinaryBinder::iniQuantizeNum(spec.tintR);
	m_tintColor.green = SageBinaryBinder::iniQuantizeNum(spec.tintG);
	m_tintColor.blue = SageBinaryBinder::iniQuantizeNum(spec.tintB);
}

/// 714890, 6DCAE0 (E1): it and all that is in it, whatever the filter says of those; not the dead
void RA3TintObjectsNugget::tint(Object *victim) const
{
	auto one = [this](Object *o)
	{
		if (o != nullptr && !o->isEffectivelyDead() && o->getDrawable() != nullptr)
			RA3DrawableExtension::playCustomTint(o->getDrawable(), &m_tintColor, m_preColorSec, m_postColorSec, m_sustainedColorSec, m_frequency, m_amplitude);
	};
	one(victim);
	const ContainModuleInterface *contain = victim->getContain();
	if (const ContainedItemsList *inside = contain != nullptr ? contain->getContainedItemsList() : nullptr)
		for (Object *rider : *inside)
			one(rider);
}

/// 726B30 (E1): the object alone, whatever the Radius
void RA3TintObjectsNugget::strikeObject(const RA3WeaponHitContext &, Object *victim) const
{
	tint(victim);
}

/// 726B50 (E1): all within the Radius that it takes, but the shooter and what is INERT
void RA3TintObjectsNugget::strikePlace(const RA3WeaponHitContext &hit) const
{
	if (hit.impactPos == nullptr)
		return;
	const Object *shooter = attackerOf(hit);
	for (Object *o : ra3AllWithin(*hit.impactPos, m_radius, m_partitionFilterTestType))
		if (o != shooter && !o->isKindOf(KINDOF_INERT) && takes(hit, o))
			tint(o);
}

void RA3TintObjectsNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	const char *tintOld = CSE_LOGIC_ENV("CSE_RA3_TINTOBJECTS_NUGGET_OLD");
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || (tintOld != nullptr && tintOld[0] == '1'))
		return;
	auto tintOne = [&](Object *v, Object *src)
	{
		if (!v || v->isEffectivelyDead())
			return;
		if (m_specialObjectFilter.isSet() && !m_specialObjectFilter.matches(v, src))
			return;
		if (Drawable *dr = v->getDrawable())
			RA3DrawableExtension::playCustomTint(dr, &m_tintColor, m_preColorSec, m_postColorSec, m_sustainedColorSec, m_frequency, m_amplitude);
		if (const ContainModuleInterface *contain = v->getContain())
		{
			if (const ContainedItemsList *items = contain->getContainedItemsList())
			{
				for (Object *rider : *items)
				{
					if (!rider || rider->isEffectivelyDead())
						continue;
					if (m_specialObjectFilter.isSet() && !m_specialObjectFilter.matches(rider, src))
						continue;
					if (Drawable *rdr = rider->getDrawable())
						RA3DrawableExtension::playCustomTint(rdr, &m_tintColor, m_preColorSec, m_postColorSec, m_sustainedColorSec, m_frequency, m_amplitude);
				}
			}
		}
	};
	forEachVictim(hit, m_radius, m_specialObjectFilter, 360.0f, FALSE, [&](Object *victim, Real, Object *src, ObjectID, const Coord3D *)
	{
		tintOne(victim, src);
	});
}
