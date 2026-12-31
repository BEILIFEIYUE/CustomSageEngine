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

// ---------------------------------------------------------------------------
// RA3JetAIUpdate.h -- Standalone 1:1 RA3 JetAIUpdate module (JetAIUpdate.xsd,
// retail hash 0x4486CF48), inheriting RA3AIUpdateInterface directly and
// completely decoupled from Zero Hour JetAIUpdate.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/STLTypedefs.h"
#include "Common/GameMemory.h"
#include "GameLogic/AIStateMachine.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"

//-------------------------------------------------------------------------------------------------
class RA3JetAIUpdateModuleData : public RA3AIUpdateModuleData
{
public:
	Real m_outOfAmmoDamagePerSecond = 0.0f;
	Real m_takeoffDistForMaxLift = 0.0f;
	Real m_minHeight = 0.0f;
	Real m_parkingOffset = 0.0f;
	Real m_ra3ParkingOffset = 0.0f;
	Real m_sneakyOffsetWhenAttacking = 0.0f;
	Bool m_keepsParkingSpaceWhenAirborne = TRUE;
	Bool m_needsRunway = FALSE;
	UnsignedInt m_takeoffPause = 0;
	LocomotorSetType m_attackingLoco = LOCOMOTORSET_NORMAL;
	LocomotorSetType m_returningLoco = LOCOMOTORSET_NORMAL;
	UnsignedInt m_attackLocoPersistTime = 0;
	UnsignedInt m_attackersMissPersistTime = 0;
	UnsignedInt m_returnToBaseIdleTime = 0;
	Bool m_ra3ReturnToBaseWhenVictimDead = FALSE;
	Bool m_ra3TransportHelicopter = FALSE;
	Bool m_ra3CirclesForAttack = FALSE;

	RA3JetAIUpdateModuleData() = default;
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3JetAIUpdate : public RA3AIUpdateInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3JetAIUpdate, "RA3JetAIUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3JetAIUpdate, RA3JetAIUpdateModuleData )

	virtual UpdateSleepTime update() override;

public:
	RA3JetAIUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static Object *airfieldFor( Object *jet );		///< (70B750) the nearest it may go to
	static RA3JetAIUpdate *fromAI( AIUpdateInterface *ai )
	{
		RA3AIUpdateInterface *ra3 = RA3AIUpdateInterface::fromAI( ai );
		return ra3 != nullptr ? ra3->getRA3JetAIUpdate() : nullptr;
	}
	static const RA3JetAIUpdate *fromAI( const AIUpdateInterface *ai )
	{
		const RA3AIUpdateInterface *ra3 = RA3AIUpdateInterface::fromAI( ai );
		return ra3 != nullptr ? ra3->getRA3JetAIUpdate() : nullptr;
	}
	static RA3JetAIUpdate *of( Object *obj )
	{
		return obj != nullptr ? fromAI( obj->getAI() ) : nullptr;
	}
	static const RA3JetAIUpdate *of( const Object *obj )
	{
		return obj != nullptr ? fromAI( obj->getAI() ) : nullptr;
	}

	virtual RA3JetAIUpdate *getRA3JetAIUpdate() override { return this; }
	virtual const RA3JetAIUpdate *getRA3JetAIUpdate() const override { return this; }

	virtual void onObjectCreated() override;
	virtual void onDelete() override;

	virtual void aiDoCommand(const AICommandParms *parms) override;
	virtual void ra3TakesOrder( const AICommandParms &order, Bool slot ) override;
	/// (82CFC0, E1) told to let them out while it flies with somebody in it: down first (command 3). FALSE: it is no such one
	static Bool ra3LetOutBelow( AIUpdateInterface *ai, CommandSourceType source );
	virtual Bool chooseLocomotorSet(LocomotorSetType wst) override;
	virtual void setLocomotorGoalNone() override;
	// a goal ends the hover
	virtual void setLocomotorGoalPositionOnPath() override { ra3SetHover( FALSE, nullptr ); RA3AIUpdateInterface::setLocomotorGoalPositionOnPath(); }
	virtual void setLocomotorGoalPositionExplicit( const Coord3D &newPos ) override { ra3SetHover( FALSE, nullptr ); RA3AIUpdateInterface::setLocomotorGoalPositionExplicit( newPos ); }
	virtual void setLocomotorGoalOrientation( Real angle ) override { ra3SetHover( FALSE, nullptr ); RA3AIUpdateInterface::setLocomotorGoalOrientation( angle ); }
	virtual Bool isIdle() const override;

	virtual Bool isAllowedToMoveAwayFromUnit() const override;
	virtual Bool getSneakyTargetingOffset(Coord3D *offset) const override;
	virtual Bool isDoingGroundMovement() const override;
	virtual void notifyVictimIsDead() override;
	virtual Bool isOutOfSpecialReloadAmmo() const;
	virtual AIFreeToExitType getAiFreeToExit(const Object *exiter) const override;

	void ra3SetReturnTo(ObjectID source) { m_ra3ReturnTo = source; m_ra3Returning = FALSE; }
	void ra3ReturnToBase();
	/// (81EB30, +1344) its landing there begins
	void ra3LandsAt( ObjectID airfield ) { m_ra3LandedAt = airfield; }
	/// (+1344) where it came down at last: its airfield, whoever made it (70A0B0)
	ObjectID ra3LandedAt() const { return m_ra3LandedAt; }
	/// the airfield 54 has it land at (81EE40: the goal of its machine); none yet, or a carrier's drone: what made it
	ObjectID ra3FieldID() const;
	static Bool ra3OwnFields();		///< CSE_RA3_JET_FIELD_OLD not 1
	/// (6FDE10) parked, on its way down, or up from its place
	Bool ra3AtField() const;
	/// (7550B0, C4E268's +596) the airfield it would go back to by itself; nullptr: it is at one, or there is none
	Object *ra3Home() const;
	void ra3SetAttackAfterCreation( ObjectID victim, const Coord3D &pos, CommandSourceType cmdSource );
	Bool ra3StepsAsBase() const;
	virtual Bool ra3HoldsKeptOrder() const override;
	void ra3EngineHeard( Bool runs );

	const Coord3D *friend_getProducerLocation() const { return &m_producerLocation; }
	void ra3TakeProducerLocation() { getProducerLocation(); }
	Bool takesSetAsked() const;		///< CSE_RA3_JET_SET_ASKED_OLD unset
	virtual void ra3TakingOver() override;
	Bool ra3EnterAtExit( Object *airfield );
	Real friend_getOutOfAmmoDamagePerSecond() const { return getRA3JetAIUpdateModuleData()->m_outOfAmmoDamagePerSecond; }
	Bool friend_keepsParkingSpaceWhenAirborne() const { return getRA3JetAIUpdateModuleData()->m_keepsParkingSpaceWhenAirborne; }
	Bool friend_needsRunway() const { return getRA3JetAIUpdateModuleData()->m_needsRunway; }
	Bool ra3ParkedAtAirfield() const;
	/// (7A9750) a locomotor whose ActiveModelConditions have FLYING was taken or given up
	void ra3LocomotorFlies( Bool flies );

	enum RA3JetState
	{
		RA3_JET_TAXI_FROM_HANGAR = 1001,
		RA3_JET_TAKING_OFF_AWAIT_CLEARANCE,
		RA3_JET_TAXI_TO_TAKEOFF,
		RA3_JET_PAUSE_BEFORE_TAKEOFF,
		RA3_JET_TAKING_OFF,
		RA3_JET_LANDING_AWAIT_CLEARANCE,
		RA3_JET_LANDING,
		RA3_JET_TAXI_FROM_LANDING,
		RA3_JET_ORIENT_FOR_PARKING_PLACE,
		RA3_JET_RELOAD_AMMO,
		RA3_JET_RETURNING_FOR_LANDING,
		RA3_JET_RETURN_TO_DEAD_AIRFIELD,
		RA3_JET_CIRCLING_DEAD_AIRFIELD,
		RA3_JET_LAND_HERE
	};
	static State *ra3MakeGeneralsState( StateMachine *machine, Int jetState );
	static State *ra3MakeT16State( StateMachine *machine, Int jetState );
	/// 1010 without a parking place (81EB30 with +60 off): down at the machine's point
	static State *ra3MakeLandAtPoint( StateMachine *machine );
	/// a way of 1.12's own for the aircraft is on: a Red Alert 3 game, the switch given not 1
	static Bool ra3Landing112( const char *old );
	/// its orders are carried out as 787500 does (ra3CommandsOf112)
	static Bool ra3TakesCommandsAs112() { return ra3CommandsOf112(); }
	/// (81EA70, E1) how high its place on the ground there is: what it carries hangs under it, who gets in stands under it.
	/// takesVehicle: one of them is a vehicle
	Real ra3LandedHeight( const Coord3D &at, Bool *takesVehicle ) const;
	/// a frame of its own way straight to a point (6D93F0's explicit point), from where it was put last; then held there
	void ra3StepTo( Coord3D &at, const Coord3D &aim );
	/// 1002, 1010 and 68's 3004 only say where to (7F3980, 6D93F0): the locomotor takes it there (7DCFD0's case 2)
	static Bool ra3VerticalByMover();
	/// (796E70's last part, E1) the passenger ordered in calls the transport helicopter: command 75
	static void ra3CallTransport( Object *passenger, Object *transport, CommandSourceType cmdSource );
	/// (787500, E1) its commands wait now: it is locked, frozen, in the middle of its own step, or disabled
	Bool ra3CommandsWait() const;
	/// the call that came while they did, once they do not any more
	void ra3AnswerCall();
	/// it is down over them (68's 3004): it takes them in, however high that is
	static Bool ra3TakesBoarders( const Object *transport );
	Bool ra3HasPad() const;
	Bool ra3PadPosition( Coord3D *pos );
	void ra3ReleasePad();
	Bool ra3TryPad();
	static Bool ra3LandingQueueOn();
	Int ra3RequestLanding( Coord3D *point );
	void ra3LeaveLandingQueue();
	Object *ra3Airfield( Object *goal );
	/// (755010) that airfield takes this aircraft
	static Bool ra3FieldTakes( const Object *airfield, const Object *jet );
	Bool friend_ra3CirclesForAttack() const { return getRA3JetAIUpdateModuleData()->m_ra3CirclesForAttack; }
	Bool ra3Flying() const { return m_ra3Flying; }
	void ra3SetFlying( Bool flying );
	Bool ra3Hover( Coord3D *at ) const { if ( m_ra3Hover && at ) *at = m_ra3HoverPos; return m_ra3Hover; }
	void ra3SetHover( Bool on, const Coord3D *at ) { m_ra3Hover = on; if ( on && at ) m_ra3HoverPos = *at; }
	void ra3BeginBornRise( const Coord3D &at, Real top ) { m_ra3BornRise = TRUE; m_ra3BornRisePos = at; m_ra3BornRiseTop = top; }
	void ra3BornRiseStep();
	Bool ra3BornRiseHolds() const;
	LocomotorSetType friend_ra3DefaultLocomotorSet() const { return (LocomotorSetType)getRA3JetAIUpdateModuleData()->m_ra3DefaultLocomotorSet; }
	Real friend_getTakeoffDistForMaxLift() const { return getRA3JetAIUpdateModuleData()->m_takeoffDistForMaxLift; }
	Real friend_getMinHeight() const { return getRA3JetAIUpdateModuleData()->m_minHeight; }
	Real friend_getParkingOffset() const;
	Real friend_getRawParkingOffset() const { return getRA3JetAIUpdateModuleData()->m_parkingOffset; }
	UnsignedInt friend_getTakeoffPause() const { return getRA3JetAIUpdateModuleData()->m_takeoffPause; }
	void friend_setGoalPath( std::vector<Coord3D> *path ) { getStateMachine()->setGoalPath(path); }
	void friend_setTakeoffInProgress(Bool v) { setFlag(TAKEOFF_IN_PROGRESS, v); }
	void friend_setLandingInProgress(Bool v) { setFlag(LANDING_IN_PROGRESS, v); }
	void friend_setTaxiInProgress(Bool v) { setFlag(TAXI_IN_PROGRESS, v); }
	void friend_setUseSpecialReturnLoco(Bool v) { setFlag(USE_SPECIAL_RETURN_LOCO, v); }
	void friend_setAllowCircling(Bool v) { setFlag(ALLOW_CIRCLING, v); }
	const Coord3D &friend_getLandingPosForHelipadStuff() const { return m_landingPosForHelipadStuff; }
	void friend_enableAfterburners(Bool v);
	void friend_setAllowAirLoco(Bool a);
	void friend_ra3SetLandedHere();
	Bool friend_ra3TakingOff() const { return getFlag(TAKEOFF_IN_PROGRESS); }
	Bool friend_isTakeoffOrLandingInProgress() const
	{
		return (getFlag(TAKEOFF_IN_PROGRESS) || getFlag(LANDING_IN_PROGRESS));
	}
	void friend_addWaypointToGoalPath( const Coord3D &pos );
	AICommandType friend_getPendingCommandType() const;
	void friend_purgePendingCommand();

protected:
	virtual AIStateMachine *makeStateMachine() override;

	virtual void privateFollowPath( std::vector<Coord3D> *path, Object *ignoreObject, CommandSourceType cmdSource, Bool exitProduction ) override;
	virtual void privateFollowPathAppend( const Coord3D *pos, CommandSourceType cmdSource ) override;
	virtual void privateEnter( Object *obj, CommandSourceType cmdSource ) override;
	virtual void privateGetRepaired( Object *repairDepot, CommandSourceType cmdSource ) override;

	Bool ra3OrdersAtOnce() const;
	Bool ra3TakesStateItself( AICommandType cmd ) const;
	Bool ra3UpdateReturnToSource();
	Bool ra3WeaponsSpent() const;

	virtual Bool getTreatAsAircraftForLocoDistToGoal() const override;
	Bool isParkedAt(const Object *obj) const;
	Bool isOwn() const;
	Bool isOwnField() const;
	void engineSound();
	Bool ra3StaysDown( const AICommandParms *parms ) const;
	static Bool ra3IsFight( AICommandType cmd );
	static Bool ra3CommandsOf112();

	// RA3JetAIUpdateOld.inl's
	UpdateSleepTime updateOld();
	UpdateSleepTime ra3OldStep();
	void aiDoCommandOld( const AICommandParms *parms );
	void ra3DoCommandOld( const AICommandParms *parms );
	Object *ra3AirfieldOld();
	void setLocomotorGoalNoneOld();
	Bool getSneakyTargetingOffsetOld( Coord3D *offset ) const;
	Bool isAllowedToMoveAwayFromUnitOld() const;
	void leaveHangarOld( Object *ignoreObject, CommandSourceType cmdSource );
	Bool chooseLocomotorSetOld( LocomotorSetType wst );
	void getProducerLocationOld();
	void privateGetRepairedOld( Object *repairDepot, CommandSourceType cmdSource );
	void privateEnterOld( Object *objectToEnter, CommandSourceType cmdSource );

private:
	enum FlagType
	{
		HAS_PENDING_COMMAND,
		ALLOW_AIR_LOCO,
		HAS_PRODUCER_LOCATION,
		TAKEOFF_IN_PROGRESS,
		LANDING_IN_PROGRESS,
		USE_SPECIAL_RETURN_LOCO,
		ALLOW_CIRCLING,
		ALLOW_INTERRUPT_AND_RESUME_OF_CUR_STATE_FOR_RELOAD,
		TAXI_IN_PROGRESS
	};

	Coord3D m_producerLocation;
	AICommandParmsStorage m_mostRecentCommand;
	AudioEventRTS m_afterburnerSound;
	UnsignedInt m_attackLocoExpireFrame = 0;
	UnsignedInt m_attackersMissExpireFrame = 0;
	UnsignedInt m_returnToBaseFrame = 0;
	Int m_flags = 0;
	Coord3D m_landingPosForHelipadStuff;
	Bool m_enginesOn = TRUE;
	ObjectID m_ra3ReturnTo = INVALID_ID;
	Bool m_ra3Returning = FALSE;
	ObjectID m_ra3LandedAt = INVALID_ID;	///< (+1344) the airfield it came down at last
	ObjectID m_ra3Field = INVALID_ID;		///< the airfield its 54 goes to, or went to last
	ObjectID m_ra3CalledBy = INVALID_ID;	///< the passenger whose call waits (the last command wins, as the kept ones)
	CommandSourceType m_ra3CalledSource = CMD_FROM_AI;
	Bool m_ra3AttackPending = FALSE;
	ObjectID m_ra3AttackVictim = INVALID_ID;
	Coord3D m_ra3AttackPos;
	CommandSourceType m_ra3AttackSource = CMD_FROM_AI;
	Bool m_ra3LandedHere = FALSE;
	Bool m_ra3Flying = FALSE;
	Bool m_ra3Hover = FALSE;
	Coord3D m_ra3HoverPos;
	Bool m_ra3BornRise = FALSE;
	Coord3D m_ra3BornRisePos;
	Real m_ra3BornRiseTop = 0.0f;

	void getProducerLocation();
	void doLandingCommand(Object *airfield, CommandSourceType cmdSource);
	Bool getFlag(FlagType f) const;
	void setFlag(FlagType f, Bool v);
};
