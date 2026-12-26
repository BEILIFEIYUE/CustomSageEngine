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

// RA3Commands.cpp -- OpenCNC (Red Alert 3, R7.5): see RA3Commands.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameLogic/RA3Commands.h"

#include "Common/BuildAssistant.h"
#include "Common/LogicSwitch.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/Recorder.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3PlayerTech.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3StoreObjectsSpecialPower.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/RA3ProductionUpdate.h"
#include "GameLogic/Module/RA3QueueProductionExitUpdate.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3RepairUpdate.h"
#include "GameLogic/Module/RA3StancesBehavior.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"	// OpenCNC (rules 4, E256 12-14, CANCEL_ABILITY_CMD) ra3CancelForPress
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"	// (E256 12-14, CANCEL_ABILITY_CMD)
#include "GameLogic/Module/RA3WeaponStatuses.h"	// (E256 12-14, CANCEL_ABILITY_CMD) 77 / 93
#include "GameLogic/RA3Scripts.h"
#include "Common/RA3OriginalReplay.h"	// (rules 4, E114 11-30: an original replay plays)
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <cstdio>

namespace
{

void (*g_log)(const char *text) = nullptr;
Int g_sender = -1;   // (test9) setSender: the player index messages are posted for (-1: the local player)

/// OpenCNC (rules 4, E256 12-14, the fourth cycle's no. 6 CANCEL_ABILITY_CMD; R51-18 = R51B-63 / -64, r51_result_B-cont2 18-2 (b): 510's
/// record 81D5E0 calls 727AC0 at 81D84A / 81D932 / 81D96C once the new power is good for the unit (838460 / 838500 / 838540: 7D9910 /
/// 7D9C50 / 7D9DB0, our checks of MSG_RA3_POWER before this), then 717930 / 7178D0 / 7178A0 -> 7176C0, the disabled gate; R51B-54: with
/// 77 / 93 (or AI+1094) on it returns first, E2 order + E1) a power's command found good for o: what of its abilities is in its unpacking ..
/// packing up called off first (727AC0 -> 6F6040: RA3SpecialAbilityUpdate::ra3CancelForFreeze and RA3ToggleAbilityUpdate::
/// ra3FlowCancelForFreeze, the cold's and the throw's own call off), before the gate (a press the gate refuses has called off all the same:
/// the original's quirk). Not with 77 / 93 on (ours keeps the order: ra3KeepPowerOrder). The multi-place command (562 with the player's
/// group, a7 = 0, 80520A) too. (E274 12-18, R52-17 / R52-72, E2 + E1: AI+1094 is PREVENT_PLAYER_COMMANDS, unused on skirmish abilities;
/// 81D5E0 retries queued records without calling 727AC0 until good -- E256-D3 / D13 promoted final; one pass in module order, the toggles in
/// ra3CancelForFreeze's: see ra3CancelAbilities).
/// GGC_RA3_CANCEL_ABILITY_CMD_OLD=1: none, as before
void ra3CancelForPress(Object *o)
{
	if (o == nullptr || !RA3SpecialAbilityUpdate::ra3CancelCmdOn())
		return;
	static const Int ignoreAI = RA3WeaponStatuses::statusIndex("IGNORE_AI_COMMAND");
	static const Int leaving = RA3WeaponStatuses::statusIndex("IS_LEAVING_FACTORY");
	if ((ignoreAI >= 0 && RA3WeaponStatuses::isOn(o, ignoreAI)) || (leaving >= 0 && RA3WeaponStatuses::isOn(o, leaving)))
		return;
	const Bool sa = RA3SpecialAbilityUpdate::ra3CancelForFreeze(o);
	const Bool tg = RA3ToggleAbilityUpdate::ra3FlowCancelForFreeze(o);
	static const bool tell = getenv("GGC_RA3_ABILITY") && getenv("GGC_RA3_ABILITY")[0] == '1';
	if (tell && (sa || tg))
		fprintf(stderr, "[ra3ability] frame %u %s %u: called off by a power's command (727AC0):%s%s\n", TheGameLogic->getFrame(),
			o->getTemplate()->getName().str(), (unsigned)o->getID(), sa ? " ability" : "", tg ? " toggle" : "");
}

/// a command not carried out, and why
void refused(const GameMessage *msg, const char *what, const char *why)
{
	char text[256];
	snprintf(text, sizeof(text), "%s %s refused: %s", msg->getCommandAsString(), what, why);
	DEBUG_LOG(("RA3Commands: %s", text));
	// (2026-10-30) GGC_RA3_CMD_LOG=1: on stderr too
	static const bool toStderr = getenv("GGC_RA3_CMD_LOG") && getenv("GGC_RA3_CMD_LOG")[0] == '1';
	if (toStderr)
	{
		fprintf(stderr, "[ra3cmd] frame %u: %s\n", TheGameLogic ? TheGameLogic->getFrame() : 0u, text);
		fflush(stderr);
	}
	if (g_log)
		g_log(text);
}

/// the object an argument names, if the player controls it and it is alive
Object *ownObject(GameMessage *msg, Int index, Player *player)
{
	Object *o = TheGameLogic->findObjectByID(msg->getArgument(index)->objectID);
	return o && !o->isEffectivelyDead() && o->getControllingPlayer() == player ? o : nullptr;
}

const ThingTemplate *templateArg(GameMessage *msg, Int index)
{
	const Int id = msg->getArgument(index)->integer;
	return id ? TheThingFactory->findByTemplateID(static_cast<UnsignedShort>(id)) : nullptr;
}

const RA3UpgradeTemplate *upgradeArg(GameMessage *msg, Int index)
{
	const Int key = msg->getArgument(index)->integer;
	return (key && TheRA3UpgradeCenter) ? TheRA3UpgradeCenter->findUpgradeByKey(static_cast<NameKeyType>(key)) : nullptr;
}

const char *nameOf(const ThingTemplate *t)
{
	return t ? t->getName().str() : "?";
}

GameMessage *post(GameMessage::Type type)
{
	// (a replay being played back brings the player's commands itself)
	if (!TheMessageStream || (TheRecorder && TheRecorder->isPlaybackMode()))
		return nullptr;
	GameMessage *msg = TheMessageStream->appendMessage(type);
	if (msg && g_sender >= 0)
		msg->friend_setPlayerIndex(g_sender);
	return msg;
}

ObjectID idOf(const Object *o)
{
	return o ? o->getID() : INVALID_ID;
}

Int templateIdOf(const ThingTemplate *t)
{
	return t ? static_cast<Int>(t->getTemplateID()) : 0;
}

Int upgradeKeyOf(const RA3UpgradeTemplate *u)
{
	return u ? static_cast<Int>(u->getUpgradeNameKey()) : 0;
}

} // namespace

//-------------------------------------------------------------------------------------------------
void RA3Commands::setLog(void (*log)(const char *text))
{
	g_log = log;
}

void RA3Commands::setSender(Int playerIndex)
{
	g_sender = playerIndex;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Commands::execute(GameMessage *msg, Player *player)
{
	static const Int ARGUMENTS[] = {
		2,	// MSG_RA3_CONSTRUCT
		2,	// MSG_RA3_CANCEL_CONSTRUCT
		4,	// MSG_RA3_PLACE
		4,	// MSG_RA3_PLACE_LINE
		4,	// MSG_RA3_HOLD
		3,	// MSG_RA3_PRODUCE
		2,	// MSG_RA3_CANCEL_PRODUCE
		2,	// MSG_RA3_RESEARCH
		2,	// MSG_RA3_CANCEL_RESEARCH
		1,	// MSG_RA3_SELL
		1,	// MSG_RA3_REPAIR
		1,	// MSG_RA3_STANCE
		6,	// MSG_RA3_POWER
		2,	// MSG_RA3_RALLY
	};
	const Int type = static_cast<Int>(msg->getType());
	if (!player || type < GameMessage::MSG_RA3_CONSTRUCT || type > GameMessage::MSG_RA3_RALLY)
		return FALSE;
	if (msg->getArgumentCount() < ARGUMENTS[type - GameMessage::MSG_RA3_CONSTRUCT])
	{
		refused(msg, "", "too few arguments");
		return FALSE;
	}
	if (msg->getType() == GameMessage::MSG_RA3_STANCE)
	{
		const Int stance = msg->getArgument(0)->integer;
		Int set = 0;
		for (Int i = 1; i < msg->getArgumentCount(); ++i)
		{
			Object *o = ownObject(msg, i, player);
			if (!o)
				continue;
			RA3StancesBehavior *sb = RA3StancesBehavior::of(o);
			if (sb ? sb->setStance(stance) : (o->getAI() != nullptr))
			{
				if (!sb)
					RA3AIUpdateInterface::fromAI(o->getAI())->ra3OrderStance(stance);
				++set;
			}
		}
		if (!set)
			refused(msg, "", "none of them can take that stance");
		return set > 0;
	}

	Object *o = ownObject(msg, 0, player);
	if (!o && msg->getType() == GameMessage::MSG_RA3_REPAIR && RA3Commands::repairsAllies())
		o = TheGameLogic->findObjectByID(msg->getArgument(0)->objectID);		// (552: whoever's it is)
	if (!o)
	{
		refused(msg, "", "not an object of the player's");
		return FALSE;
	}
	const char *why = nullptr;
	const char *what = "";
	AsciiString powerName;	// (what points into it)
	switch (msg->getType())
	{
		case GameMessage::MSG_RA3_CONSTRUCT:
		case GameMessage::MSG_RA3_CANCEL_CONSTRUCT:
		{
			const ThingTemplate *t = templateArg(msg, 1);
			RA3ConstructionQueue *cq = RA3ConstructionQueue::of(o);
			what = nameOf(t);
			why = !cq ? "not a construction yard" : !t ? "no such object"
			    : msg->getType() == GameMessage::MSG_RA3_CONSTRUCT ? cq->ra3LeftClick(t) : cq->cancel(t);	// (E134: the left click, 757AD0 first)
			break;
		}
		case GameMessage::MSG_RA3_PLACE:
		{
			const ThingTemplate *t = templateArg(msg, 1);
			RA3ConstructionQueue *cq = RA3ConstructionQueue::of(o);
			Coord3D at = msg->getArgument(2)->location;
			at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
			Object *placed = nullptr;
			what = nameOf(t);
			why = !cq ? "not a construction yard" : !t ? "no such object" : cq->place(t, at, msg->getArgument(3)->real, &placed);
			break;
		}
		case GameMessage::MSG_RA3_PLACE_LINE:
		{
			const ThingTemplate *t = templateArg(msg, 1);
			RA3ConstructionQueue *cq = RA3ConstructionQueue::of(o);
			Coord3D from = msg->getArgument(2)->location;
			Coord3D to = msg->getArgument(3)->location;
			from.z = TheTerrainLogic->getGroundHeight(from.x, from.y);
			to.z = TheTerrainLogic->getGroundHeight(to.x, to.y);
			Object *first = nullptr;
			Int count = 0;
			what = nameOf(t);
			why = !cq ? "not a construction yard" : !t ? "no such object" : cq->placeLine(t, from, to, &first, &count);
			break;
		}
		case GameMessage::MSG_RA3_HOLD:
		{
			// (rules 4, E90 11-29, R42C-9b) a unit: the original's right click (ProductionUpdate::ra3Hold: every one of them not
			// done on hold, or, none left to hold, the last of them taken off); going on: every one of them
			const ThingTemplate *t = templateArg(msg, 1);
			const RA3UpgradeTemplate *u = upgradeArg(msg, 2);
			const Bool onHold = msg->getArgument(3)->boolean;
			RA3ConstructionQueue *cq = RA3ConstructionQueue::of(o);
			ProductionUpdateInterface *pu = o->getProductionUpdateInterface();
			what = t ? nameOf(t) : u ? u->getUpgradeName().str() : "?";
			why = !t && !u ? "no such object or upgrade"
			    : cq && t && cq->stateOf(t) != RA3ConstructionQueue::NONE ? cq->hold(t, onHold)
			    : pu ? RA3ProductionUpdate::hold(pu, t, u, onHold) : "it makes nothing";
			break;
		}
		case GameMessage::MSG_RA3_PRODUCE:
		{
			// as the unit's button: what its command set makes, the prerequisites, the money, the queue (asked for when
			// it is full anyway: the factory says so)
			const ThingTemplate *t = templateArg(msg, 1);
			ProductionUpdateInterface *pu = o->getProductionUpdateInterface();
			Int count = msg->getArgument(2)->integer;
			what = nameOf(t);
			if (!t || !pu)
			{
				why = !t ? "no such object" : "not a factory";
				break;
			}
			// Retail RA3 1.12 IDA:
			// - BuildButton::onLeftClick (0x00AB72A0 -> 0x00ABFCF0 -> 0x00ABBB10(this, 1) -> 0x00AB75D0 msg 517):
			//   1) 0x00AB4BA0 checks if any entry of `t` is on hold; if so, calls 0x00AB75D0(this, 0) -> 0x00757C10 -> 0x00757AD0
			//      (unholds paused entries and queues 0 extra units).
			//   2) If t->isKindOf(KINDOF_STRUCTURE) ((+216 & 0x800000) != 0), forces batch flag a2 = 0 (count = 1).
			//   3) ProductionUpdate::queueProduction (0x006DA800) loops up to QuantityModifier (+8 = 5) while canQueueCreateUnit
			//      (0x00771E30) / BuildAssistant::canMakeUnit (MaxSimultaneousOfType, pad capacity, MaxQueueEntries) succeeds.
			const char *shiftOldEnv = GGC_LOGIC_ENV("GGC_RA3_SHIFT_PRODUCE_FIVE_OLD");
			if ((shiftOldEnv != nullptr && shiftOldEnv[0] == '1') || t->isKindOf(KINDOF_STRUCTURE))
			{
				if (count > 1)
					count = 1;
			}
			// (rules 4, E90 11-29, R42C-9b; 757C10 -> 757AD0, E2) as the original's left click: every one of them on hold there
			// goes on first; any did, none more queued (ProductionUpdate::ra3HoldByType; GGC_RA3_PROD_HOLD_SKIP_OLD=1: queued as
			// before)
			if (RA3ProductionUpdate::holdByType() && RA3ProductionUpdate::hold(pu, t, nullptr, FALSE) == nullptr)
				break;
			Int queued = 0;
			for (Int k = 0; k < count && k < 99; ++k)
			{
				const CanMakeType can = TheBuildAssistant->canMakeUnit(o, t);
				if (can != CANMAKE_OK)
				{
					if (queued == 0)
					{
						static const char *const CAN[] = {"ok", "no command or prerequisite", "no money", "factory disabled",
						                                  "queue full", "no parking place", "as many as allowed"};
						why = static_cast<unsigned>(can) < 7 ? CAN[can] : "it cannot";
						if (can == CANMAKE_QUEUE_FULL)
							pu->queueCreateUnit(t, pu->requestUniqueUnitID());
					}
					break;
				}
				pu->queueCreateUnit(t, pu->requestUniqueUnitID());
				++queued;
			}
			break;
		}
		case GameMessage::MSG_RA3_CANCEL_PRODUCE:
		{
			// Retail RA3 1.12 BuildButton::onRightClick (0x00AB7310 -> 0x00ABBA00 -> 0x00AB7570(this, 1) -> 0x006DA780):
			// Shift+Right-click cancels up to QuantityModifier (5) queued entries of `t` from the tail.
			const ThingTemplate *t = templateArg(msg, 1);
			ProductionUpdateInterface *pu = o->getProductionUpdateInterface();
			Int count = msg->getArgumentCount() >= 3 ? msg->getArgument(2)->integer : 1;
			const char *shiftOldEnv = GGC_LOGIC_ENV("GGC_RA3_SHIFT_PRODUCE_FIVE_OLD");
			if (count < 1 || (shiftOldEnv != nullptr && shiftOldEnv[0] == '1'))
				count = 1;
			what = nameOf(t);
			if (!pu || !t)
			{
				why = !pu ? "not a factory" : "no such object";
				break;
			}
			Int cancelled = 0;
			for (Int k = 0; k < count && k < 99; ++k)
			{
				const ProductionEntry *last = nullptr;
				for (const ProductionEntry *e = pu->firstProduction(); e; e = pu->nextProduction(e))
					if (e->getProductionType() == PRODUCTION_UNIT && e->getProductionObject() == t)
						last = e;
				if (!last)
				{
					if (cancelled == 0)
						why = "none of them queued";
					break;
				}
				if (!pu->cancelUnitCreate(last->getProductionID()))
				{
					if (cancelled == 0)
						why = "it cannot";
					break;
				}
				++cancelled;
			}
			break;
		}
		case GameMessage::MSG_RA3_RESEARCH:
		{
			// as the upgrade's button: in its command set, the money, not had yet; a construction yard: its main queue
			// free
			const RA3UpgradeTemplate *u = upgradeArg(msg, 1);
			RA3ProductionUpdate *pu = RA3ProductionUpdate::of(o);
			const RA3ConstructionQueue *cq = RA3ConstructionQueue::of(o);
			what = u ? u->getUpgradeName().str() : "?";
			// (rules 4, E83 11-29, UG-1) not the money when it is paid for as it is made (ProductionUpdate::ra3UpgradePaysAsBuilt;
			// GGC_RA3_UPGRADE_PAY_OLD=1: as before)
			why = !u ? "no such upgrade" : !pu ? "it researches nothing" : !RA3ObjectExtension::canProduceUpgrade(o, u) ? "no button for it"
			    : (RA3Scripts::hasRA3Scripts() && !RA3Scripts::isUpgradeAllowedForPlayer(player, u)) ? "disallowed by script"
			    : !RA3ProductionUpdate::upgradePaysAsBuilt(o) && u->calcCostToBuild(player) > player->getMoney()->countMoney() ? "not enough money"
			    : cq && cq->mainBusy() ? "its queue is busy building" : !pu->queueRA3Upgrade(u) ? "cannot queue it" : nullptr;
			break;
		}
		case GameMessage::MSG_RA3_CANCEL_RESEARCH:
		{
			const RA3UpgradeTemplate *u = upgradeArg(msg, 1);
			RA3ProductionUpdate *pu = RA3ProductionUpdate::of(o);
			what = u ? u->getUpgradeName().str() : "?";
			why = !u ? "no such upgrade" : !pu ? "it researches nothing" : pu->cancelRA3Upgrade(u) ? nullptr : "not being researched";
			break;
		}
		case GameMessage::MSG_RA3_SELL:
			what = nameOf(o->getTemplate());
			if (!o->isKindOf(KINDOF_STRUCTURE))
				why = "not a building";
			else if (!TheBuildAssistant->isSellable(o))
				why = "not to be sold (NOT_SELLABLE: BuildAssistant::isSellable)";
			else
				TheBuildAssistant->sellObject(o);
			break;
		case GameMessage::MSG_RA3_REPAIR:
		{
			RA3RepairUpdate *ru = RA3RepairUpdate::of(o);
			what = nameOf(o->getTemplate());
			why = !ru ? "it cannot repair itself" : ru->toggle(player);
			break;
		}
		case GameMessage::MSG_RA3_POWER:
		{
			// as its button: the protocol it needs bought, the power ready (Generals' MSG_DO_SPECIAL_POWER* take only
			// Generals' kinds of powers)
			const RA3SpecialPowerTemplate *sp = TheRA3SpecialPowerStore
				? TheRA3SpecialPowerStore->findSpecialPowerTemplateByID(static_cast<UnsignedInt>(msg->getArgument(1)->integer))
				: nullptr;
			const Int mode = msg->getArgument(2)->integer;
			if (mode == -1)
			{
				RA3SpecialPowerModule *spm = sp ? RA3ObjectExtension::specialPowerModule(o, sp) : nullptr;
				what = sp ? sp->getName().str() : "?";
				if (!sp || !spm)
					why = !sp ? "no such power" : "it has not got it";
				else if (RA3StoreObjectsSpecialPower *storeSp = dynamic_cast<RA3StoreObjectsSpecialPower *>(spm))
					storeSp->ra3Refund();
				break;
			}
			Coord3D at = msg->getArgument(3)->location;
			Object *target = mode == 2 ? TheGameLogic->findObjectByID(msg->getArgument(4)->objectID) : nullptr;
			const Real angle = msg->getArgument(5)->real;
			std::vector<Coord3D> more;
			extraPoints(msg, more);
			const Bool points = mode == 1 && !more.empty() && RA3SpecialPowerModule::ra3PathLineOn();
			const Bool unchecked = mode == 1 && !more.empty() && RA3SpecialPowerModule::ra3PointsUncheckedOn();
			{
				static const bool tell = getenv("GGC_RA3_CMD_LOG") && getenv("GGC_RA3_CMD_LOG")[0] == '1';
				if (tell && !more.empty())
					fprintf(stderr, "[ra3cmd] frame %u: power %u: %u more places after %.0f %.0f (BTN-2: %s)\n",
							TheGameLogic ? TheGameLogic->getFrame() : 0u, (unsigned)msg->getArgument(1)->integer, (unsigned)more.size(), at.x, at.y,
							points ? "all to the power" : "not used yet");
			}
			RA3SpecialPowerModule *spm = sp ? RA3ObjectExtension::specialPowerModule(o, sp) : nullptr;
			if (sp)
				powerName = sp->getName();
			what = sp ? powerName.str() : "?";
			why = !sp ? "no such power" : !spm ? "it has not got it"
			    : (RA3Scripts::hasRA3Scripts() && RA3Scripts::specialPowerAvailabilityForPlayer(player, powerName.str()) != RA3Scripts::POWER_AVAIL_AVAILABLE) ? "power locked by script"
			    : !sp->playerTechAllows(player) ? "its protocol not bought"
			    : !spm->isReady() ? "not ready" : mode == 2 && (!target || target->isEffectivelyDead()) ? "no such target"
			    // OpenCNC (rules 4, MC-1 L1) its GameDependency's other fields (RA3SpecialPowerTemplate::ra3DepAllows)
			    : !sp->ra3DepAllows(o) ? "its GameDependency's conditions"
			    // (R11.2 (7)) its conditions: its own statuses (PreventConditions, RequiredConditions), its target's
			    : !sp->ra3UserAllows(o) ? "not in its state" : !sp->ra3TargetAllows(target) ? "not on its target's state" : nullptr;
			if (!why)
			{
				Coord3D place = at;
				if (mode == 1)
					place.z = TheTerrainLogic->getGroundHeight(place.x, place.y);
				const char *invalid = nullptr;
				const Bool original = RA3OriginalReplay::active();
				if (!RA3SpecialPowerModule::ra3TargetValid(o, sp, mode == 1 ? &place : nullptr, mode == 2 ? target : nullptr, &invalid, unchecked, angle))
				{
					if (original)
						fprintf(stderr, "[ra3power] frame %u: would refuse %s: %s (an original replay's command: carried out)\n",
								TheGameLogic ? TheGameLogic->getFrame() : 0u, powerName.str(), invalid ? invalid : "?");
					else
						why = invalid ? invalid : "not a valid target";
				}
			}
			if (!why)
			{
				// OpenCNC (rules 4, E256 12-14, CANCEL_ABILITY_CMD) its abilities unpacking .. packing up called off first (ra3CancelForPress)
				ra3CancelForPress(o);
				// (rules 4, E133 12-01, BTN-2's logic half) more places than one: all of them, on the ground as a click gives them
				if (points)
				{
					std::vector<Coord3D> all(1, at);
					all.insert(all.end(), more.begin(), more.end());
					for (Coord3D &c : all)
						c.z = TheTerrainLogic->getGroundHeight(c.x, c.y);
					spm->doSpecialPowerAtPoints(all.data(), static_cast<Int>(all.size()), 0);
				}
				else if (mode == 1)
				{
					at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
					spm->doSpecialPowerAtLocation(&at, angle, 0);
				}
				else if (mode == 2)
					spm->doSpecialPowerAtObject(target, 0);
				else
					spm->doSpecialPower(0);
			}
			break;
		}
		case GameMessage::MSG_RA3_RALLY:
		{
			// (Generals' MSG_SET_RALLY_POINT checks the way with a locomotor Red Alert 3 has not got)
			ExitInterface *exit = o->getObjectExitInterface();
			Coord3D at = msg->getArgument(1)->location;
			at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
			what = nameOf(o->getTemplate());
			// (4F23E0's 514, 4D84C0) the order is on the building itself: it has no rally point any more
			const Bool onItself = msg->getArgumentCount() > 2 && msg->getArgument(2)->objectID == o->getID();
			if (msg->getArgumentCount() > 3 && msg->getArgument(3)->boolean)
			{
				// (4D8630, 4D85A0) each AUTO_RALLYPOINT of his that has an exit; on what the order is does not matter then
				for (Object *other = TheGameLogic->getFirstObject(); other != nullptr; other = other->getNextObject())
					if (other->getControllingPlayer() == player && other->isKindOf(KINDOF_AUTO_RALLYPOINT) && other->getObjectExitInterface() != nullptr)
						other->getObjectExitInterface()->setRallyPoint(&at);
				break;
			}
			if (!exit)
				why = "it has no exit";
			else if (!onItself)
				exit->setRallyPoint(&at);
			else if (dynamic_cast<RA3QueueProductionExitUpdate *>(exit) != nullptr)
				exit->setRallyPoint(nullptr);
			else
				why = "its rally point cannot be taken away";
			break;
		}
		default:
			why = "unknown";
			break;
	}
	if (why)
		refused(msg, what, why);
	return why == nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3Commands::postConstruct(const Object *yard, const ThingTemplate *what)
{
	if (GameMessage *m = post(GameMessage::MSG_RA3_CONSTRUCT))
	{
		m->appendObjectIDArgument(idOf(yard));
		m->appendIntegerArgument(templateIdOf(what));
	}
}

void RA3Commands::postCancelConstruct(const Object *yard, const ThingTemplate *what)
{
	if (GameMessage *m = post(GameMessage::MSG_RA3_CANCEL_CONSTRUCT))
	{
		m->appendObjectIDArgument(idOf(yard));
		m->appendIntegerArgument(templateIdOf(what));
	}
}

void RA3Commands::postPlace(const Object *yard, const ThingTemplate *what, const Coord3D &where, Real angle)
{
	if (GameMessage *m = post(GameMessage::MSG_RA3_PLACE))
	{
		m->appendObjectIDArgument(idOf(yard));
		m->appendIntegerArgument(templateIdOf(what));
		m->appendLocationArgument(where);
		m->appendRealArgument(angle);
	}
}

void RA3Commands::postPlaceLine(const Object *yard, const ThingTemplate *what, const Coord3D &from, const Coord3D &to)
{
	if (GameMessage *m = post(GameMessage::MSG_RA3_PLACE_LINE))
	{
		m->appendObjectIDArgument(idOf(yard));
		m->appendIntegerArgument(templateIdOf(what));
		m->appendLocationArgument(from);
		m->appendLocationArgument(to);
	}
}

void RA3Commands::postHold(const Object *o, const ThingTemplate *what, const RA3UpgradeTemplate *upgrade, Bool onHold)
{
	if (GameMessage *m = post(GameMessage::MSG_RA3_HOLD))
	{
		m->appendObjectIDArgument(idOf(o));
		m->appendIntegerArgument(templateIdOf(what));
		m->appendIntegerArgument(upgradeKeyOf(upgrade));
		m->appendBooleanArgument(onHold);
	}
}

void RA3Commands::postProduce(const Object *factory, const ThingTemplate *what, Int count)
{
	if (GameMessage *m = post(GameMessage::MSG_RA3_PRODUCE))
	{
		m->appendObjectIDArgument(idOf(factory));
		m->appendIntegerArgument(templateIdOf(what));
		m->appendIntegerArgument(count);
	}
}

void RA3Commands::postCancelProduce(const Object *factory, const ThingTemplate *what, Int count)
{
	if (GameMessage *m = post(GameMessage::MSG_RA3_CANCEL_PRODUCE))
	{
		m->appendObjectIDArgument(idOf(factory));
		m->appendIntegerArgument(templateIdOf(what));
		if (count > 1)
			m->appendIntegerArgument(count);
	}
}

void RA3Commands::postResearch(const Object *building, const RA3UpgradeTemplate *upgrade)
{
	if (GameMessage *m = post(GameMessage::MSG_RA3_RESEARCH))
	{
		m->appendObjectIDArgument(idOf(building));
		m->appendIntegerArgument(upgradeKeyOf(upgrade));
	}
}

void RA3Commands::postCancelResearch(const Object *building, const RA3UpgradeTemplate *upgrade)
{
	if (GameMessage *m = post(GameMessage::MSG_RA3_CANCEL_RESEARCH))
	{
		m->appendObjectIDArgument(idOf(building));
		m->appendIntegerArgument(upgradeKeyOf(upgrade));
	}
}

void RA3Commands::postSell(const Object *building)
{
	if (GameMessage *m = post(GameMessage::MSG_RA3_SELL))
		m->appendObjectIDArgument(idOf(building));
}

/// (B0E5C0, 789CA0, E1) an ally's building too, for one's own money. GGC_RA3_REPAIR_ALLY_OLD=1: one's own alone
Bool RA3Commands::repairsAllies()
{
	return RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_REPAIR_ALLY_OLD"));
}

void RA3Commands::postRepair(const Object *building)
{
	if (GameMessage *m = post(GameMessage::MSG_RA3_REPAIR))
		m->appendObjectIDArgument(idOf(building));
}

void RA3Commands::postStance(const std::vector<const Object *> &objects, Int stance)
{
	if (GameMessage *m = post(GameMessage::MSG_RA3_STANCE))
	{
		m->appendIntegerArgument(stance);
		for (const Object *o : objects)
			m->appendObjectIDArgument(idOf(o));
	}
}

//-------------------------------------------------------------------------------------------------
void RA3Commands::postSelect(const std::vector<const Object *> &objects)
{
	if (GameMessage *m = post(GameMessage::MSG_CREATE_SELECTED_GROUP))
	{
		m->appendBooleanArgument(TRUE);	// a new selection
		for (const Object *o : objects)
			m->appendObjectIDArgument(idOf(o));
	}
}

void RA3Commands::postMoveTo(const Coord3D &where)
{
	if (GameMessage *m = post(GameMessage::MSG_DO_MOVETO))
		m->appendLocationArgument(where);
}

void RA3Commands::postAttackMoveTo(const Coord3D &where)
{
	if (GameMessage *m = post(GameMessage::MSG_DO_ATTACKMOVETO))
		m->appendLocationArgument(where);
}

void RA3Commands::postAttack(const Object *target)
{
	if (GameMessage *m = post(GameMessage::MSG_DO_ATTACK_OBJECT))
		m->appendObjectIDArgument(idOf(target));
}

void RA3Commands::postSeenOrder(ObjectID target, const Coord3D &at, Bool enters)
{
	if (GameMessage *m = post(enters ? GameMessage::MSG_ENTER : GameMessage::MSG_DO_ATTACK_OBJECT))
	{
		if (enters)
			m->appendObjectIDArgument(INVALID_ID);	// (what is selected)
		m->appendObjectIDArgument(target);
		m->appendLocationArgument(at);
	}
}

void RA3Commands::postForceAttack(const Object *target)
{
	if (GameMessage *m = post(GameMessage::MSG_DO_FORCE_ATTACK_OBJECT))
		m->appendObjectIDArgument(idOf(target));
}

void RA3Commands::postForceAttackGround(const Coord3D &where)
{
	if (GameMessage *m = post(GameMessage::MSG_DO_FORCE_ATTACK_GROUND))
		m->appendLocationArgument(where);
}

void RA3Commands::postForceMoveTo(const Coord3D &where)
{
	if (GameMessage *m = post(GameMessage::MSG_DO_FORCEMOVETO))
		m->appendLocationArgument(where);
}

void RA3Commands::postAddWaypoint(const Coord3D &where)
{
	if (GameMessage *m = post(GameMessage::MSG_ADD_WAYPOINT))
		m->appendLocationArgument(where);
}

void RA3Commands::postMoveFacing(const Coord3D &where, Real angle, Bool reverse, Int formation, Bool attack)
{
	if (GameMessage *m = post(GameMessage::MSG_RA3_MOVE_FACING))
	{
		m->appendLocationArgument(where);
		m->appendRealArgument(angle);
		m->appendBooleanArgument(reverse);	// (IDA round 13) the original's flagB: backwards all the way
		m->appendIntegerArgument(formation);	// (13.3) the formation template's index (-1: by how many go)
		if (attack)
			m->appendBooleanArgument(TRUE);
	}
}

void RA3Commands::postOrderMode(Int mode)
{
	if (GameMessage *m = post(GameMessage::MSG_RA3_ORDER_MODE))
		m->appendIntegerArgument(mode);
}

void RA3Commands::postReverseMoveTo(const Coord3D &where)
{
	if (GameMessage *m = post(GameMessage::MSG_RA3_REVERSE_MOVE))
		m->appendLocationArgument(where);
}

void RA3Commands::startReverseMoves(const std::vector<ObjectID> &ids)
{
	for (ObjectID id : ids)
	{
		Object *o = TheGameLogic->findObjectByID(id);
		RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of(o);
		const RA3Locomotor *loco = ra3Ai ? ra3Ai->getRA3CurLocomotor() : nullptr;
		if (loco && loco->ra3CanReverseMove())
			ra3Ai->setRA3ReverseMove(TRUE);
	}
}

void RA3Commands::postStop()
{
	post(GameMessage::MSG_DO_STOP);
}

void RA3Commands::postEvacuate()
{
	post(GameMessage::MSG_EVACUATE);
}

void RA3Commands::postEnter(const Object *into)
{
	if (GameMessage *m = post(GameMessage::MSG_ENTER))
	{
		m->appendObjectIDArgument(INVALID_ID);	// (what is selected)
		m->appendObjectIDArgument(idOf(into));
	}
}

void RA3Commands::postPower(const Object *source, const RA3SpecialPowerTemplate *power, const Coord3D *at, const Object *target,
							Real angle, const std::vector<Coord3D> *more)
{
	if (!power)
		return;
	if (GameMessage *m = post(GameMessage::MSG_RA3_POWER))
	{
		const Coord3D none = {0, 0, 0};
		m->appendObjectIDArgument(idOf(source));
		m->appendIntegerArgument(static_cast<Int>(power->getID()));
		m->appendIntegerArgument(at ? 1 : target ? 2 : 0);
		m->appendLocationArgument(at ? *at : none);
		m->appendObjectIDArgument(idOf(target));
		m->appendRealArgument(angle);
		// OpenCNC (E121 11-30, BTN-2) the places after the first: a 7th argument 0 (the interface's), their count, the places
		if (more && !more->empty())
		{
			m->appendIntegerArgument(0);
			m->appendIntegerArgument(static_cast<Int>(more->size()));
			for (const Coord3D &c : *more)
				m->appendLocationArgument(c);
		}
	}
}

void RA3Commands::postCancelPower(const Object *source, const RA3SpecialPowerTemplate *power)
{
	if (!power)
		return;
	if (GameMessage *m = post(GameMessage::MSG_RA3_POWER))
	{
		const Coord3D none = {0, 0, 0};
		m->appendObjectIDArgument(idOf(source));
		m->appendIntegerArgument(static_cast<Int>(power->getID()));
		m->appendIntegerArgument(-1);
		m->appendLocationArgument(none);
		m->appendObjectIDArgument(INVALID_ID);
		m->appendRealArgument(INVALID_ANGLE);
	}
}

void RA3Commands::postScenarioPower(const Object *source, const RA3SpecialPowerTemplate *power, const Coord3D *at, const Object *target,
									Real angle, const std::vector<Coord3D> *more)
{
	if (!power)
		return;
	if (GameMessage *m = post(GameMessage::MSG_RA3_POWER))
	{
		const Coord3D none = {0, 0, 0};
		m->appendObjectIDArgument(idOf(source));
		m->appendIntegerArgument(static_cast<Int>(power->getID()));
		m->appendIntegerArgument(at ? 1 : target ? 2 : 0);
		m->appendLocationArgument(at ? *at : none);
		m->appendObjectIDArgument(idOf(target));
		m->appendRealArgument(angle);
		m->appendIntegerArgument(1);	// (E114 round 2: the scenario tool's, not the interface's)
		// (E133 12-01) the places after the first (the scenario's "then"): their count and themselves, as postPower's
		if (more && !more->empty())
		{
			m->appendIntegerArgument(static_cast<Int>(more->size()));
			for (const Coord3D &c : *more)
				m->appendLocationArgument(c);
		}
	}
}

void RA3Commands::extraPoints(const GameMessage *msg, std::vector<Coord3D> &out)
{
	out.clear();
	GameMessage *m = const_cast<GameMessage *>(msg);
	const Int count = m ? m->getArgumentCount() : 0;
	if (count < 8 || m->getArgumentDataType(7) != ARGUMENTDATATYPE_INTEGER)
		return;
	const Int n = m->getArgument(7)->integer;
	for (Int i = 0; i < n && 8 + i < count; ++i)
		if (m->getArgumentDataType(8 + i) == ARGUMENTDATATYPE_LOCATION)
			out.push_back(m->getArgument(8 + i)->location);
}

void RA3Commands::postPurchaseProtocol(const RA3PlayerTech *tech)
{
	if (!tech)
		return;
	if (GameMessage *m = post(GameMessage::MSG_PURCHASE_SCIENCE))
		m->appendIntegerArgument(static_cast<Int>(tech->getNameKey()));
}

void RA3Commands::postRallyPoint(const Object *building, const Coord3D &where, const Object *under, Bool all)
{
	if (GameMessage *m = post(GameMessage::MSG_RA3_RALLY))
	{
		m->appendObjectIDArgument(idOf(building));
		m->appendLocationArgument(where);
		if (under != nullptr || all)
			m->appendObjectIDArgument(under != nullptr ? idOf(under) : INVALID_ID);
		if (all)
			m->appendBooleanArgument(TRUE);
	}
}
