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

// RA3ActionManager.cpp -- see RA3ActionManager.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RA3ActionManager.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/CC3Horde.h"
#include "GameLogic/Module/CC3SupplyTruckAIUpdate.h"
#include "GameLogic/Module/CC3TiberiumCrystalBehavior.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/ParkingPlaceBehavior.h"
#include "GameLogic/Module/RA3OpenContain.h"
#include "GameLogic/Module/RA3OreNodeBehavior.h"
#include "GameLogic/Module/RA3ParkingPlaceBehavior.h"
#include "GameLogic/Module/RA3QueueDockBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

//-------------------------------------------------------------------------------------------------
ActionManager *ActionManager::create()
{
	if (TheGlobalData && TheGlobalData->m_ra3Only)
		return NEW RA3ActionManager;
	return NEW ActionManager;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (R10.11): Red Alert 3's player sees the buildings in the fog (they are drawn there: GameClient, R10.10) and
/// may send his units to them (an engineer to a tech building: the user's issue 4, nothing happened): only the
/// shroud keeps a target out of reach. (Units in the fog are not drawn: nothing to click.)
/// GGC_RA3_FOGACTIONS=0: as Zero Hour's (to compare).
ObjectShroudStatus RA3ActionManager::getShroudOutOfReach() const
{
	const Bool fogActions = !GGC_LOGIC_ENV("GGC_RA3_FOGACTIONS") || GGC_LOGIC_ENV("GGC_RA3_FOGACTIONS")[0] != '0';
	return fogActions ? OBJECTSHROUD_SHROUDED : OBJECTSHROUD_FOGGED;
}

//-------------------------------------------------------------------------------------------------
/// an ore node (it must have ore and not be an enemy's), or a refinery (his own, with something to bring)
Bool RA3ActionManager::isOtherSupplyDock( const Object *obj, const Object *dest, Int boxes, Bool &allows ) const
{
	// (Command & Conquer 3: a crystal, for a harvester)
	if( CC3TiberiumCrystalBehavior::of( dest ) != nullptr )
	{
		allows = CC3SupplyTruckAIUpdate::of( obj ) != nullptr;
		return TRUE;
	}
	const RA3OreNodeBehavior *oreNode = RA3OreNodeBehavior::of( dest );
	const RA3QueueDockBehavior *dock = RA3QueueDockBehavior::of( dest );
	if( oreNode )
		allows = oreNode->hasSupplies() && dest->getRelationship( obj ) != ENEMIES;
	else
		allows = boxes != 0 && dest->getControllingPlayer() == obj->getControllingPlayer();
	return dock != nullptr || (oreNode != nullptr && !allows);
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) not the freeze
Bool RA3ActionManager::subduedShutsDoors() const
{
	return !RA3ObjectExtension::freezeTypeOn();
}

//-------------------------------------------------------------------------------------------------
Bool RA3ActionManager::judgesParking( const Object *aircraft, const Object *airfield, Bool &parks ) const
{
	if (!RA3ParkingPlaceBehavior::parkingDoorsFilterOn())
		return FALSE;
	for (BehaviorModule** i = airfield->getBehaviorModules(); *i; ++i)
	{
		ParkingPlaceBehaviorInterface* pp = (*i)->getParkingPlaceBehaviorInterface();
		if (pp == nullptr)
			continue;
		if (const RA3ParkingPlaceBehavior *ppb = dynamic_cast<const RA3ParkingPlaceBehavior *>(pp))
		{
			if (!ppb->canParkObject(aircraft))
				continue;
			if (ppb->hasReservedSpace(aircraft->getID()) || ppb->hasEmptySpace())
				return parks = TRUE;
			continue;
		}
		if (aircraft->getControllingPlayer() == airfield->getControllingPlayer())
		{
			if (pp->hasReservedSpace(aircraft->getID()))
				return parks = TRUE;
			if (pp->shouldReserveDoorWhenQueued(aircraft->getTemplate()) && pp->hasAvailableSpaceFor(aircraft->getTemplate()))
				return parks = TRUE;
		}
	}
	parks = FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E216 12-08, 9-3 SLAUGHTER) the CanAlwaysEnterObjectFilter (RA3SlaughterContain: the Soviet crane's): one it
/// takes may be told in whatever the container holds and its own transport slots (a vehicle has none)
Bool RA3ActionManager::alwaysMayEnter( const ContainModuleInterface *contain, const Object *obj ) const
{
	return RA3OpenContain::canAlwaysEnter( contain, obj );
}

//-------------------------------------------------------------------------------------------------
/// an engineer capturing one or a spy infiltrating one
Bool RA3ActionManager::entersFactionStructures( const ContainModuleInterface *contain ) const
{
	return RA3OpenContain::isEngineerContain(contain) || RA3OpenContain::isInfiltratorContain(contain);
}

//-------------------------------------------------------------------------------------------------
/// (OpenCNC, multi-game 1.3.8) a Command & Conquer 3 squad gets into what takes squads, its members after it when it is in
/// (CC3HordeContain::enter)
Bool RA3ActionManager::squadMayEnter( const Object *obj, const Object *container ) const
{
	if( obj->isKindOf( KINDOF_IGNORED_IN_GUI ) &&
			!( CC3HordeContain::enterOn() && CC3HordeContain::isMemberOfOneInside( obj, container ) ) )
		return FALSE;
	return !obj->isKindOf( KINDOF_MOB_NEXUS ) || ( CC3HordeContain::of( obj ) && CC3HordeContain::takesSquads( container ) );
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (multi-game 1.3.4): a Command & Conquer 3 squad attacks with its members (its own weapon only says how near
/// it goes, doing no damage): it can attack what one of them can; another squad: one of that squad's members
Bool RA3ActionManager::judgesAttack( const Object *obj, const Object *target, CommandSourceType commandSource, AbleToAttackType type, CanAttackResult &result ) const
{
	const CC3HordeContain *horde = CC3HordeContain::of( obj );
	if( horde == nullptr )
		return FALSE;
	if( const CC3HordeContain *enemy = CC3HordeContain::of( target ) )
		target = enemy->getNearestMember( obj );
	// (645BDF, 615F9D, 5FA46E) one of its members speaks for it. GGC_CC3_HORDE_ATTACK_OLD=1: any of them, as before
	if( CC3HordeContain::attackOn() )
	{
		result = TheActionManager->getCanAttackObject( horde->getSpeaker(), target, commandSource, type );
		return TRUE;
	}
	result = ATTACKRESULT_NOT_POSSIBLE;
	for( Int i = 0; target && i < horde->getMemberCount(); ++i )
	{
		const Object *member = TheGameLogic->findObjectByID( horde->getMember( i ) );
		const CanAttackResult r = member ? TheActionManager->getCanAttackObject( member, target, commandSource, type ) : ATTACKRESULT_NOT_POSSIBLE;
		if( r == ATTACKRESULT_POSSIBLE )
		{
			result = r;
			return TRUE;
		}
		if( r == ATTACKRESULT_POSSIBLE_AFTER_MOVING || (r == ATTACKRESULT_INVALID_SHOT && result == ATTACKRESULT_NOT_POSSIBLE) )
			result = r;
	}
	return TRUE;
}
