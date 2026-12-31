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

// RA3TurretAI.h
// Desc: the turret of a SAGE 2 AI (Red Alert 3's TurretAIUpdate): its busy states, turn range, own target chooser, slot turrets
//       (RA3AIUpdateInterface); Zero Hour's is ZHTurretAI

#pragma once

#include "Common/AudioEventRTS.h"
#include "Common/SageGame.h"
#include "GameLogic/TurretAI.h"
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include "GameLogic/SageStateMachine.h"
#include "GameLogic/WeaponEffect.h"
#include <vector>
#include <memory>

class RA3TargetRecord;

// FORWARD DECLARATIONS ///////////////////////////////////////////////////////////////////////////
class Weapon;
class RA3Weapon;
class RA3TurretAI;

//-----------------------------------------------------------------------------------------------------------
/**
 * The AI state machine.  This is used by AIUpdate to implement all of the
 * commands in the AICommandInterface.
 */
class RA3TurretStateMachine : public SageStateMachine
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3TurretStateMachine, "RA3TurretStateMachine" );

public:
	/**
	 * The implementation of this constructor defines the states
	 * used by this machine.
	 */
	RA3TurretStateMachine( RA3TurretAI* tai, Object* owner, AsciiString name );

	RA3TurretAI* getTurretAI() const { return m_turretAI; }

	virtual void clear() override;
	virtual StateReturnType resetToDefaultState() override;
	virtual StateReturnType setState( StateID newStateID ) override;

private:
	void wakeTurret();		///< its turret runs again this frame (7F30D0)
	RA3TurretAI* m_turretAI;

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
};

//-----------------------------------------------------------------------------------------------------------
class RA3TurretState : public State
{
	MEMORY_POOL_GLUE_ABC(RA3TurretState)
protected:
	RA3TurretState( RA3TurretStateMachine* machine, AsciiString name ) : State( machine, name) { }
	RA3TurretAI* getTurretAI() { return ((RA3TurretStateMachine*)getMachine())->getTurretAI(); }
};
EMPTY_DTOR(RA3TurretState)

//-----------------------------------------------------------------------------------------------------------
class RA3TurretAIIdleState : public RA3TurretState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3TurretAIIdleState, "RA3TurretAIIdleState")
public:
	RA3TurretAIIdleState( RA3TurretStateMachine* machine ) : RA3TurretState( machine, "TurretAIIdleState"), m_nextIdleScan(0) { }
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
private:
	void resetIdleScan();
	StateReturnType waitOn();
	UnsignedInt m_nextIdleScan;
};
EMPTY_DTOR(RA3TurretAIIdleState)

//-----------------------------------------------------------------------------------------------------------
class RA3TurretAIIdleScanState : public RA3TurretState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3TurretAIIdleScanState, "RA3TurretAIIdleScanState")
public:
	RA3TurretAIIdleScanState( RA3TurretStateMachine* machine ) : RA3TurretState( machine, "TurretAIIdleScanState"), m_desiredAngle(0) { }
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
EMPTY_DTOR(RA3TurretAIIdleScanState)

//-----------------------------------------------------------------------------------------------------------
/**
 * Aim a turret at GoalObject
 */
class RA3TurretAIAimTurretState : public RA3TurretState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3TurretAIAimTurretState, "RA3TurretAIAimTurretState")
private:
	Bool m_ra3Busy;		///< (rules 4, r26 D S-6) 9: TurretAIAimTurretStateWhenBusy: the body aims, not the turret
public:
	RA3TurretAIAimTurretState( RA3TurretStateMachine* machine, Bool ra3Busy = FALSE ) :
		RA3TurretState( machine, ra3Busy ? "TurretAIAimTurretStateWhenBusy" : "TurretAIAimTurretState" ), m_ra3Busy( ra3Busy )
	{

	}
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
	StateReturnType aimByRecord( RA3TurretAI *turret, Object *obj );		///< 833900
protected:
	// snapshot interface	STUBBED - no member vars to save. jba.
	virtual void crc( Xfer *xfer ) override {};
	virtual void xfer( Xfer *xfer ) override {XferVersion cv = 1;	XferVersion v = cv; xfer->xferVersion( &v, cv );}
	virtual void loadPostProcess() override {};
};
EMPTY_DTOR(RA3TurretAIAimTurretState)

//-----------------------------------------------------------------------------------------------------------
/**
 * Rotate a turret back to its default position
 */
class RA3TurretAIRecenterTurretState : public RA3TurretState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3TurretAIRecenterTurretState, "RA3TurretAIRecenterTurretState")
public:
	RA3TurretAIRecenterTurretState( RA3TurretStateMachine* machine, Bool idleRate = TRUE ) : RA3TurretState( machine, "TurretAIRecenterTurretState" ), m_idleRate( idleRate ) { }
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
protected:
	// snapshot interface	STUBBED - no member vars to save. jba.
	virtual void crc( Xfer *xfer ) override {};
	virtual void xfer( Xfer *xfer ) override {XferVersion cv = 1;	XferVersion v = cv; xfer->xferVersion( &v, cv );}
	virtual void loadPostProcess() override {};
private:
	const Bool m_idleRate;		///< (8335E0, 812FD0: its +0x20, E1) at IdleTurnRateModifier (4, 6), else at the full rate (8: before the body aims)
};
EMPTY_DTOR(RA3TurretAIRecenterTurretState)

//-----------------------------------------------------------------------------------------------------------
/**
 * Hold turret position for a bit before recenter
 */
class RA3TurretAIHoldTurretState : public RA3TurretState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3TurretAIHoldTurretState, "RA3TurretAIHoldTurretState")
private:
	StateReturnType waitOn();
	UnsignedInt m_timestamp;										///< the frame it has held long enough
public:
	RA3TurretAIHoldTurretState( RA3TurretStateMachine* machine ) : RA3TurretState( machine , "AIHoldTurretState")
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
EMPTY_DTOR(RA3TurretAIHoldTurretState)

//-----------------------------------------------------------------------------------------------------------
/**
 * CustomSageEngine (rules 4, r26 D S-6) 7: TurretAIBusyState (enter / update 8805C0: it waits); its conditions take it on
 */
class RA3TurretAIBusyState : public RA3TurretState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3TurretAIBusyState, "RA3TurretAIBusyState")
public:
	RA3TurretAIBusyState( RA3TurretStateMachine* machine ) : RA3TurretState( machine, "TurretAIBusyState" ) { }
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override { return STATE_CONTINUE; }
protected:
	virtual void crc( Xfer *xfer ) override {};
	virtual void xfer( Xfer *xfer ) override {XferVersion cv = 1;	XferVersion v = cv; xfer->xferVersion( &v, cv );}
	virtual void loadPostProcess() override {};
};
EMPTY_DTOR(RA3TurretAIBusyState)

//-------------------------------------------------------------------------------------------------
class RA3TurretAIData : public TurretAIData
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3TurretAIData, "RA3TurretAIData")
public:
	virtual TurretAI *createTurret(Object *owner, WhichTurretType tur) const override;
	virtual BuildMultiIniFieldProc getFieldParseProc() const override { return buildFieldParse; }

	// CustomSageEngine (S3-2, Red Alert 3's RA3TurretAIData; IDA round 11 11.9, round 13 13.6)
	Real						m_ra3HaltJiggle = 0.0f;	///< ComeToHaltJiggle (+0x54; radians): how far it swings as a slow turn ends (getHaltJiggle)
	Real						m_ra3PitchHeight = 0.5f;	///< PitchHeight (+0x0C; 4AB6C0's default 50%): how much of its owner's height its pitch is reckoned from (831410)
	Real						m_ra3IdleTurnRate = 0.5f;	///< IdleTurnRateModifier: idle scan, recenter (0.5 as Zero Hour's)
	Real						m_ra3DeflectionCW = 0.0f;		///< MaxDeflectionClockwise (radians): when m_ra3Deflects
	Real						m_ra3DeflectionACW = 0.0f;	///< MaxDeflectionAntiClockwise
	Bool						m_ra3Deflects = FALSE;			///< its turn range is limited about its natural angle
	Bool						m_ra3RecenterOutOfRange = TRUE;	///< RecenterWhenOutOfTurnRange: a target out of range: back to the natural angle
	std::vector<AsciiString>	m_ra3InvalidIdleScanStatus;	///< InvalidIdleScanObjectStatus (Red Alert 3's statuses, RA3WeaponStatuses): no idle scan while one is on (the busy branch)
	std::vector<AsciiString>	m_ra3HardpointWeapons;	///< (rules 4, r26 D S-6) weapons of the original's hardpoint slots in an engine slot this turret controls: not its
	std::vector<AsciiString>	m_ra3TurretWeapons;	///< (rules 4, E245 12-13, TURRET_LATER_WEAPONS) the turret slot's weapons a later weapon set lays in an engine slot ControlledWeaponSlots does not name: that slot is the turret's while it holds one
	Real						m_ra3BlindFireDistance = 0.0f;	///< (rules 4, r26 D S-5) BlindFireDistance (RA3TurretAIData +80): the weapon's request within it, aimed or not
	/// CustomSageEngine (rules 4 in use, E254 12-14, the fourth cycle's no. 4 SLOT_TURRET_AIM: R51-29 = R51C-29-1..4, every WeaponSlotTurret's own RA3TurretAI,
	/// E1 + E2) RA3SlotTurret: the Red Alert 3 slot ID of the later turret slot this turret is (the importer's AltTurret / RA3Turret3); 0: not
	/// one. Made only while RA3TurretAI::ra3SlotTurretsOn (AIUpdateInterface's constructor)
	UnsignedInt					m_ra3SlotTurret = 0;
	/// (7AD330: +152) the slot ID of the turret it stands on (WeaponSlotHierarchicalTurret's ParentID); 0: on the hull
	UnsignedInt					m_ra3ParentTurret = 0;
	virtual Bool mayHoldNoWeapon() const override { return m_ra3ParentTurret != 0 || (Sage::sage2PathsOn() && m_ra3SlotTurret != 0); }
	/// (E254, TURRET_ARC_PICK: R51E-84, 80E250's +0x2A, E2) RA3CanPickTargetsOutOfTurretAngle: its look takes a target out of its arc (the data: none)
	Bool						m_ra3PickOutOfArc = FALSE;
	/// CustomSageEngine (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets"; the turret's own TurretAITargetChooserData, the importer's
	/// ra3TurretChooserLines) RA3AcquireDynamicOutOfRange: CanAcquireDynamicIfAssignedOutOfRange (+0x29: 7F2A10, R52TB-2 / R52A-44, E2);
	/// RA3TurretVisionMultiplier: max(1, its ObjectVisionRange Ranges) (the record's +32, 7FE210; 80E310's rule, R34-07, E1);
	/// RA3TurretIdleScanDelay: its IdleScanDelay in seconds (R52A-22; -1: no chooser's data, no look of its own);
	/// RA3ActiveWhenPerformingSpecialAbility (+0x28: 6FB7A0, R52A-23, E2). Read under rules 4 only
	Bool						m_ra3DynOutOfRange = FALSE;
	Real						m_ra3VisionMult = 1.0f;
	Real						m_ra3ScanDelay = -1.0f;
	Real						m_ra3ReacquireDelay = 60.0f;	///< (its TurretAITargetChooserData) ReacquireDelay
	Real						m_ra3StartupDelay = 0.0f;		///< StartupDelay
	Bool						m_ra3NoDynamic = FALSE;			///< CanPickDynamicTargets false
	Bool						m_ra3TakesNotAuto = FALSE;		///< CanAutoAcquireNonAutoAcquirable
	Bool						m_ra3ActiveInAbility = FALSE;
	Bool						m_ra3CheckVisionRange = FALSE;
	AsciiString					m_ra3CompareList;
	struct RA3TurretVisionRule
	{
		Real mult = 1.0f;
		WeaponObjectFilter filter;
	};
	std::vector<RA3TurretVisionRule> m_ra3VisionRules;
	/// CustomSageEngine (Uprising RU1-13): WeaponSlot_Turret ForceRotateObjectToMaintainFiringArc (default TRUE; FALSE on Giga-Fortress sea corner turrets)
	Bool						m_ra3ForceRotateHull = TRUE;
	static void parseRA3Deflection(INI* ini, void *instance, void *store, const void* userData);
	static void parseRA3TurretVisionRule(INI* ini, void *instance, void *store, const void* userData);

	RA3TurretAIData();
	static void buildFieldParse(MultiIniFieldParse& p);

};
EMPTY_DTOR(RA3TurretAIData)


//-----------------------------------------------------------------------------------------------------
/**
 * Turret behavior implementation.
 */
class RA3TurretAI : public TurretAI
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3TurretAI, "RA3TurretAI" )

public:
	RA3TurretAI(Object* owner, const RA3TurretAIData* data, WhichTurretType tur);
	// virtual destructor prototype provided by memory pool declaration

	/// a SAGE 2 AI's turret as its own class (its data are always a RA3TurretAIData: RA3AIUpdateModuleData::newTurretData)
	static RA3TurretAI *of(TurretAI *t) { return static_cast<RA3TurretAI *>(t); }
	static const RA3TurretAI *of(const TurretAI *t) { return static_cast<const RA3TurretAI *>(t); }

	Real getIdleTurnRateModifier() const { return m_data->m_ra3IdleTurnRate; }	///< (S3-2) 0.5 but Red Alert 3's IdleTurnRateModifier
	Bool isRA3IdleScanBlocked() const;	///< (S3-2) it has an InvalidIdleScanObjectStatus (the original's busy branch)
	Bool isRA3Busy() const;				///< (rules 4, r26 D S-6: 7FF2F0) busy: CSE_RA3_TURRET_BUSY_OLD unset and isRA3IdleScanBlocked
	/// (835540) it is in 3 (or 10) at this target, an object or (nullptr) a point: its slot may ask for a shot
	Bool ra3FiresAt(const Object *target, const Coord3D *at = nullptr) const;
	Bool isRA3InArc(Real bodyAngle) const;	///< (rules 4, E235 12-12, TURRET_ARC_AIM: 7F2940) an aim at bodyAngle (from the body's facing) in its turn range
	Bool ra3BusyMayAim();				///< (833580) busy and waiting (7): whether it gets ready to aim
	Bool ra3HasTurretTargetObject();	///< (r26 D S-6: 833580) a live target object and the current weapon on this turret
	Real getRA3BlindFireDistance() const { return m_data->m_ra3BlindFireDistance; }	///< (r26 D S-5) 0: none

	virtual Bool isOwnersCurWeaponOnTurret() const override;
	virtual Bool isWeaponSlotOnTurret(WeaponSlotType wslot) const override;
	virtual Bool isAttackingObject() const override { return m_target == TARGET_OBJECT; }	///< (its target's kind, +0x78: 1 an object, 2 a point: 831330, E1)
	Bool isForceAttacking() const { return m_isForceAttacking; }
	/// CustomSageEngine (rules 4, E254 12-14, the fourth cycle's no. 4 SLOT_TURRET_AIM) a Red Alert 3 game of rules 4 and CSE_RA3_SLOT_TURRET_AIM_OLD not 1:
	/// the slot turrets are made (RA3TurretAIData::m_ra3SlotTurret), fed, asked
	static Bool ra3SlotTurretsOn();
	/// SLOT_BY_SLOT (7AD3C0, 7AD200; E1): its update, and what it asks of its slot (a blind shot, a shot) kept till ra3AskNow, after the slot's weapons'
	/// steps. TRUE of the first: its fire state only asks
	static Bool ra3OnlyAsks( const Object *owner );
	UpdateSleepTime ra3UpdateAskLater();
	void ra3AskNow();
	Bool ra3KeepsAsk( Bool blind, const Object *victim, const Coord3D *pos );		///< TRUE: kept, not now
	Bool isRA3SlotTurret() const { return m_data->m_ra3SlotTurret != 0; }
	/// (6FB720 with its slot, +148) the weapon its slot has in use, for that target; with CSE_RA3_TURRET_ANY_WEAPON_OLD=1 the unit's current one or,
	/// where that is not on this turret, none
	const RA3Weapon *ra3OwnWeapon(const Object *victim) const;
	static Bool ra3AnyWeaponOn();
	Bool ra3HoldsSlot(WeaponSlotType wslot) const;		///< a weapon there, on this turret and no hardpoint's
	Bool ra3SpeaksForSlot() const;		///< (6DBFF0) whether its weapon fires is its answer alone, not the body's
	Bool ra3OnTurret() const { return m_data->m_ra3ParentTurret != 0; }
	Bool ra3HasNoWeapon() const { return m_data->m_turretWeaponSlots == 0; }
	/// (+152's +100) how far the turret it stands on is turned; its own angle is from there
	Real ra3ParentAngle() const;
	static Bool ra3HierarchicalOn();	///< CSE_RA3_HIER_TURRET_OLD is not 1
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
	UnsignedInt m_ra3SlotAimFrame = 0;				///< (E254) the frame it was last aimed (RA3TurretAI version 3)
	ObjectID m_ra3SlotAimTarget = INVALID_ID;		///< (E254) at what (RA3TurretAI version 3)
	Bool m_ra3SlotFires = FALSE;					///< a slot turret: its AIM has come to the original's 3 (not saved: loaded as it was aimed last)
	/// (717480, 6F8A20, 835720; E1) a target taken away is only its record's: AIM and FIRE go on their own way at its next update, FIRE by AIM
	Bool ra3LetsGoItself() const;
	StateReturnType ra3SlotLetsGo();	///< (833AA0, 833900) without a target: 3 goes to 2, and 2 fails
	/// CustomSageEngine (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets") its switches: CSE_RA3_SLOT_TURRET_DROP_OLD (835610: the
	/// assigned target given up out of 7FE210's reach), CSE_RA3_SLOT_TURRET_SCAN_OLD (its own look on its own timer),
	/// CSE_RA3_TURRET_SHORT_WAY_OLD (80DE60: the turn the short way round); each =1, or not rules 4: as before
	static Bool ra3DropOn();
	static Bool ra3ScanOn();
	static Bool ra3ShortWayOn();
	static Bool ra3AbilityActiveOn();
	Bool ra3AllowsFireInAbility() const;
	Bool isRA3ActiveInAbility() const { return m_data->m_ra3ActiveInAbility; }
	/// (E267, DROP) 7FE210: victim inside the owner's vision x m_ra3VisionMult beyond both bounding circles (719040, 2D) and inside its arc
	Bool ra3AssignedInReach(const Object *victim) const;
	Bool ra3GivenInReach(const Object *victim);	///< 7FE210
	/// (E267) updateTurretAI's step before its machine: the assigned target given up / taken back (DROP), its own look (SCAN); the frame
	/// it must run again at the latest (0: none asked)
	UnsignedInt ra3TargetStep(UnsignedInt now);
	/// (+144) its own target chooser; none without a TurretAITargetChooserData (8261F0) or with CSE_RA3_CHOOSER_OLD=1
	RA3TargetRecord *ra3TargetRecord() const;
	/// (838150, E1) 837E90 for the turret, then what it has is the turret's target; the frame to come again
	UnsignedInt ra3TargetRecordStep(RA3TargetRecord &chooser, UnsignedInt now);
	mutable std::shared_ptr<RA3TargetRecord> m_ra3TargetRecord;
	Bool m_ra3PlaceOfRecord = FALSE;	///< the place it aims at is its record's (not saved: known again at the next step)
	/// (E267) it holds an object target now (alive); the one it found itself (else nullptr); its assigned target is given up now
	Bool ra3HoldsTarget() const;
	Object *ra3OwnTarget() const;
	Bool ra3AssignedDropped() const { return m_ra3Dropped; }
	/// (E267) the engine slot is this turret's: a slot turret's by its Red Alert 3 slot ID, another's by isWeaponSlotOnTurret
	Bool ra3OwnsSlot(WeaponSlotType wslot) const;
	ObjectID m_ra3Assigned = INVALID_ID;			///< (E267) the target its AI gave it last (RA3TurretAI version 4)
	Bool m_ra3AssignedForce = FALSE;				///< (E267) and its force flag (version 4)
	Bool m_ra3Dropped = FALSE;						///< (E267) that target is out of 7FE210's reach: given up (+0xA0 "use its own") (version 4)
	Bool m_ra3OwnHeld = FALSE;						///< (E267) the target it holds is its own look's (version 4)
	UnsignedInt m_ra3ScanNext = 0;					///< (E267) its own look's next frame; 0: not begun (version 4)
	UnsignedInt m_ra3ScanFrozenSince = ~0u;			///< (Route 1 R1-2: 0x837E90 timer freeze while 0x7FE520 barred; not saved, not in CRC)
	Bool m_ra3OwnSet = FALSE;						///< (E267) setTurretTargetObject called by the turret itself (not saved)
	virtual Bool firesOnEntry() override;		///< (S3-2) see NotifyWeaponFiredInterface
	virtual void notePermitted() override;
	UnsignedInt m_ra3PermitFrame = 0;				///< (S3-2) the last frame its aim's check passed
	Bool m_ra3FireOnEntry = FALSE;					///< (S3-2) passed the frame before too: its Fire state fires as entered
	Bool m_ra3AimPending = FALSE;					///< (r25 D (a) change 2) an object target to aim at, at the next update (not saved)
	Bool m_ra3AskLater = FALSE, m_ra3Asks = FALSE, m_ra3AsksBlind = FALSE;		///< SLOT_BY_SLOT: within one update of its weapon set (not saved)
	ObjectID m_ra3BlindVictim = INVALID_ID;
	Coord3D m_ra3BlindPlace = { 0.0f, 0.0f, 0.0f };
	Bool m_ra3BusyAimed = FALSE;					///< (r26 D S-6) 9 passed for this target: 10 does not look again (not saved; CSE_RA3_TURRET_BUSY10_OLD=1 only since r27 D S-6b)

	// this will cause the turret to continuously track the given victim.
	// passing null will allow the turret to revert back to "normal" position.
	virtual void setTurretTargetObject(Object* o, Bool forceAttacking) override;
	virtual void setTurretTargetPosition(const Coord3D* pos) override;
	virtual void recenterTurret() override;
	virtual Bool isTurretInNaturalPosition() const override;

	virtual void setTurretEnabled( Bool enabled ) override;

	/**
		return true iff the turret is trying to aim at the victim, BUT not yet pointing in
		the right dir.
	*/
	virtual Bool isTryingToAimAtTarget(const Object* victim) const override;

	virtual UpdateSleepTime updateTurretAI() override;
	virtual Bool isSavedWithAI() const override { return !isRA3SlotTurret(); }			///< implement this module's behavior

	virtual void notifyFired() override;
	virtual void notifyNewVictimChosen(Object* victim) override;
	/// none: the original's FIRE (833AA0) takes no other target near its last one's place, its target is its target record's (831330, E1)
	virtual const Coord3D* getOriginalVictimPos() const override { return nullptr; }
	virtual Bool isWeaponSlotOkToFire(WeaponSlotType wslot) const override;

	// these are only for use by the state machines... don't call them otherwise, please
	Bool friend_turnTowardsAngle(Real desiredAngle, Real rateModifier, Real relThresh);
	/// (6DBF20: its +0x84) added to the angle it is drawn at, to nothing else: not saved, not in the logic's check
	Real getHaltJiggle() const { return m_ra3Jiggle; }
	Bool friend_turnTowardsPitch(Real pitch, Real rateModifier);
	/// the pitch to aim at that place (831410, E1): asin(dz / the distance) from PitchHeight of its owner's height, at least its MinimumPitch
	Real ra3AimPitch(const Coord3D &at) const;
	Bool turnFromNatural( Real angle, Real rateModifier );	///< to that angle from its natural one, and level: both there
	void noteSlotAim( Bool aimed, const Object *target, Bool atPlace );	///< what it is aimed at now (ra3SlotAimedAt, ra3SlotAimedAtPos)
	Bool friend_isAnyWeaponInRangeOf(const Object* o) const;		///< (RA3TurretAIOld.inl) without the states of ra3AimsByRecord alone
	/// TURRET_STATES (833900, 833AA0, 833580, 7F27A0; E1): its states ask no more than the original's: its record's target or place, the reach of its slot's
	/// weapon if there is one. FALSE: as before, and always without a target record of its own
	Bool ra3AimsByRecord() const;
	void ra3SlotRetargets();		///< TURRET_RETARGET (6DC060): its slot has just got another object for a target
	Bool ra3HasNoRecord() const;	///< (838150, 717480; E1) one without a TurretAITargetChooserData never has a target, whoever attacks (the Allied MCV's)
	virtual TurretTargetType friend_getTurretTarget( Object*& obj, Coord3D& pos, Bool clearDeadTargets = TRUE ) const override;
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
	Bool turnTo( Real asked, Real rateModifier, Real nearEnough );		///< 80DE60: to that angle from the hull; TRUE: there
	Bool turnAngle(Real desiredAngle, Real rateModifier, Real relThresh);	///< (RA3TurretAIOld.inl)
	UnsignedInt ra3TargetStepOld( UnsignedInt now );						///< (RA3TurretAIOld.inl)
	Bool ra3MayBeginToAim();	///< (833580) its weapon can do something to its target
	Bool ra3SlotKeeps( const Object *target ) const;	///< a slot turret's target still stands (not asked with ra3AimsByRecord)
	Bool turnOwnAngle(Real desiredAngle, Real rateModifier, Real relThresh);	///< friend_turnTowardsAngle, from its parent's
	Real m_ra3Jiggle = 0.0f;
	Bool isRecentering() const;
	UpdateSleepTime runMachine( UnsignedInt now );
	Bool takePendingAim();
	void startRotOrPitchSound();					///< start turret rotation sound
	void stopRotOrPitchSound();						///< stop turret rotation sound

	const RA3TurretAIData*				m_data;	///< TurretAI's, as its own class
	// (the original's TurretAI has them too: 8353F0, 838150, E1)
	StateMachine*							m_turretStateMachine;							///< the state machine (+0x60)
	AudioEventRTS							m_turretRotOrPitchSound;		///< Sound of turret rotation (+0x6C its handle)
	UnsignedInt								m_enableSweepUntil;							///< (+0x70)
	Team*											m_victimInitialTeam; // The team of the victim at the BEGINNING of the attack. If it changes, we may need to stop the attack.
	UnsignedInt								m_continuousFireExpirationFrame;	///< (+0x7C)
	UnsignedInt								m_sleepUntil;										///< (+0x80)

	Bool										m_playRotSound : 1;			///< (+0x88)
	Bool										m_playPitchSound : 1;		///< (+0x89)
	Bool										m_positiveSweep : 1;		///< (+0x8A)
	Bool										m_didFire : 1;					///< (+0x8B)
	Bool										m_firesWhileTurning : 1;	///< (+0x8D)
	Bool										m_isForceAttacking : 1;
	mutable Bool						m_targetWasSetByIdleMood : 1;	///< (+0x8E)
};
