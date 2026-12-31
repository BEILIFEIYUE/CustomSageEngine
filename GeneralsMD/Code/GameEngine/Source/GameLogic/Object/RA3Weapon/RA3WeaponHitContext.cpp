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


// RA3WeaponHitContext.cpp -- see RA3WeaponHitContext.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "GameLogic/RA3Weapon/RA3WeaponHitContext.h"

#include "Common/GlobalData.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"

#include <cmath>
#include "WWMath/DetMath.h"	// the logic's transcendental functions
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

// (R11.2 (8)) the projectile going off
const RA3ProjectileEnd *RA3ProjectileEnd::s_current = nullptr;
const RA3WeaponTemplate *RA3DrawnShot::s_weapon = nullptr;
Bool RA3DrawnShot::Asks::s_asks = FALSE;

Bool RA3DrawnShot::isOf( const RA3WeaponTemplate *weapon )
{
	if (weapon == nullptr || weapon != s_weapon)
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_DRAWN_HITS_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

Bool RA3DrawnShot::Asks::now()
{
	if (!s_asks)
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_DRAWN_WARHEAD_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

Bool RA3ProjectileEnd::s_restLost = FALSE;
const WeaponTemplate *RA3DamageWeaponScope::s_current = nullptr;
const WeaponTemplate *RA3DamageWeaponScope::s_fired = nullptr;
const DamageInfo *RA3DamageWeaponScope::s_of = nullptr;

// CustomSageEngine (rules 4, E269 12-16, the fifth cycle's no. 5: BRIDGE_PART_VICTIM): see the header
Bool RA3ProjectileEnd::ra3BridgePartDirect( const Object *victim )
{
	if (victim == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_BRIDGE_PART_VICTIM_OLD");
	if (old != nullptr && old[0] == '1')
		return FALSE;
	return victim->isKindOf(KINDOF_BRIDGE) || victim->isKindOf(KINDOF_BRIDGE_SEGMENT) || victim->isKindOf(KINDOF_BRIDGE_ENDCAP)
		|| victim->isKindOf(KINDOF_BRIDGE_GATEHOUSE);
}

/// (prints only)
Bool RA3ProjectileEnd::logOn()
{
	static const Bool on = getenv("CSE_RA3_EFFECTS") != nullptr && getenv("CSE_RA3_EFFECTS")[0] == '2';
	return on;
}

void RA3ProjectileEnd::log( const Object *projectile, const char *why, const Object *other )
{
	if (!logOn() || projectile == nullptr)
		return;
	auto line = [](const char *head, const Object *obj, const char *tail)
	{
		const Coord3D &at = *obj->getPosition();
		fprintf(stderr, "[ra3projectile] %s%s %u%s at %.1f %.1f %.1f\n", head, obj->getTemplate()->getName().str(), (unsigned)obj->getID(), tail, at.x, at.y, at.z);
	};
	AsciiString head, tail;
	head.format("frame %u ", TheGameLogic->getFrame());
	tail.format(" goes off (%s%s%s)", why, other != nullptr ? ": " : "", other != nullptr ? other->getTemplate()->getName().str() : "");
	line(head.str(), projectile, tail.str());
	if (other != nullptr)
		line("  ", other, "");
}

// CustomSageEngine (rules 4, E269 12-16, the fifth cycle's no. 5: SHOCK_TARGET_GATE): see the header
ObjectID RA3StraightShot::s_target = INVALID_ID;
Bool RA3StraightShot::gateOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHOCK_TARGET_GATE_OLD");
	return !(old != nullptr && old[0] == '1');
}
