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
#include "Common/OpenCNCRules.h"
#include "GameLogic/RA3Weapon/RA3ParalyzeNugget.h"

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
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Object.h"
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
			const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
			const char *busyOld = GGC_LOGIC_ENV("GGC_RAU_PARALYZE_BUSY_OLD");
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
		// OpenCNC (rules 4, E92 11-30, AM-12; R42B-22: 7CFA60, E1) an EMP does nothing (no disable, no FX) to one whose
		// RESIST_EMP fold is over 0 (the Nanoswarm Hive's 100 %). GGC_RA3_ATTRMOD_RESIST_EMP_OLD=1: disabled, as before
		if (m_type == DISABLED_EMP && SageAttributeModifierPool::resistEmpOn())
			if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(victim))
			{
				Real fold = 0.0f;
				if (pool->fold(SageAttributeModifierPool::RESIST_EMP, fold) && fold > 0.0f)
					return;
			}
		// OpenCNC (rules 4, E204 12-08, 8f-1: NUGGET_FRAMES; NUG-2, 7CFA60 E1) trunc(15 x DurationSeconds) frames (ra3Duration)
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
		const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
		const char *grinderOld = GGC_LOGIC_ENV("GGC_RAU_GRINDER_COLLIDE_OLD");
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
