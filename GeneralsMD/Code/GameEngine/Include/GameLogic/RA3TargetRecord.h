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

// RA3TargetRecord.h -- whom a Red Alert 3 unit, or one of its turrets, fights: the original's target record (1.12: made by 80E310, a unit's at
// AI+1156, and 81C600, a turret's at +144; its update 837E90). One keeps the target it was given and the one it picked itself; the states and
// the weapons only ask it (829640, 829810). Its pointers' numbers below are the original's offsets

#pragma once

#include "Common/GameType.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class Object;
class Player;
class PolygonTrigger;
class RA3TurretAI;
class Xfer;

/// UnitAITargetChooserData / TurretAITargetChooserData
struct RA3TargetChooserData
{
	/// (+20, +24) ObjectVisionRange: how many times its vision it sees what the filter takes
	struct VisionRange
	{
		Real times;
		const WeaponObjectFilter *filter;
	};
	enum { WHEN_ATTACK_MOVING = 2, WHEN_AGGRESSIVE = 4 };

	Real idleScanDelay = 0.8f;				///< +0
	Real reacquireDelay = 60.0f;			///< +4
	Real startupDelay = 0.0f;				///< +8
	Real sympathyRange = 25.0f;				///< +12
	UnsignedInt dynamicWhen = 0;			///< +16 CanPickDynamicTargetType
	std::vector<VisionRange> visionRanges;	///< +24
	Bool checksVision = FALSE;				///< +28 CheckVisionRange
	Bool picksDynamic = TRUE;				///< +29 CanPickDynamicTargets
	Bool takesNotAutoAcquirable = FALSE;	///< +31 CanAutoAcquireNonAutoAcquirable
	Bool onlyInFront = FALSE;				///< +33 CanOnlyAttackTargetsInFront
	Bool activeInAbility = FALSE;			///< +40, a turret's: ActiveWhenPerformingSpecialAbility
	Bool ownWhenOutOfReach = FALSE;			///< +41, a turret's: CanAcquireDynamicIfAssignedOutOfRange
	Bool outOfTurretAngle = FALSE;			///< +42, a turret's: CanPickTargetsOutOfTurretAngle
	const char *compareList = "";			///< TargetingCompareList, as "NAME+NAME:tolerance"
};

//-------------------------------------------------------------------------------------------------
class RA3TargetRecord
{
public:
	/// Red Alert 3's (and Uprising's) rules. GGC_RA3_CHOOSER_OLD=1: the looks as before, by AIUpdateInterface::getNextMoodTarget
	static Bool on();
	/// PICK_STAYS: an attack of its own leaves what it picked its pick. GGC_RA3_PICK_STAYS_OLD=1: it is given to all as an order's is, as before
	static Bool pickStays();
	/// a passenger told to fire at the ground has the point for its target, and no order (82CB60, 6DDBF0). GGC_RA3_PASSENGER_POINT_OLD=1: an order, as before
	static Bool passengersKeepPlace();
	/// (7AF7B0 over 7AE610) it may attack that one by itself: from where it is, or after a move it may make by itself
	static Bool mayAttackByItself( const Object *obj, const Object *target );
	/// (839170 with 4) that one's player is an enemy of the player, not only its team made one by a script. GGC_RA3_PICK_PLAYER_OLD=1: always TRUE
	static Bool isEnemyPlayers( const Player *player, const Object *other );

	/// turret, above: a turret's, with its unit's (nullptr: the unit has none)
	RA3TargetRecord( const Object *owner, const RA3TargetChooserData &data, const RA3TurretAI *turret, RA3TargetRecord *above );
	virtual ~RA3TargetRecord() { }

	/// 837E90, for the frames since the last one
	void run();
	/// frames until it has something to do again (at least 1)
	UnsignedInt nextRun() const;
	/// (ours: our updates sleep) something that may keep it from looking has just changed: the frames before this one count as they were
	void edge();
	/// it has no target and may not look: its clock stands still
	Bool stands() const { return m_given == INVALID_ID && m_picked == INVALID_ID && m_kind == NOTHING && !mayLook(); }

	void give( const Object *target );			///< 831880: an order's or a state's target
	void giveNone();							///< 831880 without one: what it picked stays
	void givePlace( const Coord3D &place );		///< (76EA80: +112 1, +116)
	void drop();								///< 835720: given and picked
	void forgetLast() { m_lastGiven = INVALID_ID; }	///< 7F2C40: whom it was given last is no longer its first choice
	void open( Bool always, Bool attackMoving );	///< 836840: whether it may pick (HOLD_FIRE: only while it attack-moves)
	Bool isOpen() const { return m_open && !m_openAttackMoving; }

	void setArea( const PolygonTrigger *area ) { m_area = area; }	///< (7223C0) +168. Nothing ever takes it away

	Object *current() const;					///< 829640, 829810
	Object *given( Bool fromAbove ) const;		///< 8266D0
	Object *picked() const;						///< +36
	Bool atPlace() const { return m_kind == AT_PLACE; }
	Bool ownInstead() const { return m_ownInstead; }	///< +160: what the unit was given is out of its reach
	Bool bySympathy() const { return m_bySympathy; }

	/// (712DF0) what to aim at: the object, with where it is; or no object and the place. FALSE: neither
	Bool aim( Object *&target, Coord3D &point ) const;
	const Coord3D *place() const { return atPlace() ? &m_place : nullptr; }		///< +116
	Bool byForce() const;						///< 6FB7D0: its owner attacks by force
	Bool keeps( const Object *target );			///< 826310 for the one given: it still counts (kept 0.8 seconds, as 837E90 asks it)
	Bool sees( const Object *target );			///< the same, and in view (719630)
	Bool isInArc( const Object *target ) const { return inArc( target ); }		///< 7F2940
	/// (837270) the first of these that is a target at all, by UnitAISettings' CompleteTargetingCompareList (+132: the nearest, in both games' data)
	/// and as if without a weapon; they are left in that order. GGC_RA3_SQUAD_PICK_OLD=1: in its own order
	Object *firstOf( std::vector<Object *> &among ) const;
	Bool takes( const Object *target ) const { return acceptable( target ); }
	Bool inReach( const Object *target ) const;	///< 7F2B40, 7FE210

	void xfer( Xfer *xfer );

private:
	enum Kind { NOTHING = -1, AT_OBJECT = 0, AT_PLACE = 1 };	///< +112
	enum Use { FOR_PICKED = 0, FOR_GIVEN = 1, USES = 3 };		///< the three pairs of answers it keeps (+52 ..)
	enum Look { LOOK_IN_AREA = 0, LOOK_AROUND = 1, LOOK_IN_REACH = 2 };

	Bool acceptable( const Object *target ) const;												///< 7FE650
	Bool stillGood( const Object *target, Use use, Bool notByView, Bool viewAnew );				///< 826310
	Bool mayFollow() const;																		///< 826260
	Bool looksWide() const;																		///< 7FE5D0
	Bool maySelf() const;																		///< 7FE4C0
	Bool mayLook() const;																		///< 7FE520
	Bool lookIsDue() const;																		///< 8264F0
	void count( UnsignedInt frames );															///< 837E90's a2, once a frame
	Bool isCandidate( const Object *target, Look look, Real vision ) const;						///< 80E700, 80E250
	Bool within( const Object *target, Real distance ) const;									///< 719040
	Bool inArc( const Object *target ) const;													///< 7F2940
	Bool takeGiven();																			///< 835610
	void lookForOne();																			///< 8378F0
	void collect( Look look, std::vector<Object *> &found ) const;								///< 836A80
	const PolygonTrigger *area() const;															///< 8265B0
	void sort( std::vector<Object *> &found, const char *list, Bool armed ) const;				///< 831B50
	Bool before( const Object *a, const Object *b, const char *list, Bool armed ) const;		///< 7FE3F0
	void friendsNear( std::vector<Object *> &friends ) const;									///< 835930
	void pickToRepair();																		///< 836890
	void pick( const Object *target );															///< 8318D0
	Real vision() const;																		///< 6FCA80

	const ObjectID m_owner;
	const RA3TargetChooserData m_data;		///< +20
	const RA3TurretAI *const m_turret;		///< +172
	RA3TargetRecord *const m_above;		///< +132
	Real m_sinceLook = 0.0f;				///< +24, seconds; below 0: StartupDelay
	Real m_times = 1.0f;					///< +32, the most of its ObjectVisionRanges
	ObjectID m_picked = INVALID_ID;			///< +36
	ObjectID m_given = INVALID_ID;			///< +40
	ObjectID m_lastGiven = INVALID_ID;		///< +48
	Kind m_kind = NOTHING;
	Coord3D m_place;						///< +116
	ObjectID m_askedOf[USES];				///< +52: whether it may attack that one
	UnsignedInt m_askedAt[USES];			///< +64
	Bool m_may[USES];						///< +76
	ObjectID m_viewOf[USES];				///< +80: whether it sees that one
	UnsignedInt m_viewAt[USES];				///< +92
	Bool m_sees[USES];						///< +104
	Bool m_bySympathy = FALSE;				///< +156
	const PolygonTrigger *m_area = nullptr;	///< +168
	Bool m_open = TRUE;						///< +158
	Bool m_openAttackMoving = FALSE;		///< +159
	Bool m_ownInstead = FALSE;				///< +160
	UnsignedInt m_ranAt;					///< (ours: our updates sleep)
	Bool m_counts = TRUE;					///< (ours) its clock runs since
};
