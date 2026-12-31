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
#include "GameLogic/RA3CollectState.h"
#include "GameLogic/RA3GroupOrders.h"
#include "GameLogic/RA3OrderChain.h"

#include "Common/LogicSwitch.h"	// (AI timing package) CSE_LOGIC_ENV
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3Player.h"
#include "Common/ThingTemplate.h"
#include "Common/BuildAssistant.h"	// (S-C2) canMakeUnit
#include "Common/Xfer.h"
#include "GameLogic/RA3Pathfinder.h"	// (AI timing package) RA3Pathfinder::ra3Rules4Game
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/ProductionUpdate.h"	// (S-C2)
#include "GameLogic/Module/RA3ProductionUpdate.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"	// (item 5) RA3SpecialAbilityUpdate::activeFor
#include "GameLogic/RA3AIPlayer.h"	// (item 5) RA3AI::unpacksOf
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/Object.h"
#include "GameLogic/SageFsm.h"	// (F7: order96)
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <stdio.h>
#include <stdlib.h>
#include <algorithm>
#include <vector>

namespace
{

const char *const s_originNames[RA3Orders::ORIGIN_COUNT] =
{
	"ai_player", "ability", "effect", "power", "attach", "slave", "squad", "transport"
};

const Bool s_log = []()
{
	const char *e = getenv("CSE_RA3_ORDERS_LOG");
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
Int s_slaveOrders = 0;	// (S-B = SM-04 W-3a step 1) RA3Orders::givingSlaveOrder

// (rules 4, the AI timing package, R33-12 (2)) the AI players' waiting orders, in the order given
enum AIOrderKind
{
	AIO_IDLE, AIO_BUSY, AIO_MOVE, AIO_MOVE_EVACUATE, AIO_ATTACK, AIO_ATTACK_MOVE, AIO_HUNT, AIO_ENTER, AIO_EXIT,
	AIO_EXIT_INSTANTLY, AIO_EVACUATE, AIO_GUARD, AIO_FACE,
	AIO_POWER, AIO_POWER_AT_OBJECT, AIO_POWER_AT_LOCATION	// (item 2b) the AI player's special powers
};
// (S-C2) the AI player's production orders, after the powers (kinds from AIO_PRODUCE: runAIProduction)
enum AIProductionKind
{
	AIO_PRODUCE = AIO_POWER_AT_LOCATION + 1, AIO_RESEARCH, AIO_YARD_START, AIO_YARD_PLACE, AIO_YARD_CANCEL
};
/// its orders to several units at once
enum AIGroupOrderKind
{
	AIO_GROUP_MOVE = AIO_YARD_CANCEL + 1, AIO_GROUP_FORM, AIO_GROUP_ENTER, AIO_GROUP_REVERSE, AIO_GROUP_STOP, AIO_GROUP_DOCK, AIO_GROUP_ATTACK, AIO_GROUP_COLLECT
};
struct AIOrder
{
	Int kind;
	ObjectID unit;
	ObjectID target;	///< INVALID_ID: none
	Coord3D pos;
	Int arg;			///< maxShotsToFire / the guard mode / exposeStealthUnits
	CommandSourceType source;
	Int player;			///< the unit's controlling player's index when given (its CRC)
	const RA3SpecialPowerTemplate *power;	///< (item 2b) a power order's power (its ID in arg)
	Real angle;			///< (item 2b) AIO_POWER_AT_LOCATION's angle
	UnsignedInt options;	///< (item 2b) a power order's command options
	const ThingTemplate *thing = nullptr;	///< (S-C2) a production order's unit or building (its template id in arg)
	const RA3UpgradeTemplate *upgrade = nullptr;	///< (S-C2) a research order's upgrade (its name key in arg)
	std::vector<ObjectID> group;	///< a group order's units
	std::vector<Coord3D> more;	///< (rules 4, E149 12-05) AIO_POWER_AT_LOCATION's places after the first (the computer's sweep: one 562)
	Bool waits = FALSE;	///< a power order looked at before that may not begin yet (powerWaits)
};
std::vector<AIOrder> s_aiOrders;
Int s_aiOrderNow = 0;	///< RA3Orders::AIOrderNow
Bool s_aiOrdersRunning = FALSE;

/// (item 5) obj unpacks into a building (RA3AI::unpacksOf) and that ability goes on, or its unpack waits in the list
Bool deployBusy(const Object *obj)
{
	const RA3AI::Unpacks &u = RA3AI::unpacksOf(obj->getTemplate());
	if (u.building == nullptr || u.power == nullptr)
		return FALSE;
	if (RA3SpecialAbilityUpdate::activeFor(const_cast<Object *>(obj), u.power->getID()))
		return TRUE;
	for (const AIOrder &o : s_aiOrders)
		if (o.unit == obj->getID() && o.kind >= AIO_POWER && o.power == u.power)
			return TRUE;
	return FALSE;
}

/// TRUE: kept for runAIPlayerOrders (an AI player's order, the list on, not one of its own run, not AIOrderNow); (item 5)
/// TRUE too, not kept, for a unit unpacking (aiDeployBusyOn)
Bool keepAIOrder(AIUpdateInterface *ai, RA3Orders::Origin origin, Int kind, const Object *target, const Coord3D *pos,
	Int arg, CommandSourceType cmdSource)
{
	if (origin != RA3Orders::ORIGIN_AI_PLAYER || s_aiOrdersRunning || s_aiOrderNow > 0 || ai == nullptr ||
	    !RA3Orders::aiOrderListOn())
		return FALSE;
	const Object *obj = ObjectOfModule::get(ai);
	if (obj == nullptr)
		return FALSE;
	if (RA3Orders::aiDeployBusyOn() && deployBusy(obj))
	{
		if (s_log)
			fprintf(stderr, "[orders] f%u %u %s ai_player order %d dropped: unpacking\n", TheGameLogic->getFrame(),
				(UnsignedInt)obj->getID(), obj->getTemplate()->getName().str(), kind);
		return TRUE;
	}
	AIOrder o;
	o.kind = kind;
	o.unit = obj->getID();
	o.target = target != nullptr ? target->getID() : INVALID_ID;
	o.pos.zero();
	if (pos != nullptr)
		o.pos = *pos;
	o.arg = arg;
	o.source = cmdSource;
	const Player *pl = obj->getControllingPlayer();
	o.player = pl != nullptr ? pl->getPlayerIndex() : -1;
	o.power = nullptr;
	o.angle = 0.0f;
	o.options = 0;
	s_aiOrders.push_back(o);
	return TRUE;
}

/// (item 2b) TRUE: an AI player's power order kept for runAIPlayerOrders (the list and the power list on, not one of the
/// list's own run, not AIOrderNow)
Bool keepAIPower(Object *obj, RA3SpecialPowerModule *spm, Int kind, const Object *target, const Coord3D *pos,
	Real angle, UnsignedInt commandOptions)
{
	if (s_aiOrdersRunning || s_aiOrderNow > 0 || obj == nullptr || spm == nullptr || !RA3Orders::aiPowerListOn())
		return FALSE;
	const RA3SpecialPowerTemplate *power = spm->getSpecialPowerTemplate();
	if (power == nullptr)
		return FALSE;
	AIOrder o;
	o.kind = kind;
	o.unit = obj->getID();
	o.target = target != nullptr ? target->getID() : INVALID_ID;
	o.pos.zero();
	if (pos != nullptr)
		o.pos = *pos;
	o.arg = (Int)power->getID();
	o.source = CMD_FROM_AI;	// (the ability's own commands: CMD_FROM_AI, ORIGIN_ABILITY; the original's 510 / 512: 2)
	const Player *pl = obj->getControllingPlayer();
	o.player = pl != nullptr ? pl->getPlayerIndex() : -1;
	o.power = power;
	o.angle = angle;
	o.options = commandOptions;
	s_aiOrders.push_back(o);
	return TRUE;
}

Bool aiPowerValid(Object *obj, RA3SpecialPowerModule *spm, const Coord3D *pos, const Object *target, Bool only83FA00 = FALSE, Real angle = INVALID_ANGLE)
{
	const char *why = nullptr;
	// (81D5E0: 838460 .. 838540 asked for a ready one, then 7176C0 -> 83FA00, E1) not one that is not ready when the order is carried out
	if (RA3SpecialPowerModule::ra3FireOn() && !spm->isReady())
		why = "not ready";
	else if (RA3SpecialPowerModule::ra3TargetValid(obj, spm->getSpecialPowerTemplate(), pos, target, &why, only83FA00, angle))
		return TRUE;
	if (s_log)
		fprintf(stderr, "[orders] f%u %u %s ai_player power %s refused: %s\n", TheGameLogic ? TheGameLogic->getFrame() : 0u,
			obj ? (UnsignedInt)obj->getID() : 0u, obj ? obj->getTemplate()->getName().str() : "?",
			spm->getSpecialPowerTemplate() ? spm->getSpecialPowerTemplate()->getName().str() : "?", why ? why : "?");
	return FALSE;
}

Int s_powerOrders = 0;	// RA3Orders::givingPowerOrder
struct PowerOrder
{
	PowerOrder() { ++s_powerOrders; }
	~PowerOrder() { --s_powerOrders; }
};

void doPowerAtPoints(RA3SpecialPowerModule *spm, const std::vector<Coord3D> &all, UnsignedInt options)
{
	if (all.empty() || !spm)
		return;
	if (RA3SpecialPowerModule::ra3PathLineOn())
		spm->doSpecialPowerAtPoints(all.data(), static_cast<Int>(all.size()), options);
	else
		spm->doSpecialPowerAtLocation(&all[0], INVALID_ANGLE, options);
}

/** (81D5E0, E1) the computer's order to use a power waits at the head of its unit's chain as a player's does: till it is charged, the one chained to it too, and
	the unit takes orders (77, 93, an emotion's). Nobody there, or without an AI: over. CSE_RA3_AI_POWER_WAITS_OLD=1: refused (aiPowerValid) */
Bool powerWaits(const AIOrder &o)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_POWER_WAITS_OLD");
	Object *obj = TheGameLogic->findObjectByID(o.unit);
	if (!RA3SpecialPowerModule::ra3FireOn() || (old != nullptr && old[0] == '1') || obj == nullptr || obj->isEffectivelyDead() || obj->getAI() == nullptr || o.power == nullptr)
		return FALSE;
	const RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(obj, o.power);
	return spm != nullptr && !RA3OrderChain::abilityMayBegin(obj, spm);
}

/// (4F23E0) the orders that begin their units' chains anew, so that what waited there is gone (RA3OrderChain, isOrder); a stop clears them too
Bool beginsChain(Int kind)
{
	switch (kind)
	{
	case AIO_IDLE: case AIO_MOVE: case AIO_MOVE_EVACUATE: case AIO_ATTACK: case AIO_ATTACK_MOVE: case AIO_ENTER:
	case AIO_POWER: case AIO_POWER_AT_OBJECT: case AIO_POWER_AT_LOCATION:
	case AIO_GROUP_MOVE: case AIO_GROUP_FORM: case AIO_GROUP_ENTER: case AIO_GROUP_REVERSE: case AIO_GROUP_STOP: case AIO_GROUP_ATTACK: case AIO_GROUP_COLLECT:
		return TRUE;
	default:
		return FALSE;
	}
}

/// a power order that waited and another for its unit after it
Bool isReplaced(const std::vector<AIOrder> &list, size_t at)
{
	const ObjectID unit = list[at].unit;
	for (size_t k = at + 1; k < list.size(); ++k)
		if (beginsChain(list[k].kind) && (list[k].unit == unit || std::find(list[k].group.begin(), list[k].group.end(), unit) != list[k].group.end()))
			return TRUE;
	return FALSE;
}

/// (item 2b) a kept power order, as the AI player gave it: its object or target gone, or the power not there: dropped
void runAIPower(const AIOrder &o)
{
	Object *obj = TheGameLogic->findObjectByID(o.unit);
	RA3SpecialPowerModule *spm = obj != nullptr && o.power != nullptr ? RA3ObjectExtension::specialPowerModule(obj, o.power) : nullptr;
	if (spm == nullptr)
		return;
	// CustomSageEngine (rules 4, E114 11-30) checked where it is carried out (aiPowerValid); its target gone: dropped as before
	{
		const Object *t = o.kind == AIO_POWER_AT_OBJECT && o.target != INVALID_ID ? TheGameLogic->findObjectByID(o.target) : nullptr;
		if (!(o.kind == AIO_POWER_AT_OBJECT && t == nullptr) && !aiPowerValid(obj, spm, o.kind == AIO_POWER_AT_LOCATION ? &o.pos : nullptr, t,
																			  !o.more.empty() && RA3SpecialPowerModule::ra3PointsUncheckedOn(), o.angle))
			return;
	}
	const PowerOrder waits;
	switch (o.kind)
	{
	case AIO_POWER:
		spm->doSpecialPower(o.options);
		break;
	case AIO_POWER_AT_OBJECT:
		if (Object *target = o.target != INVALID_ID ? TheGameLogic->findObjectByID(o.target) : nullptr)
			spm->doSpecialPowerAtObject(target, o.options);
		break;
	case AIO_POWER_AT_LOCATION:
		// (rules 4, E133 12-01, SWP12) with CSE_RA3_AI_SWEEP_TWOPOINT_OLD=1 the AI player's: a path line at one place made as
		// before (SpecialPowerModule::s_ra3FromAI)
		// (rules 4, E149 12-05; CSE_RA3_AI_SWEEP_TWOPOINT_OLD) more places (the computer's sweep): all of them; its one place no longer
		// made as before (SWP12's exception only while the computer sends one: aiSweepTwoPointOn false)
		if (!o.more.empty())
		{
			std::vector<Coord3D> all(1, o.pos);
			all.insert(all.end(), o.more.begin(), o.more.end());
			doPowerAtPoints(spm, all, o.options);
			break;
		}
		RA3SpecialPowerModule::s_ra3FromAI = !RA3Orders::aiSweepTwoPointOn();
		spm->doSpecialPowerAtLocation(&o.pos, o.angle, o.options);
		RA3SpecialPowerModule::s_ra3FromAI = FALSE;
		break;
	default:
		break;
	}
}
/// (S-C2) TRUE: an AI player's production order kept for runAIPlayerOrders (the list and its production part on, not
/// one of the list's own run, not AIOrderNow)
Bool keepAIProduction(Object *producer, Int kind, const ThingTemplate *thing, const RA3UpgradeTemplate *upgrade,
	const Coord3D *pos, Real angle)
{
	if (s_aiOrdersRunning || s_aiOrderNow > 0 || producer == nullptr || !RA3Orders::aiOtherListOn())
		return FALSE;
	AIOrder o;
	o.kind = kind;
	o.unit = producer->getID();
	o.target = INVALID_ID;
	o.pos.zero();
	if (pos != nullptr)
		o.pos = *pos;
	o.arg = thing != nullptr ? (Int)thing->getTemplateID() : upgrade != nullptr ? (Int)upgrade->getUpgradeNameKey() : 0;
	o.source = CMD_FROM_PLAYER;	// (the original's 521: source 2; our calls take none: only its CRC)
	const Player *pl = producer->getControllingPlayer();
	o.player = pl != nullptr ? pl->getPlayerIndex() : -1;
	o.power = nullptr;
	o.angle = angle;
	o.options = 0;
	o.thing = thing;
	o.upgrade = upgrade;
	s_aiOrders.push_back(o);
	if (s_log)
		fprintf(stderr, "[orders] f%u %u %s ai_player production %d %s kept\n", TheGameLogic->getFrame(),
			(UnsignedInt)producer->getID(), producer->getTemplate()->getName().str(), kind,
			thing != nullptr ? thing->getName().str() : upgrade != nullptr ? upgrade->getUpgradeName().str() : "?");
	return TRUE;
}

/// (S-C2) a kept production order, as the AI player gave it (the call itself): its producer gone or dead, or the call
/// failing: dropped
void runAIProduction(const AIOrder &o)
{
	Object *producer = TheGameLogic->findObjectByID(o.unit);
	if (producer == nullptr || producer->isEffectivelyDead())
		return;
	ProductionUpdateInterface *pu = producer->getProductionUpdateInterface();
	RA3ProductionUpdate *rpu = RA3ProductionUpdate::upgradeQueueOf(producer);
	RA3ConstructionQueue *cq = RA3ConstructionQueue::of(producer);
	const char *why = nullptr;
	switch (o.kind)
	{
	case AIO_PRODUCE:
		if (o.thing != nullptr && rpu != nullptr)
			pu = RA3ProductionUpdate::queueFor(producer, o.thing);
		why = pu != nullptr && o.thing != nullptr && pu->queueCreateUnit(o.thing, pu->requestUniqueUnitID()) ? nullptr : "not queued";
		break;
	case AIO_RESEARCH:
		why = rpu != nullptr && o.upgrade != nullptr && rpu->queueRA3Upgrade(o.upgrade) ? nullptr : "not queued";
		break;
	case AIO_YARD_START: why = cq != nullptr ? cq->start(o.thing) : "no yard"; break;
	case AIO_YARD_PLACE: why = cq != nullptr ? cq->place(o.thing, o.pos, o.angle, nullptr) : "no yard"; break;
	case AIO_YARD_CANCEL: why = cq != nullptr ? cq->cancel(o.thing) : "no yard"; break;
	default: break;
	}
	if (s_log && why != nullptr)
		fprintf(stderr, "[orders] f%u %u %s ai_player production %d dropped: %s\n", TheGameLogic->getFrame(),
			(UnsignedInt)producer->getID(), producer->getTemplate()->getName().str(), o.kind, why);
}
/// a group order, as the message of a player is dispatched: to those that are still his (4F23E0 -> 815090, E1; what he selected last may
/// not be). CSE_RA3_GROUP_STILL_HIS_OLD=1: to all of them
void runGroupOrder(const AIOrder &o)
{
	std::vector<ObjectID> units;
	const Player *his = o.player >= 0 && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_GROUP_STILL_HIS_OLD")) ? ThePlayerList->getNthPlayer(o.player) : nullptr;
	for (ObjectID id : o.group)
		if (Object *unit = TheGameLogic->findObjectByID(id))
		{
			if (his != nullptr && unit->getControllingPlayer() != his)
				continue;
			if (RA3WeaponSet::ra3HasLocks())		// (4F23E0, E1: no such step)
				unit->releaseWeaponLock(LOCKED_TEMPORARILY);
			units.push_back(id);
		}
	if (units.empty())
		return;
	// (883210: 501 and 532, as a player's own; dispatched to 787500, E1) the repeated-command filter knows them, all but the collecting (beginMessage).
	// CSE_RA3_AI_GROUP_REMEMBERED_OLD=1: not
	const RA3AIUpdateInterface::Ra3DupOrderScope remembered(o.kind != AIO_GROUP_COLLECT && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_AI_GROUP_REMEMBERED_OLD")));
	Object *target = o.target != INVALID_ID ? TheGameLogic->findObjectByID(o.target) : nullptr;
	if (o.kind == AIO_GROUP_COLLECT)
	{
		// (4F23E0, as a player's) somebody had it before them: to where it was
		if (target == nullptr || !RA3Collect::on())
			RA3GroupOrders::order(units, o.pos, RA3GroupOrders::MOVE);
		else
			for (ObjectID id : units)
				RA3Collect::send(TheGameLogic->findObjectByID(id), target, CMD_FROM_PLAYER);
	}
	else if (o.kind == AIO_GROUP_ATTACK)
	{
		if (target != nullptr && RA3GroupOrders::attacksOwn())
			RA3GroupOrders::attack(units, target, FALSE, o.player >= 0 ? ThePlayerList->getNthPlayer(o.player) : nullptr);
		else if (target != nullptr)
			for (ObjectID id : units)
				if (AIUpdateInterface *ai = TheGameLogic->findObjectByID(id)->getAI())
					ai->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, o.source);
	}
	else if (o.kind == AIO_GROUP_ENTER)
	{
		if (target != nullptr)
			RA3GroupOrders::enter(units, target);
	}
	else if (o.kind == AIO_GROUP_STOP || o.kind == AIO_GROUP_DOCK)
	{
		std::vector<Object *> all;
		for (ObjectID id : units)
			all.push_back(TheGameLogic->findObjectByID(id));
		if (o.kind == AIO_GROUP_STOP && RA3GroupOrders::stopsOwn())
			RA3GroupOrders::stop(all, o.source);
		else
			for (Object *unit : all)
				if (AIUpdateInterface *ai = unit->getAI())
				{
					if (o.kind == AIO_GROUP_STOP)
						ai->aiIdle(o.source);
					else if (target != nullptr)
						ai->aiDock(target, o.source);
				}
	}
	else if (o.kind == AIO_GROUP_FORM && RA3GroupOrders::dragsOwn())
		RA3GroupOrders::drag(units, o.pos, o.angle, o.arg / 2 - 1, FALSE, (o.arg & 1) != 0);	// (aiGroupForm)
	else if (RA3GroupOrders::on())
		RA3GroupOrders::order(units, o.pos, o.kind == AIO_GROUP_REVERSE ? RA3GroupOrders::REVERSE_MOVE : RA3GroupOrders::MOVE);
	else
		for (ObjectID id : units)
			if (AIUpdateInterface *ai = TheGameLogic->findObjectByID(id)->getAI())
				RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_AI_PLAYER, &o.pos, o.source);
}

/// whom each player selected last (by an order to a group, or aiSelected). Not saved: a computer player selects before nearly all it tells
std::map<Int, std::vector<ObjectID> > s_selected;

void giveGroupOrder(Int kind, const std::vector<ObjectID> &who, const Object *target, const Coord3D *pos, Real angle, const Player *by, Int arg = 0)
{
	std::vector<ObjectID> &selected = s_selected[by != nullptr ? by->getPlayerIndex() : -1];
	if (!who.empty())
		selected = who;
	const std::vector<ObjectID> units = selected;
	AIOrder o;
	o.kind = kind;
	o.unit = INVALID_ID;
	o.target = target != nullptr ? target->getID() : INVALID_ID;
	o.pos.zero();
	if (pos != nullptr)
		o.pos = *pos;
	o.arg = arg;
	o.source = CMD_FROM_PLAYER;
	o.player = by != nullptr ? by->getPlayerIndex() : -1;
	o.power = nullptr;
	o.angle = angle;
	o.options = 0;
	for (ObjectID id : units)
	{
		// (one unpacking is left alone: keepAIOrder)
		const Object *unit = TheGameLogic->findObjectByID(id);
		if (unit != nullptr && !(RA3Orders::aiDeployBusyOn() && deployBusy(unit)))
			o.group.push_back(id);
	}
	if (o.group.empty())
		return;
	if (s_aiOrdersRunning || s_aiOrderNow > 0 || !RA3Orders::aiOrderListOn())
		runGroupOrder(o);
	else
		s_aiOrders.push_back(o);
}

Int s_abilityApproach = 0;	// (e21_amove) RA3Orders::givingAbilityApproach
Int s_abilitySpot = 0;	// (rules 4, E218-SPOT 12-08, SPOT124) RA3Orders::givingAbilitySpot
Int s_abilityOrders = 0;	// RA3Orders::givingAbilityOrder
Int s_asCommands = 0;	// RA3Orders::AsCommand
Int s_noCommands = 0;	// RA3Orders::NoCommand
Int s_attachOrSlaveOrders = 0;	// (Playtest-11 #4) RA3Orders::givingAttachOrSlaveOrder

/// while a module's own order is given (RA3Orders::givingModuleOrder); and the AI player's (givingAIPlayerOrder)
struct ModuleOrder
{
	Bool on;
	Bool aiPlayer;
	Bool slave;	///< (S-B) ORIGIN_SLAVE
	Bool attachOrSlave;
	Bool ability;
	explicit ModuleOrder(RA3Orders::Origin origin)
		: on(origin != RA3Orders::ORIGIN_AI_PLAYER && origin != RA3Orders::ORIGIN_SQUAD),
		  aiPlayer(origin == RA3Orders::ORIGIN_AI_PLAYER)
	{
		if (on)
			++s_moduleOrders;
		if (aiPlayer)
			++s_aiPlayerOrders;
		slave = origin == RA3Orders::ORIGIN_SLAVE;	// (S-B)
		if (slave)
			++s_slaveOrders;
		attachOrSlave = (origin == RA3Orders::ORIGIN_ATTACH || origin == RA3Orders::ORIGIN_SLAVE);
		if (attachOrSlave)
			++s_attachOrSlaveOrders;
		ability = origin == RA3Orders::ORIGIN_ABILITY;
		if (ability)
			++s_abilityOrders;
	}
	~ModuleOrder()
	{
		if (on)
			--s_moduleOrders;
		if (aiPlayer)
			--s_aiPlayerOrders;
		if (slave)
			--s_slaveOrders;
		if (attachOrSlave)
			--s_attachOrSlaveOrders;
		if (ability)
			--s_abilityOrders;
	}
};
}

namespace RA3Orders
{

Bool givingModuleOrder()
{
	return s_moduleOrders > 0;
}

Bool givingPowerOrder()
{
	return s_powerOrders > 0;
}

Bool givingSlaveOrder()
{
	return s_slaveOrders > 0;
}

Bool givingAbilityOrder()
{
	return s_abilityOrders > 0 && s_abilityApproach <= 0 && s_noCommands <= 0;
}

AsCommand::AsCommand() { ++s_asCommands; }
AsCommand::~AsCommand() { --s_asCommands; }
NoCommand::NoCommand() { ++s_noCommands; }
NoCommand::~NoCommand() { --s_noCommands; }

Bool givingCommand()
{
	return s_asCommands > 0 && s_noCommands <= 0;
}

Bool givingAttachOrSlaveOrder()
{
	return s_attachOrSlaveOrders > 0;
}

Bool givingAIPlayerOrder()
{
	return s_aiPlayerOrders > 0;
}

Bool givingAbilityApproach()
{
	return s_abilityApproach > 0;
}

Bool givingAbilitySpot()
{
	return s_abilitySpot > 0;
}

const char *originName(Origin origin)
{
	return origin >= 0 && origin < ORIGIN_COUNT ? s_originNames[origin] : "?";
}

Bool aiOrderListOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_AI_ORDERLIST_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

AIOrderNow::AIOrderNow(Bool on) : m_on(on)
{
	if (m_on)
		++s_aiOrderNow;
}

AIOrderNow::~AIOrderNow()
{
	if (m_on)
		--s_aiOrderNow;
}

Bool aiBoardNowOld()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_AI_BOARDNOW_OLD");
	return !RA3Pathfinder::ra3Rules4Game() || (v != nullptr && v[0] == '1');
}

Bool aiSourceOld()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_AI_SOURCE_OLD");
	return !RA3Pathfinder::ra3Rules4Game() || (v != nullptr && v[0] == '1');
}

Bool aiDeployBusyOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_AI_DEPLOYBUSY_OLD");
	return aiOrderListOn() && !(v != nullptr && v[0] == '1');
}

Bool aiPowerListOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_AI_POWERLIST_OLD");
	return aiOrderListOn() && !(v != nullptr && v[0] == '1');
}

void aiPlayerPower(Object *obj, RA3SpecialPowerModule *spm, UnsignedInt commandOptions)
{
	if (spm == nullptr || keepAIPower(obj, spm, AIO_POWER, nullptr, nullptr, 0.0f, commandOptions))
		return;
	if (!aiPowerValid(obj, spm, nullptr, nullptr))	// (rules 4, E114 11-30: the per-unit check)
		return;
	const PowerOrder waits;
	spm->doSpecialPower(commandOptions);
}

void aiPlayerPowerAtObject(Object *obj, RA3SpecialPowerModule *spm, Object *target, UnsignedInt commandOptions)
{
	if (spm == nullptr || keepAIPower(obj, spm, AIO_POWER_AT_OBJECT, target, nullptr, 0.0f, commandOptions))
		return;
	if (target != nullptr && !aiPowerValid(obj, spm, nullptr, target))	// (rules 4, E114 11-30: the per-unit check)
		return;
	const PowerOrder waits;
	spm->doSpecialPowerAtObject(target, commandOptions);
}

void aiPlayerPowerAtLocation(Object *obj, RA3SpecialPowerModule *spm, const Coord3D *pos, Real angle,
	UnsignedInt commandOptions)
{
	if (spm == nullptr || keepAIPower(obj, spm, AIO_POWER_AT_LOCATION, nullptr, pos, angle, commandOptions))
		return;
	if (pos != nullptr && !aiPowerValid(obj, spm, pos, nullptr, FALSE, angle))	// (rules 4, E114 11-30: the per-unit check)
		return;
	// (rules 4, E133 12-01, SWP12) as runAIPower's
	RA3SpecialPowerModule::s_ra3FromAI = !aiSweepTwoPointOn();	// (rules 4, E149 12-05: SWP12's exception only while the computer sends one)
	const PowerOrder waits;
	spm->doSpecialPowerAtLocation(pos, angle, commandOptions);
	RA3SpecialPowerModule::s_ra3FromAI = FALSE;
}

void aiPlayerPowerAtLocations(Object *obj, RA3SpecialPowerModule *spm, const Coord3D *points, Int count,
	UnsignedInt commandOptions)
{
	if (spm == nullptr || points == nullptr || count < 1)
		return;
	if (keepAIPower(obj, spm, AIO_POWER_AT_LOCATION, nullptr, &points[0], INVALID_ANGLE, commandOptions))
	{
		s_aiOrders.back().more.assign(points + 1, points + count);
		return;
	}
	if (!aiPowerValid(obj, spm, &points[0], nullptr, count > 1 && RA3SpecialPowerModule::ra3PointsUncheckedOn()))
		return;
	const PowerOrder waits;
	doPowerAtPoints(spm, std::vector<Coord3D>(points, points + count), commandOptions);
}

Bool aiSweepTwoPointOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_AI_SWEEP_TWOPOINT_OLD");
	const char *spot = CSE_LOGIC_ENV("CSE_RA3_AI_PLAYERPOWER_SPOT_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1') && !(spot != nullptr && spot[0] == '1');
}

Bool aiOtherListOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_AI_OTHERLIST_OLD");
	return aiOrderListOn() && !(v != nullptr && v[0] == '1');
}

/// (S-C2) TRUE: an order of the AI player's that may wait (not one of the list's own run, not AIOrderNow)
static Bool mayWait()
{
	return !s_aiOrdersRunning && s_aiOrderNow == 0 && aiOtherListOn();
}

Bool aiQueueUnit(Object *factory, const ThingTemplate *t)
{
	ProductionUpdateInterface *pu = factory != nullptr ? factory->getProductionUpdateInterface() : nullptr;
	if (pu == nullptr || t == nullptr)
		return FALSE;
	if (RA3ProductionUpdate *queue = RA3ProductionUpdate::queueFor(factory, t))
		pu = queue;
	if (mayWait())
	{
		// (queueCreateUnit asks TheBuildAssistant first)
		if (TheBuildAssistant->canMakeUnit(factory, t) != CANMAKE_OK)
			return FALSE;
		return keepAIProduction(factory, AIO_PRODUCE, t, nullptr, nullptr, 0.0f);
	}
	return pu->queueCreateUnit(t, pu->requestUniqueUnitID());
}

Bool aiQueueUpgrade(Object *building, const RA3UpgradeTemplate *u)
{
	RA3ProductionUpdate *pu = RA3ProductionUpdate::upgradeQueueOf(building);
	if (pu == nullptr || u == nullptr || !TheRA3UpgradeCenter)
		return FALSE;
	if (mayWait())
	{
		// (queueRA3Upgrade's own checks, none of which changes anything)
		Player *player = building->getControllingPlayer();
		if (player == nullptr || pu->canQueueRA3Upgrade(u) != CANMAKE_OK || pu->isRA3UpgradeInQueue(u) ||
		    !RA3ObjectExtension::canProduceUpgrade(building, u) || !u->allows(building))
			return FALSE;
		if (u->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER && (!TheRA3UpgradeCenter->canAffordUpgrade(player, u) ||
		    RA3Player::of(player)->hasRA3UpgradeComplete(u) || RA3Player::of(player)->hasRA3UpgradeInProduction(u)))
			return FALSE;
		if (u->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT && (RA3ObjectExtension::hasUpgrade(building, u) || !RA3ObjectExtension::affectedByUpgrade(building, u)))
			return FALSE;
		// (the same upgrade waiting already, here or, the player's, anywhere: as one in its queue; a building waiting to
		// be started in the yard's first queue: the yard's research waits for it, RA3ConstructionQueue::mainBusy)
		const RA3ConstructionQueue *cq = RA3ConstructionQueue::of(building);
		for (const AIOrder &o : s_aiOrders)
		{
			if (o.kind == AIO_RESEARCH && o.upgrade == u && (o.unit == building->getID() ||
			    (u->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER && o.player == player->getPlayerIndex())))
				return FALSE;
			Int slot = -1;
			if (cq != nullptr && o.kind == AIO_YARD_START && o.unit == building->getID() && o.thing != nullptr)
			{
				cq->whyNot(o.thing, &slot);
				if (slot == 0)
					return FALSE;
			}
		}
		return keepAIProduction(building, AIO_RESEARCH, nullptr, u, nullptr, 0.0f);
	}
	return pu->queueRA3Upgrade(u);
}

const char *aiYardStart(Object *yard, const ThingTemplate *t, Bool paidLater)
{
	RA3ConstructionQueue *cq = RA3ConstructionQueue::of(yard);
	if (cq == nullptr)
		return "no yard";
	if (mayWait())
	{
		Int slot = -1;
		if (const char *why = cq->whyNot(t, &slot))
			return why;
		// (a start waiting for the same queue, research waiting at the yard for its first queue: busy, as start would
		// find it then; the money of the player's starts waiting counted, as start takes it then)
		Player *player = yard->getControllingPlayer();
		UnsignedInt cost = player != nullptr ? (UnsignedInt)t->calcCostToBuild(player) : 0;
		for (const AIOrder &o : s_aiOrders)
		{
			if (o.kind == AIO_YARD_START && o.thing != nullptr && player != nullptr && o.player == player->getPlayerIndex())
				cost += (UnsignedInt)o.thing->calcCostToBuild(player);
			if (o.unit != yard->getID())
				continue;
			Int other = -1;
			if (o.kind == AIO_YARD_START && o.thing != nullptr)
				cq->whyNot(o.thing, &other);
			if ((o.kind == AIO_YARD_START && other == slot) || (o.kind == AIO_RESEARCH && slot == 0))
				return "busy: an order waits";
		}
		if (player != nullptr && !paidLater && cost > player->getMoney()->countMoney())
			return "not enough money";
		return keepAIProduction(yard, AIO_YARD_START, t, nullptr, nullptr, 0.0f) ? nullptr : "not kept";
	}
	return cq->start(t);
}

const char *aiYardPlace(Object *yard, const ThingTemplate *t, const Coord3D &pos, Real angle)
{
	RA3ConstructionQueue *cq = RA3ConstructionQueue::of(yard);
	if (cq == nullptr)
		return "no yard";
	if (mayWait())
	{
		// (place's own checks: built, the place free)
		if (cq->stateOf(t) != RA3ConstructionQueue::READY)
			return "not built yet";
		if (const char *why = cq->whyNotHere(t, pos, angle))
			return why;
		if (aiPendingAt(yard, t) > 0)
			return "an order waits";
		return keepAIProduction(yard, AIO_YARD_PLACE, t, nullptr, &pos, angle) ? nullptr : "not kept";
	}
	return cq->place(t, pos, angle, nullptr);
}

void aiYardCancel(Object *yard, const ThingTemplate *t)
{
	RA3ConstructionQueue *cq = RA3ConstructionQueue::of(yard);
	if (cq == nullptr)
		return;
	if (mayWait() && keepAIProduction(yard, AIO_YARD_CANCEL, t, nullptr, nullptr, 0.0f))
		return;
	cq->cancel(t);
}

Int aiPendingAt(const Object *producer, const ThingTemplate *t)
{
	Int n = 0;
	if (producer != nullptr)
		for (const AIOrder &o : s_aiOrders)
			if (o.kind >= AIO_PRODUCE && o.unit == producer->getID() &&
			    (t == nullptr || (o.thing != nullptr && o.thing->isEquivalentTo(t))))
				++n;
	return n;
}

Int aiPendingQueued(const Object *producer)
{
	Int n = 0;
	if (producer != nullptr)
		for (const AIOrder &o : s_aiOrders)
			if ((o.kind == AIO_PRODUCE || o.kind == AIO_RESEARCH) && o.unit == producer->getID())
				++n;
	return n;
}

const ThingTemplate *aiPendingThingAt(const Object *producer, Int n, Bool yardOnly)
{
	if (producer != nullptr)
		for (const AIOrder &o : s_aiOrders)
			if ((o.kind == AIO_YARD_START || (o.kind == AIO_PRODUCE && !yardOnly)) && o.unit == producer->getID() &&
			    o.thing != nullptr && n-- == 0)
				return o.thing;
	return nullptr;
}

void clearAIPlayerOrders()
{
	s_aiOrders.clear();
	s_selected.clear();
}

void aiGroupMove(const std::vector<ObjectID> &units, const Coord3D &to, const Player *by)
{
	giveGroupOrder(AIO_GROUP_MOVE, units, nullptr, &to, 0.0f, by);
}

void aiGroupForm(const std::vector<ObjectID> &units, const Coord3D &to, Real facing, const Player *by, Bool attack, Int formation)
{
	giveGroupOrder(AIO_GROUP_FORM, units, nullptr, &to, facing, by, (formation + 1) * 2 + (attack ? 1 : 0));
}

void aiSelected(const std::vector<ObjectID> &units, const Player *by)
{
	s_selected[by != nullptr ? by->getPlayerIndex() : -1] = units;
}

void aiGroupCollect(const std::vector<ObjectID> &units, const Object *crate, const Player *by)
{
	const Coord3D at = *crate->getPosition();
	giveGroupOrder(AIO_GROUP_COLLECT, units, crate, &at, 0.0f, by);
}

void aiGroupAttack(const std::vector<ObjectID> &units, const Object *target, const Player *by)
{
	giveGroupOrder(AIO_GROUP_ATTACK, units, target, nullptr, 0.0f, by);
}

void aiGroupReverse(const std::vector<ObjectID> &units, const Coord3D &to, const Player *by)
{
	giveGroupOrder(AIO_GROUP_REVERSE, units, nullptr, &to, 0.0f, by);
}

void aiGroupStop(const std::vector<ObjectID> &units, const Player *by)
{
	giveGroupOrder(AIO_GROUP_STOP, units, nullptr, nullptr, 0.0f, by);
}

void aiGroupDock(const std::vector<ObjectID> &units, const Object *dock, const Player *by)
{
	giveGroupOrder(AIO_GROUP_DOCK, units, dock, nullptr, 0.0f, by);
}

void aiGroupEnter(const std::vector<ObjectID> &units, const Object *target, const Player *by)
{
	giveGroupOrder(AIO_GROUP_ENTER, units, target, nullptr, 0.0f, by);
}

void runAIPlayerOrders()
{
	if (s_aiOrders.empty())
		return;
	std::vector<AIOrder> list;
	list.swap(s_aiOrders);
	s_aiOrdersRunning = TRUE;
	const Bool sourceOld = aiSourceOld();
	for (size_t i = 0; i < list.size(); ++i)
	{
		AIOrder o = list[i];
		if (o.kind >= AIO_GROUP_MOVE)
		{
			runGroupOrder(o);
			continue;
		}
		if (o.kind >= AIO_PRODUCE)
		{
			runAIProduction(o);	// (S-C2) the call itself
			continue;
		}
		if (o.kind >= AIO_POWER)
		{
			if (o.waits && isReplaced(list, i))
				continue;
			if (powerWaits(o))
			{
				o.waits = TRUE;
				s_aiOrders.push_back(o);	// (before what is given till the next run)
				continue;
			}
			runAIPower(o);	// (item 2b) the module's call (the source: the ability's own)
			continue;
		}
		if (!sourceOld)
			o.source = CMD_FROM_PLAYER;	// (item 2) the player's source for every kind the list holds (4F23E0, E1: 0 in every case that tells units)
		Object *unit = TheGameLogic->findObjectByID(o.unit);
		AIUpdateInterface *ai = unit != nullptr ? unit->getAI() : nullptr;
		if (ai == nullptr)
			continue;
		Object *target = nullptr;
		if (o.target != INVALID_ID)
		{
			target = TheGameLogic->findObjectByID(o.target);
			if (target == nullptr)
				continue;
		}
		switch (o.kind)
		{
		case AIO_IDLE: aiIdle(ai, ORIGIN_AI_PLAYER, o.source); break;
		case AIO_BUSY: aiBusy(ai, ORIGIN_AI_PLAYER, o.source); break;
		case AIO_MOVE: aiMoveToPosition(ai, ORIGIN_AI_PLAYER, &o.pos, o.source); break;
		case AIO_MOVE_EVACUATE: aiMoveToAndEvacuate(ai, ORIGIN_AI_PLAYER, &o.pos, o.source); break;
		case AIO_ATTACK: if (target != nullptr) aiAttackObject(ai, ORIGIN_AI_PLAYER, target, o.arg, o.source); break;
		case AIO_ATTACK_MOVE: aiAttackMoveToPosition(ai, ORIGIN_AI_PLAYER, &o.pos, o.arg, o.source); break;
		case AIO_HUNT: aiHuntOld(ai, ORIGIN_AI_PLAYER, o.source); break;
		case AIO_ENTER: if (target != nullptr) aiEnter(ai, ORIGIN_AI_PLAYER, target, o.source); break;
		case AIO_EXIT: aiExit(ai, ORIGIN_AI_PLAYER, target, o.source); break;
		case AIO_EXIT_INSTANTLY: aiExitInstantly(ai, ORIGIN_AI_PLAYER, target, o.source); break;
		case AIO_EVACUATE: aiEvacuate(ai, ORIGIN_AI_PLAYER, o.arg != 0, o.source); break;
		case AIO_GUARD: aiGuardPosition(ai, ORIGIN_AI_PLAYER, &o.pos, (GuardMode)o.arg, o.source); break;
		case AIO_FACE: aiFacePosition(ai, ORIGIN_AI_PLAYER, &o.pos, o.source); break;
		default: break;
		}
	}
	s_aiOrdersRunning = FALSE;
}

void crcAIPlayerOrders(Xfer *xfer, Int playerIndex)
{
	if (s_aiOrders.empty() || !aiOrderListOn())
		return;
	for (size_t i = 0; i < s_aiOrders.size(); ++i)
	{
		AIOrder o = s_aiOrders[i];
		if (o.player != playerIndex)
			continue;
		xfer->xferInt(&o.kind);
		xfer->xferObjectID(&o.unit);
		xfer->xferObjectID(&o.target);
		xfer->xferReal(&o.pos.x);
		xfer->xferReal(&o.pos.y);
		xfer->xferReal(&o.pos.z);
		xfer->xferInt(&o.arg);
		Int src = (Int)o.source;
		xfer->xferInt(&src);
		for (ObjectID &id : o.group)
			xfer->xferObjectID(&id);
		if (o.kind >= AIO_POWER)	// (item 2b) a power order's angle and options too (its power's ID: arg)
		{
			xfer->xferReal(&o.angle);
			xfer->xferUnsignedInt(&o.options);
			// (rules 4, E149 12-05) the places after the first (none: as before)
			if (!o.more.empty())
			{
				UnsignedInt n = static_cast<UnsignedInt>(o.more.size());
				xfer->xferUnsignedInt(&n);
				for (Coord3D &m : o.more)
				{
					xfer->xferReal(&m.x);
					xfer->xferReal(&m.y);
					xfer->xferReal(&m.z);
				}
			}
		}
	}
}

void aiIdle(AIUpdateInterface *ai, Origin origin, CommandSourceType cmdSource)
{
	if (keepAIOrder(ai, origin, AIO_IDLE, nullptr, nullptr, 0, cmdSource))
		return;
	logOrder(ai, origin, "idle", cmdSource);
	const ModuleOrder moduleOrder(origin);
	ai->aiIdle(cmdSource);
}

void aiBusy(AIUpdateInterface *ai, Origin origin, CommandSourceType cmdSource)
{
	if (keepAIOrder(ai, origin, AIO_BUSY, nullptr, nullptr, 0, cmdSource))
		return;
	logOrder(ai, origin, "busy", cmdSource);
	const ModuleOrder moduleOrder(origin);
	ai->aiBusy(cmdSource);
}

Bool aiDoSpecialPower(AIUpdateInterface *ai, Origin origin, UnsignedInt powerID, Object *goal, CommandSourceType cmdSource)
{
	SageMachine *machine = dynamic_cast<SageMachine *>(ai->getRootStateMachine());
	if (machine == nullptr)
		return FALSE;
	const StateID root = machine->rootForCommand(SageFsm::CMD_SPECIAL_POWER);
	if (root == INVALID_STATE_ID || !machine->isNative(root))
		return FALSE;
	logOrder(ai, origin, "special power (96)", cmdSource);
	// CustomSageEngine (rules 4, Route 1 R1-4 12-19: ABILITY_POST_TARGET_EXACT; E268-D5 / E268-IDA-1: 787500 lines 1039-1048 + 7F56E0, E2)
	// 787500 clears the target on every non-AI order (0x55..0x57 included); 96's entry 7F56E0 writes goal back unless DO_NOT_REACQUIRE_TARGET
	if (!givingModuleOrder() && cmdSource != CMD_FROM_AI && RA3Weapon::ra3AbilityPostTargetExactOn() && RA3Weapon::ra3PreFireCmdClearOn())
	{
		const RA3SpecialPowerTemplate *sp = (powerID != 0 && TheRA3SpecialPowerStore != nullptr)
			? TheRA3SpecialPowerStore->findSpecialPowerTemplateByID(powerID) : nullptr;
		Object *assigned = (goal != nullptr && !(sp != nullptr && sp->ra3DoNotReacquireTarget())) ? goal : nullptr;
		if (RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI(ai))
			ra3Ai->ra3NoteSpecialPowerOrder(assigned, cmdSource);
	}
	const ModuleOrder moduleOrder(origin);
	// (71B6C0, 787EC0, E1) the order does not say what the ability is used on: the unit keeps in mind whatever it was attacking, and has that again as
	// 96 begins (7F56E0; none for a power with DO_NOT_REACQUIRE_TARGET). CSE_RA3_ABILITY_OWN_TARGET_OLD=1: the ability's object
	if (!Sage::tiberiumGame() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_ABILITY_OWN_TARGET_OLD")))
		goal = RA3AIUpdateInterface::fromAI(ai)->ra3ChosenTarget();
	// 787EC0: vt+56 / 76D500 / vt+60 (the goal), 6018B0 (machine+112), AI+0x50, setState(96)
	SageStateKernel::forgetPoint(*machine);
	machine->setGoalObject(goal);
	SageFsm::setCommandArg((Int)powerID);
	ai->friend_setLastCommandSource(cmdSource);
	machine->enterGameState(root);
	SageFsm::takeCommandArg();	// (none left if the state was not entered)
	// (787500, 755AF0, 6EFC50, E1) what stands in the way of an order does nothing to this one: it always comes from the AI (source 2, 71B6C0), so it is
	// taken from any that lives and clears no target; it names no object and no place, so it is never the same as the last. It is remembered as passed.
	// (Whether it has to wait was asked before: RA3AIUpdateInterface::ra3KeepPowerState)
	if (RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI(ai))
		ra3Ai->ra3DupNote85();
	return TRUE;
}

void aiMoveToPosition(AIUpdateInterface *ai, Origin origin, const Coord3D *pos, CommandSourceType cmdSource)
{
	if (keepAIOrder(ai, origin, AIO_MOVE, nullptr, pos, 0, cmdSource))
		return;
	logOrder(ai, origin, "move", cmdSource);
	const ModuleOrder moduleOrder(origin);
	ai->aiMoveToPosition(pos, cmdSource);
}

// CustomSageEngine (rules 4, E269 12-16, the fifth cycle's no. 5: RAM_MOVE_OBJECT): see the header. Not kept in the AI player's list (a module's)
void aiMoveToObject(AIUpdateInterface *ai, Origin origin, Object *obj, CommandSourceType cmdSource)
{
	logOrder(ai, origin, "move to object", cmdSource);
	const ModuleOrder moduleOrder(origin);
	ai->aiMoveToObject(obj, cmdSource);
}

void aiAbilityApproach(AIUpdateInterface *ai, const Coord3D *pos, CommandSourceType cmdSource)
{
	logOrder(ai, ORIGIN_ABILITY, "move", cmdSource);
	const ModuleOrder moduleOrder(ORIGIN_ABILITY);
	++s_abilityApproach;
	ai->aiMoveToPosition(pos, cmdSource);
	--s_abilityApproach;
}

void aiAbilityApproachSpot(AIUpdateInterface *ai, const Coord3D *spot, CommandSourceType cmdSource)
{
	++s_abilitySpot;
	aiAbilityApproach(ai, spot, cmdSource);
	--s_abilitySpot;
}

void aiMoveToAndEvacuate(AIUpdateInterface *ai, Origin origin, const Coord3D *pos, CommandSourceType cmdSource)
{
	if (keepAIOrder(ai, origin, AIO_MOVE_EVACUATE, nullptr, pos, 0, cmdSource))
		return;
	logOrder(ai, origin, "move_evacuate", cmdSource);
	const ModuleOrder moduleOrder(origin);
	ai->aiMoveToAndEvacuate(pos, cmdSource);
}

void aiAttackObject(AIUpdateInterface *ai, Origin origin, Object *victim, Int maxShotsToFire, CommandSourceType cmdSource)
{
	if (victim != nullptr && keepAIOrder(ai, origin, AIO_ATTACK, victim, nullptr, maxShotsToFire, cmdSource))
		return;
	logOrder(ai, origin, "attack", cmdSource, victim);
	const ModuleOrder moduleOrder(origin);
	ai->aiAttackObject(victim, maxShotsToFire, cmdSource);
}

void aiAttackMoveToPosition(AIUpdateInterface *ai, Origin origin, const Coord3D *pos, Int maxShotsToFire,
	CommandSourceType cmdSource)
{
	if (keepAIOrder(ai, origin, AIO_ATTACK_MOVE, nullptr, pos, maxShotsToFire, cmdSource))
		return;
	logOrder(ai, origin, "attack_move", cmdSource);
	const ModuleOrder moduleOrder(origin);
	ai->aiAttackMoveToPosition(pos, maxShotsToFire, cmdSource);
}

/// (the switches of ra3OldHunt alone)
void aiHuntOld(AIUpdateInterface *ai, Origin origin, CommandSourceType cmdSource)
{
	if (keepAIOrder(ai, origin, AIO_HUNT, nullptr, nullptr, 0, cmdSource))
		return;
	logOrder(ai, origin, "hunt", cmdSource);
	const ModuleOrder moduleOrder(origin);
	if (RA3AIUpdateInterface *its = RA3AIUpdateInterface::fromAI(ai))
		its->ra3OldHunt(cmdSource);
}

void aiEnter(AIUpdateInterface *ai, Origin origin, Object *obj, CommandSourceType cmdSource)
{
	if (obj != nullptr && keepAIOrder(ai, origin, AIO_ENTER, obj, nullptr, 0, cmdSource))
		return;
	logOrder(ai, origin, "enter", cmdSource, obj);
	const ModuleOrder moduleOrder(origin);
	ai->aiEnter(obj, cmdSource);
}

void aiExit(AIUpdateInterface *ai, Origin origin, Object *objectToExit, CommandSourceType cmdSource)
{
	if (objectToExit != nullptr && keepAIOrder(ai, origin, AIO_EXIT, objectToExit, nullptr, 0, cmdSource))
		return;
	logOrder(ai, origin, "exit", cmdSource, objectToExit);
	const ModuleOrder moduleOrder(origin);
	ai->aiExit(objectToExit, cmdSource);
}

void aiExitInstantly(AIUpdateInterface *ai, Origin origin, Object *objectToExit, CommandSourceType cmdSource)
{
	if (objectToExit != nullptr && keepAIOrder(ai, origin, AIO_EXIT_INSTANTLY, objectToExit, nullptr, 0, cmdSource))
		return;
	logOrder(ai, origin, "exit_instantly", cmdSource, objectToExit);
	const ModuleOrder moduleOrder(origin);
	ai->aiExitInstantly(objectToExit, cmdSource);
}

void aiEvacuate(AIUpdateInterface *ai, Origin origin, Bool exposeStealthUnits, CommandSourceType cmdSource)
{
	if (keepAIOrder(ai, origin, AIO_EVACUATE, nullptr, nullptr, exposeStealthUnits ? 1 : 0, cmdSource))
		return;
	logOrder(ai, origin, "evacuate", cmdSource);
	const ModuleOrder moduleOrder(origin);
	// (883700, E1) the computer player's is a player's: messages 501 and 524, and 4F23E0's 524 is 82CFC0. CSE_RA3_AI_LETS_OUT_OLD=1: command 0x1A
	// to the unit itself, but what flies goes down first
	if (origin == ORIGIN_AI_PLAYER && Sage::isRedAlert3Family() && RA3GroupOrders::evacuatesOwn() &&
		RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_AI_LETS_OUT_OLD")))
	{
		RA3GroupOrders::evacuate(std::vector<ObjectID>(1, ObjectOfModule::get(ai)->getID()), CMD_FROM_PLAYER);
		return;
	}
	if (origin == ORIGIN_AI_PLAYER && RA3JetAIUpdate::ra3LetOutBelow(ai, cmdSource))
		return;
	ai->aiEvacuate(exposeStealthUnits, cmdSource);
}

void aiGuardPosition(AIUpdateInterface *ai, Origin origin, const Coord3D *pos, GuardMode guardMode,
	CommandSourceType cmdSource)
{
	if (keepAIOrder(ai, origin, AIO_GUARD, nullptr, pos, (Int)guardMode, cmdSource))
		return;
	logOrder(ai, origin, "guard", cmdSource);
	const ModuleOrder moduleOrder(origin);
	ai->aiGuardPosition(pos, guardMode, cmdSource);
}

void aiFacePosition(AIUpdateInterface *ai, Origin origin, const Coord3D *pos, CommandSourceType cmdSource)
{
	if (keepAIOrder(ai, origin, AIO_FACE, nullptr, pos, 0, cmdSource))
		return;
	logOrder(ai, origin, "face", cmdSource);
	const ModuleOrder moduleOrder(origin);
	ai->aiFacePosition(pos, cmdSource);
}

}
