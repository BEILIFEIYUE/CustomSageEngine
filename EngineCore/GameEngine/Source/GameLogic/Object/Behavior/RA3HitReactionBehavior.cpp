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

#include "PreRTS.h"
#include "Common/LogicSwitch.h"

#include "GameLogic/Module/RA3HitReactionBehavior.h"
#include "Common/GlobalData.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Orders.h"
#include "WWMath/DetMath.h"
#include <cstdio>
#include <cstdlib>

static RA3HitReactionBehavior *findHitReactionModule(const Object *obj)
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3HitReactionBehavior");
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			return static_cast<RA3HitReactionBehavior *>(*m);
	return nullptr;
}

static Bool ra3HitWakeOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_HITREACT_WAKE_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// when it is over: in its last frame, with the updates of phase 2 (703F20; C21DC8's +4: 880710, E2), after every AI's, phase 0, has shot: those find
/// it reacting still. CSE_RA3_HITREACT_PHASE_OLD=1: a frame later
static UnsignedInt ra3HitDue(UnsignedInt until)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_HITREACT_PHASE_OLD");
	return until != 0 && ra3HitWakeOn() && old != nullptr && old[0] == '1' ? until + 1 : until;
}

static Bool ra3HitLog()
{
	static const Bool on = getenv("CSE_RA3_HIT_LOG") && getenv("CSE_RA3_HIT_LOG")[0] == '1';
	return on;
}

void RA3HitReactionBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "RA3HitLightFrames", INI::parseInt, nullptr, offsetof(RA3HitReactionBehaviorModuleData, m_lightFrames) },
		{ "RA3HitMediumFrames", INI::parseInt, nullptr, offsetof(RA3HitReactionBehaviorModuleData, m_mediumFrames) },
		{ "RA3HitHeavyFrames", INI::parseInt, nullptr, offsetof(RA3HitReactionBehaviorModuleData, m_heavyFrames) },
		{ "RA3HitLightThreshold", INI::parseReal, nullptr, offsetof(RA3HitReactionBehaviorModuleData, m_lightThreshold) },
		{ "RA3HitMediumThreshold", INI::parseReal, nullptr, offsetof(RA3HitReactionBehaviorModuleData, m_mediumThreshold) },
		{ "RA3HitHeavyThreshold", INI::parseReal, nullptr, offsetof(RA3HitReactionBehaviorModuleData, m_heavyThreshold) },
		{ "RA3HitDeathTypes", INI::parseDeathTypeFlags, nullptr, offsetof(RA3HitReactionBehaviorModuleData, m_deathTypes) },
		{ "RA3HitRequired", INI::parseAsciiStringVector, nullptr, offsetof(RA3HitReactionBehaviorModuleData, m_requiredStatus) },
		{ "RA3HitForbidden", INI::parseAsciiStringVector, nullptr, offsetof(RA3HitReactionBehaviorModuleData, m_forbiddenStatus) },
		{ "RA3HitRotate", INI::parseBool, nullptr, offsetof(RA3HitReactionBehaviorModuleData, m_rotateToSource) },
		{ "RA3HitIgnoreIdle", INI::parseBool, nullptr, offsetof(RA3HitReactionBehaviorModuleData, m_ignoreIdleCheck) },
		{ "RA3HitGoIdle", INI::parseBool, nullptr, offsetof(RA3HitReactionBehaviorModuleData, m_goIdleWhenDamaged) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3HitReactionBehavior::RA3HitReactionBehavior( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

RA3HitReactionBehavior::~RA3HitReactionBehavior() {}

Bool RA3HitReactionBehavior::ra3HitReactionOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_HIT_REACTION_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

UnsignedInt RA3HitReactionBehavior::ra3HitUntil(const Object *obj)
{
	const RA3HitReactionBehavior *mod = findHitReactionModule(obj);
	return mod ? mod->m_hitUntil : 0;
}

Bool RA3HitReactionBehavior::ra3HitKeepsTurn(Object *obj)
{
	RA3HitReactionBehavior *mod = findHitReactionModule(obj);
	if (mod == nullptr || !mod->m_hitKeepTurn)
		return FALSE;
	mod->m_hitKeepTurn = FALSE;
	AIUpdateInterface *ai = obj->getAI();
	return ai != nullptr && ai->isLocomotorGoalAngle() && ra3HitReactionOn();
}

Bool RA3HitReactionBehavior::ra3HitTurnPending(const Object *obj)
{
	const RA3HitReactionBehavior *mod = findHitReactionModule(obj);
	return mod != nullptr && mod->m_hitKeepTurn && ra3HitReactionOn();
}

/// 72C4F0 / 703EC0: HIT_REACTION with HIT_LEVEL_1..3 while it reacts; 0: none of them
static void showHitLevel(Object *obj, Int level)
{
	if (!RA3WeaponStatuses::setsReactionStates())
		return;
	ModelConditionFlags clear, set;
	clear.set(MODELCONDITION_HIT_REACTION);
	clear.set(MODELCONDITION_HIT_LEVEL_1);
	clear.set(MODELCONDITION_HIT_LEVEL_2);
	clear.set(MODELCONDITION_HIT_LEVEL_3);
	if (level > 0)
	{
		set.set(MODELCONDITION_HIT_REACTION);
		set.set(MODELCONDITION_HIT_LEVEL_1 + level - 1);
	}
	obj->clearAndSetModelConditionFlags(clear, set);
}

void RA3HitReactionBehavior::ra3HitReaction(Object *obj, const DamageInfo *damageInfo)
{
	RA3HitReactionBehavior *mod = findHitReactionModule(obj);
	if (mod == nullptr || damageInfo == nullptr || !ra3HitReactionOn())
		return;
	const RA3HitReactionBehaviorModuleData *d = mod->getRA3HitReactionBehaviorModuleData();
	for (const AsciiString &st : d->m_forbiddenStatus)
		if (RA3WeaponStatuses::isOn(obj, st.str()))
			return;
	if (!d->m_requiredStatus.empty())
	{
		Bool any = FALSE;
		for (const AsciiString &st : d->m_requiredStatus)
			if (RA3WeaponStatuses::isOn(obj, st.str()))
				any = TRUE;
		if (!any)
			return;
	}
	if (d->m_deathTypes != 0xffffffffu)
	{
		const Int dt = (Int)damageInfo->in.m_deathType;
		if (dt < 1 || dt > 32 || (d->m_deathTypes & (1u << (dt - 1))) == 0)
			return;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	if (!(now > mod->m_hitUntil))
		return;
	showHitLevel(obj, 0);
	const Real amount = damageInfo->in.m_amount;
	Int level = 0;
	Int frames = 0;
	if (!(amount < d->m_heavyThreshold))
	{
		level = 3;
		frames = d->m_heavyFrames;
	}
	else if (!(amount < d->m_mediumThreshold))
	{
		level = 2;
		frames = d->m_mediumFrames;
	}
	else if (!(amount < d->m_lightThreshold))
	{
		level = 1;
		frames = d->m_lightFrames;
	}
	else
		return;
	if (frames == 0)
		return;
	showHitLevel(obj, level);
	mod->m_hitUntil = now + (UnsignedInt)frames;
	AIUpdateInterface *ai = obj->getAI();
	Bool turned = FALSE;
	Real angle = 0.0f;
	if (ai != nullptr)
	{
		if (d->m_goIdleWhenDamaged)
		{
			const RA3Orders::AsCommand asCommand;	// (72C4F0 -> 787500)
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
		}
		if (d->m_rotateToSource && damageInfo->in.m_sourceID != INVALID_ID &&
			(d->m_ignoreIdleCheck || obj->isEffectivelyDead() || ai->isIdle()))
		{
			if (const Object *src = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID))
			{
				const Real dy = src->getPosition()->y - obj->getPosition()->y;
				const Real dx = src->getPosition()->x - obj->getPosition()->x;
				angle = (Real)DETMATH_atan2(dy, dx);
				ai->setLocomotorGoalOrientation(angle);
				turned = TRUE;
				mod->m_hitKeepTurn = TRUE;
			}
		}
	}
	UnsignedInt due = ra3HitDue(mod->m_hitUntil);
	if (due <= now)
		due = now + 1;
	if (now + (UnsignedInt)mod->getWakeFrame() > due)
		TheGameLogic->friend_awakenUpdateModule(obj, mod, due);
	if (ra3HitLog())
		fprintf(stderr, "[ra3hit] frame %u %s %u: amount %.2f death %d level %d until %u%s%s angle %.4f\n", now,
			obj->getTemplate()->getName().str(), (unsigned)obj->getID(), amount, (int)damageInfo->in.m_deathType, (int)level,
			mod->m_hitUntil, d->m_goIdleWhenDamaged ? " idle" : "", turned ? " turned" : "", angle);
}

UpdateSleepTime RA3HitReactionBehavior::update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_hitUntil != 0 && ra3HitDue(m_hitUntil) <= now)
	{
		m_hitUntil = 0;
		showHitLevel(getObject(), 0);
	}
	if (m_hitUntil == 0)
		return UPDATE_SLEEP_FOREVER;
	const UnsignedInt due = ra3HitDue(m_hitUntil);
	return due > now ? UPDATE_SLEEP(due - now) : UPDATE_SLEEP_NONE;
}

void RA3HitReactionBehavior::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

void RA3HitReactionBehavior::xfer( Xfer *xfer )
{
	XferVersion v = 1;
	xfer->xferVersion( &v, 1 );
	UpdateModule::xfer( xfer );
	xfer->xferUnsignedInt( &m_hitUntil );
	xfer->xferBool( &m_hitKeepTurn );
}

void RA3HitReactionBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
