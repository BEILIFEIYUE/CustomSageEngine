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

// RA3TargetRecord.cpp -- see RA3TargetRecord.h. Every function is 1.12's at the address beside it (E1 unless noted).
// Not here: what is a HORDE's (KindOf 106: no object of Red Alert 3's is one: its member to hit, +44, 8298A0; 837E90's and 8318D0's steps for it);
// a chooser of the kind 1 (831970: none is made so); the damage on its way to the target
// (its body's +52, 765360: RA3ActiveBody::ra3IsAsGoodAsDead); a leeched target's stand-in (status 183, no object's in the data)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "Common/LogicSwitch.h"
#include "Common/ModelState.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/SageGame.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3StancesBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectIter.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/RA3GameLogic.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3TargetRecord.h"
#include "GameLogic/RA3TurretAI.h"
#include "GameLogic/RA3Visibility.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/RA3ActiveBody.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "WWMath/DetMath.h"

namespace RA3AI		// RA3FsmTable.cpp
{
Bool weaponsReachNow( const Object *obj, const Object *target );
Bool weaponReachesNow( const Object *obj, const Weapon *weapon, const Object *target );
}
namespace RA3LosShot { Bool sees( const Object *obj, const Object *target ); }	// 719630: RA3FsmTable.cpp

namespace
{

const Real FRAME = 1.0f / 15.0f;		// (CDBC94) the original's frame, in seconds
const Int KEPT_FRAMES = 12;				// (CB1A48, CB19AC: 80E310) an answer about a target is asked anew after 0.8 seconds

/// our frames in one of the original's
UnsignedInt framesInOne()
{
	return LOGICFRAMES_PER_SECOND > 15 ? (UnsignedInt)( LOGICFRAMES_PER_SECOND / 15 ) : 1u;
}

Object *find( ObjectID id )
{
	return id != INVALID_ID ? TheGameLogic->findObjectByID( id ) : nullptr;
}

Bool has( const Object *obj, const char *status )
{
	return RA3WeaponStatuses::isOn( obj, status );
}

Bool looks( const Object *obj, ModelConditionFlagType condition )
{
	return obj->getDrawable() != nullptr && obj->getDrawable()->getModelConditionFlags().test( condition );
}

Bool isOld( const char *value )
{
	return value != nullptr && value[0] == '1';
}

/// (its +896, a StancesBehavior; its +56) -1: it has none. GGC_RA3_NO_STANCE_OLD=1: one without that module is on GUARD
Int stanceOf( const Object *obj )
{
	if (RA3StancesBehavior::of( obj ) == nullptr && !isOld( GGC_LOGIC_ENV("GGC_RA3_NO_STANCE_OLD") ))
		return -1;
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	return ai != nullptr && ai->ra3StancesApply() ? ai->getRA3Stance() : -1;
}

/// (6FB720) the weapon in use, and whether it goes after its target (template +304)
Bool chases( const Object *obj )
{
	const Weapon *weapon = obj->getCurrentWeapon();
	return weapon != nullptr && RA3WeaponTemplate::of( weapon->getTemplate() ).isRA3ChaseWeapon();
}

/// 6FB7D0: status 142, or a root state that attacks by force
Bool attacksByForce( const Object *obj )
{
	return has( obj, "FORCE_ATTACKING" ) || ( obj->getAI() != nullptr && obj->getAI()->getAIStateType() == AI_FORCE_ATTACK_OBJECT );
}

/// 6FDA80: hiding is nothing to it: status 156 or 29, the KindOf 227, or a 275 while it is ATTACHED (model condition 261)
Bool seesHidden( const Object *obj )
{
	static const Int attached = ModelConditionFlags::getSingleBitFromName( "ATTACHED" );
	return has( obj, "CAN_ATTACK_WHILE_STEALTHED" ) || has( obj, "IGNORING_STEALTH" ) ||
		RA3GameObjectTemplate::isNamedKindOf( obj->getTemplate(), "CAN_ATTACK_STEALTHED" ) ||
		( attached >= 0 && looks( obj, (ModelConditionFlagType)attached ) && RA3GameObjectTemplate::isNamedKindOf( obj->getTemplate(), "ATTACH_ATTACK" ) );
}

/// 7454F0: neither it nor the outermost thing it is in is IMMOBILE; and a man's unit on HOLD_POSITION or HOLD_FIRE, or without a stance, does
/// not go by itself, but for a melee or a chasing weapon. (AI+1090, one an assault transport sends: Red Alert 3 has none)
Bool mayGo( const Object *obj )
{
	if (obj->isKindOf( KINDOF_IMMOBILE ))
		return FALSE;
	const Object *outer = obj;
	while (outer->getContainedBy() != nullptr)
		outer = outer->getContainedBy();
	if (outer->isKindOf( KINDOF_IMMOBILE ))
		return FALSE;
	const Weapon *first = obj->getWeaponInWeaponSlot( PRIMARY_WEAPON );
	if (first != nullptr)
	{
		const RA3WeaponTemplate &t = RA3WeaponTemplate::of( first->getTemplate() );
		if (t.isRA3MeleeWeapon() || t.isRA3ChaseWeapon())
			return TRUE;
	}
	const Player *player = obj->getControllingPlayer();
	const Int stance = stanceOf( obj );
	const Bool stays = stance < 0 || stance >= RA3AIUpdateInterface::RA3_STANCE_HOLD_POSITION;
	return player == nullptr || player->getPlayerType() != PLAYER_HUMAN || !stays || obj->getAI() == nullptr ||
		obj->getAI()->getLastCommandSource() != CMD_FROM_AI;
}

/// 6DEBF0 -> 813A40 with the record's +28: a unit's asks all its slots (-1), a turret's its own alone (8261F0). GGC_RA3_TURRET_OWN_SLOT_OLD=1: all
Bool reachesNow( const Object *obj, const RA3TurretAI *turret, const Object *target )
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TURRET_OWN_SLOT_OLD");
	if (turret == nullptr || ( old != nullptr && old[0] == '1' ))
		return RA3AI::weaponsReachNow( obj, target );
	return RA3AI::weaponReachesNow( obj, turret->ra3OwnWeapon( target ), target );
}

/// 7AF7B0 over 7AE610: it may, from where it is, or after a move it may make
Bool mayAttack( const Object *obj, const Object *target, CommandSourceType source, Bool byForce, Bool follows )
{
	const CanAttackResult result = obj->getAbleToAttackSpecificObject( byForce ? ATTACK_NEW_TARGET_FORCED : ATTACK_NEW_TARGET, target, source );
	return result == ATTACKRESULT_POSSIBLE || ( result == ATTACKRESULT_POSSIBLE_AFTER_MOVING && follows && mayGo( obj ) );
}

/// 6FE3F0: by its middle, on the ground
Bool isIn( const PolygonTrigger *area, const Object *obj )
{
	ICoord3D at;
	at.x = (Int)obj->getPosition()->x;
	at.y = (Int)obj->getPosition()->y;
	at.z = 0;
	return const_cast<PolygonTrigger *>( area )->pointInTrigger( at );
}

/// 6FC780: whom that one fights
Object *fights( const Object *obj )
{
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	return ai != nullptr ? ai->getCurrentVictim() : nullptr;
}

/// (7FE750 -> 6DE920) its player is an enemy of the player (839170 with 4: by the teams he was given), not only its team made one by a script. (Of the
/// player's own and his allies' too who have a dissident, +4700: nothing makes one.) GGC_RA3_PICK_PLAYER_OLD=1: not asked.
/// (CE89C8, which 84A940 fills, E1: once a script has set how the player stands to any team, any of the other's teams that is an enemy makes him one: the
/// tutorial's Migs.) GGC_RA3_PICK_TEAMS_OLD=1: always the one team
Bool isAnEnemyPlayers( const Player *player, const Object *other )
{
	if (isOld( GGC_LOGIC_ENV("GGC_RA3_PICK_PLAYER_OLD") ))
		return TRUE;
	Player *theirs = other->getControllingPlayer();
	if (theirs == nullptr)
		return FALSE;
	const RA3Player *own = Sage::isRedAlert3Family() && !isOld( GGC_LOGIC_ENV("GGC_RA3_PICK_TEAMS_OLD") ) ? RA3Player::of( player ) : nullptr;
	return own != nullptr ? own->standsTo( theirs, ENEMIES ) : player->getRelationship( RA3Player::givenTeam( theirs ) ) == ENEMIES;
}

/// the comparers of a TargetingCompareList: 1: a is first, 2: b, 0: alike
Int ofTwo( Int a, Int b )
{
	return a < b ? 1 : b < a ? 2 : 0;
}

/// (TargetingDistanceCompare, 7FE270, E1) by the way in steps of its Tolerance, squared; with a chasing weapon in hand (armed: the comparers are told
/// of the weapon) a height counts five times. GGC_RA3_CHASE_HEIGHT_OLD=1: once
Int byDistance( const Object *me, const Object *a, const Object *b, Real tolerance, Bool armed )
{
	if (tolerance <= 0.001f)
		tolerance = 30.0f;
	const Real step = 1.0f / ( tolerance * tolerance );
	const char *old = GGC_LOGIC_ENV("GGC_RA3_CHASE_HEIGHT_OLD");
	const Real high = armed && !Sage::tiberiumGame() && chases( me ) && !( old != nullptr && old[0] == '1' ) ? 5.0f : 1.0f;
	const auto way = [me, step, high]( const Object *to )
	{
		const Real dx = me->getPosition()->x - to->getPosition()->x, dy = me->getPosition()->y - to->getPosition()->y;
		const Real dz = ( me->getPosition()->z - to->getPosition()->z ) * high;
		return (Int)( ( dx * dx + dy * dy + dz * dz ) * step );
	};
	return ofTwo( way( a ), way( b ) );
}

/// (TargetingCombatChainCompare, 7F2A80, E1) what its kind of weapon is best against, then second best
Int byCombatChain( const Object *me, const Object *a, const Object *b )
{
	static const struct { Int weapon, best, second; } CHAIN[] =
	{
		{ 0, 1, 3 },	// a gun: infantry, aircraft
		{ 1, 0, 1 },	// blast: structures, infantry
		{ 2, 2, 0 },	// a cannon: vehicles, structures
		{ 3, 3, 2 },	// a missile: aircraft, vehicles
		{ 5, 1, 2 },	// radiation (Uprising): infantry, vehicles
	};
	const Int mine = RA3GameObjectTemplate::of( me->getTemplate() ).getWeaponCategory();
	for (const auto &link : CHAIN)
		if (link.weapon == mine)
		{
			const auto rank = [&link]( const Object *o )
			{
				const Int kind = RA3GameObjectTemplate::of( o->getTemplate() ).getUnitCategory();
				return kind == link.best ? 0 : kind == link.second ? 1 : 2;
			};
			return ofTwo( rank( a ), rank( b ) );
		}
	return 0;
}

//-------------------------------------------------------------------------------------------------
/// the original's sort (831B50, 829C10, 7FEB20, 7FE8D0): what comes before what is not always transitive (the steps of the way), so its very
/// steps are kept: quicksort down to 28, then insertion
class Sorter
{
public:
	typedef Object *Item;
	template<class Before> static void sort( Item *first, Item *last, const Before &before )
	{
		const ptrdiff_t count = last - first;
		if (count == 0)
			return;
		Int depth = 0;
		for (ptrdiff_t n = count; n != 0; n >>= 1)
			++depth;
		split( first, last, 2 * depth - 2, before );
		insertion( first, count <= SMALL ? last : first + SMALL, before );
		for (Item *at = first + SMALL; count > SMALL && at != last; ++at)
			settle( first, at, before );
	}
private:
	enum { SMALL = 28 };
	template<class Before> static void settle( Item *first, Item *at, const Before &before )
	{
		const Item item = *at;
		for (; at != first && before( item, *( at - 1 ) ); --at)
			*at = *( at - 1 );
		*at = item;
	}
	template<class Before> static void insertion( Item *first, Item *last, const Before &before )
	{
		for (Item *at = first + 1; at < last; ++at)
			settle( first, at, before );
	}
	template<class Before> static Item median( Item a, Item b, Item c, const Before &before )
	{
		if (before( a, b ))
			return before( b, c ) ? b : before( a, c ) ? c : a;
		return before( a, c ) ? a : before( b, c ) ? c : b;
	}
	template<class Before> static void split( Item *first, Item *last, Int depth, const Before &before )
	{
		for (; last - first > SMALL && depth > 0; )
		{
			const Item middle = median( *first, first[( last - first ) / 2], *( last - 1 ), before );
			Item *low = first, *high = last;
			for (;; ++low)
			{
				while (before( *low, middle ))
					++low;
				--high;
				while (before( middle, *high ))
					--high;
				if (low >= high)
					break;
				std::swap( *low, *high );
			}
			split( low, last, --depth, before );
			last = low;
		}
		if (depth == 0)
			std::partial_sort( first, last, last, before );
	}
};

}

//-------------------------------------------------------------------------------------------------
Bool RA3TargetRecord::on()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_CHOOSER_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !( old != nullptr && old[0] == '1' );
}

Bool RA3TargetRecord::mayAttackByItself( const Object *obj, const Object *target )
{
	return mayAttack( obj, target, CMD_FROM_AI, FALSE, TRUE );
}

Bool RA3TargetRecord::isEnemyPlayers( const Player *player, const Object *other )
{
	return isAnEnemyPlayers( player, other );
}

Bool RA3TargetRecord::pickStays()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PICK_STAYS_OLD");
	return on() && !( old != nullptr && old[0] == '1' );
}

Bool RA3TargetRecord::passengersKeepPlace()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PASSENGER_POINT_OLD");
	return on() && !( old != nullptr && old[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
/** 80E310, 81C600. Its first look: after StartupDelay, else at once but for a part of IdleScanDelay by its owner's number. +32 is the most of
	its ObjectVisionRanges, at least 1. On HOLD_FIRE it looks only while it attack-moves */
RA3TargetRecord::RA3TargetRecord( const Object *owner, const RA3TargetChooserData &data, const RA3TurretAI *turret, RA3TargetRecord *above )
	: m_owner( owner->getID() ), m_data( data ), m_turret( turret ), m_above( above ), m_ranAt( TheGameLogic->getFrame() )
{
	// (7B71A0) its first run is the frame after its AI is made
	if (const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( owner ))
		m_ranAt = std::min( m_ranAt, ai->ra3FirstUpdateFrame() - 1 );
	m_place.zero();
	for (Int i = 0; i < USES; ++i)
	{
		m_askedOf[i] = m_viewOf[i] = INVALID_ID;
		m_askedAt[i] = m_viewAt[i] = 0;
		m_may[i] = m_sees[i] = FALSE;
	}
	const Int frames = (Int)( 15.0f * m_data.idleScanDelay );
	if (m_data.startupDelay > 0.0f)
		m_sinceLook = -m_data.startupDelay;
	else if (frames != 0)
		m_sinceLook = (Real)( (UnsignedInt)m_owner % (UnsignedInt)frames ) * FRAME;
	for (const RA3TargetChooserData::VisionRange &range : m_data.visionRanges)
		m_times = std::max( m_times, range.times );
	if (stanceOf( owner ) == RA3AIUpdateInterface::RA3_STANCE_HOLD_FIRE)
		open( FALSE, TRUE );
}

//-------------------------------------------------------------------------------------------------
/** 837E90: dead, asleep, or not able to attack (746380): it lets go of what it picked. Else what its unit was given comes first (takeGiven); the
	one given stays while it is still good, else it is let go and the one picked is looked at; then, while it may look, either a look, when it is
	due, or a frame more on its clock. What it picked goes when it may not. (The original runs each frame; ours for the frames it slept) */
void RA3TargetRecord::run()
{
	const UnsignedInt one = framesInOne();
	UnsignedInt frames = ( TheGameLogic->getFrame() - m_ranAt ) / one;
	const Object *me = find( m_owner );
	if (frames == 0 || me == nullptr)
		return;
	m_ranAt += frames * one;
	if (m_counts)
		count( frames - 1 );	// (ours: those it slept)
	m_counts = FALSE;
	if (me->isEffectivelyDead() || me->getAI() == nullptr || RA3AIUpdateInterface::fromAI( me->getAI() )->isAsleep() ||
		!me->isAbleToAttack())
	{
		m_picked = INVALID_ID;
		return;
	}

	m_ownInstead = takeGiven();
	const Object *order = given( !m_ownInstead ), *own = picked();
	if (order == nullptr && own == nullptr)
	{
		if (m_kind == AT_OBJECT)
		{
			m_kind = NOTHING;
			m_given = m_lastGiven = INVALID_ID;
		}
	}
	else if (!stillGood( order, FOR_GIVEN, TRUE, FALSE ))
	{
		// (8317C0, then 831810) NON_AUTOACQUIRABLE (176): not what it picked itself
		m_given = INVALID_ID;
		if (m_kind == AT_OBJECT)
			m_kind = NOTHING;
		if (!stillGood( own, FOR_PICKED, chases( me ), FALSE ) || has( own, "NON_AUTOACQUIRABLE" ))
			m_picked = INVALID_ID;
	}

	if (!mayLook())
	{
		m_picked = INVALID_ID;
		return;
	}
	m_counts = TRUE;
	if (lookIsDue())
	{
		lookForOne();
		m_sinceLook = 0.0f;
	}
	else
		count( 1 );
}

void RA3TargetRecord::count( UnsignedInt frames )
{
	for (; frames != 0; --frames)
		m_sinceLook += FRAME;
}

void RA3TargetRecord::edge()
{
	// (4F81F0) this frame too once the AIs have had their step
	const UnsignedInt one = framesInOne(), now = TheGameLogic->getFrame();
	const UnsignedInt till = RA3GameLogic::get() != nullptr && RA3GameLogic::get()->phaseNow() > 0 ? now + one : now;
	if (till > m_ranAt + one)
	{
		const UnsignedInt frames = ( till - m_ranAt ) / one - 1;
		m_ranAt += frames * one;
		if (m_counts)
			count( frames );
	}
	const Object *me = find( m_owner );
	m_counts = me == nullptr || me->getAI() == nullptr || mayLook();	// (none: it is being made)
}

//-------------------------------------------------------------------------------------------------
/// (ours) the original asks each frame. With a target, or while something keeps it from looking: each frame; else when its look is due
UnsignedInt RA3TargetRecord::nextRun() const
{
	const UnsignedInt one = framesInOne();
	if (m_given != INVALID_ID || m_picked != INVALID_ID || m_kind != NOTHING || ( m_above != nullptr && m_above->m_kind != NOTHING ))
		return one;
	if (!m_data.picksDynamic && ( m_data.dynamicWhen & ( RA3TargetChooserData::WHEN_ATTACK_MOVING | RA3TargetChooserData::WHEN_AGGRESSIVE ) ) == 0)
		return (UnsignedInt)UPDATE_SLEEP_FOREVER;
	if (!mayLook())
		return one;
	UnsignedInt left = 1;	// (it looks before it counts)
	for (Real since = m_sinceLook; since < m_data.idleScanDelay; since += FRAME)
		++left;
	return left * one;
}

//-------------------------------------------------------------------------------------------------
/// 831880
void RA3TargetRecord::give( const Object *target )
{
	if (target == nullptr)
	{
		giveNone();
		return;
	}
	if (target->getID() == m_given)
		return;
	m_kind = AT_OBJECT;
	m_given = m_lastGiven = target->getID();
	m_picked = INVALID_ID;
	m_askedOf[FOR_GIVEN] = INVALID_ID;	// (+56)
}

void RA3TargetRecord::giveNone()
{
	m_kind = NOTHING;
	m_given = INVALID_ID;
}

void RA3TargetRecord::givePlace( const Coord3D &place )
{
	m_kind = AT_PLACE;
	m_place = place;
}

/// 835720
void RA3TargetRecord::drop()
{
	giveNone();
	m_picked = INVALID_ID;
}

/// 836840
void RA3TargetRecord::open( Bool always, Bool attackMoving )
{
	m_open = always;
	m_openAttackMoving = attackMoving;
	if (!always)
		drop();
}

//-------------------------------------------------------------------------------------------------
/// 8266D0: what it was given; asked with fromAbove, one without its own its unit's
Object *RA3TargetRecord::given( Bool fromAbove ) const
{
	if (fromAbove && m_given == INVALID_ID && m_above != nullptr)
		if (Object *theirs = m_above->given( TRUE ))
			return theirs;
	return find( m_given );
}

Object *RA3TargetRecord::picked() const
{
	return find( m_picked );
}

/// 829640 (829810 adds a HORDE's member). 81FA70: the unit's kind of target counts before its own; only at an object the one given
Object *RA3TargetRecord::current() const
{
	const Object *me = find( m_owner );
	if (me == nullptr || me->isEffectivelyDead())
		return nullptr;
	Object *target = nullptr;
	if (!m_ownInstead && ( m_above != nullptr && m_above->m_kind != NOTHING ? m_above->m_kind : m_kind ) == AT_OBJECT)
		target = given( TRUE );
	if (target == nullptr)
		target = picked();
	return target != nullptr && acceptable( target ) ? target : nullptr;
}

/// 712DF0
Bool RA3TargetRecord::aim( Object *&target, Coord3D &point ) const
{
	target = atPlace() ? nullptr : current();
	if (target == nullptr && !atPlace())
		return FALSE;
	point = target != nullptr ? *target->getPosition() : m_place;
	return TRUE;
}

Bool RA3TargetRecord::byForce() const
{
	const Object *me = find( m_owner );
	return me != nullptr && attacksByForce( me );
}

Bool RA3TargetRecord::keeps( const Object *target )
{
	return stillGood( target, FOR_GIVEN, TRUE, FALSE );
}

Bool RA3TargetRecord::sees( const Object *target )
{
	return stillGood( target, FOR_GIVEN, FALSE, FALSE );
}

//-------------------------------------------------------------------------------------------------
/** 835610, a turret's: each frame it takes over what its unit was given, or none, or the place. With CanAcquireDynamicIfAssignedOutOfRange a
	target out of its reach is not taken, and it goes by its own meanwhile (TRUE). 80E2B0: a place only in its arc, and not while one of its
	InvalidIdleScanObjectStatus is on (its settings' +20, as 7FF2F0) */
Bool RA3TargetRecord::takeGiven()
{
	if (m_above == nullptr)
		return FALSE;
	const Object *theirs = m_above->given( TRUE );
	const Bool instead = theirs != nullptr && m_data.ownWhenOutOfReach && !inReach( theirs );
	give( instead ? nullptr : theirs );
	if (m_above->m_kind == AT_PLACE &&
		m_turret != nullptr && !m_turret->isRA3IdleScanBlocked() &&
		m_turret->isRA3InArc( ThePartitionManager->getRelativeAngle2D( find( m_owner ), &m_above->m_place ) ))
		givePlace( m_above->m_place );
	return instead;
}

//-------------------------------------------------------------------------------------------------
/** 7FE650: not UNATTACKABLE (63), INSIDE_GARRISON (61) but for the one it was told to attach to (6DE1B0), dead or gone; not hidden, unless hiding is nothing to it (6FDA80) or it attacks its own
	side's by force; in front of it with CanOnlyAttackTargetsInFront */
Bool RA3TargetRecord::acceptable( const Object *target ) const
{
	const Object *me = find( m_owner );
	if (has( target, "UNATTACKABLE" ) || ( has( target, "INSIDE_GARRISON" ) && !RA3AttachUpdate::ra3ToldToTake( me, target ) ) ||
		target->isEffectivelyDead() || target->isDestroyed())
		return FALSE;
	if (me == nullptr)
		return TRUE;
	if (me->getAI() != nullptr && RA3Visibility::hiddenFrom( target, nullptr ) && !seesHidden( me ) &&
		!( attacksByForce( me ) && target->getControllingPlayer() == me->getControllingPlayer() ))
		return FALSE;
	if (m_data.onlyInFront)
	{
		const Coord3D *face = me->getUnitDirectionVector2D();
		const Real dx = me->getPosition()->x - target->getPosition()->x, dy = me->getPosition()->y - target->getPosition()->y;
		if (face->x * dx + face->y * dy >= 0.0f)
			return FALSE;
	}
	// (7FE70D, its last question, asked with a weapon in use (6FB720, -1): the target's body (+828), vt+52, 765360 (this unit's id, that weapon's
	// template): enough damage on its way to be its end, then not. VirtualDamage: 1 SOLO, 2 SHARE)
	const Weapon *weapon = me->getCurrentWeapon();
	const Int counts = weapon != nullptr ? RA3WeaponTemplate::of( weapon->getTemplate() ).getRA3VirtualDamage() : 0;
	RA3ActiveBody *body = counts != 0 ? RA3ActiveBody::ra3Of( target ) : nullptr;
	return body == nullptr || !body->ra3IsAsGoodAsDead( me->getID(), counts == 2 );
}

Object *RA3TargetRecord::firstOf( std::vector<Object *> &among ) const
{
	if (isOld( GGC_LOGIC_ENV("GGC_RA3_SQUAD_PICK_OLD") ))
		sort( among, m_data.compareList, TRUE );
	else
		sort( among, "DISTANCE", FALSE );
	for (Object *one : among)
		if (one != nullptr && acceptable( one ))
			return one;
	return nullptr;
}

/// 826260: may it (or its unit for it) go nearer: a unit's always; a turret's only for what it was not given, when its unit does not look itself
Bool RA3TargetRecord::mayFollow() const
{
	return m_above == nullptr || ( m_given == INVALID_ID && !m_above->maySelf() );
}

//-------------------------------------------------------------------------------------------------
/** 826310: whether that one still is a target: acceptable; it may be attacked (asked anew for another, or after 0.8 seconds); the one picked near
	enough (80E6A0: in a weapon's reach, or in its vision when it looksWide, twice that with a chasing weapon); then it is seen (719630, kept as
	long), but not asked with notByView of one that may follow. viewAnew: the view not from what is kept */
Bool RA3TargetRecord::stillGood( const Object *target, Use use, Bool notByView, Bool viewAnew )
{
	if (target == nullptr || !acceptable( target ))
		return FALSE;
	const Object *me = find( m_owner );
	if (me == nullptr)
		return TRUE;
	const UnsignedInt now = TheGameLogic->getFrame(), kept = KEPT_FRAMES * framesInOne();
	const Bool follows = mayFollow();
	if (target->getID() != m_askedOf[use] || now >= m_askedAt[use] + kept)
	{
		m_askedOf[use] = target->getID();
		m_askedAt[use] = now;
		m_may[use] = mayAttack( me, target, me->getAI()->getLastCommandSource(), attacksByForce( me ), follows );
	}
	if (!m_may[use])
		return FALSE;

	if (use == FOR_PICKED)
	{
		if (!looksWide())
		{
			if (!reachesNow( me, m_turret, target ))		// (813A40)
				return FALSE;
		}
		else if (!within( target, vision() * m_times * ( chases( me ) ? 2.0f : 1.0f ) ))
			return FALSE;
	}

	if (notByView && follows)
		return TRUE;
	if (target->getID() != m_viewOf[use] || viewAnew || now >= m_viewAt[use] + kept)
	{
		m_viewOf[use] = target->getID();
		m_viewAt[use] = now;
		m_sees[use] = RA3LosShot::sees( me, target );
	}
	return m_sees[use];
}

//-------------------------------------------------------------------------------------------------
/// 8265B0: its own, else its unit's. GGC_RA3_AREA_LOOK_OLD=1: none, it looks where it stands
const PolygonTrigger *RA3TargetRecord::area() const
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AREA_LOOK_OLD");
	if (old != nullptr && old[0] == '1')
		return nullptr;
	return m_area != nullptr || m_above == nullptr ? m_area : m_above->area();
}

/// 6FCA80
Real RA3TargetRecord::vision() const
{
	return find( m_owner )->getVisionRange();
}

/// 719040: that far beyond both circles, on the ground. (Its view angle, below 360 degrees: no unit's in the data)
Bool RA3TargetRecord::within( const Object *target, Real distance ) const
{
	const Object *me = find( m_owner );
	const Real reach = target->getGeometryInfo().getBoundingCircleRadius() + me->getGeometryInfo().getBoundingCircleRadius() + distance;
	const Real dx = me->getPosition()->x - target->getPosition()->x, dy = me->getPosition()->y - target->getPosition()->y;
	return dx * dx + dy * dy <= reach * reach;
}

/// 7F2940
Bool RA3TargetRecord::inArc( const Object *target ) const
{
	return m_turret == nullptr || m_turret->isRA3InArc( ThePartitionManager->getRelativeAngle2D( find( m_owner ), target->getPosition() ) );
}

/// 7F2B40, a turret's 7FE210
Bool RA3TargetRecord::inReach( const Object *target ) const
{
	return within( target, vision() * m_times ) && inArc( target );
}

//-------------------------------------------------------------------------------------------------
/// 7FE5D0: it looks as far as it sees, not only as its weapons reach: with CheckVisionRange; or on GUARD or AGGRESSIVE, but not while its root is
/// at 33 (attack-move), nor at 1 (move) without a target it was given, nor INSIDE_GARRISON (61)
Bool RA3TargetRecord::looksWide() const
{
	if (m_data.checksVision)
		return TRUE;
	const Object *me = find( m_owner );
	const AIStateType state = me->getAI()->getAIStateType();
	if (state == AI_ATTACK_MOVE_TO || ( state == AI_MOVE_TO && m_given == INVALID_ID ) || has( me, "INSIDE_GARRISON" ))
		return FALSE;
	const Int stance = stanceOf( me );
	return stance == RA3AIUpdateInterface::RA3_STANCE_GUARD || stance == RA3AIUpdateInterface::RA3_STANCE_AGGRESSIVE;
}

/// 7FE4C0: CanPickDynamicTargetType's ATTACK_MOVE while it attack-moves, AGGRESSIVE_STANCE on that stance, else CanPickDynamicTargets
Bool RA3TargetRecord::maySelf() const
{
	const Object *me = find( m_owner );
	if (( m_data.dynamicWhen & RA3TargetChooserData::WHEN_ATTACK_MOVING ) != 0 && looks( me, MODELCONDITION_ATTACK_MOVING ))
		return TRUE;
	if (( m_data.dynamicWhen & RA3TargetChooserData::WHEN_AGGRESSIVE ) != 0 && stanceOf( me ) == RA3AIUpdateInterface::RA3_STANCE_AGGRESSIVE)
		return TRUE;
	return m_data.picksDynamic;
}

/** 7FE520: open, or a dissident (model condition 362), or open for an attack move that it makes. One that mends its friends (status 196, 7FE450):
	when it is idle or the one it mends is whole. Any other: nothing given, maySelf, no ability under way (73) unless it is active in one, not
	NO_ATTACK (5), not NO_AUTO_ACQUIRE (25) unless it holds one, not hiding itself */
Bool RA3TargetRecord::mayLook() const
{
	const Object *me = find( m_owner );
	static const Int dissident = ModelConditionFlags::getSingleBitFromName( "EMOTION_DISSIDENT" );
	if (!m_open && !( dissident >= 0 && looks( me, (ModelConditionFlagType)dissident ) ) &&
		!( m_openAttackMoving && looks( me, MODELCONDITION_ATTACK_MOVING ) ))
		return FALSE;
	if (has( me, "REPAIR_ALLIES_WHEN_IDLE" ))
	{
		const Object *mended = fights( me );
		const BodyModuleInterface *body = mended != nullptr ? mended->getBodyModule() : nullptr;
		if (me->getAI()->isIdle() || ( body != nullptr && body->getHealth() >= body->getMaxHealth() ))
			return TRUE;
	}
	return m_given == INVALID_ID && m_kind == NOTHING && maySelf() &&
		( m_data.activeInAbility || !has( me, "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING" ) ) &&
		!me->testStatus( OBJECT_STATUS_NO_ATTACK ) && ( m_picked != INVALID_ID || !has( me, "NO_AUTO_ACQUIRE" ) ) &&
		!me->isEffectivelyDead() && RA3Visibility::looksForTargets( me );
}

/// 8264F0: with a target it picked that is still acceptable, ReacquireDelay; else IdleScanDelay
Bool RA3TargetRecord::lookIsDue() const
{
	const Object *own = picked();
	return own != nullptr && acceptable( own ) ? m_sinceLook > m_data.reacquireDelay
		: own != nullptr || m_sinceLook >= m_data.idleScanDelay;
}

//-------------------------------------------------------------------------------------------------
/** 80E700, a unit's: one IN_SPIDER_HOLE (221) only on AGGRESSIVE; as far as the first ObjectVisionRange that takes it says, else as it sees.
	80E250, a turret's: the same of 221; in its arc, unless CanPickTargetsOutOfTurretAngle */
Bool RA3TargetRecord::isCandidate( const Object *target, Look look, Real vision ) const
{
	const Object *me = find( m_owner );
	if (has( target, "IN_SPIDER_HOLE" ))
	{
		const Int stance = stanceOf( me );
		if (stance >= 0 && stance != RA3AIUpdateInterface::RA3_STANCE_AGGRESSIVE)
			return FALSE;
	}
	if (m_turret != nullptr)
		return m_data.outOfTurretAngle || inArc( target );
	if (look == LOOK_IN_AREA)
		return TRUE;
	for (const RA3TargetChooserData::VisionRange &range : m_data.visionRanges)
		if (range.filter == nullptr || !range.filter->isSet() || range.filter->matches( target, me ))
			return within( target, range.times * vision );
	return within( target, vision );
}

//-------------------------------------------------------------------------------------------------
/** 836A80: the enemies about it that it may take, in its list's order. About its place, or, idle on GUARD at the root's state 16 and not ATTACHED
	(102), about the place it guards (7FE810); as far as the circle of each from its vision times +32. In each: what is NOT_AUTOACQUIRABLE unless
	allowed (717540); on the same side of the map's edge; not INSIDE_GARRISON (61) nor NON_AUTOACQUIRABLE (176); not in the shroud; not hidden,
	unless that is nothing to it; an enemy (7FE750's players and 6FE160); what it may attack; seen (719630). LOOK_IN_REACH: in a weapon's reach,
	unless its longest one is no more than that vision. LOOK_IN_AREA: about the area's middle, what is in the area, however far (C50418) */
void RA3TargetRecord::collect( Look look, std::vector<Object *> &found ) const
{
	const Object *me = find( m_owner );
	const Player *player = me->getControllingPlayer();
	if (player == nullptr)
		return;
	const PolygonTrigger *ground = look == LOOK_IN_AREA ? area() : nullptr;
	if (look == LOOK_IN_AREA && ground == nullptr)
		return;
	const Real sees = ground != nullptr ? ground->getRadius() : vision(), radius = ground != nullptr ? sees : sees * m_times;
	const AIUpdateInterface *ai = me->getAI();
	const Coord3D *centre = me->getPosition();
	Coord3D middle;
	if (ground != nullptr)
	{
		ground->getCenterPoint( &middle );
		centre = &middle;
	}
	else if (!has( me, "ATTACHED" ) && ai->getAIStateType() == AI_GUARD && stanceOf( me ) == RA3AIUpdateInterface::RA3_STANCE_GUARD)
		centre = ai->getGuardLocation();
	const Bool byWeapons = look == LOOK_IN_REACH && me->getLargestWeaponRange() > radius;
	const Bool all = seesHidden( me ), follows = mayFollow();
	const std::unique_ptr<PartitionFilter> ownAcquire( m_data.takesNotAutoAcquirable ? nullptr : ThePartitionManager->newAutoAcquireFilter( me ) );

	// (its bounding sphere is no smaller than its circle: the circle is asked below)
	ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( centre, radius, FROM_BOUNDINGSPHERE_2D, nullptr );
	MemoryPoolObjectHolder hold( iter );
	for (Object *other = iter->first(); other != nullptr; other = iter->next())
	{
		const Real dx = other->getPosition()->x - centre->x, dy = other->getPosition()->y - centre->y;
		const Real reach = radius + other->getGeometryInfo().getBoundingCircleRadius();
		if (other == me || dx * dx + dy * dy > reach * reach || other->isEffectivelyDead() || other->isOffMap() != me->isOffMap() ||
			me->getRelationship( other ) != ENEMIES || !isEnemyPlayers( player, other ) || ( ownAcquire != nullptr && !ownAcquire->allow( other ) ) ||
			has( other, "INSIDE_GARRISON" ) || has( other, "NON_AUTOACQUIRABLE" ) ||
			other->getShroudedStatus( player->getPlayerIndex() ) != OBJECTSHROUD_CLEAR ||
			( !all && RA3Visibility::hiddenInScan( other, me ) ))
			continue;
		if (!mayAttack( me, other, CMD_FROM_AI, FALSE, follows ) || !RA3LosShot::sees( me, other ))
			continue;
		if (( ground != nullptr ? isIn( ground, other ) : byWeapons ? reachesNow( me, m_turret, other ) : within( other, radius ) ) &&
			isCandidate( other, look, sees ))
			found.push_back( other );
	}
	sort( found, m_data.compareList, TRUE );
}

/// 831B50
void RA3TargetRecord::sort( std::vector<Object *> &found, const char *list, Bool armed ) const
{
	if (!found.empty())
		Sorter::sort( found.data(), found.data() + found.size(), [this, list, armed]( const Object *a, const Object *b ) { return before( a, b, list, armed ) != FALSE; } );
}

/// 7FE3F0: the list's comparers in turn, the first that tells them apart. IN_TURRET_ARC puts what is out of the turret's arc first (7FE1E4, 7FE1F8, E2:
/// the original's fault; only with CanPickTargetsOutOfTurretAngle, which no data has, is there any). GGC_RA3_ARC_ORDER_OLD=1: last
Bool RA3TargetRecord::before( const Object *a, const Object *b, const char *list, Bool armed ) const
{
	const Object *me = find( m_owner );
	for (const char *at = list; at != nullptr && *at != '\0'; )
	{
		const size_t length = strcspn( at, "+" );
		Int first = 0;
		if (strncmp( at, "COMBAT_CHAIN", 12 ) == 0)
			first = byCombatChain( me, a, b );
		else if (strncmp( at, "IN_TURRET_ARC", 13 ) == 0)
			first = isOld( GGC_LOGIC_ENV("GGC_RA3_ARC_ORDER_OLD") ) ? ofTwo( inArc( a ) ? 0 : 1, inArc( b ) ? 0 : 1 ) : ofTwo( inArc( a ), inArc( b ) );
		else if (strncmp( at, "DISTANCE", 8 ) == 0)
			first = byDistance( me, a, b, at[8] == ':' ? (Real)atof( at + 9 ) : 30.0f, armed );
		if (first != 0)
			return first == 1;
		at += length;
		if (*at == '+')
			++at;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// 835930: on AGGRESSIVE, its side's and its allies' within SympathyRange, the nearest first
void RA3TargetRecord::friendsNear( std::vector<Object *> &friends ) const
{
	const Object *me = find( m_owner );
	if (m_data.sympathyRange <= 0.0f || stanceOf( me ) != RA3AIUpdateInterface::RA3_STANCE_AGGRESSIVE)
		return;
	PartitionFilterPlayerAffiliation side( me->getControllingPlayer(), PartitionFilterRelationship::ALLOW_ALLIES, true );
	PartitionFilterAlive alive;
	PartitionFilter *filters[] = { &side, &alive, nullptr };
	ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( me->getPosition(), m_data.sympathyRange, FROM_CENTER_2D, filters,
		ITER_SORTED_NEAR_TO_FAR );
	MemoryPoolObjectHolder hold( iter );
	for (Object *other = iter->first(); other != nullptr; other = iter->next())
		if (other != me)
			friends.push_back( other );
}

//-------------------------------------------------------------------------------------------------
/** 8378F0. Nothing about it: what the first of its friends fights that did not take that from a friend itself, if that is good for it (826310).
	Else, of those about it: the one it was given last; then one a friend fights; then the first in its list's order that is acceptable */
void RA3TargetRecord::lookForOne()
{
	const Object *me = find( m_owner );
	m_picked = INVALID_ID;
	m_sinceLook = 0.0f;
	if (has( me, "REPAIR_ALLIES_WHEN_IDLE" ))
	{
		pickToRepair();
		return;
	}
	m_bySympathy = FALSE;
	std::vector<Object *> found, friends;
	// its area first when it looks wide, else after what it reaches
	const Look looksOf[2] = { looksWide() ? LOOK_IN_AREA : LOOK_IN_REACH, looksWide() ? LOOK_AROUND : LOOK_IN_AREA };
	for (Int i = 0; i < 2 && found.empty(); ++i)
		collect( looksOf[i], found );
	const auto about = [&found]( const Object *one ) { return std::find( found.begin(), found.end(), one ) != found.end(); };

	if (found.empty())
	{
		friendsNear( friends );
		for (const Object *other : friends)
		{
			const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( other );
			const RA3TargetRecord *theirs = ai != nullptr ? ai->ra3TargetRecord() : nullptr;
			const Object *target = theirs != nullptr ? fights( other ) : nullptr;
			if (target == nullptr || target->isEffectivelyDead() || theirs->bySympathy() || !stillGood( target, FOR_PICKED, TRUE, TRUE ))
				continue;
			pick( target );
			m_bySympathy = TRUE;
			break;
		}
		return;
	}

	const Object *last = find( m_lastGiven );
	if (last != nullptr && about( last ))
		pick( last );
	if (m_picked == INVALID_ID)
	{
		friendsNear( friends );
		for (const Object *other : friends)
		{
			const Object *target = fights( other );
			if (target != nullptr && acceptable( target ) && about( target ))
			{
				pick( target );
				break;
			}
		}
	}
	if (m_picked == INVALID_ID)
		for (const Object *one : found)
			if (acceptable( one ))
			{
				pick( one );
				break;
			}
}

/// 8318D0
void RA3TargetRecord::pick( const Object *target )
{
	m_picked = maySelf() ? target->getID() : INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
/** 836890 with 835770: of its allies it sees that are hurt and that it may "attack", the most hurt (alike within a hundredth: the one with the
	least health) */
void RA3TargetRecord::pickToRepair()
{
	const Object *me = find( m_owner );
	PartitionFilterPlayerAffiliation side( me->getControllingPlayer(), PartitionFilterRelationship::ALLOW_ALLIES, true );
	PartitionFilterAlive alive;
	PartitionFilter *filters[] = { &side, &alive, nullptr };
	ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( me->getPosition(), vision(), FROM_CENTER_3D, filters, ITER_SORTED_NEAR_TO_FAR );
	MemoryPoolObjectHolder hold( iter );
	const auto part = []( const Object *o )
	{
		const BodyModuleInterface *body = o->getBodyModule();
		return body->getMaxHealth() > 0.0f ? body->getHealth() / body->getMaxHealth() : 0.0f;
	};
	std::vector<Object *> hurt;
	Real worst = -1.0f;
	for (Object *other = iter->first(); other != nullptr; other = iter->next())
		if (other != me && other->getBodyModule() != nullptr && part( other ) < 1.0f && mayAttack( me, other, CMD_FROM_AI, FALSE, TRUE ))
		{
			hurt.push_back( other );
			if (worst < 0.0f || part( other ) < worst)
				worst = part( other );
		}
	const Object *chosen = nullptr;
	for (const Object *other : hurt)
		if (fabs( part( other ) - worst ) < 0.01f &&
			( chosen == nullptr || other->getBodyModule()->getHealth() < chosen->getBodyModule()->getHealth() ))
			chosen = other;
	if (chosen != nullptr)
		pick( chosen );
}

//-------------------------------------------------------------------------------------------------
/// what a unit's AIUpdate and a turret's settings say of their choosers
static void takeVisionRange( RA3TargetChooserData &data, Real times, const WeaponObjectFilter &filter )
{
	const RA3TargetChooserData::VisionRange range = { times, &filter };
	data.visionRanges.push_back( range );
}

/// 7B71A0: with its AI
RA3TargetRecord *RA3AIUpdateInterface::ra3TargetRecord() const
{
	if (!RA3TargetRecord::on())
		return nullptr;
	const RA3AIUpdateModuleData *d = getRA3AIUpdateModuleData();
	if (m_ra3TargetRecord == nullptr && !d->m_ra3NoChooser && ra3ChooserData())
	{
		RA3TargetChooserData data;
		data.idleScanDelay = d->m_ra3OwnIdleScanDelay >= 0.0f ? d->m_ra3OwnIdleScanDelay : d->m_ra3IdleScanDelay;
		data.reacquireDelay = d->m_ra3OwnReacquireDelay >= 0.0f ? d->m_ra3OwnReacquireDelay : d->m_ra3ReacquireDelay;
		data.startupDelay = d->m_ra3OwnStartupDelay >= 0.0f ? d->m_ra3OwnStartupDelay : d->m_ra3StartupDelay;
		data.sympathyRange = d->m_ra3SympathyRange;
		data.dynamicWhen = d->m_ra3CanPickDynamicTargetType;
		data.checksVision = d->m_ra3CheckVisionRange;
		data.picksDynamic = d->m_ra3CanPickDynamicTargets;
		data.takesNotAutoAcquirable = d->m_ra3CanAutoAcquireNonAutoAcquirable;
		data.onlyInFront = d->m_ra3CanOnlyAttackTargetsInFront;
		data.compareList = d->m_ra3CompareList.str();
		for (const RA3AIUpdateModuleData::RA3VisionRangeRule &rule : d->m_ra3VisionRules)
			takeVisionRange( data, rule.mult, rule.filter );
		m_ra3TargetRecord = std::make_shared<RA3TargetRecord>( getObject(), data, nullptr, nullptr );
	}
	return m_ra3TargetRecord.get();
}

/// 81C600, by 8261F0: a turret's, with its unit's above it
RA3TargetRecord *RA3TurretAI::ra3TargetRecord() const
{
	if (!RA3TargetRecord::on())
		return nullptr;
	if (m_ra3TargetRecord == nullptr && m_owner != nullptr && m_data->m_ra3ScanDelay >= 0.0f)
	{
		const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( m_owner );
		RA3TargetChooserData data;
		data.idleScanDelay = m_data->m_ra3ScanDelay;
		data.reacquireDelay = m_data->m_ra3ReacquireDelay;
		data.startupDelay = m_data->m_ra3StartupDelay;
		data.checksVision = m_data->m_ra3CheckVisionRange;
		data.picksDynamic = !m_data->m_ra3NoDynamic;
		data.takesNotAutoAcquirable = m_data->m_ra3TakesNotAuto;
		data.activeInAbility = m_data->m_ra3ActiveInAbility;
		data.ownWhenOutOfReach = m_data->m_ra3DynOutOfRange;
		data.outOfTurretAngle = m_data->m_ra3PickOutOfArc;
		data.compareList = m_data->m_ra3CompareList.str();
		for (const RA3TurretAIData::RA3TurretVisionRule &rule : m_data->m_ra3VisionRules)
			takeVisionRange( data, rule.mult, rule.filter );
		m_ra3TargetRecord = std::make_shared<RA3TargetRecord>( m_owner, data, this, ai != nullptr ? ai->ra3TargetRecord() : nullptr );
	}
	return m_ra3TargetRecord.get();
}

//-------------------------------------------------------------------------------------------------
/// 6FC780, 6F7D90. The dead have none
Object *RA3AIUpdateInterface::ra3ChosenTarget() const
{
	if (getObject()->isEffectivelyDead())
		return nullptr;
	const RA3TargetRecord *own = ra3TargetRecord();
	if (Object *target = own != nullptr ? own->current() : nullptr)
		return target;
	for (Int i = 0; i < MAX_TURRETS; ++i)
	{
		const RA3TargetRecord *theirs = m_turretAI[i] != nullptr ? RA3TurretAI::of( m_turretAI[i] )->ra3TargetRecord() : nullptr;
		if (Object *target = theirs != nullptr ? theirs->current() : nullptr)
			return target;
	}
	return nullptr;
}

/** (7D9F10) once a frame, before the kept order and the root's update, but not FREEFALL (model condition 16). The states that sleep until
	getNextMoodCheckTime wake with it. (Ours: a place it no longer attacks is let go of: each of our states does not say so; a passenger's stays, no state
	of its attacks it) */
Bool RA3AIUpdateInterface::ra3RunTargetRecord( UpdateSleepTime &sleep )
{
	if (!RA3TargetRecord::on())
		return FALSE;
	RA3TargetRecord *chooser = ra3TargetRecord();
	if (chooser == nullptr)
	{
		if (ra3ChosenTarget() != nullptr)
			sleep = UPDATE_SLEEP_NONE;
		return TRUE;
	}
	if (chooser->atPlace() && getAIStateType() != AI_ATTACK_POSITION)
	{
		if (RA3TargetRecord::passengersKeepPlace() && getObject()->getContainedBy() != nullptr)
			sleep = UPDATE_SLEEP_NONE;
		else
			chooser->giveNone();
	}
	if (!looks( getObject(), MODELCONDITION_FREEFALL ))
		chooser->run();
	// (its states look at what a turret picked too, each frame)
	const UnsignedInt next = ra3ChosenTarget() != nullptr ? 1u : chooser->nextRun();
	if (!chooser->stands() || next >= (UnsignedInt)UPDATE_SLEEP_FOREVER)	// (else its due stands with its clock)
		m_nextMoodCheckTime = TheGameLogic->getFrame() + next;
	if (next < (UnsignedInt)sleep)
		sleep = UPDATE_SLEEP( next );
	return TRUE;
}

/// 7053A0: 836840 for its own and each turret's. One that is open already is left as it is
void RA3AIUpdateInterface::ra3OpenTargetRecords( Bool always, Bool attackMoving )
{
	if (!RA3TargetRecord::on())
		return;
	Bool changed = FALSE;
	for (Int i = -1; i < MAX_TURRETS; ++i)
	{
		RA3TurretAI *turret = i >= 0 ? RA3TurretAI::of( m_turretAI[i] ) : nullptr;
		RA3TargetRecord *record = i < 0 ? ra3TargetRecord() : turret != nullptr ? turret->ra3TargetRecord() : nullptr;
		if (record == nullptr || ( always && !attackMoving && record->isOpen() ))
			continue;
		record->edge();
		record->open( always, attackMoving );
		record->edge();
		changed = TRUE;
		if (turret != nullptr)
			turret->friend_notifyStateMachineChanged();
	}
	if (changed)
		wakeUpNow();
}

/// 7F62C0, 7F6200, 7F4540, 7F6380: the place it guards from now on (+552: 796840, AI+96), and its records open (7053A0)
void RA3AIUpdateInterface::ra3GuardFrom( const Coord3D &place )
{
	if (!RA3TargetRecord::on())
		return;
	m_locationToGuard = place;
	ra3OpenTargetRecords( TRUE, FALSE );
}

/// (ours) status 25 went on or off: its records' clocks. FALSE: it has none, the old clock's is asked
Bool RA3AIUpdateInterface::ra3TargetRecordsEdge()
{
	if (!RA3TargetRecord::on())
		return FALSE;
	for (Int i = -1; i < MAX_TURRETS; ++i)
	{
		const RA3TurretAI *turret = i >= 0 ? RA3TurretAI::of( m_turretAI[i] ) : nullptr;
		if (RA3TargetRecord *record = i < 0 ? ra3TargetRecord() : turret != nullptr ? turret->ra3TargetRecord() : nullptr)
			record->edge();
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** 838150: its chooser's frame; then the target or the place it has is the turret's, or none. (A place that no record holds is given to it by its
	AI: setTurretTargetPosition; and every one with GGC_RA3_WEAPON_RECORD_OLD=1.) For the shared code: whether it was its own pick, and the weapon for that */
UnsignedInt RA3TurretAI::ra3TargetRecordStep( RA3TargetRecord &chooser, UnsignedInt now )
{
	chooser.run();
	const UnsignedInt wait = chooser.nextRun(), next = wait < (UnsignedInt)UPDATE_SLEEP_FOREVER ? now + wait : 0;
	const Coord3D *place = RA3AIUpdateInterface::ra3WeaponRecordOn() ? chooser.place() : nullptr;
	if (place != nullptr)
	{
		const Coord3D *aimed = m_target == TARGET_POSITION ? m_turretStateMachine->getGoalPosition() : nullptr;
		if (aimed == nullptr || aimed->x != place->x || aimed->y != place->y || aimed->z != place->z)
			setTurretTargetPosition( place );
		m_ra3PlaceOfRecord = TRUE;
		return next;
	}
	if (m_ra3PlaceOfRecord)
	{
		m_ra3PlaceOfRecord = FALSE;
		if (m_target == TARGET_POSITION)
			setTurretTargetPosition( nullptr );
	}
	if (m_target == TARGET_POSITION)
		return next;
	Object *target = chooser.current();
	const Bool own = target != nullptr && target == chooser.picked() && target != chooser.given( TRUE );
	m_ra3Dropped = chooser.ownInstead();
	if (target != ( m_target == TARGET_OBJECT ? m_turretStateMachine->getGoalObject() : nullptr ) && ( target == nullptr || ra3TakesTarget() || ra3AimsByRecord() ))
	{
		m_ra3OwnSet = TRUE;
		setTurretTargetObject( target, !own && m_ra3AssignedForce );
		m_ra3OwnSet = FALSE;
		if (own && !isRA3SlotTurret())
		{
			// (838150, E1: no weapon is chosen here) GGC_RA3_TURRET_WEAPON_OLD=1: the unit's best one for it, as Zero Hour's turret does
			const char *weaponOld = GGC_LOGIC_ENV("GGC_RA3_TURRET_WEAPON_OLD");
			if (Sage::tiberiumGame() || (weaponOld != nullptr && weaponOld[0] == '1'))
				m_owner->chooseBestWeaponForTarget( target, PREFER_MOST_DAMAGE, CMD_FROM_AI );
			m_targetWasSetByIdleMood = true;
		}
		// (ours: the unit's own update may sleep) its states see it at their next
		if (own && RA3AIUpdateInterface::of( m_owner ) != nullptr)
			RA3AIUpdateInterface::of( m_owner )->ra3WakeNow();
	}
	m_ra3OwnHeld = own && m_target == TARGET_OBJECT;
	return next;
}

//-------------------------------------------------------------------------------------------------
void RA3TargetRecord::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 3;	// 2: its area, by name; 3: whether its clock runs
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	xfer->xferReal( &m_sinceLook );
	xfer->xferObjectID( &m_picked );
	xfer->xferObjectID( &m_given );
	xfer->xferObjectID( &m_lastGiven );
	Int kind = m_kind;
	xfer->xferInt( &kind );
	m_kind = (Kind)kind;
	xfer->xferCoord3D( &m_place );
	for (Int i = 0; i < USES; ++i)
	{
		xfer->xferObjectID( &m_askedOf[i] );
		xfer->xferUnsignedInt( &m_askedAt[i] );
		xfer->xferBool( &m_may[i] );
		xfer->xferObjectID( &m_viewOf[i] );
		xfer->xferUnsignedInt( &m_viewAt[i] );
		xfer->xferBool( &m_sees[i] );
	}
	xfer->xferBool( &m_bySympathy );
	xfer->xferBool( &m_open );
	xfer->xferBool( &m_openAttackMoving );
	xfer->xferBool( &m_ownInstead );
	xfer->xferUnsignedInt( &m_ranAt );
	if (version >= 2)
	{
		AsciiString name = m_area != nullptr ? m_area->getTriggerName() : AsciiString::TheEmptyString;
		xfer->xferAsciiString( &name );
		if (xfer->getXferMode() == XFER_LOAD)
			m_area = name.isNotEmpty() ? TheTerrainLogic->getTriggerAreaByName( name ) : nullptr;
	}
	if (version >= 3)
		xfer->xferBool( &m_counts );
}
