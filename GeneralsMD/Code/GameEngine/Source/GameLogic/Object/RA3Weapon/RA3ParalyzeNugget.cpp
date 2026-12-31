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


// RA3ParalyzeNugget.cpp -- see RA3ParalyzeNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "GameLogic/RA3Weapon/RA3ParalyzeNugget.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"

#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
#include "GameLogic/RA3Mover.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/Weapon.h"

#include <cmath>
#include "WWMath/DetMath.h"	// the logic's transcendental functions
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

using namespace RA3WeaponVictims;

static Int paralyzeType(const std::string &name)
{
	if (name.empty() || stricmp(name.c_str(), "NONE") == 0)
		return -1;
	if (stricmp(name.c_str(), "TEMPORARILY_BUSY") == 0)
		return RA3ParalyzeNugget::kTypeTemporarilyBusy;
	Int bit = DisabledMaskType::getSingleBitFromName(name.c_str());
	if (bit < 0)
	{
		AsciiString full;
		full.format("DISABLED_%s", name.c_str());
		bit = DisabledMaskType::getSingleBitFromName(full.str());
	}
	return bit;
}

void RA3ParalyzeNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	if (spec.radius > 0.0f)
		m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
	if (spec.hasArc)
		m_arc = SageBinaryBinder::iniQuantizeNum(spec.arcDeg);
	m_duration = SageBinaryBinder::msToFramesDuration(spec.durationMs);
	if (spec.ra3Frames1 >= 0)
		m_durationFrames = spec.ra3Frames1;
	m_type = paralyzeType(spec.paralyzeType);
	m_remove = paralyzeType(spec.removeParalyzeType);
	m_onlyAffectOwner = spec.onlyAffectOwner ? TRUE : FALSE;
	if (!spec.targetName.empty())
		m_fx = TheSageFXListStore ? TheSageFXListStore->findFXList(spec.targetName.c_str()) : nullptr;
}

UnsignedInt RA3ParalyzeNugget::duration() const
{
	return m_durationFrames >= 0 && nuggetFramesOn() ? (UnsignedInt)m_durationFrames : m_duration;
}

/** 79C380 (E1): EMP not on what has KindOf RESIST_EMP (walls, bridges, beacons), UNMANNED not on what is it already.
	* CSE_RA3_NUGGET_LAND_OLD=1: any */
Bool RA3ParalyzeNugget::legalAgainst(const Object *, const Object *victim, Int, Bool) const
{
	if (!landsOwn())
		return TRUE;
	if (m_type == DISABLED_EMP)
	{
		static const Int s_resists = RA3GameObjectTemplate::kindOfBit("RESIST_EMP");
		return !RA3GameObjectTemplate::of(victim->getTemplate()).hasKindOfBit(s_resists);
	}
	return m_type != DISABLED_UNMANNED || !victim->isDisabledByType(DISABLED_UNMANNED);
}

/** 716E90 (E1): those inside are told to get out, its toggle is back in its first state, its speed is gone; and it is nobody's (7AE230). It gets no
	* order: what it was told stays, its AI does not run any more. CSE_RA3_UNMANNED_STOP_OLD=1: it is told to stop, and nothing else */
static void leaveUnmanned(Object *victim)
{
	AIUpdateInterface *ai = victim->getAI();
	const char *old = CSE_LOGIC_ENV("CSE_RA3_UNMANNED_STOP_OLD");
	if (!Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1'))
	{
		if (ai != nullptr)
			ai->aiIdle(CMD_FROM_AI);
		return;
	}
	if (ContainModuleInterface *contain = victim->getContain())
		contain->orderAllPassengersToExit(CMD_FROM_AI, FALSE);
	RA3ToggleAbilityUpdate::backToFirst(victim);
	const RA3AIUpdateInterface *its = RA3AIUpdateInterface::of(victim);
	if (RA3Mover *mover = its != nullptr ? its->getRA3Mover() : nullptr)
		mover->ra3GoesAt(0.0f, TheGameLogic->getFrame());
	if (PhysicsBehavior *physics = victim->getPhysics())
		physics->scrubVelocity2D(0.0f);
}

/** 7D78E0, 7CFA60 (E1): within EffectArc in front of the shooter. RemoveParalyzeType ends that one and does nothing else but ParalyzeFX. EMP
	* does nothing to one with RESIST_EMP over 0. Else disabled until DurationSeconds from now, for good without one: that end is written
	* over the one it had, also a later one (7AE860). (Not here, neither in the skirmish data: the
	* parts of a CompositeStructureInfoModule; a body with SHIELDBODY_ENABLED, whose shield takes an EMP, 71E100) */
void RA3ParalyzeNugget::paralyze(const RA3WeaponHitContext &hit, Object *victim) const
{
	if (!ra3InFrontOf(attackerOf(hit), victim, m_arc))
		return;
	if (m_remove == kTypeTemporarilyBusy || m_remove >= 0)
	{
		if (m_remove >= 0)
			victim->clearDisabled((DisabledType)m_remove);
		else if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(victim))
			ai->ra3ClearFreeze();
	}
	else if (m_type == kTypeTemporarilyBusy)	// (Uprising's)
	{
		RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(victim);
		if (ai == nullptr || duration() == 0)
			return;
		ai->ra3StartFreeze(TheGameLogic->getFrame() + duration());
	}
	else if (m_type >= 0)
	{
		Real resists = 0.0f;
		const SageAttributeModifierPool *pool = m_type == DISABLED_EMP ? SageAttributeModifierPool::of(victim) : nullptr;
		if (pool != nullptr && pool->fold(SageAttributeModifierPool::RESIST_EMP, resists) && resists > 0.0f)
			return;
		if (m_type == DISABLED_UNMANNED)
		{
			TheGameLogic->deselectObject(victim, PLAYERMASK_ALL, TRUE);
			leaveUnmanned(victim);
		}
		const UnsignedInt frames = duration();
		if (nuggetLog())
			fprintf(stderr, "[nugget] frame %u paralyse %s %u for %u frames\n", TheGameLogic->getFrame(), victim->getTemplate()->getName().str(),
				(unsigned)victim->getID(), frames);
		if (frames == 0)
			victim->setDisabled((DisabledType)m_type);
		else
			victim->setDisabledUntil((DisabledType)m_type, TheGameLogic->getFrame() + frames);
		if (m_type == DISABLED_UNMANNED)
			RA3ObjectExtension::nobodyDrives(victim);
	}
	else
		return;
	if (m_fx != nullptr)
		SageFXList::doFXObj(m_fx, victim);
}

/// 7DABC0 (E1): the object, and with a Radius the place it is at
void RA3ParalyzeNugget::strikeObject(const RA3WeaponHitContext &hit, Object *victim) const
{
	if (m_onlyAffectOwner)	// (Uprising's)
	{
		executeOnImpact(hit);
		return;
	}
	const Coord3D there = *victim->getPosition();
	paralyze(hit, victim);
	if (m_radius <= 0.0f)
		return;
	RA3WeaponHitContext at = hit;
	at.impactPos = &there;
	strikePlace(at);
}

/// 7DAC20 (E1): all within the radius, always by their extents, that it takes
void RA3ParalyzeNugget::strikePlace(const RA3WeaponHitContext &hit) const
{
	if (m_onlyAffectOwner)
	{
		executeOnImpact(hit);
		return;
	}
	const Int EXTENTS_3D = 4;
	if (hit.impactPos != nullptr)
		for (Object *o : ra3AllWithin(*hit.impactPos, ra3BlastRadius(hit, m_radius), EXTENTS_3D))
			if (takes(hit, o))
				paralyze(hit, o);
}

void RA3ParalyzeNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	auto applyTo = [&](Object *victim)
	{
		if (!victim || victim->isEffectivelyDead())
			return;
		if (m_remove == kTypeTemporarilyBusy)
		{
			if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(victim))
				ai->ra3ClearFreeze();
		}
		else if (m_remove >= 0 && victim->isDisabledByType((DisabledType)m_remove))
			victim->clearDisabled((DisabledType)m_remove);
		if (m_type == kTypeTemporarilyBusy)
		{
			const char *compatOld = CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD");
			const char *busyOld = CSE_LOGIC_ENV("CSE_RAU_PARALYZE_BUSY_OLD");
			if (!(compatOld && compatOld[0] == '1') && !(busyOld && busyOld[0] == '1') && duration() > 0)
			{
				const UnsignedInt until = TheGameLogic->getFrame() + duration();
				if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(victim))
					ai->ra3StartFreeze(until);
				if (m_fx)
					SageFXList::doFXObj(m_fx, victim);
			}
			return;
		}
		if (m_type == DISABLED_UNMANNED && m_duration == 0)
		{
			// (R5.9) the pilot sniped (Natasha's pilot snipe): for good, the vehicle empty and neutral, as the
			// engine's sniped vehicles
			if (!victim->isDisabledByType(DISABLED_UNMANNED))
			{
				victim->setDisabled(DISABLED_UNMANNED);
				TheGameLogic->deselectObject(victim, PLAYERMASK_ALL, TRUE);
				if (victim->getAI())
					victim->getAI()->aiIdle(CMD_FROM_AI);
				victim->setTeam(ThePlayerList->getNeutralPlayer()->getDefaultTeam());
			}
			if (m_fx)
				SageFXList::doFXObj(m_fx, victim);
			return;
		}
		if (m_type < 0 || m_duration == 0)
			return;
		// CustomSageEngine (rules 4, E92 11-30, AM-12; R42B-22: 7CFA60, E1) an EMP does nothing (no disable, no FX) to one whose
		// RESIST_EMP fold is over 0 (the Nanoswarm Hive's 100 %). CSE_RA3_ATTRMOD_RESIST_EMP_OLD=1: disabled, as before
		if (m_type == DISABLED_EMP && SageAttributeModifierPool::resistEmpOn())
			if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(victim))
			{
				Real fold = 0.0f;
				if (pool->fold(SageAttributeModifierPool::RESIST_EMP, fold) && fold > 0.0f)
					return;
			}
		// CustomSageEngine (rules 4, E204 12-08, 8f-1: NUGGET_FRAMES; NUG-2, 7CFA60 E1) trunc(15 x DurationSeconds) frames (ra3Duration)
		const UnsignedInt until = TheGameLogic->getFrame() + duration();
		if (nuggetLog())
			fprintf(stderr, "[nugget] frame %u paralyse %s %u for %u frames\n", TheGameLogic->getFrame(), victim->getTemplate()->getName().str(),
					(unsigned)victim->getID(), duration());
		if (victim->getDisabledUntil((DisabledType)m_type) < until)
			victim->setDisabledUntil((DisabledType)m_type, until);
		if (m_fx)
			SageFXList::doFXObj(m_fx, victim);
	};
	if (m_onlyAffectOwner)
	{
		const char *compatOld = CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD");
		const char *grinderOld = CSE_LOGIC_ENV("CSE_RAU_GRINDER_COLLIDE_OLD");
		if (!(compatOld && compatOld[0] == '1') && !(grinderOld && grinderOld[0] == '1'))
		{
			Bool triggered = FALSE;
			forEachVictim(hit, m_radius, m_specialObjectFilter, m_arc, FALSE,
			              [&](Object *victim, Real, Object *, ObjectID, const Coord3D *)
			{
				if (!victim->isEffectivelyDead())
					triggered = TRUE;
			});
			if (triggered)
				applyTo(TheGameLogic->findObjectByID(hit.sourceID));
		}
		return;
	}
	forEachVictim(hit, m_radius, m_specialObjectFilter, m_arc, FALSE,
	              [&](Object *victim, Real, Object *, ObjectID, const Coord3D *)
	{
		applyTo(victim);
	});
}
