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
// RA3AIUpdateInterface.h -- Standalone 1:1 RA3 AIUpdate module (AIUpdate.xsd,
// retail hash 0x99FA55D1), completely decoupled from Zero Hour AIUpdate.h.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/RA3LocomotorSet.h"
#include "GameLogic/RA3LocomotorTemplate.h"
#include "GameLogic/RA3PathGrid.h"
#include "GameLogic/RA3Push.h"
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include <memory>
#include <vector>

class RA3JetAIUpdate;
class RA3Mover;
class RA3SpecialPowerTemplate;
class RA3TargetRecord;
class RA3TurretAI;

//-------------------------------------------------------------------------------------------------
class RA3AIUpdateModuleData : public AIUpdateModuleData
{
public:
	virtual TurretAIData *newTurretData() const override;
	Real m_ra3IdleScanDelay;
	Real m_ra3ReacquireDelay;
	Real m_ra3StartupDelay;
	/// its own UnitAITargetChooserData's three (the ones above are the soonest of its and its turrets'); below 0: the same as those
	Real m_ra3OwnIdleScanDelay = -1.0f;
	Real m_ra3OwnReacquireDelay = -1.0f;
	Real m_ra3OwnStartupDelay = -1.0f;
	Real m_ra3SympathyRange;
	Bool m_ra3CanPickDynamicTargets;
	UnsignedInt m_ra3CanPickDynamicTargetType;
	Bool m_ra3CanAutoAcquireNonAutoAcquirable;
	Bool m_ra3FirstAIModule;
	Bool m_ra3RotateToTarget;
	Bool m_ra3NoChooser;
	Bool m_ra3CanChaseAttack = TRUE;
	Bool m_ra3CheckVisionRange = FALSE;
	Bool m_ra3CanOnlyAttackTargetsInFront = FALSE;
	Real m_ra3ComboLocoAttackDistance = 80.0f;
	Real m_ra3StopChaseDistance = 500.0f;
	Int m_ra3MaxCombineChildren = 1;	///< (5D82DC) how many may be one with it (the schema's 1)
	AsciiString m_ra3CompareList;
	struct RA3VisionRangeRule
	{
		Real mult = 1.0f;
		WeaponObjectFilter filter;
	};
	std::vector<RA3VisionRangeRule> m_ra3VisionRules;
	DisabledMaskType m_ra3WeaponSetActiveMask;
	Bool m_ra3WeaponSetActiveWhileBusy = FALSE;
	Bool m_ra3HasWeaponSetActiveSpec = FALSE;
	Int m_ra3DefaultLocomotorSet = LOCOMOTORSET_NORMAL;
	RA3LocomotorSetTemplateMap m_ra3LocomotorSets;

	RA3AIUpdateModuleData();

	virtual Bool isAdditionalAiModuleData() const override { return m_ra3FirstAIModule; }
	const RA3LocomotorSetTemplateVector *findRA3LocomotorSetVector(LocomotorSetType t) const;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseRA3LocomotorSet(INI *ini, void *instance, void *store, const void *userData);
	static void parseRA3WeaponSetActive(INI *ini, void *instance, void *store, const void *userData);
	static void parseRA3VisionRule(INI *ini, void *instance, void *store, const void *userData);
};

//-------------------------------------------------------------------------------------------------
class RA3AIUpdateInterface : public AIUpdateInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3AIUpdateInterface, "RA3AIUpdateInterface" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3AIUpdateInterface, RA3AIUpdateModuleData )

public:
	RA3AIUpdateInterface( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3AIUpdateInterface *fromAI( AIUpdateInterface *ai )
	{
		return ( ai != nullptr && ai->hasExtendedAI() ) ? static_cast<RA3AIUpdateInterface *>( ai ) : nullptr;
	}
	static const RA3AIUpdateInterface *fromAI( const AIUpdateInterface *ai )
	{
		return ( ai != nullptr && ai->hasExtendedAI() ) ? static_cast<const RA3AIUpdateInterface *>( ai ) : nullptr;
	}
	static RA3AIUpdateInterface *of( Object *obj )
	{
		return obj != nullptr ? fromAI( obj->getAI() ) : nullptr;
	}
	static const RA3AIUpdateInterface *of( const Object *obj )
	{
		return obj != nullptr ? fromAI( obj->getAI() ) : nullptr;
	}

	/// (AI command 52; Command & Conquer 3 1.9: 61D4E6) it moves there, off the map too, and is taken away
	void moveToAndDelete( const Coord3D &to, CommandSourceType cmdSource );

	virtual RA3JetAIUpdate *getRA3JetAIUpdate() { return nullptr; }
	virtual const RA3JetAIUpdate *getRA3JetAIUpdate() const { return nullptr; }

	virtual void onObjectCreated() override;
	virtual void onDelete() override;

	virtual Bool processCollision( PhysicsBehavior *physics, Object *other ) override;
	virtual UpdateSleepTime update() override;
	virtual void aiDoCommand(const AICommandParms *parms) override;
	void ra3EngagedStep( UpdateSleepTime &subMachineSleep );		///< 7215B0

	virtual SupplyTruckAIInterface *getSupplyTruckAIInterface() override;
	virtual const SupplyTruckAIInterface *getSupplyTruckAIInterface() const override;
	virtual void doPathfind( PathfindServicesInterface *pathfinder ) override;
	virtual void requestPath( Coord3D *destination, Bool isGoalDestination, Bool mayAdjustDestination = TRUE ) override;
	virtual void destroyPath() override;
	virtual Bool isPathAvailable( const Coord3D *destination ) const override;
	virtual Bool isMovingAwayFrom( Object *obj ) const override;
	virtual void friend_startingMove() override;
	virtual void friend_endingMove() override;
	virtual const Coord3D *getCurrentVictimPos() const override;
	virtual void wakeUpAndAttemptToTarget() override;
	virtual void resetNextMoodCheckTime() override;
	virtual Object *getNextMoodTarget( Bool calledByAI, Bool calledDuringIdle, Real customScanRadius = 0.0f, PartitionFilter *extraFilter = nullptr ) override;
	virtual Bool canAutoAcquireWhileStealthed() const override;

	// the rest (05): the target, the attitude, the stance, what it is doing (RA3AIUpdateRest.cpp)
	virtual Bool isIdle() const override;
	virtual Bool isAttacking() const override;
	virtual Bool isBusy() const override;
	virtual Bool isClearingMines() const override;
	virtual Object *getEnterTarget() override;
	virtual void friend_notifyStateMachineChanged() override;
	virtual void markAsDead() override;
	virtual Object *checkForCrateToPickup() override;
	virtual void setCurrentVictim( const Object *victim ) override;
	virtual Object *getCurrentVictim() const override;
	virtual void setNextMoodCheckTime( UnsignedInt frame ) override;
	virtual UnsignedInt getMoodMatrixValue() const override;
	virtual UnsignedInt getMoodMatrixActionAdjustment( MoodMatrixAction action ) const override;
	virtual void setAttitude( AttitudeType attitude ) override;
	enum UnitStance { UNIT_STANCE_GUARD, UNIT_STANCE_AGGRESSIVE, UNIT_STANCE_HOLD_POSITION, UNIT_STANCE_HOLD_FIRE, UNIT_STANCE_COUNT };
	static Int unitStanceByName( const char *name );
	static const char *unitStanceName( Int stance );
	void setUnitStance( Int stance );
	Bool setUnitStance( const char *stance );
	Int getUnitStance() const { return m_unitStance; }
	Bool isHoldFireStance() const { return m_unitStance == UNIT_STANCE_HOLD_FIRE; }
protected:
	virtual AttitudeType getAttitude() const override;
	virtual void setLastCommandSource( CommandSourceType source ) override;
public:
	// the rest (05) end

	// Standalone 1:1 RA3 locomotor set & current locomotor
	const RA3LocomotorSet &getRA3LocomotorSet() const { return m_ra3LocomotorSet; }
	RA3LocomotorSet &friend_getRA3LocomotorSet() { return m_ra3LocomotorSet; }
	const RA3Locomotor *getRA3CurLocomotor() const { return m_ra3CurLocomotor; }
	/// (Command & Conquer 3, 63EC5F) how far it has yet to go where it is sent directly (setLocomotorGoalPositionExplicit): a
	/// squad's member as far as its squad, so that it does not brake for its next place. 0: it is as good as there
	void setExplicitGoalDistance( Real distance ) { m_explicitGoalDistance = distance; }
	RA3Locomotor *getRA3CurLocomotor() { return m_ra3CurLocomotor; }

	virtual LocomotorSurfaceTypeMask getLocomotorSetValidSurfaces() const override { return m_ra3LocomotorSet.getValidSurfaces(); }
	virtual Bool isLocomotorSetDownhillOnly() const override { return m_ra3LocomotorSet.isDownhillOnly(); }
	virtual Bool hasCurLocomotor() const override { return m_ra3CurLocomotor != nullptr; }
	virtual Real getCurLocomotorSpeed() const override;
	virtual Real getCurLocomotorMaxSpeedForCondition(BodyDamageType condition) const override;
	virtual Real getCurLocomotorMinSpeed() const override;
	virtual Real getCurLocomotorPreferredHeight() const override;
	virtual Real getCurLocomotorCloseEnoughDist() const override;
	virtual void setCurLocomotorCloseEnoughDist(Real dist) override;
	virtual Bool isCurLocomotorCloseEnoughDist3D() const override;
	virtual LocomotorSurfaceTypeMask getCurLocomotorLegalSurfaces() const override;
	virtual LocomotorAppearance getCurLocomotorAppearance() const override;
	virtual LocomotorPriority getCurLocomotorMovePriority() const override;
	virtual Real getCurLocomotorWanderWidthFactor() const override;
	virtual Real getCurLocomotorWanderAboutPointRadius() const override;
	virtual Real calcCurLocomotorMinTurnRadius(BodyDamageType condition, Real *timeToTravelThatDist) const override;
	virtual UnsignedInt getCurLocomotorResubmergeDelay() const override;
	virtual Bool isCurLocomotorUltraAccurate() const override;
	virtual void setCurLocomotorUltraAccurate(Bool u) override;
	virtual void setCurLocomotorUsePreciseZPos(Bool u) override;
	virtual void setCurLocomotorAllowInvalidPosition(Bool allow) override;
	virtual void setCurLocomotorNoSlowDownAsApproachingDest(Bool u) override;
	virtual Bool isCurLocomotorMovingBackwards() const override;
	virtual void startCurLocomotorMove() override;
	virtual Bool hasLocomotorForSurface(LocomotorSurfaceType surfaceType) override;
	virtual Bool chooseLocomotorSet(LocomotorSetType wst) override;

	// Turret & weapon slot targeting
	const RA3TurretAI *ra3SlotTurretFor(WeaponSlotType wslot) const;
	const RA3TurretAI *ra3TurretOf(WhichTurretType which) const;	///< (RA3TurretAI.cpp) nullptr: none there
	Bool isTurretRA3Busy(WhichTurretType tur) const;
	Bool isTurretRA3InArc(WhichTurretType tur, Real bodyAngle) const;
	Bool ra3TurretForcesBodyRotate(WhichTurretType tur) const;
	Bool ra3WeaponSetAllowsDisabled() const;
	static Bool rauTurretArcForceOn();
	static Bool ra3ObjectWeaponSetAllowsDisabled(const Object *obj);
	Bool ra3HasSlotTurretFor(WeaponSlotType wslot) const;
	Bool ra3SlotTurretAimedAt(WeaponSlotType wslot, const Object *victim) const;
	Bool ra3MainTurretSlotAimedAt(WeaponSlotType wslot, const Object *victim) const;
	Bool ra3SlotTurretAimedAtPos(WeaponSlotType wslot, const Coord3D *pos) const;
	void ra3SetSlotTurretTargets(Object *victim, Bool forceAttacking);
	void ra3SetSlotTurretTargetPositions(const Coord3D *pos);
	Bool ra3AnyTurretInArc(Real bodyAngle) const;
	Bool ra3RotateToTargetOn() const;
	static Bool ra3AimHeldSlotOn();
	WhichTurretType ra3HeldSlotTurret(WeaponSlotType *wslot) const;
	/// (6FB750) the first of its weapon slots, by their IDs, whose weapon in use has a target: that weapon's place, and its turret (none: a hardpoint's)
	Bool ra3FirstSlotWithTarget( WeaponSlotType &slot, WhichTurretType &turret ) const;
	WhichTurretType ra3TurretOfSlot( WeaponSlotType slot ) const;	///< the turret that slot's weapons are on; TURRET_INVALID: none
	static Bool ra3SlotsByTargetOn();		///< GGC_RA3_HELD_BY_RECORD_OLD unset
	Bool ra3TurretHoldsTarget(WhichTurretType tur) const;
	Bool ra3TurretDroppedFor(WeaponSlotType wslot) const;
	Bool ra3SlotTurretAngles(WeaponSlotType wslot, Real *angle, Real *pitch, Real *natural) const;
	Bool ra3GetTurretRotAndPitchBySlotId(Int slotId, Real *angle, Real *pitch) const;
	/// (6DBF20) how far the turret of that slot (0: the first) is drawn from its angle: RA3TurretAI::getHaltJiggle. Drawn only
	Real ra3TurretJiggle(Int slotId) const;
	Bool ra3TurretOnTurret(Int slotId) const;	///< (WeaponSlotHierarchicalTurret) that slot's turret stands on another
	Bool ra3HullCanPickDynamicTargets() const { return getRA3AIUpdateModuleData()->m_ra3CanPickDynamicTargets; }
	static Bool rauMultiTurretOn(const Object *obj);
	void ra3FireSlotTurretsOwn( Int onlySlot = 0, Bool othersRan = TRUE );		///< 0: every slot turret. othersRan: the unit's victim has been asked for
	Int ra3SlotOfTurret( Int turret ) const;				///< the number of the weapon slot it is of (0: none)
	static Int s_ra3OnlySlotTurret;
	static Bool ra3SlotBodyAimOn();

	// Pathfinding & move end
	Bool ra3LineNow();
	static Bool ra3LineNowOn();
	void ra3SetMoveEndKeep( Bool keep ) { m_ra3MoveEndKeep = keep; }
	/// (802FD0, 7F6D30: 70D440 and 6D9320) the cleanup of the move that ended has dropped its path and goal itself: what the next state gives stays
	void ra3MoveEndDropped() { m_ra3MoveEndDropped = TRUE; }
	static Bool ra3Move86DropsOn();	///< GGC_RA3_MOVE86_DROP_OLD unset, Red Alert 3's rules
	static Bool ra3MoveEndGoalOn();	///< GGC_RA3_MOVE_END_GOAL_OLD unset, Red Alert 3's rules
	/// (AI+496, E2: 0x551B90 writes 2, the end of a move 0x6D9320 writes 0, 0x6FE6E0 alone reads it) sent off a building's place.
	/// Not saved: after a load its path may be asked for once more
	Bool ra3SentAside() const { return m_ra3SentAside; }
	void ra3SetSentAside( Bool on ) { m_ra3SentAside = on; }
	void ra3MoveEndAs7F6D30();
	void ra3AbilityDropsKeptPath();
	void friend_ra3ForgetPathTime() { friend_forgetPathTime(); }
	Int ra3AirClaimN() const { return m_ra3AirClaimN; }
	void ra3SetAirClaimN( Int n ) { m_ra3AirClaimN = (UnsignedByte)n; }
	/// The cells it claims (the original's are the object's, +268): RA3PathGrid's alone to change. Not saved: claimed again after a load
	RA3PathUnitRec &ra3PathRec() { return m_ra3PathRec; }
	const RA3PathUnitRec &ra3PathRec() const { return m_ra3PathRec; }
	void setRA3PathAtOnce( Bool on ) { m_ra3PathAtOnce = on; }
	Bool ra3PathPartial() const { return m_ra3PathPartial; }
	static Bool rollsOnWaiting();	///< GGC_RA3_WAIT_ROLL_OLD unset, Red Alert 3's data
	void ra3MaybeExtendPath( Bool fromCursor = FALSE );
	void ra3PathStepped( Real speed );
	Bool ra3Cursor600On() const;
	Bool ra3ExtendQueued() const { return m_ra3Extending && m_waitingForPath; }
	void ra3DropExtend() { if (m_ra3Extending) { m_ra3Extending = FALSE; m_waitingForPath = FALSE; } m_ra3ExtendNow = FALSE; m_ra3PathPartial = FALSE; }
	Bool ra3RingExtendReady() const;
	void ra3RunRingExtend( PathfindServicesInterface *pathfinder );
	/// (6B3150, 6B3250, 6B3580: the request's +0x18; 68A720, E1) a path asked for begins where the unit was as it asked, not where it has got
	/// to when the search is made. (A path made longer begins where it is: 6B4830.) GGC_RA3_REQUEST_FROM_OLD=1: where it is, as before
	void ra3NoteRequest( Bool now );
	/// (76D5D0: the slot's +93; 830320, E1) an order an ability gives back is noted with whether its unit goes backwards then (its locomotor's flag 0x80,
	/// +164), and its next move begins backwards (status 50) once it is given. The original's bug, kept: 830220 leaves +93 as it was, so later orders
	/// that wait in the slot go by the last ability's. Not saved. GGC_RA3_GIVEBACK_REVERSE_OLD=1: as it goes when it is given, after it, as before
	Bool ra3GivesBackwards();
	const Coord3D *ra3PathFrom() const { return m_ra3FromRequest ? &m_ra3RequestedFrom : getObject()->getPosition(); }
	/// (786940, 7A9510: AI+0x190 > 0 is asked there, E1) somebody held it up as it asked. The same switch
	Bool ra3AskedHeldUp() const { return m_ra3FromRequest ? m_ra3RequestedHeldUp : m_ra3Push.blockCount > 0; }
	/// (6B3250, 6B3360, 6B3470, 6B3580: the request's +0x10; 68A720, E1) whom it looks past is fixed as it asks, and its path's extends look past the same one
	/// (6B4830 copies the request). While one of these lives, getIgnoredObstacleID tells him. GGC_RA3_REQUEST_IGNORE_OLD=1: whom it looks past as the search
	/// is made, as before
	class RA3AsAsked
	{
	public:
		RA3AsAsked( RA3AIUpdateInterface &ai, Bool longer );
		~RA3AsAsked() { end(); }
		void end();
	private:
		RA3AIUpdateInterface *m_ai;
	};
	/// a new path in hand: what its request had is the path's now
	void ra3NotePathRequest();
	/// (786940) asked for now, held up, with a path in hand and its goal's cell one it can be on (69BB70), it is type 5 that is asked for (6B3360)
	Bool ra3AsksWayBack() const;
	/// (AI+0x17C, E2: only a straight path writes the frame there, 7866A0; 7A96B0 alone reads it) GGC_RA3_PATH_STAMP_OLD=1: any path does, as before
	void ra3StampPath( Bool straight );
	/// (7F51E0, E1) a path that begins where the unit was as it asked (ra3PathFrom): its cursor to the piece the unit is at now
	void ra3CursorToPlace();
	/// GGC_RA3_REQUEST_STEPS_OLD=1: a request and its answer as before in what 7A9580, 70D310, 70D950 and 6B4830 have besides
	static Bool ra3RequestStepsOn();
	/// (70D310 -> 688AD0, E1) a locomotor that is to be exact: the last point of a new path is the very place asked for, put there once the path has its
	/// curve; a path made longer keeps its end. GGC_RA3_EXACT_END_OLD=1: before the curve, and of a path made longer too, as before
	static Bool ra3ExactEndLate();
	void ra3ExactEnd();
	/// (698960, 6D9200, 70D950, 6B4830, E1) an attack's path that ends short is made longer as any other's, by the ATTACK search from the path it has.
	/// GGC_RA3_ATTACK_EXTEND_OLD=1: not, as before
	static Bool ra3ExtendsAttacks();
	void ra3NoteAttackPath( const Coord3D &goal );
	/// (6B3470, 6ABD90, 6D9200) the path in hand is the SAFE search's; its way was cut: ring 1 makes it longer
	void ra3NoteSafePath( const Coord3D away[2], Real radius );
	void ra3ExtendAttackPath( PathfindServicesInterface *pathServices );	///< a SAFE search's too
	/// (6B4160, 70D310, E1) a request nobody waits for any more is searched for all the same, and its cells count; the answer is thrown away.
	/// Not one of type 5 (6B3360), which wants the path of then. GGC_RA3_DROPPED_SEARCH_OLD=1: not searched for, as before
	void ra3SearchDropped( PathfindServicesInterface *pathServices );
	/// (70CD00, E1) those on its way are asked to make room, unless nothing can lie in its way; a NO_COLLIDE one that is PATH_THROUGH_INFANTRY (a magnetic
	/// satellite's beam) asks too, which moveAllies looks at itself. GGC_RA3_NOCOLLIDE_SCAN_OLD=1: no NO_COLLIDE one, as before
	Bool ra3AsksRoom() const;
	/// (786C80, E1) the weapon in use, or the first slot's
	const Weapon *ra3AttackWeapon() const;
	/// (786C80, E1) where an attack's search is to look toward: the target's place at its layer's height (a bridge's nearer attack point), or the place told
	Coord3D ra3AttackPlace( const Object *victim, const Coord3D &place ) const;

	// Locomotor sets & active state
	void ra3WakeUpNow() { wakeAIUpNow(); }
	Bool ra3LocomotorSetWorksHere(LocomotorSetType set) const;
	Bool ra3SurfacesOfSet(LocomotorSetType set, LocomotorSurfaceTypeMask &surfaces, UnsignedInt &ra3Surfaces) const;	///< 796890: what that set goes on; FALSE: it has none
	Real ra3LocomotorSetCirclingRadius(LocomotorSetType set) const;
	Int ra3AimEnterSet();
	void ra3AimExitSet( Int kept );
	void applyRA3LocomotorState();
	void showLocomotorState();
	void setRA3ReverseMove(Bool on) { m_ra3ReverseMove = on; }
	Bool isRA3ReverseMove() const { return m_ra3ReverseMove; }
	void setRA3FinalFacing(Real angle) { m_ra3FinalFacing = angle; m_ra3HasFinalFacing = TRUE; }
	Bool getRA3FinalFacing(Real *angle) const { if (m_ra3HasFinalFacing && angle) *angle = m_ra3FinalFacing; return m_ra3HasFinalFacing; }
	void clearRA3FinalFacing() { m_ra3HasFinalFacing = FALSE; }
	/// (AI+468, written by 82AD10 and 82B180) the number of the last order it got with others (RA3GroupOrders, which saves it); 0: none
	UnsignedInt getRA3GroupOrder() const { return m_ra3GroupOrder; }
	void setRA3GroupOrder(UnsignedInt number) { m_ra3GroupOrder = number; }
	void ra3ClearMovingModelCondition();

	// Target chooser & scan timers
	/// (AI+1156) whom it fights. None without a UnitAITargetChooserData (7B71A0), nor with GGC_RA3_CHOOSER_OLD=1, nor in Command & Conquer 3's
	RA3TargetRecord *ra3TargetRecord() const;
	void ra3GuardFrom( const Coord3D &place );
	void ra3SetGuardPoint( const Coord3D &place ) { m_locationToGuard = place; }		///< (796840) that alone
	void ra3OpenTargetRecords( Bool always, Bool attackMoving );	///< 7053A0
	UnsignedInt ra3FirstUpdateFrame() const { return m_ra3ScanBase; }	///< (7B71A0) the frame after it was made
	void ra3ForgetLastTarget();		///< 6FC7C0: its own chooser and each turret's
	/// (6FC780) its chooser's target, else the first of its turrets' that has one
	Object *ra3ChosenTarget() const;
	Bool isAsleep() const { return getAttitude() == ATTITUDE_SLEEP; }
	Bool ra3ChooserData() const;
	Bool ra3ScanTimerOn() const;
	Bool ra3ReacquireDue();
	void ra3NoteScan();
	void ra3ScanDueNow();
	Bool ra3MayPickDynamic() const;
	Real getRA3SympathyRange() const;
	Bool ra3SympathyTarget() const { return m_ra3SympathyTarget; }
	void setRA3SympathyTarget( Bool on ) { m_ra3SympathyTarget = on; }
	void ra3SetUpScan();
	Bool ra3ScanMayRun() const;
	Bool ra3ScanFrozen();
	void ra3ScanFreezeEdge();
	Bool ra3TargetRecordsEdge();
	Bool ra3CanChaseAttack() const;
	Bool ra3CheckVisionRange() const { return getRA3AIUpdateModuleData()->m_ra3CheckVisionRange; }
	Bool ra3CanOnlyAttackTargetsInFront() const { return getRA3AIUpdateModuleData()->m_ra3CanOnlyAttackTargetsInFront; }
	Real getRA3ComboLocoAttackDistance() const { return getRA3AIUpdateModuleData()->m_ra3ComboLocoAttackDistance; }
	const AsciiString &getRA3CompareList() const { return getRA3AIUpdateModuleData()->m_ra3CompareList; }
	Real ra3VisionMultiplierFor( const Object *candidate ) const;
	void ra3SetActiveTurretScan( const RA3TurretAI *tur, Bool allowInAbility, const char *compareList )
	{
		m_ra3ActiveScanTurret = tur;
		m_ra3ActiveTurretAllowInAbility = allowInAbility;
		m_ra3ActiveTurretCompareList = compareList ? compareList : "";
	}
	const RA3TurretAI *ra3ActiveScanTurret() const { return m_ra3ActiveScanTurret; }
	const char *ra3ActiveCompareList() const
	{
		if ( m_ra3ActiveScanTurret != nullptr && !m_ra3ActiveTurretCompareList.isEmpty() )
			return m_ra3ActiveTurretCompareList.str();
		return getRA3AIUpdateModuleData()->m_ra3CompareList.str();
	}

	// Stances
	enum RA3Stance
	{
		RA3_STANCE_GUARD = UNIT_STANCE_GUARD,
		RA3_STANCE_AGGRESSIVE = UNIT_STANCE_AGGRESSIVE,
		RA3_STANCE_HOLD_POSITION = UNIT_STANCE_HOLD_POSITION,
		RA3_STANCE_HOLD_FIRE = UNIT_STANCE_HOLD_FIRE,
		RA3_STANCE_COUNT = UNIT_STANCE_COUNT
	};
	static Int ra3StanceByName(const char *name) { return unitStanceByName(name); }
	static const char *ra3StanceName(Int stance) { return unitStanceName(stance); }
	Bool setRA3Stance(const char *stance) { return setUnitStance(stance); }
	void setRA3Stance(Int stance) { setUnitStance(stance); }
	Int getRA3Stance() const { return getUnitStance(); }
	Bool isRA3HoldFire() const { return isHoldFireStance(); }
	/// (0x7223C0) guards the area, going back to `from` (nullptr: its middle)
	void guardArea( const PolygonTrigger *area, const Coord3D *from, GuardMode mode, CommandSourceType source );
	void ra3OrderStance(Int stance);
	void ra3NoAutoAcquireFor(UnsignedInt frames);	///< for the old way of picking targets alone (GGC_RA3_CHOOSER_OLD=1)
	/// (76CC20) that status for so many of its frames: on again at each of its updates till then, off at the first after it
	void ra3StatusFor( const char *status, UnsignedInt frames );
	static Bool ra3TimedStatusesOn();	///< GGC_RA3_AI_TIMED_STATUS_OLD=1: no such list
	void ra3ForgetShots();
	Bool ra3InFlightNow() const;
	void ra3OnThrown();
	static Bool ra3StancesOn();
	Bool ra3StancesApply() const;
	Bool ra3StanceRootNative() const;
	static Bool ra3MachineCreating();
	static void ra3BeginNewborn();		///< the root machines of those made since the last time go on
	static void ra3ForgetNewborn();
	static void ra3NoteNewborn( const Object *obj );

	// Mover & push / yield
	RA3Mover *getRA3Mover() const { return m_ra3Mover; }
	Real ra3LocomotorCurrentSpeed() const;
	Bool ra3LocomotorSpeedAbove( Real threshold ) const;
	Bool ra3WeaponSlotAllowsFireInAbility( WeaponSlotType wslot ) const;
	RA3Mover *ra3MoverForHold();
	static Bool ra3CirclePathOn( const Object *obj );
	RA3DisturbanceQueue &getRA3Disturbances() { return m_ra3Disturbances; }
	const RA3DisturbanceQueue &getRA3Disturbances() const { return m_ra3Disturbances; }
	RA3PushState &getRA3PushState() { return m_ra3Push; }
	const RA3PushState &getRA3PushState() const { return m_ra3Push; }
	void ra3SetDetourPath(Path *path);
	Bool ra3TakePathRebuild() { const Bool r = m_ra3Push.rebuildPath; m_ra3Push.rebuildPath = FALSE; return r; }
	Bool ra3PathRebuildPending() const { return m_ra3Push.rebuildPath; }
	/// (AI+412, 7B78D0) it takes no notice of what it meets for now: it has just come out of something (767E60)
	Bool ra3IgnoresCollisions() const { return m_ignoreCollisionsUntil > TheGameLogic->getFrame(); }
	/// 68C720: a path's length from its place nearest pos to its end
	static Real ra3ChainLeft( Path *path, const Coord3D &pos );
	Bool ra3YieldOn() const;
	Bool ra3YieldCandidate( const Object *requester ) const;
	static Bool ra3FootprintYieldOn();
	Bool ra3FindMoveAwayPath( Object *asker = nullptr );
	void ra3EndMoveOutOfTheWay();
	Bool ra3GivingWayTo( ObjectID id ) const;
	void ra3ForwardYield();
	StateMachine *ra3RootMachine() { return getRootStateMachine(); }
	/// (Uprising 0x57AF80: command 30) guards that object: the root's 80 UnitAIGuardObjectState (RA3FsmTable). FALSE: its machine has none
	Bool rauGuardObject( Object *guarded );
	/// (Uprising: AI vt+0x234 / 0x238, +0x7C) its place by the object it guards, turned with it
	const Coord3D &rauGuardOffset() const { return m_rauGuardOffset; }
	void setRAUGuardOffset( const Coord3D &offset ) { m_rauGuardOffset = offset; }
	/// (Uprising: AI vt+0x23C / 0x240, +0x88) how far from the object it guards it attacks
	Real rauGuardAttackRange() const { return m_rauGuardAttackRange; }
	void setRAUGuardAttackRange( Real range ) { m_rauGuardAttackRange = range; }
	const StateMachine *ra3RootMachine() const { return getRootStateMachine(); }
	void ra3MoverNewPath(Path *path);
	void doRA3MoverStep(Bool &blocked);
	Real ra3SpeedWanted() const;	///< (7DCFD0) its step's speed
	Bool isBridgeBrokenAhead() const;		///< (7D7BA0) on a bridge, 40 ahead on its path

	// Stored commands, dual-AI swap, busy/freeze, fire round, duplicate command filter
	UnsignedInt &ra3AimPermitFrame() { return m_ra3AimPermitFrame; }
	Bool &ra3AimFireOnEntry() { return m_ra3AimFireOnEntry; }
	void ra3StoreCommand();
	void ra3RestoreStoredCommand();
	void ra3HandOverCommand();
	static Bool ra3FirstModuleOn();
	void ra3GiveObjectsTimes( RA3AIUpdateInterface &to );
	Bool ra3IsFirstAIModule() const;
	void ra3SleepForGood();
	void ra3SetAsleep(Bool asleep);		///< (0x722700, 0x722730: +0x258 = -2) asleep: it takes no orders and is not updated until something wakes it
	virtual Bool isAllowedToRespondToAiCommands(const AICommandParms* parms) const override;
	void ra3BecomeObjectsAI();
	void ra3SwapTo( AIUpdateInterface *newAI, Int set );
	virtual void ra3TakingOver() { }
	Bool ra3GiveStoredNow();
	static Bool ra3GiveBackNowOn();
	static Bool ra3GiveBackRememberOn();
	static Bool ra3GiveBackSegmentOn();
	Bool ra3WakeForGiveBack();
	/// (76D5D0, 7DA034, E1) what an ability gives back is given out by the AI's update alone, before its machine
	static Bool ra3SlotWaitsForUpdate();
	static Bool ra3OneSlotOn();
	static Bool ra3MoveEndKeepPathOn();
	static Bool ra3AttackMoveMc153On();
	void ra3BusyFor( UnsignedInt frames );
	/// the last command it was given (AI+880) is one with nothing to give back: an ability's 85, a busy time's 45. type: what 6EFC50 remembers
	void ra3LastCommandIsNone( Int type );
	static Bool ra3ModuleLastOn();	///< GGC_RA3_MODULE_LASTCMD_OLD=1: a module's order is not its last command
	static Bool ra3IsCommand();		///< the order given now is one that goes through 787500
	void ra3StartBusy( UnsignedInt until );
	/// (727930) an ability holds it for a time; not a weapon that empties its clip (7AD5F0)
	Bool isHeldByAbility() const { return m_ra3BusyUntil != 0 && m_ra3BusyUntil != m_ra3BusyClipUntil; }
	void ra3NoteClipBusy( UnsignedInt until, Int slot );
	Bool ra3ClipFiresOn() const;
	void ra3NoteFiring( UnsignedInt until, Int slot );
	void ra3EndPreFireFiring( Int slot );
	/// at its frame: what is over by now is over (status 14 off)
	void ra3FiringOver();
	Int ra3SyncTarget( ObjectID &id, Coord3D &pos ) const;
	/// WEAPON_RECORD (75A070, 712DF0; E1): the same of one weapon slot: what the record of its own turret, else the unit's, is at.
	/// GGC_RA3_WEAPON_RECORD_OLD=1, or no record: ra3SyncTarget
	Int ra3SlotTarget( WeaponSlotType slot, ObjectID &id, Coord3D &pos ) const;
	static Bool ra3WeaponRecordOn();
	void ra3WakeNow();
	void ra3NoteOrder( const AICommandParms *parms );
	void ra3NoteSpecialPowerOrder( Object *assignedGoal, CommandSourceType cmdSource );
	Int ra3OrderClearedFor( ObjectID aimed, UnsignedInt begun, UnsignedInt *note = nullptr );
	void ra3OrderClearDone() { m_ra3Oc.clearAt = 0; }
	Bool ra3OrderKeeps( ObjectID aimed, UnsignedInt begun );
	void ra3NoteAssistDropped( ObjectID id ) { m_ra3AssistDropped = id; }

	// (RA3AIUpdateCombine.cpp) units that are one with another
	Bool mayCombineWith( const Object *obj ) const;
	void combineWith( Object *obj );
	void uncombine();
	void uncombineAll();
	void combinedDefect( Team *team );
	ObjectID getCombineParent() const { return m_combineParent; }
	const std::vector<ObjectID> &getCombineChildren() const { return m_combineChildren; }
	Int getCombineChildIndex( ObjectID childID ) const;
	/// (820050) it goes off to fight that one
	void combinedAttack( ObjectID target ) { m_combineTarget = target; }
	Bool ra3AssistDropped( const Object *victim ) const;
	static Bool ra3FiringStatusOn();
	static Bool ra3FireRoundOn( const Object *obj );
	Bool ra3QueueWeaponSetFire( Object *victim, const Coord3D *pos );
	/// slotBySlot: with the steps of the weapons before the shots (RA3WeaponSetUpdate), each slot's just before its own
	void ra3RunFireRound( Bool slotBySlot = FALSE );
	Bool ra3RunsSlotBySlot() const;
	/// SHOT_GOES: a shot asked for in one update of its weapon set goes in the next, wherever its target is by then
	Bool ra3ShotsGo() const;
	void ra3StepSlot( Bool firing, Bool entersDue, Bool &off14 );
	static void ra3FireRoundNeutralNote( const Object *obj, const char *where );
	/// its weapons learn of a new target in their weapon set's update (75A070), not here
	static Bool ra3SetSyncsTargets( const Object *obj );
	void ra3StartFreeze( UnsignedInt until );
	void ra3ClearFreeze();
	void ra3FreezeRiders( UnsignedInt until );
	Bool ra3NextNodeSpecial() const;
	Bool ra3KeepsForNow() const;
	/// (787500, after 755AF0 and 6EFC50) an order is taken: kept for now, or carried out. slot: what waited in the one slot (AI+784) is gone with it
	virtual void ra3TakesOrder( const AICommandParms &order, Bool slot ) { }
	/// command 85, an ability's order to its own unit, waits in the one slot while the unit takes no order. FALSE: it can be run now
	Bool ra3KeepPowerState( UnsignedInt power, Object *target, Bool byScript );
	static Bool ra3AbilityStartsFirst();
	void ra3RunKept( const AICommandParms &parms );
	static Bool ra3OwnMovesKept();
	Bool ra3FrozenNow() const;
	virtual Bool worksWhileBusy() const override { return TRUE; }		///< (ours: its time is counted here; else its update does nothing then)
	static Bool ra3BusyStopsOn();		///< GGC_RA3_BUSY_STOPS_OLD=1: its physics, its weapons and its other modules go on while it is busy, as before
	Bool ra3WeaponsWorkWhileBusy() const;
	/// (command 74 / 77, a2+72) the facing the next move is to end with; FLT_MAX: none. For 6EFC50 alone
	static void ra3OrderFacing( Real facing ) { s_ra3OrderFacing = facing; }
	void ra3StartFreezeFrom( UnsignedInt from, UnsignedInt until );
	void ra3GiveKeptCommand();
	Bool ra3KeepPowerOrder( const RA3SpecialPowerTemplate *power, const Object *target, const Coord3D *pos, Real angle, UnsignedInt options );
	Bool ra3HoldWhileLeaving( const RA3SpecialPowerTemplate *power, const Object *target, const Coord3D *pos, Real angle, UnsignedInt options );
	Bool ra3KeepToggleOrder( const RA3SpecialPowerTemplate *power, UnsignedInt options );
	void ra3LeftFactory();
	static Bool ra3Leaving93On();
	static Bool ra3ExitLeg1On();
	void ra3ExitLegEnded();
	Bool ra3Ai1084() const;
	static Bool ra3StoredCommandsOn();
	static Bool ra3StoredLog();
	Bool ra3DupDrops( const AICommandParms *parms );
	void ra3DupPassed( Int type, const Coord3D *pos, ObjectID target, Bool same );
	void ra3DupForget();
	UnsignedInt ra3DupDroppedCount() const { return m_ra3DupDropped; }
	Int ra3DupRememberedType() const { return m_ra3DupType; }
	static Int ra3DupAbilityType();
	void ra3DupNote85();
	static Bool ra3DupOn();
	static Int s_ra3DupOrders;
	struct Ra3DupOrderScope
	{
		explicit Ra3DupOrderScope( Bool on = TRUE ) : m_on( on ) { if (m_on) ++s_ra3DupOrders; }
		~Ra3DupOrderScope() { if (m_on) --s_ra3DupOrders; }
		Bool m_on;
	};
	static Bool ra3DupModuleOn( const char *modOld );
	static Bool ra3DupForgetOn();
	void ra3DupForgetB3();
	void ra3DupNote5();
	static Int s_ra3DupAs;
	struct Ra3DupDetachScope
	{
		explicit Ra3DupDetachScope( Bool on = TRUE ) : m_was( s_ra3DupAs ) { if (on) s_ra3DupAs = 0x10000 + 0x59; }
		~Ra3DupDetachScope() { s_ra3DupAs = m_was; }
		Int m_was;
	};
	void ra3KnockWake();

	static Int s_ra3InDoPathfind;
	static ObjectID s_ra3LineNowFor;
	static Bool s_ra3MachineCreating;
	static Bool s_ra3EmptyKept;
	static Bool s_ra3SamePathKept;	///< (7866A0) the request found its path in hand to lead there already: nothing delivered
	static Bool ra3AirborneAthOn();
	static void ra3AirborneTargetStep( Object *obj, RA3Locomotor *loco );
	static Bool ra3AttackSetAimOn();
	static Bool ra3DupLastSlotOld();
	static Bool ra3DupRemembers( Int type );
	static Bool ra3DupExitType( Int type );
	static Bool ra3DisabledKeeps( const Object *obj, const DisabledMaskType &aiMask, const AICommandParms *parms );
	static Bool ra3EngagedMcOn();

	// moves (04): the movement and the path requests (RA3AIUpdateMoves.cpp)
	virtual void ignoreObstacle( const Object *obj ) override;
	virtual void ignoreObstacleID( ObjectID id ) override;
	virtual ObjectID getIgnoredObstacleID() const override;
	/// (AI+0x184: 820CB0 sets it, 70D310 clears it) the one it lets go of as it starts a move: looked past too, until its path is there
	void ra3IgnoreToo( ObjectID id ) { m_ra3IgnoredToo = id; }
	/// 1.12's way of asking for a path and taking it (claude_docs, 25): Red Alert 3's rules, not Command & Conquer 3's nor Kane's
	/// Wrath's (not read there), and the switch, old, not 1
	static Bool ra3PathRuleOn( const char *old );
	virtual Bool queueWaypoint( const Coord3D *pos ) override;
	virtual void clearWaypointQueue() override;
	virtual void executeWaypointQueue() override;
	virtual void setLocomotorGoalPositionOnPath() override;
	virtual void setLocomotorGoalPositionExplicit( const Coord3D &newPos ) override;
	virtual void setLocomotorGoalOrientation( Real angle ) override;
	virtual void setLocomotorGoalNone() override;
	virtual Bool isDoingGroundMovement() const override;
	virtual Bool isAircraftThatAdjustsDestination() const override;
	virtual Real getLocomotorDistanceToGoal() override;
	virtual void requestAttackPath( ObjectID victimID, const Coord3D *victimPos ) override;
	virtual void requestApproachPath( Coord3D *destination ) override;
	virtual void requestSafePath( ObjectID repulsor ) override;
	virtual Bool isQuickPathAvailable( const Coord3D *destination ) const override;
	virtual Bool canComputeQuickPath() override;
	virtual Bool computeQuickPath( const Coord3D *destination ) override;
	virtual Bool isMoving() const override;
	virtual void friend_setPath( Path *newPath ) override;
	virtual void friend_setGoalObject( Object *obj ) override;
	virtual void setPathFromWaypoint( const Waypoint *way, const Coord2D *offset ) override;
	virtual void setLocomotorUpgrade( Bool set ) override;
	Bool hasLocomotorUpgrade() const { return m_upgradedLocomotors; }
	virtual void setQueueForPathTime( Int frames ) override;
protected:
	virtual void setGoalPositionClipped( const Coord3D *in, CommandSourceType cmdSource ) override;
	Bool ra3LeadsTo( Path *path, const Coord3D *destination ) const;
	void ra3ComputeApproachPath( PathfindServicesInterface *pathServices );
	void ra3AwayFrom( Coord3D away[2], Real &radius ) const;
	void ra3ComputeSafePath( PathfindServicesInterface *pathServices );
	Bool ra3AttackAnsweredNow() const;		///< the answer to its attack path takes no search (786C80)
	Bool ra3AttackSearchAlone() const;
	virtual Bool getTreatAsAircraftForLocoDistToGoal() const override;
	virtual void wakeUpNow() override;
public:
	// moves (04) end

protected:
	virtual AIStateMachine *makeStateMachine() override;
	virtual Bool computePath( PathfindServicesInterface *pathfinder, Coord3D *destination ) override;
	virtual Bool chooseLocomotorSetExplicit( LocomotorSetType wst ) override;
	virtual void chooseGoodLocomotorFromCurrentSet() override;
	virtual UpdateSleepTime doLocomotor() override;

	// the orders, path requests and target choice (RA3AIUpdateOrders.cpp)
	virtual Bool computeAttackPath( PathfindServicesInterface *pathfinder, const Object *victim, const Coord3D *victimPos ) override;
	virtual UpdateSleepTime updateAttackingLocomotorSet() override;
	virtual void privateIdle( CommandSourceType cmdSource ) override;
	virtual void privateEnter( Object *obj, CommandSourceType cmdSource ) override;
	virtual void privateDock( Object *obj, CommandSourceType cmdSource ) override;

	// orders (03)
	// (RA3AIUpdateOrders2.cpp) 787500 runs an order through its AI's table C48670: the slot, the function, the root's state
	virtual void privateMoveToPosition( const Coord3D *pos, CommandSourceType cmdSource ) override;
	virtual void privateMoveToObject( Object *obj, CommandSourceType cmdSource ) override;
	virtual void privateMoveToAndEvacuate( const Coord3D *pos, CommandSourceType cmdSource ) override;
	virtual void privateMoveToAndEvacuateAndExit( const Coord3D *pos, CommandSourceType cmdSource ) override;
	virtual void privateTightenToPosition( const Coord3D *pos, CommandSourceType cmdSource ) override;
	virtual void privateFollowWaypointPath( const Waypoint *way, CommandSourceType cmdSource ) override;
	virtual void privateFollowWaypointPathAsTeam( const Waypoint *way, CommandSourceType cmdSource ) override;
	virtual void privateFollowWaypointPathExact( const Waypoint *way, CommandSourceType cmdSource ) override;
	virtual void privateFollowWaypointPathAsTeamExact( const Waypoint *way, CommandSourceType cmdSource ) override;
	virtual void privateFollowPath( std::vector<Coord3D> *path, Object *ignoreObject, CommandSourceType cmdSource, Bool exitProduction ) override;
	virtual void privateFollowPathAppend( const Coord3D *pos, CommandSourceType cmdSource ) override;
	virtual void privateAttackObject( Object *victim, Int maxShotsToFire, CommandSourceType cmdSource ) override;
	virtual void privateForceAttackObject( Object *victim, Int maxShotsToFire, CommandSourceType cmdSource ) override;
	virtual void privateGuardRetaliate( Object *victim, const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource ) override;
	virtual void privateAttackTeam( const Team *team, Int maxShotsToFire, CommandSourceType cmdSource ) override;
	virtual void privateAttackPosition( const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource ) override;
	virtual void privateAttackMoveToPosition( const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource ) override;
	virtual void privateAttackFollowWaypointPath( const Waypoint *way, Int maxShotsToFire, Bool asTeam, CommandSourceType cmdSource ) override;
	virtual void privateAttackArea( const PolygonTrigger *areaToGuard, CommandSourceType cmdSource ) override;
	virtual void privateGetHealed( Object *healDepot, CommandSourceType cmdSource ) override;
	virtual void privateGetRepaired( Object *repairDepot, CommandSourceType cmdSource ) override;
	virtual void privateExit( Object *objectToExit, CommandSourceType cmdSource ) override;
	virtual void privateExitInstantly( Object *objectToExit, CommandSourceType cmdSource ) override;
	virtual void privateEvacuate( Int exposeStealthUnits, CommandSourceType cmdSource ) override;
	virtual void privateGuardPosition( const Coord3D *pos, GuardMode guardMode, CommandSourceType cmdSource ) override;
	virtual void privateGuardArea( const PolygonTrigger *areaToGuard, GuardMode guardMode, CommandSourceType cmdSource ) override;
	virtual void privateGuardTunnelNetwork( GuardMode guardMode, CommandSourceType cmdSource ) override;
	virtual void privateFaceObject( Object *target, CommandSourceType cmdSource ) override;
	virtual void privateFacePosition( const Coord3D *pos, CommandSourceType cmdSource ) override;
	virtual void privateWander( const Waypoint *way, CommandSourceType cmdSource ) override;
	virtual void privateWanderInPlace( CommandSourceType cmdSource ) override;
	virtual void privatePanic( const Waypoint *way, CommandSourceType cmdSource ) override;
	virtual void privateBusy( CommandSourceType cmdSource ) override;
	// (no command of 787500's, or its slot is empty: nothing)
	virtual void privateRepair( Object *obj, CommandSourceType cmdSource ) override;
	virtual void privateResumeConstruction( Object *obj, CommandSourceType cmdSource ) override;
	virtual void privateEvacuateInstantly( Int exposeStealthUnits, CommandSourceType cmdSource ) override;
	virtual void privateExecuteRailedTransport( CommandSourceType cmdSource ) override;
	virtual void privateGoProne( const DamageInfo *damageInfo, CommandSourceType cmdSource ) override;
	virtual void privateHackInternet( CommandSourceType cmdSource ) override;
	virtual void privateRappelInto( Object *target, const Coord3D &pos, CommandSourceType cmdSource ) override;
	virtual void privateCombatDrop( Object *target, const Coord3D &pos, CommandSourceType cmdSource ) override;
	virtual void privateCommandButton( const CommandButton *commandButton, CommandSourceType cmdSource ) override;
	virtual void privateCommandButtonPosition( const CommandButton *commandButton, const Coord3D *pos, CommandSourceType cmdSource ) override;
	virtual void privateCommandButtonObject( const CommandButton *commandButton, Object *obj, CommandSourceType cmdSource ) override;
	void clearBlocked();
	void dropKeptCommands( Bool lastToo );
	void setMaxShots( Int maxShotsToFire );
	Bool mayBeSent() const;
	Bool mayBePosted() const;
	Bool offMapForAttack() const;
	void startRoot( AIStateType state, CommandSourceType cmdSource );
	void startAlong( const Waypoint *way, AIStateType state, CommandSourceType cmdSource, Bool leavesFormation );
	void startExit( Object *from, AIStateType state, CommandSourceType cmdSource );
	void goThenUnload( const Coord3D *pos, AIStateType state, CommandSourceType cmdSource );
	void ra3OldMoveAway( Object *unit );
	UpdateSleepTime ra3OldAttackingSet();
	void ra3OldRestartLook();
	void lookForPath( Int kind, const char *note, const Coord3D *to );
	void privateAttackFollowPath( std::vector<Coord3D> *path, CommandSourceType cmdSource );
public:
	void giveTarget( Object *victim );		///< (717480) to it and its turrets, no order
	void ra3Garrison( CommandSourceType cmdSource );		///< command 0x52: it is inside something now, state 77
	Bool ra3KeepGarrison( CommandSourceType cmdSource );		///< TRUE: that command may not run now and is kept
	Bool canAttackFollowPath() const;		///< its root has 59, UnitAIAttackMoveFollowPathAsTeamState (command 36)
	virtual void joinTeam() override;
	virtual void doQuickExit( std::vector<Coord3D> *path ) override;
protected:
	// orders (03) end
	virtual void privateMoveAwayFromUnit( Object *unit, CommandSourceType cmdSource ) override;
	Bool canMoveWhileHeld() const;
	Bool givesWayWhenAsked() const;
	Bool isNewOrderFromAI() const;
	Bool subduedHoldsPassengers() const;
	Bool evacuationStopsAttack() const;
	void onStopOrder( CommandSourceType cmdSource );
	void attackVictimNearPosition( Object *victim, Int maxShotsToFire, CommandSourceType cmdSource );
	void chooseWeaponForPosition( CommandSourceType cmdSource );
	void startEntering();
public:
	Bool collect( Object *crate, CommandSourceType cmdSource );	///< (76DF00) fetch a crate: state 55
	Bool ra3PanicFrom( Object *from, CommandSourceType cmdSource );	///< (7220E0) command 42, run away from it: state 19
	virtual Int ra3FleeDistance() const { return 0; }			///< (vt+640: 8805C0; an animal's 7A8520) added to how far it runs from something
	Bool ra3ComeDownByChute( CommandSourceType cmdSource );		///< (6F0050) state 107; FALSE: its machine has none
	Bool ra3HasChuteState() const;
	/// an order that waits in its slot (AI+784) till the next update gives it (7D9F10); one there already is written over
	void ra3KeepOrder( const AICommandParms &parms );
	void ra3ForgetKeptOrder();
	void ra3OldHunt( CommandSourceType cmdSource );		///< RA3AIUpdateOrdersOld.inl
	/// (ours) a state of our own, none of 1.12's, has it: the kept order waits on
	virtual Bool ra3HoldsKeptOrder() const { return FALSE; }
	Bool ra3UnderChute() const;									///< in it
protected:
	virtual void privateGuardObject( Object *objectToGuard, GuardMode guardMode, CommandSourceType cmdSource ) override;
	void xferShared( Xfer *xfer );
	void ra3FireRoundClear();
	void ra3FireRoundEnqueue();
	/// (7D9F10) 837E90 for the unit; FALSE: none to run. sleep: no longer than it lets it
	Bool ra3RunTargetRecord( UpdateSleepTime &sleep );
	UnsignedInt ra3OldMoodAdjustment( MoodMatrixAction action ) const;
	Object *ra3OldNextMoodTarget( Bool calledByAI, Bool calledDuringIdle, Real ra3ScanRadius, PartitionFilter *ra3Filter );

	Int m_unitStance = UNIT_STANCE_GUARD;
	Bool m_ra3PathAtOnce = FALSE;
	ObjectID m_ra3IgnoredToo = INVALID_ID;	///< ra3IgnoreToo (not saved: a frame or two)
	UnsignedInt m_ra3ReacqDue = 0;
	UnsignedInt m_ra3IdleFrames = ~0u;
	UnsignedInt m_ra3ReacqFrames = 0;
	UnsignedInt m_ra3ScanBase = 0;
	mutable std::shared_ptr<RA3TargetRecord> m_ra3TargetRecord;
	UnsignedInt m_ra3FrozenSince = ~0u;
	Bool m_ra3SympathyTarget = FALSE;
	Bool m_ra3MoveEndKeep = FALSE;
	Bool m_ra3MoveEndDropped = FALSE;	///< (as m_ra3MoveEndKeep: read by the same update's end, not saved)
	Bool m_ra3SentAside = FALSE;
	Bool m_ra3PathPartial = FALSE;
	void xferPathRequest( Xfer *xfer );
	void rollOnWaiting();
	ModelConditionFlags m_ra3ConditionsBefore;	///< (6EF5A0: AI+696) its model conditions as this update began; not saved, each update writes it
	Bool m_ra3Extending = FALSE;
	Int m_ra3ExtendCount = 0;
	Bool m_ra3PathFromSearch = FALSE;
	Bool m_ra3ExtendNow = FALSE;
	Coord3D m_ra3ExtendGoal;
	Coord3D m_ra3RequestedFrom = { 0.0f, 0.0f, 0.0f };	///< ra3PathFrom (saved, version 24)
	Bool m_ra3FromRequest = FALSE;
	Bool m_ra3RequestedHeldUp = FALSE;
	Bool m_ra3RequestedOnPath = FALSE;	///< (786940) and with a path in hand: not saved, only for a request nobody waits for (ra3SearchDropped)
	Bool m_ra3LineRefused = FALSE;	///< requestPath has asked whether it can go straight there, and it cannot
	Coord3D m_ra3RequestedAway[2] = {};	///< (6B3470) from whom it was to run, and how far, as it asked. Not saved, as those above
	Real m_ra3RequestedRadius = 0.0f;
	enum RA3RequestKind { RA3_ASKS_WAY, RA3_ASKS_AWAY, RA3_ASKS_ATTACK, RA3_ASKS_APPROACH };
	Int m_ra3RequestedKind = RA3_ASKS_WAY;
	ObjectID m_ra3RequestedIgnored = INVALID_ID, m_ra3PathIgnored = INVALID_ID;	///< RA3AsAsked
	ObjectID m_ra3AskedIgnored = INVALID_ID;
	Bool m_ra3Asking = FALSE;
	const WeaponTemplate *m_ra3RequestedWeapon = nullptr, *m_ra3PathWeapon = nullptr;	///< (the request's +0x44)
	Bool m_ra3AttackAsked = FALSE;	///< (786C80) an attack's search waits: whether it has to go at all is not asked again
	Coord3D m_ra3RequestedPlace = {};	///< (786C80 -> 6B3580: the request's +0x24) its ra3AttackPlace then
	Bool m_ra3PathOfSafe = FALSE;	///< ra3NoteSafePath, with whom it runs from and how far
	Coord3D m_ra3PathAway[2] = {};
	Real m_ra3PathRadius = 0.0f;
	void xferPathAsked( Xfer *xfer );
	Bool m_ra3PathStraight = FALSE;	///< ra3StampPath's last
	Bool m_ra3StoredBackwards = FALSE;	///< ra3GivesBackwards
	Bool m_ra3PathOfAttack = FALSE;	///< the path in hand is the ATTACK search's (its request's +8), at m_ra3PathVictim
	ObjectID m_ra3PathVictim = INVALID_ID;
	Bool m_ra3ReverseMove = FALSE;
	RA3DisturbanceQueue m_ra3Disturbances;
	RA3PushState m_ra3Push;
	RA3Mover *m_ra3Mover = nullptr;
	RA3LocomotorSet m_ra3LocomotorSet;
	RA3Locomotor *m_ra3CurLocomotor = nullptr;
	Coord3D m_rauGuardOffset = { 0.0f, 0.0f, 0.0f };
	Real m_rauGuardAttackRange = 0.0f;
	Real m_explicitGoalDistance = 0.0f;
	const RA3LocomotorTemplate *m_ra3AppliedLocomotorTemplate = nullptr;
	Bool m_ra3HasFinalFacing = FALSE;
	UnsignedInt m_ra3GroupOrder = 0;
	Bool m_ra3Asleep = FALSE;
	Real m_ra3FinalFacing = 0.0f;
	Coord3D m_ra3GuardPoint;
	Bool m_ra3HasGuardPoint = FALSE;
	UnsignedInt m_ra3NoAutoAcquireUntil = 0;
	struct RA3TimedStatus { AsciiString status; UnsignedInt until; };
	std::vector<RA3TimedStatus> m_ra3TimedStatuses;		///< (AI+1172)
	void ra3RunTimedStatuses( UpdateSleepTime &sleep );
	UnsignedInt m_ra3AimPermitFrame = 0;
	Bool m_ra3AimFireOnEntry = FALSE;
	AICommandParmsStorage m_ra3Current;
	AICommandParmsStorage m_ra3Stored;
	Bool m_ra3HasCurrent = FALSE;
	Bool m_ra3CurrentPending = FALSE;
	StateID m_ra3CurrentState = INVALID_STATE_ID;
	Bool m_ra3HasStored = FALSE;
	Bool m_ra3RestorePending = FALSE;
	Bool m_ra3KeptWhileIgnoring = FALSE;
	UnsignedInt m_ra3BusyUntil = 0;
	Bool m_ra3BusyOwnsIgnore = FALSE;
	UnsignedInt m_ra3FreezeUntil = 0;
	UnsignedByte m_ra3AirClaimN = 0;
	RA3PathUnitRec m_ra3PathRec;
	UnsignedInt m_ra3FreezeAtFrom = 0;
	UnsignedInt m_ra3FreezeAtUntil = 0;
	UnsignedInt m_ra3Reloading15Until = 0;
	UnsignedInt m_ra3Firing14Until = 0;
	Bool m_ra3Firing14Owns = FALSE;
	UnsignedInt m_ra3FiringTill[RA3_WEAPONSLOT_COUNT] = { 0 };	///< each weapon's PreFire or Fire; 0: in neither (not saved)
	ObjectID m_ra3AssistDropped = INVALID_ID;
	void updateCombined();
	ObjectID m_combineParent = INVALID_ID;	///< (+4F4)
	std::vector<ObjectID> m_combineChildren;	///< (+4F8)
	ObjectID m_combineTarget = INVALID_ID;	///< (+400)
	Bool m_combineFought = FALSE;	///< (+408)
	struct RA3OrderClear
	{
		UnsignedInt clearAt = 0;
		Bool attack = FALSE;
		ObjectID object = INVALID_ID;
		Bool timer = FALSE;
		Bool setUp = FALSE;
		UnsignedInt moodWas = 0;
		UnsignedInt frozenWas = ~0u;
		UnsignedInt prevAttackAt = 0;
		ObjectID prevAttackObject = INVALID_ID;
		UnsignedInt scansWas = 0;
		UnsignedInt scans = 0;
		UnsignedInt attackAt = 0;
		ObjectID attackObject = INVALID_ID;
		UnsignedInt dryAt = 0;
		ObjectID dryGot = INVALID_ID;
		ObjectID kept = INVALID_ID;
		UnsignedInt keptBegun = 0;
	};
	RA3OrderClear m_ra3Oc;
	UnsignedInt m_ra3EngagedUntil = 0;
	UnsignedInt m_ra3MovingPersistUntil = 0;
	const RA3TurretAI *m_ra3ActiveScanTurret = nullptr;
	Bool m_ra3ActiveTurretAllowInAbility = FALSE;
	AsciiString m_ra3ActiveTurretCompareList;
	UnsignedInt m_ra3BusyClipUntil = 0;
	Int m_ra3BusyClipSlot = -1;
	Bool m_ra3FireTurrets = FALSE;
	Bool m_ra3FireSet = FALSE;
	Bool m_ra3FireIndependent = FALSE;
	Bool m_ra3ClipCheckDue = FALSE;
	Bool m_ra3Firing14Due = FALSE;
	Bool m_ra3EnterDueNow = FALSE;
	Bool m_ra3FireHasPos = FALSE;
	ObjectID m_ra3FireVictimID = INVALID_ID;
	Coord3D m_ra3FirePos = { 0.0f, 0.0f, 0.0f };
	UpdateSleepTime m_ra3TurretSleepLast = UPDATE_SLEEP_NONE;
	Bool m_ra3GiveKeptNextUpdate = FALSE;
	const RA3SpecialPowerTemplate *m_ra3KeptPower = nullptr;
	ObjectID m_ra3KeptPowerTarget = INVALID_ID;
	Bool m_ra3KeptPowerAtPos = FALSE;
	Coord3D m_ra3KeptPowerPos;
	Real m_ra3KeptPowerAngle = 0.0f;
	UnsignedInt m_ra3KeptPowerOptions = 0;
	AICommandParmsStorage m_ra3Kept976;
	Bool m_ra3Has976 = FALSE;
	Bool m_ra3GiveKeptAfterExit = FALSE;
	Int m_ra3DupType = -1;
	Coord3D m_ra3DupPos;
	ObjectID m_ra3DupTarget = INVALID_ID;
	UnsignedInt m_ra3DupFrame = 0;
	Real m_ra3DupFacing = 0.0f;				///< (AI+1264)
	UnsignedInt m_ra3ReloadHeldAt = 0;		///< the frame a reload began to hold it (not saved: that frame's)
	static Real s_ra3OrderFacing;
	UnsignedInt m_ra3DupDropped = 0;
};
