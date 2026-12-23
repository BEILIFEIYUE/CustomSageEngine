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
#include "Common/OpenCNCRules.h"
#include "GameLogic/RA3Weapon/RA3DamageContainedNugget.h"

#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"

#include <cmath>
#include "WWMath/DetMath.h"	// the logic's transcendental functions
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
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

/// (0x79C070)
Bool RA3DamageContainedNugget::legalAgainst(const Object *source, const Object *victim, Int, Bool) const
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

void RA3DamageContainedNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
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
