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
#include <type_traits>
#include <vector>

#include "Common/BuildAssistant.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/RandomValue.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/RA3OreNodeBehavior.h"
#include "GameLogic/Module/RA3QueueDockBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3EngineAIPlayer.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Scripts.h"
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
template <class Base>
RA3EngineAI<Base>::RA3EngineAI( Player *p ) : Base(p)
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_MAP_AI_UNITS_OLD");
	if (ownTeams() && !(v != nullptr && v[0] == '1'))
		p->setCanBuildUnits(TRUE);
}

template <class Base>
Bool RA3EngineAI<Base>::old()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_ENGINE_AI_OLD");
	return v != nullptr && v[0] == '1';
}

template <class Base>
Bool RA3EngineAI<Base>::idle() const
{
	return old() && this->m_player->getSkirmishAI() != nullptr;
}

//-------------------------------------------------------------------------------------------------
template <class Base>
Bool RA3EngineAI<Base>::hasWork() const
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_ENGINE_AI_IDLE_OLD");
	if (old() || (v != nullptr && v[0] == '1'))
		return TRUE;
	if (this->m_player->getBuildList() != nullptr || this->m_structuresInQueue > 0
		|| this->getFirstItemIn_TeamBuildQueue() != nullptr || this->getFirstItemIn_TeamReadyQueue() != nullptr)
		return TRUE;
	for (const TeamPrototype *proto : *this->m_player->getPlayerTeams())
	{
		const TeamTemplateInfo *info = proto->getTemplateInfo();
		if (info->m_automaticallyReinforce || info->m_productionCondition.isNotEmpty())
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
// (82FAF0) vtable +40h 82F960, +44h 822B90, +48h 828560, +4Ch 82FA20 (AISkirmishPlayer: 82FFA0), then 82EE30
template <class Base>
void RA3EngineAI<Base>::update()
{
	if (idle())
		return;
	if (old())
	{
		Base::update();
		return;
	}
	if (!hasWork())
	{
		// what a script gives it later starts at once
		this->m_readyToBuildStructure = TRUE;
		this->m_readyToBuildTeam = TRUE;
		this->m_buildDelay = 0;
		this->m_teamDelay = 0;
		return;
	}
	if (!ownTeams() || this->m_player->getBuildList() != nullptr)
		this->doBaseBuilding();
	this->checkReadyTeams();
	this->checkQueuedTeams();
	this->doTeamBuilding();
	this->updateBridgeRepair();
}

//-------------------------------------------------------------------------------------------------
template <class Base>
Bool RA3EngineAI<Base>::computeSuperweaponTarget( const SpecialPowerTemplate *power, Coord3D *pos, Int playerNdx, Real weaponRadius )
{
	if (idle())
		return this->AIPlayer::computeSuperweaponTarget(power, pos, playerNdx, weaponRadius);
	return Base::computeSuperweaponTarget(power, pos, playerNdx, weaponRadius);
}

template <class Base>
void RA3EngineAI<Base>::onUnitProduced( Object *factory, Object *unit )
{
	if (idle() || !hasWork())
		return;
	if (!ownTeams())
	{
		Base::onUnitProduced(factory, unit);
		return;
	}
	if (factory == nullptr)
		return;
	this->m_teamDelay = 0;
	for (DLINK_ITERATOR<TeamInQueue> it = this->iterate_TeamBuildQueue(); !it.done(); it.advance())
	{
		TeamInQueue *team = it.cur();
		for (WorkOrder *order = team->m_workOrders; order; order = order->m_next)
		{
			if (order->m_factoryID != factory->getID() || order->m_numCompleted >= order->m_numRequired
				|| !unit->getTemplate()->isEquivalentTo(order->m_thing))
				continue;
			++order->m_numCompleted;
			order->m_factoryID = INVALID_ID;
			say(this->m_player, team->m_team->getPrototype(), "%s (id %u) is made, %d of %d", nameOf(unit), (UnsignedInt)unit->getID(), order->m_numCompleted,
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

template <class Base>
void RA3EngineAI<Base>::onStructureProduced( Object *factory, Object *structure )
{
	if (!idle() && hasWork())
		Base::onStructureProduced(factory, structure);
}

template <class Base>
void RA3EngineAI<Base>::buildSpecificAITeam( TeamPrototype *teamProto, Bool priorityBuild )
{
	if (idle())
		return;
	if (!ownTeams())
	{
		Base::buildSpecificAITeam(teamProto, priorityBuild);
		return;
	}
	if (teamProto == nullptr || !this->m_player->getCanBuildUnits())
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
		say(this->m_player, teamProto, "not begun, no factory for it");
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
		this->reverse_TeamBuildQueue();		// (at its end)
	this->prependTo_TeamBuildQueue(team);
	if (!priorityBuild)
		this->reverse_TeamBuildQueue();
	this->m_teamDelay = 0;
	for (const WorkOrder *made = logs() ? orders : nullptr; made; made = made->m_next)
		say(this->m_player, teamProto, "begun, %d %s%s", made->m_numRequired, made->m_thing->getName().str(), made->m_required ? "" : " (if there are recruits)");
	if (info->m_executeActions)
		teamProto->runProductionActions(team->m_team);
}

template <class Base>
void RA3EngineAI<Base>::buildAIBaseDefense( Bool flank )
{
	if (!idle())
		Base::buildAIBaseDefense(flank);
}

template <class Base>
void RA3EngineAI<Base>::buildAIBaseDefenseStructure( const AsciiString &thingName, Bool flank )
{
	if (!idle())
		Base::buildAIBaseDefenseStructure(thingName, flank);
}

template <class Base>
void RA3EngineAI<Base>::buildSpecificAIBuilding( const AsciiString &thingName )
{
	if (!idle())
		Base::buildSpecificAIBuilding(thingName);
}

template <class Base>
void RA3EngineAI<Base>::recruitSpecificAITeam( TeamPrototype *teamProto, Real recruitRadius )
{
	if (!idle())
		Base::recruitSpecificAITeam(teamProto, recruitRadius);
}

template <class Base>
void RA3EngineAI<Base>::repairStructure( ObjectID structure )
{
	if (!idle())
		Base::repairStructure(structure);
}

template <class Base>
void RA3EngineAI<Base>::selectSkillset( Int skillset )
{
	if (!idle())
		Base::selectSkillset(skillset);
}

//-------------------------------------------------------------------------------------------------
template <class Base>
Bool RA3EngineAI<Base>::isMakingTeam( const Team *team ) const
{
	for (DLINK_ITERATOR<TeamInQueue> it = this->iterate_TeamBuildQueue(); !it.done(); it.advance())
		if (it.cur()->m_team == team && !it.cur()->m_reinforcement)
			return TRUE;
	return FALSE;
}

template <class Base>
void RA3EngineAI<Base>::xferOrdered( Xfer *xfer )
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

template <class Base>
void RA3EngineAI<Base>::giveOrdered( Object *unit )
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

template <class Base>
Bool RA3EngineAI<Base>::ownTeams()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_TEAM_BUILD_OLD");
	return !old() && !(v != nullptr && v[0] == '1');
}

/// (82FA20: every 5 seconds; AISkirmishPlayer's 82FFA0: every 2, and never more than 3 to the next team)
template <class Base>
void RA3EngineAI<Base>::doTeamBuilding()
{
	if (!ownTeams())
	{
		Base::doTeamBuilding();
		return;
	}
	if (!this->m_player->getCanBuildUnits())
		return;
	const Bool skirmish = std::is_base_of<AISkirmishPlayer, Base>::value;
	if (!this->m_readyToBuildTeam)
	{
		if (--this->m_teamTimer <= 0)
		{
			this->m_readyToBuildTeam = TRUE;
			this->m_teamDelay = 0;
		}
		else if (skirmish)
			this->m_teamTimer = std::min(this->m_teamTimer, (Int)(3 * LOGICFRAMES_PER_SECOND));
	}
	if (--this->m_teamDelay > 0)
		return;
	manTeams();
	if (this->m_readyToBuildTeam && this->selectTeamToBuild())
		manTeams();
	this->m_teamDelay = (skirmish ? 2 : 5) * LOGICFRAMES_PER_SECOND;
}

//-------------------------------------------------------------------------------------------------
/// (7F81B0) wherever it came from: Generals' looks in the build list only, and a Red Alert 3 map has none
template <class Base>
Object *RA3EngineAI<Base>::factoryFor( const ThingTemplate *thing, Bool busyOK ) const
{
	Object *busy = nullptr;
	if (thing == nullptr)
		return nullptr;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->getControllingPlayer() != this->m_player || !obj->isKindOf(KINDOF_FS_FACTORY) || obj->isEffectivelyDead()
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
template <class Base>
Int RA3EngineAI<Base>::countRecruits( const ThingTemplate *thing ) const
{
	Int count = 0;
	for (Object *obj = TheGameLogic->getFirstObject(); thing != nullptr && obj; obj = obj->getNextObject())
	{
		if (obj->getControllingPlayer() != this->m_player || !obj->getTemplate()->isEquivalentTo(thing) || obj->isDisabledByType(DISABLED_HELD))
			continue;
		Team *team = obj->getTeam();
		if (team == nullptr || !team->isActive()
			|| !team->letsRecruit(team == this->m_player->getDefaultTeam() || team->getPrototype()->getTemplateInfo()->m_isAIRecruitable))
			continue;
		const AIUpdateInterface *ai = obj->getAIUpdateInterface();
		if (ai == nullptr || ai->isRecruitable())
			++count;
	}
	return count;
}

template <class Base>
Bool RA3EngineAI<Base>::canRecruit( TeamPrototype *proto ) const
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
		cost += (Real)(missing * thing->calcCostToBuild(this->m_player));
		if (cost > (Real)this->m_player->getMoney()->countMoney())
			return FALSE;
	}
	return TRUE;
}

/// (7F8300) a player with a skirmish AI: never anything
template <class Base>
typename RA3EngineAI<Base>::Lack RA3EngineAI<Base>::lackFor( TeamPrototype *proto, Bool idleFactory ) const
{
	if (this->m_player->getSkirmishAI() != nullptr)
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
			cost += 0.5f * (Real)(kind.minUnits + kind.maxUnits) * (Real)thing->calcCostToBuild(this->m_player);
	}
	if ((Real)this->m_player->getMoney()->countMoney() < cost * TheAI->getAiData()->m_teamResourcesToBuild)
		return LACKS_MONEY;
	return anyIdle || !idleFactory ? LACKS_NOTHING : LACKS_FACTORY;
}

//-------------------------------------------------------------------------------------------------
// (807360)
template <class Base>
Bool RA3EngineAI<Base>::isAGoodIdeaToBuildTeam( TeamPrototype *proto )
{
	if (!ownTeams())
		return Base::isAGoodIdeaToBuildTeam(proto);
	if (!proto->evaluateProductionCondition())
	{
		if (proto->getTemplateInfo()->m_productionCondition.isNotEmpty())
			sayWhyNot(this->m_player, proto, "its condition does not hold");
		return FALSE;
	}
	if (proto->countTeamInstances() >= proto->getTemplateInfo()->m_maxInstances)
	{
		sayWhyNot(this->m_player, proto, "as many as there may be");
		return FALSE;
	}
	for (DLINK_ITERATOR<TeamInQueue> it = this->iterate_TeamBuildQueue(); !it.done(); it.advance())
		if (it.cur()->m_team->getPrototype() == proto)
		{
			sayWhyNot(this->m_player, proto, "one is being made");
			return FALSE;
		}
	if (canRecruit(proto))
		return TRUE;
	const Lack lack = lackFor(proto, TRUE);
	if (lack != LACKS_NOTHING)
		sayWhyNot(this->m_player, proto, lack == LACKS_MONEY ? "not enough money" : "no factory, or none that is idle");
	return lack == LACKS_NOTHING;
}

/// (834530) one of the most urgent, by lot. The next one waits longer for a poor player, less for a rich one
template <class Base>
Bool RA3EngineAI<Base>::selectTeamToBuild()
{
	if (!ownTeams())
		return Base::selectTeamToBuild();
	std::vector<TeamPrototype *> best;
	for (TeamPrototype *proto : *this->m_player->getPlayerTeams())
	{
		if (!this->isAGoodIdeaToBuildTeam(proto))
			continue;
		const Int priority = proto->getTemplateInfo()->m_productionPriority;
		if (!best.empty() && priority < best.front()->getTemplateInfo()->m_productionPriority)
			continue;
		if (!best.empty() && priority > best.front()->getTemplateInfo()->m_productionPriority)
			best.clear();
		best.push_back(proto);
	}
	if (this->selectTeamToReinforce(best.empty() ? -99999 : best.front()->getTemplateInfo()->m_productionPriority))
		return TRUE;
	if (best.empty())
		return FALSE;
	TeamPrototype *const chosen = best[GameLogicRandomValue(0, (Int)best.size() - 1)];
	say(this->m_player, chosen, "chosen, one of %d at priority %d, money %u", (Int)best.size(), chosen->getTemplateInfo()->m_productionPriority,
		this->m_player->getMoney()->countMoney());
	this->buildSpecificAITeam(chosen, FALSE);
	const TAiData *data = TheAI->getAiData();
	const Int money = (Int)this->m_player->getMoney()->countMoney();
	this->m_readyToBuildTeam = FALSE;
	this->m_teamTimer = this->m_teamSeconds * LOGICFRAMES_PER_SECOND;
	if (money < data->m_resourcesPoor)
		this->m_teamTimer = (Int)(this->m_teamTimer / data->m_teamPoorMod);
	else if (money > data->m_resourcesWealthy)
		this->m_teamTimer = (Int)(this->m_teamTimer / data->m_teamWealthyMod);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (82E870) one unit for a team that is to be kept filled and matters more than minPriority: a recruit; else one is trained, unless the
/// player has a skirmish AI. GGC_RA3_TEAM_REINFORCE_OLD=1: none
template <class Base>
Bool RA3EngineAI<Base>::selectTeamToReinforce( Int minPriority )
{
	if (!ownTeams())
		return Base::selectTeamToReinforce(minPriority);
	const char *v = GGC_LOGIC_ENV("GGC_RA3_TEAM_REINFORCE_OLD");
	if (v != nullptr && v[0] == '1')
		return FALSE;
	Team *team = nullptr;
	const ThingTemplate *lacking = nullptr;
	for (TeamPrototype *proto : *this->m_player->getPlayerTeams())
	{
		const TeamTemplateInfo *info = proto->getTemplateInfo();
		if (!info->m_automaticallyReinforce || info->m_productionPriority <= minPriority)
			continue;
		Bool queued = FALSE;
		for (DLINK_ITERATOR<TeamInQueue> it = this->iterate_TeamBuildQueue(); !it.done(); it.advance())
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
	say(this->m_player, team->getPrototype(), "is to have one more %s", lacking->getName().str());
	this->m_teamDelay = 0;

	WorkOrder *order = nullptr;
	TeamInQueue *entry = nullptr;
	if (this->m_player->getSkirmishAI() == nullptr)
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
		this->prependTo_TeamBuildQueue(entry);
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
		this->startTraining(order, FALSE, team->getName());
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (8229F0) only at one with nothing to make, also for a priority team. An order whose factory lost it is given there again
template <class Base>
Bool RA3EngineAI<Base>::startTraining( WorkOrder *order, Bool busyOK, AsciiString teamName )
{
	if (!ownTeams())
		return Base::startTraining(order, busyOK, teamName);
	Object *factory = order->m_factoryID != INVALID_ID ? TheGameLogic->findObjectByID(order->m_factoryID) : factoryFor(order->m_thing, busyOK);
	ProductionUpdateInterface *production = factory != nullptr ? factory->getProductionUpdateInterface() : nullptr;
	if (production == nullptr || production->getProductionCount() > 0
		|| !production->queueCreateUnit(order->m_thing, production->requestUniqueUnitID()))
		return FALSE;
	order->m_factoryID = factory->getID();
	if (logs())
		fprintf(stderr, "[ra3team] f%u %s '%s': %s trains %s\n", TheGameLogic->getFrame(), KEYNAME(this->m_player->getPlayerNameKey()).str(),
			teamName.str(), nameOf(factory), order->m_thing->getName().str());
	return TRUE;
}

/// (82F5A0) what is beyond the least a team needs is recruited, never trained. The first recruit starts the team
template <class Base>
void RA3EngineAI<Base>::manTeams()
{
	for (DLINK_ITERATOR<TeamInQueue> it = this->iterate_TeamBuildQueue(); !it.done(); it.advance())
	{
		TeamInQueue *queued = it.cur();
		Team *team = queued->m_team;
		const TeamTemplateInfo *info = team->getPrototype()->getTemplateInfo();
		Coord3D home = info->m_homeLocation;
		const Bool hasHome = info->m_hasHomeLocation || this->getBaseCenter(&home);
		const Real reach = hasHome ? TheAI->getAiData()->m_maxRecruitDistance : 100000.0f;
		for (WorkOrder *order = queued->m_workOrders; order; order = order->m_next)
		{
			while (order->m_numCompleted < order->m_numRequired)
			{
				Object *unit = team->tryToRecruit(order->m_thing, &home, reach);
				if (unit == nullptr)
					break;
				++order->m_numCompleted;
				say(this->m_player, team->getPrototype(), "recruits %s (id %u), %d of %d", nameOf(unit), (UnsignedInt)unit->getID(), order->m_numCompleted,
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
			if (trains || this->m_player->getSkirmishAI() == nullptr)
				order->validateFactory(this->m_player);
			if (trains)
				this->startTraining(order, queued->m_priorityBuild, team->getName());
		}
	}
}

//-------------------------------------------------------------------------------------------------
template <class Base>
void RA3EngineAI<Base>::toReady( TeamInQueue *team )
{
	this->removeFrom_TeamBuildQueue(team);
	this->prependTo_TeamReadyQueue(team);
}

/// (828560) out of time: with the least it needs it goes on once nothing is being made for it, else it is dismissed. Before that:
/// complete with its least, and somebody in it
template <class Base>
void RA3EngineAI<Base>::checkQueuedTeams()
{
	if (!ownTeams())
	{
		Base::checkQueuedTeams();
		return;
	}
	std::vector<TeamInQueue *> queue;
	for (DLINK_ITERATOR<TeamInQueue> it = this->iterate_TeamBuildQueue(); !it.done(); it.advance())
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
			this->removeFrom_TeamBuildQueue(team);
			say(this->m_player, team->m_team->getPrototype(), "dismissed, out of time");
			team->disband();
			deleteInstance(team);
			continue;
		}
		if ((expired && !atFactory) || (!unfinished && arrived > 0))
		{
			say(this->m_player, team->m_team->getPrototype(), "complete with %d, gathers", arrived);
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
template <class Base>
void RA3EngineAI<Base>::checkReadyTeams()
{
	if (!ownTeams())
	{
		Base::checkReadyTeams();
		return;
	}
	std::vector<TeamInQueue *> ready;
	for (DLINK_ITERATOR<TeamInQueue> it = this->iterate_TeamReadyQueue(); !it.done(); it.advance())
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
		this->removeFrom_TeamReadyQueue(team);
		say(this->m_player, proto, "%s, %s", team->m_reinforcement ? "the new one joins it" : "starts", all ? "all idle" : ownActions ? "it has actions" : "a minute is over");
		if (addedAI != nullptr)
			addedAI->joinTeam();
		else if (!team->m_reinforcement)
			team->m_team->setActive();
		deleteInstance(team);
	}
}

//-------------------------------------------------------------------------------------------------
// (7A8B70: mov al, 1; both vtables' +2Ch)
template <class Base>
Bool RA3EngineAI<Base>::isSkirmishAI()
{
	return !old() || idle() || Base::isSkirmishAI();
}

// (AIPlayer's +30h 8805C0: nullptr; AISkirmishPlayer's 816270: looked for again every 5 seconds)
template <class Base>
Player *RA3EngineAI<Base>::getAiEnemy()
{
	return idle() ? nullptr : Base::getAiEnemy();
}

// (707930: xor al, al; both vtables' +34h)
template <class Base>
Bool RA3EngineAI<Base>::checkBridges( Object *unit, Waypoint *way )
{
	return old() && !idle() ? Base::checkBridges(unit, way) : FALSE;
}

//-------------------------------------------------------------------------------------------------
// (815C40) its boxes are the module's +8Ch; Red Alert 3's SupplyWarehouseDockUpdate is our RA3OreNodeBehavior
template <class Base>
Bool RA3EngineAI<Base>::getSupplySourceBoxes( Object *source, Int *boxes ) const
{
	if (const RA3OreNodeBehavior *node = RA3OreNodeBehavior::of(source))
	{
		*boxes = node->getBoxesStored();
		return TRUE;
	}
	return Base::getSupplySourceBoxes(source, boxes);
}

template <class Base>
Bool RA3EngineAI<Base>::hasUncountedSupplies( Object *source ) const
{
	const RA3OreNodeBehavior *node = RA3OreNodeBehavior::of(source);
	return node != nullptr && node->hasSupplies();
}

template <class Base>
Bool RA3EngineAI<Base>::isSupplyCenter( Object *bldg ) const
{
	return Base::isSupplyCenter(bldg) ||
		(RA3QueueDockBehavior::of(bldg) != nullptr && RA3OreNodeBehavior::of(bldg) == nullptr);
}

//-------------------------------------------------------------------------------------------------
RA3EngineAIPlayer::RA3EngineAIPlayer( Player *p ) : RA3EngineAI<AIPlayer>(p)
{
}

RA3EngineAIPlayer::~RA3EngineAIPlayer()
{
}

// (806EB0) the build list as it is: its initial buildings are put up, the others have one rebuild more. (Zero Hour's also
// adds the player's factories to the list and works out the base's middle)
void RA3EngineAIPlayer::newMap()
{
	if (idle())
		return;
	if (old())
	{
		AIPlayer::newMap();
		return;
	}
	for (BuildListInfo *info = m_player->getBuildList(); info; info = info->getNext())
	{
		const ThingTemplate *plan = info->getTemplateName().isEmpty() ? nullptr : TheThingFactory->findTemplate(info->getTemplateName());
		if (plan == nullptr)
			continue;
		if (info->isInitiallyBuilt())
			buildStructureNow(plan, info);
		else
			info->incrementNumRebuilds();
	}
}

//-------------------------------------------------------------------------------------------------
RA3EngineSkirmishPlayer::RA3EngineSkirmishPlayer( Player *p ) : RA3EngineAI<AISkirmishPlayer>(p)
{
}

RA3EngineSkirmishPlayer::~RA3EngineSkirmishPlayer()
{
}

// (vtable C5A0C0 +18h = 5FF8A0: retn)
void RA3EngineSkirmishPlayer::newMap()
{
	if (old() && !idle())
		AISkirmishPlayer::newMap();
}
