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
// RA3EjectPassengersUpdate.h -- OpenCNC (Red Alert 3, R5.9): Red Alert 3's EjectPassengersSpecialAbilityUpdate. Its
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

#include "GameLogic/Module/SpecialPowerUpdateModule.h"

#include <vector>

class FXList;
class SpecialPowerTemplate;

//-------------------------------------------------------------------------------------------------
class RA3EjectPassengersUpdateModuleData : public UpdateModuleData
{
public:
	const SpecialPowerTemplate *m_specialPowerTemplate = nullptr;
	Real m_startAbilityRange = 0.0f;    ///< 0: anywhere
	UnsignedInt m_timePerPassenger = 30;
	Real m_speed = 10.0f;               ///< per Red Alert 3 frame
	Real m_height = 100.0f;
	Real m_apexHeight = 0.0f;           ///< (the man-cannon) how much higher it goes on its way up
	Real m_radius = 0.0f;               ///< OpenCNC (0x7D3E80 md+248 Radius)
	const FXList *m_ejectionFX = nullptr;
	AsciiString m_ejectionBoneName;     ///< OpenCNC (RAU +276 EjectionBoneName)
	Coord3D m_ejectionBoneOffset = { 0.0f, 0.0f, 0.0f }; ///< OpenCNC (RAU +284 EjectionBoneOffset)
	Bool m_runOffMapWhenDone = FALSE;   ///< OpenCNC (RAU +288 RunOffMapWhenDone)
	Bool m_ignoreTargetLocation = FALSE; ///< OpenCNC (RAU +289 IgnoreTargetLocation)

	UnsignedInt m_abilityOptions[2] = { 0, 0 };	///< (the BUSY package, B4) Options' bits (AbilityOptions; for M-13)
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3EjectPassengersUpdate : public SpecialPowerUpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3EjectPassengersUpdate, "RA3EjectPassengersUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3EjectPassengersUpdate, RA3EjectPassengersUpdateModuleData )

public:
	RA3EjectPassengersUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual SpecialPowerUpdateInterface *getSpecialPowerUpdateInterface() override { return this; }

	// SpecialPowerUpdateInterface
	virtual Bool initiateIntentToDoSpecialPower( const SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj,
		const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions ) override;
	virtual Bool isSpecialAbility() const override { return TRUE; }
	virtual Bool isSpecialPower() const override { return TRUE; }
	virtual Bool isActive() const override { return m_state != STATE_IDLE || !m_flying.empty(); }
	virtual CommandOption getCommandOption() const override { return (CommandOption)0; }
	virtual Bool doesSpecialPowerHaveOverridableDestinationActive() const override { return FALSE; }
	virtual Bool doesSpecialPowerHaveOverridableDestination() const override { return FALSE; }
	virtual void setSpecialPowerOverridableDestination( const Coord3D * ) override {}
	virtual Bool isPowerCurrentlyInUse( const CommandButton * = nullptr ) const override { return m_state != STATE_IDLE; }
	virtual Bool ra3IsForPower( const SpecialPowerTemplate *sp ) const override { return sp != nullptr && getRA3EjectPassengersUpdateModuleData()->m_specialPowerTemplate == sp; }

	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual void onDelete() override;

	static Bool hiddenFlight();   ///< (GGC_RA3_EJECT_HIDDEN=1: those in the air hidden, as before)
	static void updateOrphanedFlights(); ///< Continue mid-air trajectories if the launching transport died or was deleted
	static void clearOrphanedFlights();  ///< Clear any orphaned flights on GameLogic::reset
	void callOffOnCommand();      ///< OpenCNC (0x773E10): cancel active/blocked eject sequence when unit receives a new command

private:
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
	void handOffOrphanedFlights();
	void moveFlying(Object *passenger, const Flying &f, UnsignedInt now) const;

	Bool ejectOne();
	void land(Object *passenger, const Coord3D &pos);

	Int m_state;
	Bool m_targeted;
	Coord3D m_targetPos;
	UnsignedInt m_nextEject;
	UnsignedInt m_ejected;        ///< this time
	Bool m_moving;
	Real m_ejectAngle = 0.0f;     ///< OpenCNC (0x753320 / 0x7D3E80 +188)
	Real m_stepAngle = 0.0f;      ///< OpenCNC (0x753320 / 0x7D3E80 +192 = 2*pi / initialContainCount)
	Bool m_cooldownTriggered = FALSE; ///< OpenCNC (0x7D3E80 markChannelC4)
	UnsignedInt m_walkFrom = 0;	///< (rules 4, SM-17) when its walk into range was given (not saved: Red Alert 3 has no saves yet)
	UnsignedInt m_faceUntil = 0;	///< OpenCNC (RA3 1.12 parity S3: 0x008107C0 state 87 SA_AIFaceTargetState before trigger)
	std::vector<Flying> m_flying;
};
