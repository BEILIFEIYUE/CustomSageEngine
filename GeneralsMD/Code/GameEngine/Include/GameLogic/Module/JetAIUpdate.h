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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// JetAIUpdate.h //////////
// Author: Steven Johnson, June 2002

#pragma once

#include "Common/STLTypedefs.h"
#include "Common/GameMemory.h"
#include "GameLogic/AIStateMachine.h"
#include "GameLogic/Module/AIUpdate.h"


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------


//-------------------------------------------------------------------------------------------------
class JetAIUpdateModuleData : public AIUpdateModuleData
{
public:
	Real										m_outOfAmmoDamagePerSecond;				/**< amount of damage to take per SEC (not per frame) when out of ammo
																																	note that it's expressed as a percent of max health, not an absolute */
	Real										m_takeoffDistForMaxLift;					///< percent of distance from start (100%) to end (0%) that gives us max lift. Higher value lifts off sooner.
	Real										m_minHeight;											///< how far off the ground to lift the drawable when taxiing
	Real										m_parkingOffset;									///< tweaking the park loc
	Real										m_sneakyOffsetWhenAttacking;			///< our sneaky offset when attacking (or zero)
	Bool										m_keepsParkingSpaceWhenAirborne;	///< if t, keeps its parking space reservation even when airborne
	Bool										m_needsRunway;										///< if t, needs runways to takeoff/land
	UnsignedInt							m_takeoffPause;										///< pre-takeoff pause
	LocomotorSetType				m_attackingLoco;									///< custom attacking loco
	LocomotorSetType				m_returningLoco;									///< custom return-for-ammo loco
	UnsignedInt							m_attackLocoPersistTime;					///< if we have a custom attack loco, it persists for this long after attack is done
	UnsignedInt							m_attackersMissPersistTime;				///< how long after our attack we continue immunity
	UnsignedInt							m_lockonTime;											///< time it takes for someone to lock-on to us.
	AsciiString							m_lockonCursor;										///< template used for lockon.
	Real										m_lockonInitialDist;							///< how far away the lockon cursor starts.
	Real										m_lockonFreq;
	Real										m_lockonAngleSpin;								///< how many times to spin around it
	Real										m_lockonBlinky;
	UnsignedInt							m_returnToBaseIdleTime;						///< if we're idle for this long, return to base
	Bool										m_ra3ReturnToBaseWhenVictimDead;	///< OpenCNC (Red Alert 3, R6.6): back to its airfield once its victim is dead, without a runway too
	Bool										m_ra3TransportHelicopter;	///< OpenCNC (Red Alert 3, R6.6): it lands where it is to take in and let out passengers (the Twinblade)
	Bool										m_ra3CirclesForAttack;		///< OpenCNC (Red Alert 3, R6.10 (2)): it comes round again when it cannot aim at its target (the leeched drone)
	Int											m_ra3DefaultLocomotorSet;	///< OpenCNC (rules 4, F10; round 24 B A2): Red Alert 3's DefaultLocomotorSet (a LocomotorSetType; NORMAL when not given)

	JetAIUpdateModuleData();
	static void buildFieldParse(MultiIniFieldParse& p);
};

//-------------------------------------------------------------------------------------------------
class JetAIUpdate : public AIUpdateInterface
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( JetAIUpdate, "JetAIUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( JetAIUpdate, JetAIUpdateModuleData )

	virtual UpdateSleepTime update() override;

public:

	JetAIUpdate( Thing *thing, const ModuleData* moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void onObjectCreated() override;
	virtual void onDelete() override;

	virtual JetAIUpdate* getJetAIUpdate() override { return this; }
	virtual const JetAIUpdate* getJetAIUpdate() const override { return this; }

 	virtual void aiDoCommand(const AICommandParms* parms) override;
	virtual Bool chooseLocomotorSet(LocomotorSetType wst) override;
	virtual void setLocomotorGoalNone() override;
	virtual Bool isIdle() const override;
	virtual Bool isTaxiingToParking() const override; //only applies to jets interacting with runways.
	virtual Bool isReloading() const;

	virtual Bool isAllowedToMoveAwayFromUnit() const override;
	virtual Bool getSneakyTargetingOffset(Coord3D* offset) const override;
	virtual void addTargeter(ObjectID id, Bool add) override;
	virtual Bool isTemporarilyPreventingAimSuccess() const override;
	virtual Bool isDoingGroundMovement() const override;
	virtual void notifyVictimIsDead() override;
	virtual Bool isOutOfSpecialReloadAmmo() const;
	virtual AIFreeToExitType getAiFreeToExit(const Object* exiter) const override;

	/// OpenCNC (Red Alert 3, R6.6): made by an OCL to come back to its source (RETURN_TO_SOURCE: the Aircraft carrier's
	/// drones): once it has nothing to do or its weapons are spent, it flies back over its source and goes in
	void ra3SetReturnTo(ObjectID source) { m_ra3ReturnTo = source; m_ra3Returning = FALSE; }
	/// OpenCNC (Red Alert 3, R6.6): made by an OCL to attack (ISSUE_ATTACK_AFTER_CREATION): the object, or else the
	/// place, at its first update (when its weapons are there), as its maker was told to (cmdSource: a player's order
	/// lets it attack what is not attacked by itself, a structure)
	/// OpenCNC (Red Alert 3, R6.6): back to its airfield, to land there (the aircraft's return button, the airfield's
	/// recall); nothing when it is not flying
	void ra3ReturnToBase();
	void ra3SetAttackAfterCreation(ObjectID victim, const Coord3D &pos, CommandSourceType cmdSource)
	{
		m_ra3AttackVictim = victim; m_ra3AttackPos = pos; m_ra3AttackSource = cmdSource; m_ra3AttackPending = TRUE;
	}

	const Coord3D* friend_getProducerLocation() const { return &m_producerLocation; }
	/// OpenCNC (rules 4, SM-14 1007) its producer location and parked start (getProducerLocation) now, not at its first update:
	/// a Red Alert 3 airfield enters its 1007 as it is made (ParkingPlaceBehavior::exitObjectViaDoor)
	void ra3TakeProducerLocation() { getProducerLocation(); }
	/// OpenCNC (rules 4, E168 12-06, FIRSTMODULE) taking the object over from its other AI module (AIUpdateInterface::ra3SwapTo): Generals'
	/// producer look first (ALLOW_AIR_LOCO on with no parking place: the Sea-wing's), as its first command or update would
	virtual void ra3TakingOver() override { getProducerLocation(); }
	/// OpenCNC (rules 4, T38-14; IDA round 38 R38-18 / round 35 R35-33, E1: command 61 -> 796E70, whose jets' branch
	/// (vt+0x1CC) goes to 54) entering its airfield as it is made (ParkingPlaceBehavior::exitObjectViaDoor): doLandingCommand
	/// itself, not through aiDoCommand (Generals' rule there ignores an enter of the airfield it is parked at). TRUE: its
	/// machine went on (its pad there reserved, RETURNING_FOR_LANDING = the native 54)
	Bool ra3EnterAtExit( Object *airfield );
	Real friend_getOutOfAmmoDamagePerSecond() const { return getJetAIUpdateModuleData()->m_outOfAmmoDamagePerSecond; }
	Bool friend_keepsParkingSpaceWhenAirborne() const { return getJetAIUpdateModuleData()->m_keepsParkingSpaceWhenAirborne; }
	Bool friend_needsRunway() const { return getJetAIUpdateModuleData()->m_needsRunway; }
	/// OpenCNC (R11.1 (2)): in its place at its airfield, not taking off or landing (Red Alert 3's PARKED_AT_AIRFIELD)
	Bool ra3ParkedAtAirfield() const;
	/// OpenCNC (rules 4, F10): its own states (JetAIStateType, JetAIUpdate.cpp) as Red Alert 3's aircraft machine
	/// (RA3FsmTable.cpp, SageFsm) has them, the same numbers
	enum RA3JetState
	{
		RA3_JET_TAXI_FROM_HANGAR = 1001, RA3_JET_TAKING_OFF_AWAIT_CLEARANCE, RA3_JET_TAXI_TO_TAKEOFF, RA3_JET_PAUSE_BEFORE_TAKEOFF,
		RA3_JET_TAKING_OFF, RA3_JET_LANDING_AWAIT_CLEARANCE, RA3_JET_LANDING, RA3_JET_TAXI_FROM_LANDING,
		RA3_JET_ORIENT_FOR_PARKING_PLACE, RA3_JET_RELOAD_AMMO, RA3_JET_RETURNING_FOR_LANDING, RA3_JET_RETURN_TO_DEAD_AIRFIELD,
		RA3_JET_CIRCLING_DEAD_AIRFIELD, RA3_JET_LAND_HERE
	};
	/// (F10) one of those states as HeliAIStateMachine makes it, for that machine (nullptr: not one of its states)
	static State *ra3MakeGeneralsState( StateMachine *machine, Int jetState );
	/// (F10, the original's test16-5,6) Red Alert 3's own take-off (TAKING_OFF), turn over the pad
	/// (ORIENT_FOR_PARKING_PLACE) and landing (LANDING) for that machine; nullptr: another state, or its _OLD switch on
	static State *ra3MakeT16State( StateMachine *machine, Int jetState );
	/// (F10) a pad kept for it at its airfield (ParkingPlaceBehavior's reservation; produced at a helipad: its airfield)
	Bool ra3HasPad() const;
	/// (F10) where it lands at its airfield (the pad kept, reserved again as JetOrHeliReturnForLandingState does; at a
	/// helipad its landing place); false: none (pos as it was)
	Bool ra3PadPosition( Coord3D *pos );
	/// (rules 4, R38-11 (2): 7F38B0's 7F3904 -> 7632D0) the pad it holds at its airfield (its producer's) let go; none
	/// held: nothing (GGC_RA3_PAD_KEPT_OLD, RA3FsmTable's 54)
	void ra3ReleasePad();
	/// (rules 4, R38-11 (2), STAND-IN for 763790's landing queue: the coordinator 11-23) its 1009 waiting for a pad: the
	/// first free pad at its airfield reserved for it, if there is one; true: it has one (made at a helipad: false)
	Bool ra3TryPad();
	/// OpenCNC (rules 4, PD-2; IDA round 39 B R39B-15, E1 + E2: 763790, 7F3A40, 7DEE00, 7B1590, 74C5F0) the original's
	/// landing queue at its airfield (ParkingPlaceBehavior::ra3RequestLanding / ra3LeaveLandingQueue and its update): on in
	/// a rules-4 game unless GGC_RA3_PAD_KEPT_OLD=1 or GGC_RA3_LANDING_QUEUE_OLD=1 (then ra3TryPad's STAND-IN, as before)
	static Bool ra3LandingQueueOn();
	/// (PD-2: 1020's enter 7F3830 -> 763790) 1: cleared (a pad reserved, *point on it, status 171 on); 0: queued (*point
	/// its airfield's place +- QueueDistance); -1: no airfield with a ParkingPlaceBehavior, or made at a helipad
	Int ra3RequestLanding( Coord3D *point );
	/// (PD-2: 54's exit 7F38B0 -> 74C5F0) out of its airfield's landing queue
	void ra3LeaveLandingQueue();
	/// (F10) its airfield: its producer's, else (gone) a suitable one, then its producer, as JetOrHeliReturnForLandingState
	/// finds one; nullptr: none
	Object *ra3Airfield();
	Bool friend_ra3CirclesForAttack() const { return getJetAIUpdateModuleData()->m_ra3CirclesForAttack; }
	/// (F10, round 24 B A1) Red Alert 3's FLYING as its 1002 / 1010 keep it (8006A0 / 7F3980: set as a take-off is done;
	/// 800350: cleared as a landing begins), not its height; false when made (round 25 B 25.4.5: only 1002 / 1010 write
	/// FLYING, the spawner does not, determined). Its model condition FLYING with it
	Bool ra3Flying() const { return m_ra3Flying; }
	void ra3SetFlying( Bool flying );
	/// (rules 4, S-E2b = SM-13 W-3d; r28 C, E1: 8007F0 -> 7F3980 -> AI vt+608, AI+548 = 2 at the take-off's top; 812C80 /
	/// 8009F0 do not clear it, r34 E R34-46 (6)) the hover after a take-off on the winged mover: set as the take-off is done
	/// (RA3FsmTable's 1002), ended by the AI's next path, explicit point or angle (vt+604 / +608 / +616); while on, the
	/// hold (Locomotor::maintainCurrentPositionWings) keeps it at the point instead of circling
	Bool ra3Hover( Coord3D *at ) const { if ( m_ra3Hover && at ) *at = m_ra3HoverPos; return m_ra3Hover; }
	void ra3SetHover( Bool on, const Coord3D *at ) { m_ra3Hover = on; if ( on && at ) m_ra3HoverPos = *at; }
	/// (S-E2b W-3d; test18-1 f7153-f7172, E2) a drone its master made rises straight up from where it is made to its top
	/// (ra3BornRiseStep, each frame), then is FLYING and hovers there
	void ra3BeginBornRise( const Coord3D &at, Real top ) { m_ra3BornRise = TRUE; m_ra3BornRisePos = at; m_ra3BornRiseTop = top; }
	void ra3BornRiseStep();
	/// (S-E2b W-3d; r36 candidate 11, STAND-IN) GGC_RA3_W_RISE_ACQUIRE_OFF=1 and the birth rise on: orders wait till its top
	/// (aiDoCommand) and it looks round for nothing (ra3NoAutoAcquireFor); unset: false (an order ends the rise)
	Bool ra3BornRiseHolds() const;
	/// (F10, round 24 B A2) the locomotor set its take-off and landing take (8006A0 / 800350: the AI's DefaultLocomotorSet)
	LocomotorSetType friend_ra3DefaultLocomotorSet() const { return (LocomotorSetType)getJetAIUpdateModuleData()->m_ra3DefaultLocomotorSet; }
	Real friend_getTakeoffDistForMaxLift() const { return getJetAIUpdateModuleData()->m_takeoffDistForMaxLift; }
	Real friend_getMinHeight() const { return getJetAIUpdateModuleData()->m_minHeight; }
	Real friend_getParkingOffset() const { return getJetAIUpdateModuleData()->m_parkingOffset; }
	UnsignedInt friend_getTakeoffPause() const { return getJetAIUpdateModuleData()->m_takeoffPause; }
	void friend_setGoalPath( std::vector<Coord3D>* path ) { getStateMachine()->setGoalPath(path); }
	void friend_setTakeoffInProgress(Bool v) { setFlag(TAKEOFF_IN_PROGRESS, v); }
	void friend_setLandingInProgress(Bool v) { setFlag(LANDING_IN_PROGRESS, v); }
	void friend_setTaxiInProgress(Bool v) { setFlag(TAXI_IN_PROGRESS, v); }
	void friend_setUseSpecialReturnLoco(Bool v) { setFlag(USE_SPECIAL_RETURN_LOCO, v); }
	void friend_setAllowCircling(Bool v) { setFlag(ALLOW_CIRCLING, v); }
	const Coord3D& friend_getLandingPosForHelipadStuff() const { return m_landingPosForHelipadStuff; }
	void friend_enableAfterburners(Bool v);
	void friend_setAllowAirLoco(Bool a);
	void friend_ra3SetLandedHere();
	/// OpenCNC (rules 4, E247 12-13, TAKEOFF_FACE) in 1002, the take-off (RA3AirVerticalState / HeliTakeoffOrLandingState going up)
	Bool friend_ra3TakingOff() const { return getFlag(TAKEOFF_IN_PROGRESS); }
	Bool friend_isTakeoffOrLandingInProgress() const
	{
		return (getFlag(TAKEOFF_IN_PROGRESS) || getFlag(LANDING_IN_PROGRESS));
	}
	void friend_addWaypointToGoalPath( const Coord3D &pos );
	AICommandType friend_getPendingCommandType() const;
	void friend_purgePendingCommand();

protected:

	virtual AIStateMachine* makeStateMachine() override;

	virtual void privateFollowPath( std::vector<Coord3D>* path, Object *ignoreObject, CommandSourceType cmdSource, Bool exitProduction ) override;///< follow the path defined by the given array of points
	virtual void privateFollowPathAppend( const Coord3D *pos, CommandSourceType cmdSource ) override;
	virtual void privateEnter( Object *obj, CommandSourceType cmdSource ) override;							///< enter the given object
	virtual void privateGetRepaired( Object *repairDepot, CommandSourceType cmdSource ) override;///< get repaired at repair depot

	void pruneDeadTargeters();
	Bool ra3UpdateReturnToSource();	///< OpenCNC (R6.6): true when it went in
	Bool ra3WeaponsSpent() const;
	void positionLockon();

	virtual Bool getTreatAsAircraftForLocoDistToGoal() const override;
	Bool isParkedAt(const Object* obj) const;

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

	Coord3D									m_producerLocation;		///< remember this, so that if our producer dies, we have a place to circle aimlessly
	AICommandParmsStorage		m_mostRecentCommand;
	AudioEventRTS						m_afterburnerSound;		///< Sound when afterburners on
	UnsignedInt							m_attackLocoExpireFrame;
	UnsignedInt							m_attackersMissExpireFrame;
	UnsignedInt							m_returnToBaseFrame;	///< if nonzero, return to base at this frame when we are idle, even if not out of ammo
	std::list<ObjectID>			m_targetedBy;					///< object(s) currently targeting us, if any
	UnsignedInt							m_untargetableExpireFrame;
	Drawable*								m_lockonDrawable;
	Int											m_flags;
	Coord3D									m_landingPosForHelipadStuff;
	Bool										m_enginesOn;					///<
	ObjectID								m_ra3ReturnTo;				///< OpenCNC (Red Alert 3, R6.6): the source it comes back to, or INVALID_ID
	Bool										m_ra3Returning;				///< OpenCNC (Red Alert 3, R6.6): on its way back
	Bool										m_ra3AttackPending;		///< OpenCNC (Red Alert 3, R6.6): to attack at its first update
	ObjectID								m_ra3AttackVictim;
	Coord3D									m_ra3AttackPos;
	CommandSourceType				m_ra3AttackSource;
	Bool										m_ra3LandedHere;			///< OpenCNC (Red Alert 3, R6.6): a transport helicopter landed where it was (for its passengers)
	Bool										m_ra3Flying;					///< OpenCNC (rules 4, F10; round 24 B A1): see ra3Flying
	Bool										m_ra3Hover;					///< OpenCNC (rules 4, S-E2b W-3d): see ra3Hover
	Coord3D									m_ra3HoverPos;
	Bool										m_ra3BornRise;				///< OpenCNC (rules 4, S-E2b W-3d): see ra3BeginBornRise
	Coord3D									m_ra3BornRisePos;
	Real										m_ra3BornRiseTop;

	void getProducerLocation();
	void buildLockonDrawableIfNecessary();
	void doLandingCommand(Object *airfield, CommandSourceType cmdSource);
	Bool getFlag(FlagType f) const;
	void setFlag(FlagType f, Bool v);
};
