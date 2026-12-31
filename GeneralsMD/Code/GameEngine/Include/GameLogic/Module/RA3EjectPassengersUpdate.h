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
// RA3EjectPassengersUpdate.h -- CustomSageEngine (Red Alert 3, R5.9): Red Alert 3's EjectPassengersSpecialAbilityUpdate. Its
// special power throws the passengers out one after another (TimePerPassenger): the Bullfrog's man-cannon at a place
// (it first goes within StartAbilityRange of it; they fly there at Speed), the Century bomber's paratroopers below it
// (they come down from Height). While they are in the air they are out of play (hidden, held, not to be targeted);
// they land on their feet. The power reloads from the first one. Our simplification: no flight path, they are where
// they land when they land.
//
//   Behavior = RA3EjectPassengersUpdate ModuleTag_RA3Eject
//     SpecialPowerTemplate = RA3_SpecialPower_EjectPassengers
//     StartAbilityRange = 1000
//     TimePerPassenger = 500
//     Speed = 20                   ; units per Red Alert 3 logic frame (15 a second)
//     Height = 200
//     EjectionFX = FX_SovietManCannon
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"

#include <vector>

class SageFXList;
class RA3SpecialPowerTemplate;

//-------------------------------------------------------------------------------------------------
class RA3EjectPassengersUpdateModuleData : public RA3SpecialAbilityUpdateModuleData
{
public:
	/// 0: anywhere
	void setRange( Real range ) { m_oldRange = range; m_startAbilityRange = range > 0.0f ? range : 10000000.0f; }

	Real m_oldRange = 0.0f;
	UnsignedInt m_timePerPassenger = 30;
	Real m_speed = 10.0f;               ///< per Red Alert 3 frame
	Real m_height = 100.0f;
	Real m_apexHeight = 0.0f;           ///< (the man-cannon) how much higher it goes on its way up
	Real m_radius = 0.0f;               ///< CustomSageEngine (0x7D3E80 md+248 Radius)
	const SageFXList *m_ejectionFX = nullptr;
	AsciiString m_ejectionBoneName;     ///< CustomSageEngine (RAU +276 EjectionBoneName)
	Coord3D m_ejectionBoneOffset = { 0.0f, 0.0f, 0.0f }; ///< CustomSageEngine (RAU +284 EjectionBoneOffset)
	Bool m_runOffMapWhenDone = FALSE;   ///< CustomSageEngine (RAU +288 RunOffMapWhenDone)
	Bool m_ignoreTargetLocation = FALSE; ///< CustomSageEngine (RAU +289 IgnoreTargetLocation)

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3EjectPassengersUpdate : public RA3SpecialAbilityUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3EjectPassengersUpdate, "RA3EjectPassengersUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3EjectPassengersUpdate, RA3EjectPassengersUpdateModuleData )

public:
	RA3EjectPassengersUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	// RA3SpecialPowerUpdateInterface
	virtual Bool initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj,
		const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions ) override;
	virtual Bool isActive() const override { return ownMachine() ? RA3SpecialAbilityUpdate::isActive() : m_state != STATE_IDLE || !m_flying.empty(); }
	virtual Bool isPowerCurrentlyInUse() const override { return ownMachine() ? RA3SpecialAbilityUpdate::isPowerCurrentlyInUse() : m_state != STATE_IDLE; }
	virtual Bool isPrepared() override;

	virtual Bool ra3CanUseAt( const Coord3D *at, Real angle ) const override;

	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override
	{ return ownMachine() && m_flying.empty() ? RA3SpecialAbilityUpdate::getDisabledTypesToProcess() : DISABLEDMASK_ALL; }
	virtual void onDelete() override;

	static Bool hiddenFlight();   ///< (CSE_RA3_EJECT_HIDDEN=1: those in the air hidden, as before)
	static void updateOrphanedFlights(); ///< Continue mid-air trajectories if the launching transport died or was deleted
	static void clearOrphanedFlights();  ///< Clear any orphaned flights on GameLogic::reset
	/** FALL_TO_DEATH (7D2150, E1 + E2): one just killed in the air, LAUNCHED or PARACHUTING, with an AI and a physics of its own, is not dead yet:
		it is let go, falls on as fast as it moved (3 a frame at most either way, not up or down), flailing, and dies as it lands, killed by nobody.
		TRUE: it falls (its health is the caller's). CSE_RA3_FALL_TO_DEATH_OLD=1: it dies in the air */
	static Bool ra3FallToDeath( Object *obj );
	static Bool ra3Falls( const Object *obj );
	void callOffOnCommand();      ///< CustomSageEngine (0x773E10): cancel active/blocked eject sequence when unit receives a new command

protected:
	virtual Bool ownMachine() const override { return kindsOn(); }
	virtual Bool countsAsAbility() const override { return ownMachine(); }

private:
	// (what follows but the flights, the angle and the frame of the next one: the old way's)
	enum State { STATE_IDLE, STATE_APPROACH, STATE_FACE, STATE_EJECTING };
	struct Flying
	{
		ObjectID id;
		UnsignedInt landFrame;
		Coord3D landPos;
		// (2026-10-29) seen in the air: from where it set off (startFrame) up to Height over where it lands (fallFrame),
		// then down under its parachute
		Coord3D fromPos;
		UnsignedInt startFrame = 0;
		UnsignedInt fallFrame = 0;
		Real topZ = 0.0f;
	};
	static void moveFlyingWithApex(Object *passenger, const Flying &f, Real apexHeight, UnsignedInt now);
	static void landPassenger(Object *passenger, const Coord3D &pos, ObjectID launcherId);
	/// one that flies by its own physics: no frames of its flight are known (both 0)
	static Bool isThrown(const Flying &f) { return f.landFrame == 0 && f.fallFrame == 0; }
	void throwOut(Object *passenger, const Coord3D &surface, const Coord3D *from);
	static Bool stepThrown(const Flying &f, ObjectID launcherId);
	void handOffOrphanedFlights();
	void moveFlying(Object *passenger, const Flying &f, UnsignedInt now) const;

	void stepFlights();
	void leaveMap();
	UpdateSleepTime stepOld();
	Bool startOld( const RA3SpecialPowerTemplate *power, const Object *target, const Coord3D *at );
	Bool ejectOne();
	void land(Object *passenger, const Coord3D &pos);

	Bool m_ranOff = FALSE;				///< (+196) told to leave the map
	Int m_state;
	Bool m_targeted;
	Coord3D m_placeOld;
	UnsignedInt m_nextEject;
	UnsignedInt m_ejected;        ///< this time
	Bool m_moving;
	Real m_ejectAngle = 0.0f;     ///< CustomSageEngine (0x753320 / 0x7D3E80 +188)
	Real m_stepAngle = 0.0f;      ///< CustomSageEngine (0x753320 / 0x7D3E80 +192 = 2*pi / initialContainCount)
	Bool m_cooldownTriggered = FALSE; ///< CustomSageEngine (0x7D3E80 markChannelC4)
	UnsignedInt m_walkFrom = 0;	///< (rules 4, SM-17) when its walk into range was given (not saved: Red Alert 3 has no saves yet)
	UnsignedInt m_faceUntil = 0;	///< CustomSageEngine (RA3 1.12 parity S3: 0x008107C0 state 87 SA_AIFaceTargetState before trigger)
	std::vector<Flying> m_flying;
};
