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

// FILE:		DumbProjectileBehavior.h
// Author:	Steven Johnson, July 2002
// Desc:

#pragma once

#include "Common/GameType.h"
#include "Common/GlobalData.h"
#include "Common/STLTypedefs.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/CollideModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponBonusConditionFlags.h"
#include "Common/INI.h"
#include "WWMath/matrix3d.h"

class ParticleSystem;
class FXList;


//-------------------------------------------------------------------------------------------------
class DumbProjectileBehaviorModuleData : public UpdateModuleData
{
public:
	/**
		These four data define a Bezier curve.  The first and last control points are the firer and victim.
	*/
	Real m_firstHeight;					///< The first airborne control point will be this high above the highest intervening terrain
	Real m_secondHeight;				///< And the second, this.
	Real m_firstPercentIndent;	///< The first point will be this percent along the target line
	Real m_secondPercentIndent;	///< And the second, this.
	Real m_ra3FirstPercentIndentRaw;	///< OpenCNC (rules 4, E153 12-05, package 9B: ARP-8 / R42B-26) RA3FirstPercentIndentRaw, below 0 none
	Real m_ra3SecondPercentIndentRaw;	///< (rules 4, E153 12-05, ARP-8) RA3SecondPercentIndentRaw, below 0 none
	UnsignedInt m_maxLifespan;
	Bool m_tumbleRandomly;
	Bool m_orientToFlightPath;
	Bool m_detonateCallsKill;
	Bool m_ra3IgnoreContactPoints = FALSE;	///< OpenCNC (Red Alert 3, rules 4, r25 D 8 (b) step 1): IGNORE_CONTACT_POINTS
	Bool m_ra3DetonateOnApex = FALSE;		///< OpenCNC (Red Alert 3, R5.11): goes off at the top of its flight (DETONATE_ON_APEX: the V4's MIRV)
	Real m_ra3MaxDistance = 0.0f;			///< OpenCNC (rules 4, E179 12-06, NBM-16) RA3MaxDistanceToTravel: past this way come it goes off (6E1190); 0: none
	const FXList *m_ra3MaxDistanceFX = nullptr;	///< (NBM-16) RA3MaxDistanceReachedFX: where it is then (7D8670)
	const FXList *m_ra3GroundHitFX = nullptr;	///< RAU 1.0 E2 (0x007F2AC0 -> 0x007F7F90, +172): BezierProjectile GroundHitFX
	Bool m_ra3Torpedo = FALSE;				///< OpenCNC (Red Alert 3, R11.2 (6)): a torpedo (BezierProjectile Type=TORPEDO): it goes on under the sea's surface
	Bool m_ra3StraightLine = FALSE;			///< OpenCNC (Red Alert 3, IDA round 9, 9.1.1): a straight shell (MoveInStraightLine, no Acceleration): a whole number of its frames
	// OpenCNC (rules 4, E169 12-06, bomb47: claude_docs/pkg_bomb_1206.md) a BombProjectile with MoveToGround falls (GGC_RA3_BOMB_FALL_OLD):
	// its numbers as the data holds them (SageObjectImport's ra3BombFallLines)
	Bool m_ra3BombFall = FALSE;				///< RA3BombFall: StateMachine BombProjectile, Movement MoveToGround
	Real m_ra3BombInitialSpeed = 0.0f;		///< RA3BombInitialSpeed: its fall's speed at the start (distance a frame)
	Real m_ra3BombAccel = 0.0f;				///< RA3BombAccel: added to its speed each frame
	Real m_ra3BombTerminal = 0.0f;			///< RA3BombTerminal: its speed's top
	Real m_ra3BombForwardDamping = 1.0f;	///< RA3BombForwardDamping: no reader here (a weapon's bomb has no sideways speed)
	Real m_ra3BombRotSpeed = 0.0f;			///< RA3BombRotSpeed: RotationSpeedPerSecond, radians a second
	Real m_ra3BombTerminalRot = 0.0f;		///< RA3BombTerminalRot: TerminalRotation, radians
	Real m_ra3MinDetonationHeight = 0.0f;	///< RA3MinDetonationHeight: ProjectileUpdate's MinDetonationHeight
	Real m_ra3MinTargetDistance = 0.0f;		///< RA3MinTargetDistance: ProjectileUpdate's MinTargetDistance
	Bool m_ra3LaunchAtTargetPos = FALSE;	///< RA3LaunchAtTargetPos: its nose to the point fired at, not moved
	// OpenCNC (rules 4, E178 12-06, BOMB-9 / CONST-3: claude_docs/pkg_shield_1206.md; the importer's ra3ShotSweepLines) for the shields' sweep
	Int m_ra3UpdateSM = -1;					///< RA3ProjectileUpdateSM: a ProjectileUpdate's StateMachine (0 bomb, 1 straight line, 2, 3); -1 a BezierProjectile
	Real m_ra3LineMuzzle = 0.0f;			///< RA3LineMuzzle: MoveInStraightLine's MuzzleVelocity (distance a frame)
	Real m_ra3LineAccel = 0.0f;				///< RA3LineAccel: its Acceleration
	Real m_ra3LineTerminal = 0.0f;			///< RA3LineTerminal: its TerminalVelocity
	Real m_ra3LineMinTarget = 0.0f;			///< RA3LineMinTargetDistance: the ProjectileUpdate's MinTargetDistance
	Bool m_ra3LineAtTarget = FALSE;			///< RA3LineLaunchAtTargetPos
	Int							m_garrisonHitKillCount;
	KindOfMaskType	m_garrisonHitKillKindof;			///< the kind(s) of units that can be collided with
	KindOfMaskType	m_garrisonHitKillKindofNot;		///< the kind(s) of units that CANNOT be collided with
	const FXList*		m_garrisonHitKillFX;
	Real m_flightPathAdjustDistPerFrame;
	// Red Alert 3's BezierProjectile (SageObjectImport); not set for Generals data
	Real m_firstHeightMax;			///< when above m_firstHeight, each shot's first height is one between the two
	Real m_secondHeightMax;			///< the same for the second height
	Real m_sidewaysDrift;				///< each shot's curve bends sideways by up to this much
	// (2026-10-29, test4; IDA: BezierProjectileBehavior 0x760FB0, 0x7D8670, 0x6E0FB0)
	Real m_ra3Acceleration = 0.0f;			///< Acceleration: it sets off standing and goes faster by this much a frame (INI: distance a second, a second)
	Int m_ra3MaxPathPoints = 0;				///< the curve's points (one a frame at full speed) are at most this many (Red Alert 3: 42)
	Real m_ra3CurveFlattenMinDist = 0.0f;	///< CurveFlattenMinDist: a shot nearer than this has its heights (and bend) cut to that share
	/// OpenCNC (rules 4, E247 12-13, BEZIER_ADJUST) RA3FlightPathAdjustRaw: the data's FlightPathAdjustDistPerSecond as it is, a frame's cap
	/// of the end's follow (7D8670 / 7D89F9, E2); -1: none (not a Red Alert 3 BezierProjectile)
	Real m_ra3FlightPathAdjustRaw = -1.0f;
	Real m_ra3TargetVectorOffset = 0.0f;	///< TargetVectorOffset (0x7D83F0 / 0x7D8670)
	Bool m_ra3TargetOffsetAlongVec = FALSE;	///< Flags TARGET_OFFSET_ALONG_TARGET_VECTOR
	AsciiString m_ra3ProjectilePath;		///< OpenCNC (rules 4, Phase 1C GLOBAL_SETTINGS_1C: ProjectilePath 0x735180, E1 + E2)
	Bool m_pingPongSidewaysDrift;	///< shots bend to alternate sides


	DumbProjectileBehaviorModuleData();

	static void buildFieldParse(MultiIniFieldParse& p);

};

//-------------------------------------------------------------------------------------------------
class DumbProjectileBehavior : public UpdateModule, public ProjectileUpdateInterface
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( DumbProjectileBehavior, "DumbProjectileBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( DumbProjectileBehavior, DumbProjectileBehaviorModuleData );

public:

	DumbProjectileBehavior( Thing *thing, const ModuleData* moduleData );
	// virtual destructor provided by memory pool object

	// UpdateModuleInterface
	virtual UpdateSleepTime update() override;
	virtual ProjectileUpdateInterface* getProjectileUpdateInterface() override { return this; }

	// ProjectileUpdateInterface
	virtual void projectileLaunchAtObjectOrPosition(const Object *victim, const Coord3D* victimPos, const Object *launcher, WeaponSlotType wslot, Int specificBarrelToUse, const WeaponTemplate* detWeap, const ParticleSystemTemplate* exhaustSysOverride) override;
	virtual void projectileFireAtObjectOrPosition( const Object *victim, const Coord3D *victimPos, const WeaponTemplate *detWeap, const ParticleSystemTemplate* exhaustSysOverride ) override;
	virtual Bool projectileHandleCollision( Object *other ) override;
	/// OpenCNC (Red Alert 3, R5.10): from where it is now to that object instead (an Assault destroyer's black hole armor)
	void ra3Redirect( const Object *victim );
	/// OpenCNC (rules 4, round 25 D section 8 (b) step 1): the contact point on the victim (ra3PickContactPoint) into aim
	void ra3PickAim( const Object *victim, const WeaponTemplate *weapon, Coord3D &aim );
	ObjectID getVictimID() const { return m_victimID; }
	/// OpenCNC (Red Alert 3, R5.11): where its flight ends (a FireWeaponWhenDead's RA3AtDestination)
	const Coord3D &getRA3Destination() const { return m_flightPathEnd; }
	virtual Bool projectileGetImpactPosition( Coord3D *pos ) const override { *pos = m_flightPathEnd; return m_launcherID != INVALID_ID; }
	virtual Bool projectileIsArmed() const override { return true; }
	virtual ObjectID projectileGetLauncherID() const override { return m_launcherID; }
	virtual void setFramesTillCountermeasureDiversionOccurs( UnsignedInt frames ) override {}
	virtual void projectileNowJammed() override {}
	virtual void setRA3StoredTarget( ObjectID id ) override { m_ra3StoredTargetID = id; }
	ObjectID getRA3StoredTarget() const { return m_ra3StoredTargetID; }	///< OpenCNC (r26 D S-7): the object it was fired at
	virtual void setRA3DirectShot( Bool direct ) override { m_ra3Direct = direct; }
	// OpenCNC (rules 4, E178 12-06: claude_docs/pkg_shield_1206.md) the shields' sweep (BOMB-9) and the black hole armors' pull (NBM-11)
	Bool ra3Registered() const { return m_ra3Registered; }	///< in TheShieldSphereManager's table (776A20)
	Bool ra3SweepSegment( Coord3D &from, Coord3D &to ) const;	///< 772C40's step: 6DAB30 / 6E1290 (a straight line's: the original's flight)
	void ra3ShieldGoOff( const Coord3D &at, ObjectID shieldOwner );	///< 772C40: put there, HIT_SHIELD_SPHERE, its interface's 7ABC50
	Int ra3MagnetPull( const Object *armor, Real minPull, Real maxPull );	///< 723A10: 0 not yet (born 2 frames before), 1 pulled, 2 on it (gone off)
	void ra3MagnetRelease();	///< 7AB430: its interface's 7ABC50 where it is
	Bool ra3IsMagnetized() const { return m_ra3Magnetized; }	///< MAGNETIZED (216): a black hole armor has it
	void ra3SetMagnetized( Bool on ) { m_ra3Magnetized = on; }

protected:

	void positionForLaunch(const Object *launcher, WeaponSlotType wslot, Int specificBarrelToUse);
	void detonate();
	/// OpenCNC (rules 4, E169 12-06, bomb47) a BombProjectile with MoveToGround falls (RA3BombFall, rules 4, GGC_RA3_BOMB_FALL_OLD not 1)
	Bool ra3BombFallOn() const;
	void ra3BombLaunch( const Coord3D &aim );	///< its start (7BB870 / 6EA550): no curve
	UpdateSleepTime ra3BombUpdate();		///< a frame of its fall (7D3BE0 / 6EA600 / 7B56C0)
	Real ra3BombHeight() const;				///< its height above the sea's surface or the ground, a bridge's deck (709610 / 7E2A90)
	void ra3BombGoOff( const char *why );	///< goes off where it is (7ABC50)
	void ra3LineLaunch( const Coord3D &aim );	///< (E178, CONST-3: 709680 / 6EA4A0) a StraightLineProjectile's flight as the original's
	void ra3LineAdvance();		///< (E178, CONST-3: 7096D0) a frame of it
	void ra3GoOff7ABC50( const Coord3D &at, const char *why, const Object *by );	///< (E178) 7ABC50: a StraightLineProjectile on its target
	void ra3MoveTo( const Coord3D &at );	///< (E178) where it is (a falling bomb's own too)
	void ra3BombDueNow( Int why );			///< (BOMB-13) a test passed: it goes off at its next update (DetonateState)
	/// OpenCNC (rules 4, E211 12-08, 9-1 STRAIGHT_PROJ: R48C-4 / -5 / -28) a StraightLineProjectile flies the original's line as its own
	/// flight (a Red Alert 3 game of rules 4, MuzzleVelocity > 0, GGC_RA3_STRAIGHT_PROJ_OLD not 1)
	Bool ra3LineFlightOn() const;
	void ra3LineFly( const Coord3D &aim );	///< (E211) its start (7BB870 / 709680): the line flown, no curve
	UpdateSleepTime ra3LineUpdate();		///< (E211) a frame of it (7096D0, 7FDD60; DetonateState C1DFA0 -> 6EA390 -> 7ABC50)

private:

	ObjectID							m_launcherID;							///< ID of object that launched us (zero if not yet launched)
	ObjectID							m_victimID;								///< ID of object we are targeting (zero if not yet launched)
	ObjectID							m_ra3StoredTargetID;			///< OpenCNC (Red Alert 3, R11.2 (8)): setRA3StoredTarget
	Bool									m_ra3Direct;							///< OpenCNC (rules 4, round 24 D (d)): setRA3DirectShot
	Bool									m_ra3HasLocalAim;					///< OpenCNC (rules 4, r25 D 8 (b) step 1): m_ra3LocalAim holds its contact point
	Bool									m_ra3AimFixed;						///< and the victim is a STRUCTURE or IMMOBILE: not followed (7D8670)
	Coord3D								m_ra3LocalAim;						///< the contact point in the victim's frame
	const WeaponTemplate*	m_detonationWeaponTmpl;		///< weapon to fire at end (or null)
	UnsignedInt						m_lifespanFrame;					///< if we haven't collided by this frame, blow up anyway
	VecCoord3D						m_flightPath;							///< The frame by frame flight path in a Bezier curve
	Coord3D								m_flightPathStart;				///< where flight path started (in case we must regen it)
	Coord3D								m_flightPathEnd;					///< where flight path ends (in case we must regen it)
	Real									m_flightPathSpeed;				///< flight path speed (in case we must regen it)
	Int										m_flightPathSegments;			///< number of segments in the flightpath (in case we must regen it)
	Int										m_currentFlightPathStep;	///< Our current index in the flight path vector.  Quicker than popping off.
	Real									m_ra3Speed = 0.0f;				///< OpenCNC (Red Alert 3): with m_ra3Acceleration, its speed now (distance a frame)
	Real									m_ra3Gone = 0.0f;				///< and how far along the curve it has gone
	Bool									m_ra3AtSpeed = TRUE;			///< up to speed: a point of the curve a frame from now on
	// OpenCNC (rules 4, E169 12-06, bomb47) a falling bomb (ra3BombLaunch / ra3BombUpdate)
	Bool									m_ra3BombFalling = FALSE;		///< launched as a falling bomb
	Bool									m_ra3BombTouched = FALSE;		///< ran into its victim (the collision: the test at its next update)
	UnsignedInt						m_ra3BombLaunchFrame = 0;		///< the frame it was launched in (not stepped then)
	Real									m_ra3BombSpeed = 0.0f;			///< its fall's speed (distance a frame)
	Real									m_ra3BombTurned = 0.0f;			///< how far it has turned about its own Y axis
	Coord3D								m_ra3BombPos;							///< where it is (its own: a drift of its physics is not kept)
	Coord3D								m_ra3BombTarget;					///< its target point: the ground under where it was launched
	Coord3D								m_ra3BombPrev;						///< where its last step started (the shields' sweep)
	Bool									m_ra3BombStepped = FALSE;		///< it has stepped (m_ra3BombPrev holds a step's start)
	Int										m_ra3BombDue = 0;					///< (BOMB-13) its test passed (1 height, 2 its victim, 3 its target point): off at its next update
	Real									m_ra3Travelled = 0.0f;			///< OpenCNC (rules 4, E179 12-06, NBM-16) the way it has come since it was fired (6E1190's +0xC0)
	// OpenCNC (rules 4, E178 12-06) the shields' sweep and the black hole armors' pull (saved, version 9)
	Bool									m_ra3Registered = FALSE;		///< in TheShieldSphereManager's table (776A20)
	Bool									m_ra3HitShieldFlag = FALSE;	///< HIT_SHIELD_SPHERE (175): a shield caught it
	Bool									m_ra3Magnetized = FALSE;		///< MAGNETIZED (216)
	Bool									m_ra3Captured = FALSE;			///< pulled: its own update stopped (723A10's interface slot 8, 6F4D90 / 6E0C20)
	UnsignedInt						m_ra3BirthFrame = 0;				///< its launch's frame (723A10's birth + 2: STAND-IN, the launch for the creation)
	Coord3D								m_ra3LaunchFrom;						///< its launcher's position at its launch (723A10's interface slot 9: 7BB870 +4 / 7B0040 +12)
	UnsignedInt						m_ra3StepFrame = 0;					///< the last frame its own update ran (6FD340's +0x236: STAND-IN)
	Bool									m_ra3LineOn = FALSE;				///< a StraightLineProjectile's flight as the original's (CONST-3)
	Bool									m_ra3LineDone = FALSE;			///< it came within MinTargetDistance of its target point
	UnsignedInt						m_ra3LineSteps = 0;					///< its steps
	Real									m_ra3LineSpeed = 0.0f;			///< its speed (distance a frame)
	Coord3D								m_ra3LinePrev;							///< where its last step started
	Coord3D								m_ra3LineNow;								///< where it is on it
	Coord3D								m_ra3LineStep;							///< its step
	Coord3D								m_ra3LineGoal;							///< its target point
	Bool m_ra3LineFlying = FALSE;	///< OpenCNC (rules 4, E211 12-08, 9-1) it flies its line (ra3LineFly), not the curve (saved, version 11)
	Bool m_ra3HasTargetVecOffset = FALSE;	///< TargetVectorOffset local offset active (saved, version 12)
	Coord3D m_ra3TargetVecLocal;	///< TargetVectorOffset in victim's local frame (saved, version 12)
	WeaponBonusConditionFlags		m_extraBonusFlags;

  Bool                  m_hasDetonated;           ///<

	Bool calcFlightPath(Bool recalcNumSegments);
#if defined(RTS_DEBUG)
	void displayFlightPath();	///< Uses little debug icons in worldspace to show the path chosen when it is decided upon
#endif

};
