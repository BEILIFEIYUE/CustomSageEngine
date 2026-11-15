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

// RA3Orders.cpp -- see RA3Orders.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3Orders.h"

#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/SageFsm.h"	// (F7: order96)

#include <stdio.h>
#include <stdlib.h>

namespace
{

const char *const s_originNames[RA3Orders::ORIGIN_COUNT] =
{
	"ai_player", "ability", "effect", "power", "attach", "slave", "squad", "transport"
};

const Bool s_log = []()
{
	const char *e = getenv("GGC_RA3_ORDERS_LOG");
	return e != nullptr && e[0] != '0';
}();

const char *sourceName(CommandSourceType cmdSource)
{
	switch (cmdSource)
	{
	case CMD_FROM_PLAYER: return "player";
	case CMD_FROM_SCRIPT: return "script";
	case CMD_FROM_AI: return "ai";
	case CMD_FROM_DOZER: return "dozer";
	default: return "?";
	}
}

// ObjectModule::getObject is protected; the log reads it through a member pointer formed in a derived class (never
// instantiated)
struct ObjectOfModule : public ObjectModule
{
	static const Object *get(ObjectModule *module)
	{
		Object *(ObjectModule::*fn)() = &ObjectOfModule::getObject;
		return (module->*fn)();
	}
};

void logOrder(AIUpdateInterface *ai, RA3Orders::Origin origin, const char *command, CommandSourceType cmdSource,
	const Object *target = nullptr)
{
	if (!s_log)
		return;
	const Object *obj = ai ? ObjectOfModule::get(ai) : nullptr;
	fprintf(stderr, "[orders] f%u %u %s %s %s %s", TheGameLogic ? TheGameLogic->getFrame() : 0u,
		obj ? (UnsignedInt)obj->getID() : 0u, obj ? obj->getTemplate()->getName().str() : "?",
		RA3Orders::originName(origin), command, sourceName(cmdSource));
	if (target != nullptr)
		fprintf(stderr, " -> %u %s", (UnsignedInt)target->getID(), target->getTemplate()->getName().str());
	fprintf(stderr, "\n");
}

}

namespace
{
Int s_moduleOrders = 0;
Int s_aiPlayerOrders = 0;	// (2026-11-04) RA3Orders::givingAIPlayerOrder
Int s_abilityApproach = 0;	// (e21_amove) RA3Orders::givingAbilityApproach

/// while a module's own order is given (RA3Orders::givingModuleOrder); and the AI player's (givingAIPlayerOrder)
struct ModuleOrder
{
	Bool on;
	Bool aiPlayer;
	explicit ModuleOrder(RA3Orders::Origin origin)
		: on(origin != RA3Orders::ORIGIN_AI_PLAYER && origin != RA3Orders::ORIGIN_SQUAD),
		  aiPlayer(origin == RA3Orders::ORIGIN_AI_PLAYER)
	{
		if (on)
			++s_moduleOrders;
		if (aiPlayer)
			++s_aiPlayerOrders;
	}
	~ModuleOrder()
	{
		if (on)
			--s_moduleOrders;
		if (aiPlayer)
			--s_aiPlayerOrders;
	}
};
}

namespace RA3Orders
{

Bool givingModuleOrder()
{
	return s_moduleOrders > 0;
}

Bool givingAIPlayerOrder()
{
	return s_aiPlayerOrders > 0;
}

Bool givingAbilityApproach()
{
	return s_abilityApproach > 0;
}

const char *originName(Origin origin)
{
	return origin >= 0 && origin < ORIGIN_COUNT ? s_originNames[origin] : "?";
}

void aiIdle(AIUpdateInterface *ai, Origin origin, CommandSourceType cmdSource)
{
	logOrder(ai, origin, "idle", cmdSource);
	const ModuleOrder moduleOrder(origin);
	ai->aiIdle(cmdSource);
}

void aiBusy(AIUpdateInterface *ai, Origin origin, CommandSourceType cmdSource)
{
	logOrder(ai, origin, "busy", cmdSource);
	const ModuleOrder moduleOrder(origin);
	ai->aiBusy(cmdSource);
}

Bool aiDoSpecialPower(AIUpdateInterface *ai, Origin origin, UnsignedInt powerID, Object *goal, CommandSourceType cmdSource)
{
	SageMachine *machine = dynamic_cast<SageMachine *>(ai->ra3RootMachine());
	if (machine == nullptr)
		return FALSE;
	const StateID root = machine->rootForCommand(SageFsm::CMD_SPECIAL_POWER);
	if (root == INVALID_STATE_ID || !machine->isNative(root))
		return FALSE;
	logOrder(ai, origin, "special power (96)", cmdSource);
	const ModuleOrder moduleOrder(origin);
	// 787EC0: vt+56 / 76D500 / vt+60 (the goal), 6018B0 (machine+112), AI+0x50, setState(96)
	machine->setGoalObject(goal);
	SageFsm::setCommandArg((Int)powerID);
	ai->friend_setLastCommandSource(cmdSource);
	machine->enterGameState(root);
	SageFsm::takeCommandArg();	// (none left if the state was not entered)
	return TRUE;
}

void aiMoveToPosition(AIUpdateInterface *ai, Origin origin, const Coord3D *pos, CommandSourceType cmdSource)
{
	logOrder(ai, origin, "move", cmdSource);
	const ModuleOrder moduleOrder(origin);
	ai->aiMoveToPosition(pos, cmdSource);
}

void aiAbilityApproach(AIUpdateInterface *ai, const Coord3D *pos, CommandSourceType cmdSource)
{
	logOrder(ai, ORIGIN_ABILITY, "move", cmdSource);
	const ModuleOrder moduleOrder(ORIGIN_ABILITY);
	++s_abilityApproach;
	ai->aiMoveToPosition(pos, cmdSource);
	--s_abilityApproach;
}

void aiMoveToAndEvacuate(AIUpdateInterface *ai, Origin origin, const Coord3D *pos, CommandSourceType cmdSource)
{
	logOrder(ai, origin, "move_evacuate", cmdSource);
	const ModuleOrder moduleOrder(origin);
	ai->aiMoveToAndEvacuate(pos, cmdSource);
}

void aiAttackObject(AIUpdateInterface *ai, Origin origin, Object *victim, Int maxShotsToFire, CommandSourceType cmdSource)
{
	logOrder(ai, origin, "attack", cmdSource, victim);
	const ModuleOrder moduleOrder(origin);
	ai->aiAttackObject(victim, maxShotsToFire, cmdSource);
}

void aiAttackMoveToPosition(AIUpdateInterface *ai, Origin origin, const Coord3D *pos, Int maxShotsToFire,
	CommandSourceType cmdSource)
{
	logOrder(ai, origin, "attack_move", cmdSource);
	const ModuleOrder moduleOrder(origin);
	ai->aiAttackMoveToPosition(pos, maxShotsToFire, cmdSource);
}

void aiHunt(AIUpdateInterface *ai, Origin origin, CommandSourceType cmdSource)
{
	logOrder(ai, origin, "hunt", cmdSource);
	const ModuleOrder moduleOrder(origin);
	ai->aiHunt(cmdSource);
}

void aiEnter(AIUpdateInterface *ai, Origin origin, Object *obj, CommandSourceType cmdSource)
{
	logOrder(ai, origin, "enter", cmdSource, obj);
	const ModuleOrder moduleOrder(origin);
	ai->aiEnter(obj, cmdSource);
}

void aiExit(AIUpdateInterface *ai, Origin origin, Object *objectToExit, CommandSourceType cmdSource)
{
	logOrder(ai, origin, "exit", cmdSource, objectToExit);
	const ModuleOrder moduleOrder(origin);
	ai->aiExit(objectToExit, cmdSource);
}

void aiExitInstantly(AIUpdateInterface *ai, Origin origin, Object *objectToExit, CommandSourceType cmdSource)
{
	logOrder(ai, origin, "exit_instantly", cmdSource, objectToExit);
	const ModuleOrder moduleOrder(origin);
	ai->aiExitInstantly(objectToExit, cmdSource);
}

void aiEvacuate(AIUpdateInterface *ai, Origin origin, Bool exposeStealthUnits, CommandSourceType cmdSource)
{
	logOrder(ai, origin, "evacuate", cmdSource);
	const ModuleOrder moduleOrder(origin);
	ai->aiEvacuate(exposeStealthUnits, cmdSource);
}

void aiGuardPosition(AIUpdateInterface *ai, Origin origin, const Coord3D *pos, GuardMode guardMode,
	CommandSourceType cmdSource)
{
	logOrder(ai, origin, "guard", cmdSource);
	const ModuleOrder moduleOrder(origin);
	ai->aiGuardPosition(pos, guardMode, cmdSource);
}

void aiFacePosition(AIUpdateInterface *ai, Origin origin, const Coord3D *pos, CommandSourceType cmdSource)
{
	logOrder(ai, origin, "face", cmdSource);
	const ModuleOrder moduleOrder(origin);
	ai->aiFacePosition(pos, cmdSource);
}

}
