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

// RA3MeleeTouch.cpp -- see RA3MeleeTouch.h.
//
// Not here: a wall it reaches from beside (68FBC0's last part)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3MeleeTouch.h"

#include <algorithm>
#include <vector>

#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3CrushRules.h"
#include "GameLogic/RA3Invisibility.h"
#include "GameLogic/RA3Mover.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3PathGrid.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/RA3StateMachine.h"
#include "GameLogic/RA3TargetRecord.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/RA3Orders.h"

namespace
{
const Int MOST_NEIGHBOURS = 16;

std::vector<ObjectID> s_moved;
std::vector<ObjectID> s_engaging;	///< (+1242) those whose engagement is under way
Bool s_neighbourLooks = FALSE;

Bool on()
{
	return RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_MELEE_TOUCH_OLD") );
}

Bool isNamed( const Object *obj, const char *kind )
{
	return RA3GameObjectTemplate::isNamedKindOf( obj->getTemplate(), kind );
}

Bool isStunned( const Object *obj )
{
	const RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of( obj );
	return physics != nullptr && physics->getIsStunned();
}

/// the cells it stands on, as its claim of them has it: [x0, x1) by [y0, y1)
struct Footprint
{
	Int x0, y0, x1, y1, layer;
	Int below;		///< (85FD30) at the end of its bridge the ground, whose cells count as well; else its own layer again

	explicit Footprint( const RA3PathClaim &claim, const Object *obj = nullptr ) :
		x0( claim.x - claim.n / 2 ), y0( claim.y - claim.n / 2 ), x1( x0 + claim.n ), y1( y0 + claim.n ), layer( claim.layer ), below( claim.layer )
	{
		if (obj != nullptr && layer != 1 && layer < 17 && RA3Pathfinder::get()->ra3BridgeGate( obj, layer, TRUE ))
			below = 1;
	}
	Bool has( Int x, Int y ) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
};

/// (68F830) none of its cells is off the map, a building's or closed to a human player, and on none stands another unit that has come to
/// stay. A HEAVY_MELEE_HITTER minds only the others of its kind
Bool standsFree( const Object *obj, const Footprint &on )
{
	const RA3PathGrid &grid = *RA3Pathfinder::get();
	const Player *player = obj->getControllingPlayer();
	const Bool human = player != nullptr && player->getPlayerType() == PLAYER_HUMAN, heavy = isNamed( obj, "HEAVY_MELEE_HITTER" );
	for (Int x = on.x0; x < on.x1; ++x)
	{
		for (Int y = on.y0; y < on.y1; ++y)
		{
			const RA3PathGrid::RA3Cell *cell = grid.ra3CellL( on.layer, x, y );
			if (cell == nullptr || cell->type == RA3PathGrid::RA3_TYPE_NO_BRIDGE || cell->type == RA3PathGrid::RA3_TYPE_OBSTACLE ||
					(human && ( cell->flags & RA3PathGrid::RA3_CELL_HUMAN_CLOSED ) != 0))
				return FALSE;
			for (const RA3PathGrid::Claim *here = grid.firstClaim( on.layer, x, y, RA3PathGrid::CLAIM_POS ); here != nullptr; here = here->next)
			{
				if (here->obj == obj || (heavy && !isNamed( here->obj, "HEAVY_MELEE_HITTER" )))
					continue;
				for (const RA3PathGrid::Claim *stays = grid.firstClaim( on.layer, x, y, RA3PathGrid::CLAIM_GOAL ); stays != nullptr; stays = stays->next)
					if (stays->obj == here->obj)
						return FALSE;
			}
		}
	}
	return TRUE;
}

/// each once, in the order the cells are gone through; FALSE: there are enough
Bool addNeighbour( std::vector<ObjectID> &all, ObjectID id, const Object *obj )
{
	if (id != INVALID_ID && id != obj->getID() && std::find( all.begin(), all.end(), id ) == all.end())
		all.push_back( id );
	return (Int)all.size() < MOST_NEIGHBOURS;
}

Bool addUnitsOf( std::vector<ObjectID> &all, const Object *obj, Int layer, Int x, Int y )
{
	for (const RA3PathGrid::Claim *c = RA3Pathfinder::get()->firstClaim( layer, x, y, RA3PathGrid::CLAIM_POS ); c != nullptr; c = c->next)
		if (!addNeighbour( all, c->obj->getID(), obj ))
			return FALSE;
	return TRUE;
}

/// (690000) the units on its own cells
void neighboursUnder( const Object *obj, const Footprint &on, std::vector<ObjectID> &all )
{
	for (Int x = on.x0; x < on.x1; ++x)
		for (Int y = on.y0; y < on.y1; ++y)
			if (!addUnitsOf( all, obj, on.layer, x, y ) || (on.below != on.layer && !addUnitsOf( all, obj, on.below, x, y )))
				return;
}

/// (6970B0) those on the cells round them, and the buildings where no unit is
void neighboursRound( const Object *obj, const Footprint &on, std::vector<ObjectID> &all )
{
	const RA3PathGrid &grid = *RA3Pathfinder::get();
	for (Int x = on.x0 - 1; x <= on.x1; ++x)
	{
		const Bool side = x == on.x0 - 1 || x == on.x1;
		for (Int y = on.y0 - 1; y <= on.y1; y += side ? 1 : on.y1 - on.y0 + 1)
		{
			for (Int layer = on.layer; ; layer = on.below)
			{
				const RA3PathGrid::RA3Cell *cell = grid.ra3CellL( layer, x, y );
				if (cell != nullptr)
				{
					if (!addUnitsOf( all, obj, layer, x, y ))
						return;
					if (cell->owner != INVALID_ID && grid.firstClaim( layer, x, y, RA3PathGrid::CLAIM_POS ) == nullptr && !addNeighbour( all, cell->owner, obj ))
						return;
				}
				if (layer == on.below)
					break;
			}
		}
	}
}

const Weapon *meleeWeaponOf( const Object *obj )
{
	const Weapon *weapon = obj->getCurrentWeapon();
	return weapon != nullptr && RA3WeaponTemplate::of( weapon->getTemplate() ).isRA3MeleeWeapon() ? weapon : nullptr;
}

/// (68FBC0) its MeleeWeapon reaches it, in cells: a building one of whose cells is in reach, a unit whose cells are. (The reach is asked with the
/// target for the owner: the original's own)
Bool reaches( const Object *obj, const Footprint &on, const Object *target )
{
	const Weapon *weapon = meleeWeaponOf( obj );
	if (weapon == nullptr)
		return FALSE;
	const Int cells = (Int)( RA3Weapon::orNone( weapon ).getReachOfOwner( target ) * 0.05f + 0.1f );
	if (target->isKindOf( KINDOF_STRUCTURE ))
	{
		const RA3PathGrid &grid = *RA3Pathfinder::get();
		for (Int x = on.x0 - cells - 1; x < on.x1 + cells + 1; ++x)
		{
			for (Int y = on.y0 - cells - 1; y < on.y1 + cells + 1; ++y)
			{
				if (on.has( x, y ))
					continue;
				const RA3PathGrid::RA3Cell *cell = grid.ra3CellL( on.layer, x, y ), *under = grid.ra3CellL( on.below, x, y );
				if ((cell != nullptr && cell->owner == target->getID()) || (under != nullptr && under->owner == target->getID()))
					return TRUE;
			}
		}
		return FALSE;
	}
	const RA3PathClaim *claim = RA3PathGrid::posClaimOf( target );
	if (claim == nullptr || !claim->isSet())
		return FALSE;
	const Footprint its( *claim );
	return on.x0 - cells <= its.x1 && its.x0 <= on.x1 + cells && on.y0 - cells <= its.y1 && its.y0 <= on.y1 + cells;
}

/// (vtable +524, 6D9520, E2) it attacks as it moves (RA3Push::attacksOnItsWay): one ordered to attack something is not turned from it by whom it touches.
/// CSE_RA3_MELEE_WAY_OLD=1: any attack
Bool isOnTheAttack( const Object *obj )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_MELEE_WAY_OLD");
	return old != nullptr && old[0] == '1' ? obj->getAI()->isAttacking() : RA3Push::attacksOnItsWay( obj );
}

/// (6D9520: 716660) whom it attacks
Object *attackedBy( Object *obj )
{
	const RA3AIUpdateInterface *ra3 = RA3AIUpdateInterface::of( obj );
	return ra3 != nullptr && isOnTheAttack( obj ) ? ra3->ra3ChosenTarget() : nullptr;
}

/// (79E2C0) an enemy it may take on; a building only when it attacks that one
Bool isPrey( const Object *obj, const Object *it, const Object *attacked )
{
	return it != nullptr && !it->isEffectivelyDead() && !isNamed( it, "HORDE" ) && !isStunned( it ) && obj->getRelationship( it ) == ENEMIES &&
		(it == attacked || (!it->isKindOf( KINDOF_STRUCTURE ) && !isNamed( it, "NOT_AUTOACQUIRABLE" )));
}

/// (7F9C70, 78D170) it goes away from obj, faster than a quarter of what it can
Bool goesAway( const Object *obj, const Object *it )
{
	const AIUpdateInterface *ai = it->getAI();
	const RA3AIUpdateInterface *ra3 = RA3AIUpdateInterface::fromAI( ai );
	const PhysicsBehavior *physics = it->getPhysics();
	if (ra3 == nullptr || ai->getCurLocomotor() == nullptr || it->isEffectivelyDead())
		return FALSE;
	const Coord3D *way = it->getUnitDirectionVector2D();
	Real ahead = way->x * ( it->getPosition()->x - obj->getPosition()->x ) + way->y * ( it->getPosition()->y - obj->getPosition()->y );
	if (physics != nullptr && physics->getForwardSpeed2D() < 0.0f)
		ahead = -ahead;
	if (ahead < 0.0f)
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_MELEE_WAY_OLD");
	Real top = RA3Push::speedNow( it );		// (78D170: 75C8C0 within +36, not what a crush has left it)
	if (old != nullptr && old[0] == '1')
	{
		const BodyModuleInterface *body = it->getBodyModule();
		top = ai->getCurLocomotorMaxSpeedForCondition( body != nullptr ? body->getDamageState() : BODY_PRISTINE );
		if (const RA3Mover *mover = const_cast<RA3AIUpdateInterface *>( ra3 )->getRA3Mover())
			top = mover->ra3SlowedTo( top );
	}
	return RA3Push::locomotorSpeed( it ) > top * 0.25f;
}

Bool isHidden( const Object *obj )
{
	return RA3InvisibilityManager::isInvisible( obj );
}

/// (79E0B0) obj's player knows that it is there. (Not here: a look whose draw has AffectedByStealth false, +318 bit 0, 53A570: the data's 470 are
/// civilian buildings and things, and none of them hides)
Bool isSeen( const Object *obj, const Object *it )
{
	const Player *player = obj->getControllingPlayer();
	return RA3WeaponStatuses::isOn( it, "INVISIBLE_DETECTED" ) || RA3WeaponStatuses::isOn( it, "INVISIBLE_DETECTED_BY_FRIEND" ) ||
		it->testStatus( OBJECT_STATUS_DETECTED ) ||
		(!isHidden( it ) && !it->testStatus( OBJECT_STATUS_STEALTHED ) && !RA3WeaponStatuses::isOn( it, "CAN_STEALTH_FROM_PRODUCER" )) ||
		(player != nullptr && RA3Player::of( player )->seesStealthed( it ));
}

/// (75CE20 with 2, 78E220) it would rather crush it: it may, it is fast enough, and it is on its way or could get there
Bool wouldCrush( Object *obj, Object *it )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_MELEE_WAY_OLD");
	if (!(old != nullptr && old[0] == '1'))
		return RA3Push::crushes( obj, it, FALSE ) && RA3Crush::fastEnough( obj );
	if (RA3WeaponStatuses::isOn( it, "ENCLOSED" ) || RA3WeaponStatuses::isOn( it, "INSIDE_GARRISON" ))
		return FALSE;
	if (!RA3Crush::mayCrush( obj, it, obj->canCrushOrSquish( it ) ) || !RA3Crush::fastEnough( obj ))
		return FALSE;
	return (RA3Push::stillMoving( obj, FALSE ) && obj->getAI()->getPath() != nullptr) ||
		RA3Pathfinder::get()->ra3QuickReach( "RA3MeleeTouch", obj, obj->getAI()->getPathfindLocoProps(), obj->getPosition(), it->getPosition() );
}

/// (79E0B0) whether it takes it on now
Bool wouldEngage( Object *obj, Object *it )
{
	AIUpdateInterface *ai = obj->getAI();
	const RA3AIUpdateInterface *ra3 = RA3AIUpdateInterface::fromAI( ai );
	if (ra3 == nullptr || std::find( s_engaging.begin(), s_engaging.end(), obj->getID() ) != s_engaging.end() || goesAway( obj, it ))
		return FALSE;
	const Object *attacked = attackedBy( obj );
	const RA3TargetRecord *record = ra3->ra3TargetRecord();
	if (attacked != nullptr && attacked != it && !( record != nullptr && record->current() == nullptr ))
		return FALSE;
	if (ai->isBusy() || meleeWeaponOf( obj ) == nullptr)
		return FALSE;
	if (wouldCrush( obj, it ))
		return FALSE;
	const Object *in = obj->getContainedBy();
	const ContainModuleInterface *contain = in != nullptr ? in->getContain() : nullptr;
	if (contain != nullptr && !contain->isPassengerAllowedToFire( obj->getID() ))
		return FALSE;
	if (!ai->isIdle() && !isOnTheAttack( obj ))
		return FALSE;
	if (RA3WeaponStatuses::isOn( obj, "UNCONTROLLABLY_SCARED" ) || RA3WeaponStatuses::isOn( obj, "IS_MELEE_ATTACKING" ))
		return FALSE;
	return isSeen( obj, it ) && !isHidden( obj ) && (!obj->testStatus( OBJECT_STATUS_STEALTHED ) || obj->testStatus( OBJECT_STATUS_DETECTED ));
}

/// (7217E0) it is the one it fights: the target of the attack it is at, or of one of its own
void giveTarget( Object *obj, Object *it )
{
	AIUpdateInterface *ai = obj->getAI();
	const StateID state = RA3States::fromGenerals( ai->getCurrentStateID() );
	const StateID ATTACK_MOVE_FOLLOW_PATH_AS_TEAM = 59;
	if (!isOnTheAttack( obj ) && state != RA3States::ATTACK_MOVE_TO && state != ATTACK_MOVE_FOLLOW_PATH_AS_TEAM)
	{
		{
			const RA3Orders::AsCommand asCommand;	// (7217E0 -> 787500)
			ai->aiAttackObject( it, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI );
		}
		return;
	}
	ai->setCurrentVictim( it );
	StateMachine *machine = ai->getRootStateMachine();
	const Bool locked = machine->isLocked();
	machine->unlock();
	machine->setGoalObject( it );
	if (locked)
		machine->lock( "RA3MeleeTouch" );
	ai->destroyPath();
}

/// (79E0B0) it stops where it is and fights it; and so does the other, if it can
void engage( Object *obj, Object *it )
{
	if (!wouldEngage( obj, it ))
		return;
	const ObjectID id = obj->getID();
	giveTarget( obj, it );
	RA3Pathfinder::get()->ra3ClaimOwnPlace( obj );
	obj->getAI()->setLocomotorGoalNone();
	s_engaging.push_back( id );
	if (it->getRelationship( obj ) == ENEMIES && !it->isKindOf( KINDOF_MINE ))
		engage( it, obj );
	s_engaging.pop_back();
}

/// (79E5C0) whom it touches; again: one that it was itself that touched it asks the same, but not in the middle of a fight of its own
void look( Object *obj, Bool again )
{
	const AIUpdateInterface *ai = obj->getAI();
	const RA3PathClaim *claim = RA3PathGrid::posClaimOf( obj );
	if ((ai != nullptr && ai->isBusy()) || obj->isEffectivelyDead() || (again && RA3WeaponStatuses::isOn( obj, "IS_MELEE_ATTACKING" )) || isStunned( obj ) ||
			claim == nullptr || !claim->isSet())
		return;
	const Footprint on( *claim, obj );
	if (!standsFree( obj, on ))
		return;

	// (79E2C0) the one it attacks if it is among them, else the last
	Object *attacked = attackedBy( obj ), *best = nullptr;
	std::vector<ObjectID> all;
	neighboursUnder( obj, on, all );
	for (ObjectID id : all)
	{
		Object *it = TheGameLogic->findObjectByID( id );
		if (isPrey( obj, it, attacked ) && (best == nullptr || best != attacked))
			best = it;
	}
	all.clear();
	neighboursRound( obj, on, all );
	for (ObjectID id : all)
	{
		Object *it = TheGameLogic->findObjectByID( id );
		if ((best != nullptr && best == attacked) || !isPrey( obj, it, attacked ) || !reaches( obj, on, it ))
			continue;
		best = it;
		if (!s_neighbourLooks)
		{
			s_neighbourLooks = TRUE;
			look( it, TRUE );
			s_neighbourLooks = FALSE;
		}
	}
	if (best != nullptr && reaches( obj, on, best ))
		engage( obj, best );
}
}	// namespace

//-------------------------------------------------------------------------------------------------
void RA3MeleeTouch::noteMoved( Object *obj )
{
	if (TheGameLogic->getFrame() > 3 && on() && std::find( s_moved.begin(), s_moved.end(), obj->getID() ) == s_moved.end())
		s_moved.push_back( obj->getID() );
}

void RA3MeleeTouch::forget()
{
	s_moved.clear();
}

void RA3MeleeTouch::lookAll()
{
	// (what is noted meanwhile comes to its end, as the original's list is gone through)
	for (size_t i = 0; i < s_moved.size(); ++i)
		if (Object *obj = TheGameLogic->findObjectByID( s_moved[i] ))
			look( obj, FALSE );
	s_moved.clear();
}
