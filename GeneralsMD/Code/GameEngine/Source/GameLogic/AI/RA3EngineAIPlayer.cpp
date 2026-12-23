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

#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/ThingFactory.h"
#include "GameLogic/Module/RA3OreNodeBehavior.h"
#include "GameLogic/Module/RA3QueueDockBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3EngineAIPlayer.h"
#include "GameLogic/SidesList.h"

//-------------------------------------------------------------------------------------------------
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
	if (!idle())
		Base::onUnitProduced(factory, unit);
}

template <class Base>
void RA3EngineAI<Base>::onStructureProduced( Object *factory, Object *structure )
{
	if (!idle())
		Base::onStructureProduced(factory, structure);
}

template <class Base>
void RA3EngineAI<Base>::buildSpecificAITeam( TeamPrototype *teamProto, Bool priorityBuild )
{
	if (!idle())
		Base::buildSpecificAITeam(teamProto, priorityBuild);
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
