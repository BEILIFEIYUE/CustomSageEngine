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

// RA3EngineAIPlayer.cpp //////////////////////////////////////////////////////////////////////////
// OpenCNC: see RA3EngineAIPlayer.h (the addresses are Red Alert 3 1.12's)
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "Common/BuildAssistant.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/WellKnownKeys.h"
#include "Common/Xfer.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3EngineAIPlayer.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/SidesList.h"

namespace
{

Bool logs()
{
	static const char *const s_on = getenv("GGC_RA3_TEAM_BUILD_LOG");
	return s_on != nullptr && s_on[0] == '1';
}

void say( Player *player, const TeamPrototype *proto, const char *format, ... )
{
	if (!logs())
		return;
	char what[256];
	va_list args;
	va_start(args, format);
	vsnprintf(what, sizeof(what), format, args);
	va_end(args);
	fprintf(stderr, "[ra3team] f%u %s '%s': %s\n", TheGameLogic->getFrame(), KEYNAME(player->getPlayerNameKey()).str(), proto->getName().str(), what);
	fflush(stderr);
}

/// why a team is not chosen: said again only when the reason is another one
void sayWhyNot( Player *player, const TeamPrototype *proto, const char *why )
{
	static std::map<const TeamPrototype *, std::string> s_last;
	if (!logs())
		return;
	std::string &last = s_last[proto];
	if (last == why)
		return;
	last = why;
	say(player, proto, "not chosen, %s", why);
}

const char *nameOf( const Object *unit )
{
	return unit->getTemplate()->getName().str();
}

}

//-------------------------------------------------------------------------------------------------
RA3EngineAI::RA3EngineAI( Player *p, Bool skirmish ) : AIPlayer(p), m_skirmish(skirmish)
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_MAP_AI_UNITS_OLD");
	p->setCanBuildUnits(skirmish || !(v != nullptr && v[0] == '1'));
}

RA3EngineAI::~RA3EngineAI()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3EngineAI::hasWork() const
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_ENGINE_AI_IDLE_OLD");
	if (v != nullptr && v[0] == '1')
		return TRUE;
	if (getFirstItemIn_TeamBuildQueue() != nullptr || getFirstItemIn_TeamReadyQueue() != nullptr)
		return TRUE;
	for (const TeamPrototype *proto : *m_player->getPlayerTeams())
	{
		const TeamTemplateInfo *info = proto->getTemplateInfo();
		if (info->m_automaticallyReinforce || info->m_productionCondition.isNotEmpty())
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
// (82FAF0) vtable +40h 82F960, +44h 822B90, +48h 828560, +4Ch 82FA20 (AISkirmishPlayer: 82FFA0), then 82EE30
void RA3EngineAI::update()
{
	if (!hasWork())
	{
		// what a script gives it later starts at once
		m_readyToBuildStructure = TRUE;
		m_readyToBuildTeam = TRUE;
		m_buildDelay = 0;
		m_teamDelay = 0;
		return;
	}
	checkReadyTeams();
	checkQueuedTeams();
	doTeamBuilding();
}

//-------------------------------------------------------------------------------------------------
void RA3EngineAI::onUnitProduced( Object *factory, Object *unit )
{
	if (factory == nullptr || !hasWork())
		return;
	m_teamDelay = 0;
	for (DLINK_ITERATOR<TeamInQueue> it = iterate_TeamBuildQueue(); !it.done(); it.advance())
	{
		TeamInQueue *team = it.cur();
		for (WorkOrder *order = team->m_workOrders; order; order = order->m_next)
		{
			if (order->m_factoryID != factory->getID() || order->m_numCompleted >= order->m_numRequired
				|| !unit->getTemplate()->isEquivalentTo(order->m_thing))
				continue;
			++order->m_numCompleted;
			order->m_factoryID = INVALID_ID;
			say(m_player, team->m_team->getPrototype(), "%s (id %u) is made, %d of %d", nameOf(unit), (UnsignedInt)unit->getID(), order->m_numCompleted,
				order->m_numRequired);
			unit->setTeam(team->m_team);
			if (team->m_reinforcement)
				team->m_reinforcementID = unit->getID();
			const TeamTemplateInfo *info = team->m_team->getPrototype()->getTemplateInfo();
			for (Int i = 0; i < info->m_numUnitsInfo && !team->m_reinforcement; ++i)
				if (TheThingFactory->findTemplate(info->m_unitsInfo[i].unitThingName) == order->m_thing)
				{
					m_ordered[unit->getID()] = i;
					break;
				}
			AIUpdateInterface *ai = unit->getAIUpdateInterface();
			if (ai != nullptr && info->m_hasHomeLocation)
			{
				std::vector<Coord3D> path;
				if (ai->isMoving())
					path.push_back(*ai->getGoalPosition());
				path.push_back(info->m_homeLocation);
				ai->aiFollowExitProductionPath(&path, nullptr, CMD_FROM_AI);
			}
			return;
		}
	}
}

// (805F70) what waits is looked at again at once
void RA3EngineAI::onStructureProduced( Object *factory, Object *structure )
{
	if (!hasWork())
		return;
	m_teamDelay = 0;
	m_buildDelay = 0;
}

void RA3EngineAI::buildSpecificAITeam( TeamPrototype *teamProto, Bool priorityBuild )
{
	if (teamProto == nullptr || !m_player->getCanBuildUnits())
		return;
	if (priorityBuild && teamProto->getIsSingleton())
	{
		Team *there = TheTeamFactory->findTeam(teamProto->getName());
		if (there != nullptr && there->hasAnyObjects())
			return;
	}
	// without the money it waits; without a factory it is not begun
	if (!canRecruit(teamProto) && lackFor(teamProto, FALSE) == LACKS_FACTORY)
	{
		say(m_player, teamProto, "not begun, no factory for it");
		return;
	}
	const TeamTemplateInfo *info = teamProto->getTemplateInfo();
	WorkOrder *orders = nullptr;
	const auto order = [&orders]( const TCreateUnitsInfo &kind, Int count, Bool required )
	{
		const ThingTemplate *thing = count > 0 ? TheThingFactory->findTemplate(kind.unitThingName) : nullptr;
		if (thing == nullptr)
			return;
		WorkOrder *made = newInstance(WorkOrder);
		made->m_thing = thing;
		made->m_factoryID = INVALID_ID;
		made->m_numRequired = count;
		made->m_required = required;
		made->m_next = orders;
		orders = made;
	};
	for (Int i = 0; i < info->m_numUnitsInfo; ++i)
		order(info->m_unitsInfo[i], info->m_unitsInfo[i].maxUnits - info->m_unitsInfo[i].minUnits, FALSE);
	for (Int i = 0; i < info->m_numUnitsInfo; ++i)
		order(info->m_unitsInfo[i], info->m_unitsInfo[i].minUnits, TRUE);
	if (orders == nullptr)
		return;
	TeamInQueue *team = newInstance(TeamInQueue);
	team->m_workOrders = orders;
	team->m_priorityBuild = priorityBuild;
	team->m_frameStarted = TheGameLogic->getFrame();
	team->m_team = TheTeamFactory->createInactiveTeam(teamProto->getName());
	if (!priorityBuild)
		reverse_TeamBuildQueue();		// (at its end)
	prependTo_TeamBuildQueue(team);
	if (!priorityBuild)
		reverse_TeamBuildQueue();
	m_teamDelay = 0;
	for (const WorkOrder *made = logs() ? orders : nullptr; made; made = made->m_next)
		say(m_player, teamProto, "begun, %d %s%s", made->m_numRequired, made->m_thing->getName().str(), made->m_required ? "" : " (if there are recruits)");
	if (info->m_executeActions)
		teamProto->runProductionActions(team->m_team);
}

//-------------------------------------------------------------------------------------------------
Bool RA3EngineAI::isMakingTeam( const Team *team ) const
{
	for (DLINK_ITERATOR<TeamInQueue> it = iterate_TeamBuildQueue(); !it.done(); it.advance())
		if (it.cur()->m_team == team && !it.cur()->m_reinforcement)
			return TRUE;
	return FALSE;
}

void RA3EngineAI::xferOrdered( Xfer *xfer )
{
	const Bool loads = xfer->getXferMode() == XFER_LOAD;
	Int count = static_cast<Int>(m_ordered.size());
	xfer->xferInt(&count);
	if (loads)
		m_ordered.clear();
	std::map<ObjectID, Int>::const_iterator it = m_ordered.begin();
	for (Int i = 0; i < count; ++i)
	{
		ObjectID unit = loads ? INVALID_ID : it->first;
		Int entry = loads ? 0 : it->second;
		xfer->xferObjectID(&unit);
		xfer->xferInt(&entry);
		if (loads)
			m_ordered[unit] = entry;
		else
			++it;
	}
}

void RA3EngineAI::giveOrdered( Object *unit )
{
	const std::map<ObjectID, Int>::iterator found = m_ordered.find(unit->getID());
	if (found == m_ordered.end())
		return;
	const Int entry = found->second;
	m_ordered.erase(found);
	const char *v = GGC_LOGIC_ENV("GGC_RA3_TEAM_GIFTS_OLD");
	if (!(v != nullptr && v[0] == '1'))
		RA3Scripts::equipTeamUnit(unit, unit->getTeam()->getPrototype(), entry);
}

/// (82FA20: every 5 seconds; AISkirmishPlayer's 82FFA0: every 2, and never more than 3 to the next team)
void RA3EngineAI::doTeamBuilding()
{
	if (!m_player->getCanBuildUnits())
		return;
	if (!m_readyToBuildTeam)
	{
		if (--m_teamTimer <= 0)
		{
			m_readyToBuildTeam = TRUE;
			m_teamDelay = 0;
		}
		else if (m_skirmish)
			m_teamTimer = std::min(m_teamTimer, (Int)(3 * LOGICFRAMES_PER_SECOND));
	}
	if (--m_teamDelay > 0)
		return;
	manTeams();
	if (m_readyToBuildTeam && selectTeamToBuild())
		manTeams();
	m_teamDelay = (m_skirmish ? 2 : 5) * LOGICFRAMES_PER_SECOND;
}

//-------------------------------------------------------------------------------------------------
/// (7F81B0) wherever it came from: Generals' looks in the build list only, and a Red Alert 3 map has none
Object *RA3EngineAI::factoryFor( const ThingTemplate *thing, Bool busyOK ) const
{
	Object *busy = nullptr;
	if (thing == nullptr)
		return nullptr;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->getControllingPlayer() != m_player || !obj->isKindOf(KINDOF_FS_FACTORY) || obj->isEffectivelyDead()
			|| obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->testStatus(OBJECT_STATUS_SOLD) || obj->isDisabled())
			continue;
		const ProductionUpdateInterface *production = obj->getProductionUpdateInterface();
		if (production == nullptr || !TheBuildAssistant->isPossibleToMakeUnit(obj, thing))
			continue;
		if (production->getProductionCount() == 0)
			return obj;
		if (busyOK)
			busy = obj;
	}
	return busy;
}

/// (7F8470) at any distance, whatever their team's priority
Int RA3EngineAI::countRecruits( const ThingTemplate *thing ) const
{
	Int count = 0;
	for (Object *obj = TheGameLogic->getFirstObject(); thing != nullptr && obj; obj = obj->getNextObject())
	{
		if (obj->getControllingPlayer() != m_player || !obj->getTemplate()->isEquivalentTo(thing) || obj->isDisabledByType(DISABLED_HELD))
			continue;
		Team *team = obj->getTeam();
		if (team == nullptr || !team->isActive()
			|| !team->letsRecruit(team == m_player->getDefaultTeam() || team->getPrototype()->getTemplateInfo()->m_isAIRecruitable))
			continue;
		const AIUpdateInterface *ai = obj->getAIUpdateInterface();
		if (ai == nullptr || ai->isRecruitable())
			++count;
	}
	return count;
}

Bool RA3EngineAI::canRecruit( TeamPrototype *proto ) const
{
	const TeamTemplateInfo *info = proto->getTemplateInfo();
	Real cost = 0.0f;
	for (Int i = 0; i < info->m_numUnitsInfo; ++i)
	{
		const TCreateUnitsInfo &kind = info->m_unitsInfo[i];
		if (kind.maxUnits <= 0)
			continue;
		const ThingTemplate *thing = TheThingFactory->findTemplate(kind.unitThingName);
		const Int missing = kind.minUnits - countRecruits(thing);
		if (missing <= 0)
			continue;
		if (factoryFor(thing, FALSE) == nullptr)
			return FALSE;
		cost += (Real)(missing * thing->calcCostToBuild(m_player));
		if (cost > (Real)m_player->getMoney()->countMoney())
			return FALSE;
	}
	return TRUE;
}

/// (7F8300) a player with a skirmish AI: never anything
RA3EngineAI::Lack RA3EngineAI::lackFor( TeamPrototype *proto, Bool idleFactory ) const
{
	if (m_player->getSkirmishAI() != nullptr)
		return LACKS_NOTHING;
	const TeamTemplateInfo *info = proto->getTemplateInfo();
	Real cost = 0.0f;
	Bool anyIdle = FALSE;
	for (Int i = 0; i < info->m_numUnitsInfo; ++i)
	{
		const TCreateUnitsInfo &kind = info->m_unitsInfo[i];
		const ThingTemplate *thing = TheThingFactory->findTemplate(kind.unitThingName);
		if (thing == nullptr)
			continue;
		if (factoryFor(thing, TRUE) == nullptr)
			return LACKS_FACTORY;
		anyIdle = anyIdle || factoryFor(thing, FALSE) != nullptr;
		if (!RA3GameObjectTemplate::isNamedKindOf(thing, "BUILD_FOR_FREE"))
			cost += 0.5f * (Real)(kind.minUnits + kind.maxUnits) * (Real)thing->calcCostToBuild(m_player);
	}
	if ((Real)m_player->getMoney()->countMoney() < cost * TheAI->getAiData()->m_teamResourcesToBuild)
		return LACKS_MONEY;
	return anyIdle || !idleFactory ? LACKS_NOTHING : LACKS_FACTORY;
}

//-------------------------------------------------------------------------------------------------
// (807360)
Bool RA3EngineAI::isAGoodIdeaToBuildTeam( TeamPrototype *proto )
{
	if (!proto->evaluateProductionCondition())
	{
		if (proto->getTemplateInfo()->m_productionCondition.isNotEmpty())
			sayWhyNot(m_player, proto, "its condition does not hold");
		return FALSE;
	}
	if (proto->countTeamInstances() >= proto->getTemplateInfo()->m_maxInstances)
	{
		sayWhyNot(m_player, proto, "as many as there may be");
		return FALSE;
	}
	for (DLINK_ITERATOR<TeamInQueue> it = iterate_TeamBuildQueue(); !it.done(); it.advance())
		if (it.cur()->m_team->getPrototype() == proto)
		{
			sayWhyNot(m_player, proto, "one is being made");
			return FALSE;
		}
	if (canRecruit(proto))
		return TRUE;
	const Lack lack = lackFor(proto, TRUE);
	if (lack != LACKS_NOTHING)
		sayWhyNot(m_player, proto, lack == LACKS_MONEY ? "not enough money" : "no factory, or none that is idle");
	return lack == LACKS_NOTHING;
}

/// (834530) one of the most urgent, by lot. The next one waits longer for a poor player, less for a rich one
Bool RA3EngineAI::selectTeamToBuild()
{
	std::vector<TeamPrototype *> best;
	for (TeamPrototype *proto : *m_player->getPlayerTeams())
	{
		if (!isAGoodIdeaToBuildTeam(proto))
			continue;
		const Int priority = proto->getTemplateInfo()->m_productionPriority;
		if (!best.empty() && priority < best.front()->getTemplateInfo()->m_productionPriority)
			continue;
		if (!best.empty() && priority > best.front()->getTemplateInfo()->m_productionPriority)
			best.clear();
		best.push_back(proto);
	}
	if (selectTeamToReinforce(best.empty() ? -99999 : best.front()->getTemplateInfo()->m_productionPriority))
		return TRUE;
	if (best.empty())
		return FALSE;
	TeamPrototype *const chosen = best[GameLogicRandomValue(0, (Int)best.size() - 1)];
	say(m_player, chosen, "chosen, one of %d at priority %d, money %u", (Int)best.size(), chosen->getTemplateInfo()->m_productionPriority,
		m_player->getMoney()->countMoney());
	buildSpecificAITeam(chosen, FALSE);
	const TAiData *data = TheAI->getAiData();
	const Int money = (Int)m_player->getMoney()->countMoney();
	m_readyToBuildTeam = FALSE;
	m_teamTimer = m_teamSeconds * LOGICFRAMES_PER_SECOND;
	if (money < data->m_resourcesPoor)
		m_teamTimer = (Int)(m_teamTimer / data->m_teamPoorMod);
	else if (money > data->m_resourcesWealthy)
		m_teamTimer = (Int)(m_teamTimer / data->m_teamWealthyMod);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (82E870) one unit for a team that is to be kept filled and matters more than minPriority: a recruit; else one is trained, unless the
/// player has a skirmish AI. GGC_RA3_TEAM_REINFORCE_OLD=1: none
Bool RA3EngineAI::selectTeamToReinforce( Int minPriority )
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_TEAM_REINFORCE_OLD");
	if (v != nullptr && v[0] == '1')
		return FALSE;
	Team *team = nullptr;
	const ThingTemplate *lacking = nullptr;
	for (TeamPrototype *proto : *m_player->getPlayerTeams())
	{
		const TeamTemplateInfo *info = proto->getTemplateInfo();
		if (!info->m_automaticallyReinforce || info->m_productionPriority <= minPriority)
			continue;
		Bool queued = FALSE;
		for (DLINK_ITERATOR<TeamInQueue> it = iterate_TeamBuildQueue(); !it.done(); it.advance())
			queued = queued || it.cur()->m_team->getPrototype() == proto;
		for (DLINK_ITERATOR<Team> it = proto->iterate_TeamInstanceList(); !queued && !it.done(); it.advance())
		{
			if (!it.cur()->hasAnyUnits())
				continue;
			for (Int i = 0; i < info->m_numUnitsInfo; ++i)
			{
				const TCreateUnitsInfo &kind = info->m_unitsInfo[i];
				const ThingTemplate *thing = kind.maxUnits > 0 ? TheThingFactory->findTemplate(kind.unitThingName) : nullptr;
				Int have = 0;
				if (thing != nullptr)
					it.cur()->countObjectsByThingTemplate(1, &thing, FALSE, &have);
				if (thing == nullptr || have >= kind.maxUnits || factoryFor(thing, FALSE) == nullptr)
					continue;
				team = it.cur();
				lacking = thing;
				minPriority = info->m_productionPriority;
			}
		}
	}
	if (team == nullptr)
		return FALSE;
	say(m_player, team->getPrototype(), "is to have one more %s", lacking->getName().str());
	m_teamDelay = 0;

	WorkOrder *order = nullptr;
	TeamInQueue *entry = nullptr;
	if (m_player->getSkirmishAI() == nullptr)
	{
		order = newInstance(WorkOrder);
		order->m_thing = lacking;
		order->m_numRequired = 1;
		order->m_required = TRUE;
		entry = newInstance(TeamInQueue);
		entry->m_workOrders = order;
		entry->m_reinforcement = TRUE;
		entry->m_frameStarted = TheGameLogic->getFrame();
		entry->m_team = team;
		prependTo_TeamBuildQueue(entry);
	}
	const Object *first = team->getFirstItemIn_TeamMemberList();
	const Coord3D from = first != nullptr ? *first->getPosition() : team->getPrototype()->getTemplateInfo()->m_homeLocation;
	if (Object *unit = team->tryToRecruit(lacking, &from, TheAI->getAiData()->m_maxRecruitDistance))
	{
		unit->setTeam(team);
		if (entry != nullptr)
		{
			order->m_numCompleted = 1;
			entry->m_reinforcementID = unit->getID();
		}
		if (AIUpdateInterface *ai = unit->getAIUpdateInterface())
			ai->aiIdle(CMD_FROM_AI);
	}
	else if (entry != nullptr)
		startTraining(order, FALSE, team->getName());
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (8229F0) only at one with nothing to make, also for a priority team. An order whose factory lost it is given there again
Bool RA3EngineAI::startTraining( WorkOrder *order, Bool busyOK, AsciiString teamName )
{
	Object *factory = order->m_factoryID != INVALID_ID ? TheGameLogic->findObjectByID(order->m_factoryID) : factoryFor(order->m_thing, busyOK);
	ProductionUpdateInterface *production = factory != nullptr ? factory->getProductionUpdateInterface() : nullptr;
	if (production == nullptr || production->getProductionCount() > 0
		|| !production->queueCreateUnit(order->m_thing, production->requestUniqueUnitID()))
		return FALSE;
	order->m_factoryID = factory->getID();
	if (logs())
		fprintf(stderr, "[ra3team] f%u %s '%s': %s trains %s\n", TheGameLogic->getFrame(), KEYNAME(m_player->getPlayerNameKey()).str(),
			teamName.str(), nameOf(factory), order->m_thing->getName().str());
	return TRUE;
}

/// (82F5A0) what is beyond the least a team needs is recruited, never trained. The first recruit starts the team
void RA3EngineAI::manTeams()
{
	for (DLINK_ITERATOR<TeamInQueue> it = iterate_TeamBuildQueue(); !it.done(); it.advance())
	{
		TeamInQueue *queued = it.cur();
		Team *team = queued->m_team;
		const TeamTemplateInfo *info = team->getPrototype()->getTemplateInfo();
		Coord3D home = info->m_homeLocation;
		const Bool hasHome = info->m_hasHomeLocation || getBaseCenter(&home);
		const Real reach = hasHome ? TheAI->getAiData()->m_maxRecruitDistance : 100000.0f;
		for (WorkOrder *order = queued->m_workOrders; order; order = order->m_next)
		{
			while (order->m_numCompleted < order->m_numRequired)
			{
				Object *unit = team->tryToRecruit(order->m_thing, &home, reach);
				if (unit == nullptr)
					break;
				++order->m_numCompleted;
				say(m_player, team->getPrototype(), "recruits %s (id %u), %d of %d", nameOf(unit), (UnsignedInt)unit->getID(), order->m_numCompleted,
					order->m_numRequired);
				unit->setTeam(team);
				if (AIUpdateInterface *ai = unit->getAIUpdateInterface())
				{
					if (hasHome)
						ai->aiMoveToPosition(&home, CMD_FROM_AI);
					else
						ai->aiIdle(CMD_FROM_AI);
				}
				team->setActive();
			}
			const Bool trains = order->m_required && order->m_numCompleted < order->m_numRequired;
			if (trains || m_player->getSkirmishAI() == nullptr)
				order->validateFactory(m_player);
			if (trains)
				startTraining(order, queued->m_priorityBuild, team->getName());
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3EngineAI::toReady( TeamInQueue *team )
{
	removeFrom_TeamBuildQueue(team);
	prependTo_TeamReadyQueue(team);
}

/// (828560) out of time: with the least it needs it goes on once nothing is being made for it, else it is dismissed. Before that:
/// complete with its least, and somebody in it
void RA3EngineAI::checkQueuedTeams()
{
	std::vector<TeamInQueue *> queue;
	for (DLINK_ITERATOR<TeamInQueue> it = iterate_TeamBuildQueue(); !it.done(); it.advance())
		queue.push_back(it.cur());
	const UnsignedInt now = TheGameLogic->getFrame();
	for (TeamInQueue *team : queue)
	{
		Bool atFactory = FALSE, short_ = FALSE, unfinished = FALSE;
		Int arrived = 0;
		for (const WorkOrder *order = team->m_workOrders; order; order = order->m_next)
		{
			const Bool making = order->m_factoryID != INVALID_ID;
			atFactory = atFactory || making;
			arrived += order->m_numCompleted;
			if (order->m_required && order->m_numCompleted < order->m_numRequired)
			{
				unfinished = TRUE;
				short_ = short_ || order->m_numCompleted + (making ? 1 : 0) < order->m_numRequired;
			}
		}
		const TeamTemplateInfo *info = team->m_team->getPrototype()->getTemplateInfo();
		const Bool expired = info->m_initialIdleFrames >= 1 && now > (UnsignedInt)(team->m_frameStarted + info->m_initialIdleFrames);
		if (expired && short_)
		{
			removeFrom_TeamBuildQueue(team);
			say(m_player, team->m_team->getPrototype(), "dismissed, out of time");
			team->disband();
			deleteInstance(team);
			continue;
		}
		if ((expired && !atFactory) || (!unfinished && arrived > 0))
		{
			say(m_player, team->m_team->getPrototype(), "complete with %d, gathers", arrived);
			toReady(team);
			continue;
		}
		if (!info->m_executeActions)
			continue;
		for (DLINK_ITERATOR<Object> member = team->m_team->iterate_TeamMemberList(); !member.done(); member.advance())
			if (member.cur()->getAI() != nullptr && member.cur()->getAI()->isIdle())
			{
				const_cast<TeamPrototype *>(team->m_team->getPrototype())->runProductionActions(team->m_team);
				break;
			}
	}
}

/// (822B90) it starts when all of them stand idle, or after a minute; when it has actions of its own, as soon as one does
void RA3EngineAI::checkReadyTeams()
{
	std::vector<TeamInQueue *> ready;
	for (DLINK_ITERATOR<TeamInQueue> it = iterate_TeamReadyQueue(); !it.done(); it.advance())
		ready.push_back(it.cur());
	for (TeamInQueue *team : ready)
	{
		Object *added = team->m_reinforcement ? TheGameLogic->findObjectByID(team->m_reinforcementID) : nullptr;
		AIUpdateInterface *addedAI = added != nullptr ? added->getAIUpdateInterface() : nullptr;
		Bool all = TRUE, any = FALSE;
		if (addedAI != nullptr)
			all = any = addedAI->isIdle();
		else if (!team->m_reinforcement)
			for (DLINK_ITERATOR<Object> it = team->m_team->iterate_TeamMemberList(); !it.done(); it.advance())
				if (const AIUpdateInterface *ai = it.cur()->getAIUpdateInterface())
				{
					const Bool idles = ai->isIdle();
					any = any || idles;
					all = all && (idles || it.cur()->isEffectivelyDead());
				}
		TeamPrototype *proto = const_cast<TeamPrototype *>(team->m_team->getPrototype());
		const Bool ownActions = any && proto->getTemplateInfo()->m_executeActions && proto->hasProductionActions();
		const Bool late = (UnsignedInt)team->m_frameStarted + 60 * LOGICFRAMES_PER_SECOND < TheGameLogic->getFrame();
		if (!all && !ownActions && !late)
			continue;
		removeFrom_TeamReadyQueue(team);
		say(m_player, proto, "%s, %s", team->m_reinforcement ? "the new one joins it" : "starts", all ? "all idle" : ownActions ? "it has actions" : "a minute is over");
		if (addedAI != nullptr)
			addedAI->joinTeam();
		else if (!team->m_reinforcement)
			team->m_team->setActive();
		deleteInstance(team);
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
RA3EngineAIPlayer::RA3EngineAIPlayer( Player *p ) : RA3EngineAI(p, FALSE)
{
}

RA3EngineAIPlayer::~RA3EngineAIPlayer()
{
}

/// (806680) one of the list's stands from the start
static void placeListed( BuildListInfo *info, const ThingTemplate *plan, Player *owner )
{
	Object *building = TheBuildAssistant->buildObjectNow(nullptr, plan, info->getLocation(), info->getAngle(), owner);
	if (building == nullptr)
		return;
	Dict given;
	given.setAsciiString(TheKey_objectName, info->getBuildingName());
	given.setInt(TheKey_objectInitialHealth, info->getHealth());
	given.setBool(TheKey_objectUnsellable, info->getUnsellable());
	building->updateObjValuesFromMapProperties(&given);
	building->clearStatus(MAKE_OBJECT_STATUS_MASK2(OBJECT_STATUS_UNDER_CONSTRUCTION, OBJECT_STATUS_RECONSTRUCTING));
	info->setObjectID(building->getID());
	info->setObjectTimestamp(TheGameLogic->getFrame() + 1);
	TheScriptEngine->addObjectToCache(building);
}

// (806EB0) the build list as it is: its initial buildings are put up, the others have one rebuild more
void RA3EngineAIPlayer::newMap()
{
	for (BuildListInfo *info = m_player->getBuildList(); info; info = info->getNext())
	{
		const ThingTemplate *plan = info->getTemplateName().isEmpty() ? nullptr : TheThingFactory->findTemplate(info->getTemplateName());
		if (plan == nullptr)
			continue;
		if (info->isInitiallyBuilt())
			placeListed(info, plan, m_player);
		else
			info->incrementNumRebuilds();
	}
}

//-------------------------------------------------------------------------------------------------
RA3EngineSkirmishPlayer::RA3EngineSkirmishPlayer( Player *p ) : RA3EngineAI(p, TRUE)
{
	std::fill(m_baseDefenses, m_baseDefenses + 2, 0);
	std::fill(m_baseDefenseAngles, m_baseDefenseAngles + 6, 0.0f);
}

RA3EngineSkirmishPlayer::~RA3EngineSkirmishPlayer()
{
}

// (816270)
Player *RA3EngineSkirmishPlayer::getAiEnemy()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now >= m_nextEnemyLook)
	{
		m_nextEnemyLook = now + 5 * LOGICFRAMES_PER_SECOND;
		lookForEnemy();
	}
	return m_enemy;
}

/// has both units and something to build with
static Bool isStrong( const Player *player )
{
	return player->hasAnyUnits() && player->hasAnyBuildFacility();
}

// (815FC0; not here: the player PlyrCreeps is never one)
void RA3EngineSkirmishPlayer::lookForEnemy()
{
	if (m_enemy != nullptr && isStrong(m_enemy))
		return;
	const Int players = ThePlayerList->getPlayerCount();
	Player *nearest = nullptr;
	Real least = HUGE_DIST * HUGE_DIST;
	for (Int i = 0; i < players; ++i)
	{
		Player *other = ThePlayerList->getNthPlayer(i);
		if (m_player->getRelationship(other->getDefaultTeam()) != ENEMIES || !other->hasAnyObjects())
			continue;
		Real worth = HUGE_DIST * HUGE_DIST * 0.5f;		// a crippled one: only if there is no other
		if (isStrong(other))
		{
			Region2D base;
			getPlayerStructureBounds(&base, i);
			const Real x = base.lo.x + base.width() / 2, y = base.lo.y + base.height() / 2;
			worth = sqr(x - m_baseCenter.x) + sqr(y - m_baseCenter.y);
		}
		for (Int k = 0; k < players; ++k)
		{
			Player *computer = k == i ? nullptr : ThePlayerList->getNthPlayer(k);
			if (computer == nullptr)
				continue;
			if (computer->isSkirmishAIPlayer() && computer->getCurrentEnemy() == other)
				worth += 500 * 500;		// not all of them at the same one
			if (computer->isSkirmishAIPlayer() && computer->getCurrentEnemy() == m_player)
				worth = std::max(0.0f, worth - 25 * 25);
		}
		if (worth < least)
		{
			nearest = other;
			least = worth;
		}
	}
	if (nearest != nullptr)
		m_enemy = nearest;
}

//-------------------------------------------------------------------------------------------------
// the same as AISkirmishPlayer's, so that either class reads what the other one saved
void RA3EngineSkirmishPlayer::xfer( Xfer *xfer )
{
	XferVersion version = 1;
	xfer->xferVersion(&version, 1);
	AIPlayer::xfer(xfer);
	for (Int &count : m_baseDefenses)
		xfer->xferInt(&count);
	for (Real &angle : m_baseDefenseAngles)
		xfer->xferReal(&angle);
}
