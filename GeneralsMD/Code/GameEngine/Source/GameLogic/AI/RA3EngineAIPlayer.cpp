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
// CustomSageEngine: see RA3EngineAIPlayer.h (the addresses are Red Alert 3 1.12's)
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"

#include "Common/SageGame.h"
#include "Common/RA3Team.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "Common/BuildAssistant.h"
#include "Common/GameState.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3Player.h"
#include "Common/RandomValue.h"
#include "Common/SageSettings/SageAIDataSettings.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/WellKnownKeys.h"
#include "Common/Xfer.h"
#include "GameLogic/CC3EngineAIPlayer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3EngineAIPlayer.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/SageStateMachine.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/SidesList.h"

namespace
{

Bool logs()
{
	static const char *const s_on = getenv("CSE_RA3_TEAM_BUILD_LOG");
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

/// where a team stops: said again only when it is another place or reason
void sayStop( Player *player, const AsciiString &team, const std::string &why )
{
	static std::map<std::string, std::string> s_last;
	std::string &last = s_last[std::string(KEYNAME(player->getPlayerNameKey()).str()) + '|' + team.str()];
	if (last == why)
		return;
	last = why;
	fprintf(stderr, "[ra3team] f%u %s '%s': stops, %s\n", TheGameLogic->getFrame(), KEYNAME(player->getPlayerNameKey()).str(), team.str(), why.c_str());
	fflush(stderr);
}

const char *nameOf( CanMakeType answer )
{
	switch (answer)
	{
		case CANMAKE_OK: return "it may, but does not take it";
		case CANMAKE_NO_PREREQ: return "a prerequisite is missing";
		case CANMAKE_NO_MONEY: return "no money";
		case CANMAKE_FACTORY_IS_DISABLED: return "the factory is disabled";
		case CANMAKE_QUEUE_FULL: return "the queue is full";
		case CANMAKE_PARKING_PLACES_FULL: return "no parking place";
		case CANMAKE_MAXED_OUT_FOR_PLAYER: return "as many as the player may have";
	}
	return "?";
}

/// each of the player's factories, and what is wrong with it for that unit
std::string factoriesOf( const Player *player, const ThingTemplate *thing )
{
	std::string all;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->getControllingPlayer() != player || !(obj->isKindOf(KINDOF_FS_FACTORY) || obj->getProductionUpdateInterface() != nullptr))
			continue;
		const ProductionUpdateInterface *production = obj->getProductionUpdateInterface();
		all += all.empty() ? "" : "; ";
		all += nameOf(obj);
		all += !obj->isKindOf(KINDOF_FS_FACTORY) ? ": not an FS_FACTORY"
			: obj->isEffectivelyDead() ? ": dead"
			: obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) ? ": under construction"
			: obj->testStatus(OBJECT_STATUS_SOLD) ? ": being sold"
			: obj->isDisabled() ? ": disabled"
			: production == nullptr ? ": produces nothing"
			: !TheBuildAssistant->isPossibleToMakeUnit(obj, thing) ? ": cannot make it (no button, or not allowed)"
			: production->getProductionCount() > 0 ? ": busy" : ": idle, it could";
	}
	return all.empty() ? "the player has no factory" : all;
}

/// (807120, E1) the bounding box of a player's structures
void playerStructureBounds( Region2D *bounds, Int playerNdx )
{
	bounds->zero();
	Player *player = ThePlayerList->getNthPlayer(playerNdx);
	if (player == nullptr)
		return;
	Bool first = TRUE;
	for (const TeamPrototype *proto : *player->getPlayerTeams())
	{
		for (DLINK_ITERATOR<Team> teamIt = proto->iterate_TeamInstanceList(); !teamIt.done(); teamIt.advance())
		{
			Team *team = teamIt.cur();
			if (team == nullptr)
				continue;
			for (DLINK_ITERATOR<Object> objIt = team->iterate_TeamMemberList(); !objIt.done(); objIt.advance())
			{
				Object *obj = objIt.cur();
				if (obj == nullptr || !obj->isKindOf(KINDOF_STRUCTURE))
					continue;
				const Coord3D &pos = *obj->getPosition();
				if (first)
				{
					bounds->lo.x = bounds->hi.x = pos.x;
					bounds->lo.y = bounds->hi.y = pos.y;
					first = FALSE;
				}
				else
					bounds->uniteWith(pos.asCoord2D());
			}
		}
	}
}

}

//-------------------------------------------------------------------------------------------------
// (822E50, E1)
void RA3EngineAI::Order::validateFactory( Player *thisPlayer )
{
	if (m_factoryID == INVALID_ID)
		return;
	Object *factory = TheGameLogic->findObjectByID(m_factoryID);
	if (factory == nullptr || factory->getControllingPlayer() != thisPlayer)
		m_factoryID = INVALID_ID;
}

// (834900, E1)
void RA3EngineAI::Order::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);

	AsciiString thingTemplateName = m_thing ? m_thing->getName() : AsciiString::TheEmptyString;
	xfer->xferAsciiString(&thingTemplateName);
	if (xfer->getXferMode() == XFER_LOAD)
		m_thing = TheThingFactory->findTemplate(thingTemplateName);

	xfer->xferObjectID(&m_factoryID);
	xfer->xferInt(&m_numCompleted);
	xfer->xferInt(&m_numRequired);
	xfer->xferBool(&m_required);
	xfer->xferBool(&m_isResourceGatherer);
}

//-------------------------------------------------------------------------------------------------
// (7F8190 -> 7EFE80 -> 83CB60, E1/E2)
RA3EngineAI::QueuedTeam::~QueuedTeam()
{
	for (Order *order = m_workOrders, *next = nullptr; order != nullptr; order = next)
	{
		next = order->m_next;
		delete order;
	}
	if (m_team != nullptr)
		m_team->setActive();
	m_workOrders = nullptr;
}

// (83DC70, E1; ~QueuedTeam 7EFE80 -> 83CB60)
void RA3EngineAI::QueuedTeam::disband( Team *newTeam )
{
	AsciiString teamName = m_team->getPrototype()->getName();
	teamName.concat(" - team disbanded, build time expired.");
	TheScriptEngine->AppendDebugMessage(teamName, FALSE);
	if (newTeam != nullptr && m_team != newTeam)
	{
		m_team->transferUnitsTo(newTeam);
		const char *old = CSE_LOGIC_ENV("CSE_RA3_TEAM_TIMEOUT_DISBAND_OLD");
		if (!Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1'))
		{
			if (!m_team->getPrototype()->getIsSingleton())
				deleteInstance(m_team);
			m_team = nullptr;
		}
	}
}

// (806F50, E1)
void RA3EngineAI::QueuedTeam::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);

	UnsignedShort workOrderCount = 0;
	for (Order *workOrder = m_workOrders; workOrder != nullptr; workOrder = workOrder->m_next)
		++workOrderCount;
	xfer->xferUnsignedShort(&workOrderCount);

	if (xfer->getXferMode() == XFER_SAVE)
	{
		for (Order *workOrder = m_workOrders; workOrder != nullptr; workOrder = workOrder->m_next)
			xfer->xferSnapshot(workOrder);
	}
	else
	{
		if (m_workOrders != nullptr)
		{
			DEBUG_CRASH(("RA3EngineAI::QueuedTeam::xfer - m_workOrders should be null before loading"));
			throw SC_INVALID_DATA;
		}
		Order *last = nullptr;
		for (UnsignedShort i = 0; i < workOrderCount; ++i)
		{
			Order *workOrder = NEW Order;
			if (last == nullptr)
				m_workOrders = workOrder;
			else
				last->m_next = workOrder;
			last = workOrder;
			xfer->xferSnapshot(workOrder);
		}
	}

	xfer->xferBool(&m_priorityBuild);
	TeamID teamID = m_team ? m_team->getID() : TEAM_ID_INVALID;
	xfer->xferUser(&teamID, sizeof(TeamID));
	if (xfer->getXferMode() == XFER_LOAD)
		m_team = TheTeamFactory->findTeamByID(teamID);
	xfer->xferInt(&m_frameStarted);
	xfer->xferBool(&m_sentToStartLocation);
	xfer->xferBool(&m_stopQueueing);
	xfer->xferBool(&m_reinforcement);
	xfer->xferObjectID(&m_reinforcementID);
}

//-------------------------------------------------------------------------------------------------
// (815790, E1)
RA3EngineAI::RA3EngineAI( Player *p, Bool skirmish ) : AIPlayer(p), m_skirmish(skirmish)
{
	m_baseCenter.zero();
	m_frameLastBuildingBuilt = TheGameLogic ? (Int)TheGameLogic->getFrame() : 0;
	m_teamSeconds = (Int)SageAIDataSettings::get().m_teamSeconds;
	const char *v = CSE_LOGIC_ENV("CSE_RA3_MAP_AI_UNITS_OLD");
	p->setCanBuildUnits(skirmish || !(v != nullptr && v[0] == '1'));
}

RA3EngineAI::~RA3EngineAI()
{
	clearQueues();
}

void RA3EngineAI::clearQueues()
{
	for (QueuedTeam *team : m_buildQueue)
		delete team;
	m_buildQueue.clear();
	for (QueuedTeam *team : m_readyQueue)
		delete team;
	m_readyQueue.clear();
}

// (827F40, E1)
void RA3EngineAI::aiPreTeamDestroy( const Team *deletedTeam )
{
	for (auto it = m_buildQueue.begin(); it != m_buildQueue.end(); )
	{
		if ((*it)->m_team == deletedTeam)
		{
			QueuedTeam *team = *it;
			m_buildQueue.erase(it);
			delete team;
			it = m_buildQueue.begin();
		}
		else
			++it;
	}
	for (auto it = m_readyQueue.begin(); it != m_readyQueue.end(); )
	{
		if ((*it)->m_team == deletedTeam)
		{
			QueuedTeam *team = *it;
			m_readyQueue.erase(it);
			delete team;
			it = m_readyQueue.begin();
		}
		else
			++it;
	}
}

// (8289B0, E1) the version-1 save layout shared with AIPlayer::xfer so existing saves load back unchanged
void RA3EngineAI::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);

	UnsignedShort teamBuildQueueCount = static_cast<UnsignedShort>(m_buildQueue.size());
	xfer->xferUnsignedShort(&teamBuildQueueCount);
	if (xfer->getXferMode() == XFER_SAVE)
	{
		for (QueuedTeam *team : m_buildQueue)
			xfer->xferSnapshot(team);
	}
	else
	{
		if (!m_buildQueue.empty())
		{
			DEBUG_CRASH(("RA3EngineAI::xfer - build queue is not empty before loading"));
			throw SC_INVALID_DATA;
		}
		for (UnsignedShort i = 0; i < teamBuildQueueCount; ++i)
		{
			QueuedTeam *team = NEW QueuedTeam;
			m_buildQueue.push_back(team);
			xfer->xferSnapshot(team);
		}
	}

	UnsignedShort teamReadyQueueCount = static_cast<UnsignedShort>(m_readyQueue.size());
	xfer->xferUnsignedShort(&teamReadyQueueCount);
	if (xfer->getXferMode() == XFER_SAVE)
	{
		for (QueuedTeam *team : m_readyQueue)
			xfer->xferSnapshot(team);
	}
	else
	{
		if (!m_readyQueue.empty())
		{
			DEBUG_CRASH(("RA3EngineAI::xfer - ready queue is not empty before loading"));
			throw SC_INVALID_DATA;
		}
		for (UnsignedShort i = 0; i < teamReadyQueueCount; ++i)
		{
			QueuedTeam *team = NEW QueuedTeam;
			m_readyQueue.push_back(team);
			xfer->xferSnapshot(team);
		}
	}

	PlayerIndex playerIndex = m_player->getPlayerIndex();
	xfer->xferUser(&playerIndex, sizeof(PlayerIndex));
	if (playerIndex != m_player->getPlayerIndex())
	{
		DEBUG_CRASH(("RA3EngineAI::xfer - player index mismatch"));
		throw SC_INVALID_DATA;
	}

	xfer->xferBool(&m_readyToBuildTeam);
	xfer->xferBool(&m_readyToBuildStructure);
	xfer->xferInt(&m_teamTimer);
	xfer->xferInt(&m_structureTimer);
	xfer->xferInt(&m_buildDelay);
	xfer->xferInt(&m_teamDelay);
	xfer->xferInt(&m_teamSeconds);

	ObjectID unusedWarehouseID = INVALID_ID;
	xfer->xferObjectID(&unusedWarehouseID);
	xfer->xferInt(&m_frameLastBuildingBuilt);
	xfer->xferUser(&m_difficulty, sizeof(GameDifficulty));
	Int unusedSkillset = -1;
	xfer->xferInt(&unusedSkillset);

	xfer->xferCoord3D(&m_baseCenter);
	xfer->xferBool(&m_baseCenterSet);
	Real unusedBaseRadius = 10.0f;
	xfer->xferReal(&unusedBaseRadius);

	ObjectID unusedStructuresToRepair[2] = { INVALID_ID, INVALID_ID };
	xfer->xferUser(unusedStructuresToRepair, sizeof(unusedStructuresToRepair));
	ObjectID unusedRepairDozer = INVALID_ID;
	xfer->xferObjectID(&unusedRepairDozer);
	Int unusedStructuresInQueue = 0;
	xfer->xferInt(&unusedStructuresInQueue);
	Bool unusedDozerQueued = FALSE;
	xfer->xferBool(&unusedDozerQueued);
	Bool unusedDozerRepairing = FALSE;
	xfer->xferBool(&unusedDozerRepairing);
	Int unusedBridgeTimer = 0;
	xfer->xferInt(&unusedBridgeTimer);
}

//-------------------------------------------------------------------------------------------------
Bool RA3EngineAI::hasWork() const
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_ENGINE_AI_IDLE_OLD");
	if (v != nullptr && v[0] == '1')
		return TRUE;
	if (!m_buildQueue.empty() || !m_readyQueue.empty())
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
/// (82E310, E1) the first order, team by team, that this factory works for, that is not filled and that the unit will do for
static RA3EngineAI::Order *orderFor( RA3EngineAI::QueuedTeam *team, const Object *factory, const Object *unit )
{
	RA3EngineAI::Order *order = team->m_workOrders;
	while (order != nullptr && (order->m_factoryID != factory->getID() || order->m_numCompleted >= order->m_numRequired
		|| !unit->getTemplate()->isEquivalentTo(order->m_thing)))
		order = order->m_next;
	return order;
}

/** (82E310, E1) a unit has come out: it fills an order, joins the team, and walks on to the team's home, by where it is going already if it moves; the
	* factory is free for the order's next one. What the order gives its units is kept until the team begins (842910). In any case the teams are looked
	* at again at once. (Not here: its harvesters, and the DOZER it waits for (+96, +116), which want a build list, and Red Alert 3's maps have none) */
void RA3EngineAI::onUnitProduced( Object *factory, Object *unit )
{
	if (factory == nullptr || !hasWork())
		return;
	m_teamDelay = 0;
	QueuedTeam *queued = nullptr;
	Order *order = nullptr;
	for (QueuedTeam *candidate : m_buildQueue)
	{
		queued = candidate;
		order = orderFor(queued, factory, unit);
		if (order != nullptr)
			break;
	}
	if (order == nullptr)
		return;

	Team *team = queued->m_team;
	const TeamTemplateInfo *info = team->getPrototype()->getTemplateInfo();
	++order->m_numCompleted;
	say(m_player, team->getPrototype(), "%s (id %u) is made, %d of %d", nameOf(unit), (UnsignedInt)unit->getID(), order->m_numCompleted,
		order->m_numRequired);
	unit->setTeam(team);
	if (queued->m_reinforcement)
		queued->m_reinforcementID = unit->getID();
	AIUpdateInterface *ai = unit->getAIUpdateInterface();
	if (info->m_hasHomeLocation && ai != nullptr)
	{
		std::vector<Coord3D> way;
		if (ai->isMoving())
			way.push_back(*SageStateKernel::point(*ai->getRootStateMachine()));
		way.push_back(info->m_homeLocation);
		ai->aiFollowExitProductionPath(&way, nullptr, CMD_FROM_AI);
	}
	order->m_factoryID = INVALID_ID;
	if (queued->m_reinforcement)
		return;		// (its order gives nothing)
	const char *slotOld = CSE_LOGIC_ENV("CSE_RA3_TEAM_ORDER_SLOT_OLD");
	if (Sage::isRedAlert3Family() && !(slotOld != nullptr && slotOld[0] == '1') &&
	    order->m_slotIndex >= 0 && order->m_slotIndex < info->m_numUnitsInfo)
	{
		m_ordered[unit->getID()] = order->m_slotIndex;
		return;
	}
	for (Int i = 0; i < info->m_numUnitsInfo; ++i)
		if (TheThingFactory->findTemplate(info->m_unitsInfo[i].unitThingName) == order->m_thing)
		{
			m_ordered[unit->getID()] = i;
			return;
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

/// (8280A0, E1) a team's orders: the last put in comes first. What is beyond the least of a kind is not required
static RA3EngineAI::Order *ordersOf( const TeamTemplateInfo *info )
{
	RA3EngineAI::Order *first = nullptr;
	for (const Bool required : { false, true })
		for (Int i = 0; i < info->m_numUnitsInfo; ++i)
		{
			const TCreateUnitsInfo &kind = info->m_unitsInfo[i];
			const Int count = required ? kind.minUnits : kind.maxUnits - kind.minUnits;
			const ThingTemplate *thing = TheThingFactory->findTemplate(kind.unitThingName);
			if (thing == nullptr || count <= 0)
				continue;
			RA3EngineAI::Order *order = NEW RA3EngineAI::Order;
			order->m_thing = thing;
			order->m_factoryID = INVALID_ID;
			order->m_numRequired = count;
			order->m_required = required;
			order->m_slotIndex = i;
			order->m_next = first;
			first = order;
		}
	return first;
}

/** (8280A0, E1) a team is begun: not when he may not make units, nor, asked for at once, a single one that is there already; nor without a factory
	* for it, but without the money it waits. One asked for at once is the first of the queue, else it is the last. Its own actions run at once */
void RA3EngineAI::buildSpecificAITeam( TeamPrototype *teamProto, Bool priorityBuild )
{
	if (teamProto == nullptr || !m_player->getCanBuildUnits())
		return;
	const Team *only = priorityBuild && teamProto->getIsSingleton() ? TheTeamFactory->findTeam(teamProto->getName()) : nullptr;
	if (only != nullptr && only->hasAnyObjects())
		return;
	if (!canRecruit(teamProto) && lackFor(teamProto, FALSE) == LACKS_FACTORY)
	{
		say(m_player, teamProto, "not begun, no factory for it");
		return;
	}
	const TeamTemplateInfo *info = teamProto->getTemplateInfo();
	Order *const orders = ordersOf(info);
	if (orders == nullptr)
	{
		if (logs())
		{
			std::string why = info->m_numUnitsInfo == 0 ? "the map gives it no units" : "none of its units is known:";
			for (Int i = 0; i < info->m_numUnitsInfo; ++i)
				why += std::string(" ") + info->m_unitsInfo[i].unitThingName.str();
			sayStop(m_player, teamProto->getName(), why);
		}
		return;
	}
	QueuedTeam *queued = NEW QueuedTeam;
	queued->m_priorityBuild = priorityBuild;
	queued->m_workOrders = orders;
	queued->m_frameStarted = TheGameLogic->getFrame();
	queued->m_team = TheTeamFactory->createInactiveTeam(teamProto->getName());
	m_made.insert(queued->m_team->getID());
	if (priorityBuild)
		m_buildQueue.push_front(queued);
	else
		m_buildQueue.push_back(queued);
	m_teamDelay = 0;
	for (const Order *order = logs() ? orders : nullptr; order; order = order->m_next)
		say(m_player, teamProto, "begun, %d %s%s", order->m_numRequired, order->m_thing->getName().str(), order->m_required ? "" : " (if there are recruits)");
	if (info->m_executeActions)
		teamProto->runProductionActions(queued->m_team);
}

//-------------------------------------------------------------------------------------------------
/// (83D080; CC3 1.9 0x498D08) somebody of it is under construction, or in CC3/KW a HORDE has 0 contained members yet.
/// CSE_RA3_TEAM_WAITS_BUILT_OLD=1: not asked
static Bool waitsForBuilt( const Team *team )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TEAM_WAITS_BUILT_OLD");
	if (old != nullptr && old[0] == '1')
		return FALSE;
	const Bool checkHorde = CC3EngineAIPlayer::active();
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
	{
		if (it.cur()->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			return TRUE;
		if (checkHorde && it.cur()->isKindOf(KINDOF_HORDE))
			if (const ContainModuleInterface *contain = it.cur()->getContain())
				if (contain->getContainCount() == 0)
					return TRUE;
	}
	return FALSE;
}

Bool RA3EngineAI::isMakingTeam( const Team *team ) const
{
	for (const QueuedTeam *queued : m_buildQueue)
		if (queued->m_team == team && !queued->m_reinforcement)
			return TRUE;
	return m_made.count(team->getID()) != 0 && waitsForBuilt(team);
}

void RA3EngineAI::xferOrdered( Xfer *xfer, XferVersion version )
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
	if (loads)
		m_made.clear();
	if (version < 2)
		return;
	const std::vector<TeamID> made(m_made.begin(), m_made.end());
	count = static_cast<Int>(made.size());
	xfer->xferInt(&count);
	for (Int i = 0; i < count; ++i)
	{
		TeamID id = loads ? TEAM_ID_INVALID : made[i];
		xfer->xferUser(&id, sizeof(TeamID));
		m_made.insert(id);
	}
}

void RA3EngineAI::giveOrdered( Object *unit )
{
	m_made.erase(unit->getTeam()->getID());		// (it begins)
	const std::map<ObjectID, Int>::iterator found = m_ordered.find(unit->getID());
	if (found == m_ordered.end())
		return;
	const Int entry = found->second;
	m_ordered.erase(found);
	const char *v = CSE_LOGIC_ENV("CSE_RA3_TEAM_GIFTS_OLD");
	if (!(v != nullptr && v[0] == '1'))
		RA3Scripts::equipTeamUnit(unit, unit->getTeam()->getPrototype(), entry);
}

/// (82FA20: every 5 seconds; AISkirmishPlayer's 82FFA0: every 2, and never more than 3 to the next team)
void RA3EngineAI::doTeamBuilding()
{
	if (!m_player->getCanBuildUnits())
	{
		if (logs())
			sayStop(m_player, AsciiString("(all)"), "the player may not make units");
		return;
	}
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
/** (7F81B0, E1) the first of his FS_FACTORYs that is built, not sold, not disabled and can make it, with nothing to make; or, if a busy one will do,
	* the last such one. (Its third way, a busy one that makes an IsAutoBuilt thing of another kind, while the player's +4669 is set: no object of
	* Red Alert 3's data is IsAutoBuilt, E2) */
Object *RA3EngineAI::factoryFor( const ThingTemplate *thing, Bool busyOK ) const
{
	Object *busy = nullptr;
	for (Object *obj = thing ? TheGameLogic->getFirstObject() : nullptr; obj; obj = obj->getNextObject())
	{
		const Bool his = obj->getControllingPlayer() == m_player && obj->isKindOf(KINDOF_FS_FACTORY);
		if (!his || obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->testStatus(OBJECT_STATUS_SOLD) || obj->isDisabled())
			continue;
		const ProductionUpdateInterface *queue = obj->getProductionUpdateInterface();
		if (queue == nullptr || obj->isEffectivelyDead() || !TheBuildAssistant->isPossibleToMakeUnit(obj, thing))
			continue;
		if (queue->getProductionCount() == 0)
			return obj;
		busy = obj;
	}
	return busyOK ? busy : nullptr;
}

/// (7F8470's middle, E1) whether a team lets one go: the one 83B300 gives, one AIs may recruit from, or as a script has said
static Bool letsGo( Team *team, const Player *owner )
{
	if (team == nullptr || !team->isActive())
		return FALSE;
	return team->letsRecruit( team == RA3Player::givenTeam( owner ) || team->getPrototype()->getTemplateInfo()->m_isAIRecruitable );
}

/// (7F8470's middle, E1) his things equivalent to it, at any distance, whatever their team's priority: one that may be recruited or has no AI,
/// and is not held
Int RA3EngineAI::countRecruits( const ThingTemplate *thing ) const
{
	if (thing == nullptr)
		return 0;
	Int recruits = 0;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!obj->getTemplate()->isEquivalentTo(thing) || obj->getControllingPlayer() != m_player || !letsGo(obj->getTeam(), m_player))
			continue;
		const AIUpdateInterface *ai = obj->getAIUpdateInterface();
		if ((ai == nullptr || ai->isRecruitable()) && !obj->isDisabledByType(DISABLED_HELD))
			++recruits;
	}
	return recruits;
}

/** (83FD40, 83D720, E1) From the player's default team (in a mission the map's own, getSpareTeam) always the first one found, however far, till a nearer one comes; from another only when
	* that team matters less. A team marked for the AIs to recruit from lets them go whatever a script has said since (countRecruits heeds the
	* script: the original's two rules). The one taken stands his ground no more. (Not here: BuildVariations, Red Alert 3's data has none) */
Object *RA3EngineAI::recruitNear( Team *team, const ThingTemplate *thing, const Coord3D &from, Real reach ) const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TEAM_RECRUIT_OLD");
	if (old != nullptr && old[0] == '1')
		return team->tryToRecruit(thing, &from, reach);
	const auto urgency = []( Team *of ) { return of->getPrototype()->getTemplateInfo()->m_productionPriority; };
	const Team *spare = RA3Player::of(m_player)->getSpareTeam();
	Object *nearest = nullptr;
	Real least = reach * reach;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		Team *his = obj->getTeam();
		if (obj->isDestroyed() || his == nullptr || !his->isActive() || obj->getControllingPlayer() != m_player || !obj->getTemplate()->isEquivalentTo(thing))
			continue;
		const Bool isDefault = his == spare;
		if (!isDefault && urgency(his) >= urgency(team))
			continue;
		const AIUpdateInterface *ai = obj->getAIUpdateInterface();
		if (!(his->getPrototype()->getTemplateInfo()->m_isAIRecruitable || his->letsRecruit(isDefault)) || (ai != nullptr && !ai->isRecruitable())
			|| obj->isDisabledByType(DISABLED_HELD))
			continue;
		const Real way = sqr(from.x - obj->getPosition()->x) + sqr(from.y - obj->getPosition()->y);
		if (way <= least || (isDefault && nearest == nullptr))
		{
			nearest = obj;
			least = way;
		}
	}
	if (nearest != nullptr)
		RA3WeaponStatuses::set(nearest, "STAND_GROUND", FALSE);
	return nearest;
}

/** (7F8470, E1) for each kind of which there may be some: enough recruits for the least number, or a factory with nothing to do and the money for
	* those that are missing, all kinds together */
Bool RA3EngineAI::canRecruit( TeamPrototype *proto ) const
{
	const TeamTemplateInfo *info = proto->getTemplateInfo();
	Real toPay = 0.0f;
	for (const TCreateUnitsInfo *kind = info->m_unitsInfo, *end = kind + info->m_numUnitsInfo; kind != end; ++kind)
	{
		if (kind->maxUnits < 1)
			continue;
		const ThingTemplate *thing = TheThingFactory->findTemplate(kind->unitThingName);
		const Int recruits = countRecruits(thing);
		if (recruits >= kind->minUnits)
			continue;
		if (factoryFor(thing, FALSE) == nullptr)
			return FALSE;
		toPay += (Real)((kind->minUnits - recruits) * thing->calcCostToBuild(m_player));
		if ((Real)m_player->getMoney()->countMoney() < toPay)
			return FALSE;
	}
	return TRUE;
}

/// (7F8300, E1) CSE_RA3_ENGINE_AI_COST_OLD=1, and the other games: the cost keeps its fractions
static Real wholeCredits( Real cost )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ENGINE_AI_COST_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1') ? (Real)(Int)cost : cost;
}

/// (7F8300, E1) a player with a skirmish AI: never anything. For each kind of unit a factory, an idle one for one of them at least; and of
/// the money the share teamResourcesToBuild of what the middle number of each costs, whole credits after each kind and at the end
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
			cost = wholeCredits(0.5f * (Real)(kind.minUnits + kind.maxUnits) * (Real)thing->calcCostToBuild(m_player) + cost);
	}
	if ((Real)m_player->getMoney()->countMoney() < wholeCredits(cost * SageAIDataSettings::get().m_teamResourcesToBuild))
		return LACKS_MONEY;
	return anyIdle || !idleFactory ? LACKS_NOTHING : LACKS_FACTORY;
}

//-------------------------------------------------------------------------------------------------
/** (807360, E1) its condition holds (8432B0), there are fewer of it than there may be, none is being made, and then either recruits and factories
	* enough for its least (7F8470) or the money and an idle factory (7F8300) */
Bool RA3EngineAI::isAGoodIdeaToBuildTeam( TeamPrototype *proto )
{
	const TeamTemplateInfo *wants = proto->getTemplateInfo();
	if (!proto->evaluateProductionCondition())
	{
		if (wants->m_productionCondition.isNotEmpty())
			sayWhyNot(m_player, proto, "its condition does not hold");
		return FALSE;
	}
	if (wants->m_maxInstances <= proto->countTeamInstances())
	{
		sayWhyNot(m_player, proto, "as many as there may be");
		return FALSE;
	}
	for (const QueuedTeam *queued : m_buildQueue)
		if (queued->m_team->getPrototype() == proto)
		{
			sayWhyNot(m_player, proto, "one is being made");
			return FALSE;
		}
	if (canRecruit(proto))
		return TRUE;
	const Lack lack = lackFor(proto, TRUE);
	if (lack != LACKS_NOTHING)
		sayWhyNot(m_player, proto, lack == LACKS_MONEY ? "not enough money" : "no factory, or none that is idle");
	if (lack == LACKS_FACTORY && logs())
	{
		std::string why;
		const TeamTemplateInfo *info = proto->getTemplateInfo();
		for (Int i = 0; i < info->m_numUnitsInfo; ++i)
			if (const ThingTemplate *thing = TheThingFactory->findTemplate(info->m_unitsInfo[i].unitThingName))
				if (factoryFor(thing, FALSE) == nullptr)
					why += std::string(why.empty() ? "" : " | ") + thing->getName().str() + ": " + factoriesOf(m_player, thing);
		sayStop(m_player, proto->getName(), why);
	}
	return lack == LACKS_NOTHING;
}

/// (834530) one of the most urgent, by lot. The next one waits longer for a poor player, less for a rich one
Bool RA3EngineAI::selectTeamToBuild()
{
	const auto urgency = []( const TeamPrototype *proto ) { return proto->getTemplateInfo()->m_productionPriority; };
	std::vector<TeamPrototype *> good;
	for (TeamPrototype *proto : *m_player->getPlayerTeams())
		if (isAGoodIdeaToBuildTeam(proto))
			good.push_back(proto);
	Int most = -99999;
	for (const TeamPrototype *proto : good)
		most = std::max(most, urgency(proto));
	// a team to be filled goes first, if it matters more
	if (selectTeamToReinforce(most))
		return TRUE;
	good.erase(std::remove_if(good.begin(), good.end(), [&]( const TeamPrototype *proto ) { return urgency(proto) != most; }), good.end());
	if (good.empty() || most == -99999)
		return FALSE;
	TeamPrototype *const chosen = good[GameLogicRandomValue(0, (Int)good.size() - 1)];
	say(m_player, chosen, "chosen, one of %d at priority %d, money %u", (Int)good.size(), most, m_player->getMoney()->countMoney());
	buildSpecificAITeam(chosen, FALSE);

	m_readyToBuildTeam = FALSE;
	m_teamTimer = m_teamSeconds * LOGICFRAMES_PER_SECOND;
	const SageAIDataSettings &data = SageAIDataSettings::get();
	const Int money = (Int)m_player->getMoney()->countMoney();
	if (money < data.m_resourcesPoor)
		m_teamTimer = (Int)((Real)m_teamTimer / data.m_teamPoorMod);
	else if (money > data.m_resourcesWealthy)
		m_teamTimer = (Int)((Real)m_teamTimer / data.m_teamWealthyMod);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (82E870's inner loop, E1) the last kind a team has too few of and an idle factory could make; nullptr: none, or nobody of it is left
const ThingTemplate *RA3EngineAI::lackingIn( Team *team ) const
{
	if (!team->hasAnyUnits())
		return nullptr;
	const TeamTemplateInfo *info = team->getPrototype()->getTemplateInfo();
	const ThingTemplate *lacking = nullptr;
	for (Int i = 0; i < info->m_numUnitsInfo; ++i)
	{
		const Int most = info->m_unitsInfo[i].maxUnits;
		const ThingTemplate *thing = most >= 1 ? TheThingFactory->findTemplate(info->m_unitsInfo[i].unitThingName) : nullptr;
		if (thing == nullptr)
			continue;
		Int have = 0;
		team->countObjectsByThingTemplate(1, &thing, FALSE, &have);
		if (have < most && factoryFor(thing, FALSE) != nullptr)
			lacking = thing;
	}
	return lacking;
}

/// (82E870, E1) one unit for a team that is to be kept filled and matters more than minPriority: a recruit; else one is trained, unless the
/// player has a skirmish AI. CSE_RA3_TEAM_REINFORCE_OLD=1: none
Bool RA3EngineAI::selectTeamToReinforce( Int minPriority )
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_TEAM_REINFORCE_OLD");
	if (v != nullptr && v[0] == '1')
		return FALSE;
	// the most urgent such team, the last of those alike of one prototype; none of which one is being made
	Team *team = nullptr;
	const ThingTemplate *lacking = nullptr;
	for (TeamPrototype *proto : *m_player->getPlayerTeams())
	{
		Bool queued = FALSE;
		for (const QueuedTeam *inQueue : m_buildQueue)
			queued = queued || inQueue->m_team->getPrototype() == proto;
		const TeamTemplateInfo *info = proto->getTemplateInfo();
		if (queued || !info->m_automaticallyReinforce || info->m_productionPriority <= minPriority)
			continue;
		for (DLINK_ITERATOR<Team> it = proto->iterate_TeamInstanceList(); !it.done() && it.cur()->hasPlace(); it.advance())
			if (const ThingTemplate *thing = lackingIn(it.cur()))
			{
				team = it.cur();
				lacking = thing;
				minPriority = info->m_productionPriority;
			}
	}
	if (team == nullptr)
		return FALSE;
	say(m_player, team->getPrototype(), "is to have one more %s", lacking->getName().str());

	// the order goes to the head of the queue, but a player with a skirmish AI has none: he only recruits
	QueuedTeam *queued = nullptr;
	if (m_player->getSkirmishAI() == nullptr)
	{
		queued = NEW QueuedTeam;
		queued->m_reinforcement = TRUE;
		queued->m_frameStarted = TheGameLogic->getFrame();
		queued->m_team = team;
		queued->m_workOrders = NEW Order;
		queued->m_workOrders->m_thing = lacking;
		queued->m_workOrders->m_numRequired = 1;
		queued->m_workOrders->m_required = TRUE;
		m_buildQueue.push_front(queued);
	}
	m_teamDelay = 0;

	// a recruit near its first member, or near the team's home, stops where he is
	const std::vector<Object *> members = RA3Team::membersInOrder(team);
	const Object *first = members.empty() ? nullptr : members.front();
	const Coord3D from = first != nullptr ? *first->getPosition() : team->getPrototype()->getTemplateInfo()->m_homeLocation;
	Object *recruit = recruitNear(team, lacking, from, SageAIDataSettings::get().m_maxRecruitDistance);
	if (recruit == nullptr)
	{
		if (queued != nullptr)
			startTraining(queued->m_workOrders, FALSE, team->getName());
		return TRUE;
	}
	if (queued != nullptr)
	{
		queued->m_workOrders->m_numCompleted = 1;
		queued->m_reinforcementID = recruit->getID();
	}
	recruit->setTeam(team);
	if (AIUpdateInterface *ai = recruit->getAIUpdateInterface())
		ai->aiIdle(CMD_FROM_AI);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (8229F0) only at one with nothing to make, also for a priority team. An order whose factory lost it is given there again
Bool RA3EngineAI::startTraining( Order *order, Bool busyOK, AsciiString teamName )
{
	const Bool given = order->m_factoryID != INVALID_ID;
	Object *factory = given ? TheGameLogic->findObjectByID(order->m_factoryID) : factoryFor(order->m_thing, busyOK);
	ProductionUpdateInterface *queue = factory != nullptr ? factory->getProductionUpdateInterface() : nullptr;
	if (queue != nullptr && queue->getProductionCount() == 0)
	{
		if (queue->queueCreateUnit(order->m_thing, queue->requestUniqueUnitID()))
		{
			order->m_factoryID = factory->getID();
			if (logs())
				fprintf(stderr, "[ra3team] f%u %s '%s': %s trains %s\n", TheGameLogic->getFrame(), KEYNAME(m_player->getPlayerNameKey()).str(),
					teamName.str(), nameOf(factory), order->m_thing->getName().str());
			return TRUE;
		}
		if (logs())
			sayStop(m_player, teamName, std::string(nameOf(factory)) + " does not queue " + order->m_thing->getName().str() + ": "
				+ nameOf(queue->canQueueCreateUnit(order->m_thing)));
	}
	else if (logs())
		sayStop(m_player, teamName, given && queue != nullptr ? "waits for its factory"
			: std::string(order->m_thing->getName().str()) + ": " + factoriesOf(m_player, order->m_thing));
	return FALSE;
}

/** (82F5A0's inner loop, E1) as many as an order still wants, the nearest first: near the team's home, or without one the middle of the base, no
	* farther than maxRecruitDistance, and they walk there; with neither from anywhere (100000), and they stop. Each one starts the team */
void RA3EngineAI::recruitFor( Team *team, Order *order )
{
	const TeamTemplateInfo *info = team->getPrototype()->getTemplateInfo();
	Coord3D home = info->m_homeLocation;
	const Bool near_ = info->m_hasHomeLocation || getBaseCenter(&home);
	const Real reach = near_ ? SageAIDataSettings::get().m_maxRecruitDistance : 100000.0f;
	while (order->m_numCompleted < order->m_numRequired)
	{
		Object *recruit = recruitNear(team, order->m_thing, home, reach);
		if (recruit == nullptr)
			return;
		++order->m_numCompleted;
		say(m_player, team->getPrototype(), "recruits %s (id %u), %d of %d", nameOf(recruit), (UnsignedInt)recruit->getID(), order->m_numCompleted,
			order->m_numRequired);
		recruit->setTeam(team);
		AIUpdateInterface *ai = recruit->getAIUpdateInterface();
		if (ai != nullptr && near_)
			ai->aiMoveToPosition(&home, CMD_FROM_AI);
		else if (ai != nullptr)
			ai->aiIdle(CMD_FROM_AI);
		team->setActive();
	}
}

/// (82F5A0, E1) each order of each team in the queue is recruited for; what is beyond the least a team needs is never trained. (Its first step, a
/// harvester for the build list: Red Alert 3's maps have no such list)
void RA3EngineAI::manTeams()
{
	for (const QueuedTeam *queued : m_buildQueue)
	{
		for (Order *order = queued->m_workOrders; order; order = order->m_next)
		{
			recruitFor(queued->m_team, order);
			const Bool trains = order->m_required && order->m_numCompleted < order->m_numRequired;
			if (trains || m_player->getSkirmishAI() == nullptr)
				order->validateFactory(m_player);
			if (trains)
				startTraining(order, queued->m_priorityBuild, queued->m_team->getName());
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3EngineAI::toReady( QueuedTeam *team )
{
	m_buildQueue.remove(team);
	m_readyQueue.push_front(team);
}

namespace
{

/// CSE_RA3_TEAM_QUEUE_OLD=1, and non-SAGE-2.0 engine AI: a team's time and its number looked at together, and every team once
Bool queueAsOriginal()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TEAM_QUEUE_OLD");
	return (Sage::isRedAlert3Family() || CC3EngineAIPlayer::active()) && !(old != nullptr && old[0] == '1');
}

/// what is there of a team's orders
struct Roll
{
	Int arrived = 0;			///< all kinds together
	Bool full = TRUE;			///< the least of each kind is there
	Bool willBeFull = TRUE;		///< ... counting the one each factory is making
	Bool atFactory = FALSE;
};

Roll callRoll( const RA3EngineAI::QueuedTeam *team )
{
	Roll roll;
	for (const RA3EngineAI::Order *order = team->m_workOrders; order; order = order->m_next)
	{
		const Bool making = order->m_factoryID != INVALID_ID;
		roll.arrived += order->m_numCompleted;
		roll.atFactory = roll.atFactory || making;
		if (!order->m_required)
			continue;
		roll.full = roll.full && order->m_numCompleted >= order->m_numRequired;
		roll.willBeFull = roll.willBeFull && order->m_numCompleted + (making ? 1 : 0) >= order->m_numRequired;
	}
	return roll;
}

/** a queue walked as 828560 and 822B90 do (E1): after a team has left it, on from the second of what is left: the first one is passed over this
	* frame, and the ones before are looked at again (a bug of the original's, kept) */
template <class Fill, class Look>
void walkQueue( Fill fill, Look leaves )
{
	std::vector<RA3EngineAI::QueuedTeam *> queue = fill();
	for (size_t i = 0; i < queue.size(); ++i)
		if (leaves(queue[i]) && queueAsOriginal())
		{
			queue = fill();
			i = 0;
		}
}

/// one of a team stands idle, dead or not
Bool anyIdle( Team *team )
{
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
		if (const AIUpdateInterface *ai = it.cur()->getAIUpdateInterface())
			if (ai->isIdle())
				return TRUE;
	return FALSE;
}

/// (83CF60, E1) all that live and have an AI stand idle
Bool allIdle( Team *team )
{
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
	{
		const AIUpdateInterface *ai = it.cur()->isEffectivelyDead() ? nullptr : it.cur()->getAIUpdateInterface();
		if (ai != nullptr && !ai->isIdle())
			return FALSE;
	}
	return TRUE;
}

/** (83DC70, E1; its test at 83DC97, E2) who gets the things of a team that is given up: the map scripts' "team<Name>", in a mission or not. The
	* teams that are marked (+36) go into his default team: that one itself (854FDC), which is left as it is, and those of the skirmish AI's tactics
	* (555ED0, from 880690 and 8BC160), which ours never takes out of it. CSE_RA3_TEAM_DISBAND_OLD=1, and the other games: the default team */
Team *heirOf( Player *player, const Team *team )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TEAM_DISBAND_OLD");
	const RA3Player *owner = RA3Player::of(player);
	if (owner == nullptr || !Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1') || team == player->getDefaultTeam())
		return player->getDefaultTeam();
	return owner->getScriptTeam();
}

}

/// (828560's first half, E1) out of time (its teamInitialIdleSeconds): dismissed if its least will not be there with what is being made now; else
/// it goes on as soon as no factory works for it
Bool RA3EngineAI::timeIsUp( QueuedTeam *team )
{
	const Int limit = team->m_team->getPrototype()->getTemplateInfo()->m_initialIdleFrames;
	if (limit < 1 || TheGameLogic->getFrame() <= (UnsignedInt)(team->m_frameStarted + limit))
		return FALSE;
	const Roll roll = callRoll(team);
	if (!roll.willBeFull)
	{
		m_buildQueue.remove(team);
		say(m_player, team->m_team->getPrototype(), "dismissed, out of time");
		m_made.erase(team->m_team->getID());
		team->disband(heirOf(m_player, team->m_team));
		delete team;
		return TRUE;
	}
	if (roll.atFactory)
		return FALSE;
	say(m_player, team->m_team->getPrototype(), "complete with %d, gathers", roll.arrived);
	toReady(team);
	return TRUE;
}

/// (828560's second half, E1) the least of each kind and somebody at all: it gathers; until then its own actions run whenever one of it is idle
Bool RA3EngineAI::isComplete( QueuedTeam *team )
{
	const Roll roll = callRoll(team);
	if (roll.full && roll.arrived > 0)
	{
		say(m_player, team->m_team->getPrototype(), "complete with %d, gathers", roll.arrived);
		toReady(team);
		return TRUE;
	}
	TeamPrototype *proto = const_cast<TeamPrototype *>(team->m_team->getPrototype());
	if (proto->getTemplateInfo()->m_executeActions && anyIdle(team->m_team))
		proto->runProductionActions(team->m_team);
	return FALSE;
}

/// (828560, E1) the time of all of them first, then whether they are complete
void RA3EngineAI::checkQueuedTeams()
{
	const auto queue = [this]()
	{
		return std::vector<QueuedTeam *>(m_buildQueue.begin(), m_buildQueue.end());
	};
	if (queueAsOriginal())
	{
		walkQueue(queue, [this](QueuedTeam *team) { return timeIsUp(team); });
		walkQueue(queue, [this](QueuedTeam *team) { return isComplete(team); });
	}
	else
		walkQueue(queue, [this](QueuedTeam *team) { return timeIsUp(team) || isComplete(team); });
}

/** (822B90, E1) a team that gathers starts when all of it that live stand idle, or a minute after its making began; when it has actions of its own,
	* as soon as one stands idle. One who was made to join a team: he alone counts, and he is told to join; nobody there any more: at once */
Bool RA3EngineAI::starts( QueuedTeam *team )
{
	const Object *joiner = team->m_reinforcement ? TheGameLogic->findObjectByID(team->m_reinforcementID) : nullptr;
	AIUpdateInterface *joinerAI = joiner != nullptr ? const_cast<Object *>(joiner)->getAIUpdateInterface() : nullptr;
	Bool all = TRUE, one = FALSE;
	if (!team->m_reinforcement)
	{
		all = allIdle(team->m_team);
		one = anyIdle(team->m_team);
	}
	else if (joinerAI != nullptr)
		all = one = joinerAI->isIdle();
	TeamPrototype *proto = const_cast<TeamPrototype *>(team->m_team->getPrototype());
	const Bool ownActions = one && proto->getTemplateInfo()->m_executeActions && proto->hasProductionActions();
	const Bool late = TheGameLogic->getFrame() > (UnsignedInt)team->m_frameStarted + 60 * LOGICFRAMES_PER_SECOND;
	if (!all && !ownActions && !late)
		return FALSE;
	m_readyQueue.remove(team);
	say(m_player, proto, "%s, %s", team->m_reinforcement ? "the new one joins it" : "starts", all ? "all idle" : ownActions ? "it has actions" : "a minute is over");
	if (!team->m_reinforcement)
		team->m_team->setActive();
	else if (joinerAI != nullptr)
		joinerAI->joinTeam();
	delete team;
	return TRUE;
}

void RA3EngineAI::checkReadyTeams()
{
	walkQueue([this]()
	{
		return std::vector<QueuedTeam *>(m_readyQueue.begin(), m_readyQueue.end());
	}, [this](QueuedTeam *team) { return starts(team); });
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

/// (82EE30 mends the bridges 822AD0 has been told of, and is not here: 822AD0's only way in is 838A10, which nothing was found to call, the script action
/// PLAYER_REPAIR_NAMED_STRUCTURE is not in 1.12, and no object of the data is a DOZER, E2)
/// (806680, E1) one of the list's stands from the start. (Not here: its script, +52, is run, and its production queue told, +44: the maps have no such list)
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
	// (its last step, asking the exit for its natural rally point, leaves nothing behind)
	const char *old = CSE_LOGIC_ENV("CSE_RA3_LISTED_SCRIPT_OLD");
	if (!Sage::tiberiumGame() && !(old != nullptr && old[0] == '1'))
		RA3Scripts::runNamedScript(info->getScript());
}

/// (806EB0, E1) each entry of his build list whose template there is: put up if it stands from the start (placeListed), else one rebuild more,
/// unless it has any number
void RA3EngineAIPlayer::newMap()
{
	BuildListInfo *entry = m_player->getBuildList();
	for (; entry != nullptr; entry = entry->getNext())
	{
		const AsciiString name = entry->getTemplateName();
		const ThingTemplate *building = name.isEmpty() ? nullptr : TheThingFactory->findTemplate(name);
		if (building == nullptr)
			continue;
		if (!entry->isInitiallyBuilt())
			entry->incrementNumRebuilds();
		else
			placeListed(entry, building, m_player);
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

/** (815FC0 -> 841B20, 841CE0, E2) meant to be: he has both units and something to build with. But 841B20 asks for things of every kind there is at once
	* (83A400 turns the empty mask round), which nothing is: nobody is strong, so the enemy is chosen anew each time and all count as crippled. A bug
	* of the original's, kept. CSE_RA3_ENGINE_AI_ENEMY_OLD=1, and the other games: as it was meant */
static Bool isStrong( const Player *player )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ENGINE_AI_ENEMY_OLD");
	if (Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1'))
		return FALSE;
	return player->hasAnyUnits() && player->hasAnyBuildFacility();
}

/// (815FC0; CC3 1.9 0x58E6DE, E1) CSE_RA3_ENGINE_AI_CREEPS_OLD=1: PlyrCreeps may be the enemy, as before
static Bool isCreeps( const Player *player )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ENGINE_AI_CREEPS_OLD");
	return (Sage::isRedAlert3Family() || CC3EngineAIPlayer::active()) && !(old != nullptr && old[0] == '1')
		&& player->getPlayerNameKey() == NAMEKEY("PlyrCreeps");
}

/** (815FC0, E1) kept while he has units and something to build with. Else the nearest enemy that has anything, by the middle of his buildings;
	* a crippled one counts as 5e11 away, each computer already after him adds 500 squared, one that is after me takes 25 squared off.
	* Never PlyrCreeps */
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
		if (m_player->getRelationship(RA3Player::givenTeam( other )) != ENEMIES || !other->hasAnyObjects() || isCreeps(other))
			continue;
		Real worth = HUGE_DIST * HUGE_DIST * 0.5f;		// a crippled one: only if there is no other
		if (isStrong(other))
		{
			Region2D base;
			playerStructureBounds(&base, i);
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
// (828E10, E1) the same as AISkirmishPlayer's, so that either class reads what the other one saved
void RA3EngineSkirmishPlayer::xfer( Xfer *xfer )
{
	XferVersion version = 1;
	xfer->xferVersion(&version, 1);
	RA3EngineAI::xfer(xfer);
	for (Int &count : m_baseDefenses)
		xfer->xferInt(&count);
	for (Real &angle : m_baseDefenseAngles)
		xfer->xferReal(&angle);
}
