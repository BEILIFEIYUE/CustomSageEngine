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
#include "Common/CC3ActionManager.h"
#include "Common/RA3ActionManager.h"
#include "Common/SageGame.h"
#include "Common/ZHActionManager.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/CC3SupplyCenterDockUpdate.h"
#include "GameLogic/Module/CC3SupplyTruckAIUpdate.h"
#include "GameLogic/Module/CC3TiberiumCrystalBehavior.h"
#include "GameLogic/Module/CollideModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/DockUpdate.h"
#include "GameLogic/Module/ParkingPlaceBehavior.h"
#include "GameLogic/Module/RA3EncloseUpdate.h"
#include "GameLogic/Module/RA3HealContain.h"
#include "GameLogic/Module/RA3OpenContain.h"
#include "GameLogic/Module/RA3OreNodeBehavior.h"
#include "GameLogic/Module/RA3OreMinerBehavior.h"
#include "GameLogic/Module/RA3ParkingPlaceBehavior.h"
#include "GameLogic/Module/RA3QueueDockBehavior.h"
#include "GameLogic/Module/RA3TunnelTeleportContain.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3ObjectStatuses.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/Weapon.h"

//-------------------------------------------------------------------------------------------------
/// Red Alert 3's own rules below; CSE_RA3_ACTION_RULES_OLD=1: Generals', as before
static Bool ownRulesOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ACTION_RULES_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

static Bool hasStatus( const Object *obj, const char *status )
{
	return RA3WeaponStatuses::isOn( obj, status );
}

static Bool hasKind( const Object *obj, const char *kind )
{
	const RA3GameObjectTemplate &t = RA3GameObjectTemplate::of( obj->getTemplate() );
	const Int bit = RA3GameObjectTemplate::kindOfBit( kind );
	return bit >= 0 && t.hasKindOf() && t.hasKindOfBit( bit );
}

/// 6E24C0: the two do not belong to the same nano swarm hive, or one to none
static Bool inOtherHive( const Object *a, const Object *b )
{
	return RA3EncloseUpdate::inOtherZone( a, b );
}

/// 7D1670: the place (whatever is there, also what flies over it) is not in the one it belongs to
static Bool isPlaceInOtherHive( const Object *obj, const Coord3D &place )
{
	return RA3EncloseUpdate::isPlaceBarred( obj, place );
}

//-------------------------------------------------------------------------------------------------
/// 8383A0 (E1): a human player's order (a script's is not) to what is fogged or shrouded for him. (Its first question, a target whose number is
/// 99999996 to 99999999, is about stand-ins of the interface's that ours has none of)
static Bool inFogFor( const Object *source, const Object *target, CommandSourceType commandSource )
{
	if( commandSource == CMD_FROM_SCRIPT )
		return FALSE;
	const Player *orders = source->getControllingPlayer();
	if( orders == nullptr || orders->getPlayerType() != PLAYER_HUMAN )
		return FALSE;
	return target->getShroudedStatus( orders->getPlayerIndex() ) >= OBJECTSHROUD_FOGGED;
}

//-------------------------------------------------------------------------------------------------
/// Red Alert 3's own steps, and nothing of Generals' between them; CSE_RA3_ACTION_STEPS_OLD=1, CSE_RA3_ACTION_RULES_OLD=1, Command & Conquer 3
/// and Kane's Wrath: RA3ActionManagerOld.inl
static Bool ownStepsOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ACTION_STEPS_OLD");
	return ownRulesOn() && !(old != nullptr && old[0] == '1');
}

/// finished, not sold, there: what a building has to be for something to be done at it (83A470, 83A5E0, 83A9A0)
static Bool isOpenForUse( const Object *building )
{
	return !building->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) && !building->testStatus( OBJECT_STATUS_SOLD ) && !hasStatus( building, "NOT_IN_WORLD" );
}

/// what it has lost can be given back (body +60, +72)
static Bool isHurt( const BodyModuleInterface *body )
{
	return body->getHealth() != body->getMaxHealth();
}

//-------------------------------------------------------------------------------------------------
ActionManager *ActionManager::create()
{
	if (CC3ActionManager::isActive())
		return NEW CC3ActionManager;
	if (TheGlobalData && TheGlobalData->m_ra3Only)
		return NEW RA3ActionManager;
	return NEW ZHActionManager;
}

//-------------------------------------------------------------------------------------------------
/// 83A470 (E1): an ally's; an aircraft in the air at an AIRFIELD, anything else at a REPAIR_PAD; hurt, seen, in the same hive
Bool RA3ActionManager::canGetRepairedAt( const Object *obj, const Object *repairDest, CommandSourceType commandSource )
{
	if( !ownStepsOn() )
		return canGetRepairedAtOld( obj, repairDest, commandSource );
	if( obj == nullptr || repairDest == nullptr || obj->getRelationship( repairDest ) != ALLIES )
		return FALSE;
	if( obj->isEffectivelyDead() || obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || !isOpenForUse( repairDest ) )
		return FALSE;
	if( hasKind( obj, "AIRCRAFT" ) ? !obj->isAboveTerrain() || !hasKind( repairDest, "AIRFIELD" ) : !hasKind( repairDest, "REPAIR_PAD" ) )
		return FALSE;
	return isHurt( obj->getBodyModule() ) && !inFogFor( obj, repairDest, commandSource ) && !inOtherHive( obj, repairDest );
}

//-------------------------------------------------------------------------------------------------
/// 83A5E0, with 83A560 for a miner bringing its ore to a refinery of its own player's and 83A920 for one filling up at an ore node (E1): the
/// place alive and not disabled at all; neither being built; no forbidden status of the miner's (OreMinerBehavior), its box full or empty
Bool RA3ActionManager::canTransferSuppliesAt( const Object *obj, const Object *transferDest )
{
	if( !ownStepsOn() )
		return canTransferSuppliesAtOld( obj, transferDest );
	if( obj == nullptr || transferDest == nullptr || transferDest->isEffectivelyDead() || transferDest->isDisabled() )
		return FALSE;
	if( obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || !isOpenForUse( transferDest ) || obj->getAI() == nullptr )
		return FALSE;
	const RA3OreMinerBehavior *miner = RA3OreMinerBehavior::of( obj );
	if( miner == nullptr || miner->isForbiddenNow() || inOtherHive( obj, transferDest ) )
		return FALSE;
	if( hasKind( transferDest, "ORE_NODE" ) )
	{
		const RA3OreNodeBehavior *node = RA3OreNodeBehavior::of( transferDest );
		return node != nullptr && node->hasSupplies() && !hasStatus( obj, "CLONED" ) && miner->getNumberBoxes() < miner->getMaxBoxes();
	}
	return hasKind( transferDest, "REFINERY" ) && miner->getNumberBoxes() > 0 && transferDest->getControllingPlayer() == obj->getControllingPlayer();
}

//-------------------------------------------------------------------------------------------------
/// 83A790 (E1): one that can move and can get there; the only dock there is takes ore
Bool RA3ActionManager::canDockAt( const Object *obj, const Object *dockDest, CommandSourceType commandSource )
{
	if( !ownStepsOn() )
		return canDockAtOld( obj, dockDest, commandSource );
	if( hasKind( obj, "IMMOBILE" ) || hasStatus( obj, "IMMOBILE" ) )
		return FALSE;
	const RA3Pathfinder *grid = RA3Pathfinder::get();
	if( grid != nullptr && RA3Pathfinder::ra3ObjectReachOn() && !grid->ra3ObjectReach( obj, dockDest ) )		// (6AFFC0)
		return FALSE;
	return canTransferSuppliesAt( obj, dockDest );
}

//-------------------------------------------------------------------------------------------------
/// 83A9A0 (E1): an ally's HEAL_PAD, for infantry that is hurt; seen, in the same hive
Bool RA3ActionManager::canGetHealedAt( const Object *obj, const Object *healDest, CommandSourceType commandSource )
{
	if( !ownStepsOn() )
		return canGetHealedAtOld( obj, healDest, commandSource );
	if( obj == nullptr || healDest == nullptr || obj->getRelationship( healDest ) != ALLIES || healDest->isEffectivelyDead() )
		return FALSE;
	if( obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || !isOpenForUse( healDest ) )
		return FALSE;
	if( !hasKind( obj, "INFANTRY" ) || !hasKind( healDest, "HEAL_PAD" ) || inFogFor( obj, healDest, commandSource ) )
		return FALSE;
	const BodyModuleInterface *body = obj->getBodyModule();
	return ( body == nullptr || isHurt( body ) ) && !inOtherHive( obj, healDest );
}

//-------------------------------------------------------------------------------------------------
/// 83AA80 is an engineer's DozerAIUpdate's only (6ED970, 7DCAB0): nothing has one
Bool RA3ActionManager::canRepairObject( const Object *obj, const Object *objectToRepair, CommandSourceType commandSource )
{
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// 83ABF0: a DOZER only, no object is one
Bool RA3ActionManager::canResumeConstructionOf( const Object *obj, const Object *objectBeingConstructed, CommandSourceType commandSource )
{
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// no such rule (its crate module is Generals')
Bool RA3ActionManager::canConvertObjectToCarBomb( const Object *obj, const Object *objectToConvert, CommandSourceType commandSource )
{
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// no such rule (its crate module is Generals')
Bool RA3ActionManager::canHijackVehicle( const Object *obj, const Object *ObjectToHijack, CommandSourceType commandSource )
{
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// no such rule (its crate modules are Generals')
Bool RA3ActionManager::canSabotageBuilding( const Object *obj, const Object *objectToSabotage, CommandSourceType commandSource )
{
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// an engineer enters what he captures (canEnterObject)
Bool RA3ActionManager::canCaptureBuilding( const Object *obj, const Object *objectToCapture, CommandSourceType commandSource )
{
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// no such rule
Bool RA3ActionManager::canDisableVehicleViaHacking( const Object *obj, const Object *objectToHack, CommandSourceType commandSource, Bool checkSourceRequirements )
{
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// no such rule
Bool RA3ActionManager::canStealCashViaHacking( const Object *obj, const Object *objectToHack, CommandSourceType commandSource )
{
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// no such rule
Bool RA3ActionManager::canDisableBuildingViaHacking( const Object *obj, const Object *objectToHack, CommandSourceType commandSource )
{
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// 838460: the power's module decides (RA3SpecialAbilityUpdate); SpecialPowerType is Generals'
Bool RA3ActionManager::canDoSpecialPowerAtLocation( const Object *obj, const Coord3D *loc, CommandSourceType commandSource, const SpecialPowerTemplate *spTemplate, const Object *objectInWay, UnsignedInt commandOptions, Bool checkSourceRequirements )
{
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// 8384B0: as at a location
Bool RA3ActionManager::canDoSpecialPowerAtObject( const Object *obj, const Object *target, CommandSourceType commandSource, const SpecialPowerTemplate *spTemplate, UnsignedInt commandOptions, Bool checkSourceRequirements)
{
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// 838500, 838540: as at a location
Bool RA3ActionManager::canDoSpecialPower( const Object *obj, const SpecialPowerTemplate *spTemplate, CommandSourceType commandSource, UnsignedInt commandOptions, Bool checkSourceRequirements )
{
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// no such rule
Bool RA3ActionManager::canMakeObjectDefector( const Object *obj, const Object *objectToMakeDefector, CommandSourceType commandSource )
{
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// no such rule (SpecialPowerUpdateInterface is Generals')
Bool RA3ActionManager::canOverrideSpecialPowerDestination( const Object *obj, const Coord3D *loc, SpecialPowerType spType, CommandSourceType commandSource )
{
	return FALSE;
}

#ifdef ALLOW_SURRENDER
//-------------------------------------------------------------------------------------------------
Bool RA3ActionManager::canPickUpPrisoner( const Object *obj, const Object *prisoner, CommandSourceType commandSource )
{
	return FALSE;
}
#endif

//-------------------------------------------------------------------------------------------------
/// 6E3C90: it is at its own place there already (no farther than 1 from it)
static Bool standsInItsPlace( const RA3ParkingPlaceBehavior *places, const Object *aircraft )
{
	Coord3D at;
	Real facing;
	if( !places->hasReservedSpace( aircraft->getID() ) || !places->padNow( aircraft->getID(), &at, &facing ) )
		return FALSE;
	at.sub( *aircraft->getPosition() );
	return at.length() <= 1.0f;
}

/// 716480 (E1), what the thing itself says: a man takes a vehicle nobody is in, unless he is a CANNOT_HIJACK; a TRANSPORT that is in something takes
/// nobody; an aircraft at an AIRFIELD, only from the air: what its places take, no free one asked for; else its container for him, and with a
/// count nobody who takes no seat. (For an airfield the container is asked for too: each has an engineer's. The same function's last question,
/// whether he can get there, is the state's and the interface's: 6AFFC0)
static Bool takesIn( const Object *what, const Object *obj, Bool checkCapacity )
{
	if( obj == what )
		return FALSE;
	if( hasKind( obj, "INFANTRY" ) && !hasKind( obj, "CANNOT_HIJACK" ) && what->isDisabledByType( DISABLED_UNMANNED ) )
		return TRUE;
	if( hasKind( what, "TRANSPORT" ) && what->getContainedBy() != nullptr )
		return FALSE;
	if( hasKind( obj, "AIRCRAFT" ) && hasKind( what, "AIRFIELD" ) )
	{
		if( obj->isAboveTerrain() )
			for( BehaviorModule **m = what->getBehaviorModules(); *m; ++m )
				if( const RA3ParkingPlaceBehavior *places = dynamic_cast<const RA3ParkingPlaceBehavior *>( *m ) )
					return !standsInItsPlace( places, obj ) && places->canParkObject( obj );
		return FALSE;
	}
	// (716480's end, E1: one already on his way in is asked for room as anybody is; what his being on his way clears is another flag)
	const ContainModuleInterface *contain = what->getContainFor( obj, FALSE );
	return contain != nullptr && !( checkCapacity && obj->getTransportSlotCount() == 0 ) && contain->isValidContainerFor( obj, checkCapacity );
}

/// 83AC60 (E1). (Nothing about the fog: what the player can point at, he can send his units into)
Bool RA3ActionManager::canEnterObject( const Object *obj, const Object *objectToEnter, CommandSourceType commandSource, CanEnterType mode )
{
	if( !ownStepsOn() )
		return canEnterObjectOld( obj, objectToEnter, commandSource, mode );
	if( obj == nullptr || objectToEnter == nullptr || objectToEnter->isEffectivelyDead() )
		return FALSE;
	if( !takesIn( objectToEnter, obj, mode == CHECK_CAPACITY ) )
		return FALSE;
	if( obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || hasStatus( obj, "CARRYING_FLAG" ) || hasStatus( obj, "CLONED" ) )
		return FALSE;
	if( !isOpenForUse( objectToEnter ) || hasStatus( objectToEnter, "DEPLOYED" ) || hasStatus( objectToEnter, "IN_STASIS" ) || hasStatus( objectToEnter, "UNPACKING" ) )
		return FALSE;
	if( hasKind( obj, "IGNORED_IN_GUI" ) || hasKind( obj, "STRUCTURE" ) || hasKind( obj, "IMMOBILE" ) )
		return FALSE;
	if( hasKind( objectToEnter, "IGNORED_IN_GUI" ) || hasKind( objectToEnter, "NO_FREEWILL_ENTER" ) )
		return FALSE;
	// (a man in the air: a parachutist, a rocket angel)
	if( hasKind( obj, "INFANTRY" ) && hasStatus( obj, "AIRBORNE_TARGET" ) )
		return FALSE;
	return !isPlaceInOtherHive( obj, *objectToEnter->getPosition() );
}

//-------------------------------------------------------------------------------------------------
/// 83ADC0, 83AE40 (E1): what those in it answer, each asked this same question: any one that can speaks for a building, the last one asked for
/// a vehicle
CanAttackResult RA3ActionManager::getCanRidersAttack( const Object *obj, const Object *objectToAttack, CommandSourceType commandSource, AbleToAttackType attackType )
{
	const ContainModuleInterface *contain = obj->getContain();
	const Bool building = hasKind( obj, "STRUCTURE" );
	if( contain == nullptr || ( building ? !obj->testStatus( OBJECT_STATUS_CAN_ATTACK ) : !contain->isPassengerAllowedToFire() ) )
		return ATTACKRESULT_NOT_POSSIBLE;
	CanAttackResult answer = ATTACKRESULT_NOT_POSSIBLE;
	const ContainedItemsList *riders = contain->getContainedItemsList();
	if( riders != nullptr )
		for( ContainedItemsList::const_iterator it = riders->begin(); it != riders->end(); ++it )
		{
			CanAttackResult his = getCanAttackObject( *it, objectToAttack, commandSource, attackType );
			if( RA3WeaponSet::ra3AbleSetGateOn() )
			{
				// (838400, 838430; an INVALID_SHOT of ours is a no, but for one who only has to load)
				const RA3WeaponSet *weapons = his == ATTACKRESULT_INVALID_SHOT ? RA3WeaponSet::cast( (*it)->getWeaponSet() ) : nullptr;
				if( his == ATTACKRESULT_INVALID_SHOT && ( weapons == nullptr || !weapons->ra3OnlyEmpty( attackType, *it, objectToAttack ) ) )
					his = ATTACKRESULT_NOT_POSSIBLE;
				if( building && his != ATTACKRESULT_POSSIBLE )
					his = ATTACKRESULT_NOT_POSSIBLE;
			}
			if( !building || his != ATTACKRESULT_NOT_POSSIBLE )
				answer = his;
		}
	return answer;
}

/// (83AEE0, E1: its fourth argument 0, or 16 for one asked for what he is in) one who is PARALYZED: no new attack without force, whoever tells him; the
/// one he is at goes on. CSE_RA3_PARALYZED_GOING_OLD=1: not that either. CSE_RA3_PARALYZED_FORCED_OLD=1: not when his player tells him
static Bool isTooStiff( const Object *obj, CommandSourceType commandSource, AbleToAttackType attackType )
{
	if( !obj->isDisabledByType( DISABLED_PARALYZED ) )
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_PARALYZED_FORCED_OLD");
	if( Sage::tiberiumGame() || ( old != nullptr && old[0] == '1' ) )
		return commandSource == CMD_FROM_PLAYER;
	const char *goingOld = CSE_LOGIC_ENV("CSE_RA3_PARALYZED_GOING_OLD");
	return attackType == ATTACK_NEW_TARGET || (goingOld != nullptr && goingOld[0] == '1' && attackType != ATTACK_NEW_TARGET_FORCED && attackType != ATTACK_CONTINUED_TARGET_FORCED);
}

/// 83AEE0 (E1): neither dead, it may attack (746380); a PARALYZED one only by force; the target there. Those in it
/// first, then itself: the target's place in the same hive, a weapon of its own for it (7AE610)
CanAttackResult RA3ActionManager::getCanAttackObject( const Object *obj, const Object *objectToAttack, CommandSourceType commandSource, AbleToAttackType attackType )
{
	if( !ownStepsOn() )
		return getCanAttackObjectOld( obj, objectToAttack, commandSource, attackType );
	if( obj == nullptr || objectToAttack == nullptr || obj->isEffectivelyDead() || objectToAttack->isEffectivelyDead() || !obj->isAbleToAttack() )
		return ATTACKRESULT_NOT_POSSIBLE;
	if( isTooStiff( obj, commandSource, attackType ) || hasStatus( objectToAttack, "NOT_IN_WORLD" ) )
		return ATTACKRESULT_NOT_POSSIBLE;
	const CanAttackResult riders = getCanRidersAttack( obj, objectToAttack, commandSource, attackType );
	if( riders != ATTACKRESULT_NOT_POSSIBLE )
		return riders;
	if( obj == objectToAttack || isPlaceInOtherHive( obj, *objectToAttack->getPosition() ) )
		return ATTACKRESULT_NOT_POSSIBLE;
	return obj->getAbleToAttackSpecificObject( attackType, objectToAttack, commandSource );
}

//-------------------------------------------------------------------------------------------------
// The original has no such three functions: its fire button's command goes to the unit as it is (4F23E0). Ours are the shared interface's:
// whether there is a weapon in that slot, and for an object whether it does anything to it
Bool RA3ActionManager::canFireWeapon( const Object *obj, const WeaponSlotType slot, CommandSourceType commandSource )
{
	return obj != nullptr && obj->getWeaponInWeaponSlot( slot ) != nullptr;
}

Bool RA3ActionManager::canFireWeaponAtLocation( const Object *obj, const Coord3D *loc, CommandSourceType commandSource, const WeaponSlotType slot, const Object *objectInWay )
{
	return loc != nullptr && canFireWeapon( obj, slot, commandSource );
}

Bool RA3ActionManager::canFireWeaponAtObject( const Object *obj, const Object *target, CommandSourceType commandSource, const WeaponSlotType slot )
{
	if( target == nullptr || !canFireWeapon( obj, slot, commandSource ) )
		return FALSE;
	const CanAttackResult can = obj->getAbleToAttackSpecificObject( ATTACK_NEW_TARGET, target, commandSource );
	return ( can == ATTACKRESULT_POSSIBLE || can == ATTACKRESULT_POSSIBLE_AFTER_MOVING ) &&
		obj->getWeaponInWeaponSlot( slot )->estimateWeaponDamage( obj, target ) != 0.0f;
}

//-------------------------------------------------------------------------------------------------
/// 84C410 (E1): a living building that is there and that men may garrison; his own, or a neutral one with nobody in it
Bool RA3ActionManager::canPlayerGarrison( const Player *player, const Object *target, CommandSourceType commandSource )
{
	if( player == nullptr || target == nullptr || target->isEffectivelyDead() || !target->isKindOf( KINDOF_STRUCTURE ) )
		return FALSE;
	if( ownRulesOn() && hasStatus( target, "NOT_IN_WORLD" ) )
		return FALSE;
	const ContainModuleInterface *contain = target->getContain();
	if( contain == nullptr || !contain->isGarrisonable() )
		return FALSE;
	return player == target->getControllingPlayer() || ( player->getRelationship( target->getTeam() ) == NEUTRAL && contain->getContainCount() == 0 );
}

//-------------------------------------------------------------------------------------------------
// CSE_RA3_ACTION_STEPS_OLD=1, CSE_RA3_ACTION_RULES_OLD=1, Command & Conquer 3 and Kane's Wrath
#include "RA3ActionManagerOld.inl"
