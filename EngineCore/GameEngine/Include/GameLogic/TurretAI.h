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
//
// What every engine's turret is to AIUpdateInterface: TurretAI (the turret) and TurretAIData (its data), no behavior in either.
// Zero Hour's are ZHTurretAI (ZHTurretAI.h); SAGE 2's are RA3TurretAI (RA3TurretAI.h).

#pragma once

#include "Common/SageEngineEnums.h"
#include "Common/StateMachine.h"
#include "Common/GameMemory.h"

/**
 * The turret state IDs, of both engines (a saved game has them).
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
	SAGE_TURRETAI_STATES(SAGE_TURRETAI_ENTRY)			// the later engine's (Common/SageEngineEnums.h)

	NUM_TURRETAI_STATES
};

// FORWARD DECLARATIONS ///////////////////////////////////////////////////////////////////////////
class TurretAI;

//-------------------------------------------------------------------------------------------------
/// a turret's data: what both engines have. Each engine's own class sets its defaults
class TurretAIData : public MemoryPoolObject
{
	MEMORY_POOL_GLUE_ABC(TurretAIData)
public:
	Real						m_turnRate = 0.0f;
	Real						m_pitchRate = 0.0f;
	Real						m_naturalTurretAngle = 0.0f;
	Real						m_naturalTurretPitch = 0.0f;
	Real						m_firePitch = 0.0f;						///< if nonzero, I am on target at this fixed pitch, not when pointing at target
	Real						m_minPitch = 0.0f;							///< dependent on allowspitch. defaults to 0 (horizontal). The lowest pitch allowed (negative to allow pointing down of a high turret)
	Real						m_groundUnitPitch = 0.0f;			///< dependent on allowspitch. defaults to 0 (horizontal). The lowest pitch allowed when firing at ground units to give the weapon an arc.  jba
	UnsignedInt			m_turretWeaponSlots = 0;		///< which WeaponSlots are controlled by this turret
#ifdef INTER_TURRET_DELAY
	UnsignedInt			m_interTurretDelay = 0;			///< special-case for multiturret battleships
#endif
	Real						m_minIdleScanAngle = 0.0f;			///< max angle the turret can turn while idling
	Real						m_maxIdleScanAngle = 0.0f;			///< max angle the turret can turn while idling
	UnsignedInt			m_minIdleScanInterval = 0;	///< min interval between idle scans
	UnsignedInt			m_maxIdleScanInterval = 0;	///< max interval between idle scans
	UnsignedInt			m_recenterTime = 0;					///< time to wait before recentering turret
	Bool						m_initiallyDisabled = FALSE;		///< manually controlled and disabled.
	Bool						m_firesWhileTurning = FALSE;    ///< so the firing state does not instantly expire the turning state
	Bool						m_isAllowsPitch = FALSE;				///< This type of turret can pitch up and down as well as spin

	virtual BuildMultiIniFieldProc getFieldParseProc() const = 0;

	/// an object's turret with these data; nullptr: it gets none
	virtual TurretAI *createTurret(Object *owner, WhichTurretType tur) const = 0;
	virtual Bool mayHoldNoWeapon() const { return FALSE; }		///< it may turn without a weapon (ControlledWeaponSlots none)
	/// new data for an AI module: a later engine's own class (setFactory; its function returns nullptr: not its game), else Zero Hour's
	static TurretAIData *create();
	typedef TurretAIData *(*Factory)();
	static void setFactory(Factory factory) { s_factory = factory; }

private:
	static Factory s_factory;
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
 * A turret, whichever engine's. Its state machine, its aim and what else it keeps are its own class's.
 */
class TurretAI : public MemoryPoolObject, public Snapshot, public NotifyWeaponFiredInterface
{
	MEMORY_POOL_GLUE_ABC( TurretAI )

public:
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
	Real getMinIdleScanAngle() const { return m_data->m_minIdleScanAngle;	}
	Real getMaxIdleScanAngle() const { return m_data->m_maxIdleScanAngle;	}
	UnsignedInt getMinIdleScanInterval() const { return m_data->m_minIdleScanInterval;	}
	UnsignedInt getMaxIdleScanInterval() const { return m_data->m_maxIdleScanInterval;	}
	UnsignedInt getRecenterTime() const { return m_data->m_recenterTime;	}
	Object* getOwner() { return m_owner; }
	const Object* getOwner() const { return m_owner; }
	WhichTurretType friend_getWhichTurret() const { return m_whichTurret; }
	Bool isTurretEnabled() const { return m_enabled; }

	virtual Bool isOwnersCurWeaponOnTurret() const = 0;
	virtual Bool isWeaponSlotOnTurret(WeaponSlotType wslot) const = 0;

	// this will cause the turret to continuously track the given victim.
	// passing null will allow the turret to revert back to "normal" position.
	virtual void setTurretTargetObject(Object* o, Bool forceAttacking) = 0;
	virtual void setTurretTargetPosition(const Coord3D* pos) = 0;
	virtual void recenterTurret() = 0;
	virtual Bool isTurretInNaturalPosition() const = 0;

	virtual void setTurretEnabled( Bool enabled ) = 0;

	/**
		return true iff the turret is trying to aim at the victim, BUT not yet pointing in
		the right dir.
	*/
	virtual Bool isTryingToAimAtTarget(const Object* victim) const = 0;

	virtual UpdateSleepTime updateTurretAI() = 0;			///< implement this module's behavior

	virtual TurretTargetType friend_getTurretTarget( Object*& obj, Coord3D& pos, Bool clearDeadTargets = TRUE ) const = 0;

	/// whether AIUpdateInterface saves it (a later engine's AI saves some itself)
	virtual Bool isSavedWithAI() const = 0;

protected:
	/// at its natural angle, no target; no weapon slot in its data: INI_INVALID_DATA
	TurretAI(Object* owner, const TurretAIData* data, WhichTurretType tur);

	const TurretAIData*				m_data;
	const WhichTurretType			m_whichTurret;
	Object*										m_owner;
	Real											m_angle;										///< angle of the turret
	Real											m_pitch;										///< pitch angle, if this supports it
	mutable TurretTargetType	m_target;
	Bool											m_enabled;
};
EMPTY_DTOR(TurretAI)
