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

// AIUpdate.h //
// AI interface
// Author: Michael S. Booth, 2001-2002

#pragma once

#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIStateMachine.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LocomotorSet.h"
#include "GameLogic/RA3Push.h"	// OpenCNC (rules 4, M3)
#include "GameLogic/WeaponEffect.h"

class AIGroup;
class AIStateMachine;
class SpecialPowerTemplate;	// (S-A2) ra3KeepPowerOrder
class AttackPriorityInfo;
class DamageInfo;
class DozerAIInterface;
class Object;
class Path;
class PathfindServicesInterface;
class PathNode;
class PhysicsBehavior;
class RA3Mover;
#ifdef ALLOW_SURRENDER
class POWTruckAIUpdateInterface;
#endif
class SupplyTruckAIInterface;
class TurretAI;
class TurretAIData;
class PartitionFilter;	// OpenCNC (rules 4, E254 12-14, TURRET_ARC_PICK) getNextMoodTarget's
class Waypoint;
class WorkerAIInterface;
class HackInternetAIInterface;
class AssaultTransportAIInterface;
class JetAIUpdate;

enum AIStateType CPP_11(: Int);
enum HordeActionType CPP_11(: Int);
enum ObjectID CPP_11(: Int);


//-------------------------------------------------------------------------------------------------
const Real FAST_AS_POSSIBLE = 999999.0f;

//-------------------------------------------------------------------------------------------------
//
// Note: these values are saved in save files, so you MUST NOT REMOVE OR CHANGE
// existing values!
//
enum LocomotorSetType CPP_11(: Int)
{
	LOCOMOTORSET_INVALID = -1,

	LOCOMOTORSET_NORMAL = 0,
	LOCOMOTORSET_NORMAL_UPGRADED,
	LOCOMOTORSET_FREEFALL,
	LOCOMOTORSET_WANDER,
	LOCOMOTORSET_PANIC,
	LOCOMOTORSET_TAXIING,			// set used for normally-airborne items while taxiing on ground
	LOCOMOTORSET_SUPERSONIC,	// set used for high-speed attacks
	LOCOMOTORSET_SLUGGISH,		// set used for abnormally slow (but not damaged) speeds
	LOCOMOTORSET_ATTACKING,		// OpenCNC (Red Alert 3): set used while attacking (the submarines come up to fire)
	LOCOMOTORSET_EXITING_PRODUCTION,	// OpenCNC (Red Alert 3, P-D PF-15): set used while leaving its factory (17 EXITING_PRODUCTION_STRUCTURE)
	LOCOMOTORSET_SPECIALABILITY_ACTIVE,	// OpenCNC (Uprising RU1-18): set used while deployed / ability active (18 SPECIALABILITY_ACTIVE)

	LOCOMOTORSET_COUNT
};

//-------------------------------------------------------------------------------------------------
enum GuardTargetType CPP_11(: Int)
{
	GUARDTARGET_LOCATION,	// Guard a coord3d
	GUARDTARGET_OBJECT,		// Guard an object
	GUARDTARGET_AREA,			// Guard a Polygon trigger
	GUARDTARGET_NONE				// Currently not guarding
};

#ifdef DEFINE_LOCOMOTORSET_NAMES
static const char *const TheLocomotorSetNames[] =
{
	"SET_NORMAL",
	"SET_NORMAL_UPGRADED",
	"SET_FREEFALL",
	"SET_WANDER",
	"SET_PANIC",
	"SET_TAXIING",
	"SET_SUPERSONIC",
	"SET_SLUGGISH",
	"SET_ATTACKING",
	"SET_EXITING_PRODUCTION",	// (P-D PF-15)
	"SET_SPECIALABILITY_ACTIVE",	// (Uprising RU1-18)

	nullptr
};
static_assert(ARRAY_SIZE(TheLocomotorSetNames) == LOCOMOTORSET_COUNT + 1, "Incorrect array size");
#endif

enum AutoAcquireStates CPP_11(: Int)
{
	AAS_Idle											= 0x01,
	AAS_Idle_Stealthed						= 0x02,
	AAS_Idle_No										= 0x04,
	AAS_Idle_Not_While_Attacking	= 0x08,
	AAS_Idle_Attack_Buildings			= 0x10,
};

#ifdef DEFINE_AUTOACQUIRE_NAMES
static const char *const TheAutoAcquireEnemiesNames[] =
{
	"YES",
	"STEALTHED",
	"NO",
	"NOTWHILEATTACKING",
	"ATTACK_BUILDINGS",

	nullptr
};
#endif


//-------------------------------------------------------------------------------------------------
enum MoodMatrixParameters CPP_11(: Int)
{
	// Controller_Player and Controller_AI are mutually exclusive
	MM_Controller_Player		= 0x00000001,
	MM_Controller_AI				= 0x00000002,
	MM_Controller_Bitmask		= (MM_Controller_Player | MM_Controller_AI),

	// UnitTypes are mutually exclusive, ie: you cannot be turreted and air at the same time (we do
	// not make such a distinction, so air takes precedence over turretedness)
	MM_UnitType_NonTurreted = 0x00000010,
	MM_UnitType_Turreted		= 0x00000020,
	MM_UnitType_Air					= 0x00000040,
	MM_UnitType_Bitmask			= (MM_UnitType_NonTurreted | MM_UnitType_Turreted | MM_UnitType_Air),

	// A unit can be in only one mood at a time.
	MM_Mood_Sleep						= 0x00000100,
	MM_Mood_Passive					= 0x00000200,
	MM_Mood_Normal					= 0x00000400,
	MM_Mood_Alert						= 0x00000800,
	MM_Mood_Aggressive			= 0x00001000,
	MM_Mood_Bitmask					= (MM_Mood_Sleep | MM_Mood_Passive | MM_Mood_Normal | MM_Mood_Alert | MM_Mood_Aggressive)
};

//-------------------------------------------------------------------------------------------------
enum MoodMatrixAction CPP_11(: Int)
{
	MM_Action_Idle,
	MM_Action_Move,
	MM_Action_Attack,
	MM_Action_AttackMove
};

//-------------------------------------------------------------------------------------------------
enum MoodActionAdjustment CPP_11(: Int)
{
	MAA_Action_Ok										= 0x00000001,
	MAA_Action_To_Idle							= 0x00000002,
	MAA_Action_To_AttackMove				= 0x00000004,
	MAA_Action_To_Bitmask						= (MAA_Action_Ok | MAA_Action_To_Idle | MAA_Action_To_AttackMove),

	MAA_Affect_Range_IgnoreAll			= 0x00000010,
	MAA_Affect_Range_WaitForAttack	= 0x00000020,
	// Normal doesn't affect ranges.
	MAA_Affect_Range_Alert					= 0x00000040,
	MAA_Affect_Range_Aggressive			= 0x00000080,
	MAA_Affect_Range_Bitmask				= (MAA_Affect_Range_IgnoreAll | MAA_Affect_Range_WaitForAttack | MAA_Affect_Range_Alert | MAA_Affect_Range_Aggressive)
};

//-------------------------------------------------------------------------------------------------
typedef std::vector< const LocomotorTemplate* > LocomotorTemplateVector;
typedef std::map< LocomotorSetType, LocomotorTemplateVector, std::less<LocomotorSetType>/**/> LocomotorTemplateMap;

//-------------------------------------------------------------------------------------------------
class AIUpdateModuleData : public UpdateModuleData
{
public:
	LocomotorTemplateMap	m_locomotorTemplates;					///< locomotors for object
	const TurretAIData*		m_turretData[MAX_TURRETS];
	UnsignedInt						m_moodAttackCheckRate;				///< how frequently we should recheck for enemies due to moods, when idle
  Bool        m_forbidPlayerCommands;     ///< Should isAllowedToRespondToAiCommands() filter out commands from the player, thus making it ai-controllable only?
  Bool        m_turretsLinked;						///< Turrets are linked together and attack together.
	Int							m_ra3MachineMode;				///< (S3-0) Red Alert 3: the AI module's StateMachine (the schema's StateMachineType); -1: not given
	/// OpenCNC (rules 4, S-C3; IDA round 34 R34-07, E1) the object's target chooser (the one MoodAttackCheckRate comes
	/// from: SageObjectImport): IdleScanDelay (seconds; below 0: none given, Generals' mood check), ReacquireDelay and
	/// StartupDelay (seconds), SympathyRange, CanPickDynamicTargets, CanPickDynamicTargetType (NEVER 1, ATTACK_MOVE 2,
	/// AGGRESSIVE_STANCE 4, ALWAYS 8)
	Real							m_ra3IdleScanDelay;
	Real							m_ra3ReacquireDelay;
	Real							m_ra3StartupDelay;
	Real							m_ra3SympathyRange;
	Bool							m_ra3CanPickDynamicTargets;
	UnsignedInt					m_ra3CanPickDynamicTargetType;
	/// OpenCNC (rules 4, the auto-acquire KindOf package; 836A80 / 48B410, E2: the chooser's +0x1F) CanAutoAcquireNonAutoAcquirable
	/// of its own target chooser (Ion Storm's special case: the data has none): its scan takes no NOT_AUTOACQUIRABLE filter
	Bool							m_ra3CanAutoAcquireNonAutoAcquirable;
	/// OpenCNC (rules 4, E168 12-06, FIRSTMODULE) RA3FirstAIModule: the original's first AI module of an object with two (the Sea-wing's
	/// AIUpdate, after its JetAIUpdate in the template): kept beside the other (ThingTemplate::parseModuleName), the template's
	/// Locomotor sets copied to it (parseLocomotorSet), made under rules 4 only and then the object's AI (Object)
	Bool                            m_ra3FirstAIModule;
	/// OpenCNC (rules 4 in use, E254 12-14, the fourth cycle's no. 4 ROTATE_AIM: R46B-12 / R51C-29-5, 6D93A0 reads the chooser's +0x1E, E2 + E1)
	/// RA3RotateToTargetWhenAiming: its own target chooser's RotateToTargetWhenAiming (the XSD's default false; the Riptide's true)
	Bool                            m_ra3RotateToTarget;
	Bool                            m_ra3NoChooser;	///< (E267 12-16, AIM_HELD_SLOT: R52A-24) RA3NoTargetChooser: its AI module has no UnitAITargetChooserData
	Bool                            m_ra3CanChaseAttack = TRUE;	///< UnitAITargetChooserData/@CanChaseAttack (+32, 0x0080DB80 / EP1 0x0081BC20)
	Bool                            m_ra3CheckVisionRange = FALSE;	///< UnitAITargetChooserData/@CheckVisionRange (+28, 0x007FE5D0)
	Bool                            m_ra3CanOnlyAttackTargetsInFront = FALSE;	///< UnitAITargetChooserData/@CanOnlyAttackTargetsInFront (+33, 0x007FE650)
	Real                            m_ra3ComboLocoAttackDistance = 80.0f;	///< AIUpdateModuleData/@ComboLocoAttackDistance (+48)
	Real                            m_ra3StopChaseDistance = 500.0f;	///< AIUpdateModuleData/@StopChaseDistance
	AsciiString                     m_ra3CompareList;	///< UnitAITargetChooserData/@TargetingCompareList (0x007FE3F0)
	struct RA3VisionRangeRule
	{
		Real mult = 1.0f;
		WeaponObjectFilter filter;
	};
	std::vector<RA3VisionRangeRule> m_ra3VisionRules;	///< UnitAITargetChooserData/<ObjectVisionRange> (0x0080E700)
	/// OpenCNC (Uprising RU1-13, 0x00757BA0): WeaponSetUpdate ActiveWhenDisabledBy mask (default HELD; Grinder TEMPORARILY_BUSY HELD)
	DisabledMaskType                m_ra3WeaponSetActiveMask;
	Bool                            m_ra3WeaponSetActiveWhileBusy = FALSE;
	Bool                            m_ra3HasWeaponSetActiveSpec = FALSE;
	Int                             m_ra3DefaultLocomotorSet = LOCOMOTORSET_NORMAL;
	UnsignedInt						m_autoAcquireEnemiesWhenIdle;
#ifdef ALLOW_SURRENDER
 	UnsignedInt						m_surrenderDuration;					///< when we surrender, how long we stay surrendered.
#endif


  AIUpdateModuleData();
	virtual ~AIUpdateModuleData() override;

	virtual Bool isAiModuleData() const override { return true; }
	virtual Bool ra3IsFirstAIModuleData() const override { return m_ra3FirstAIModule; }	///< (rules 4, E168 12-06, FIRSTMODULE)

	const LocomotorTemplateVector* findLocomotorTemplateVector(LocomotorSetType t) const;
	static void buildFieldParse(MultiIniFieldParse& p);
	static void parseLocomotorSet( INI* ini, void *instance, void *store, const void* /*userData*/ );
	static void parseRA3WeaponSetActive( INI* ini, void *instance, void *store, const void* /*userData*/ );
	static void parseRA3VisionRule( INI* ini, void *instance, void *store, const void* /*userData*/ );

private:
	static void parseTurret( INI* ini, void *instance, void *store, const void* /*userData*/ );


};

//-------------------------------------------------------------------------------------------------
enum AIFreeToExitType CPP_11(: Int) // Note - written out in save/load xfer, don't change these numbers.  jba.
{
	FREE_TO_EXIT=0,
	NOT_FREE_TO_EXIT=1,
	WAIT_TO_EXIT=2
};

//-------------------------------------------------------------------------------------------------
/**
 * The AIUpdateInterface module contains the interface to the AI system,
 * and performs the actual AI behaviors.
 */
class AIUpdateInterface : public UpdateModule, public AICommandInterface
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( AIUpdateInterface, "AIUpdateInterface" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( AIUpdateInterface, AIUpdateModuleData )

protected:

	// yes, protected, NOT public.
	virtual void privateMoveToPosition( const Coord3D *pos, CommandSourceType cmdSource );			///< move to given position(s) tightening the formation.
	virtual void privateMoveToObject( Object *obj, CommandSourceType cmdSource );			///< move to given object
	virtual void privateMoveToAndEvacuate( const Coord3D *pos, CommandSourceType cmdSource );			///< move to given position(s)
	virtual void privateMoveToAndEvacuateAndExit( const Coord3D *pos, CommandSourceType cmdSource );			///< move to given position & unload transport.
	virtual void privateIdle(CommandSourceType cmdSource);						///< Enter idle state.
	virtual void privateTightenToPosition( const Coord3D *pos, CommandSourceType cmdSource );			///< move to given position(s) tightening the formation.
	virtual void privateFollowWaypointPath( const Waypoint *way, CommandSourceType cmdSource );///< start following the path from the given point
	virtual void privateFollowWaypointPathAsTeam( const Waypoint *way, CommandSourceType cmdSource );///< start following the path from the given point
	virtual void privateFollowWaypointPathExact( const Waypoint *way, CommandSourceType cmdSource );///< start following the path from the given point
	virtual void privateFollowWaypointPathAsTeamExact( const Waypoint *way, CommandSourceType cmdSource );///< start following the path from the given point
	virtual void privateFollowPath( std::vector<Coord3D>* path, Object *ignoreObject, CommandSourceType cmdSource, Bool exitProduction );///< follow the path defined by the given array of points
	virtual void privateFollowPathAppend( const Coord3D *pos, CommandSourceType cmdSource );
	virtual void privateAttackObject( Object *victim, Int maxShotsToFire, CommandSourceType cmdSource );					///< attack given object
	virtual void privateForceAttackObject( Object *victim, Int maxShotsToFire, CommandSourceType cmdSource );					///< attack given object
	virtual void privateGuardRetaliate( Object *victim, const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource );				///< retaliate and attack attacker -- but with guard restrictions
	virtual void privateAttackTeam( const Team *team, Int maxShotsToFire, CommandSourceType cmdSource );							///< attack the given team
	virtual void privateAttackPosition( const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource );						///< attack given spot
	virtual void privateAttackMoveToPosition( const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource );			///< attack move to the given location
	virtual void privateAttackFollowWaypointPath( const Waypoint *way, Int maxShotsToFire, Bool asTeam, CommandSourceType cmdSource );			///< attack move along the following waypoint path, potentially as a team
	virtual void privateHunt( CommandSourceType cmdSource );														///< begin "seek and destroy"
	virtual void privateRepair( Object *obj, CommandSourceType cmdSource );						///< repair the given object
#ifdef ALLOW_SURRENDER
	virtual void privatePickUpPrisoner( Object *prisoner, CommandSourceType cmdSource );			///< pick up prisoner
	virtual void privateReturnPrisoners( Object *prison, CommandSourceType cmdSource );			///< return picked up prisoners to the 'prison'
#endif
	virtual void privateResumeConstruction( Object *obj, CommandSourceType cmdSource );	///< resume construction of object
	virtual void privateGetHealed( Object *healDepot, CommandSourceType cmdSource );		///< get healed at heal depot
	virtual void privateGetRepaired( Object *repairDepot, CommandSourceType cmdSource );///< get repaired at repair depot
	virtual void privateEnter( Object *obj, CommandSourceType cmdSource );							///< enter the given object
	virtual void privateDock( Object *obj, CommandSourceType cmdSource );							///< get near given object and wait for enter clearance
	virtual void privateExit( Object *objectToExit, CommandSourceType cmdSource );			///< get out of this Object
	virtual void privateExitInstantly( Object *objectToExit, CommandSourceType cmdSource );			///< get out of this Object this frame
	virtual void privateEvacuate( Int exposeStealthUnits, CommandSourceType cmdSource );												///< empty its contents
	virtual void privateEvacuateInstantly( Int exposeStealthUnits, CommandSourceType cmdSource );												///< empty its contents this frame
	virtual void privateExecuteRailedTransport( CommandSourceType cmdSource );					///< execute next leg in railed transport sequence
	virtual void privateGoProne( const DamageInfo *damageInfo, CommandSourceType cmdSource );												///< life altering state change, if this AI can do it
	virtual void privateGuardTunnelNetwork( GuardMode guardMode, CommandSourceType cmdSource );			///< guard the given spot
	virtual void privateGuardPosition( const Coord3D *pos, GuardMode guardMode, CommandSourceType cmdSource );			///< guard the given spot
	virtual void privateGuardObject( Object *objectToGuard, GuardMode guardMode, CommandSourceType cmdSource );		///< guard the given object
	virtual void privateGuardArea( const PolygonTrigger *areaToGuard, GuardMode guardMode, CommandSourceType cmdSource );	///< guard the given area
	virtual void privateAttackArea( const PolygonTrigger *areaToGuard, CommandSourceType cmdSource );	///< guard the given area
	virtual void privateHackInternet( CommandSourceType cmdSource );	///< Hack money from the heavens (free money)
	virtual void privateFaceObject( Object *target, CommandSourceType cmdSource );
	virtual void privateFacePosition( const Coord3D *pos, CommandSourceType cmdSource );
	virtual void privateRappelInto( Object *target, const Coord3D& pos, CommandSourceType cmdSource );
	virtual void privateCombatDrop( Object *target, const Coord3D& pos, CommandSourceType cmdSource );
	virtual void privateCommandButton( const CommandButton *commandButton, CommandSourceType cmdSource );
	virtual void privateCommandButtonPosition( const CommandButton *commandButton, const Coord3D *pos, CommandSourceType cmdSource );
	virtual void privateCommandButtonObject( const CommandButton *commandButton, Object *obj, CommandSourceType cmdSource );
	virtual void privateWander( const Waypoint *way, CommandSourceType cmdSource );	///< Wander around the waypoint path.
	virtual void privateWanderInPlace( CommandSourceType cmdSource );	///< Wander around the current position.
	virtual void privatePanic( const Waypoint *way, CommandSourceType cmdSource );	///< Run screaming down the waypoint path.
	virtual void privateBusy( CommandSourceType cmdSource );	///< Transition to the busy state
	virtual void privateMoveAwayFromUnit( Object *unit, CommandSourceType cmdSource );	///< Move out of the way of a unit.


public:
	AIUpdateInterface( Thing *thing, const ModuleData* moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual AIUpdateInterface* getAIUpdateInterface() override { return this; }

	// Disabled conditions to process (AI will still process held status)
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return MAKE_DISABLED_MASK( DISABLED_HELD ); }

	// Some very specific, complex behaviors are used by more than one AIUpdate.  Here are their interfaces.
	virtual DozerAIInterface* getDozerAIInterface() {return nullptr;}
	virtual SupplyTruckAIInterface* getSupplyTruckAIInterface() {return nullptr;}
	virtual const DozerAIInterface* getDozerAIInterface() const {return nullptr;}
	virtual const SupplyTruckAIInterface* getSupplyTruckAIInterface() const {return nullptr;}
#ifdef ALLOW_SURRENDER
	virtual POWTruckAIUpdateInterface *getPOWTruckAIUpdateInterface() { return nullptr; }
#endif
	virtual WorkerAIInterface* getWorkerAIInterface() { return nullptr; }
	virtual const WorkerAIInterface* getWorkerAIInterface() const { return nullptr; }
	virtual HackInternetAIInterface* getHackInternetAIInterface() { return nullptr; }
	virtual const HackInternetAIInterface* getHackInternetAIInterface() const { return nullptr; }
	virtual AssaultTransportAIInterface* getAssaultTransportAIInterface() { return nullptr; }
	virtual const AssaultTransportAIInterface* getAssaultTransportAIInterface() const { return nullptr; }
	virtual JetAIUpdate* getJetAIUpdate() { return nullptr; }
	virtual const JetAIUpdate* getJetAIUpdate() const { return nullptr; }

#ifdef ALLOW_SURRENDER
	void setSurrendered( const Object *objWeSurrenderedTo, Bool surrendered );
	inline Bool isSurrendered() const { return m_surrenderedFramesLeft > 0; }
	inline Int getSurrenderedPlayerIndex() const { return m_surrenderedPlayerIndex; }
#endif

	virtual void joinTeam();			///< This unit just got added to a team & needs to catch up.

	Bool areTurretsLinked() const { return getAIUpdateModuleData()->m_turretsLinked; }

	// this is present solely for some transports to override, so that they can land before
	// allowing people to exit...
	virtual AIFreeToExitType getAiFreeToExit(const Object* exiter) const { return FREE_TO_EXIT; }

	// this is present solely to allow some special-case things to override, like landed choppers.
	virtual Bool isAllowedToAdjustDestination() const { return true; }
	virtual Bool isAllowedToMoveAwayFromUnit() const { return true; }
	// this is used for Chinooks, so the pathfinder doesn't make 'em avoid 'em... for combat drops!
	virtual ObjectID getBuildingToNotPathAround() const { return INVALID_ID; }

	// AI Interface implementation -----------------------------------------------------------------------
	virtual Bool isIdle() const;
	virtual Bool isAttacking() const;
	virtual Bool isClearingMines() const;
	virtual Bool isTaxiingToParking() const { return FALSE; } //only applies to jets interacting with runways.

	//Definition of busy -- when explicitly in the busy state. Moving or attacking is not considered busy!
	virtual Bool isBusy() const;

	virtual void onObjectCreated() override;
	virtual void doQuickExit( std::vector<Coord3D>* path );			///< get out of this Object

	virtual void aiDoCommand(const AICommandParms* parms) override;

	virtual const Coord3D *getGuardLocation() const { return &m_locationToGuard;	}
	virtual ObjectID getGuardObject() const { return m_objectToGuard; }
	virtual const PolygonTrigger *getAreaToGuard() const { return m_areaToGuard; }
	virtual GuardTargetType getGuardTargetType() const { return m_guardTargetType[1]; }
	virtual void clearGuardTargetType() { m_guardTargetType[1] = m_guardTargetType[0]; m_guardTargetType[0] = GUARDTARGET_NONE; }
	virtual GuardMode getGuardMode() const { return m_guardMode; }

	virtual Object* construct( const ThingTemplate *what,
														 const Coord3D *pos, Real angle,
														 Player *owningPlayer,
														 Bool isRebuild ) { return nullptr; }///< construct a building


	void ignoreObstacle( const Object *obj );			///< tell the pathfinder to ignore the given object as an obstacle
	void ignoreObstacleID( ObjectID id );			///< tell the pathfinder to ignore the given object as an obstacle

	AIStateType getAIStateType() const;							///< What general state is the AIState Machine in?

	AsciiString getCurrentStateName() const { return m_stateMachine->getCurrentStateName(); }

	virtual Object* getEnterTarget();					///< if we are trying to enter something (see enter() above), what is the thing in question? (or null)

	/**
		This exists solely to be overridden by children... the idea is that when a unit is targeted by someone else, it
		asks for an offset to add to its targeting position... if this returns true, the offset should be added to the
		true target pos. This is primarily for the Aurora Bomber, which uses this technique to make itself "unhittable"
		when in Supersonic Attack Mode -- things still target it, they just aim "behind" it!
	*/
	virtual Bool getSneakyTargetingOffset(Coord3D* offset) const { return false; }

	/**
		Exists solely to be overridden by JetAIUpdate...
	*/
	virtual void addTargeter(ObjectID id, Bool add) { return; }
	virtual Bool isTemporarilyPreventingAimSuccess() const { return false; }


	void setPriorWaypointID( UnsignedInt id )   { m_priorWaypointID = id; };
	void setCurrentWaypointID( UnsignedInt id ) { m_currentWaypointID = id; };

	// Group ----------------------------------------------------------------------------------------------
	// these three methods allow a group leader's path to be communicated to the other group members

	AIGroup *getGroup();

	// it's VERY RARE you want to call this function; you should normally use Object::isEffectivelyDead()
	// instead. the exception would be for things that need to know whether to call markIsDead or not.
	Bool isAiInDeadState() const { return m_isAiDead; }				///< return true if we are dead
	void markAsDead();

	Bool isRecruitable() const {return m_isRecruitable;}
	void setIsRecruitable(Bool isRecruitable) {m_isRecruitable = isRecruitable;}

	Real getDesiredSpeed() const { return m_desiredSpeed; }
	void setDesiredSpeed( Real speed ) { m_desiredSpeed = speed; }	///< how fast we want to go

	// these are virtual because subclasses might need to override them. (srj)
	virtual void setLocomotorGoalPositionOnPath();
	virtual void setLocomotorGoalPositionExplicit(const Coord3D& newPos);
	virtual void setLocomotorGoalOrientation(Real angle);
	virtual void setLocomotorGoalNone();
	virtual Bool isDoingGroundMovement() const;  ///< True if moving along ground.

	Bool isValidLocomotorPosition(const Coord3D* pos) const;
	Bool isAircraftThatAdjustsDestination() const;  ///< True if is aircraft that doesn't stack destinations (missles for example do stack destinations.)
	Real getCurLocomotorSpeed() const;
	Real getLocomotorDistanceToGoal();
	const Locomotor *getCurLocomotor() const {return m_curLocomotor;}
	Locomotor *getCurLocomotor() { return m_curLocomotor; }
	LocomotorSetType getCurLocomotorSetType() const { return m_curLocomotorSet; }
	Bool hasLocomotorForSurface(LocomotorSurfaceType surfaceType);

	// turret stuff.
	WhichTurretType getWhichTurretForWeaponSlot(WeaponSlotType wslot, Real* turretAngle, Real* turretPitch = nullptr) const;
	WhichTurretType getWhichTurretForCurWeapon() const;
	const TurretAI *ra3SlotTurretFor(WeaponSlotType wslot) const;	///< (E254, SLOT_TURRET_AIM) ra3HasSlotTurretFor's turret; none: nullptr
	/**
		return true iff the weapon is on a turret, that turret is trying to aim at the victim,
		BUT is not yet pointing in the right dir.
	*/
	Bool isWeaponSlotOnTurretAndAimingAtTarget(WeaponSlotType wslot, const Object* victim) const;
	Bool getTurretRotAndPitch(WhichTurretType tur, Real* turretAngle, Real* turretPitch) const;
	Real getTurretTurnRate(WhichTurretType tur) const;
	void setTurretTargetObject(WhichTurretType tur, Object* o, Bool isForceAttacking = FALSE);
	Object *getTurretTargetObject( WhichTurretType tur, Bool clearDeadTargets = TRUE );
	void setTurretTargetPosition(WhichTurretType tur, const Coord3D* pos);
	void setTurretEnabled(WhichTurretType tur, Bool enabled);
	void recenterTurret(WhichTurretType tur);
	Bool isTurretEnabled( WhichTurretType tur ) const;
	Bool isTurretInNaturalPosition(WhichTurretType tur) const;
	Bool isTurretRA3Busy(WhichTurretType tur) const;	///< (rules 4, r26 D S-6) its turret in the busy family's case (TurretAI::isRA3Busy)
	/// OpenCNC (rules 4, E235 12-12, P2 TURRET_ARC_AIM: 7F2940) its turret takes an aim at bodyAngle from the body's facing (TurretAI::isRA3InArc);
	/// no such turret: TRUE
	Bool isTurretRA3InArc(WhichTurretType tur, Real bodyAngle) const;
	Bool ra3TurretForcesBodyRotate(WhichTurretType tur) const;
	Bool ra3WeaponSetAllowsDisabled() const;
	static Bool rauTurretArcForceOn();
	static Bool ra3ObjectWeaponSetAllowsDisabled(const Object *obj);
	/// OpenCNC (rules 4, E254 12-14, the fourth cycle's no. 4 SLOT_TURRET_AIM) a slot turret (TurretAI::isRA3SlotTurret) aims the engine slot
	/// (the weapon set's Red Alert 3 slot ID of it, Object::getRA3SlotIdOf, is the turret's); it is aimed at victim (TurretAI::ra3SlotAimedAt);
	/// the AI's target to every slot turret (717480); TURRET_ARC_PICK: an aim at bodyAngle in any turret's arc (TRUE without a turret);
	/// ROTATE_AIM: RotateToTargetWhenAiming in a rules-4 game, GGC_RA3_ROTATE_AIM_OLD not 1
	Bool ra3HasSlotTurretFor(WeaponSlotType wslot) const;
	Bool ra3SlotTurretAimedAt(WeaponSlotType wslot, const Object *victim) const;
	Bool ra3MainTurretSlotAimedAt(WeaponSlotType wslot, const Object *victim) const;
	Bool ra3SlotTurretAimedAtPos(WeaponSlotType wslot, const Coord3D *pos) const;
	void ra3SetSlotTurretTargets(Object *victim, Bool forceAttacking);
	void ra3SetSlotTurretTargetPositions(const Coord3D *pos);
	Bool ra3AnyTurretInArc(Real bodyAngle) const;
	Bool ra3RotateToTargetOn() const;
	/// OpenCNC (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets") AIM_HELD_SLOT: a rules-4 game and
	/// GGC_RA3_AIM_HELD_SLOT_OLD not 1; the turret of the first slot by Red Alert 3 slot ID that holds a target, for an object with a
	/// slot turret (6FB750, R52TB-3; its engine slot in *wslot), else TURRET_INVALID
	static Bool ra3AimHeldSlotOn();
	WhichTurretType ra3HeldSlotTurret(WeaponSlotType *wslot) const;
	/// (E267) the turret holds an object target (a test aid, RA3Game's turrettarget); the weapon slot's turret has given its assigned
	/// target up (DROP: Weapon::ra3ReacquireStep); the slot turret's angles for the slot (FIREPOINT; none: FALSE)
	Bool ra3TurretHoldsTarget(WhichTurretType tur) const;
	Bool ra3TurretDroppedFor(WeaponSlotType wslot) const;
	Bool ra3SlotTurretAngles(WeaponSlotType wslot, Real *angle, Real *pitch, Real *natural) const;
	Bool ra3GetTurretRotAndPitchBySlotId(Int slotId, Real *angle, Real *pitch) const;
	Bool ra3HullCanPickDynamicTargets() const { return getAIUpdateModuleData()->m_ra3CanPickDynamicTargets; }
	static Bool rauMultiTurretOn(const Object *obj);
	/// (E267, SCAN: R52A-22) the slot turrets' slots fire at what their turrets found themselves (ra3RunFireRound); while it does,
	/// s_ra3OnlySlotTurret is the one Red Alert 3 slot ID WeaponSet's ra3SlotAimPasses lets fire (0: all)
	void ra3FireSlotTurretsOwn();
	static Int s_ra3OnlySlotTurret;
	/// (E254, SLOT_BODY_AIM) a rules-4 game, SLOT_TURRET_AIM and SLOT_BODY_AIM not =1 (WeaponSet's slot gate, RA3FsmTable's aimTurn)
	static Bool ra3SlotBodyAimOn();

	// "Planning Mode" -----------------------------------------------------------------------------------
	Bool queueWaypoint( const Coord3D *pos );				///< add waypoint to end of move list. return true if success, false if queue was full and those the waypoint not added
	void clearWaypointQueue();								///< reset the waypoint queue to empty
	void executeWaypointQueue();							///< start moving along queued waypoints

	// Pathfinding ---------------------------------------------------------------------------------------
private:
	Bool computePath( PathfindServicesInterface *pathfinder, Coord3D *destination );	///< computes path to destination, returns false if no path
	Bool computeAttackPath(PathfindServicesInterface *pathfinder,  const Object *victim, const Coord3D* victimPos );	///< computes path to attack the current target, returns false if no path
	/// OpenCNC (rules 4, P2 LINE_NOW; IDA round 27 786940, E1; miner_issues_1122.md 8.1) the request as it stands goes
	/// straight through: 786940's tests (ra3LineCase) and its line query as computePath's straight branch makes them (the
	/// ignored obstacle, req+56), not blocked and stuck, no extend; requestPath then serves it at once
	/// (Pathfinder::ra3ServeNow). The pathfinder's ignored obstacle and req+56 set for the query and put back
	Bool ra3LineNow();
	/// (P2 LINE_NOW) rules 4 (Pathfinder::ra3Rules4Game) unless GGC_RA3_LINE_NOW_OLD=1
	static Bool ra3LineNowOn();
#ifdef ALLOW_SURRENDER
	void doSurrenderUpdateStuff();
#endif

public:
	void doPathfind( PathfindServicesInterface *pathfinder );
	/// OpenCNC (rules 4, SG2 11-22, E30; IDA r27 gs27.c 6114D0 / 6FBFD0, E1) ra3MayAdjust FALSE: the move machine's +124 "may
	/// adjust" byte is 0 (RA3FsmTable.cpp's 85): the goal is claimed where it is asked for, not moved (no pick, no 6ACF10)
	void requestPath( Coord3D *destination, Bool isGoalDestination, Bool ra3MayAdjust = TRUE );	///< Queues a request to pathfind to destination.
	void requestAttackPath( ObjectID victimID, const Coord3D* victimPos );	///< computes path to attack the current target, returns false if no path
	void requestApproachPath( Coord3D *destination );	///< computes path to attack the current target, returns false if no path
	void requestSafePath( ObjectID repulsor1 );	///< computes path to attack the current target, returns false if no path

	Bool isWaitingForPath() const {return m_waitingForPath;}
	Bool isAttackPath() const {return m_isAttackPath;} ///< True if we have a path to an attack location.
	void cancelPath(); ///< Called if we no longer need the path.
	Path* getPath() { return m_path; }				///< return the agent's current path
	const Path* getPath() const { return m_path; }				///< return the agent's current path
	void destroyPath();												///< destroy the current path, setting it to null
	UnsignedInt getPathAge() const { return TheGameLogic->getFrame() - m_pathTimestamp; }	///< return the "age" of the path
	Bool isPathAvailable( const Coord3D *destination ) const; ///< does a path exist between us and the destination
	Bool isQuickPathAvailable( const Coord3D *destination ) const;  ///< does a path (using quick pathfind) exist between us and the destination
	Int getNumFramesBlocked() const {return m_blockedFrames;}
	Bool isBlockedAndStuck() const {return m_isBlockedAndStuck;}
	Bool canComputeQuickPath(); ///< Returns true if we can quickly comput a path.  Usually missiles & the like that just move straight to the destination.
	Bool computeQuickPath(const Coord3D *destination); ///< Computes a quick path to the destination.

	Bool isMoving() const;
	Bool isMovingAwayFrom(Object *obj) const;

	// the following routines should only be called by the AIInternalMoveToState.
	// They are used to determine when we are really through moving.  Due to the nature of the beast,
	// we often exit one move state & immediately enter another.  This should not cause a "stop start".
	// jba.
	void friend_startingMove();
	void friend_endingMove();
	/// OpenCNC (rules 4, R40D-6) the move that just ended keeps its path past its end: its cleanup, as the original's, drops
	/// none (AIInternalMoveToState's, 808370; an 86 with status 157, 802FD0); friend_startingMove / friend_endingMove clear it
	void ra3SetMoveEndKeep( Bool keep ) { m_ra3MoveEndKeep = keep; }
	/// (rules 4, R40D-6) the move that just ended stands for one whose cleanup is 7F6D30 / 802FD0 (Generals' move to a point,
	/// its attack approach and pursuit: the original's state 1 UnitAIMoveToGoalState): its path kept only with status 157
	void ra3MoveEndAs7F6D30();
	/// (rules 4, R40D-6; r41 B sec 3 item 2, E2: the ability machine's state 1 SA_AIApproachTargetState cleans up by 7F6D30)
	/// an ability starts (the original's command 85 into 96): a path held with no move going (kept past its move's end) goes
	/// unless status 157 RESET_GOAL_POSITION (70D440 with no path; 6D9320's AI+0x438 has no reader). A move going: as before
	/// (STAND-IN: ours keeps the root for a toggle, the original leaves it for 96). GGC_RA3_MOVEEND_KEEPPATH_OLD=1: nothing
	void ra3AbilityDropsKeptPath();
	/// OpenCNC (Red Alert 3, the miner module): its last path as if made long ago (the next request is not held back a
	/// second for coming so soon: a miner driving on from a dock's entry onto its turntable)
	void friend_ra3ForgetPathTime() { m_pathTimestamp = 0; }

	void friend_setPath(Path *newPath);
	Path* friend_getPath() { return m_path; }

	void friend_setGoalObject(Object *obj);

	virtual Bool processCollision(PhysicsBehavior *physics, Object *other); ///< Returns true if the physics collide should apply the force.  Normally not.  jba.
	ObjectID getIgnoredObstacleID() const;

	// "Waypoint Mode" -----------------------------------------------------------------------------------
	const Waypoint *getCompletedWaypoint() const {return m_completedWaypoint;}
	void setCompletedWaypoint(const Waypoint *pWay) {m_completedWaypoint = pWay;}

	const LocomotorSet& getLocomotorSet() const {return m_locomotorSet;}
	void setPathExtraDistance(Real dist) {m_pathExtraDistance = dist;}
	Real getPathExtraDistance() const { return m_pathExtraDistance; }

	virtual Bool chooseLocomotorSet(LocomotorSetType wst);

	virtual CommandSourceType getLastCommandSource() const { return m_lastCommandSource; }

	const AttackPriorityInfo *getAttackInfo() {return m_attackInfo;}
	void setAttackInfo(const AttackPriorityInfo *info) {m_attackInfo = info;}

	void setCurPathfindCell(const ICoord2D &cell) {m_pathfindCurCell = cell;}
	void setPathfindGoalCell(const ICoord2D &cell) {m_pathfindGoalCell = cell;}

	void setPathFromWaypoint(const Waypoint *way, const Coord2D *offset);

	const ICoord2D *getCurPathfindCell() const {return &m_pathfindCurCell;}
	const ICoord2D *getPathfindGoalCell() const {return &m_pathfindGoalCell;}
	/// OpenCNC (rules 4, E266 12-16, the fifth cycle's no. 2: AIR_GOAL_SPREAD; Pathfinder::ra3AirGoalClaim) the size n of the air goal's
	/// claim this unit holds around its goal cell (0: none, or Generals' kind); the pathfinder's alone
	Int ra3AirClaimN() const { return m_ra3AirClaimN; }
	void ra3SetAirClaimN( Int n ) { m_ra3AirClaimN = (UnsignedByte)n; }

	/// Return true if our path has higher priority.
	Bool hasHigherPathPriority(AIUpdateInterface *otherAI) const;
	void setFinalPosition(const Coord3D *pos) { m_finalPosition = *pos; m_doFinalPosition = false;}

	virtual UpdateSleepTime update() override;	///< update this object's AI

	/// if we are attacking "fromID", stop that and attack "toID" instead
	void transferAttack(ObjectID fromID, ObjectID toID);

	void setCurrentVictim( const Object *nemesis );			///<  Current victim.
	Object *getCurrentVictim() const;
	virtual void notifyVictimIsDead() { }

	// if we are attacking a position (and NOT an object), return it. otherwise return null.
	const Coord3D *getCurrentVictimPos() const;

	void setLocomotorUpgrade(Bool set);

	// This function is used to notify the unit that it may have a target of opportunity to attack.
	void wakeUpAndAttemptToTarget();

	// OpenCNC (Red Alert 3, R5.9): wakes a sleeping AI now (after its locomotor set changed: a transformer taking off)
	void ra3WakeUpNow() { wakeUpNow(); }
	// OpenCNC (Red Alert 3, R5.9): whether that locomotor set has one for where it is (air, or the water or the ground
	// under it): a Sea-wing lands on the sea only. A set it does not have: TRUE (nothing changes)
	Bool ra3LocomotorSetWorksHere(LocomotorSetType set) const;
	Real ra3LocomotorSetCirclingRadius(LocomotorSetType set) const;
	/// OpenCNC (rules 4, LC-3; r42_result_C one-Q1-3: 7EE570 / 7EE650 / 7EE5B0, E2 + E1) an aim state's enter: the set the
	/// AI has kept and ATTACKING taken (none kept, LOCOMOTORSET_INVALID: it has none, it may not (LC-2), or not rules 4 /
	/// GGC_RA3_ATTACKSET_AIM_OLD=1); its exit: the kept one back
	Int ra3AimEnterSet();
	void ra3AimExitSet( Int kept );

	void resetNextMoodCheckTime();

	//Specifically set a frame to check next mood time -- added for the purpose of ordering a stealth combat unit that can't
	//autoacquire while stealthed, but isn't stealthed and can stealth and is not detected, and the player specifically orders
	//that unit to stop. In this case, instead of the unit autoacquiring another unit, and preventing him from stealthing,
	//we will instead delay the autoacquire until later to give him enough time to stealth properly.
	void setNextMoodCheckTime( UnsignedInt frame );

	///< States should call this with calledByAI set true to prevent them from checking every frame
	///< States that are doing idle checks should call with calledDuringIdle set true so that they check their

	///< OpenCNC (rules 4, r27 D D4-1 (b)): ra3ScanRadius > 0: Red Alert 3's second scan (HOLD_GROUND, 836A80): that radius
	///< (the vision, edge to edge) and no WITHIN_ATTACK_RANGE; the rest (the timing, the gates, the filters) as ever
	///< OpenCNC (rules 4, E254 12-14, TURRET_ARC_PICK) ra3Filter: one more candidate filter (the turret's arc; nullptr: none, as before)
	Object *getNextMoodTarget( Bool calledByAI, Bool calledDuringIdle, Real ra3ScanRadius = 0.0f, PartitionFilter *ra3Filter = nullptr );
	UnsignedInt getNextMoodCheckTime() const { return m_nextMoodCheckTime; }
	/// OpenCNC (rules 4, S-C3; R34-07, gs27 837E90 / tu27 8264F0, E1) the target chooser's scan timer (AIUpdate.cpp): the
	/// object has Red Alert 3's chooser data (its RA3IdleScanDelay); the timer is on (rules 4, unless
	/// GGC_RA3_TURRET_TIMER_OLD=1); with a live target the reacquire scan is due (ReacquireDelay since the last scan); a
	/// scan made now (both from now, +156 off); the next look a scan (a rescan); 7FE4C0 (GGC_RA3_DYNPICK_OLD=1: always);
	/// its SympathyRange; whether its target came from a friend's (8378F0's +156)
	Bool ra3ChooserData() const;
	Bool ra3ScanTimerOn() const;
	Bool ra3ReacquireDue();
	void ra3NoteScan();
	void ra3ScanDueNow();
	Bool ra3MayPickDynamic() const;
	Real getRA3SympathyRange() const;
	Bool ra3SympathyTarget() const { return m_ra3SympathyTarget; }
	void setRA3SympathyTarget( Bool on ) { m_ra3SympathyTarget = on; }
	/// (S-C3) the frames from a scan to the next and the first scan (80E310), once
	void ra3SetUpScan();
	/// (S-C3; R35-12) 7FE520: the timer may run now; the timer stood still while it may not (GGC_RA3_SCAN_FREEZE_OLD=1: never)
	Bool ra3ScanMayRun() const;
	Bool ra3ScanFrozen();
	/// OpenCNC (rules 4, E103 11-30, AP1-7; R42A-9: 7D9F10 / 837E90, E1) the freeze noted now (ra3ScanFrozen, no scan): at each
	/// AI update that runs and at status 25's edges (an ability's order and end). GGC_RA3_SCAN_FREEZE_EDGE_OLD=1: nothing
	void ra3ScanFreezeEdge();
	Bool ra3CanChaseAttack() const;
	Bool ra3CheckVisionRange() const { return getAIUpdateModuleData()->m_ra3CheckVisionRange; }
	Bool ra3CanOnlyAttackTargetsInFront() const { return getAIUpdateModuleData()->m_ra3CanOnlyAttackTargetsInFront; }
	Real getRA3ComboLocoAttackDistance() const { return getAIUpdateModuleData()->m_ra3ComboLocoAttackDistance; }
	const AsciiString &getRA3CompareList() const { return getAIUpdateModuleData()->m_ra3CompareList; }
	Real ra3VisionMultiplierFor( const Object *candidate ) const;
	void ra3SetActiveTurretScan( const TurretAI *tur, Bool allowInAbility, const char *compareList )
	{
		m_ra3ActiveScanTurret = tur;
		m_ra3ActiveTurretAllowInAbility = allowInAbility;
		m_ra3ActiveTurretCompareList = compareList ? compareList : "";
	}
	const TurretAI *ra3ActiveScanTurret() const { return m_ra3ActiveScanTurret; }
	const char *ra3ActiveCompareList() const
	{
		if ( m_ra3ActiveScanTurret != nullptr && !m_ra3ActiveTurretCompareList.isEmpty() )
			return m_ra3ActiveTurretCompareList.str();
		return getAIUpdateModuleData()->m_ra3CompareList.str();
	}
	void ra3ClearMovingModelCondition();	///< EP1 0x00811000: AttackMovementPersistFrames persistence on MODELCONDITION_MOVING

	// This function will return a combination of MoodMatrixParameter flags.
	UnsignedInt getMoodMatrixValue() const;
	UnsignedInt getMoodMatrixActionAdjustment( MoodMatrixAction action ) const;
	void setAttitude( AttitudeType tude );	///< set the behavior modifier for this agent
	/// OpenCNC (Red Alert 3, R5.7): a unit's stance (Red Alert 3's Stance, in its order; RA3StancesBehavior)
	enum RA3Stance { RA3_STANCE_GUARD, RA3_STANCE_AGGRESSIVE, RA3_STANCE_HOLD_POSITION, RA3_STANCE_HOLD_FIRE, RA3_STANCE_COUNT };
	static Int ra3StanceByName(const char *name);	///< -1: no such stance
	static const char *ra3StanceName(Int stance);
	Bool setRA3Stance(const char *stance);	///< by name; FALSE for an unknown one
	void setRA3Stance(Int stance);
	Int getRA3Stance() const { return m_ra3Stance; }
	/// OpenCNC (S3-4, IDA round 11 11.8): a stance set by the player or a script (RA3StancesBehavior::setStance): set it,
	/// and when it changes, reset the unit if it is acting on its own (idle, going after a target it took by itself:
	/// the original resets only its idle, guard and stance states; an explicit move or attack carries on); its guard
	/// point is forgotten
	void ra3OrderStance(Int stance);
	/// OpenCNC (IDA round 14, 14.2.1: 79BDE0, 76CC20): the original's timed ObjectStatus NO_AUTO_ACQUIRE, set or made
	/// longer by a FinishAttackOnceStarted weapon's Fire: no targets of its own meanwhile (getNextMoodTarget; not saved)
	void ra3NoAutoAcquireFor(UnsignedInt frames);
	/// OpenCNC (IDA round 14, 14.3): on a physics curve now (Red Alert 3's unit): its AI neither runs nor moves
	Bool ra3InFlightNow() const;
	/// OpenCNC (IDA round 14, 14.3.1): thrown with a velocity (PhysicsBehavior::ra3LaunchWithVelocity): stored -> pending
	void ra3OnThrown();
	static Bool ra3StancesOn();				///< GGC_RA3_STANCE_OLD=1: the stances as before S3-4
	Bool ra3StancesApply() const;			///< ra3StancesOn, for a Red Alert 3 unit (RA3StateMachine::usedFor)
	/// (rules 4, F8) on AGGRESSIVE / HOLD_POSITION / HOLD_FIRE, the root of its stance (93 / 94 / 95) is a native row of
	/// its SageMachine: the stance's rules are that root's (fix 1's no-chase rule and the turret's idle look stand aside).
	/// (round 24 B) GUARD's 16 too, its leash completed (GGC_RA3_GUARD_LEASH_WEAPON_OLD=1: not GUARD, as after F8);
	/// GGC_RA3_STANCE_ROOTS_OLD=1: never
	Bool ra3StanceRootNative() const;
	/// (round 24 B, 2026-11-08) inside onObjectCreated's first initDefaultState: the object has no place yet (its creator
	/// sets it afterwards), so no stance root is entered there (RA3FsmTable stanceIs); GGC_RA3_STANCE_ROOT_CREATE_OLD=1:
	/// always FALSE (as before)
	static Bool ra3MachineCreating();
	/// OpenCNC (Red Alert 3, R11.1): the current locomotor's statuses and model conditions on, the last one's off
	/// (Red Alert 3's ActiveObjectStatus, ActiveModelConditions)
	void applyRA3LocomotorState();
	Bool isRA3HoldFire() const { return m_ra3Stance == RA3_STANCE_HOLD_FIRE; }	///< on the HOLD_FIRE stance
	/// OpenCNC (Red Alert 3, R11.3): moving by the reverse move order (its locomotor drives backwards: CanReverseMove);
	/// off with its next command, or when it gets there (not saved: Red Alert 3 mode has no saved games yet)
	void setRA3ReverseMove(Bool on) { m_ra3ReverseMove = on; }
	/// OpenCNC (rules 4, M2): Red Alert 3's mover of this unit (RA3Mover; made on its first move with physics' mover part
	/// on and a first-batch locomotor; not saved), and a new path for it (Locomotor::ra3NewPath)
	RA3Mover *getRA3Mover() const { return m_ra3Mover; }
	/// OpenCNC (rules 4, Route 1 R1-2 COLLIDE_MOVING_LOCO: 0x7A3350 TARGET_MUST_BE_MOVING checks AI + CurLocomotor + *(float*)(loco+56) > 0.1f, E1)
	Real ra3LocomotorCurrentSpeed() const;
	Bool ra3LocomotorSpeedAbove( Real threshold ) const;
	/// OpenCNC (rules 4, Route 1 R1-2 TURRET_ABILITY_ACTIVE: 0x759DF0 -> 0x6FB7A0(owner, slot->getTurretChooser()), E1 + E2)
	Bool ra3WeaponSlotAllowsFireInAbility( WeaponSlotType wslot ) const;
	/// (rules 4, S-E1 = r26 D W-5) its mover, made if it has none yet (the winged hold's step)
	RA3Mover *ra3MoverForHold();
	/// (rules 4, S-E3 = SM-13 W-7) a circling jet (JetAI CirclesForAttack, the original's AI vt+592) on the winged mover
	/// (RA3Mover::wingsOn: rules 4): its attack path is 786C80's (computeAttackPath), it takes no attack spot (82B930) and
	/// no status 115 (820980); GGC_RA3_W_ATTACKPATH_OLD=1: never
	static Bool ra3CirclePathOn( const Object *obj );
	/// OpenCNC (rules 4, M3): Red Alert 3's disturbance queue (AI+340: GameLogic/RA3Push.h; written by RA3Push::onCollide,
	/// read by the mover's step)
	RA3DisturbanceQueue &getRA3Disturbances() { return m_ra3Disturbances; }
	/// OpenCNC (rules 4, M3 item 2): Red Alert 3's response state (the blocked count, the pause, the ignore table...:
	/// GameLogic/RA3Push.h, RA3Push::onCollide)
	RA3PushState &getRA3PushState() { return m_ra3Push; }
	const RA3PushState &getRA3PushState() const { return m_ra3Push; }
	/// (M3) 76F200's splice: its way round a unit becomes the path (RA3Push), the curve made anew (6AD3A0)
	void ra3SetDetourPath(Path *path);
	/// (M3) 76F200 found no way round (its 2, the object's status 201): TRUE once, the move state makes its path again
	Bool ra3TakePathRebuild() { const Bool r = m_ra3Push.rebuildPath; m_ra3Push.rebuildPath = FALSE; return r; }
	/// (rules 4, F2) the same, not taken (803CB0's 86: its update waits for 7FDEB0(201) to take it)
	Bool ra3PathRebuildPending() const { return m_ra3Push.rebuildPath; }
	/// (M3 item 2, GGC_RA3_PUSH_CAP_OLD=1) held down behind other as Generals does (calculateMaxBlockedSpeed)
	void ra3OldBlockedSpeed(Object *other);
	/// (rules 4, M3 item 3) Red Alert 3's giving way for this unit: the physics' push part on (RA3Push::active), or its
	/// machine's 26 native (SageFsm::nativeRow); GGC_RA3_YIELD_OLD=1: Generals' (the temporary state, back to the old one)
	Bool ra3YieldOn() const;
	/// 68BCB0: may requester ask this unit to give way (the path scan's and the forward query's gate)
	Bool ra3YieldCandidate( const Object *requester ) const;
	/// OpenCNC (rules 4, M3 commit D2) item 7, the footprint give-way instead of ra3ForwardYield: GGC_RA3_FOOTPRINT_YIELD_ON=1
	/// (off by default: E1 mechanism, but it loses test11 S2's step-aside; IDA round 22)
	static Bool ra3FootprintYieldOn();
	/// UnitAIGetMoveAwayFromPathState (85): the path off the way of the last two that asked (Pathfinder::
	/// getMoveAwayFromPath with the original's rejections), set as its path; FALSE: none
	Bool ra3FindMoveAwayPath();
	/// UnitAIMoveOutOfTheWayState's cleanup (803370): the path dropped, the askers and the "refused" byte cleared
	void ra3EndMoveOutOfTheWay();
	/// is it giving way (root state 26, or Generals' temporary state of it) and one of its last two askers is id
	Bool ra3GivingWayTo( ObjectID id ) const;
	/// (M3) a stand-in (77C090 is a gate's, round 18): a moving crusher asks the idle friends just ahead it could crush to give way
	void ra3ForwardYield();
	/// (M3 item 3) its root machine, for a native child state that runs one of Generals' states on it (RA3FsmTable.cpp)
	StateMachine *ra3RootMachine() { return m_stateMachine; }
	const RA3DisturbanceQueue &getRA3Disturbances() const { return m_ra3Disturbances; }
	void ra3MoverNewPath(Path *path);
	Bool isRA3ReverseMove() const { return m_ra3ReverseMove; }
	/// OpenCNC (Red Alert 3, S3): once there (idle again), turn to this angle (radians): the move dragged to face
	/// (MSG_RA3_MOVE_FACING, the original's command 2C). Off with its next command (not saved, as the reverse move)
	void setRA3FinalFacing(Real angle) { m_ra3FinalFacing = angle; m_ra3HasFinalFacing = TRUE; }
	/// OpenCNC (rules 4, F2 part 3) that facing (FALSE: none) and its end: Red Alert 3's move machine turns to it as the
	/// move ends (803CB0's 87, RA3FsmTable.cpp), and its root state 1 takes it off as it ends (then not again once idle)
	Bool getRA3FinalFacing(Real *angle) const { if (m_ra3HasFinalFacing && angle) *angle = m_ra3FinalFacing; return m_ra3HasFinalFacing; }
	void clearRA3FinalFacing() { m_ra3HasFinalFacing = FALSE; }
	/// OpenCNC (rules 4, F2 part 3) the locomotor's goal is an angle (setLocomotorGoalOrientation; the original's AI+548 == 3)
	Bool isLocomotorGoalAngle() const { return m_locomotorGoalType == ANGLE; }
	/// OpenCNC (rules 4, M3 commit D) a locomotor goal at all (the original's AI+548 != 0: RA3Push::stillMoving)
	Bool hasLocomotorGoal() const { return m_locomotorGoalType != NONE; }
	/// OpenCNC (M3 commit D, round 21 B D-1) the locomotor goal is the path's (POSITION_ON_PATH: RA3Push::stillMoving)
	Bool isLocomotorGoalOnPath() const { return m_locomotorGoalType == POSITION_ON_PATH; }
	/// OpenCNC (S3-2): the body's aim (AIAttackAimAtTargetState) for Red Alert 3's "allowed to fire a frame ahead"
	/// (NotifyWeaponFiredInterface::ra3FiresOnEntry): the last frame its check passed, whether it passed the frame before
	UnsignedInt &ra3AimPermitFrame() { return m_ra3AimPermitFrame; }
	Bool &ra3AimFireOnEntry() { return m_ra3AimFireOnEntry; }
	/// OpenCNC (Red Alert 3, IDA round 13 13.5): the stored command. Its current command is the last one it was given
	/// (by its player, the AI player, a script: not a module's own order, RA3Orders::givingModuleOrder, nor an ability's
	/// button). An ability starting keeps it (the original's internal command 0x55: current -> stored); the ability done
	/// normally, with RECONSTITUTE_STORED_COMMAND, gives it again at its next update (stored -> pending); a command of
	/// its own meanwhile drops it. Not saved (as the reverse move)
	void ra3StoreCommand();
	void ra3RestoreStoredCommand();
	/// OpenCNC (rules 4, S-A4 = SM-08 (2); t33cE, E3: 7AF220) a switch to another AI module (the Sea-wing's) hands its command
	/// over there and then: the current command given again now, its source kept; nothing kept to give back
	void ra3HandOverCommand();
	/// OpenCNC (rules 4, E168 12-06, the Sea-wing package FIRSTMODULE; r47_result_C 3, seawing_1206 5; 7C1C90 / 79D530 / 722700 / 7AF220
	/// / 7CB660, E1 + E2; t33c E, E3) an object with two AI modules (the Sea-wing: an AIUpdate, mode 7, and a JetAIUpdate, mode 4) has
	/// both: the marked one (RA3FirstAIModule, the original's first) is its AI, the other asleep for good; a toggle state naming the
	/// other (RA3ToggleAbilityUpdate's AIMODULE:) hands the object over (ra3SwapTo). Rules 4 unless GGC_RA3_AI_FIRSTMODULE_OLD=1 (the
	/// marked one not made: the JetAIUpdate only, as before)
	static Bool ra3FirstModuleOn();
	/// (FIRSTMODULE) this is the marked first AI module
	Bool ra3IsFirstAIModule() const;
	/// (FIRSTMODULE; 722700) asleep till a switch wakes it (its update does nothing while it is not its object's AI)
	void ra3SleepForGood();
	/// (FIRSTMODULE; 7AF220's obj+0x374 = new) this is its object's AI now (Object::ra3SetAI) and its machine the object's for SageFsm
	/// (the CRC's state path, describeObject, nativeRow: SageFsm::ra3SetObjectMachine)
	void ra3BecomeObjectsAI();
	/// (FIRSTMODULE; 7AF220, then 7CB660's tail) this, its object's AI, hands the object to newAI: its last command given to newAI
	/// now (none, or an attack: nothing; its object gone: idle from the AI; GGC_RA3_AI_SWITCH_CMD_OLD=1: any but none), its stored
	/// one cleared, asleep for good with its machine as it is; its timed NO_AUTO_ACQUIRE and the pathfinder's cells moved over;
	/// newAI the object's AI, woken the next frame, the set (>= 0) taken before the command; then the set again, a change of ground
	/// movement re-registering the object's cells (69D610 / 6B1C90). STAND-IN: no same-way group of ours to leave (+0x1AC)
	void ra3SwapTo( AIUpdateInterface *newAI, Int set );
	/// (FIRSTMODULE) taking an object over (ra3SwapTo), before its set and command: JetAIUpdate's producer look (Generals' ALLOW_AIR_LOCO)
	virtual void ra3TakingOver() { }
	/// (S-A4 = SM-08 (2); t33cE, E3: 7DA0D9 in the frame of the switch or of the ability's end, 31 times) the stored command
	/// given back now unless 7DA0D9's gate holds it (status 77 / 93, frozen, the node after its path's cursor a special one:
	/// update()'s test); FALSE: left for the next AI update, as before
	Bool ra3GiveStoredNow();
	/// (S-A4) rules 4 and GGC_RA3_TOGGLE_GIVEBACK_OLD not =1
	static Bool ra3GiveBackNowOn();
	/// OpenCNC (rules 4, F-21a; IDA R37-21 (a), E1: 7D9F10 489-509 -> 830320 -> 787500 -> 6EFC50 626-630) the give-back
	/// (ra3GiveStoredNow, update()'s pending branch) goes through the repeated-command filter as one of 787500's entries: the
	/// memory forgotten first (ra3DupForget: AI+0x4A4 = -1, +0x504 = 0), so it is never dropped; remembered when its type is
	/// (ra3DupRemembers: the original's b byte, kept with the command, 830320's rec+88), the release frame now; its source its
	/// own (830320's rec+4). Rules 4 unless GGC_RA3_GIVEBACK_REMEMBER_OLD=1 (neither dropped nor remembered, as before)
	static Bool ra3GiveBackRememberOn();
	/// OpenCNC (rules 4, F-21b; IDA R37-21 (b), E1: 7DA0D9 is in the unit's AI update 7D9F10 (489), before its machine 7A9870
	/// (511); t33cE, E3) an instant toggle's give-back is left to the unit's AI update, woken for this frame (ra3WakeForGiveBack).
	/// Rules 4 unless GGC_RA3_GIVEBACK_SEGMENT_OLD=1 (given back at once in the message's segment: S-A4)
	static Bool ra3GiveBackSegmentOn();
	/// (F-21b) the AI update woken for this frame, not the next (wakeUpNow's UPDATE_SLEEP_NONE is the next frame for one asleep),
	/// to give the stored command back before its machine: after the commands' segment (players' messages, runAIPlayerOrders)
	/// phase 0 runs it this frame; asked after phase 0 (a scenario's order at the frame's end: the original's next frame's
	/// segment 1, DEFERRED 236) it runs the next. In its own AI update (m_isInUpdate) at once instead (ra3GiveStoredNow).
	/// FALSE: nothing to give back
	Bool ra3WakeForGiveBack();
	/// OpenCNC (rules 4, F-21c corrected; IDA R37-21 (c), E1: 787500's store 830220, 76D5D0 / 76D500, 787EC0, 787500's end;
	/// R39-03 / R39A-8 / R39A-20 / R39A-21, E3: t22d-2 992 / 995 / 996, t22c 1021 / 1024) one stored slot (AI+0x310: m_ra3Stored,
	/// pending), the last writer wins: a command kept while 77 / 93 / frozen goes into it (AI+0x370, ours m_ra3Current, not
	/// touched); an ability's start copies the last command run (m_ra3Current: every command through 787500 whatever the unit
	/// does; an exit path, cmd 10, kept as cmd 9 with no point, path or target: GB-5) to m_ra3Kept976 (AI+0x3D0) with no state
	/// looked at (#79), and its RECONSTITUTE end (or a throw) copies that over the slot, whatever was kept there; the slot is
	/// given back by update() once the gate lets it (7D9F10); an executed command clears it only through one of 787500's
	/// entries or an exit. A working miner (its ore loop not through 787500) gets its birth's cmd 9 back: root 6 with no point,
	/// the path it had driven to its end, no more mining (an empty 6 stays: AIFollowPathState / RA3UnitFollowPathState; its
	/// forbidding status neither idles it nor sends it back to work: SupplyTruckAIUpdate). Rules 4 unless
	/// GGC_RA3_STORED_ONESLOT_OLD=1 (as before: two slots, S-A4b's test by GGC_RA3_GIVEBACK_CURRENT_OLD)
	static Bool ra3OneSlotOn();
	/// (rules 4, R40D-6; the user 11-27 23:51) a move's end drops no path (6D9320's AI+0x438, our m_movementComplete, has no
	/// reader in the original, E2): only a state's cleanup does (7F6D30 / 802FD0 without status 157, E1); update() keeps the
	/// path and the locomotor's goal of a move whose cleanup keeps it (ra3SetMoveEndKeep). GGC_RA3_MOVEEND_KEEPPATH_OLD=1: as
	/// before (update() drops it; MT-2's empty 6 aside)
	static Bool ra3MoveEndKeepPathOn();
	/// (rules 4, result-A package 1; R40A-1 / R41A-4, E2) an attack-move sets the model condition ATTACK_MOVING (153: 8019C0 /
	/// 8000E0 / 81A990 on, 801A40 / 80C1E0 off), not status 153 SPECIALABILITY_ACTIVE (the abilities' only: 73F6E0 / 773E10); the
	/// scan's gate reads it (7FE520). GGC_RA3_ATTACKMOVE_MC153_OLD=1: status 153 and AI_ATTACK_MOVE_TO, as before
	static Bool ra3AttackMoveMc153On();
	/// (rules 4, F-13; R34-05 / R37-13, E1: 773E10's abort, cmd 45 (source 2) -> AIBusyState 42 as a temporary state) busy for
	/// that many frames, its last command's source the AI's. STAND-IN: through no command (AI+0x310 / 0x370 not written)
	void ra3BusyFor( UnsignedInt frames );
	/// (the BUSY package, B1; the coordinator 11-18; I34's reading of 727930, STAND-IN till IDA R34-01) an ability's busy
	/// time from its trigger: IGNORE_AI_COMMAND on (status 77) till the frame until (the later one kept: Object+0x468);
	/// a command meanwhile is kept, not run (aiDoCommand), and runs at the end (update)
	void ra3StartBusy( UnsignedInt until );
	/// OpenCNC (rules 4, E103 11-30, AP2-4; R42A-11: 742510, E1) a FORCE_EMPTY_ENTIRE_CLIP shot's busy time (ra3StartBusy just
	/// called with until, from the weapon in that slot): when no later deadline is on it ends on its deadline's frame (update),
	/// unless ra3ClipFiresOn. GGC_RA3_CLIP77_END_OLD=1: nothing (after the deadline, as before)
	void ra3NoteClipBusy( UnsignedInt until, Int slot );
	/// (AP2-4; 742510 -> 3 -> the Fire again inside the weapon's machine, 6DC1F0 / 7136A0, E1) that weapon fires again this
	/// frame: its next shot due now, a shot in its clip, its unit attacking (STAND-IN for the weapon's +96)
	Bool ra3ClipFiresOn() const;
	/// OpenCNC (rules 4, E154 12-05, the package 10D: OCP2-14; 7AD5F0 / 742510, E1) a shot's Fire from its own weapon set: IS_FIRING_WEAPON
	/// on till until (the latest asked), off after its machine on that frame unless a shot moved it on (update); GGC_RA3_FIRING_STATUS_OLD
	void ra3NoteFiring( UnsignedInt until );
	/// OpenCNC (rules 4, E202 12-07, 8b-3 PREFIRE_STATUS: 7424D0, E1) a PreFire cut short: IS_FIRING_WEAPON (ra3NoteFiring's) off now, its
	/// deadline gone (Weapon::ra3PreFireCut)
	void ra3EndPreFireFiring();
	/// OpenCNC (rules 4, E202 12-07, 8b-3 WEAPON_TARGETSYNC) the target the weapon set's cache would take now (Weapon::ra3TargetSyncStep;
	/// STAND-IN: the AI's for every slot): 1 its victim (id), 2 the point it attacks (attacking, no goal object), 0 none
	Int ra3SyncTarget( ObjectID &id, Coord3D &pos ) const;
	void ra3WakeNow();	///< (E202) its update runs the next frame it may (Weapon::ra3MarkTargetLost)
	/// OpenCNC (rules 4, E268 12-16, the fifth cycle's no. 4 "the target and the PreFire": PREFIRE_CMD_CLEAR; R52TB-14 / -15, r52_result_TB
	/// 5: t52a 35690-36460, E3; 837E90 / 8264F0 / 7FE520, E1) a command not the AI's own (787613-787618) clears the chooser record's two
	/// targets and leaves its scan timer; 837E90 in the same frame scans again when the timer is due. ra3NoteOrder: the command noted as
	/// it is run (aiDoCommand). ra3OrderClearedFor: for a weapon set's own PreFire begun in frame begun at the object aimed: 0 no such
	/// command since, 1 its target cleared and not found again (the PreFire ends this frame, no round spent), 2 the same target again (an
	/// attack command at it, or the timer due and the look finds it: the PreFire goes on). ra3OrderClearDone: the weapon step is through
	/// with it. GGC_RA3_PREFIRE_CMD_CLEAR_OLD=1, or not rules 4: nothing noted, 0
	void ra3NoteOrder( const AICommandParms *parms );
	/// (Route 1 R1-4, ABILITY_POST_TARGET_EXACT: 787500 cases 0x55..0x57 -> 717480(owner, 0) + 7F56E0) notes a non-AI ability order entering 96
	void ra3NoteSpecialPowerOrder( Object *assignedGoal, CommandSourceType cmdSource );
	Int ra3OrderClearedFor( ObjectID aimed, UnsignedInt begun, UnsignedInt *note = nullptr );
	void ra3OrderClearDone() { m_ra3Oc.clearAt = 0; }
	/// (E268) the scan gave aimed back for the PreFire begun in frame begun, no command since, and it is still a target the unit can
	/// fire at from where it is (831810 tests the record's own target again each frame; STAND-IN: our attack test, in range): the
	/// chooser's target stands for it
	Bool ra3OrderKeeps( ObjectID aimed, UnsignedInt begun );
	/// OpenCNC (rules 4, E202 12-07, 8b-3 ASSIST_EXACT: R47T-9..-11, 72AD40's 717480(responder, 0), E2 + E3) the not-enemy target an
	/// assist's stop cleared: its attack root does not take it back as the AI's target (weaponSetFire) till its next command (STAND-IN)
	/// (E249 12-13, the third cycle's group 2 no. 20 L9: R49-16 = r49_result_B R49B-12, 72AD40 / 7FBC90, E1 + E2: an attack state takes
	/// its machine's target and writes no slot record back, only a command's entry does (717480's callers); t26 = r49_trace_result
	/// R49T-9, E3: after the self-cancel no 717480 till the player's order, the infantry stood uncharged) the original's: no longer a
	/// STAND-IN (the comment only)
	void ra3NoteAssistDropped( ObjectID id ) { m_ra3AssistDropped = id; }
	Bool ra3AssistDropped( const Object *victim ) const;
	/// (10D) rules 4 and GGC_RA3_FIRING_STATUS_OLD not 1
	static Bool ra3FiringStatusOn();
	/// OpenCNC (rules 4, E192 12-07, FIRE_ROUND: claude_docs/pkg_fireround_1207.md; r48_result_A 1, E1 + E2; R48T-1..4, E3) the original
	/// fires in the weapon set's update (6F7B30, phase 2), after every object's AI update and move (7D9F10 writes the position at once):
	/// no AI state fires. Ours: the AI update (phase 0) notes what it would fire (the turrets, weaponSetFire's request, the independent
	/// slots, the AP2-4 check after the machine, IS_FIRING_WEAPON's end) and GameLogic runs it in a round after phase 2
	/// (ra3RunFireRound), where our positions are written (physics, RA3Mover's pose). A Red Alert 3 game of rules 4 with Red Alert 3's
	/// update order (GameLogic::ra3FireRoundRuns). GGC_RA3_FIRE_ROUND_OLD=1: never (fired in the AI update, as before)
	static Bool ra3FireRoundOn( const Object *obj );
	/// (FIRE_ROUND) weaponSetFire's firing half asked in this object's own AI update: noted for the round (the last of the frame wins:
	/// a slot asks once a frame) and TRUE; else FALSE (fire now, as before)
	Bool ra3QueueWeaponSetFire( Object *victim, const Coord3D *pos );
	/// (FIRE_ROUND) GameLogic's round after phase 2: this object's noted firing in the order of the original's slot update (7AD200 /
	/// 7AD3C0): IS_FIRING_WEAPON's end, the base slot (weaponSetFire's half, then the independent slots), the turrets (838150, then
	/// 7AD200: SM-15), the AP2-4 check. Skipped (that frame only) while dead or disabled by anything but HELD (6F7B30's mask 0x8:
	/// R48A-16, E2; R48T-13, E3)
	void ra3RunFireRound();
	/// (FIRE_ROUND, 4-6) a Generals neutral attack state fires in the AI update under the round: GGC_RA3_FIRE_ROUND_LOG=1 logs it (a census)
	static void ra3FireRoundNeutralNote( const Object *obj, const char *where );
	/// (the BUSY package, B2; I34's reading of 7BBFD0 / 7AE860 with 8, STAND-IN till IDA R34-04) frozen after its trigger
	/// (the original: DISABLED TEMPORARILY_BUSY till the frame until; ours: no disabled bit, a deadline that keeps commands
	/// as the original keeps a disabled unit's, 787500 / 6EFEA0, and runs the kept one at the end)
	void ra3StartFreeze( UnsignedInt until );
	void ra3ClearFreeze();
	Bool ra3FrozenNow() const;
	/// (rules 4, result-A package 2 A; R40A-2 / R41B-1, E1 + E2: 7BDF60) a HoldDuringReload weapon's reload: frozen from the
	/// frame from (its shot's Fire over: update() begins it, as ra3StartFreeze(until) then; ra3FrozenNow counts it from
	/// there) till until, status 15 IS_RELOADING_WEAPON on meanwhile; from not ahead: at once
	void ra3StartFreezeFrom( UnsignedInt from, UnsignedInt until );
	/// (the BUSY package, B3) a command kept, not run, while it ignored its commands (IGNORE_AI_COMMAND) runs now
	void ra3GiveKeptCommand();
	/// (S-A2, K; R34-01 (c), E1+E2: 787500 keeps every command, an ability's order 85 too; t33cE (E3): the Yari 1021's
	/// second kamikaze kept over five moves, started again as its busy time ended) a power's order straight to its module
	/// (the player's MSG_RA3_POWER, the AI player's, a scenario's: ours go round the AI's commands) while an ability's busy
	/// time (IGNORE_AI_COMMAND / IS_LEAVING_FACTORY on) or frozen time runs: kept in the one slot instead (the last one wins:
	/// over the command kept before, and a command after it drops it), given back through its module at the end
	/// (ra3GiveKeptCommand). TRUE: kept. STAND-IN: only while our busy / frozen deadline runs (it gives back), only
	/// RA3SpecialAbilityUpdate's powers. Rules 4; GGC_RA3_ABILITY_KEEPPOWER_OLD=1: none (RA3SpecialAbilityUpdate)
	Bool ra3KeepPowerOrder( const SpecialPowerTemplate *power, const Object *target, const Coord3D *pos, Real angle, UnsignedInt options );
	/// OpenCNC (rules 4, G-17; 787500 keeps every command while status 93 IS_LEAVING_FACTORY is on, an ability's order 85 too,
	/// R18 C / R34 A, E1; t22d 1027 / t22c 1021, E3) a power's order (SpecialPowerModule: a toggle, an ability; the player's,
	/// the AI player's, a scenario's) while 93 is on (RA3UnitFollowPathState: leaving its factory): kept in the one slot as
	/// ra3KeepPowerOrder keeps one (the last one wins), nothing started (no trigger, no reload), run through its module at the AI
	/// update after the exit path ended (ra3LeftFactory). TRUE: kept. GGC_RA3_LEAVING93_OLD=1 (93 never set) or
	/// GGC_RA3_DIG_KEEP_ORDER_OLD=1 (aiDoCommand's gate off): never
	Bool ra3HoldWhileLeaving( const SpecialPowerTemplate *power, const Object *target, const Coord3D *pos, Real angle, UnsignedInt options );
	/// OpenCNC (rules 4, E226 12-11, the third cycle's L2: DISABLED_TOGGLE_KEEP; R49-24 (a), r49_result_C 1: 73F6E0 -> 71B6C0 makes a toggle's
	/// press command 85 with no disabled test; 787500 keeps it in the one slot like any command, the last one wins, while the object has a
	/// disabled type its AI does not process, or 77 / 93 / the frozen time, E1 + E2; given at the first AI update after, 7DA034 -> 7DA0D9) a
	/// toggle's press (RA3ToggleAbilityUpdate) then: kept as a power's order (ra3KeepPowerOrder's slot; 93: SpecialPowerModule's
	/// ra3HoldWhileLeaving first), given through its module at the first AI update after the disable (m_ra3GiveKeptNextUpdate: this AI
	/// update does not run while so disabled) or at the busy / frozen time's end (ra3GiveKeptCommand). TRUE: kept, not switched. Rules 4;
	/// GGC_RA3_DISABLED_TOGGLE_KEEP_OLD=1: never
	Bool ra3KeepToggleOrder( const SpecialPowerTemplate *power, UnsignedInt options );
	/// (G-17; 802690 clears 93, 7D9F10 runs the kept command at the next AI update, before the machine) the exit path (7) has
	/// ended: a command or a power's order kept while 93 was on (aiDoCommand's gate, ra3HoldWhileLeaving) runs then
	void ra3LeftFactory();
	/// (G-17) rules 4 and GGC_RA3_LEAVING93_OLD unset: 7 (RA3UnitFollowPathState, the neutral AIFollowPathState) sets status 93
	static Bool ra3Leaving93On();
	/// OpenCNC (rules 4, E265 12-16, the fifth cycle's no. 1: EXIT_LEG1; R52TA-1 / -4, r52_result_TA 2: the exit path is driven leg by
	/// leg, and the end of each leg (84's enter 7EEA70 -> 746B00) clears status 93, AI+0x43C and the ignored obstacle, E2; t52a 1169 /
	/// 1171 / 1172: 93 off 22 frames after their birth, at the door point, 1167 28, E3) 93 ends with the first leg, not with 7. Under
	/// ra3Leaving93On. GGC_RA3_EXIT_LEG1_OLD=1: with 7 (ra3LeftFactory at its end), as before
	static Bool ra3ExitLeg1On();
	/// (E265 12-16, EXIT_LEG1) a leg of the exit path has ended (84, the neutral 7's next point): with 93 still on, 93 off, the unit no
	/// longer paths through units (AI+0x43C), and ra3LeftFactory (what was kept meanwhile runs at the next AI update, 7DA034)
	void ra3ExitLegEnded();
	/// OpenCNC (rules 4, T38-1; 68B140 arg7, 7866A0, E1; t38m's three exit queries b26 = 1, E3) AI+1084 as the line query reads
	/// it: one asked refused (RA3PushState::yieldRefused), or leaving its factory (802610 sets it, 802690 clears it: the root in
	/// 7). TRUE: the query's flags 0x3C (a standing friend does not block the line; else 0x3E) and the path flagged (+31).
	/// GGC_RA3_EXIT_1084_OLD=1: the first only, as before
	Bool ra3Ai1084() const;
	static Bool ra3StoredCommandsOn();	///< GGC_RA3_STORED_OLD=1: none
	static Bool ra3StoredLog();
	/// OpenCNC (rules 4, S-B = SM-04 W-3a; r28 C 28.3, r29 C 29.4.2, r30 C 30.4.4, r34 A (c), E1: 787500 -> 6EFC50) the
	/// repeated-command filter, after the store slot and before the command runs: a command of the same type as the last one
	/// passed, at the same object or at a point within AIIgnoreDuplicateMoveCommandDistance of that one's (3D; within
	/// HumanIgnoreDuplicateMoveCommandDistance for a human player's unit whose last command run was its player's, the point
	/// within ConsiderHumanDuplicateMoveCommandDistance of it in XY), within 5 seconds of the last one passed, is dropped: not
	/// run, nothing changed (TRUE). STAND-IN: the angle (the original's within 10 degrees) taken as the same, our command
	/// types (Generals' AICMD) for the original's numbers. Filtered (S-B step 2: the original's 787500 entries only): the
	/// orders given in a Ra3DupOrderScope (a player's unit order message, a script action, a scenario's order), the AI
	/// player's and the drones' (RA3Orders::givingAIPlayerOrder / givingSlaveOrder) and command 48 from anyone; any other
	/// call neither dropped nor remembered (6EFC50 not reached; STAND-IN: the original's own calls without 787500).
	/// The point is compared only when the new one is not zero (6EFC8E-6EFCD5, E2; GGC_RA3_DUPCMD_NOPOINT_OLD=1: any point).
	/// Command 48 is never remembered (the original's +88 byte 0, CMD48: 6939A3, E2), only its frame stamped; so never dropped
	/// (GGC_RA3_DUPCMD_48_OLD=1: as any other).
	/// GGC_RA3_DUPCMD_ALL_OLD=1: step 1's (only the drones' orders dropped, every command passed remembered). Rules 4, Red
	/// Alert 3's units; GGC_RA3_DUPCMD_OLD=1: none
	Bool ra3DupDrops( const AICommandParms *parms );
	/// (S-B) a command passed: remembered unless the same as the last one (the original's +88 bit, unnamed, taken as set:
	/// STAND-IN); the frame now in any case
	void ra3DupPassed( Int type, const Coord3D *pos, ObjectID target, Bool same );
	/// (S-B; r34 A (c), E1: 7D9F10 before a kept command is given back: AI+1188 = -1, AI+1284 = 0) the memory forgotten
	void ra3DupForget();
	/// OpenCNC (E47 11-24, the scenario tool: reads only) how many commands ra3DupDrops dropped for this unit since it was made
	/// (not saved, not in the CRC); the memory's type now (-1: none); our command 85's type in it (ra3DupNote85)
	UnsignedInt ra3DupDroppedCount() const { return m_ra3DupDropped; }
	Int ra3DupRememberedType() const { return m_ra3DupType; }
	static Int ra3DupAbilityType();
	/// (S-B, STAND-IN) our state 96 entry (RA3Orders::aiDoSpecialPower), the original's command 85: remembered as passed
	void ra3DupNote85();
	/// (S-B) rules 4 and GGC_RA3_DUPCMD_OLD not =1
	static Bool ra3DupOn();
	/// (S-B step 2) while one of the original's 787500 entries gives its unit orders (nestable): a player's unit order
	/// message (GameLogic::logicMessageDispatcher), a script action (ScriptActions::executeAction), a scenario's order
	/// (RA3Game); those orders, and the calls made inside them, go through ra3DupDrops' filter
	static Int s_ra3DupOrders;	///< (S-B step 2) how many Ra3DupOrderScope are open now
	struct Ra3DupOrderScope
	{
		explicit Ra3DupOrderScope( Bool on = TRUE ) : m_on( on ) { if (m_on) ++s_ra3DupOrders; }
		~Ra3DupOrderScope() { if (m_on) --s_ra3DupOrders; }
		Bool m_on;
	};
	/// (rules 4, S-B3 B3-1 = SM-04 W-3a step 3; r35 R35-02, E1 / E2) a module's call that goes through the original's order
	/// functions (787500 -> 6EFC50: the stance's idle, the attach's scan and detach, the ability's end,
	/// defect / capture, the retaliation's cmd 11 (r35 B correction 3)): its Ra3DupOrderScope is on unless
	/// GGC_RA3_DUPCMD_MODULES_OLD=1 (none: as S-B step 2) or the module's own DEBUG switch <modOld> =1 (the smoke's
	/// breakdown; not a switch of record)
	static Bool ra3DupModuleOn( const char *modOld );
	/// (S-B3 B3-2; r35 R35-03, E1) the memory forgotten where the original forgets it (802450, 773E10 -> 76D5D0): rules 4
	/// (ra3DupOn), unless GGC_RA3_DUPCMD_FORGET_OLD=1
	static Bool ra3DupForgetOn();
	/// (S-B3 B3-2; E11's review F) ra3DupForget there: rules 4 and a Red Alert 3 unit only (as ra3DupNote85)
	void ra3DupForgetB3();
	/// (S-B3 B3-1; E11's review B; r35 R35-05 / drone35.c 147-160, E1: 73B7F0 sends 54B0A0 cmd 5, then 571D90 cmd 0, both
	/// through 787500) the attach's cmd 5 before its move, remembered only: no point, no object, so never the same (6EFC50's
	/// point rule), passed and remembered, the frame now. STAND-IN: the idle itself not sent (ours moves on at once)
	void ra3DupNote5();
	/// (S-B3 B3-3) while a Ra3DupDetachScope is open the command given is taken by ra3DupDrops as the original's 0x59 (7A9BE0,
	/// 71BB40, +88 = 0: never remembered, so never dropped, its frame stamped); 0 none
	static Int s_ra3DupAs;
	struct Ra3DupDetachScope
	{
		explicit Ra3DupDetachScope( Bool on = TRUE ) : m_was( s_ra3DupAs ) { if (on) s_ra3DupAs = 0x10000 + 0x59; }
		~Ra3DupDetachScope() { s_ra3DupAs = m_was; }
		Int m_was;
	};

	// Common AI "status" effects -------------------------------------------------------------------
	Bool hasNationalism() const;
	Bool hasFanaticism() const;
	void evaluateMoraleBonus( Bool inHorde, Bool allowNationalism, HordeActionType type );
	void evaluateNationalismBonusClassic( Bool inHorde, Bool allowNationalism );
	void evaluateNationalismBonus( Bool inHorde, Bool allowNationalism );

#ifdef ALLOW_DEMORALIZE
	// demoralization ... what a nifty word to write.
	Bool isDemoralized() const { return m_demoralizedFramesLeft > 0; }
	void setDemoralized( UnsignedInt durationInFrames );
#endif

	Bool canPathThroughUnits() const { return m_canPathThroughUnits; }
	void setCanPathThroughUnits( Bool canPath ) { m_canPathThroughUnits = canPath; if (canPath) m_isBlockedAndStuck=false;}

	// Notify the ai that it has caused a crate to be created (usually by killing something.)
	void notifyCrate(ObjectID id) { m_crateCreated = id; }
	ObjectID getCrateID() const { return m_crateCreated; }
	Object* checkForCrateToPickup();

	void setIgnoreCollisionTime(Int frames) { m_ignoreCollisionsUntil = TheGameLogic->getFrame() + frames; }

	void setQueueForPathTime(Int frames);

	/// OpenCNC (Red Alert 3, IDA round 15, 15.6.2): while set, a path asked for (requestPath) is queued at once, not held
	/// back for coming within 3 frames of the last one (the guard's way back: AIGuardReturnState::onEnter sets it around
	/// its request; not saved, never set across frames)
	void setRA3PathAtOnce( Bool on ) { m_ra3PathAtOnce = on; }

	// For the attack move, that switches from move to attack, and the attack is CMD_FROM_AI,
	// while the move is the original command source.  John A.
	void friend_setLastCommandSource( CommandSourceType source ) {m_lastCommandSource = source;}

	Bool canAutoAcquire() const { return getAIUpdateModuleData()->m_autoAcquireEnemiesWhenIdle; }

  Bool canAutoAcquireWhileStealthed() const ;


protected:

	/*
		AIUpdates run in the initial phase.

		It's actually quite important that AI (the thing that drives Locomotors) and Physics
		run in the same order, relative to each other, for a given object; otherwise,
		interesting oscillations can occur in some situations, with friction being applied
		either before or after the locomotive force, making for huge stuttery messes. (srj)
	*/
	virtual SleepyUpdatePhase getUpdatePhase() const override { return PHASE_INITIAL; }
	/// OpenCNC (rules 4, round 25 C (a), E1: C4852C / C4E124 phase 0) the AI and all its kinds run in phase 0
	virtual Int getRA3UpdatePhase() const override { return 0; }

	void setGoalPositionClipped(const Coord3D* in, CommandSourceType cmdSource);

	virtual Bool isAllowedToRespondToAiCommands(const AICommandParms* parms) const;

	// getAttitude is protected because other places should call getMoodMatrixValue to get all the facts they need to consider.
	AttitudeType getAttitude() const;				///< get the current behavior modifier state.

	Bool blockedBy(Object *other); ///< Returns true if we are blocked by "other"
	Bool needToRotate(); ///< Returns true if we are not pointing in the right direction for movement.
	Real calculateMaxBlockedSpeed(Object *other) const;

	virtual UpdateSleepTime doLocomotor();	// virtual so subclasses can override
	UpdateSleepTime updateAttackingLocomotorSet();	///< OpenCNC (Red Alert 3): the ATTACKING locomotor set while it attacks
	void chooseGoodLocomotorFromCurrentSet();

	void setLastCommandSource( CommandSourceType source );

	// subclasses may want to override this, to use a subclass of AIStateMachine.
	virtual AIStateMachine* makeStateMachine();

	virtual Bool getTreatAsAircraftForLocoDistToGoal() const;

	// yes, protected, NOT public... try to avoid exposing the state machine directly, please
	AIStateMachine* getStateMachine() { return m_stateMachine; }
	const AIStateMachine* getStateMachine() const { return m_stateMachine; }

	void wakeUpNow();

public:

	/// the current state as Generals' AIStateType ((S3-0) Red Alert 3's machine has its own numbers: aiStateTypeOf)
	StateID getCurrentStateID() const { return getStateMachine()->aiStateTypeOf( getStateMachine()->getCurrentStateID() ); }
	/// (S3-0) the current state's own number in its machine (Red Alert 3's numbering in an RA3StateMachine)
	StateID getMachineStateID() const { return getStateMachine()->getCurrentStateID(); }
	/// OpenCNC (rules 4, E274 12-18, KNOCK_AI_WAKE: R52A-14 = R52-06, 778D00 -> AI vt+0x2B0 = 6EF560, E2) wake for the next frame
	void ra3KnockWake();
/// @ todo -- srj sez: JBA NUKE THIS CODE, IT IS EVIL
	void friend_addToWaypointGoalPath( const Coord3D *pathPoint ) { getStateMachine()->addToGoalPath(pathPoint); }

	// this is intended for use ONLY by W3dWaypointBuffer and AIFollowPathState.
	const Coord3D* friend_getGoalPathPosition( Int index ) const { return getStateMachine()->getGoalPathPosition( index ); }

	// this is intended for use ONLY by W3dWaypointBuffer.
	Int friend_getWaypointGoalPathSize() const;

	// this is intended for use ONLY by W3dWaypointBuffer.
	Int friend_getCurrentGoalPathIndex() const { return m_nextGoalPathIndex; }

	// this is intended for use ONLY by AIFollowPathState.
	void friend_setCurrentGoalPathIndex( Int index ) { m_nextGoalPathIndex = index; }
#ifdef DEBUG_LOGGING
	inline const Coord3D *friend_getRequestedDestination() const { return &m_requestedDestination; }
	inline const Coord3D *friend_getRequestedDestination2() const { return &m_requestedDestination2; }
#endif

	Object* getGoalObject() { return getStateMachine()->getGoalObject(); }	///< return the id of the current state of the machine
	const Coord3D* getGoalPosition() const { return getStateMachine()->getGoalPosition(); }	///< return the id of the current state of the machine

	WhichTurretType friend_getTurretSync() const { return m_turretSyncFlag; }
	void friend_setTurretSync(WhichTurretType t) { m_turretSyncFlag = t; }

	UnsignedInt getPriorWaypointID () { return m_priorWaypointID; };
	UnsignedInt getCurrentWaypointID () { return m_currentWaypointID; };

	void clearMoveOutOfWay() {m_moveOutOfWay1 = INVALID_ID; m_moveOutOfWay2 = INVALID_ID;}

	void setTmpValue(Int val) {m_tmpInt = val;}
	Int getTmpValue() {return m_tmpInt;}

	Bool getRetryPath() {return m_retryPath;}
	/// OpenCNC (P0-5 path cap, rules 4): the path is partial (Red Alert 3's search cap cut it): asked for again near its
	/// end (ra3MaybeExtendPath); a move does not end on it
	Bool ra3PathPartial() const { return m_ra3PathPartial; }
	/// fromCursor: (the four-switch package B) the move step's 600 rule asked for it (ra3PathStepped)
	void ra3MaybeExtendPath( Bool fromCursor = FALSE );
	/// OpenCNC (the four-switch package B; r32 B R32-06 2, E1 + E2: 777DC0) a move step of the new mover on the path: P the
	/// point a step's speed on from the path's cursor (691A70), the cursor to P's segment (69D770), then with a speed the
	/// 600 rule (698960: not complete and 600 or less from P: the extend) or else ring 2 (695BE0)
	void ra3PathStepped( Real speed );
	/// (B) the move step's 600 rule is the one for this unit (the new mover moves it; T6-2 on)
	Bool ra3Cursor600On() const;
	/// (push E change 1, round 25 A 25.1.5 (4)) an extend is queued (the pathfind queue runs it after the frame's others)
	Bool ra3ExtendQueued() const { return m_ra3Extending && m_waitingForPath; }
	/// (rules 4, e19_exp) arrived at a partial path's end (7F8FF0 / 7F6940 look not at completeness): its extend asked for
	/// or due goes (stand-in: what the original's ring 1 does for a unit that has arrived is not known)
	void ra3DropExtend() { if (m_ra3Extending) { m_ra3Extending = FALSE; m_waitingForPath = FALSE; } m_ra3ExtendNow = FALSE; m_ra3PathPartial = FALSE; }
	/// OpenCNC (e5_r29; r29 A 29.1.1 (2), ring 1 -> 70D950 -> 6B4830) the extend of a cut route search, run by the pathfinder's
	/// ring 1 in the frame of the cut: ready while the partial path it was asked for stays (no other request since)
	Bool ra3RingExtendReady() const;
	void ra3RunRingExtend( PathfindServicesInterface *pathfinder );

	void setAllowedToChase( Bool allow ) { m_allowedToChase = allow; }
	Bool isAllowedToChase() const { return m_allowedToChase; }

	// only for AIStateMachine.
	virtual void friend_notifyStateMachineChanged();

private:
	// this should only be called by load/save, or by chooseLocomotorSet.
	// it does no sanity checking; it just jams it in.
	Bool chooseLocomotorSetExplicit(LocomotorSetType wst);

private:
	UnsignedInt					m_priorWaypointID;						///< ID of the path we followed to before the most recent one
	UnsignedInt					m_currentWaypointID;					///< ID of the most recent one...

	AIStateMachine*			m_stateMachine;							///< the state machine
	UnsignedInt					m_nextEnemyScanTime;				///< how long until the next enemy scan
	ObjectID						m_currentVictimID;					///< if not INVALID_ID, this agent's current victim.
	Real								m_desiredSpeed;							///< the desired speed of the tank
	CommandSourceType		m_lastCommandSource;			/**< Keep track of the source of the last command we got.
																									This is set immediately before the SetState that goes
																									to the state machine, so onEnter in there can know where
																									the command came from.
																								*/

	GuardMode							m_guardMode;
	GuardTargetType				m_guardTargetType[2];
	Coord3D								m_locationToGuard;
	ObjectID							m_objectToGuard;
	const PolygonTrigger*	m_areaToGuard;

	// Attack Info --------------------------------------------------------------------------------------------
	const AttackPriorityInfo*	m_attackInfo;

	// "Planning Mode" -----------------------------------------------------------------------------------------
	enum { MAX_WAYPOINTS = 16 };
	Coord3D						m_waypointQueue[ MAX_WAYPOINTS ];		///< the waypoint queue
	Int								m_waypointCount;										///< number of waypoints in the queue
	Int								m_waypointIndex;										///< current waypoint we are moving to
	const Waypoint*		m_completedWaypoint;								///< Set to the last waypoint in a path when the FollowWaypointPath is complete.

	// Pathfinding ---------------------------------------------------------------------------------------------
	Path*				m_path;											///< current path to follow (for moving)
	ObjectID		m_requestedVictimID;
	Coord3D			m_requestedDestination;
	Coord3D			m_requestedDestination2;
	UnsignedInt	m_pathTimestamp;						///< time of path construction
	Bool				m_ra3PathAtOnce = FALSE;		///< (OpenCNC, IDA round 15) setRA3PathAtOnce
	ObjectID		m_ignoreObstacleID;					///< ignore this obstacle when pathfinding
	Real				m_pathExtraDistance;				///< If we are following a waypoint path, there will be extra distance beyond the current path.
	ICoord2D		m_pathfindGoalCell;					///< Cell we are moving towards.
	ICoord2D		m_pathfindCurCell;					///< Cell we are currently occupying.
	Int					m_blockedFrames;						///< Number of frames we've been blocked.
	Real				m_curMaxBlockedSpeed;				///< Max speed we can have and not run into blocking things.
	Real				m_bumpSpeedLimit;						///< Max speed after bumping a unit.
	UnsignedInt	m_ignoreCollisionsUntil;		///< Timer to cheat if we get stuck.
	/**
		If nonzero and >= now, frame when we should queueForPath.

		NEVER EVER EVER set this directly. you must call setQueueForPathTime() in ALL CASES.
		NEVER EVER EVER set this directly. you must call setQueueForPathTime() in ALL CASES.
		NEVER EVER EVER set this directly. you must call setQueueForPathTime() in ALL CASES.
		NEVER EVER EVER set this directly. you must call setQueueForPathTime() in ALL CASES.
	*/
	UnsignedInt	m_queueForPathFrame;
	Coord3D			m_finalPosition;						///< Final position for the moveto states.
	ObjectID		m_repulsor1;								///< First object we are running away from.
	ObjectID		m_repulsor2;								///< Second object we are running away from.
	Int					m_nextGoalPathIndex;				///< The simple goal path index we are moving to next.
	ObjectID		m_moveOutOfWay1;
	ObjectID		m_moveOutOfWay2;

	// Locomotors -------------------------------------------------------------------------------------------------
	enum LocoGoalType	 // Note - written out in save/load xfer, don't change these numbers.  jba.
	{
		NONE = 0,
		POSITION_ON_PATH = 1,
		POSITION_EXPLICIT = 2,
		ANGLE = 3
	};
	LocomotorSet			m_locomotorSet;
	Locomotor*				m_curLocomotor;
	const LocomotorTemplate*	m_ra3LocomotorApplied;	///< OpenCNC (R11.1): the locomotor whose statuses and model conditions the object has (applyRA3LocomotorState)
	LocomotorSetType	m_curLocomotorSet;
	LocoGoalType			m_locomotorGoalType;
	Coord3D						m_locomotorGoalData;

	// Turrets -------------------------------------------------------------------------------------------------
	TurretAI*					m_turretAI[MAX_TURRETS];		// ai for our turret (or null if no turret)
	WhichTurretType		m_turretSyncFlag;						///< for private use by multiturreted units where the turrets must sync with each other

	// AI -------------------------------------------------------------------------------------------
	AttitudeType	m_attitude;
	UnsignedInt		m_nextMoodCheckTime;
	UnsignedInt		m_ra3ReacqDue;			///< (S-C3) the frame the reacquire scan is due (a live target)
	UnsignedInt		m_ra3IdleFrames;		///< (S-C3) frames from a scan to the next with no target; ~0u: not set up yet
	UnsignedInt		m_ra3ReacqFrames;		///< (S-C3) with a target
	UnsignedInt		m_ra3ScanBase;			///< (S-C3) the AI's first update: the frame after it was made (80E310's first value counts from it)
	UnsignedInt		m_ra3FrozenSince;		///< (S-C3; R35-12) the frame a look found the timer frozen (7FE520 false); ~0u: running
	Bool			m_ra3SympathyTarget;	///< (S-C3) 8378F0's +156: its target came from a friend's

	// Common AI "status" effects -------------------------------------------------------------------
#ifdef ALLOW_DEMORALIZE
	UnsignedInt   m_demoralizedFramesLeft;
#endif
#ifdef ALLOW_SURRENDER
	UnsignedInt		m_surrenderedFramesLeft;				///< Non-zero when in a surrendered state
	Int						m_surrenderedPlayerIndex;				///< if surrendered, the playerindex to whom we are surrendered, or -1 if available for everyone
#endif

	// Note the id of a crate we caused to be created.
	ObjectID			m_crateCreated;

	Int						m_tmpInt;

	// -------------------------------------------------------------------
	Bool				m_doFinalPosition;					///< True if we are moving towards final position in a non-physics kind of way.
	Bool				m_waitingForPath;						///< True if we have a pathfind request outstanding.
	Bool				m_isAttackPath;							///< True if we have an attack path.
	Bool				m_isFinalGoal;							///< True if this path ends at our destination (as opposed to an intermediate point on a waypoint path).
	Bool				m_isApproachPath;						///< True if we are just approaching to tighten.
	Bool				m_isSafePath;								///< True if we are just approaching to tighten.
	Bool				m_movementComplete;					///< True if we finished an AIInternalMoveToState.
	Bool				m_ra3MoveEndKeep;						///< (rules 4, R40D-6) the ended move's cleanup keeps its path (read in the same update: not saved)
	Bool				m_isMoving;									///< True if we are in an AIInternalMoveToState.
	Bool				m_isBlocked;
	Bool				m_isBlockedAndStuck;				///< True if we are stuck & need to recompute path.
	Bool				m_upgradedLocomotors;
	Bool				m_canPathThroughUnits;			///< Can path through units.
	Bool				m_randomlyOffsetMoodCheck;	///< If true, randomly offset the mood check rate next time, to avoid "spiking" of ai checks
	Bool				m_isAiDead;									///< TRUE if dead
	Bool				m_isRecruitable;						///< TRUE if recruitable by the ai.
	Bool				m_executingWaypointQueue;						///< if true, we are moving thru the waypoints
	Bool				m_ra3PathPartial;				///< OpenCNC (P0-5 path cap): ra3PathPartial
	Bool				m_ra3Extending;					///< (P0-5 path cap) this request is an extend (doPathfind -> computePath)
	Int					m_ra3ExtendCount;				///< (e10_perf) req+152: the extends of this request so far (6B4830 adds 1; a new request 0; not saved)
	Bool				m_ra3PathFromSearch;			///< (push E change 1) the partial path is Red Alert 3's NORMAL search's (its extend is seeded)
	Bool				m_ra3ExtendNow;					///< (round 25 C b4) a cut hierarchical search: extend at once (not saved)
	Coord3D				m_ra3ExtendGoal;				///< (P0-5 path cap) the goal the partial path was asked for
	Bool				m_retryPath;								///< If true, we need to try the path a second time.  jba.
	Bool				m_allowedToChase;						///< Allowed to pursue targets.
	Int					m_ra3Stance;								///< OpenCNC (Red Alert 3): RA3Stance (saved by RA3StancesBehavior)
	Bool				m_ra3ReverseMove;						///< OpenCNC (Red Alert 3, R11.3): see isRA3ReverseMove
	RA3DisturbanceQueue	m_ra3Disturbances;					///< OpenCNC (rules 4, M3): see getRA3Disturbances
	RA3PushState	m_ra3Push;									///< OpenCNC (rules 4, M3 item 2): see getRA3PushState
	RA3Mover*		m_ra3Mover;									///< OpenCNC (rules 4, M2): see getRA3Mover
	void				doRA3MoverStep(Bool &blocked);		///< OpenCNC (rules 4, M2): doLocomotor's path move with RA3Mover
	Bool				m_ra3HasFinalFacing;				///< OpenCNC (Red Alert 3, S3): see setRA3FinalFacing
	Real				m_ra3FinalFacing;
	Coord3D			m_ra3GuardPoint;						///< OpenCNC (S3-4): the GUARD stance's saved guard point (see aiDoCommand;
	Bool				m_ra3HasGuardPoint = FALSE;	///< not saved, as the stored command)
	UnsignedInt	m_ra3NoAutoAcquireUntil = 0;	///< OpenCNC (IDA round 14): see ra3NoAutoAcquireFor
	UnsignedInt	m_ra3AimPermitFrame = 0;		///< OpenCNC (S3-2): see ra3AimPermitFrame (not saved: a frame's worth)
	Bool				m_ra3AimFireOnEntry = FALSE;
	AICommandParmsStorage m_ra3Current;			///< OpenCNC (IDA round 13): see ra3StoreCommand
	AICommandParmsStorage m_ra3Stored;
	Bool				m_ra3HasCurrent = FALSE;
	Bool				m_ra3CurrentPending = FALSE;		///< OpenCNC (rules 4, S-A4b): m_ra3Current kept, its command not run yet
	StateID			m_ra3CurrentState = INVALID_STATE_ID;	///< OpenCNC (rules 4, S-A4b): the root's state that command put the unit in
	Bool				m_ra3HasStored = FALSE;
	Bool				m_ra3RestorePending = FALSE;
	Bool				m_ra3KeptWhileIgnoring = FALSE;	///< (the BUSY package, B3) see ra3GiveKeptCommand (not saved)
	UnsignedInt			m_ra3BusyUntil = 0;			///< (the BUSY package, B1) see ra3StartBusy (not saved, not in the CRC)
	Bool				m_ra3BusyOwnsIgnore = FALSE;	///< (B1) IGNORE_AI_COMMAND was put on by the busy time (cleared at its end)
	UnsignedInt			m_ra3FreezeUntil = 0;		///< (the BUSY package, B2) see ra3StartFreeze (not saved, not in the CRC)
	UnsignedByte		m_ra3AirClaimN = 0;			///< (E266 12-16, AIR_GOAL_SPREAD) see ra3AirClaimN (not saved, not in the CRC: as the cells' claims)
	UnsignedInt			m_ra3FreezeAtFrom = 0;		///< (result-A package 2 A) see ra3StartFreezeFrom: its start ahead (0: none; not saved)
	UnsignedInt			m_ra3FreezeAtUntil = 0;		///< (result-A package 2 A) its end (not saved, not in the CRC)
	UnsignedInt			m_ra3Reloading15Until = 0;	///< (result-A package 2 A) status 15 put on by it, off then (0: not on)
	UnsignedInt         m_ra3Firing14Until = 0;     ///< (rules 4, E154 12-05, 10D) IS_FIRING_WEAPON put on by ra3NoteFiring, off then (0: not; not saved)
	Bool                m_ra3Firing14Owns = FALSE;  ///< (10D) it was off when ra3NoteFiring put it on (so it may take it off)
	ObjectID            m_ra3AssistDropped = INVALID_ID;	///< (rules 4, E202 12-07, 8b-3 ASSIST_EXACT) ra3NoteAssistDropped (saved: AIUpdate 14)
	/// OpenCNC (rules 4, E268 12-16, PREFIRE_CMD_CLEAR) ra3NoteOrder's notes. Not saved, not in the CRC: read by the weapon step of the
	/// command's frame or the next; after a load: no command noted, no attack command under way
	struct RA3OrderClear
	{
		UnsignedInt clearAt = 0;                ///< the frame of the last command noted; 0: none, or the step is through with it
		Bool attack = FALSE;                    ///< it was an attack command (an object, a point, a team, an area)
		ObjectID object = INVALID_ID;           ///< its object (an attack at an object)
		Bool timer = FALSE;                     ///< the scan timer was on then (ra3ScanTimerOn)
		Bool setUp = FALSE;                     ///< and set up (ra3SetUpScan)
		UnsignedInt moodWas = 0;                ///< m_nextMoodCheckTime then
		UnsignedInt frozenWas = ~0u;            ///< m_ra3FrozenSince then
		UnsignedInt prevAttackAt = 0;           ///< the attack command at an object under way then: its frame (0: none)
		ObjectID prevAttackObject = INVALID_ID; ///< and its object
		UnsignedInt scansWas = 0;               ///< scans then
		UnsignedInt scans = 0;                  ///< the scans noted so far (ra3NoteScan)
		UnsignedInt attackAt = 0;               ///< the attack command at an object under way now: its frame (0: none)
		ObjectID attackObject = INVALID_ID;     ///< and its object
		UnsignedInt dryAt = 0;                  ///< the frame of the look tried for the command (ra3OrderClearedFor)
		ObjectID dryGot = INVALID_ID;           ///< and what it found
		ObjectID kept = INVALID_ID;             ///< the scan gave this target back (ra3OrderKeeps)
		UnsignedInt keptBegun = 0;              ///< for the PreFire begun in this frame
	};
	RA3OrderClear m_ra3Oc;
	UnsignedInt         m_ra3EngagedUntil = 0;      ///< (rules 4, E201 12-07, 8b-2 ENGAGED_MC: AI +0x270) ENGAGED's timer (saved, version 13)
	UnsignedInt         m_ra3MovingPersistUntil = 0; ///< (EP1 0x00811000) AttackMovementPersistFrames timer for MODELCONDITION_MOVING
	const TurretAI     *m_ra3ActiveScanTurret = nullptr;
	Bool                m_ra3ActiveTurretAllowInAbility = FALSE;
	AsciiString         m_ra3ActiveTurretCompareList;
	UnsignedInt			m_ra3BusyClipUntil = 0;	///< (rules 4, E103 AP2-4) see ra3NoteClipBusy (0: none; not saved, not in the CRC)
	Int				m_ra3BusyClipSlot = -1;	///< (rules 4, E103 AP2-4) its weapon's slot
	// OpenCNC (rules 4, E192 12-07, FIRE_ROUND) what this frame's AI update left to the fire round (ra3RunFireRound): written in phase 0,
	// used and cleared in the same frame's round (saves come between frames): not saved, not in the CRC
	Bool				m_ra3FireTurrets = FALSE;
	Bool				m_ra3FireSet = FALSE;
	Bool				m_ra3FireIndependent = FALSE;
	Bool				m_ra3ClipCheckDue = FALSE;
	Bool				m_ra3Firing14Due = FALSE;
	Bool m_ra3EnterDueNow = FALSE;	///< (rules 4, E203 12-07, 8c WEAPON_DRAW_ENTER) a weapon's Fire over: the round's first step (not saved)
	Bool				m_ra3FireHasPos = FALSE;
	ObjectID			m_ra3FireVictimID = INVALID_ID;
	Coord3D				m_ra3FirePos = { 0.0f, 0.0f, 0.0f };
	UpdateSleepTime		m_ra3TurretSleepLast = UPDATE_SLEEP_NONE;	///< (FIRE_ROUND) the turrets' sleep at its last round (the AI's at most that)
	Bool				m_ra3GiveKeptNextUpdate = FALSE;	///< (FIRE_ROUND, CLIPBACK) the round ended AP2-4's busy time: the kept command next update
	void ra3FireRoundClear();
	void ra3FireRoundEnqueue();
	const SpecialPowerTemplate *m_ra3KeptPower = nullptr;	///< (S-A2, K) see ra3KeepPowerOrder (not saved, not in the CRC)
	ObjectID			m_ra3KeptPowerTarget = INVALID_ID;
	Bool				m_ra3KeptPowerAtPos = FALSE;
	Coord3D				m_ra3KeptPowerPos;
	Real				m_ra3KeptPowerAngle = 0.0f;
	UnsignedInt			m_ra3KeptPowerOptions = 0;
	AICommandParmsStorage m_ra3Kept976;		///< (rules 4, F-21c) see ra3OneSlotOn: the command an ability gives back (AI+0x3D0; not saved,
	Bool				m_ra3Has976 = FALSE;		///< not in the CRC, as the stored command)
	Bool				m_ra3GiveKeptAfterExit = FALSE;	///< (G-17) see ra3LeftFactory (not saved, not in the CRC, as m_ra3KeptWhileIgnoring)
	Int					m_ra3DupType = -1;			///< (S-B) see ra3DupDrops: the last command passed (AI+1188; -1 none), its point
	Coord3D				m_ra3DupPos;				///< (AI+1196), object (AI+1208) and the frame it passed (AI+1284); saved (version 11)
	ObjectID			m_ra3DupTarget = INVALID_ID;
	UnsignedInt			m_ra3DupFrame = 0;
	UnsignedInt			m_ra3DupDropped = 0;		///< (E47) ra3DupDroppedCount (not saved, not in the CRC)
	Bool				m_isInUpdate;								///< If true, we are inside our update method.
	Bool				m_fixLocoInPostProcess;
};

//------------------------------------------------------------------------------------------------------------
// Inlines
//
