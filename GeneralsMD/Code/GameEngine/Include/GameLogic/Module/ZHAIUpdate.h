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

// ZHAIUpdate.h -- Zero Hour's unit AI (AIUpdate.h is the interface). Its module is "AIUpdateInterface" in the game's data

#pragma once

#include "GameLogic/Module/AIUpdate.h"

//-------------------------------------------------------------------------------------------------
class ZHAIUpdateInterface : public AIUpdateInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( ZHAIUpdateInterface, "AIUpdateInterface" )
	MAKE_STANDARD_MODULE_DATA_MACRO_ABC( ZHAIUpdateInterface, AIUpdateModuleData )

public:
	static Module *friend_newModuleInstance( Thing *thing, const ModuleData *moduleData ) { return newInstance( ZHAIUpdateInterface )( thing, moduleData ); }
	virtual NameKeyType getModuleNameKey() const override { static NameKeyType nk = NAMEKEY("AIUpdateInterface"); return nk; }

	ZHAIUpdateInterface( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// nullptr: no Zero Hour AI
	static ZHAIUpdateInterface *fromAI( AIUpdateInterface *ai )
	{
		return ( ai != nullptr && !ai->hasExtendedAI() ) ? static_cast<ZHAIUpdateInterface *>( ai ) : nullptr;
	}

	virtual void joinTeam() override;
	virtual Bool isIdle() const override;
	virtual Bool isAttacking() const override;
	virtual Bool isClearingMines() const override;
	virtual Bool isBusy() const override;
	virtual void onObjectCreated() override;
	virtual void doQuickExit( std::vector<Coord3D>* path ) override;
	virtual void aiDoCommand(const AICommandParms* parms) override;
	virtual void ignoreObstacle( const Object *obj ) override;
	virtual void ignoreObstacleID( ObjectID id ) override;
	virtual Object* getEnterTarget() override;
	virtual void markAsDead() override;
	virtual void setLocomotorGoalPositionOnPath() override;
	virtual void setLocomotorGoalPositionExplicit(const Coord3D& newPos) override;
	virtual void setLocomotorGoalOrientation(Real angle) override;
	virtual void setLocomotorGoalNone() override;
	virtual Bool isDoingGroundMovement() const override;
	virtual Bool isAircraftThatAdjustsDestination() const override;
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
	virtual Real getLocomotorDistanceToGoal() override;
	virtual Bool hasLocomotorForSurface(LocomotorSurfaceType surfaceType) override;
	virtual Bool queueWaypoint( const Coord3D *pos ) override;
	virtual void clearWaypointQueue() override;
	virtual void executeWaypointQueue() override;
	virtual void doPathfind( PathfindServicesInterface *pathfinder ) override;
	virtual void requestPath( Coord3D *destination, Bool isGoalDestination, Bool mayAdjustDestination = TRUE ) override;
	virtual void requestAttackPath( ObjectID victimID, const Coord3D* victimPos ) override;
	virtual void requestApproachPath( Coord3D *destination ) override;
	virtual void requestSafePath( ObjectID repulsor1 ) override;
	virtual void destroyPath() override;
	virtual Bool isPathAvailable( const Coord3D *destination ) const override;
	virtual Bool isQuickPathAvailable( const Coord3D *destination ) const override;
	virtual Bool canComputeQuickPath() override;
	virtual Bool computeQuickPath(const Coord3D *destination) override;
	virtual Bool isMoving() const override;
	virtual Bool isMovingAwayFrom(Object *obj) const override;
	virtual void friend_setPath(Path *newPath) override;
	virtual void friend_setGoalObject(Object *obj) override;
	virtual Bool processCollision(PhysicsBehavior *physics, Object *other) override;
	virtual Bool chooseLocomotorSet(LocomotorSetType wst) override;
	virtual void setPathFromWaypoint(const Waypoint *way, const Coord2D *offset) override;
	virtual UpdateSleepTime update() override;
	virtual void setCurrentVictim( const Object *nemesis ) override;
	virtual Object *getCurrentVictim() const override;
	virtual const Coord3D *getCurrentVictimPos() const override;
	virtual void setLocomotorUpgrade(Bool set) override;
	virtual void wakeUpAndAttemptToTarget() override;
	virtual void resetNextMoodCheckTime() override;
	virtual void setNextMoodCheckTime( UnsignedInt frame ) override;
	virtual Object *getNextMoodTarget( Bool calledByAI, Bool calledDuringIdle, Real customScanRadius = 0.0f, PartitionFilter *extraFilter = nullptr ) override;
	virtual UnsignedInt getMoodMatrixValue() const override;
	virtual UnsignedInt getMoodMatrixActionAdjustment( MoodMatrixAction action ) const override;
	virtual void setAttitude( AttitudeType tude ) override;
	virtual Object* checkForCrateToPickup() override;
	virtual void setQueueForPathTime(Int frames) override;
	virtual Bool canAutoAcquireWhileStealthed() const override;
	virtual void friend_notifyStateMachineChanged() override;

	virtual Bool hasCurLocomotor() const override { return m_curLocomotor != nullptr; }
	virtual const Locomotor *getCurLocomotor() const override { return m_curLocomotor; }
	virtual Locomotor *getCurLocomotor() override { return m_curLocomotor; }
	virtual const LocomotorSet &getLocomotorSet() const override { return m_locomotorSet; }
	virtual LocomotorSurfaceTypeMask getLocomotorSetValidSurfaces() const override { return m_locomotorSet.getValidSurfaces(); }
	virtual Bool isLocomotorSetDownhillOnly() const override { return m_locomotorSet.isDownhillOnly(); }
	Bool isValidLocomotorPosition( const Coord3D *pos ) const;

	/// Return true if our path has higher priority.
	Bool hasHigherPathPriority( Object *other ) const;

	Bool hasNationalism() const;
	Bool hasFanaticism() const;
	void evaluateMoraleBonus( Bool inHorde, Bool allowNationalism, HordeActionType type );
	void evaluateNationalismBonusClassic( Bool inHorde, Bool allowNationalism );
	void evaluateNationalismBonus( Bool inHorde, Bool allowNationalism );

#ifdef ALLOW_SURRENDER
	virtual void setSurrendered( const Object *objWeSurrenderedTo, Bool surrendered ) override;
	virtual Bool isSurrendered() const override { return m_surrenderedFramesLeft > 0; }
	virtual Int getSurrenderedPlayerIndex() const override { return m_surrenderedPlayerIndex; }
#endif
#ifdef ALLOW_DEMORALIZE
	virtual Bool isDemoralized() const override { return m_demoralizedFramesLeft > 0; }
	virtual void setDemoralized( UnsignedInt durationInFrames ) override;
#endif

protected:
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

	virtual void privateMoveToPosition( const Coord3D *pos, CommandSourceType cmdSource ) override;
	virtual void privateMoveToObject( Object *obj, CommandSourceType cmdSource ) override;
	virtual void privateMoveToAndEvacuate( const Coord3D *pos, CommandSourceType cmdSource ) override;
	virtual void privateMoveToAndEvacuateAndExit( const Coord3D *pos, CommandSourceType cmdSource ) override;
	virtual void privateIdle(CommandSourceType cmdSource) override;
	virtual void privateTightenToPosition( const Coord3D *pos, CommandSourceType cmdSource ) override;
	virtual void privateFollowWaypointPath( const Waypoint *way, CommandSourceType cmdSource ) override;
	virtual void privateFollowWaypointPathAsTeam( const Waypoint *way, CommandSourceType cmdSource ) override;
	virtual void privateFollowWaypointPathExact( const Waypoint *way, CommandSourceType cmdSource ) override;
	virtual void privateFollowWaypointPathAsTeamExact( const Waypoint *way, CommandSourceType cmdSource ) override;
	virtual void privateFollowPath( std::vector<Coord3D>* path, Object *ignoreObject, CommandSourceType cmdSource, Bool exitProduction ) override;
	virtual void privateFollowPathAppend( const Coord3D *pos, CommandSourceType cmdSource ) override;
	virtual void privateAttackObject( Object *victim, Int maxShotsToFire, CommandSourceType cmdSource ) override;
	virtual void privateForceAttackObject( Object *victim, Int maxShotsToFire, CommandSourceType cmdSource ) override;
	virtual void privateGuardRetaliate( Object *victim, const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource ) override;
	virtual void privateAttackTeam( const Team *team, Int maxShotsToFire, CommandSourceType cmdSource ) override;
	virtual void privateAttackPosition( const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource ) override;
	virtual void privateAttackMoveToPosition( const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource ) override;
	virtual void privateAttackFollowWaypointPath( const Waypoint *way, Int maxShotsToFire, Bool asTeam, CommandSourceType cmdSource ) override;
	virtual void privateHunt( CommandSourceType cmdSource ) override;
	virtual void privateRepair( Object *obj, CommandSourceType cmdSource ) override;
#ifdef ALLOW_SURRENDER
	virtual void privatePickUpPrisoner( Object *prisoner, CommandSourceType cmdSource ) override;
	virtual void privateReturnPrisoners( Object *prison, CommandSourceType cmdSource ) override;
#endif
	virtual void privateResumeConstruction( Object *obj, CommandSourceType cmdSource ) override;
	virtual void privateGetHealed( Object *healDepot, CommandSourceType cmdSource ) override;
	virtual void privateGetRepaired( Object *repairDepot, CommandSourceType cmdSource ) override;
	virtual void privateEnter( Object *obj, CommandSourceType cmdSource ) override;
	virtual void privateDock( Object *obj, CommandSourceType cmdSource ) override;
	virtual void privateExit( Object *objectToExit, CommandSourceType cmdSource ) override;
	virtual void privateExitInstantly( Object *objectToExit, CommandSourceType cmdSource ) override;
	virtual void privateEvacuate( Int exposeStealthUnits, CommandSourceType cmdSource ) override;
	virtual void privateEvacuateInstantly( Int exposeStealthUnits, CommandSourceType cmdSource ) override;
	virtual void privateExecuteRailedTransport( CommandSourceType cmdSource ) override;
	virtual void privateGoProne( const DamageInfo *damageInfo, CommandSourceType cmdSource ) override;
	virtual void privateGuardTunnelNetwork( GuardMode guardMode, CommandSourceType cmdSource ) override;
	virtual void privateGuardPosition( const Coord3D *pos, GuardMode guardMode, CommandSourceType cmdSource ) override;
	virtual void privateGuardObject( Object *objectToGuard, GuardMode guardMode, CommandSourceType cmdSource ) override;
	virtual void privateGuardArea( const PolygonTrigger *areaToGuard, GuardMode guardMode, CommandSourceType cmdSource ) override;
	virtual void privateAttackArea( const PolygonTrigger *areaToGuard, CommandSourceType cmdSource ) override;
	virtual void privateHackInternet( CommandSourceType cmdSource ) override;
	virtual void privateFaceObject( Object *target, CommandSourceType cmdSource ) override;
	virtual void privateFacePosition( const Coord3D *pos, CommandSourceType cmdSource ) override;
	virtual void privateRappelInto( Object *target, const Coord3D& pos, CommandSourceType cmdSource ) override;
	virtual void privateCombatDrop( Object *target, const Coord3D& pos, CommandSourceType cmdSource ) override;
	virtual void privateCommandButton( const CommandButton *commandButton, CommandSourceType cmdSource ) override;
	virtual void privateCommandButtonPosition( const CommandButton *commandButton, const Coord3D *pos, CommandSourceType cmdSource ) override;
	virtual void privateCommandButtonObject( const CommandButton *commandButton, Object *obj, CommandSourceType cmdSource ) override;
	virtual void privateWander( const Waypoint *way, CommandSourceType cmdSource ) override;
	virtual void privateWanderInPlace( CommandSourceType cmdSource ) override;
	virtual void privatePanic( const Waypoint *way, CommandSourceType cmdSource ) override;
	virtual void privateBusy( CommandSourceType cmdSource ) override;
	virtual void privateMoveAwayFromUnit( Object *unit, CommandSourceType cmdSource ) override;
	virtual Bool computePath( PathfindServicesInterface *pathfinder, Coord3D *destination ) override;
	virtual Bool computeAttackPath(PathfindServicesInterface *pathfinder, const Object *victim, const Coord3D* victimPos ) override;
	virtual void setGoalPositionClipped(const Coord3D* in, CommandSourceType cmdSource) override;
	virtual Bool isAllowedToRespondToAiCommands(const AICommandParms* parms) const override;
	virtual AttitudeType getAttitude() const override;
	virtual UpdateSleepTime doLocomotor() override;
	virtual UpdateSleepTime updateAttackingLocomotorSet() override;
	virtual void chooseGoodLocomotorFromCurrentSet() override;
	virtual void setLastCommandSource( CommandSourceType source ) override;
	virtual AIStateMachine* makeStateMachine() override;
	virtual Bool getTreatAsAircraftForLocoDistToGoal() const override;
	virtual void wakeUpNow() override;
	virtual Bool chooseLocomotorSetExplicit(LocomotorSetType wst) override;

#ifdef ALLOW_SURRENDER
	void doSurrenderUpdateStuff();
#endif

	Bool blockedBy( Object *other );	///< Returns true if we are blocked by "other"
	Bool needToRotate();	///< Returns true if we are not pointing in the right direction for movement.
	Real calculateMaxBlockedSpeed( Object *other ) const;

	UnsignedInt		m_nextEnemyScanTime;	///< how long until the next enemy scan
	Coord3D				m_requestedDestination2;
	LocomotorSet	m_locomotorSet;
	Locomotor*		m_curLocomotor;
	Bool					m_fixLocoInPostProcess;
#ifdef ALLOW_DEMORALIZE
	UnsignedInt		m_demoralizedFramesLeft;
#endif
#ifdef ALLOW_SURRENDER
	UnsignedInt		m_surrenderedFramesLeft;	///< Non-zero when in a surrendered state
	Int						m_surrenderedPlayerIndex;	///< if surrendered, the playerindex to whom we are surrendered, or -1 if available for everyone
#endif
};
