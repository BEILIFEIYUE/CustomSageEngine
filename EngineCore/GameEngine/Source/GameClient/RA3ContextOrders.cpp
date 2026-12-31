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
#include "Common/ThingTemplate.h"

#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Keyboard.h"
#include "GameClient/Mouse.h"
#include "GameClient/RA3PickAndPlayInfo.h"
#include "GameClient/View.h"
#include "GameClient/RA3InGameUI.h"
#include "GameClient/SelectionXlat.h"

#include "GameLogic/GhostObject.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3EncloseUpdate.h"
#include "GameLogic/Module/RA3InfiltratorContain.h"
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
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"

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
	* a transport or into a garrison (71F570) nobody is. CSE_RA3_ENTER_REACH_OLD=1: nobody at all */
Bool getsIn( const Object *unit, const Object *target )
{
	const ContainModuleInterface *contain = target->getContainFor( unit, FALSE );
	const Bool engineer = RA3OpenContain::isEngineerContain( contain );
	if (contain == nullptr || !( engineer || RA3OpenContain::isInfiltratorContain( contain ) ) || !RA3ObjectExtension::isNew( getenv("CSE_RA3_ENTER_REACH_OLD") ))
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
	return !RA3EncloseUpdate::inOtherZone( unit, node );
}

/// the picture under the mouse of a building that is gone. CSE_RA3_FOG_PICK_OLD=1: none, the click is on the ground there
Bool isRemembered( ObjectID &object, GhostClientInfo &seen )
{
	return RA3ObjectExtension::isNew( getenv("CSE_RA3_FOG_PICK_OLD") ) && RA3ObjectExtension::isNew( getenv("CSE_RA3_FOG_ORDER_OLD") ) && TheTacticalView != nullptr
		&& TheMouse != nullptr && TheTacticalView->pickRemembered( &TheMouse->getMouseStatus()->pos, object, seen );
}

/** 83AEE0 of a picture (its +28: 79C7F0, E1): the player whose it was then has the unit for an enemy, the unit may attack and has a weapon that may be for such
	* a one; and both are in the same hive, or in none (7D1670). (Not here: whether that weapon's effects would do anything to it, and whoever is in the unit) */
Bool attacksRemembered( const Object *unit, const GhostClientInfo &seen, Bool force )
{
	const Player *owner = seen.owner >= 0 ? ThePlayerList->getNthPlayer( seen.owner ) : nullptr;
	if (owner == nullptr || unit->getTeam() == nullptr || unit->isEffectivelyDead() || !unit->isAbleToAttack() || owner->getRelationship( unit->getTeam() ) != ENEMIES
		|| (!force && unit->isDisabledByType( DISABLED_PARALYZED )))
		return FALSE;
	if (( RA3EncloseUpdate::encloses( unit ) ? RA3EncloseUpdate::domeAt( *unit->getPosition() ) : nullptr ) != RA3EncloseUpdate::domeAt( seen.place ))
		return FALSE;
	for (Int slot = 0; slot < unit->getWeaponSlotCount(); ++slot)
	{
		const Weapon *weapon = unit->getWeaponInWeaponSlot( static_cast<WeaponSlotType>(slot) );
		const RA3WeaponTemplate *kind = weapon != nullptr ? RA3WeaponTemplate::cast( weapon->getTemplate() ) : nullptr;
		if (kind == nullptr)
			continue;
		const Int anti = kind->getAntiMask(), forbidden = kind->getForbiddenAntiMask();
		if (RA3WeaponSet::antiAllows( anti, forbidden, seen.antiMask[( ( anti | forbidden ) & WEAPON_ANTI_RA3_SURFACE ) != 0 ? 1 : 0] ))
			return TRUE;
	}
	return FALSE;
}

/// (6FA730, E1) the first infiltrator contain of what is seen there that takes him
const RA3InfiltratorContainModuleData *infiltrates( const Object *unit, const GhostClientInfo &seen )
{
	if (seen.kind == nullptr)
		return nullptr;
	const Player *owner = seen.owner >= 0 ? ThePlayerList->getNthPlayer( seen.owner ) : nullptr;
	const ModuleInfo &modules = seen.kind->getBehaviorModuleInfo();
	for (Int i = 0; i < modules.getCount(); ++i)
		if (const RA3InfiltratorContainModuleData *d = dynamic_cast<const RA3InfiltratorContainModuleData *>(modules.getNthData( i )))
			if (!d->m_infiltratorFilter.isSet() || d->m_infiltratorFilter.matchesForPlayer( unit, owner ))
				return d;
	return nullptr;
}

/** 83AC60 of a picture (its +24: 714E60, E1): an INFANTRY man into a STRUCTURE that is no bridge or part of one: who CAN_CAPTURE, unless it is
	* IMMUNE_TO_CAPTURE; into a GARRISON who is not NO_GARRISON, if its player then does not have him for an enemy or he CAN_CONTEST_GARRISON; an INFILTRATOR where
	* one of its infiltrator contains takes him (6FA730). Whether he gets there is asked of a building only */
Bool entersRemembered( const Object *unit, const GhostClientInfo &seen )
{
	const RA3GameObjectTemplate &his = RA3GameObjectTemplate::of( unit->getTemplate() );
	const auto is = []( const RA3GameObjectTemplate &kind, const char *name ) { return kind.hasKindOfBit( RA3GameObjectTemplate::kindOfBit( name ) ); };
	if (seen.kind == nullptr || !seen.open || unit->isEffectivelyDead())
		return FALSE;
	const RA3GameObjectTemplate &its = RA3GameObjectTemplate::of( seen.kind );
	const Player *owner = seen.owner >= 0 ? ThePlayerList->getNthPlayer( seen.owner ) : nullptr;
	if (!is( its, "STRUCTURE" ) || is( its, "BRIDGE" ) || is( its, "BRIDGE_SEGMENT" ) || is( its, "BRIDGE_ENDCAP" ) || is( its, "BRIDGE_GATEHOUSE" ) || !is( his, "INFANTRY" ))
		return FALSE;
	Bool takes = is( his, "CAN_CAPTURE" ) && !is( its, "IMMUNE_TO_CAPTURE" );
	if (!takes && is( its, "GARRISON" ) && !is( his, "NO_GARRISON" ))
		takes = owner == nullptr || unit->getTeam() == nullptr || owner->getRelationship( unit->getTeam() ) != ENEMIES || RA3WeaponStatuses::isOn( unit, "CAN_CONTEST_GARRISON" );
	if (!takes && is( his, "INFILTRATOR" ))
		takes = infiltrates( unit, seen ) != nullptr;
	if (!takes || unit->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || RA3WeaponStatuses::isOn( unit, "CARRYING_FLAG" ) || RA3WeaponStatuses::isOn( unit, "CLONED" )
		|| RA3WeaponStatuses::isOn( unit, "AIRBORNE_TARGET" ) || is( his, "IGNORED_IN_GUI" ) || is( his, "IMMOBILE" ) || is( its, "IGNORED_IN_GUI" ) || is( its, "NO_FREEWILL_ENTER" ))
		return FALSE;
	return ( RA3EncloseUpdate::encloses( unit ) ? RA3EncloseUpdate::domeAt( *unit->getPosition() ) : nullptr ) == RA3EncloseUpdate::domeAt( seen.place );
}

/// (B0FB50, A82640: his own only, and never by force) what is seen there is gone into
Bool isEntered( const GhostClientInfo &seen, Bool force )
{
	return !force && any( [&seen]( const Object *unit ) { return isMine( unit ) && entersRemembered( unit, seen ); } );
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

Bool tacticalCmdModesOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TACTICAL_CMD_MODES_OLD");
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game()
		&& !( old != nullptr && old[0] == '1' );
}

}	// namespace

//-------------------------------------------------------------------------------------------------
Bool RA3ContextOrders::on()
{
	return RA3ObjectExtension::isNew( getenv("CSE_RA3_CONTEXT_ORDER_OLD") );
}

//-------------------------------------------------------------------------------------------------
/** AB5180 (E1 + E2), the clicks' and the cursor's one order. With the force attack's key held (B0E6D0's +12) nobody enters, and who cannot attack what
	* is there fires at the ground under the mouse, if he can */
CommandXlatExtension::ContextOrder RA3ContextOrders::at( const Drawable *draw, const Coord3D *pos, Bool selects )
{
	// (0xB15900 -> 0xB0EF20, 0xAC7BF0 E1): modal PlaceRallyPoint asks only rallyable selected local factories
	if (tacticalCmdModesOn() && RA3InGameUI::get() != nullptr && RA3InGameUI::get()->isInPlaceRallyPointMode())
	{
		return any( []( const Object *o )
			{ return hasKind( o, "AUTO_RALLYPOINT" ) && isMine( o ) && o->getObjectExitInterface() != nullptr; } )
			? CommandXlatExtension::CONTEXT_RALLY : CommandXlatExtension::CONTEXT_NOTHING;
	}
	if (isGroundMode())
		return reaches( pos ) ? CommandXlatExtension::CONTEXT_MOVE : CommandXlatExtension::CONTEXT_NOTHING;
	const Object *target = draw != nullptr ? draw->getObject() : nullptr;
	const Bool force = TheInGameUI->isInForceAttackMode();

	// (B0FB50, A82640)
	if (target != nullptr && !force && any( [target]( const Object *unit )
		{ return isMine( unit ) && TheActionManager->canEnterObject( unit, target, CMD_FROM_PLAYER, CHECK_CAPACITY ) && getsIn( unit, target ); } ))
		return CommandXlatExtension::CONTEXT_ENTER;

	// (B0FA80: a picture is asked as what it shows, 51B3D0)
	ObjectID gone = INVALID_ID;
	GhostClientInfo seen;
	if (draw == nullptr && isRemembered( gone, seen ) && ( isEntered( seen, force ) || any( [&seen, force]( const Object *unit )
		{ return ( isMine( unit ) || isMineInside( unit ) ) && attacksRemembered( unit, seen, force ); } ) ))
		return CommandXlatExtension::CONTEXT_REMEMBERED;

	// (B0FA80, A8DFC0, A8E030)
	const AbleToAttackType how = force ? ATTACK_NEW_TARGET_FORCED : ATTACK_NEW_TARGET;
	if (target != nullptr && any( [target, how]( const Object *unit )
		{ return ( isMine( unit ) || isMineInside( unit ) ) && isPossible( TheActionManager->getCanAttackObject( unit, target, CMD_FROM_PLAYER, how ) ); } ))
		return force ? CommandXlatExtension::CONTEXT_FORCE_ATTACK : CommandXlatExtension::CONTEXT_ATTACK;
	if (force && any( [pos]( const Object *unit )
		{ return ( isMine( unit ) || isMineInside( unit ) )
			&& isPossible( unit->getAbleToUseWeaponAgainstTarget( ATTACK_NEW_TARGET_FORCED, nullptr, pos, CMD_FROM_PLAYER ) ); } ))
		return CommandXlatExtension::CONTEXT_FORCE_ATTACK_GROUND;
	// (0xB155F0 -> 0xB0FBA0, 0xAC7BF0 E1): modal ForceAttack asks no other behaviour when force attack is impossible
	if (force && tacticalCmdModesOn() && RA3InGameUI::get() != nullptr && RA3InGameUI::get()->isInModalForceAttackMode())
		return CommandXlatExtension::CONTEXT_NOTHING;

	// (B0FB00, 83A790: a refinery; B0FC70, 83A920: an ore node. One message of ours for both)
	if (target != nullptr && any( [target]( const Object *unit )
		{ return isMine( unit ) && ( hasKind( target, "ORE_NODE" ) ? minesAt( unit, target ) : TheActionManager->canDockAt( unit, target, CMD_FROM_PLAYER ) ); } ))
		return CommandXlatExtension::CONTEXT_DOCK;

	// (B0FC10, A8CF20: one that gets there, and one that does not fly and is no double. Without the state 55, RA3Collect::on, it is a walk to it)
	if (target != nullptr && hasKind( target, "CRATE" ) && RA3Collect::isCrate( target ) && reaches( target->getPosition() )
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
/// A827B0 of a picture: 525, or by force 526, with its number (and, ours, its place: RA3CommandXlat::noteTarget); B107E0: the attack's cursors.
/// A82720: 528, first (AB5180); B10E60: the entering's
GameMessage::Type RA3ContextOrders::orderRemembered( CommandTranslator::CommandEvaluateType type )
{
	ObjectID gone = INVALID_ID;
	GhostClientInfo seen;
	if (!isRemembered( gone, seen ))
		return GameMessage::MSG_INVALID;
	const Bool force = TheInGameUI->isInForceAttackMode();
	const Bool enters = isEntered( seen, force );
	const GameMessage::Type order = enters ? GameMessage::MSG_ENTER : force ? GameMessage::MSG_DO_FORCE_ATTACK_OBJECT : GameMessage::MSG_DO_ATTACK_OBJECT;
	if (type == CommandTranslator::DO_HINT)
	{
		const GameMessage::Type hint = enters ? GameMessage::MSG_ENTER_HINT : force ? GameMessage::MSG_DO_FORCE_ATTACK_OBJECT_HINT : GameMessage::MSG_DO_ATTACK_OBJECT_HINT;
		TheMessageStream->appendMessage( hint )->appendObjectIDArgument( gone );
		return hint;
	}
	if (type == CommandTranslator::DO_COMMAND)
	{
		RA3PickAndPlayInfo info;
		info.m_destination = &seen.place;
		info.m_remembered = seen.kind;
		info.m_rememberedGarrisoned = seen.garrisoned;
		pickAndPlayUnitVoiceResponse( TheInGameUI->getAllSelectedDrawables(), order, &info );
		GameMessage *msg = TheMessageStream->appendMessage( order );
		if (enters)
			msg->appendObjectIDArgument( INVALID_ID );		// (what is selected)
		msg->appendObjectIDArgument( gone );
		msg->appendLocationArgument( seen.place );
	}
	return order;
}

//-------------------------------------------------------------------------------------------------
/// B10E60 of a picture (E1): A872C0, A82690 with its +52 (714F70), the first one's, and the same for all; one of another player's ends the list; A8E240
Bool RA3ContextOrders::rememberedEntry( RememberedEntry &entry )
{
	ObjectID gone = INVALID_ID;
	GhostClientInfo seen;
	if (!isRemembered( gone, seen ) || seen.kind == nullptr)
		return FALSE;
	entry = RememberedEntry();
	for (const Drawable *draw : *TheInGameUI->getAllSelectedDrawables())
	{
		const Object *unit = draw != nullptr ? draw->getObject() : nullptr;
		const RA3InfiltratorContainModuleData *his = unit != nullptr && unit->isLocallyControlled() ? infiltrates( unit, seen ) : nullptr;
		const Int effect = his != nullptr ? his->m_effect : -1;
		if (effect == -1 || ( entry.effect != -1 && entry.effect != effect ))
		{
			entry.effect = -1;
			break;
		}
		entry.effect = effect;
	}
	const Player *me = ThePlayerList->getLocalPlayer(), *owner = seen.owner >= 0 ? ThePlayerList->getNthPlayer( seen.owner ) : nullptr;
	entry.isContested = me != nullptr && owner != nullptr && me->getRelationship( owner->getDefaultTeam() ) == ENEMIES &&
		RA3GameObjectTemplate::isNamedKindOf( seen.kind, "GARRISON" ) &&
		any( []( const Object *unit ) { return unit->isLocallyControlled() && RA3WeaponStatuses::isOn( unit, "CAN_CONTEST_GARRISON" ); } );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ContextOrders::commandsGuests()
{
	return on() && RA3ObjectExtension::isNew( getenv("CSE_RA3_GUEST_ORDERS_OLD") ) && any( isMineInside );
}

//-------------------------------------------------------------------------------------------------
/// B0F6D0, B0EF20, A86000: 514 with what is under the mouse (on the building itself: an airfield has no rally point any more, any other keeps its own:
/// 4F2C06, 4D84C0, E2); with SHIFT for all his factories (4D8630; CSE_RA3_RALLY_ALL_OLD=1: for this one)
void RA3ContextOrders::giveRallyPoint( const Coord3D *pos, const Object *under )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_RALLY_ALL_OLD");
	const Bool all = !Sage::tiberiumGame() && !( old != nullptr && old[0] == '1' ) && TheKeyboard != nullptr && TheKeyboard->isShift();
	if (const Object *factory = rallying())
		RA3Commands::postRallyPoint( factory, *pos, under, all );
}
