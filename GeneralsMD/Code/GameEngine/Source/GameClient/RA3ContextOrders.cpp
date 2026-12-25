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

// RA3ContextOrders.cpp -- what a click on the world means to the ones selected (Red Alert 3's mouse behaviours, B153C0..B15BB0). Without a mode
// AB5180 asks them one after the other and stops at the first that takes it: enter, attack, dock, harvest, mine ore, get the crate, select, set the
// rally point, move. (Harvest, 83A860, is for Tiberium: no object of Red Alert 3's or Uprising's is HARVESTABLE.) In a mode (AC7BF0) nobody but
// the mode's one behaviour is asked. Client only.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/SageGame.h"

#include "GameClient/RA3ContextOrders.h"

#include "Common/ActionManager.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Team.h"

#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Keyboard.h"
#include "GameClient/RA3InGameUI.h"
#include "GameClient/SelectionXlat.h"

#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3EncloseUpdate.h"
#include "GameLogic/Module/RA3OpenContain.h"
#include "GameLogic/Module/RA3OreMinerBehavior.h"
#include "GameLogic/Module/RA3OreNodeBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3CollectState.h"
#include "GameLogic/RA3Commands.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Pathfinder.h"

namespace
{

Bool hasKind( const Object *obj, const char *kind )
{
	const RA3GameObjectTemplate &t = RA3GameObjectTemplate::of( obj->getTemplate() );
	const Int bit = RA3GameObjectTemplate::kindOfBit( kind );
	return bit >= 0 && t.hasKindOf() && t.hasKindOfBit( bit );
}

/// 6FBA30: the local player's, and no HORDE
Bool isMine( const Object *obj )
{
	return obj->isLocallyControlled() && !hasKind( obj, "HORDE" );
}

/// A8D0D0: an ally's GARRISON with one of the local player's in it
Bool isMineInside( const Object *obj )
{
	const Player *me = ThePlayerList->getLocalPlayer();
	const ContainModuleInterface *contain = obj->getContain();
	if (me == nullptr || contain == nullptr || !hasKind( obj, "GARRISON" ) || obj->getTeam() == nullptr
		|| obj->getTeam()->getRelationship( me->getDefaultTeam() ) != ALLIES)
		return FALSE;
	if (const ContainedItemsList *inside = contain->getContainedItemsList())
		for (const Object *passenger : *inside)
			if (passenger->getControllingPlayer() == me)
				return TRUE;
	return FALSE;
}

/// (A8D990) one of the selected ones at least for whom it is so
template <typename Test>
Bool any( Test test )
{
	for (const Drawable *draw : *TheInGameUI->getAllSelectedDrawables())
		if (draw != nullptr && draw->getObject() != nullptr && test( draw->getObject() ))
			return TRUE;
	return FALSE;
}

Bool isPossible( CanAttackResult result )
{
	return result == ATTACKRESULT_POSSIBLE || result == ATTACKRESULT_POSSIBLE_AFTER_MOVING;
}

/** 716480's last question (7673A0, 6E87D0, E1): an engineer and a spy are asked whether they get to the building, unless they are going in already; to
	* a transport or into a garrison (71F570) nobody is. GGC_RA3_ENTER_REACH_OLD=1: nobody at all */
Bool getsIn( const Object *unit, const Object *target )
{
	const ContainModuleInterface *contain = target->getContainFor( unit, FALSE );
	const Bool engineer = RA3OpenContain::isEngineerContain( contain );
	if (contain == nullptr || !( engineer || RA3OpenContain::isInfiltratorContain( contain ) ) || !RA3ObjectExtension::isNew( getenv("GGC_RA3_ENTER_REACH_OLD") ))
		return TRUE;
	AIUpdateInterface *ai = const_cast<Object *>( unit )->getAI();
	RA3Pathfinder *grid = RA3Pathfinder::get();
	if (ai == nullptr || ai->getEnterTarget() == target || grid == nullptr || !RA3Pathfinder::ra3ObjectReachOn())
		return TRUE;
	if (engineer && !hasKind( target, "IMMOBILE" ))
		return grid->ra3QuickReach( "ui", unit, ai->getPathfindLocoProps(), unit->getPosition(), target->getPosition() );
	// (the place each of the two takes him in at is the building's own: 6E8060 the middle of its one shape, 6D6840)
	return grid->ra3ObjectReach( unit, target );
}

/// 83A920: a miner that is not full at an ore node with ore; not the chronosphere's double; whether it gets there is not asked
Bool minesAt( const Object *unit, const Object *node )
{
	const RA3OreMinerBehavior *miner = RA3OreMinerBehavior::of( unit );
	const RA3OreNodeBehavior *ore = RA3OreNodeBehavior::of( node );
	if (miner == nullptr || ore == nullptr || RA3WeaponStatuses::isOn( unit, "CLONED" ) || miner->getNumberBoxes() >= miner->getMaxBoxes()
		|| !ore->hasSupplies() || RA3WeaponStatuses::isOn( node, "NOT_IN_WORLD" ))
		return FALSE;
	const Object *home = RA3EncloseUpdate::encloses( unit ) ? RA3EncloseUpdate::domeAt( *unit->getPosition() ) : nullptr;
	return home == ( RA3EncloseUpdate::encloses( node ) ? RA3EncloseUpdate::domeAt( *node->getPosition() ) : nullptr );
}

/// A87170: one of them gets there
Bool reaches( const Coord3D *pos )
{
	Bool answer = TRUE;
	return !CommandXlatExtension::get().canReach( nullptr, pos, answer ) || answer;
}

/// A94870, A86150: the one that is selected, when it is one alone, makes things that go to a rally point
const Object *rallying()
{
	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	const Object *factory = selected->size() == 1 && selected->front() != nullptr ? selected->front()->getObject() : nullptr;
	return factory != nullptr && hasKind( factory, "AUTO_RALLYPOINT" ) && isMine( factory ) && factory->getObjectExitInterface() != nullptr
		? factory : nullptr;
}

/// the modes whose behaviour (B0E720, B0E9F0, B0F530) sees nothing but the ground
Bool isGroundMode()
{
	return TheInGameUI->isInForceMoveToMode() || TheInGameUI->isInAttackMoveToMode()
		|| ( RA3InGameUI::get() != nullptr && RA3InGameUI::get()->isInReverseMoveMode() );
}

}	// namespace

//-------------------------------------------------------------------------------------------------
Bool RA3ContextOrders::on()
{
	return RA3ObjectExtension::isNew( getenv("GGC_RA3_CONTEXT_ORDER_OLD") );
}

//-------------------------------------------------------------------------------------------------
/** AB5180 (E1 + E2), the clicks' and the cursor's one order. With the force attack's key held (B0E6D0's +12) nobody enters, and who cannot attack what
	* is there fires at the ground under the mouse, if he can */
CommandXlatExtension::ContextOrder RA3ContextOrders::at( const Drawable *draw, const Coord3D *pos, Bool selects )
{
	if (isGroundMode())
		return reaches( pos ) ? CommandXlatExtension::CONTEXT_MOVE : CommandXlatExtension::CONTEXT_NOTHING;
	const Object *target = draw != nullptr ? draw->getObject() : nullptr;
	const Bool force = TheInGameUI->isInForceAttackMode();

	// (B0FB50, A82640)
	if (target != nullptr && !force && any( [target]( const Object *unit )
		{ return isMine( unit ) && TheActionManager->canEnterObject( unit, target, CMD_FROM_PLAYER, CHECK_CAPACITY ) && getsIn( unit, target ); } ))
		return CommandXlatExtension::CONTEXT_ENTER;

	// (B0FA80, A8DFC0, A8E030)
	const AbleToAttackType how = force ? ATTACK_NEW_TARGET_FORCED : ATTACK_NEW_TARGET;
	if (target != nullptr && any( [target, how]( const Object *unit )
		{ return ( isMine( unit ) || isMineInside( unit ) ) && isPossible( TheActionManager->getCanAttackObject( unit, target, CMD_FROM_PLAYER, how ) ); } ))
		return force ? CommandXlatExtension::CONTEXT_FORCE_ATTACK : CommandXlatExtension::CONTEXT_ATTACK;
	if (force && any( [pos]( const Object *unit )
		{ return ( isMine( unit ) || isMineInside( unit ) )
			&& isPossible( unit->getAbleToUseWeaponAgainstTarget( ATTACK_NEW_TARGET_FORCED, nullptr, pos, CMD_FROM_PLAYER ) ); } ))
		return CommandXlatExtension::CONTEXT_FORCE_ATTACK_GROUND;

	// (B0FB00, 83A790: a refinery; B0FC70, 83A920: an ore node. One message of ours for both)
	if (target != nullptr && any( [target]( const Object *unit )
		{ return isMine( unit ) && ( hasKind( target, "ORE_NODE" ) ? minesAt( unit, target ) : TheActionManager->canDockAt( unit, target, CMD_FROM_PLAYER ) ); } ))
		return CommandXlatExtension::CONTEXT_DOCK;

	// (B0FC10, A8CF20: one that gets there, and one that does not fly and is no double)
	if (target != nullptr && RA3Collect::on() && hasKind( target, "CRATE" ) && RA3Collect::isCrate( target ) && reaches( target->getPosition() )
		&& any( []( const Object *unit )
			{ return isMine( unit ) && !unit->isUsingAirborneLocomotor() && !RA3WeaponStatuses::isOn( unit, "CLONED" ); } ))
		return CommandXlatExtension::CONTEXT_CRATE;

	// (B11E00, B11AD0)
	if (selects && draw != nullptr && CanSelectDrawable( draw, FALSE ))
		return CommandXlatExtension::CONTEXT_SELECT;

	// (B0FE00, B0F6D0)
	if (rallying() != nullptr)
		return CommandXlatExtension::CONTEXT_RALLY;

	// (B0FCB0, B0EAF0: whatever is there, a building or a unit of his own too)
	return reaches( pos ) ? CommandXlatExtension::CONTEXT_MOVE : CommandXlatExtension::CONTEXT_NOTHING;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ContextOrders::commandsGuests()
{
	return on() && RA3ObjectExtension::isNew( getenv("GGC_RA3_GUEST_ORDERS_OLD") ) && any( isMineInside );
}

//-------------------------------------------------------------------------------------------------
/// B0F6D0, A86000: 514 with what is under the mouse, which on the building itself is no rally point any more (4F23E0); with SHIFT for all his
/// factories (4D8630; GGC_RA3_RALLY_ALL_OLD=1: for this one)
void RA3ContextOrders::giveRallyPoint( const Coord3D *pos, const Object *under )
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_RALLY_ALL_OLD");
	const Bool all = !Sage::tiberiumGame() && !( old != nullptr && old[0] == '1' ) && TheKeyboard != nullptr && TheKeyboard->isShift();
	if (const Object *factory = rallying())
		RA3Commands::postRallyPoint( factory, *pos, under, all );
}
