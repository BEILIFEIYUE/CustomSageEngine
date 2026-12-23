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

// TurretAI.h
// Author: Steven Johnson, April 2002
// Simple turret behavior

#pragma once

#include "Common/StateMachine.h"
#include "Common/GameMemory.h"
#include "Common/AsciiString.h"
#include "GameLogic/WeaponEffect.h"
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include <vector>

const Real DEFAULT_TURN_RATE = 0.01f;
const Real DEFAULT_PITCH_RATE = 0.01f;

/**
 * The TurretAI state IDs.
 * Each of these constants will be associated with an instance of a State class
 * in a given StateMachine.
 */
enum TurretStateType CPP_11(: Int)
{
	TURRETAI_IDLE,
	TURRETAI_IDLESCAN,
	TURRETAI_AIM,															///< aim turret at GoalObject
	TURRETAI_FIRE,														///< fire turret at GoalObject
	TURRETAI_RECENTER,												///< rotate turret back to default position
	TURRETAI_HOLD,														///< hold turret position for a bit before recenter
	// OpenCNC (rules 4, IDA round 26 D 26.6.1 (3), S-6: 8335E0's states 6-10, the busy family, E1 + E2; only while the
	// owner has one of its InvalidIdleScanObjectStatus: TurretAI::isRA3Busy)
	TURRETAI_RA3_BUSY_RECENTER,							///< 6: recenter, then wait (7)
	TURRETAI_RA3_BUSY,										///< 7: TurretAIBusyState: wait (8805C0)
	TURRETAI_RA3_BUSY_RECENTER_AIM,					///< 8: recenter, then aim by the body (9)
	TURRETAI_RA3_BUSY_AIM,								///< 9: TurretAIAimTurretStateWhenBusy: the body within 0.1 rad of the target
	TURRETAI_RA3_BUSY_FIRE,								///< 10: UnitAIBusyState: may fire (6DBFF0 takes 10 as 3)

	NUM_TURRETAI_STATES
};

// FORWARD DECLARATIONS ///////////////////////////////////////////////////////////////////////////
class Weapon;
class TurretAI;

//-----------------------------------------------------------------------------------------------------------
/**
 * The AI state machine.  This is used by AIUpdate to implement all of the
 * commands in the AICommandInterface.
 */
class TurretStateMachine : public StateMachine
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( TurretStateMachine, "TurretStateMachine" );

public:
	/**
	 * The implementation of this constructor defines the states
	 * used by this machine.
	 */
	TurretStateMachine( TurretAI* tai, Object* owner, AsciiString name );

	TurretAI* getTurretAI() const { return m_turretAI; }

	virtual void clear() override;
	virtual StateReturnType resetToDefaultState() override;
	virtual StateReturnType setState( StateID newStateID ) override;

private:
	TurretAI* m_turretAI;

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
};

//-----------------------------------------------------------------------------------------------------------
class TurretState : public State
{
	MEMORY_POOL_GLUE_ABC(TurretState)
protected:
	TurretState( TurretStateMachine* machine, AsciiString name ) : State( machine, name) { }
	TurretAI* getTurretAI() { return ((TurretStateMachine*)getMachine())->getTurretAI(); }
};
EMPTY_DTOR(TurretState)

//-----------------------------------------------------------------------------------------------------------
class TurretAIIdleState : public TurretState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(TurretAIIdleState, "TurretAIIdleState")
public:
	TurretAIIdleState( TurretStateMachine* machine ) : TurretState( machine, "TurretAIIdleState"), m_nextIdleScan(0) { }
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
private:
	void resetIdleScan();
	UnsignedInt m_nextIdleScan;
};
EMPTY_DTOR(TurretAIIdleState)

//-----------------------------------------------------------------------------------------------------------
class TurretAIIdleScanState : public TurretState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(TurretAIIdleScanState, "TurretAIIdleScanState")
public:
	TurretAIIdleScanState( TurretStateMachine* machine ) : TurretState( machine, "TurretAIIdleScanState"), m_desiredAngle(0) { }
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
private:
	Real m_desiredAngle;
};
EMPTY_DTOR(TurretAIIdleScanState)

//-----------------------------------------------------------------------------------------------------------
/**
 * Aim a turret at GoalObject
 */
class TurretAIAimTurretState : public TurretState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(TurretAIAimTurretState, "TurretAIAimTurretState")
private:
#ifdef INTER_TURRET_DELAY
	UnsignedInt m_extraDelay;
#endif
	Bool m_ra3Busy;		///< (rules 4, r26 D S-6) 9: TurretAIAimTurretStateWhenBusy: the body aims, not the turret
public:
	TurretAIAimTurretState( TurretStateMachine* machine, Bool ra3Busy = FALSE ) :
		TurretState( machine, ra3Busy ? "TurretAIAimTurretStateWhenBusy" : "TurretAIAimTurretState" ), m_ra3Busy( ra3Busy )
	{

	}
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
protected:
	// snapshot interface	STUBBED - no member vars to save. jba.
	virtual void crc( Xfer *xfer ) override {};
	virtual void xfer( Xfer *xfer ) override {XferVersion cv = 1;	XferVersion v = cv; xfer->xferVersion( &v, cv );}
	virtual void loadPostProcess() override {};
};
EMPTY_DTOR(TurretAIAimTurretState)

//-----------------------------------------------------------------------------------------------------------
/**
 * Rotate a turret back to its default position
 */
class TurretAIRecenterTurretState : public TurretState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(TurretAIRecenterTurretState, "TurretAIRecenterTurretState")
public:
	TurretAIRecenterTurretState( TurretStateMachine* machine ) : TurretState( machine, "TurretAIRecenterTurretState" ) { }
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
protected:
	// snapshot interface	STUBBED - no member vars to save. jba.
	virtual void crc( Xfer *xfer ) override {};
	virtual void xfer( Xfer *xfer ) override {XferVersion cv = 1;	XferVersion v = cv; xfer->xferVersion( &v, cv );}
	virtual void loadPostProcess() override {};
};
EMPTY_DTOR(TurretAIRecenterTurretState)

//-----------------------------------------------------------------------------------------------------------
/**
 * Hold turret position for a bit before recenter
 */
class TurretAIHoldTurretState : public TurretState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(TurretAIHoldTurretState, "TurretAIHoldTurretState")
private:
	UnsignedInt m_timestamp;										///< frame this state was last entered
public:
	TurretAIHoldTurretState( TurretStateMachine* machine ) : TurretState( machine , "AIHoldTurretState")
	{
		m_timestamp = 0;
	}
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
};
EMPTY_DTOR(TurretAIHoldTurretState)

//-----------------------------------------------------------------------------------------------------------
/**
 * OpenCNC (rules 4, r26 D S-6) 7: TurretAIBusyState (enter / update 8805C0: it waits); its conditions take it on
 */
class TurretAIRA3BusyState : public TurretState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(TurretAIRA3BusyState, "TurretAIRA3BusyState")
public:
	TurretAIRA3BusyState( TurretStateMachine* machine ) : TurretState( machine, "TurretAIBusyState" ) { }
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override { return STATE_CONTINUE; }
protected:
	virtual void crc( Xfer *xfer ) override {};
	virtual void xfer( Xfer *xfer ) override {XferVersion cv = 1;	XferVersion v = cv; xfer->xferVersion( &v, cv );}
	virtual void loadPostProcess() override {};
};
EMPTY_DTOR(TurretAIRA3BusyState)

//-------------------------------------------------------------------------------------------------
class TurretAIData : public MemoryPoolObject
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(TurretAIData, "TurretAIData")
public:
	Real						m_turnRate;
	Real						m_pitchRate;
	Real						m_naturalTurretAngle;
	Real						m_naturalTurretPitch;
	Real						m_turretFireAngleSweep[RA3_WEAPONSLOT_COUNT];	///< if nonzero, sweep within +/- this angle range while firing
	Real						m_turretSweepSpeedModifier[RA3_WEAPONSLOT_COUNT];	///< While sweeping, change your speed by this
	Real						m_firePitch;						///< if nonzero, I am on target at this fixed pitch, not when pointing at target
	Real						m_minPitch;							///< dependent on allowspitch. defaults to 0 (horizontal). The lowest pitch allowed (negative to allow pointing down of a high turret)
	Real						m_groundUnitPitch;			///< dependent on allowspitch. defaults to 0 (horizontal). The lowest pitch allowed when firing at ground units to give the weapon an arc.  jba
	UnsignedInt			m_turretWeaponSlots;		///< which WeaponSlots are controlled by this turret
#ifdef INTER_TURRET_DELAY
	UnsignedInt			m_interTurretDelay;			///< special-case for multiturret battleships
#endif
	Real						m_minIdleScanAngle;			///< max angle the turret can turn while idling
	Real						m_maxIdleScanAngle;			///< max angle the turret can turn while idling
	UnsignedInt			m_minIdleScanInterval;	///< min interval between idle scans
	UnsignedInt			m_maxIdleScanInterval;	///< max interval between idle scans
	UnsignedInt			m_recenterTime;					///< time to wait before recentering turret
	Bool						m_initiallyDisabled;		///< manually controlled and disabled.
	Bool						m_firesWhileTurning;    ///< so the firing state does not instantly expire the turning state
	Bool						m_isAllowsPitch;				///< This type of turret can pitch up and down as well as spin
	// OpenCNC (S3-2, Red Alert 3's TurretAIData; IDA round 11 11.9, round 13 13.6)
	Real						m_ra3IdleTurnRate = 0.5f;	///< IdleTurnRateModifier: idle scan, recenter (0.5 as Zero Hour's)
	Real						m_ra3DeflectionCW = 0.0f;		///< MaxDeflectionClockwise (radians): when m_ra3Deflects
	Real						m_ra3DeflectionACW = 0.0f;	///< MaxDeflectionAntiClockwise
	Bool						m_ra3Deflects = FALSE;			///< its turn range is limited about its natural angle
	Bool						m_ra3RecenterOutOfRange = TRUE;	///< RecenterWhenOutOfTurnRange: a target out of range: back to the natural angle
	std::vector<AsciiString>	m_ra3InvalidIdleScanStatus;	///< InvalidIdleScanObjectStatus (Red Alert 3's statuses, RA3WeaponStatuses): no idle scan while one is on (the busy branch)
	std::vector<AsciiString>	m_ra3HardpointWeapons;	///< (rules 4, r26 D S-6) weapons of the original's hardpoint slots in an engine slot this turret controls: not its
	std::vector<AsciiString>	m_ra3TurretWeapons;	///< (rules 4, E245 12-13, TURRET_LATER_WEAPONS) the turret slot's weapons a later weapon set lays in an engine slot ControlledWeaponSlots does not name: that slot is the turret's while it holds one
	Real						m_ra3BlindFireDistance = 0.0f;	///< (rules 4, r26 D S-5) BlindFireDistance (TurretAIData +80): the weapon's request within it, aimed or not
	/// OpenCNC (rules 4 in use, E254 12-14, the fourth cycle's no. 4 SLOT_TURRET_AIM: R51-29 = R51C-29-1..4, every WeaponSlotTurret's own TurretAI,
	/// E1 + E2) RA3SlotTurret: the Red Alert 3 slot ID of the later turret slot this turret is (the importer's AltTurret / RA3Turret3); 0: not
	/// one. Made only while TurretAI::ra3SlotTurretsOn (AIUpdateInterface's constructor)
	UnsignedInt					m_ra3SlotTurret = 0;
	/// (E254, TURRET_ARC_PICK: R51E-84, 80E250's +0x2A, E2) RA3CanPickTargetsOutOfTurretAngle: its look takes a target out of its arc (the data: none)
	Bool						m_ra3PickOutOfArc = FALSE;
	/// OpenCNC (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets"; the turret's own TurretAITargetChooserData, the importer's
	/// ra3TurretChooserLines) RA3AcquireDynamicOutOfRange: CanAcquireDynamicIfAssignedOutOfRange (+0x29: 7F2A10, R52TB-2 / R52A-44, E2);
	/// RA3TurretVisionMultiplier: max(1, its ObjectVisionRange Ranges) (the record's +32, 7FE210; 80E310's rule, R34-07, E1);
	/// RA3TurretIdleScanDelay: its IdleScanDelay in seconds (R52A-22; -1: no chooser's data, no look of its own);
	/// RA3ActiveWhenPerformingSpecialAbility (+0x28: 6FB7A0, R52A-23, E2). Read under rules 4 only
	Bool						m_ra3DynOutOfRange = FALSE;
	Real						m_ra3VisionMult = 1.0f;
	Real						m_ra3ScanDelay = -1.0f;
	Bool						m_ra3ActiveInAbility = FALSE;
	Bool						m_ra3CheckVisionRange = FALSE;
	AsciiString					m_ra3CompareList;
	struct RA3TurretVisionRule
	{
		Real mult = 1.0f;
		WeaponObjectFilter filter;
	};
	std::vector<RA3TurretVisionRule> m_ra3VisionRules;
	/// OpenCNC (Uprising RU1-13): WeaponSlot_Turret ForceRotateObjectToMaintainFiringArc (default TRUE; FALSE on Giga-Fortress sea corner turrets)
	Bool						m_ra3ForceRotateHull = TRUE;
	static void parseRA3Deflection(INI* ini, void *instance, void *store, const void* userData);
	static void parseRA3TurretVisionRule(INI* ini, void *instance, void *store, const void* userData);

	TurretAIData();
	static void buildFieldParse(MultiIniFieldParse& p);

	static void parseTurretSweep(INI* ini, void *instance, void *store, const void* userData);
	static void parseTurretSweepSpeed(INI* ini, void *instance, void *store, const void* userData);
};
EMPTY_DTOR(TurretAIData)

//-----------------------------------------------------------------------------------------------------
enum TurretTargetType CPP_11(: Int)
{
	TARGET_NONE,
	TARGET_OBJECT,
	TARGET_POSITION
};

//-----------------------------------------------------------------------------------------------------
/**
 * Turret behavior implementation.
 */
class TurretAI : public MemoryPoolObject, public Snapshot, public NotifyWeaponFiredInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( TurretAI, "TurretAI" )

public:
	TurretAI(Object* owner, const TurretAIData* data, WhichTurretType tur);
	// virtual destructor prototype provided by memory pool declaration

	Real getTurretAngle() const { return m_angle; }
	Real getTurretPitch() const { return m_pitch; }
	Real getMinPitch() const { return m_data->m_minPitch; }
	Bool isAllowsPitch() const { return m_data->m_isAllowsPitch; }
	Real getTurnRate() const { return m_data->m_turnRate; }
	Real getNaturalTurretAngle() const { return m_data->m_naturalTurretAngle; }
	Real getPitchRate() const { return m_data->m_pitchRate; }
	Real getFirePitch() const { return m_data->m_firePitch; }
	Real getGroundUnitPitch() const { return m_data->m_groundUnitPitch; }
	Real getNaturalTurretPitch() const { return m_data->m_naturalTurretPitch;	}
	Real getTurretFireAngleSweepForWeaponSlot( WeaponSlotType slot ) const;
	Real getTurretSweepSpeedModifierForWeaponSlot( WeaponSlotType slot ) const;
	Real getMinIdleScanAngle() const { return m_data->m_minIdleScanAngle;	}
	Real getMaxIdleScanAngle() const { return m_data->m_maxIdleScanAngle;	}
	UnsignedInt getMinIdleScanInterval() const { return m_data->m_minIdleScanInterval;	}
	UnsignedInt getMaxIdleScanInterval() const { return m_data->m_maxIdleScanInterval;	}
	UnsignedInt getRecenterTime() const { return m_data->m_recenterTime;	}
	Real getIdleTurnRateModifier() const { return m_data->m_ra3IdleTurnRate; }	///< (S3-2) 0.5 but Red Alert 3's IdleTurnRateModifier
	Bool isRA3IdleScanBlocked() const;	///< (S3-2) it has an InvalidIdleScanObjectStatus (the original's busy branch)
	Bool isRA3Busy() const;				///< (rules 4, r26 D S-6: 7FF2F0) busy: GGC_RA3_TURRET_BUSY_OLD unset and isRA3IdleScanBlocked
	Bool isRA3InArc(Real bodyAngle) const;	///< (rules 4, E235 12-12, TURRET_ARC_AIM: 7F2940) an aim at bodyAngle (from the body's facing) in its turn range
	Bool ra3HasTurretTargetObject();	///< (r26 D S-6: 833580) a live target object and the current weapon on this turret
	Real getRA3BlindFireDistance() const { return m_data->m_ra3BlindFireDistance; }	///< (r26 D S-5) 0: none
	Object* getOwner() { return m_owner; }
	const Object* getOwner() const { return m_owner; }

	Bool isOwnersCurWeaponOnTurret() const;
	Bool isWeaponSlotOnTurret(WeaponSlotType wslot) const;
	/// OpenCNC (rules 4, E254 12-14, the fourth cycle's no. 4 SLOT_TURRET_AIM) a Red Alert 3 game of rules 4 and GGC_RA3_SLOT_TURRET_AIM_OLD not 1:
	/// the slot turrets are made (TurretAIData::m_ra3SlotTurret), fed, asked
	static Bool ra3SlotTurretsOn();
	Bool isRA3SlotTurret() const { return m_data->m_ra3SlotTurret != 0; }
	UnsignedInt getRA3SlotTurretId() const { return m_data->m_ra3SlotTurret; }
	/// (E254) it takes an object target: a slot turret while a slot of its Red Alert 3 slot holds a weapon; another, the current weapon on it
	Bool ra3TakesTarget() const;
	/// (E254) a slot turret aimed at victim at its last update (this frame or the one before: 835540's "3 at this target")
	Bool ra3SlotAimedAt(const Object *victim) const;
	Bool ra3SlotAimedAtPos(const Coord3D *pos) const;
	/// (E254) a slot turret's AIM: it turns (and pitches) at its target and notes when aimed; never a success (no FIRE state of its own)
	StateReturnType ra3SlotAimUpdate();
	/// (E254, TURRET_ARC_PICK) a turret with a MaxDeflection and no CanPickTargetsOutOfTurretAngle (80E250 filters its candidates)
	Bool ra3PicksInArc() const { return m_data->m_ra3Deflects && !m_data->m_ra3PickOutOfArc; }
	Bool ra3ForcesBodyRotate() const { return m_data->m_ra3ForceRotateHull; }
	UnsignedInt m_ra3SlotAimFrame = 0;				///< (E254) the frame it was last aimed (TurretAI version 3)
	ObjectID m_ra3SlotAimTarget = INVALID_ID;		///< (E254) at what (TurretAI version 3)
	/// OpenCNC (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets") its switches: GGC_RA3_SLOT_TURRET_DROP_OLD (835610: the
	/// assigned target given up out of 7FE210's reach), GGC_RA3_SLOT_TURRET_SCAN_OLD (its own look on its own timer),
	/// GGC_RA3_TURRET_SHORT_WAY_OLD (80DE60: the turn the short way round); each =1, or not rules 4: as before
	static Bool ra3DropOn();
	static Bool ra3ScanOn();
	static Bool ra3ShortWayOn();
	static Bool ra3AbilityActiveOn();
	Bool ra3AllowsFireInAbility() const;
	Bool isRA3ActiveInAbility() const { return m_data->m_ra3ActiveInAbility; }
	/// (E267, DROP) 7FE210: victim inside the owner's vision x m_ra3VisionMult beyond both bounding circles (719040, 2D) and inside its arc
	Bool ra3AssignedInReach(const Object *victim) const;
	/// (E267) updateTurretAI's step before its machine: the assigned target given up / taken back (DROP), its own look (SCAN); the frame
	/// it must run again at the latest (0: none asked)
	UnsignedInt ra3TargetStep(UnsignedInt now);
	/// (E267) it holds an object target now (alive); the one it found itself (else nullptr); its assigned target is given up now
	Bool ra3HoldsTarget() const;
	Object *ra3OwnTarget() const;
	Bool ra3AssignedDropped() const { return m_ra3Dropped; }
	/// (E267) the engine slot is this turret's: a slot turret's by its Red Alert 3 slot ID, another's by isWeaponSlotOnTurret
	Bool ra3OwnsSlot(WeaponSlotType wslot) const;
	ObjectID m_ra3Assigned = INVALID_ID;			///< (E267) the target its AI gave it last (TurretAI version 4)
	Bool m_ra3AssignedForce = FALSE;				///< (E267) and its force flag (version 4)
	Bool m_ra3Dropped = FALSE;						///< (E267) that target is out of 7FE210's reach: given up (+0xA0 "use its own") (version 4)
	Bool m_ra3OwnHeld = FALSE;						///< (E267) the target it holds is its own look's (version 4)
	UnsignedInt m_ra3ScanNext = 0;					///< (E267) its own look's next frame; 0: not begun (version 4)
	UnsignedInt m_ra3ScanFrozenSince = ~0u;			///< (Route 1 R1-2: 0x837E90 timer freeze while 0x7FE520 barred; not saved, not in CRC)
	Bool m_ra3OwnSet = FALSE;						///< (E267) setTurretTargetObject called by the turret itself (not saved)
	virtual Bool isAttackingObject() const override { return m_target == TARGET_OBJECT; }
	Bool isForceAttacking() const { return m_isForceAttacking; }
	virtual Bool ra3FiresOnEntry() override;		///< (S3-2) see NotifyWeaponFiredInterface
	virtual void ra3NotePermitted() override;
	UnsignedInt m_ra3PermitFrame = 0;				///< (S3-2) the last frame its aim's check passed
	Bool m_ra3FireOnEntry = FALSE;					///< (S3-2) passed the frame before too: its Fire state fires as entered
	Bool m_ra3AimPending = FALSE;					///< (r25 D (a) change 2) an object target to aim at, at the next update (not saved)
	Bool m_ra3BusyAimed = FALSE;					///< (r26 D S-6) 9 passed for this target: 10 does not look again (not saved; GGC_RA3_TURRET_BUSY10_OLD=1 only since r27 D S-6b)

	// this will cause the turret to continuously track the given victim.
	// passing null will allow the turret to revert back to "normal" position.
	void setTurretTargetObject(Object* o, Bool forceAttacking);
	void setTurretTargetPosition(const Coord3D* pos);
	void recenterTurret();
	Bool isTurretInNaturalPosition() const;

	void setTurretEnabled( Bool enabled );
	Bool isTurretEnabled() const { return m_enabled; }

	/**
		return true iff the turret is trying to aim at the victim, BUT not yet pointing in
		the right dir.
	*/
	Bool isTryingToAimAtTarget(const Object* victim) const;

	UpdateSleepTime updateTurretAI();			///< implement this module's behavior

	virtual void notifyFired() override;
	virtual void notifyNewVictimChosen(Object* victim) override;
	virtual const Coord3D* getOriginalVictimPos() const override { return nullptr; }	// yes, we return nullptr here
	virtual Bool isWeaponSlotOkToFire(WeaponSlotType wslot) const override;

	// these are only for use by the state machines... don't call them otherwise, please
	Bool friend_turnTowardsAngle(Real desiredAngle, Real rateModifier, Real relThresh);
	Bool friend_turnTowardsPitch(Real pitch, Real rateModifier);
	Bool friend_getPositiveSweep() const { return m_positiveSweep; }
	void friend_setPositiveSweep(Bool b) { m_positiveSweep = b; }
	Bool friend_isSweepEnabled() const;
	WhichTurretType friend_getWhichTurret() const { return m_whichTurret; }
#ifdef INTER_TURRET_DELAY
	UnsignedInt friend_getInterTurretDelay();
#endif
	Bool friend_isAnyWeaponInRangeOf(const Object* o) const;
	TurretTargetType friend_getTurretTarget( Object*& obj, Coord3D& pos, Bool clearDeadTargets = TRUE ) const;
	Bool friend_getTargetWasSetByIdleMood() const { return m_targetWasSetByIdleMood; }
	const Team* friend_getVictimInitialTeam() const { return m_victimInitialTeam; }
	void friend_checkForIdleMoodTarget();
	UnsignedInt friend_getNextIdleMoodTargetFrame() const;
	void friend_notifyStateMachineChanged();

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

private:


	void startRotOrPitchSound();					///< start turret rotation sound
	void stopRotOrPitchSound();						///< stop turret rotation sound
	void removeSelfAsTargeter();

#ifdef INTER_TURRET_DELAY
	void getOtherTurretWeaponInfo(Int& numSelf, Int& numSelfReloading, Int& numSelfReady, Int& numOther, Int& numOtherReloading, Int& numOtherReady) const;
#endif

	const TurretAIData*				m_data;
	const WhichTurretType			m_whichTurret;
	Object*										m_owner;
	TurretStateMachine*				m_turretStateMachine;							///< the state machine
	Real											m_angle;										///< angle of the turret
	Real											m_pitch;										///< pitch angle, if this supports it
	AudioEventRTS							m_turretRotOrPitchSound;		///< Sound of turret rotation
	UnsignedInt								m_enableSweepUntil;
	Team*											m_victimInitialTeam; // The team of the victim at the BEGINNING of the attack. If it changes, we may need to stop the attack.
	mutable TurretTargetType	m_target;
	UnsignedInt								m_continuousFireExpirationFrame;
	UnsignedInt								m_sleepUntil;

	Bool										m_playRotSound : 1;
	Bool										m_playPitchSound : 1;
	Bool										m_positiveSweep : 1;
	Bool										m_didFire : 1;
	Bool										m_enabled : 1;
	Bool										m_firesWhileTurning : 1;
	Bool										m_isForceAttacking : 1;
	mutable Bool						m_targetWasSetByIdleMood : 1;

};
