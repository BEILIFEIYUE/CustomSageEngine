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

// ZHTurretAI.h
// Author: Steven Johnson, April 2002
// Zero Hour's turret (TurretAI.h is the interface)

#pragma once

#include "Common/AudioEventRTS.h"
#include "GameLogic/TurretAI.h"

const Real DEFAULT_TURN_RATE = 0.01f;
const Real DEFAULT_PITCH_RATE = 0.01f;

// FORWARD DECLARATIONS ///////////////////////////////////////////////////////////////////////////
class Weapon;
class ZHTurretAI;

//-----------------------------------------------------------------------------------------------------------
/**
 * The AI state machine.  This is used by AIUpdate to implement all of the
 * commands in the AICommandInterface.
 */
class ZHTurretStateMachine : public StateMachine
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( ZHTurretStateMachine, "TurretStateMachine" );

public:
	/**
	 * The implementation of this constructor defines the states
	 * used by this machine.
	 */
	ZHTurretStateMachine( ZHTurretAI* tai, Object* owner, AsciiString name );

	ZHTurretAI* getTurretAI() const { return m_turretAI; }

	virtual void clear() override;
	virtual StateReturnType resetToDefaultState() override;
	virtual StateReturnType setState( StateID newStateID ) override;

private:
	ZHTurretAI* m_turretAI;

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
};

//-----------------------------------------------------------------------------------------------------------
class ZHTurretState : public State
{
	MEMORY_POOL_GLUE_ABC(ZHTurretState)
protected:
	ZHTurretState( ZHTurretStateMachine* machine, AsciiString name ) : State( machine, name) { }
	ZHTurretAI* getTurretAI() { return ((ZHTurretStateMachine*)getMachine())->getTurretAI(); }
};
EMPTY_DTOR(ZHTurretState)

//-----------------------------------------------------------------------------------------------------------
class ZHTurretAIIdleState : public ZHTurretState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(ZHTurretAIIdleState, "TurretAIIdleState")
public:
	ZHTurretAIIdleState( ZHTurretStateMachine* machine ) : ZHTurretState( machine, "TurretAIIdleState"), m_nextIdleScan(0) { }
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
EMPTY_DTOR(ZHTurretAIIdleState)

//-----------------------------------------------------------------------------------------------------------
class ZHTurretAIIdleScanState : public ZHTurretState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(ZHTurretAIIdleScanState, "TurretAIIdleScanState")
public:
	ZHTurretAIIdleScanState( ZHTurretStateMachine* machine ) : ZHTurretState( machine, "TurretAIIdleScanState"), m_desiredAngle(0) { }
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
EMPTY_DTOR(ZHTurretAIIdleScanState)

//-----------------------------------------------------------------------------------------------------------
/**
 * Aim a turret at GoalObject
 */
class ZHTurretAIAimTurretState : public ZHTurretState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(ZHTurretAIAimTurretState, "TurretAIAimTurretState")
private:
#ifdef INTER_TURRET_DELAY
	UnsignedInt m_extraDelay;
#endif
public:
	ZHTurretAIAimTurretState( ZHTurretStateMachine* machine ) : ZHTurretState( machine, "TurretAIAimTurretState" )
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
EMPTY_DTOR(ZHTurretAIAimTurretState)

//-----------------------------------------------------------------------------------------------------------
/**
 * Rotate a turret back to its default position
 */
class ZHTurretAIRecenterTurretState : public ZHTurretState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(ZHTurretAIRecenterTurretState, "TurretAIRecenterTurretState")
public:
	ZHTurretAIRecenterTurretState( ZHTurretStateMachine* machine ) : ZHTurretState( machine, "TurretAIRecenterTurretState" ) { }
	virtual StateReturnType onEnter() override;
	virtual void onExit( StateExitType status ) override;
	virtual StateReturnType update() override;
protected:
	// snapshot interface	STUBBED - no member vars to save. jba.
	virtual void crc( Xfer *xfer ) override {};
	virtual void xfer( Xfer *xfer ) override {XferVersion cv = 1;	XferVersion v = cv; xfer->xferVersion( &v, cv );}
	virtual void loadPostProcess() override {};
};
EMPTY_DTOR(ZHTurretAIRecenterTurretState)

//-----------------------------------------------------------------------------------------------------------
/**
 * Hold turret position for a bit before recenter
 */
class ZHTurretAIHoldTurretState : public ZHTurretState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(ZHTurretAIHoldTurretState, "TurretAIHoldTurretState")
private:
	UnsignedInt m_timestamp;										///< frame this state was last entered
public:
	ZHTurretAIHoldTurretState( ZHTurretStateMachine* machine ) : ZHTurretState( machine , "AIHoldTurretState")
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
EMPTY_DTOR(ZHTurretAIHoldTurretState)

//-------------------------------------------------------------------------------------------------
class ZHTurretAIData : public TurretAIData
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(ZHTurretAIData, "TurretAIData")
public:
	Real						m_turretFireAngleSweep[WEAPONSLOT_COUNT];	///< if nonzero, sweep within +/- this angle range while firing
	Real						m_turretSweepSpeedModifier[WEAPONSLOT_COUNT];	///< While sweeping, change your speed by this

	ZHTurretAIData();
	static void buildFieldParse(MultiIniFieldParse& p);
	virtual BuildMultiIniFieldProc getFieldParseProc() const override { return buildFieldParse; }
	virtual TurretAI *createTurret(Object *owner, WhichTurretType tur) const override;

	static void parseTurretSweep(INI* ini, void *instance, void *store, const void* userData);
	static void parseTurretSweepSpeed(INI* ini, void *instance, void *store, const void* userData);
};
EMPTY_DTOR(ZHTurretAIData)

//-----------------------------------------------------------------------------------------------------
/**
 * Turret behavior implementation.
 */
class ZHTurretAI : public TurretAI
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( ZHTurretAI, "TurretAI" )

public:
	ZHTurretAI(Object* owner, const ZHTurretAIData* data, WhichTurretType tur);
	// virtual destructor prototype provided by memory pool declaration

	Real getTurretFireAngleSweepForWeaponSlot( WeaponSlotType slot ) const;
	Real getTurretSweepSpeedModifierForWeaponSlot( WeaponSlotType slot ) const;

	virtual Bool isOwnersCurWeaponOnTurret() const override;
	virtual Bool isWeaponSlotOnTurret(WeaponSlotType wslot) const override;
	virtual Bool isAttackingObject() const override { return m_target == TARGET_OBJECT; }
	Bool isForceAttacking() const { return m_isForceAttacking; }

	virtual void setTurretTargetObject(Object* o, Bool forceAttacking) override;
	virtual void setTurretTargetPosition(const Coord3D* pos) override;
	virtual void recenterTurret() override;
	virtual Bool isTurretInNaturalPosition() const override;

	virtual void setTurretEnabled( Bool enabled ) override;

	virtual Bool isTryingToAimAtTarget(const Object* victim) const override;

	virtual UpdateSleepTime updateTurretAI() override;			///< implement this module's behavior

	virtual void notifyFired() override;
	virtual void notifyNewVictimChosen(Object* victim) override;
	virtual const Coord3D* getOriginalVictimPos() const override { return nullptr; }	// yes, we return nullptr here
	virtual Bool isWeaponSlotOkToFire(WeaponSlotType wslot) const override;

	virtual Bool isSavedWithAI() const override { return TRUE; }

	// these are only for use by the state machines... don't call them otherwise, please
	Bool friend_turnTowardsAngle(Real desiredAngle, Real rateModifier, Real relThresh);
	Bool friend_turnTowardsPitch(Real pitch, Real rateModifier);
	Bool friend_getPositiveSweep() const { return m_positiveSweep; }
	void friend_setPositiveSweep(Bool b) { m_positiveSweep = b; }
	Bool friend_isSweepEnabled() const;
#ifdef INTER_TURRET_DELAY
	UnsignedInt friend_getInterTurretDelay();
#endif
	Bool friend_isAnyWeaponInRangeOf(const Object* o) const;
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

	void startRotOrPitchSound();					///< start turret rotation sound
	void stopRotOrPitchSound();						///< stop turret rotation sound
	void removeSelfAsTargeter();

#ifdef INTER_TURRET_DELAY
	void getOtherTurretWeaponInfo(Int& numSelf, Int& numSelfReloading, Int& numSelfReady, Int& numOther, Int& numOtherReloading, Int& numOtherReady) const;
#endif

	const ZHTurretAIData*			m_data;		///< TurretAI's, as its own class
	StateMachine*							m_turretStateMachine;							///< the state machine
	AudioEventRTS							m_turretRotOrPitchSound;		///< Sound of turret rotation
	UnsignedInt								m_enableSweepUntil;
	Team*											m_victimInitialTeam; // The team of the victim at the BEGINNING of the attack. If it changes, we may need to stop the attack.
	UnsignedInt								m_continuousFireExpirationFrame;
	UnsignedInt								m_sleepUntil;

	Bool										m_playRotSound : 1;
	Bool										m_playPitchSound : 1;
	Bool										m_positiveSweep : 1;
	Bool										m_didFire : 1;
	Bool										m_firesWhileTurning : 1;
	Bool										m_isForceAttacking : 1;
	mutable Bool						m_targetWasSetByIdleMood : 1;

};
