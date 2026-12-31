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

// FILE: RA3ProjectileUpdate.h
// Standalone Red Alert 3 / Uprising ProjectileUpdate module (ProjectileUpdate.xsd):
// BombProjectile (MoveToGround), StraightLineProjectile (MoveInStraightLine),
// BalloonProjectile (BalloonMoveToGround), BezierSplineProjectile (BezierSpline).

#pragma once

#include "Common/AsciiString.h"
#include "Common/GameType.h"
#include "Common/INI.h"
#include "Common/STLTypedefs.h"
#include "GameLogic/Module/CollideModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/WeaponBonusConditionFlags.h"
#include "WWMath/matrix3d.h"

class Object;
class ParticleSystemTemplate;
class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
class RA3ProjectileUpdateModuleData : public UpdateModuleData
{
public:
	enum StateMachineType
	{
		SM_NONE = -1,
		SM_BOMB_PROJECTILE = 0,
		SM_STRAIGHT_LINE_PROJECTILE = 1,
		SM_BALLOON_PROJECTILE = 2,
		SM_BEZIER_SPLINE_PROJECTILE = 3
	};

	// ProjectileUpdateModuleData (ProjectileUpdate.xsd)
	Int m_stateMachine = SM_NONE;			///< StateMachine (0 Bomb, 1 StraightLine, 2 Balloon, 3 BezierSpline)
	Real m_minDetonationHeight = 0.0f;		///< MinDetonationHeight
	Real m_minTargetDistance = 0.0f;		///< MinTargetDistance
	Bool m_launchAtTargetPos = FALSE;		///< Flags LAUNCH_AT_TARGET_POS

	// ProjectileMoveToGroundData (MoveToGround)
	Bool m_bombFall = FALSE;
	Real m_bombInitialSpeed = 0.0f;
	Real m_bombAccel = 0.0f;
	Real m_bombTerminal = 0.0f;
	Real m_bombForwardDamping = 1.0f;
	Real m_bombRotSpeed = 0.0f;
	Real m_bombTerminalRot = 0.0f;

	// ProjectileMoveInStraightLineData (MoveInStraightLine)
	Bool m_straightLine = FALSE;
	Real m_lineMuzzle = 0.0f;
	Real m_lineAccel = 0.0f;
	Real m_lineTerminal = 0.0f;

	// BezierSplineProjectileData (BezierSpline)
	AsciiString m_projectilePath;
	Real m_splineVelocity = 0.0f;
	Real m_splineRange = 0.0f;
	Real m_splineGravity = 1.0f;

	// Fallback flight / legacy compatibility switch parameters (CSE_RA3_BOMB_FALL_OLD / CSE_RA3_STRAIGHT_PROJ_OLD)
	Real m_firstHeight = 0.0f;
	Real m_secondHeight = 0.0f;
	Real m_firstPercentIndent = 0.30f;
	Real m_secondPercentIndent = 0.70f;
	Real m_flightPathAdjustDistPerFrame = 0.0f;
	UnsignedInt m_maxLifespan = 0;
	Bool m_tumbleRandomly = FALSE;
	Bool m_orientToFlightPath = TRUE;
	Bool m_detonateCallsKill = TRUE;

	RA3ProjectileUpdateModuleData();
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3ProjectileUpdate : public UpdateModule, public ProjectileUpdateInterface, public CollideModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ProjectileUpdate, "RA3ProjectileUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ProjectileUpdate, RA3ProjectileUpdateModuleData )

public:
	RA3ProjectileUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor provided by memory pool object

	static RA3ProjectileUpdate *of(const Object *obj);

	// UpdateModuleInterface
	virtual UpdateSleepTime update() override;
	virtual ProjectileUpdateInterface *getProjectileUpdateInterface() override { return this; }

	// ProjectileUpdateInterface
	virtual void projectileLaunchAtObjectOrPosition(const Object *victim, const Coord3D *victimPos, const Object *launcher, WeaponSlotType wslot, Int specificBarrelToUse, const WeaponTemplate *detWeap, const ParticleSystemTemplate *exhaustSysOverride) override;
	virtual void projectileFireAtObjectOrPosition(const Object *victim, const Coord3D *victimPos, const WeaponTemplate *detWeap, const ParticleSystemTemplate *exhaustSysOverride) override;
	virtual Bool projectileHandleCollision(Object *other) override;
	virtual Bool projectileGetImpactPosition(Coord3D *pos) const override { *pos = m_flightPathEnd; return m_launcherID != INVALID_ID; }
	virtual Bool projectileIsArmed() const override { return true; }
	virtual ObjectID projectileGetLauncherID() const override { return m_launcherID; }
	/// (Uprising: the projectile interface's +44) the weapon it goes off with
	const WeaponTemplate *rauDetonationWeapon() const { return m_detonationWeaponTmpl; }
	virtual void setFramesTillCountermeasureDiversionOccurs(UnsignedInt frames) override { (void)frames; }
	virtual void projectileNowJammed() override {}
	virtual void setStoredTarget(ObjectID id) override { m_storedTargetID = id; }
	virtual void setDirectShot(Bool direct) override { m_direct = direct; }

	// CollideModuleInterface: only for a projectile without a physics module, which would hand the collisions on (RA3PhysicsBehavior::onCollide)
	virtual CollideModuleInterface *getCollide() override { return getObject()->getPhysics() == nullptr && !asksItself() ? this : nullptr; }
	/// (7D3BE0) it looks for what it hits in its own update: one with a state machine, unless CSE_RA3_BOMB_TOUCH_OLD=1
	Bool asksItself() const;
	virtual void onCollide(Object *other, const Coord3D *, const Coord3D *) override { projectileHandleCollision(other); }
	virtual Bool wouldLikeToCollideWith(const Object *) const override { return FALSE; }
	virtual Bool isHijackedVehicleCrateCollide() const override { return FALSE; }
	virtual Bool isSabotageBuildingCrateCollide() const override { return FALSE; }
	virtual Bool isCarBombCrateCollide() const override { return FALSE; }
	virtual Bool isRailroad() const override { return FALSE; }
	virtual Bool isSalvageCrateCollide() const override { return FALSE; }

	// ShieldSphereUpdate / MagneticEffectUpdate / FireWeaponWhenDeadBehavior hooks
	void ra3Redirect(const Object *victim);
	ObjectID getVictimID() const { return m_victimID; }
	const Coord3D &getRA3Destination() const { return m_flightPathEnd; }
	ObjectID getRA3StoredTarget() const { return m_storedTargetID; }
	Bool ra3Registered() const { return m_registered; }
	Bool ra3SweepSegment(Coord3D &from, Coord3D &to) const;
	void ra3ShieldGoOff(const Coord3D &at, ObjectID shieldOwner);
	Int ra3MagnetPull(const Object *armor, Real minPull, Real maxPull);
	void ra3MagnetRelease();
	Bool ra3IsMagnetized() const { return m_magnetized; }
	void ra3SetMagnetized(Bool on) { m_magnetized = on; }

	// Retail 0x0075D740 FlingObject launch on StraightLineProjectile (e.g. ParticleCannonProjectile)
	void ra3LaunchFlung(const Coord3D &to, Real speed, UnsignedInt delayFrames);
	Bool ra3FlungTo(Coord3D &out) const;

protected:
	// Red Alert 3's flight
	enum { STAGE_NONE = 0, STAGE_MOVING = 1, STAGE_OVER = 2 };	///< its machine's states: Idle, MoveToGround or MoveInStraightLine, Detonate
	Bool ownStates() const;		///< it flies the 1.12 way: a bomb or a shell of Red Alert 3 or Uprising
	void takeOff(const Object *victim, const Coord3D *place, const Object *launcher, WeaponSlotType wslot, Int barrel, const WeaponTemplate *weapon);	///< 7BB870
	void turnTo(const Coord3D &place);
	void start(const Coord3D &goal, const Coord3D &from);	///< 6EA550, 709680
	Bool isAtItsGoal() const;			///< 6EA3E0
	Bool fall();									///< 7D3BE0
	Bool flyOn();									///< 7096D0
	UpdateSleepTime statesUpdate();		///< 6DAB20
	void goOff(const char *why, const Object *by);	///< 7ABC50
	void moveTo(const Coord3D &at);

	// The flight before (RA3ProjectileUpdateOld.inl)
	void ra3LaunchFlungOld(const Coord3D &to, Real speed, UnsignedInt delayFrames);
	UpdateSleepTime flungUpdateOld();
	void projectileLaunchAtObjectOrPositionOld(const Object *victim, const Coord3D *victimPos, const Object *launcher, WeaponSlotType wslot, Int specificBarrelToUse, const WeaponTemplate *detWeap, const ParticleSystemTemplate *exhaustSysOverride);
	void projectileFireAtObjectOrPositionOld(const Object *victim, const Coord3D *victimPos, const WeaponTemplate *detWeap, const ParticleSystemTemplate *exhaustSysOverride);
	void ra3PickAimOld(const Object *victim, const WeaponTemplate *weapon, Coord3D &aim);
	void ra3RedirectOld(const Object *victim);
	Bool projectileHandleCollisionOld(Object *other);
	void detonateOld();
	Bool ra3SweepSegmentOld(Coord3D &from, Coord3D &to) const;
	void goOff7ABC50Old(const Coord3D &at, const char *why, const Object *by);
	Bool bombFallOnOld() const;
	void bombLaunchOld(const Coord3D &aim);
	UpdateSleepTime bombUpdateOld();
	Real bombHeightOld() const;
	void bombGoOffOld(const char *why);
	void bombDueNowOld(Int why);
	void lineLaunchOld(const Coord3D &aim);
	void lineAdvanceOld();
	Bool lineFlightOnOld() const;
	void lineFlyOld(const Coord3D &aim);
	UpdateSleepTime lineUpdateOld();
	Bool calcFlightPathOld(Bool recalcNumSegments);
	UpdateSleepTime updateOld();

private:
	ObjectID m_launcherID = INVALID_ID;
	ObjectID m_victimID = INVALID_ID;
	ObjectID m_storedTargetID = INVALID_ID;
	Bool m_direct = FALSE;
	Bool m_hasLocalAim = FALSE;
	Bool m_aimFixed = FALSE;
	Coord3D m_localAim;
	const WeaponTemplate *m_detonationWeaponTmpl = nullptr;
	UnsignedInt m_lifespanFrame = 0;

	VecCoord3D m_flightPath;
	Coord3D m_flightPathStart;
	Coord3D m_flightPathEnd;
	Real m_flightPathSpeed = 0.0f;
	Int m_flightPathSegments = 0;
	Int m_currentFlightPathStep = 0;

	// BombProjectile (MoveToGround) runtime state
	Bool m_bombFalling = FALSE;
	Bool m_bombTouched = FALSE;
	UnsignedInt m_bombLaunchFrame = 0;
	Real m_bombSpeed = 0.0f;
	Real m_bombTurned = 0.0f;
	Coord3D m_bombPos;
	Coord3D m_bombTarget;
	Coord3D m_bombPrev;
	Bool m_bombStepped = FALSE;
	Int m_bombDue = 0;

	// ShieldSphereUpdate / MagneticEffectUpdate runtime state
	Bool m_registered = FALSE;
	Bool m_hitShieldFlag = FALSE;
	ObjectID m_shieldOwner = INVALID_ID;	///< whose (not saved: it goes off at once)
	Bool m_magnetized = FALSE;
	Bool m_captured = FALSE;
	UnsignedInt m_birthFrame = 0;
	Coord3D m_launchFrom;
	UnsignedInt m_stepFrame = 0;

	// StraightLineProjectile (MoveInStraightLine) runtime state
	Bool m_lineOn = FALSE;
	Bool m_lineDone = FALSE;
	UnsignedInt m_lineSteps = 0;
	Real m_lineSpeed = 0.0f;
	Coord3D m_linePrev;
	Coord3D m_lineNow;
	Coord3D m_lineStep;
	Coord3D m_lineGoal;
	Bool m_lineFlying = FALSE;

	WeaponBonusConditionFlags m_extraBonusFlags = 0;
	Bool m_hasDetonated = FALSE;

	Int m_stage = STAGE_NONE;
	UnsignedInt m_holdUntil = 0;		///< +88: it does not move before that frame

	// FlingObject flight state (replaces synthetic RA3FlungUpdate)
	Bool m_flungActive = FALSE;
	Bool m_flungOrient = TRUE;
	Real m_flungSpeed = 0.0f;
	UnsignedInt m_flungWaitUntil = 0;
	UnsignedInt m_flungLaunchFrame = 0;
};
