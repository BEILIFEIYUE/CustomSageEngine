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

// RA3EngineAIPlayerOld.cpp ///////////////////////////////////////////////////////////////////////
// CustomSageEngine: see RA3EngineAIPlayerOld.h
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"

#include "Common/LogicSwitch.h"
#include "Common/GlobalData.h"
#include "Common/SageGame.h"
#include "Common/Player.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3OreNodeBehavior.h"
#include "GameLogic/Module/RA3QueueDockBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3EngineAIPlayerOld.h"
#include "GameLogic/SidesList.h"

namespace
{

Bool isSet( const char *v )
{
	return v != nullptr && v[0] == '1';
}

/// CSE_RA3_ENGINE_AI_OLD=1
Bool old()
{
	return isSet(CSE_LOGIC_ENV("CSE_RA3_ENGINE_AI_OLD"));
}

}

//-------------------------------------------------------------------------------------------------
template <class Base>
Bool RA3EngineAIOld<Base>::idle() const
{
	return old() && this->m_player->getSkirmishAI() != nullptr;
}

template <class Base>
Bool RA3EngineAIOld<Base>::hasWork() const
{
	if (old() || isSet(CSE_LOGIC_ENV("CSE_RA3_ENGINE_AI_IDLE_OLD")))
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

template <class Base>
void RA3EngineAIOld<Base>::update()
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
	this->doBaseBuilding();
	this->checkReadyTeams();
	this->checkQueuedTeams();
	this->doTeamBuilding();
	this->updateBridgeRepair();
}

template <class Base>
Bool RA3EngineAIOld<Base>::computeSuperweaponTarget( const SpecialPowerTemplate *power, Coord3D *pos, Int playerNdx, Real weaponRadius )
{
	if (idle())
		return this->ZHAIPlayer::computeSuperweaponTarget(power, pos, playerNdx, weaponRadius);
	return Base::computeSuperweaponTarget(power, pos, playerNdx, weaponRadius);
}

template <class Base>
void RA3EngineAIOld<Base>::onUnitProduced( Object *factory, Object *unit )
{
	if (!idle() && hasWork())
		Base::onUnitProduced(factory, unit);
}

template <class Base>
void RA3EngineAIOld<Base>::onStructureProduced( Object *factory, Object *structure )
{
	if (!idle() && hasWork())
		Base::onStructureProduced(factory, structure);
}

template <class Base>
void RA3EngineAIOld<Base>::buildSpecificAITeam( TeamPrototype *teamProto, Bool priorityBuild )
{
	if (!idle())
		Base::buildSpecificAITeam(teamProto, priorityBuild);
}

template <class Base>
void RA3EngineAIOld<Base>::buildAIBaseDefense( Bool flank )
{
	if (!idle())
		Base::buildAIBaseDefense(flank);
}

template <class Base>
void RA3EngineAIOld<Base>::buildAIBaseDefenseStructure( const AsciiString &thingName, Bool flank )
{
	if (!idle())
		Base::buildAIBaseDefenseStructure(thingName, flank);
}

template <class Base>
void RA3EngineAIOld<Base>::buildSpecificAIBuilding( const AsciiString &thingName )
{
	if (!idle())
		Base::buildSpecificAIBuilding(thingName);
}

template <class Base>
void RA3EngineAIOld<Base>::recruitSpecificAITeam( TeamPrototype *teamProto, Real recruitRadius )
{
	if (!idle())
		Base::recruitSpecificAITeam(teamProto, recruitRadius);
}

template <class Base>
void RA3EngineAIOld<Base>::repairStructure( ObjectID structure )
{
	if (!idle())
		Base::repairStructure(structure);
}

template <class Base>
void RA3EngineAIOld<Base>::selectSkillset( Int skillset )
{
	if (!idle())
		Base::selectSkillset(skillset);
}

template <class Base>
Bool RA3EngineAIOld<Base>::isMakingTeam( const Team *team ) const
{
	for (DLINK_ITERATOR<TeamInQueue> it = this->iterate_TeamBuildQueue(); !it.done(); it.advance())
		if (it.cur()->m_team == team && !it.cur()->m_reinforcement)
			return TRUE;
	return FALSE;
}

/// Generals' keeps none: those of a save are left out
template <class Base>
void RA3EngineAIOld<Base>::xferOrdered( Xfer *xfer, XferVersion version )
{
	Int count = 0;
	xfer->xferInt(&count);
	for (Int i = 0; i < count; ++i)
	{
		ObjectID unit = INVALID_ID;
		Int entry = 0;
		xfer->xferObjectID(&unit);
		xfer->xferInt(&entry);
	}
	if (version < 2)
		return;
	count = 0;
	xfer->xferInt(&count);
	for (Int i = 0; i < count; ++i)
	{
		TeamID id = TEAM_ID_INVALID;
		xfer->xferUser(&id, sizeof(TeamID));
	}
}

template <class Base>
Bool RA3EngineAIOld<Base>::isSkirmishAI()
{
	return !old() || idle() || Base::isSkirmishAI();
}

template <class Base>
Player *RA3EngineAIOld<Base>::getAiEnemy()
{
	return idle() ? nullptr : Base::getAiEnemy();
}

template <class Base>
Bool RA3EngineAIOld<Base>::checkBridges( Object *unit, Waypoint *way )
{
	return old() && !idle() ? Base::checkBridges(unit, way) : FALSE;
}

template <class Base>
Bool RA3EngineAIOld<Base>::getSupplySourceBoxes( Object *source, Int *boxes ) const
{
	if (const RA3OreNodeBehavior *node = RA3OreNodeBehavior::of(source))
	{
		*boxes = node->getBoxesStored();
		return TRUE;
	}
	return Base::getSupplySourceBoxes(source, boxes);
}

template <class Base>
Bool RA3EngineAIOld<Base>::hasUncountedSupplies( Object *source ) const
{
	const RA3OreNodeBehavior *node = RA3OreNodeBehavior::of(source);
	return node != nullptr && node->hasSupplies();
}

template <class Base>
Bool RA3EngineAIOld<Base>::isSupplyCenter( Object *bldg ) const
{
	return Base::isSupplyCenter(bldg) ||
		(RA3QueueDockBehavior::of(bldg) != nullptr && RA3OreNodeBehavior::of(bldg) == nullptr);
}

//-------------------------------------------------------------------------------------------------
RA3EngineAIPlayerOld::RA3EngineAIPlayerOld( Player *p ) : RA3EngineAIOld<ZHAIPlayer>(p)
{
}

RA3EngineAIPlayerOld::~RA3EngineAIPlayerOld()
{
}

Bool RA3EngineAIPlayerOld::wanted()
{
	return old() || isSet(CSE_LOGIC_ENV("CSE_RA3_TEAM_BUILD_OLD"));
}

AIPlayer *RA3EngineAIPlayerOld::createLegacy( Player *p, Bool skirmish )
{
	if (TheGlobalData->m_ra3Only && Sage::isRedAlert3Family() && wanted())
	{
		if (skirmish)
			return newInstance(RA3EngineSkirmishPlayerOld)( p );
		return newInstance(RA3EngineAIPlayerOld)( p );
	}
	if (skirmish)
		return newInstance(AISkirmishPlayer)( p );
	return newInstance(ZHAIPlayer)( p );
}

// (806EB0) the build list as it is: its initial buildings are put up, the others have one rebuild more. (Zero Hour's also
// adds the player's factories to the list and works out the base's middle)
void RA3EngineAIPlayerOld::newMap()
{
	if (idle())
		return;
	if (old())
	{
		ZHAIPlayer::newMap();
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
RA3EngineSkirmishPlayerOld::RA3EngineSkirmishPlayerOld( Player *p ) : RA3EngineAIOld<AISkirmishPlayer>(p)
{
}

RA3EngineSkirmishPlayerOld::~RA3EngineSkirmishPlayerOld()
{
}

// (vtable C5A0C0 +18h = 5FF8A0: retn)
void RA3EngineSkirmishPlayerOld::newMap()
{
	if (old() && !idle())
		AISkirmishPlayer::newMap();
}
