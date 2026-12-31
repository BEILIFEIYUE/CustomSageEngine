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

// RA3GameLogicDispatch.cpp -- Red Alert 3's commands in the logic (RA3GameLogic's part of GameLogic::logicMessageDispatcher).

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <functional>

#include <map>
#include <vector>

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/SageGame.h"
#include "Common/Recorder.h"

#include "GameClient/ControlBar.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/AI.h"
#include "Common/PlayerList.h"
#include "GameLogic/VictoryConditions.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/RA3HordeContainers.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3CollectState.h"
#include "GameLogic/RA3AllySignals.h"
#include "GameLogic/RA3Commands.h"
#include "GameLogic/RA3Formation.h"
#include "GameLogic/RA3GroupOrders.h"
#include "GameLogic/RA3GameLogic.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3OrderChain.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3PlayerTech.h"
#include "GameLogic/RA3PlayerTechManager.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/RA3RedAlertManager.h"
#include "GameLogic/RA3Scripts.h"
#include "WWMath/DetMath.h"

#if RETAIL_COMPATIBLE_AIGROUP
static AIGroup *pointerOf( AIGroupPtr &group ) { return group; }
#else
static AIGroup *pointerOf( AIGroupPtr &group ) { return group.Peek(); }
#endif

// ------------------------------------------------------------------------------------------------
/** OpenCNC (IDA round 14, 14.6.1): Red Alert 3's plain move of several units (the original's 532 order: 82B410 lays
	out an auto formation, 832C20, when the order has more than one participant and no places yet; RA3Formation::
	layoutMove). Each unit is sent to its place (one no cell took: the place itself). A kept order (RA3OrderChain) is laid
	out once, for all its participants alive then, and each later carrying out uses those places. FALSE (the group move
	as before): not Red Alert 3's, a unit in a container among them, fewer than two that move, GGC_RA3_AUTOFORM_OLD=1 */
// ------------------------------------------------------------------------------------------------
static Bool autoFormationMove( const Coord3D &dest, Bool reverse, AIGroupPtr &group )
{
	if (!group || !RA3Formation::on())
		return FALSE;
	auto mover = [](ObjectID id, Bool &contained) -> Object * {
		Object *obj = TheGameLogic->findObjectByID(id);
		if (!obj || obj->isEffectivelyDead())
			return nullptr;
		if (obj->getContainedBy())
			contained = TRUE;
		return obj->getAI() && !obj->isKindOf(KINDOF_IMMOBILE) && !obj->getContainedBy() ? obj : nullptr;
	};
	Bool contained = FALSE;
	std::vector<Object *> movers;
	const VecObjectID &ids = group->getAllIDs();
	for (VecObjectID::const_iterator it = ids.begin(); it != ids.end(); ++it)
		if (Object *obj = mover(*it, contained))
			movers.push_back(obj);
	if (contained || movers.empty())
		return FALSE;
	const std::vector<ObjectID> *participants = nullptr;
	std::map<ObjectID, Coord3D> *kept = nullptr;
	Bool *laidOut = nullptr;
	const Bool fromChain = RA3OrderChain::carryingOrder(participants, kept, laidOut);
	std::map<ObjectID, Coord3D> now;
	std::map<ObjectID, Coord3D> &places = fromChain ? *kept : now;
	// (rules 4, M3 commit D; round 21 B 21.5.4) each member's AI+324, its slot's row priority, kept with the order as the
	// places are (the original: on the group order, 54E780)
	std::map<ObjectID, Int> nowPrio;
	std::map<ObjectID, Int> *keptPrio = fromChain ? RA3OrderChain::carryingFormationPriorities() : nullptr;
	std::map<ObjectID, Int> &prios = keptPrio ? *keptPrio : nowPrio;
	if (!fromChain || !*laidOut)
	{
		std::vector<Object *> all;
		if (fromChain)
		{
			Bool ignored = FALSE;
			for (ObjectID id : *participants)
				if (Object *obj = mover(id, ignored))
					all.push_back(obj);
			*laidOut = TRUE;
		}
		else
			all = movers;
		std::vector<Coord3D> out;
		std::vector<Int> prio;
		if (RA3Formation::layoutMove(all, dest, reverse, out, &prio))
			for (size_t i = 0; i < all.size(); ++i)
			{
				places[all[i]->getID()] = out[i];
				prios[all[i]->getID()] = prio[i];
			}
	}
	if (places.empty())
		return FALSE;
	for (Object *obj : movers)
	{
		std::map<ObjectID, Coord3D>::const_iterator p = places.find(obj->getID());
		Coord3D at = p != places.end() ? p->second : dest;
		obj->getAI()->aiMoveToPosition(&at, CMD_FROM_PLAYER);
		// (rules 4, M3 commit D; IDA round 20 A 20.2.1, round 21 B 21.5.4) AI+324, the formation slot priority: 54E780 gives
		// each member its slot's value (rows + 1 - r) as the layout is made; ours after the move is issued (issuing it ends
		// the old move, 6D9320, which clears it; 82AD10 keeps it round a re-issued move). A member without a slot: 0
		std::map<ObjectID, Int>::const_iterator q = prios.find(obj->getID());
		RA3Push::setFormationPriority(obj, q != prios.end() ? q->second : 0);
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (S-B step 2 = SM-04 W-3a): a player's unit order, one of the original's 787500 commands (filtered by
  * AIUpdateInterface::ra3DupDrops): the order chain's kinds but an ability (RA3OrderChain; MSG_RA3_POWER not), and
  * waypoints, guard, stop, evacuate, repair / heal (GameClient/RA3Plan's list), scattering (82C320 -> 571D90, E1; GGC_RA3_DUPCMD_SCATTER_OLD=1:
  * not). Not: an exit (4DDBD0: its +88 is off, never remembered), a stance (7640F0 gives its stop itself), an ability (its module gives its orders) */
//-------------------------------------------------------------------------------------------------
static Bool ra3DupOrderMessage( GameMessage::Type t )
{
	switch (t)
	{
		case GameMessage::MSG_DO_MOVETO:
		case GameMessage::MSG_RA3_MOVE_FACING:
		case GameMessage::MSG_DO_ATTACKMOVETO:
		case GameMessage::MSG_DO_FORCEMOVETO:
		case GameMessage::MSG_ADD_WAYPOINT:
		case GameMessage::MSG_RA3_REVERSE_MOVE:
		case GameMessage::MSG_DO_ATTACK_OBJECT:
		case GameMessage::MSG_DO_FORCE_ATTACK_OBJECT:
		case GameMessage::MSG_DO_FORCE_ATTACK_GROUND:
		case GameMessage::MSG_ENTER:
		case GameMessage::MSG_DOCK:
		case GameMessage::MSG_GET_REPAIRED:
		case GameMessage::MSG_GET_HEALED:
		case GameMessage::MSG_DO_GUARD_POSITION:
		case GameMessage::MSG_DO_GUARD_OBJECT:
		case GameMessage::MSG_EVACUATE:
		case GameMessage::MSG_DO_STOP:
			return TRUE;
		case GameMessage::MSG_DO_SCATTER:
		{
			const char *old = GGC_LOGIC_ENV("GGC_RA3_DUPCMD_SCATTER_OLD");
			return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
		}
		default:
			return FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3GameLogic::changeSelection( Player *player, const Object *obj, SelectionChange change )
{
	RA3Player *owner = RA3Player::of( player );
	if (owner == nullptr || !RA3GroupOrders::withoutGroups())
		return FALSE;
	switch (change)
	{
		case SELECT_ONLY: owner->selectOnly( obj ); break;
		case SELECT_TOO: owner->selectToo( obj ); break;
		case DESELECT: owner->deselect( obj ); break;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (a formation and a cheer, for which Red Alert 3 has no key, find nobody then)
/// the messages whose case is still the shared one and reads the group; every other goes by the IDs (selectionFor)
Bool RA3GameLogic::ownsSelection( GameMessage::Type type ) const
{
	if (!RA3GroupOrders::withoutGroups() || forceAttackKeepsToPrimaryWeapon())
		return FALSE;
	if (type == GameMessage::MSG_DO_SALVAGE)
		return RA3Collect::on() && RA3GroupOrders::on();	// (orderSelection's)
	switch (type)
	{
		case GameMessage::MSG_LOGIC_CRC:
		case GameMessage::MSG_SET_REPLAY_CAMERA:
		case GameMessage::MSG_CLEAR_GAME_DATA:
		case GameMessage::MSG_DO_WEAPON:
		case GameMessage::MSG_DO_WEAPON_AT_OBJECT:
		case GameMessage::MSG_DO_WEAPON_AT_LOCATION:
		case GameMessage::MSG_COMBATDROP_AT_OBJECT:
		case GameMessage::MSG_COMBATDROP_AT_LOCATION:
		case GameMessage::MSG_SWITCH_WEAPONS:
		case GameMessage::MSG_SET_MINE_CLEARING_DETAIL:
		case GameMessage::MSG_DO_SPECIAL_POWER:
		case GameMessage::MSG_DO_SPECIAL_POWER_AT_LOCATION:
		case GameMessage::MSG_DO_SPECIAL_POWER_AT_OBJECT:
		case GameMessage::MSG_DO_SPECIAL_POWER_OVERRIDE_DESTINATION:
		case GameMessage::MSG_DO_SALVAGE:
#if defined(RTS_DEBUG) || defined (_ALLOW_DEBUG_CHEATS_IN_RELEASE)
		case GameMessage::MSG_DEBUG_KILL_SELECTION:
#endif
		case GameMessage::MSG_EXIT:
		case GameMessage::MSG_EXECUTE_RAILED_TRANSPORT:
		case GameMessage::MSG_INTERNET_HACK:
		case GameMessage::MSG_DO_REPAIR:
		case GameMessage::MSG_RESUME_CONSTRUCTION:
		case GameMessage::MSG_QUEUE_UPGRADE:
		case GameMessage::MSG_CANCEL_UPGRADE:
		case GameMessage::MSG_QUEUE_UNIT_CREATE:
		case GameMessage::MSG_CANCEL_UNIT_CREATE:
		case GameMessage::MSG_DOZER_CONSTRUCT:
		case GameMessage::MSG_DOZER_CONSTRUCT_LINE:
		case GameMessage::MSG_DOZER_CANCEL_CONSTRUCT:
		case GameMessage::MSG_SELL:
		case GameMessage::MSG_TOGGLE_OVERCHARGE:
#ifdef ALLOW_SURRENDER
		case GameMessage::MSG_DO_SURRENDER:
		case GameMessage::MSG_PICK_UP_PRISONER:
		case GameMessage::MSG_RETURN_TO_PRISON:
#endif
		case GameMessage::MSG_SET_BEACON_TEXT:
			return FALSE;
		default:
			return TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
/** (4DF0E0, E1) the attacks (525, 526), firing at the ground (527) and stopping (538) go to all that is selected, not his own only, when the first of
	it is an ally's GARRISON with somebody of his inside. (523, letting one out, too: its case is still the shared one)
	GGC_RA3_ALLY_GARRISON_ORDER_OLD=1: never */
static Bool goesToAlly( GameMessage::Type type, const Player *player, const std::vector<ObjectID> &ids )
{
	switch (type)
	{
		case GameMessage::MSG_DO_ATTACK_OBJECT:
		case GameMessage::MSG_DO_FORCE_ATTACK_OBJECT:
		case GameMessage::MSG_DO_FORCE_ATTACK_GROUND:
		case GameMessage::MSG_DO_STOP:
			break;
		default:
			return FALSE;
	}
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ALLY_GARRISON_ORDER_OLD");
	if (ids.empty() || (old != nullptr && old[0] == '1'))
		return FALSE;
	static const Int s_garrison = RA3GameObjectTemplate::kindOfBit( "GARRISON" );
	const Object *first = TheGameLogic->findObjectByID( ids.front() );
	if (first == nullptr || !RA3GameObjectTemplate::of( first->getTemplate() ).hasKindOfBit( s_garrison ) || first->getContain() == nullptr
		|| first->getTeam() == nullptr || first->getTeam()->getRelationship( RA3Player::givenTeam( player ) ) != ALLIES)		// (6FB960)
		return FALSE;
	const ContainedItemsList *inside = first->getContain()->getContainedItemsList();
	return inside != nullptr && std::any_of( inside->begin(), inside->end(), [player]( const Object *passenger )
		{ return passenger->getControllingPlayer() == player; } );
}

/// the units a message is for: a kept order's, else the player's selection; only his own (815090). With a group (ownsSelection FALSE): its members
static std::vector<ObjectID> selectionFor( const Player *player, AIGroup *group, GameMessage::Type type )
{
	if (group != nullptr)
		return group->getAllIDs();
	const RA3Player *owner = RA3Player::of( player );
	if (owner == nullptr || !RA3GroupOrders::withoutGroups())
		return std::vector<ObjectID>();
	std::vector<ObjectID> ids = RA3OrderChain::carrying() ? RA3OrderChain::keptUnits() : owner->getSelectedIDs();
	if (goesToAlly( type, player, ids ))
		return ids;
	ids.erase( std::remove_if( ids.begin(), ids.end(), [player]( ObjectID id )
	{
		const Object *obj = TheGameLogic->findObjectByID( id );
		return obj == nullptr || obj->getControllingPlayer() != player;
	} ), ids.end() );
	return ids;
}

/// (4F23E0 has no such step, E1: neither the attacks, 523 to 527, nor a stop: there are no locks) GGC_RA3_WEAPON_LOCK_OLD=1 and Command & Conquer 3's games
static void releaseTemporaryLocks( const std::vector<ObjectID> &ids )
{
	if (!RA3WeaponSet::ra3HasLocks())
		return;
	for (const ObjectID id : ids)
		if (Object *obj = TheGameLogic->findObjectByID( id ))
			obj->releaseWeaponLock( LOCKED_TEMPORARILY );
}

/// a replay seen through a player's eyes shows what he has selected. (OpenCNC: 4F23E0 selects nothing for the one who looks on; 86B500 tells the client
/// what each player has selected)
static void showSelection( const Player *player, const std::vector<ObjectID> &ids )
{
	if (ids.empty() || RA3OrderChain::carrying() || !TheRecorder->isPlaybackMode() || !TheGlobalData->m_useCameraInReplay
		|| TheControlBar->getObserverLookAtPlayer() != player)
		return;
	TheInGameUI->deselectAllDrawables();
	for (const ObjectID id : ids)
		if (const Object *obj = TheGameLogic->findObjectByID( id ))
			if (Drawable *draw = obj->getDrawable())
				TheInGameUI->selectDrawable( draw );
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (S3-1): a kept order of the order chain is for the objects it was kept for, not the selection
Bool RA3GameLogic::fillGroup( AIGroupPtr &group )
{
	if (!RA3OrderChain::carrying())
		return FALSE;
	RA3OrderChain::fillGroup(pointerOf(group));
	return TRUE;
}

Bool RA3GameLogic::carriesKeptOrder() const
{
	return RA3OrderChain::carrying();
}

//-------------------------------------------------------------------------------------------------
/// what a player selects; (Uprising) nothing while a script has locked the selection (0xAAC370's cases)
static Bool changesSelection( GameMessage::Type type )
{
	switch (type)
	{
		case GameMessage::MSG_CREATE_SELECTED_GROUP:
		case GameMessage::MSG_CREATE_SELECTED_GROUP_NO_SOUND:
		case GameMessage::MSG_DESTROY_SELECTED_GROUP:
		case GameMessage::MSG_REMOVE_FROM_SELECTED_GROUP:
			return TRUE;
		default:
			return (type >= GameMessage::MSG_SELECT_TEAM0 && type <= GameMessage::MSG_SELECT_TEAM9)
				|| (type >= GameMessage::MSG_ADD_TEAM0 && type <= GameMessage::MSG_ADD_TEAM9);
	}
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (S3-1): the order chain takes the order mode message, and the unit orders of a player in queue or planning mode (they are
/// kept, and carried out later through the dispatcher: GameLogic/RA3OrderChain.h)
Bool RA3GameLogic::takeMessage( GameMessage *msg, Player *player, AIGroupPtr &group )
{
	if (RA3Scripts::isSelectionLocked() && changesSelection(msg->getType()))
		return TRUE;
	return !RA3OrderChain::carrying() && RA3OrderChain::takeMessage(msg, player, selectionFor(player, pointerOf(group), msg->getType()));
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (S-B step 2): a player's unit order goes through the repeated-command filter (the original's 787500 -> 6EFC50)
static std::vector<Int> s_messageScopeFlags;

Bool RA3GameLogic::beginMessage( GameMessage::Type type )
{
	const Bool dup = ra3DupOrderMessage(type);
	if (dup)
		++RA3AIUpdateInterface::s_ra3DupOrders;
	const Bool fb = RA3OrderChain::hasPendingOrderFeedback();
	if (!dup && !fb)
		return FALSE;
	s_messageScopeFlags.push_back((dup ? 1 : 0) | (fb ? 2 : 0));
	return TRUE;
}

void RA3GameLogic::endMessage()
{
	if (s_messageScopeFlags.empty())
		return;
	const Int flags = s_messageScopeFlags.back();
	s_messageScopeFlags.pop_back();
	if (flags & 1)
		--RA3AIUpdateInterface::s_ra3DupOrders;
	if (flags & 2)
		RA3OrderChain::flushOrderFeedback();
}

//-------------------------------------------------------------------------------------------------
/// a human player's order to a place his units may not enter is refused
static Bool refusedPlace( GameMessage::Type type, GameMessage *msg, const Player *player )
{
	switch (type)
	{
		case GameMessage::MSG_DO_MOVETO:
		case GameMessage::MSG_DO_ATTACKMOVETO:
		case GameMessage::MSG_DO_FORCEMOVETO:
		case GameMessage::MSG_ADD_WAYPOINT:
		case GameMessage::MSG_RA3_MOVE_FACING:
		case GameMessage::MSG_RA3_REVERSE_MOVE:
			return player->getPlayerType() == PLAYER_HUMAN && msg->getArgumentCount() > 0
				&& RA3Scripts::isPositionHumanImpassable(msg->getArgument(0)->location);
		default:
			return FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
/// (RA3CommandXlat::noteTarget) where what is meant stood when he last saw it; nullptr: he saw the thing itself
static const Coord3D *rememberedPlace( GameMessage *msg, Int i )
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_FOG_ORDER_OLD");
	if (Sage::tiberiumGame() || (old != nullptr && old[0] == '1') || msg->getArgumentCount() <= i || msg->getArgumentDataType( i ) != ARGUMENTDATATYPE_LOCATION)
		return nullptr;
	return &msg->getArgument( i )->location;
}

/// (4F23E0's 529, 4D5A10; A81F30, E1) a crate that is gone: no order. Its message names the crate alone (882870, 8C5850, B0EA50, E2), never a picture of
/// it, which alone would give a place. GGC_RA3_SALVAGE_GONE_OLD=1: a move to where it was
static Bool goneCrateIsNothing()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SALVAGE_GONE_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

const Coord3D *RA3GameLogic::goesThereInstead( GameMessage *msg, const Player *player )
{
	const auto objectAt = [msg]( Int i ) { return msg->getArgumentCount() > i ? TheGameLogic->findObjectByID( msg->getArgument( i )->objectID ) : nullptr; };
	switch (msg->getType())
	{
		case GameMessage::MSG_DO_ATTACK_OBJECT:
		case GameMessage::MSG_DO_FORCE_ATTACK_OBJECT:
		{
			const Object *victim = objectAt( 0 );
			return victim == nullptr || player->getRelationship( victim->getTeam() ) != ENEMIES ? rememberedPlace( msg, 1 ) : nullptr;
		}
		case GameMessage::MSG_ENTER:
			return objectAt( 1 ) == nullptr ? rememberedPlace( msg, 2 ) : nullptr;
		case GameMessage::MSG_DO_SALVAGE:
			return !goneCrateIsNothing() && msg->getArgumentCount() > 1 && objectAt( 1 ) == nullptr ? &msg->getArgument( 0 )->location : nullptr;
		default:
			return nullptr;
	}
}

Bool RA3GameLogic::meansNothing( GameMessage *msg, const Player *player )
{
	const Bool attack = msg->getType() == GameMessage::MSG_DO_ATTACK_OBJECT || msg->getType() == GameMessage::MSG_DO_FORCE_ATTACK_OBJECT;
	const Bool crate = msg->getType() == GameMessage::MSG_DO_SALVAGE && goneCrateIsNothing();
	const Int i = attack ? 0 : 1;
	return (attack || crate || msg->getType() == GameMessage::MSG_ENTER) && msg->getArgumentCount() > i
		&& TheGameLogic->findObjectByID( msg->getArgument( i )->objectID ) == nullptr && goesThereInstead( msg, player ) == nullptr;
}

//-------------------------------------------------------------------------------------------------
/// 4F23E0: the orders of a selection that are no move (RA3GroupOrders). FALSE: Command & Conquer 3, or their switches: the shared cases
static Bool orderSelection( GameMessage::Type type, GameMessage *msg, const std::vector<ObjectID> &ids, const Player *player )
{
	const auto objectAt = [msg]( Int i ) { return TheGameLogic->findObjectByID( msg->getArgument( i )->objectID ); };
	const auto each = [&ids]( const std::function<void( AIUpdateInterface * )> &tell )
	{
		for (const ObjectID id : ids)
			if (Object *obj = TheGameLogic->findObjectByID( id ))
				if (AIUpdateInterface *ai = obj->getAI())
					tell( ai );
	};
	switch (type)
	{
		case GameMessage::MSG_DO_ATTACK_OBJECT:
		case GameMessage::MSG_DO_FORCE_ATTACK_OBJECT:
		{
			if (!RA3GroupOrders::attacksOwn())
				return FALSE;
			// (4F4354-4F43A7, 8498C0, 4D5A10; E2) one he only remembers: attacked if it is there and still his enemy's, else they walk to where it was
			Object *victim = objectAt( 0 );
			const Coord3D *seenAt = rememberedPlace( msg, 1 );
			if (victim != nullptr && (seenAt == nullptr || player->getRelationship( victim->getTeam() ) == ENEMIES))
			{
				releaseTemporaryLocks( ids );
				RA3GroupOrders::attack( ids, victim, type == GameMessage::MSG_DO_FORCE_ATTACK_OBJECT, player );
			}
			else if (seenAt != nullptr)
			{
				releaseTemporaryLocks( ids );
				RA3GroupOrders::order( ids, *seenAt, RA3GroupOrders::MOVE );
			}
			return TRUE;
		}
		case GameMessage::MSG_DO_FORCE_ATTACK_GROUND:
			if (!RA3GroupOrders::attacksOwn() || RA3GameLogic::get()->forceAttackKeepsToPrimaryWeapon())
				return FALSE;
			releaseTemporaryLocks( ids );
			RA3GroupOrders::attackGround( ids, msg->getArgument( 0 )->location, player );
			return TRUE;
		// (4F23E0's 529) each goes and fetches the crate; it is gone: nothing (goneCrateIsNothing)
		case GameMessage::MSG_DO_SALVAGE:
		{
			Object *crate = RA3Collect::on() && msg->getArgumentCount() > 1 ? objectAt( 1 ) : nullptr;
			if (!RA3Collect::on() || !RA3GroupOrders::on())
				return FALSE;
			if (crate == nullptr && msg->getArgumentCount() > 1 && goneCrateIsNothing())
				return TRUE;
			releaseTemporaryLocks( ids );
			if (crate == nullptr)
				RA3GroupOrders::order( ids, msg->getArgument( 0 )->location, RA3GroupOrders::MOVE );
			for (const ObjectID id : ids)
				RA3Collect::send( TheGameLogic->findObjectByID( id ), crate, CMD_FROM_PLAYER );
			return TRUE;
		}
		case GameMessage::MSG_ENTER:
			if (!RA3GroupOrders::entersOwn())
				return FALSE;
			if (Object *target = objectAt( 1 ))
			{
				releaseTemporaryLocks( ids );
				RA3GroupOrders::enter( ids, target );
			}
			else if (const Coord3D *seenAt = rememberedPlace( msg, 2 ))		// (4F3E26-4F3E83: it is gone)
			{
				releaseTemporaryLocks( ids );
				RA3GroupOrders::order( ids, *seenAt, RA3GroupOrders::MOVE );
			}
			return TRUE;
		case GameMessage::MSG_EVACUATE:
			if (!RA3GroupOrders::evacuatesOwn())
				return FALSE;
			releaseTemporaryLocks( ids );
			RA3GroupOrders::evacuate( ids );
			return TRUE;
		case GameMessage::MSG_DO_STOP:
		{
			if (!RA3GroupOrders::stopsOwn())
				return FALSE;
			std::vector<Object *> units;
			for (const ObjectID id : ids)
				if (Object *obj = TheGameLogic->findObjectByID( id ))
					units.push_back( obj );
			RA3GroupOrders::stop( units, CMD_FROM_PLAYER, player );
			return TRUE;
		}
		case GameMessage::MSG_DO_SCATTER:
			if (!RA3GroupOrders::on())
				return FALSE;
			RA3GroupOrders::scatter( ids );
			return TRUE;
		case GameMessage::MSG_DO_GUARD_POSITION:
			if (!RA3GroupOrders::on())
				return FALSE;
			each( [msg]( AIUpdateInterface *ai )		// (536: 82D110, command 29)
				{ ai->aiGuardPosition( &msg->getArgument( 0 )->location, static_cast<GuardMode>(msg->getArgument( 1 )->integer), CMD_FROM_PLAYER ); } );
			return TRUE;
		case GameMessage::MSG_DO_GUARD_OBJECT:
			return RA3GroupOrders::guardsOwn();		// (537: 868E90, a bare return: nobody does anything)
		case GameMessage::MSG_DOCK:
			if (!RA3GroupOrders::on())
				return FALSE;
			if (Object *dock = objectAt( 0 ))		// (530: 82CE80, command 23)
				each( [dock]( AIUpdateInterface *ai ) { ai->aiDock( dock, CMD_FROM_PLAYER ); } );
			return TRUE;
		case GameMessage::MSG_GET_REPAIRED:
			if (!RA3GroupOrders::on())
				return FALSE;
			if (Object *depot = objectAt( 0 ))		// (no message of 1.12's)
				each( [depot]( AIUpdateInterface *ai ) { ai->aiGetRepaired( depot, CMD_FROM_PLAYER ); } );
			return TRUE;
		case GameMessage::MSG_GET_HEALED:
			if (!RA3GroupOrders::on())
				return FALSE;
			if (Object *depot = objectAt( 0 ))		// (the same)
				each( [depot]( AIUpdateInterface *ai ) { ai->aiGetHealed( depot, CMD_FROM_PLAYER ); } );
			return TRUE;
		default:
			return FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
/** (523 in 4F23E0; 708610, 71F710; E1) MSG_EXIT: who goes out, and of what (a message without that: of the one selected). His own, and only one who
	* is in it. When he is not there any more, the first of those inside goes instead, told as
	* by a script (source 1), stopped or not. No weapon lock is let go for it.
	* GGC_RA3_EXIT_ONE_OLD=1: Zero Hour's onExit. TRUE: done here */
static Bool letOneOut( const GameMessage &msg, const Player &player, const std::vector<ObjectID> &selected )
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_EXIT_ONE_OLD");
	const Bool ra3On = Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
	const Bool cc3On = Sage::cc3ExitContainerUIOn();
	if ((!ra3On && !cc3On) || msg.getArgumentCount() < 1)
		return FALSE;
	const Bool named = msg.getArgumentCount() >= 2;
	if (!named && selected.size() != 1)
		return TRUE;
	Object *holder = TheGameLogic->findObjectByID( named ? msg.getArgument( 1 )->objectID : selected.front() );
	const ContainModuleInterface *contain = holder != nullptr ? holder->getContain() : nullptr;
	const ContainedItemsList *inside = contain != nullptr ? contain->getContainedItemsList() : nullptr;
	if (inside == nullptr || inside->empty())
		return TRUE;
	Object *leaver = TheGameLogic->findObjectByID( msg.getArgument( 0 )->objectID );
	const Bool gone = leaver == nullptr;
	if (gone)
	{
		leaver = inside->front();
		if (cc3On)
		{
			leaver = nullptr;
			for (Object *item : *inside)
			{
				if (item != nullptr && !RA3HordeTransportContain::isSquadMember(item))
				{
					leaver = item;
					break;
				}
			}
			if (leaver == nullptr)
				return TRUE;
		}
	}
	else if (leaver->getControllingPlayer() != &player ||
	         (cc3On && RA3HordeTransportContain::isSquadMember(leaver)) ||
	         std::find( inside->begin(), inside->end(), leaver ) == inside->end())
		return TRUE;
	if (AIUpdateInterface *ai = leaver->getAI())
		ai->aiExit( holder, gone ? CMD_FROM_SCRIPT : CMD_FROM_PLAYER );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3GameLogic::executeMessage( GameMessage::Type type, GameMessage *msg, Player *player, AIGroupPtr &group )
{
	if (refusedPlace(type, msg, player))
		return TRUE;
	const std::vector<ObjectID> ids = selectionFor(player, pointerOf(group), type);
	if (!group && ownsSelection(type))
		showSelection(player, ids);
	if (!ids.empty() && orderSelection(type, msg, ids, player))
		return TRUE;
	switch (type)
	{
		// OpenCNC (Red Alert 3, R7.5): Red Alert 3's commands
		case GameMessage::MSG_RA3_CONSTRUCT:
		case GameMessage::MSG_RA3_CANCEL_CONSTRUCT:
		case GameMessage::MSG_RA3_PLACE:
		case GameMessage::MSG_RA3_PLACE_LINE:
		case GameMessage::MSG_RA3_HOLD:
		case GameMessage::MSG_RA3_PRODUCE:
		case GameMessage::MSG_RA3_CANCEL_PRODUCE:
		case GameMessage::MSG_RA3_RESEARCH:
		case GameMessage::MSG_RA3_CANCEL_RESEARCH:
		case GameMessage::MSG_RA3_SELL:
		case GameMessage::MSG_RA3_REPAIR:
		case GameMessage::MSG_RA3_STANCE:
		case GameMessage::MSG_RA3_POWER:
		case GameMessage::MSG_RA3_RALLY:
		{
			RA3Commands::execute(msg, player);
			break;
		}
		// Uprising's (0x858BB0)
		case GameMessage::MSG_RA3_RED_ALERT:
		{
			RA3RedAlertManager *alert = RA3Player::of(player) ? RA3Player::of(player)->getRA3RedAlertManager() : nullptr;
			if (alert && msg->getArgumentCount() > 0)
				alert->startDeposit(static_cast<UnsignedInt>(max(0, msg->getArgument(0)->integer)));
			break;
		}
		case GameMessage::MSG_EXIT:
			return letOneOut( *msg, *player, ids );
		case GameMessage::MSG_RA3_SIGNAL:
		case GameMessage::MSG_RA3_SIGNAL_REMOVE:
		case GameMessage::MSG_RA3_SIGNAL_TEXT:
		{
			RA3AllySignals::execute(msg, player);
			break;
		}
		// (4F23E0's cases 532, 533, 534, 535: RA3GroupOrders) FALSE: Command & Conquer 3, or their switches: the shared cases
		case GameMessage::MSG_DO_MOVETO:
		case GameMessage::MSG_DO_ATTACKMOVETO:
		case GameMessage::MSG_DO_FORCEMOVETO:
			if (!RA3GroupOrders::on())
				return FALSE;
			if (!ids.empty())
			{
				releaseTemporaryLocks( ids );
				RA3GroupOrders::order( ids, msg->getArgument( 0 )->location,
					type == GameMessage::MSG_DO_ATTACKMOVETO ? RA3GroupOrders::ATTACK_MOVE : RA3GroupOrders::MOVE );
			}
			break;
		case GameMessage::MSG_ADD_WAYPOINT:
			if (!RA3GroupOrders::appendsOwn())
				return FALSE;
			if (!ids.empty())
			{
				releaseTemporaryLocks( ids );
				std::vector<Object *> units;
				for (const ObjectID id : ids)
					if (Object *obj = TheGameLogic->findObjectByID( id ))
						units.push_back( obj );
				RA3GroupOrders::send( units, msg->getArgument( 0 )->location, TRUE, CMD_FROM_PLAYER );
			}
			break;
		// OpenCNC (Red Alert 3, R11.3): the reverse move order: what is selected moves there, as MSG_DO_MOVETO; the ones whose
		// locomotor can (CanReverseMove) drive backwards all the way
		case GameMessage::MSG_RA3_REVERSE_MOVE:
		{
			Coord3D dest = msg->getArgument( 0 )->location;
			if (!ids.empty() && RA3GroupOrders::on())
			{
				releaseTemporaryLocks( ids );
				RA3GroupOrders::order( ids, dest, RA3GroupOrders::REVERSE_MOVE );
				break;
			}
			if( group )
			{
				if (RA3WeaponSet::ra3HasLocks())
					group->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);	// release any temporary locks.
				// (IDA round 14, 14.6.1) several: Red Alert 3's auto formation, facing away from the place
				if (!autoFormationMove( dest, TRUE, group ))
					group->groupMoveToPosition( &dest, false, CMD_FROM_PLAYER );
				RA3Commands::startReverseMoves( group->getAllIDs() );
			}
			break;
		}
		// OpenCNC (Red Alert 3, S3): a move dragged to face (the original's command 2C): as MSG_DO_MOVETO, then each unit
		// turns to the angle once there (AIUpdateInterface::setRA3FinalFacing). A unit whose locomotor can drive backwards
		// (CanReverseMove) and whose way there is more than 90 degrees from the facing drives there backwards, so it gets
		// there facing about the right way (test8 f6574: the original's Hammer backs east, its gun to the west, then
		// drives on at once; the rule is a guess from the video, to ask the original). GGC_RA3_FACING_REVERSE_OLD=1: no
		// backing. The original also lays the group out across the facing; not yet (the group keeps its formation)
		case GameMessage::MSG_RA3_MOVE_FACING:
		{
			if (RA3GroupOrders::dragsOwn())
			{
				if (!ids.empty() && msg->getArgumentCount() > 1)
				{
					releaseTemporaryLocks( ids );
					RA3GroupOrders::drag( ids, msg->getArgument( 0 )->location, msg->getArgument( 1 )->real,
						msg->getArgumentCount() > 3 ? msg->getArgument( 3 )->integer : -1, msg->getArgumentCount() > 2 && msg->getArgument( 2 )->boolean,
						msg->getArgumentCount() > 4 && msg->getArgument( 4 )->boolean );
				}
				break;
			}
			// (IDA round 13, 13.3.2) Red Alert 3's formation: each unit to its own place (GameLogic/RA3Formation.h);
			// GGC_RA3_FORMATION_OLD=1: a group move, as before
			Bool formed = FALSE;
			if( group && RA3Formation::on() )
			{
				std::vector<Object *> objs;
				const VecObjectID &ids = group->getAllIDs();
				for (VecObjectID::const_iterator it = ids.begin(); it != ids.end(); ++it)
					if (Object *obj = TheGameLogic->findObjectByID(*it))
						if (obj->getAI())
							objs.push_back(obj);
				std::vector<Coord3D> places;
				std::vector<Int> prios;	// (rules 4, M3 commit D) AI+324 per member (round 21 B 21.5.4)
				const Int formation = msg->getArgumentCount() > 3 ? msg->getArgument( 3 )->integer : -1;
				if (!objs.empty() && RA3Formation::layout(objs, msg->getArgument( 0 )->location, msg->getArgument( 1 )->real, formation, places, &prios))
				{
					if (RA3WeaponSet::ra3HasLocks())
						group->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);
					for (size_t i = 0; i < objs.size(); ++i)
					{
						objs[i]->getAI()->aiMoveToPosition(&places[i], CMD_FROM_PLAYER);
						RA3Push::setFormationPriority(objs[i], i < prios.size() ? prios[i] : 0);	// (M3 commit D: after the move, as above)
					}
					formed = TRUE;
				}
			}
			if (!formed && group)
			{
				Coord3D dest = msg->getArgument( 0 )->location;
				if (RA3WeaponSet::ra3HasLocks())
					group->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);
				group->groupMoveToPosition( &dest, false, CMD_FROM_PLAYER );
			}
			if( group && msg->getArgumentCount() > 1 )
			{
				// (IDA round 13, 13.1 / 13.3) the original's 556: position, angle, formation, flagA, flagB. It drives
				// backwards only when flagB says so (and it can: Locomotor CanReverseMove, RA3Commands::startReverseMoves);
				// the final facing is not a wish to reverse. GGC_RA3_FACING_REVERSE_OLD=2: as from 2026-10-31 to 11-01,
				// backwards also when the goal is behind the final facing (our guess from test8's video)
				const char *reverseEnv = GGC_LOGIC_ENV("GGC_RA3_FACING_REVERSE_OLD");
				static const Int reverseOld = reverseEnv ? atoi(reverseEnv) : 0;
				const Coord3D dest = msg->getArgument( 0 )->location;
				const Real angle = msg->getArgument( 1 )->real;
				const Bool flagB = msg->getArgumentCount() > 2 && msg->getArgument( 2 )->boolean;
				std::vector<ObjectID> backing;
				const VecObjectID &ids = group->getAllIDs();
				for (VecObjectID::const_iterator it = ids.begin(); it != ids.end(); ++it)
					if (Object *obj = TheGameLogic->findObjectByID(*it))
						if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj))
						{
							ai->setRA3FinalFacing(angle);
							const Real dx = dest.x - obj->getPosition()->x, dy = dest.y - obj->getPosition()->y;
							const Bool guessed = reverseOld == 2 && dx * Cos(angle) + dy * Sin(angle) < 0;
							if (flagB || guessed)
								backing.push_back(*it);
						}
				RA3Commands::startReverseMoves( backing );
			}
			break;
		}
		case GameMessage::MSG_CREATE_SELECTED_GROUP_NO_SOUND:
		case GameMessage::MSG_CREATE_SELECTED_GROUP:
			select( msg, player );
			break;
		case GameMessage::MSG_REMOVE_FROM_SELECTED_GROUP:
			removeFromSelection( msg, player );
			break;
		case GameMessage::MSG_DESTROY_SELECTED_GROUP:
			player->setCurrentlySelectedAIGroup( nullptr );
			break;
		case GameMessage::MSG_SELF_DESTRUCT:
			surrender( player, msg->getArgument( 0 )->boolean );
			break;
		default:
			if (type >= GameMessage::MSG_CREATE_TEAM0 && type <= GameMessage::MSG_CREATE_TEAM9)
				player->processCreateTeamGameMessage( type - GameMessage::MSG_CREATE_TEAM0, msg );
			else if (type >= GameMessage::MSG_SELECT_TEAM0 && type <= GameMessage::MSG_SELECT_TEAM9)
				player->processSelectTeamGameMessage( type - GameMessage::MSG_SELECT_TEAM0 );
			else if (type >= GameMessage::MSG_ADD_TEAM0 && type <= GameMessage::MSG_ADD_TEAM9)
				player->processAddTeamGameMessage( type - GameMessage::MSG_ADD_TEAM0 );
			else
				return FALSE;
			break;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (4D54A0, 7462C0, E1) one who is not selected with others (a building) is taken alone, and also when nobody is selected yet.
/// GGC_RA3_SELECT_FIRST_OLD=1, and the other games: only as a new selection
static Bool joinsSelection( const Object *obj, const Player *player )
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SELECT_FIRST_OLD");
	if (obj->isMassSelectable())
		return TRUE;
	const RA3Player *owner = RA3Player::of( player );
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1') && RA3GroupOrders::withoutGroups() && owner != nullptr
		&& owner->getSelectedIDs().empty();
}

/** (4F23E0's 500, 4D54A0, E1) the first argument: a new selection, not added to the old one; then the objects, and once one was there the rest are
	* added. What was selected goes first, so a new selection of nothing there is none (GGC_RA3_SELECT_NONE_OLD=1: the old one stays). (Not here: the
	* original's second argument gives those selected before to the owner of the first object, an ally: 4E9D10, the GiftManager; that it tells the client
	* who is selected, 86B500; and the modules, 7170A0: only a HordeContain listens, their +256, E2) */
void RA3GameLogic::select( GameMessage *msg, Player *player )
{
	Bool anew = msg->getArgument( 0 )->boolean;
	std::vector<ObjectID> taken;
	for (Int i = 1; i < msg->getArgumentCount(); ++i)
	{
		Object *obj = TheGameLogic->findObjectByID( msg->getArgument( i )->objectID );
		if (obj != nullptr)
			obj = selectedFor( obj, taken );
		if (obj == nullptr)
			continue;
		if (anew || joinsSelection( obj, player ))
		{
			if (!changeSelection( player, obj, anew ? SELECT_ONLY : SELECT_TOO ))
				TheGameLogic->selectObject( obj, anew, player->getPlayerMask() );
		}
		anew = FALSE;
	}
	const char *noneOld = GGC_LOGIC_ENV("GGC_RA3_SELECT_NONE_OLD");
	if (anew && Sage::isRedAlert3Family() && RA3GroupOrders::withoutGroups() && !(noneOld != nullptr && noneOld[0] == '1'))
		player->setCurrentlySelectedAIGroup( nullptr );
}

/// (4F23E0's 505, E1) each of them, whoever's it is
void RA3GameLogic::removeFromSelection( GameMessage *msg, Player *player )
{
	for (Int i = 0; i < msg->getArgumentCount(); ++i)
	{
		std::vector<ObjectID> taken;
		Object *obj = TheGameLogic->findObjectByID( msg->getArgument( i )->objectID );
		if (obj != nullptr)
			obj = selectedFor( obj, taken );
		if (obj != nullptr)
			TheGameLogic->deselectObject( obj, player->getPlayerMask() );
	}
}

/// (4D56C0, E1) an ally on both sides who has not been beaten
static Bool canInherit( const Player *from, Player *to )
{
	if (to == nullptr || to->getPlayerIndex() == from->getPlayerIndex())
		return FALSE;
	const Bool friends = from->getRelationship( RA3Player::givenTeam( to ) ) == ALLIES && to->getRelationship( RA3Player::givenTeam( from ) ) == ALLIES;
	return friends && !TheVictoryConditions->hasSinglePlayerBeenDefeated( to );
}

/// (4D56C0, E1) what he has goes to the first such ally in the player list (852670), if he wants that and there is one; the rest dies with him
void RA3GameLogic::surrender( Player *player, Bool toAnAlly )
{
	Player *heir = nullptr;
	for (Int i = 0; toAnAlly && heir == nullptr && i < ThePlayerList->getPlayerCount(); ++i)
		if (canInherit( player, ThePlayerList->getNthPlayer( i ) ))
			heir = ThePlayerList->getNthPlayer( i );
	if (heir != nullptr)
		heir->transferAssetsFromThat( player );
	player->killPlayer();
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (IDA round 14, 14.6.1): several units: the auto formation
Bool RA3GameLogic::moveGroup( const Coord3D &dest, AIGroupPtr &group )
{
	return autoFormationMove( dest, FALSE, group );
}

//-------------------------------------------------------------------------------------------------
Bool RA3GameLogic::forceAttackKeepsToPrimaryWeapon() const
{
	const char *banzaiOverrideOld = GGC_LOGIC_ENV("GGC_RA3_BANZAI_GROUND_OVERRIDE_OLD");
	return !RA3Pathfinder::ra3Rules4Game() || (banzaiOverrideOld != nullptr && banzaiOverrideOld[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool RA3GameLogic::purchaseTech( GameMessage *msg, Player *player, Bool &purchased )
{
	const NameKeyType techKey = static_cast<NameKeyType>(msg->getArgument(0)->integer);
	const RA3PlayerTech *tech = (techKey != NAMEKEY_INVALID && TheRA3PlayerTechStore)
		? TheRA3PlayerTechStore->findPlayerTechByKey(techKey)
		: nullptr;
	purchased = tech != nullptr && RA3Player::techManagerOf(player) != nullptr;
	if (purchased)
		RA3Player::techManagerOf(player)->purchaseTech(tech);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (multi-game 1.3.4): a Command & Conquer 3 squad's member is selected as its squad, each squad once (an order to a
/// member alone would take it out of its squad's formation). The interface sends the squads; this is for whatever else names
/// a member (a script, a scenario's messages)
Object *RA3GameLogic::selectedFor( Object *obj, std::vector<ObjectID> &taken ) const
{
	if (Object *squad = RA3HordeMemberUpdate::squadOf( obj ))
		obj = squad;
	if (RA3HordeContain::of( obj ) == nullptr)
		return obj;
	if (std::find( taken.begin(), taken.end(), obj->getID() ) != taken.end())
		return nullptr;
	taken.push_back( obj->getID() );
	return obj;
}
