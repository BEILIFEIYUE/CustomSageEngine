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


// RA3SpecialPowerNugget.cpp -- see RA3SpecialPowerNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "GameLogic/RA3Weapon/RA3SpecialPowerNugget.h"

#include "Common/GlobalData.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/Weapon.h"

#include <cmath>
#include "WWMath/DetMath.h"	// the logic's transcendental functions
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

using namespace RA3WeaponVictims;

void RA3SpecialPowerNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	m_powerName.set(spec.targetName.c_str());
	if (!spec.filter.empty())
		m_powerFilter.parseString(spec.filter.c_str());
	m_nuggetPower = spec.ra3NuggetPower ? TRUE : FALSE;
}

void RA3SpecialPowerNugget::look() const
{
	if (m_looked)
		return;
	if (m_nuggetPower || (TheGlobalData && TheGlobalData->m_ra3Only))
		m_ra3Power = TheRA3SpecialPowerStore ? TheRA3SpecialPowerStore->findSpecialPowerTemplate(m_powerName) : nullptr;
	else
		m_power = TheSpecialPowerStore ? TheSpecialPowerStore->findSpecialPowerTemplate(m_powerName) : nullptr;
	m_looked = TRUE;
}

/// 79C690, 7DB120 (E1): the shooter has the power, it is charged (its slot 3), and 7D9C50 (an object) or 7DBD50 / 7DBCE0 (a place) lets it be used there
Bool RA3SpecialPowerNugget::powerAllows(const Object *shooter, const Object *victim, const Coord3D *place) const
{
	look();
	if (m_ra3Power == nullptr)		// (79C690, 7DB120: no power, no)
		return FALSE;
	const RA3SpecialPowerModule *power = RA3ObjectExtension::specialPowerModule(shooter, m_ra3Power);
	if (power == nullptr || power->getPercentReady() < 1.0f)
		return FALSE;
	Real way = INVALID_ANGLE;
	if (place != nullptr && m_ra3Power->getRA3TargetType() == RA3_SPTARGET_LOCATION_AND_ANGLE)
		way = DETMATH_atan2f(place->y - shooter->getPosition()->y, place->x - shooter->getPosition()->x);
	return RA3SpecialPowerModule::ra3TargetValid(shooter, m_ra3Power, place, victim, nullptr, FALSE, way);
}

static Bool asksPower()
{
	return RA3WeaponEffectNugget::landsOwn() && !Sage::isUprisingData() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_POWER_NUGGET_ASKS_OLD"));
}

Bool RA3SpecialPowerNugget::legalAgainst(const Object *source, const Object *victim, Int, Bool) const
{
	return !asksPower() || source == nullptr || powerAllows(source, victim, nullptr);
}

Bool RA3SpecialPowerNugget::takesPlace(const RA3WeaponHitContext &hit) const
{
	if (!RA3WeaponEffectNugget::takesPlace(hit))
		return FALSE;
	const Object *shooter = attackerOf(hit);
	return !asksPower() || (shooter != nullptr && hit.impactPos != nullptr && powerAllows(shooter, nullptr, hit.impactPos));
}

void RA3SpecialPowerNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	look();
	// CustomSageEngine (rules 4, E204 12-08, the damage leftovers 8f-1: POWER_NUGGET; NUG-6 / R44C-12 / R45C-12 / R46B-17: 726AB0 / 726AF0 ->
	// 7176C0(shooter, power, 0x400, ...), E1 + E2) a Red Alert 3 SpecialPowerNugget of the shooter's own power (RA3NuggetPower: the
	// Guardian's target painter, the Hydrofoil's scrambler, the Burst Drone's attach dummy): the shooter's module for it used at what it
	// hits (an object, else the place), its charge not asked (7176C0 asks the disabled types and the conditions, 83FA00: the module's
	// own checks); with no update module it triggers at once (76B600: SelfAttributeModifier, IdleWhenStartingPower, the recharge).
	// Option 0x400: no reader (R46B-17), not modelled. CSE_RA3_POWER_NUGGET_OLD=1 or not rules 4: nothing, as before
	// (726AB0, 726AF0, E1: one way for all of them) and those the import does not mark: Natasha's bombing run, the disguises; their charge is asked.
	// CSE_RA3_HINT_POWER_OLD=1: these do nothing
	const char *hintOld = CSE_LOGIC_ENV("CSE_RA3_HINT_POWER_OLD");
	const Bool hinted = !m_nuggetPower && m_ra3Power != nullptr && Sage::isRedAlert3Family() && !(hintOld != nullptr && hintOld[0] == '1');
	if (m_nuggetPower || hinted)
	{
		if (!m_ra3Power || (m_nuggetPower && !powerNuggetOn()))
			return;
		Object *shooter = TheGameLogic->findObjectByID(hit.sourceID);
		Object *at = hit.primaryVictimID != INVALID_ID ? TheGameLogic->findObjectByID(hit.primaryVictimID) : nullptr;
		if (!shooter || shooter->isEffectivelyDead())
			return;
		if (at && (at->isEffectivelyDead() || (m_powerFilter.isSet() && !m_powerFilter.matches(at, shooter))))
			return;
		RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(shooter, m_ra3Power);
		if (nuggetLog())
			fprintf(stderr, "[nugget] frame %u power %s of %s %u at %s: %s\n", TheGameLogic->getFrame(), m_powerName.str(),
					shooter->getTemplate()->getName().str(), (unsigned)shooter->getID(), at ? at->getTemplate()->getName().str() : "a place",
					spm ? "its module used" : "no module");
		if (!spm)
			return;
		// (Command & Conquer 3: 5EE0C2 / 5DFC74 ask first, 49B09E -> 619A96 -> 5E757E: ready)
		if ((hinted || Sage::structuredGame(Sage::currentGame())) && !spm->isReady())
			return;
		// (726AB0, 726AF0 -> 7176C0 with 83FA00, E1: that asks the charge as well)
		if (RA3SpecialPowerModule::ra3FireOn())
		{
			if (at || hit.impactPos)
				RA3SpecialPowerModule::order(shooter, m_ra3Power, at, hit.impactPos, INVALID_ANGLE, 0);	// (0x400 there: 73F6E0 -> 71B6C0)
			return;
		}
		if (at)
			spm->doSpecialPowerAtObject(at, 0);
		else if (hit.impactPos)
			spm->doSpecialPowerAtLocation(hit.impactPos, INVALID_ANGLE, 0);
		return;
	}
	Object *source = TheGameLogic->findObjectByID(hit.sourceID);
	Object *victim = hit.primaryVictimID != INVALID_ID ? TheGameLogic->findObjectByID(hit.primaryVictimID) : nullptr;
	if (!m_power || !source || !victim || source->isEffectivelyDead() || victim->isEffectivelyDead())
		return;
	if (m_powerFilter.isSet() && !m_powerFilter.matches(victim, source))
		return;
	SpecialPowerModuleInterface *spm = source->getSpecialPowerModule(m_power);
	if (!spm || !spm->isReady())
		return;
	source->doSpecialPowerAtObject(m_power, victim, 0);
}
