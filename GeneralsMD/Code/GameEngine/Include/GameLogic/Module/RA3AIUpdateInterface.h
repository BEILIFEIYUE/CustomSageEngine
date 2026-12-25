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
#include "GameLogic/RA3Push.h"
#include <vector>

class RA3JetAIUpdate;
class RA3Mover;
class RA3SpecialPowerTemplate;
class RA3TurretAI;

//-------------------------------------------------------------------------------------------------
class RA3AIUpdateModuleData : public AIUpdateModuleData
{
public:
	virtual TurretAIData *newTurretData() const override;
	Real m_ra3IdleScanDelay;
	Real m_ra3ReacquireDelay;
	Real m_ra3StartupDelay;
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

	friend class AIUpdateInterface;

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
	Bool ra3TurretHoldsTarget(WhichTurretType tur) const;
	Bool ra3TurretDroppedFor(WeaponSlotType wslot) const;
	Bool ra3SlotTurretAngles(WeaponSlotType wslot, Real *angle, Real *pitch, Real *natural) const;
	Bool ra3GetTurretRotAndPitchBySlotId(Int slotId, Real *angle, Real *pitch) const;
	Bool ra3HullCanPickDynamicTargets() const { return getRA3AIUpdateModuleData()->m_ra3CanPickDynamicTargets; }
	static Bool rauMultiTurretOn(const Object *obj);
	void ra3FireSlotTurretsOwn();
	static Int s_ra3OnlySlotTurret;
	static Bool ra3SlotBodyAimOn();

	// Pathfinding & move end
	Bool ra3LineNow();
	static Bool ra3LineNowOn();
	void ra3SetMoveEndKeep( Bool keep ) { m_ra3MoveEndKeep = keep; }
	void ra3MoveEndAs7F6D30();
	void ra3AbilityDropsKeptPath();
	void friend_ra3ForgetPathTime() { friend_forgetPathTime(); }
	Int ra3AirClaimN() const { return m_ra3AirClaimN; }
	void ra3SetAirClaimN( Int n ) { m_ra3AirClaimN = (UnsignedByte)n; }
	void setRA3PathAtOnce( Bool on ) { m_ra3PathAtOnce = on; }
	Bool ra3PathPartial() const { return m_ra3PathPartial; }
	void ra3MaybeExtendPath( Bool fromCursor = FALSE );
	void ra3PathStepped( Real speed );
	Bool ra3Cursor600On() const;
	Bool ra3ExtendQueued() const { return m_ra3Extending && m_waitingForPath; }
	void ra3DropExtend() { if (m_ra3Extending) { m_ra3Extending = FALSE; m_waitingForPath = FALSE; } m_ra3ExtendNow = FALSE; m_ra3PathPartial = FALSE; }
	Bool ra3RingExtendReady() const;
	void ra3RunRingExtend( PathfindServicesInterface *pathfinder );

	// Locomotor sets & active state
	void ra3WakeUpNow() { wakeAIUpNow(); }
	Bool ra3LocomotorSetWorksHere(LocomotorSetType set) const;
	Real ra3LocomotorSetCirclingRadius(LocomotorSetType set) const;
	Int ra3AimEnterSet();
	void ra3AimExitSet( Int kept );
	void applyRA3LocomotorState();
	void setRA3ReverseMove(Bool on) { m_ra3ReverseMove = on; }
	Bool isRA3ReverseMove() const { return m_ra3ReverseMove; }
	void setRA3FinalFacing(Real angle) { m_ra3FinalFacing = angle; m_ra3HasFinalFacing = TRUE; }
	Bool getRA3FinalFacing(Real *angle) const { if (m_ra3HasFinalFacing && angle) *angle = m_ra3FinalFacing; return m_ra3HasFinalFacing; }
	void clearRA3FinalFacing() { m_ra3HasFinalFacing = FALSE; }
	void ra3ClearMovingModelCondition();

	// Target chooser & scan timers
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
	void ra3NoAutoAcquireFor(UnsignedInt frames);
	Bool ra3InFlightNow() const;
	void ra3OnThrown();
	static Bool ra3StancesOn();
	Bool ra3StancesApply() const;
	Bool ra3StanceRootNative() const;
	static Bool ra3MachineCreating();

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
	void ra3OldBlockedSpeed(Object *other);
	Bool ra3YieldOn() const;
	Bool ra3YieldCandidate( const Object *requester ) const;
	static Bool ra3FootprintYieldOn();
	Bool ra3FindMoveAwayPath();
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

	// Stored commands, dual-AI swap, busy/freeze, fire round, duplicate command filter
	UnsignedInt &ra3AimPermitFrame() { return m_ra3AimPermitFrame; }
	Bool &ra3AimFireOnEntry() { return m_ra3AimFireOnEntry; }
	void ra3StoreCommand();
	void ra3RestoreStoredCommand();
	void ra3HandOverCommand();
	static Bool ra3FirstModuleOn();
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
	static Bool ra3OneSlotOn();
	static Bool ra3MoveEndKeepPathOn();
	static Bool ra3AttackMoveMc153On();
	void ra3BusyFor( UnsignedInt frames );
	void ra3StartBusy( UnsignedInt until );
	void ra3NoteClipBusy( UnsignedInt until, Int slot );
	Bool ra3ClipFiresOn() const;
	void ra3NoteFiring( UnsignedInt until );
	void ra3EndPreFireFiring();
	Int ra3SyncTarget( ObjectID &id, Coord3D &pos ) const;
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
	/// (820050) it goes off to fight that one
	void combinedAttack( ObjectID target ) { m_combineTarget = target; }
	Bool ra3AssistDropped( const Object *victim ) const;
	static Bool ra3FiringStatusOn();
	static Bool ra3FireRoundOn( const Object *obj );
	Bool ra3QueueWeaponSetFire( Object *victim, const Coord3D *pos );
	void ra3RunFireRound();
	static void ra3FireRoundNeutralNote( const Object *obj, const char *where );
	void ra3StartFreeze( UnsignedInt until );
	void ra3ClearFreeze();
	Bool ra3FrozenNow() const;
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
	static Bool ra3AirborneAthOn();
	static void ra3AirborneTargetStep( Object *obj, RA3Locomotor *loco );
	static Bool ra3AttackSetAimOn();
	static Bool ra3DupLastSlotOld();
	static Bool ra3DupRemembers( Int type );
	static Bool ra3DupExitType( Int type );
	static Bool ra3DisabledKeeps( const Object *obj, const DisabledMaskType &aiMask, const AICommandParms *parms );
	static Bool ra3EngagedMcOn();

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
	virtual void privateMoveAwayFromUnit( Object *unit, CommandSourceType cmdSource ) override;
	virtual Bool canMoveWhileHeld() const override;
	virtual Bool givesWayWhenAsked() const override;
	virtual Bool isNewOrderFromAI() const override;
	virtual Bool subduedHoldsPassengers() const override;
	virtual Bool firesOtherSlots() override;
	virtual Bool evacuationStopsAttack() const override;
	virtual void onStopOrder( CommandSourceType cmdSource ) override;
	virtual void attackVictimNearPosition( Object *victim, Int maxShotsToFire, CommandSourceType cmdSource ) override;
	virtual void chooseWeaponForPosition( CommandSourceType cmdSource ) override;
	virtual void startEntering() override;
	void ra3FireRoundClear();
	void ra3FireRoundEnqueue();

	Bool m_ra3PathAtOnce = FALSE;
	UnsignedInt m_ra3ReacqDue = 0;
	UnsignedInt m_ra3IdleFrames = ~0u;
	UnsignedInt m_ra3ReacqFrames = 0;
	UnsignedInt m_ra3ScanBase = 0;
	UnsignedInt m_ra3FrozenSince = ~0u;
	Bool m_ra3SympathyTarget = FALSE;
	Bool m_ra3MoveEndKeep = FALSE;
	Bool m_ra3PathPartial = FALSE;
	Bool m_ra3Extending = FALSE;
	Int m_ra3ExtendCount = 0;
	Bool m_ra3PathFromSearch = FALSE;
	Bool m_ra3ExtendNow = FALSE;
	Coord3D m_ra3ExtendGoal;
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
	Bool m_ra3Asleep = FALSE;
	Real m_ra3FinalFacing = 0.0f;
	Coord3D m_ra3GuardPoint;
	Bool m_ra3HasGuardPoint = FALSE;
	UnsignedInt m_ra3NoAutoAcquireUntil = 0;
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
	UnsignedInt m_ra3FreezeAtFrom = 0;
	UnsignedInt m_ra3FreezeAtUntil = 0;
	UnsignedInt m_ra3Reloading15Until = 0;
	UnsignedInt m_ra3Firing14Until = 0;
	Bool m_ra3Firing14Owns = FALSE;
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
	UnsignedInt m_ra3DupDropped = 0;
};
