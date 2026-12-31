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
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include "GameLogic/Module/RA3AttackAssistResponseBehavior.h"
#include "Common/RA3Player.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include "GameLogic/RA3Orders.h"
#include <cstdio>
#include <cstdlib>
#include "Common/SageGame.h"

static Bool ra3AttackAssistOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ATTACK_ASSIST_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

static Bool ra3AssistLog()
{
	static const Bool on = getenv("CSE_RA3_ASSIST_LOG") != nullptr && getenv("CSE_RA3_ASSIST_LOG")[0] == '1';
	return on;
}

static RA3AttackAssistResponseBehavior *findAssistModule(const Object *obj)
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3AttackAssistResponseBehavior");
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			return static_cast<RA3AttackAssistResponseBehavior *>(*m);
	return nullptr;
}

void RA3AttackAssistResponseBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "RA3AssistStatus", INI::parseAsciiStringVector, nullptr, offsetof(RA3AttackAssistResponseBehaviorModuleData, m_assistStatus) },
		{ "RA3AssistWeaponSlotType", INI::parseInt, nullptr, offsetof(RA3AttackAssistResponseBehaviorModuleData, m_assistSlotType) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3AttackAssistResponseBehavior::RA3AttackAssistResponseBehavior( Thing *thing, const ModuleData *moduleData )
	: BehaviorModule( thing, moduleData )
{
}

RA3AttackAssistResponseBehavior::~RA3AttackAssistResponseBehavior() {}

Bool RA3AttackAssistResponseBehavior::hasAssist(const Object *obj)
{
	return findAssistModule(obj) != nullptr;
}

/** ASSIST_ORDER (7C34D0, E1): its statuses, then the target to its AI and its weapon slots (717480), then command 11, an attack, not by force: a weapon that affects
	allies takes one without. Before (=1): command 12 alone */
static void orderToAssist( Object *responder, AIUpdateInterface *ai, Object *initiator )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ASSIST_ORDER_OLD");
	RA3AIUpdateInterface *own = RA3AIUpdateInterface::fromAI( ai );
	if (own == nullptr || !RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || (old != nullptr && old[0] == '1'))
	{
		ai->aiForceAttackObject( initiator, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI );
		return;
	}
	own->giveTarget( initiator );
	{
		const RA3Orders::AsCommand asCommand;	// (7C34D0 -> 787500)
		ai->aiAttackObject( initiator, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI );
	}
}

Bool RA3AttackAssistResponseBehavior::ra3AssistExactOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ASSIST_EXACT_OLD");
	return ra3AttackAssistOn() && !(old != nullptr && old[0] == '1');
}

/// (7C34D0, E1) whether it is at the caller already is asked of its AI's target, then of its weapon slots' (829810, 6F7D90); a caller without power is turned on
/// (7C2E80: said to its player, its scripts told), and is IGNORING_POWER_DOWN after that. CSE_RA3_ASSIST_START_OLD=1: its AI's target alone, the power silently
static Bool startsAsOriginal()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ASSIST_START_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

static const Object *targetOf( const AIUpdateInterface *ai )
{
	const RA3AIUpdateInterface *own = startsAsOriginal() ? RA3AIUpdateInterface::fromAI( ai ) : nullptr;
	return own != nullptr ? own->ra3ChosenTarget() : ai->getCurrentVictim();
}

/// (E1) 7C34D0 reads neither WeaponSlotID nor WeaponSlotType: its statuses and its target choose the weapon. A lock is Command & Conquer 3's, and
/// CSE_RA3_WEAPON_LOCK_OLD=1's (RA3WeaponSet::setWeaponLock does nothing else)
static void oldLock( Object *responder, Int slotType )
{
	if (slotType >= 0 && slotType < RA3_WEAPONSLOT_COUNT)
		responder->setWeaponLock((WeaponSlotType)slotType, LOCKED_TEMPORARILY);
}

/** (7C34D0, E1) dead, it has no target, and does nothing. At it already: TRUE, and nothing done. Else, idle or with the caller for its target: the caller
	* remembered, its statuses, the target, the order; assisting. A caller without power has it again */
Bool RA3AttackAssistResponseBehavior::assistStart(Object *responder, Object *initiator)
{
	RA3AttackAssistResponseBehavior *mod = findAssistModule(responder);
	if (!mod || !initiator || !ra3AttackAssistOn())
		return FALSE;
	const RA3AttackAssistResponseBehaviorModuleData *d = mod->getRA3AttackAssistResponseBehaviorModuleData();
	AIUpdateInterface *ai = responder->getAI();
	if (ra3AssistExactOn())
	{
		if (responder->isEffectivelyDead() || ai == nullptr)
			return FALSE;
		if (mod->m_assisting)
		{
			if (ra3AssistLog())
				fprintf(stderr, "[assist] f%u %u: already assisting (TRUE, nothing done)\n", TheGameLogic->getFrame(), (unsigned)responder->getID());
			return TRUE;
		}
		const Object *at = targetOf(ai);
		if (!ai->isIdle() && !(at != nullptr && at->getID() == initiator->getID()))
			return FALSE;
		mod->m_assistTarget = initiator->getID();
		for (const AsciiString &s : d->m_assistStatus)
			RA3WeaponStatuses::set(responder, s.str(), TRUE);
		oldLock(responder, d->m_assistSlotType);
		orderToAssist(responder, ai, initiator);
		const Bool cut = mod->m_assistTarget != initiator->getID();
		if (cut)
		{
			ai->setCurrentVictim(nullptr);
			for (Int t = 0; t < MAX_TURRETS; ++t)
				ai->setTurretTargetObject((WhichTurretType)t, nullptr, FALSE);
			if (RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI(ai))
				ra3Ai->ra3NoteAssistDropped(initiator->getID());
		}
		mod->m_assisting = TRUE;
		if (ra3AssistLog())
			fprintf(stderr, "[assist] f%u %u: start for %u%s\n", TheGameLogic->getFrame(), (unsigned)responder->getID(),
				(unsigned)initiator->getID(), cut ? " (cut by its own command: assisting, no status, no target)" : "");
		if (initiator->isDisabledByType(DISABLED_UNDERPOWERED) && startsAsOriginal())
		{
			RA3Player::turnPowerOf(initiator, FALSE);
			RA3WeaponStatuses::set(initiator, "IGNORING_POWER_DOWN", TRUE);
		}
		else if (initiator->isDisabledByType(DISABLED_UNDERPOWERED))
		{
			RA3WeaponStatuses::set(initiator, "USER_POWERED_DOWN", FALSE);
			RA3WeaponStatuses::set(initiator, "IGNORING_POWER_DOWN", TRUE);
			initiator->clearDisabled(DISABLED_UNDERPOWERED);
			RA3ObjectExtension::showLowPower(initiator, FALSE);
		}
		return TRUE;
	}
	if (responder->isEffectivelyDead() || mod->m_assisting || ai == nullptr)
		return FALSE;
	const Object *victim = ai->getCurrentVictim();
	if (!ai->isIdle() && !(victim != nullptr && victim->getID() == initiator->getID()))
		return FALSE;
	mod->m_assisting = TRUE;
	mod->m_assistTarget = initiator->getID();
	for (const AsciiString &s : d->m_assistStatus)
		RA3WeaponStatuses::set(responder, s.str(), TRUE);
	oldLock(responder, d->m_assistSlotType);
	ai->aiForceAttackObject(initiator, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
	if (initiator->isDisabledByType(DISABLED_UNDERPOWERED))
	{
		RA3WeaponStatuses::set(initiator, "USER_POWERED_DOWN", FALSE);
		RA3WeaponStatuses::set(initiator, "IGNORING_POWER_DOWN", TRUE);
		initiator->clearDisabled(DISABLED_UNDERPOWERED);
		RA3ObjectExtension::showLowPower(initiator, FALSE);
	}
	return TRUE;
}

Bool RA3AttackAssistResponseBehavior::assistStop(Object *responder)
{
	RA3AttackAssistResponseBehavior *mod = findAssistModule(responder);
	if (mod != nullptr && ra3AssistExactOn())
	{
		if (ra3AssistLog() && mod->m_assisting)
			fprintf(stderr, "[assist] f%u %u: stop (was assisting %u)\n", TheGameLogic->getFrame(), (unsigned)responder->getID(),
				(unsigned)mod->m_assistTarget);
		for (const AsciiString &s : mod->getRA3AttackAssistResponseBehaviorModuleData()->m_assistStatus)
			RA3WeaponStatuses::set(responder, s.str(), FALSE);
		mod->m_assisting = FALSE;
		mod->m_assistTarget = INVALID_ID;
		return TRUE;
	}
	if (!mod || !mod->m_assisting || !ra3AttackAssistOn())
		return FALSE;
	for (const AsciiString &s : mod->getRA3AttackAssistResponseBehaviorModuleData()->m_assistStatus)
		RA3WeaponStatuses::set(responder, s.str(), FALSE);
	mod->m_assisting = FALSE;
	mod->m_assistTarget = INVALID_ID;
	return TRUE;
}

Bool RA3AttackAssistResponseBehavior::assistOff(Object *responder)
{
	if (!ra3AssistExactOn() || !assistStop(responder))
		return FALSE;
	AIUpdateInterface *ai = responder->getAI();
	if (ai == nullptr)
		return TRUE;
	const Object *v = ai->getCurrentVictim();
	if (v != nullptr && responder->getRelationship(v) != ENEMIES)
		if (RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI(ai))
			ra3Ai->ra3NoteAssistDropped(v->getID());
	if (ra3AssistLog())
		fprintf(stderr, "[assist] f%u %u: off (its target %u cleared)\n", TheGameLogic->getFrame(), (unsigned)responder->getID(),
			(unsigned)(v ? v->getID() : INVALID_ID));
	// (717480, E1) every slot's too, and their count of shots begins anew. CSE_RA3_ASSIST_OFF_TARGET_OLD=1: its own and its turrets' only
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ASSIST_OFF_TARGET_OLD");
	RA3AIUpdateInterface *its = Sage::tiberiumGame() || (old != nullptr && old[0] == '1') ? nullptr : RA3AIUpdateInterface::fromAI(ai);
	if (its != nullptr)
	{
		its->giveTarget(nullptr);
		// (835720, E1; 6D5280, E2: only orders, 76EA80 and 82CB60, and an attack's or an ability's own steps write the place) one that shoots at the ground loses that as well: it goes on
		// aiming there and fires no more till it is told something else
		if (startsAsOriginal())
		{
			for (Int t = 0; t < MAX_TURRETS; ++t)
				ai->setTurretTargetPosition((WhichTurretType)t, nullptr);
			its->ra3SetSlotTurretTargetPositions(nullptr);
			if (ai->getAIStateType() == AI_ATTACK_POSITION)
				its->ra3NoteAssistDropped(responder->getID());		// (itself: the place)
		}
		return TRUE;
	}
	ai->setCurrentVictim(nullptr);
	for (Int t = 0; t < MAX_TURRETS; ++t)
		ai->setTurretTargetObject((WhichTurretType)t, nullptr, FALSE);
	return TRUE;
}

void RA3AttackAssistResponseBehavior::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
}

void RA3AttackAssistResponseBehavior::xfer( Xfer *xfer )
{
	XferVersion v = 1;
	xfer->xferVersion( &v, 1 );
	BehaviorModule::xfer( xfer );
	xfer->xferBool( &m_assisting );
	xfer->xferObjectID( &m_assistTarget );
}

void RA3AttackAssistResponseBehavior::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
