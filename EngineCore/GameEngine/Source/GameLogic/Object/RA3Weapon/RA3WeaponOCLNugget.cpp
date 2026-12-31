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


// RA3WeaponOCLNugget.cpp -- see RA3WeaponOCLNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "GameLogic/RA3Weapon/RA3WeaponOCLNugget.h"

#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3FireWeaponUpdate.h"
#include "GameLogic/Module/RA3FireWeaponWhenDeadBehavior.h"
#include "GameLogic/RA3OCL/RA3CreateObjectNugget.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/Module/RA3WeaponScatterEffectUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"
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

void RA3WeaponOCLNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	m_oclName.set(spec.targetName.c_str());
	m_atTarget = spec.atTarget ? TRUE : FALSE;
	m_attackVictim = spec.attackVictim ? TRUE : FALSE;
	m_returnToSource = spec.returnToSource ? TRUE : FALSE;
	m_primaryIsVictim = spec.primaryIsVictim ? TRUE : FALSE;
	m_attachToPrimary = spec.attachToPrimary ? TRUE : FALSE;
	m_ownedBySecondary = spec.ownedBySecondary ? TRUE : FALSE;
	m_reflectToSource = spec.reflectToSource ? TRUE : FALSE;
}

void RA3WeaponOCLNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	if (!m_ra3Ocl && !m_ocl)
	{
		if (TheRA3ObjectCreationListStore)
			m_ra3Ocl = TheRA3ObjectCreationListStore->findObjectCreationList(m_oclName.str());
		if (!m_ra3Ocl && TheObjectCreationListStore)
			m_ocl = TheObjectCreationListStore->findObjectCreationList(m_oclName.str());
	}
	// (714930, 714970, E1 + E2) whose shot it is, not the projectile, makes them (attackerOf)
	const Bool own = landsOwn();
	Object *source = TheGameLogic->findObjectByID(hit.sourceID);
	if (own && attackerOf(hit) != nullptr)
		source = TheGameLogic->findObjectByID(attackerOf(hit)->getID());
	if ((!m_ra3Ocl && !m_ocl) || !source)
		return;
	const ObjectID credit = own ? source->getID() : creditOf(source, hit.sourceID);
	Object *victim = hit.primaryVictimID ? TheGameLogic->findObjectByID(hit.primaryVictimID) : nullptr;
	const Bool reflectToSource = m_reflectToSource && victim != nullptr && RA3WeaponStatuses::isOn(victim, "REFLECTING");
	// (R6.7) the victim as the primary object: the objects are made at it, for its player
	Object *primary = (m_primaryIsVictim && !reflectToSource && !(own && victim == nullptr)) ? victim : source;
	if (!primary)
		return;
	Coord3D pos;
	Real angle = primary->getOrientation();
	if (own && !reflectToSource)
	{
		// 7CFBB0 (E1), from the one object to the other: with CREATE_AT_TARGET at the middle of the other's height, turned as it is, else at
		// the one as it is. 7CFE10, at a place: only with CREATE_AT_TARGET there, else at the shooter; not turned
		const Object *other = primary == victim ? source : victim;
		if (victim == nullptr && hit.impactPos == nullptr)
			return;
		if (victim == nullptr)
		{
			pos = m_atTarget ? *hit.impactPos : *source->getPosition();
			angle = INVALID_ANGLE;
		}
		else if (m_atTarget)
		{
			other->getGeometryInfo().getCenterPosition(*other->getPosition(), pos);
			angle = other->getOrientation();
		}
		else
			pos = *primary->getPosition();
	}
	else if (m_primaryIsVictim && !reflectToSource)
		pos = *victim->getPosition();
	else if (!m_atTarget || reflectToSource)
		pos = *source->getPosition();
	else if (victim)
		victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), pos);
	else if (hit.impactPos)
		pos = *hit.impactPos;
	else
		return;
	// (R6.8) where the shot goes, for the nuggets that make things there wherever the list is made (FlingObject: the
	// Proton Collider's beams thrown at its target from the sky)
	Coord3D target = pos;
	if (own && !reflectToSource)
		target = victim == nullptr ? *hit.impactPos : primary == victim ? *source->getPosition() : *victim->getPosition();
	else if (victim)
		victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), target);
	else if (hit.impactPos)
		target = *hit.impactPos;
	const Bool atPlace = victim == nullptr && hit.impactPos != nullptr;
	Object *made = m_ra3Ocl
		? atPlace ? RA3ObjectCreationList::createForShotAt(m_ra3Ocl, primary, pos, target, angle) : RA3ObjectCreationList::create(m_ra3Ocl, primary, &pos, &target, angle)
		: ObjectCreationList::create(m_ocl, primary, &pos, &target, primary->getOrientation());
	if (!made)
		return;
	if (m_ownedBySecondary && primary != source && source->getControllingPlayer())
		made->setTeam(RA3Player::madeTeam(source));
	if (m_attachToPrimary)
		if (RA3AttachUpdate *attach = RA3AttachUpdate::of(made))
			attach->attachTo(primary);
	// (714930, 7C0650, E1: nothing here. A tracker's sink, its +60, is set for a launched projectile alone, 7AF7F0 and 7BB870; whose kill it is follows
	// PASS_EXPERIENCE_TO_PRODUCER, 75D230: RA3ObjectExtension::whoScores.) CSE_RA3_OCL_SINK_OLD=1: whatever is made earns its maker the experience
	if (!Sage::isUprisingData() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_OCL_SINK_OLD")))
		;
	else if (RA3ExperienceTracker *ra3Xp = RA3ObjectExtension::experienceTracker(made))
		ra3Xp->setExperienceSink(credit);
	else if (ExperienceTracker *xp = made->getExperienceTracker())
		xp->setExperienceSink(credit);
	// (R6.6) told to attack the victim (or where the shot went), then to come back (the Aircraft carrier's drones:
	// aircraft, which take the attack at their first update, when their weapons are there)
	if (AIUpdateInterface *ai = made->getAI())
	{
		if (RA3JetAIUpdate *jet = RA3JetAIUpdate::fromAI(ai))
		{
			if (m_returnToSource)
				jet->ra3SetReturnTo(source->getID());
			if (m_attackVictim)
			{
				Coord3D at = pos;
				if (victim)
					at = *victim->getPosition();
				else if (hit.impactPos)
					at = *hit.impactPos;
				const AIUpdateInterface *sourceAI = source->getAI();
				jet->ra3SetAttackAfterCreation(victim ? victim->getID() : INVALID_ID, at,
				                               sourceAI ? sourceAI->getLastCommandSource() : CMD_FROM_AI);
			}
		}
	}
	if (m_atTarget && victim != nullptr && primary != victim && !reflectToSource && RA3CreateObjectNugget::isShotAt(victim))
	{
		RA3FireWeaponUpdate::aimAt(made, victim->getID());
		RA3FireWeaponWhenDeadBehavior::aimAt(made, victim->getID());
	}
	if (RA3WeaponScatterEffectUpdate *scatter = RA3WeaponScatterEffectUpdate::of(made))
		scatter->ra3Made(victim);
}
