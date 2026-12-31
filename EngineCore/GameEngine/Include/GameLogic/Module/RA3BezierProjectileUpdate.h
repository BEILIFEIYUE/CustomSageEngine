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
// RA3BezierProjectileUpdate.h -- CustomSageEngine: unified Red Alert 3 / SAGE BezierProjectileBehavior
// (IDA RA3 1.12: 0x00488FE0 ModuleData, 0x0074B390 ctor, 0x007B0040 launch, 0x0077B6C0 fireAtPos,
// 0x00760FB0 calcFlightPath, 0x007D8670 update, 0x006E0FB0 stepPath, 0x007C3640 handleImpact,
// 0x007B0420 detonate, 0x007A02F0 land/finish, 0x007B0F10 bounce, 0x006E1290 getSweepSegment).
//
// Unifies both usages of retail RA3 BezierProjectileBehavior:
//   1. Standalone projectile objects (KINDOF_PROJECTILE): missiles, V4 rockets, MIRVs, carrier
//      drone missiles, torpedoes, shurikens, satchel charges, etc., launched via
//      ProjectileUpdateInterface and swept/pulled by ShieldSphereUpdate & MagneticEffectUpdate.
//   2. Unit self-projectiles (ProjectileSelf): Sickle leap, Dolphin jump, War Dog / Bear maul,
//      Terror Drone leap, Burst Drone attach flight, Yari kamikaze dive, Final Squadron dive,
//      launched via launch() while holding the unit in place (DISABLED_HELD, THROWN_PROJECTILE).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/GameType.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/KindOf.h"
#include "Common/STLTypedefs.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/CollideModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponBonusConditionFlags.h"
#include "WWMath/matrix3d.h"

#include <vector>

class SageFXList;
class ParticleSystemTemplate;
class WeaponBonus;
class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
class RA3BezierProjectileUpdateModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_maxLifespan;
	Real m_firstHeight = 0.0f;
	Real m_firstHeightMax = -1e30f;				///< > m_firstHeight: random/deterministic range [m_firstHeight, m_firstHeightMax]
	Real m_secondHeight = 0.0f;
	Real m_secondHeightMax = -1e30f;
	Real m_firstPercentIndent = 0.33f;
	Real m_secondPercentIndent = 0.66f;
	Real m_ra3FirstPercentIndentRaw = -1.0f;	///< compiled float as stored in binary asset (< 0: unset)
	Real m_ra3SecondPercentIndentRaw = -1.0f;
	Bool m_ignoreTerrainHeight = FALSE;			///< IGNORE_TERRAIN_HEIGHT (0x40): use First/SecondPercentHeight between P0.z and P3.z
	Real m_firstPercentHeight = 0.0f;			///< +188 FirstPercentHeight
	Real m_secondPercentHeight = 0.0f;			///< +192 SecondPercentHeight
	Real m_curveFlattenMinDist = 0.0f;			///< +196 CurveFlattenMinDist
	Real m_sidewaysDrift = 0.0f;				///< +228 SidewaysDrift
	Bool m_pingPongSidewaysDrift = FALSE;		///< PING_PONG_SIDEWAYS_DRIFT (0x80)
	Int m_maxPathPoints = 0;					///< retail RA3 cap: 42
	Real m_acceleration = 0.0f;					///< +240 Acceleration (per logic frame^2)
	Bool m_fireStraightThenCurve = FALSE;		///< FIRE_STRAIGHT_THEN_CURVE (0x10000)
	Real m_straightDistance = 0.0f;				///< +16 StraightDistance

	Real m_flightPathAdjustDistPerFrame = 0.0f;	///< FlightPathAdjustDistPerSecond converted to per-frame
	Real m_ra3FlightPathAdjustRaw = -1.0f;		///< +184 FlightPathAdjustDistPerSecond raw per-frame cap (< 0: unset)
	Bool m_dontTrackTarget = FALSE;				///< DONT_TRACK_TARGET (0x800)
	Bool m_adjustStraightOnly = FALSE;			///< ADJUST_STRAIGHT_ONLY (0x100)
	Bool m_ignoreContactPoints = FALSE;			///< IGNORE_CONTACT_POINTS (0x4000)
	Bool m_useAttachPosOnVictim = FALSE;		///< USE_ATTACHPOS_ON_VICTIM (0x2000)
	Real m_targetVectorOffset = 0.0f;			///< +236 TargetVectorOffset
	Bool m_targetOffsetAlongVec = FALSE;		///< TARGET_OFFSET_ALONG_TARGET_VECTOR (0x8000)

	Bool m_torpedo = FALSE;						///< +12 Type == TORPEDO (1)
	Bool m_orientToFlightPath = FALSE;			///< ORIENT_TO_FLIGHT_PATH (0x4)
	Bool m_tumbleRandomly = FALSE;				///< TUMBLE_RANDOMLY (0x1)
	Bool m_crushStyle = FALSE;					///< CRUSH_STYLE (0x8)
	Bool m_dontSetNoAttackStatus = FALSE;		///< DONT_SET_NO_ATTACK_STATUS (0x400)

	Bool m_detonateCallsKill = FALSE;			///< DETONATE_CALLS_KILL (0x2)
	Bool m_noDetonate = FALSE;					///< NO_DETONATE (0x10)
	Bool m_dieOnImpact = FALSE;					///< DIE_ON_IMPACT (0x20)
	Bool m_dontDieOnDetonate = FALSE;			///< DONT_DIE_ON_DETONATE (0x200)
	Bool m_detonateOnApex = FALSE;				///< DETONATE_ON_APEX (0x1000)
	Bool m_onlyOnCollision = FALSE;				///< DONT_DETONATE_WITHOUT_COLLISION (0x20000)

	Real m_maxDistanceToTravel = 0.0f;			///< +232 MaxDistanceToTravel (0: unlimited)
	const SageFXList *m_maxDistanceReachedFX = nullptr;	///< +168 MaxDistanceReachedFX
	const SageFXList *m_groundHitFX = nullptr;		///< +164 GroundHitFX
	const WeaponTemplate *m_groundHitWeapon = nullptr;	///< +176 GroundHitWeapon

	Int m_bounceCount = 0;						///< +60 BounceCount
	Real m_bounceDistance = 0.0f;				///< +64 BounceDistance
	Real m_bounceFirstHeight = 0.0f;			///< +68 BounceFirstHeight
	Real m_bounceSecondHeight = 0.0f;			///< +72 BounceSecondHeight
	Real m_bounceFirstPercentIndent = 0.0f;		///< +76 BounceFirstPercentIndent
	Real m_bounceSecondPercentIndent = 0.0f;	///< +80 BounceSecondPercentIndent
	const SageFXList *m_groundBounceFX = nullptr;	///< +172 GroundBounceFX
	const WeaponTemplate *m_groundBounceWeapon = nullptr;	///< +180 GroundBounceWeapon

	UnsignedInt m_finalStuckTime = 0;			///< +52 FinalStuckTime (frames)
	UnsignedInt m_preLandingStateTime = 0;		///< +56 PreLandingStateTime (frames)
	Real m_preLandingSeconds = 0.0f;			///< +56 PreLandingStateTime as the data has it

	RA3BezierProjectileUpdateModuleData();

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3BezierProjectileUpdate : public UpdateModule, public ProjectileUpdateInterface, public CollideModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3BezierProjectileUpdate, "RA3BezierProjectileUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3BezierProjectileUpdate, RA3BezierProjectileUpdateModuleData )

public:
	RA3BezierProjectileUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// Find RA3BezierProjectileUpdate on obj (whether standalone projectile or self-projectile unit)
	static RA3BezierProjectileUpdate *of(const Object *obj);

	// UpdateModuleInterface / BehaviorModule
	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override;
	virtual void onDelete() override;
	virtual ProjectileUpdateInterface *getProjectileUpdateInterface() override;

	// ProjectileUpdateInterface (standalone KINDOF_PROJECTILE Bezier projectiles)
	virtual void projectileLaunchAtObjectOrPosition(const Object *victim, const Coord3D *victimPos, const Object *launcher, WeaponSlotType wslot, Int specificBarrelToUse, const WeaponTemplate *detWeap, const ParticleSystemTemplate *exhaustSysOverride) override;
	virtual void projectileFireAtObjectOrPosition(const Object *victim, const Coord3D *victimPos, const WeaponTemplate *detWeap, const ParticleSystemTemplate *exhaustSysOverride) override;
	virtual Bool projectileHandleCollision(Object *other) override;
	virtual Bool projectileGetImpactPosition(Coord3D *pos) const override { *pos = m_flightPathEnd; return m_launcherID != INVALID_ID || m_state == STATE_FLYING; }
	virtual Bool projectileIsArmed() const override { return true; }
	virtual ObjectID projectileGetLauncherID() const override { return m_launcherID; }
	/// (Uprising: the projectile interface's +44) the weapon it goes off with
	const WeaponTemplate *rauDetonationWeapon() const { return m_detonationWeaponTmpl; }
	virtual void setFramesTillCountermeasureDiversionOccurs(UnsignedInt frames) override { (void)frames; }
	virtual void projectileNowJammed() override {}
	virtual void setStoredTarget(ObjectID id) override { m_ra3StoredTargetID = id; }
	virtual void setDirectShot(Bool direct) override { m_ra3Direct = direct; }

	// CollideModuleInterface: only for a projectile without a physics module, which would hand the collisions on (RA3PhysicsBehavior::onCollide)
	// or a unit that flies itself
	virtual CollideModuleInterface *getCollide() override;
	virtual void onCollide(Object *other, const Coord3D *, const Coord3D *) override { projectileHandleCollision(other); }
	virtual Bool wouldLikeToCollideWith(const Object *) const override { return FALSE; }
	virtual Bool isHijackedVehicleCrateCollide() const override { return FALSE; }
	virtual Bool isSabotageBuildingCrateCollide() const override { return FALSE; }
	virtual Bool isCarBombCrateCollide() const override { return FALSE; }
	virtual Bool isRailroad() const override { return FALSE; }
	virtual Bool isSalvageCrateCollide() const override { return FALSE; }

	// ShieldSphereUpdate / MagneticEffectUpdate / FireWeaponWhenDeadBehavior / ScatterProjectileNugget hooks
	void ra3Redirect(const Object *victim);
	void ra3ComesDown(const Coord3D &at);		///< 761920
	void cc3ScatterDestination(const Coord3D &at);	///< CC3 1.9 0x6475D7
	ObjectID getVictimID() const { return m_victimID; }
	const Coord3D &getRA3Destination() const { return m_flightPathEnd; }
	ObjectID getRA3StoredTarget() const { return m_ra3StoredTargetID; }
	Bool ra3Registered() const { return m_ra3Registered; }
	Bool ra3SweepSegment(Coord3D &from, Coord3D &to) const;
	void ra3ShieldGoOff(const Coord3D &at, ObjectID shieldOwner);
	Int ra3MagnetPull(const Object *armor, Real minPull, Real maxPull);
	void ra3MagnetRelease();
	Bool ra3IsMagnetized() const { return m_ra3Magnetized; }
	void ra3SetMagnetized(Bool on) { m_ra3Magnetized = on; }

	// Self-Projectile (ProjectileSelf) unit flight entrypoints
	Bool launch(const WeaponTemplate *weapon, const Object *target, const Coord3D &pos, Bool idle = TRUE);
	Bool isBusy() const { return m_state != STATE_IDLE; }
	static Bool isDetonating() { return s_detonating; }
	static Bool ra3BiteSplitOn();
	void ra3FireHalf(const WeaponTemplate *weapon, const Object *source, const Object *victim, const Coord3D &at, const WeaponBonus &bonus);
	static Int ra3TakeSplitPhase(const WeaponTemplate *w)
	{
		if (w == nullptr || w != s_ra3SplitWeapon)
			return 0;
		const Int p = s_ra3SplitPhase;
		s_ra3SplitPhase = 0;
		s_ra3SplitWeapon = nullptr;
		return p;
	}
	static Bool ra3LandsNow() { return s_ra3LandNow; }
	static Real highestOnTheWay(const Coord3D &from, const Coord3D &to);	///< 8E7400
	static Bool ra3SelfWarheadNowOn();
	static Bool ra3FlightAxis(const Object *obj, Coord3D &axis);

private:
	enum State { STATE_IDLE = 0, STATE_FLYING = 1, STATE_STUCK = 2 };

	static Bool s_detonating;
	static Int s_ra3SplitPhase;
	static const WeaponTemplate *s_ra3SplitWeapon;
	static Bool s_ra3LandNow;

	// Red Alert 3's flight
	Bool ownFlight() const;		///< it flies the 1.12 way: Red Alert 3 and Uprising, without the _OLD switch for its kind
	void takeOff(const Object *victim, const Coord3D *place, const Object *launcher, const WeaponTemplate *weapon, Bool toThePlace = FALSE);	///< 7B0040
	Real speedTo(const Coord3D &to) const;
	void flyTo(const Coord3D &to);					///< 77B6C0
	void buildPath(Bool fresh, Bool straight = FALSE);						///< 760FB0
	void meetDome();											///< 7D0C10
	UpdateSleepTime flightUpdate();				///< 7D8670
	void followTarget();
	Int advance(Coord3D &at);							///< 6E0FB0
	void placeAlongWay(const Coord3D &at);	///< 7B08D0
	Bool staysInTheAir();									///< 6E0E70
	Bool wentFarEnough();									///< 6E1190
	Bool runsInto(const Object *other) const;	///< 791FD0
	void backOutOf(const Object *other);		///< 6E0C70
	Bool hit(Object *other);							///< 7C3640
	void bounce();												///< 7B0F10
	void goOff();													///< 7B0420
	void finishFlight();									///< 7A02F0
	void deal(Object *victim, const Coord3D &at);
	void killSelf(DeathType death, ObjectID by);
	UpdateSleepTime stuckUpdate();
	void letGo();
	void ra3GoOffAt(const Coord3D &at, const char *why, const Object *by);

	// The flight before (RA3BezierProjectileUpdateOld.inl): Command & Conquer 3's, Kane's Wrath's
	void projectileLaunchAtObjectOrPositionOld(const Object *victim, const Coord3D *victimPos, const Object *launcher, WeaponSlotType wslot, Int specificBarrelToUse, const WeaponTemplate *detWeap, const ParticleSystemTemplate *exhaustSysOverride);
	void projectileFireAtObjectOrPositionOld(const Object *victim, const Coord3D *victimPos, const WeaponTemplate *detWeap, const ParticleSystemTemplate *exhaustSysOverride);
	Bool projectileHandleCollisionOld(Object *other);
	void ra3PickAimOld(const Object *victim, const WeaponTemplate *weapon, Coord3D &aim);
	void ra3RedirectOld(const Object *victim);
	UpdateSleepTime updateProjectileFlightOld();
	Bool calcFlightPathOld(Bool recalcNumSegments);
	void detonateProjectileOld();
	void finishProjectileNoDetonateOld();
	Bool bounceProjectileOld();
	void ra3GoOffAtOld(const Coord3D &at, const char *why, const Object *by);
	Bool recordUniqueHitTargetOld(ObjectID id);
	Bool launchOld(const WeaponTemplate *weapon, const Object *target, const Coord3D &pos, Bool idle);
	UpdateSleepTime updateSelfFlightOld();
	void selfControlPointsOld(Coord3D p[4]) const;
	void detonateSelfOld();
	void landSelfOld(Bool releaseNow = TRUE);
	Bool bounceSelfOld();
	void releaseSelfOld();

	Int m_state = STATE_IDLE;
	Bool m_isSelfFlight = FALSE;

	// Shared / standalone projectile state
	ObjectID m_launcherID = INVALID_ID;
	ObjectID m_victimID = INVALID_ID;
	ObjectID m_ra3StoredTargetID = INVALID_ID;
	Bool m_ra3Direct = FALSE;
	Bool m_ra3HasLocalAim = FALSE;
	Bool m_ra3AimFixed = FALSE;
	Coord3D m_ra3LocalAim;
	Bool m_ra3HasTargetVecOffset = FALSE;
	Coord3D m_ra3TargetVecLocal;
	const WeaponTemplate *m_detonationWeaponTmpl = nullptr;
	UnsignedInt m_lifespanFrame = 0;
	VecCoord3D m_flightPath;
	Coord3D m_flightPathStart;
	Coord3D m_flightPathEnd;
	Real m_flightPathSpeed = 0.0f;
	Int m_flightPathSegments = 0;
	Int m_currentFlightPathStep = 0;
	Real m_ra3Speed = 0.0f;
	Real m_ra3Gone = 0.0f;
	Bool m_ra3AtSpeed = TRUE;
	Real m_ra3Travelled = 0.0f;
	Bool m_fireStraightActive = FALSE;
	Int m_bounceCount = 0;
	std::vector<ObjectID> m_hitTargets;
	Real m_curveScale = 1.0f;							///< +156: less than 1 nearer than CurveFlattenMinDist
	Real m_curveHeight[2] = { 0.0f, 0.0f };		///< +160, +164: the two inner points' heights
	Coord3D m_curveDrift[2];							///< +168, +180: how far they are moved aside
	Int m_domeStep = -1;									///< +196: the point of its way in the dome it stops at (not saved: found again); -1 none
	Coord3D m_nextPlace;									///< (the object's +552) where it will be the next frame

	// Shield sphere & magnetic pull state
	Bool m_ra3Registered = FALSE;
	Bool m_ra3HitShieldFlag = FALSE;
	ObjectID m_shieldOwner = INVALID_ID;	///< whose (not saved: it goes off at once)
	Bool m_ra3Magnetized = FALSE;
	Bool m_ra3Captured = FALSE;
	UnsignedInt m_ra3BirthFrame = 0;
	Coord3D m_ra3LaunchFrom;
	UnsignedInt m_ra3StepFrame = 0;
	WeaponBonusConditionFlags m_extraBonusFlags = 0;
	Bool m_hasDetonated = FALSE;

	// Self-projectile flight state
	Real m_selfFirstHeight = 0.0f;
	Real m_selfSecondHeight = 0.0f;
	Real m_selfDone = 0.0f;
	UnsignedInt m_stuckUntil = 0;
	Bool m_ra3Split = FALSE;
	Coord3D m_ra3Step;
};
