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
// RA3MovementSpecialPower.h -- Red Alert 3's MovementSpecialPower (1:1 unified
// module implementing both SpecialPowerModuleInterface and SpecialPowerUpdateModule,
// matching retail MovementSpecialPower 0x007C8380 / 0x007C8940 / 0x007B58F0).
// ---------------------------------------------------------------------------

#pragma once

class Waypoint;
#include "Common/ModelState.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"

#include <vector>

class RA3SpecialPowerTemplate;

//-------------------------------------------------------------------------------------------------
class RA3MovementSpecialPowerModuleData : public UpdateModuleData
{
public:
	RA3SpecialPowerModuleData m_spData;
	Bool m_targeted = FALSE;
	UnsignedInt m_duration = 0;         ///< frames
	UnsignedInt m_busyOnExit = 0;
	ModelConditionFlags m_conditions;
	std::vector<AsciiString> m_statuses;
	Int m_locomotorSet = -1;            ///< LocomotorSetType, -1 none
	Real m_ra3BounceHeight = 20.0f;
	Real m_ra3BounceDistance = 50.0f;
	Real m_ra3BounceSpeedScalar = 0.5f;

	RA3MovementSpecialPowerModuleData();

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3MovementSpecialPower : public UpdateModule,
                                public RA3SpecialPowerUpdateInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3MovementSpecialPower, "RA3MovementSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3MovementSpecialPower, RA3MovementSpecialPowerModuleData )

public:
	RA3MovementSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask(); }

	// Delegated to internal m_spHelper
	Bool isModuleForPower( const RA3SpecialPowerTemplate *specialPowerTemplate ) const { return m_spHelper->isModuleForPower(specialPowerTemplate); }
	Bool isReady() const { return m_spHelper->isReady(); }
	Real getPercentReady() const { return m_spHelper->getPercentReady(); }
	UnsignedInt getReadyFrame() const { return m_spHelper->getReadyFrame(); }
	AsciiString getPowerName() const { return m_spHelper->getPowerName(); }
	const RA3SpecialPowerTemplate *getSpecialPowerTemplate() const { return m_spHelper->getSpecialPowerTemplate(); }
	const RA3PlayerTech *getRequiredPlayerTech() const { return m_spHelper->getRequiredPlayerTech(); }
	void onSpecialPowerCreation() { m_spHelper->onSpecialPowerCreation(); }
	virtual void onObjectCreated() override { m_spHelper->onObjectCreated(); }
	void setReadyFrame( UnsignedInt frame ) { m_spHelper->setReadyFrame(frame); }
	void pauseCountdown( Bool pause ) { m_spHelper->pauseCountdown(pause); }
	void doSpecialPower( UnsignedInt commandOptions ) { m_spHelper->doSpecialPower(commandOptions); }
	void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) { m_spHelper->doSpecialPowerAtObject(obj, commandOptions); }
	void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) { m_spHelper->doSpecialPowerAtLocation(loc, angle, commandOptions); }
	void doSpecialPowerUsingWaypoints( const Waypoint *way, UnsignedInt commandOptions ) { m_spHelper->doSpecialPowerUsingWaypoints(way, commandOptions); }
	void markSpecialPowerTriggered( const Coord3D *location ) { m_spHelper->markSpecialPowerTriggered(location); }
	void startPowerRecharge() { m_spHelper->startPowerRecharge(); }
	const AudioEventRTS &getInitiateSound() const { return m_spHelper->getInitiateSound(); }
	Bool startsReady() const { return m_spHelper->startsReady(); }
	Bool isScriptOnly() const { return m_spHelper->isScriptOnly(); }
	const ThingTemplate *getReferenceThingTemplate() const { return m_spHelper->getReferenceThingTemplate(); }

	RA3SpecialPowerModule *getSpecialPowerHelper() { return m_spHelper; }
	const RA3SpecialPowerModule *getSpecialPowerHelper() const { return m_spHelper; }

	// RA3SpecialPowerUpdateInterface
	virtual Bool initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj,
		const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions ) override;
	virtual Bool isSpecialAbility() const override { return TRUE; }
	virtual Bool isSpecialPower() const override { return TRUE; }
	virtual Bool isActive() const override { return m_state != STATE_IDLE; }
	virtual Bool isPowerCurrentlyInUse() const override { return m_state != STATE_IDLE; }
	Bool ra3IsForPower( const RA3SpecialPowerTemplate *sp ) const { return sp != nullptr && getRA3MovementSpecialPowerModuleData()->m_spData.m_specialPowerTemplate == sp; }

	virtual UpdateSleepTime update() override;

	static void ra3OnContact(Object *obj, Object *other);
	static Bool ra3RamCollideFireOn();
	static Bool ra3RamMoveObjectOn();
	static Bool ra3RamBounceOn();
	static Bool ra3RamContactPairOn();
	static void ra3SweepRams();
	/// (7C8B60, by 6DD630 from 7AE860) obj is disabled by something new, whatever it is: a dash under way ends there and then
	static void ra3NoteDisabled(Object *obj);

private:
	enum State { STATE_IDLE, STATE_MOVING, STATE_BUSY };

	void apply( Bool on );
	static Bool moves112On();
	void startMoving( const Object *targetObj, const Coord3D *targetPos );
	UpdateSleepTime moveTick();
	void stopMoving();
	Int m_ticks = 0;									///< (+132) how often it is still looked after; 0: not under way, or the old way
	UnsignedInt m_tickFrames = 0;			///< (+136)
	Int m_oldLocomotorSet = -1;				///< (+116)
	Bool m_hasTarget = FALSE;					///< (+125)
	void endMovement();
	void ra3Contact(Object *other);
	/// (7C8940) before its target is asked for: a frozen one it runs into is crushed, and one that is SHRUNK dies at a building. TRUE: that was all
	Bool ra3Shatters(Object *other);
	void ra3Listen(Bool on);			///< (7C8380's end) what it touches counts from its start on, whatever it goes to, until its end (7B58F0)
	Bool m_ra3Listens = FALSE;			///< as its state says; not saved
	void ra3Arm(Bool on);
	static Int s_ra3Rams;

	RA3SpecialPowerModule *m_spHelper = nullptr;
	Int m_state;
	ObjectID m_target;
	Coord3D m_targetPos;
	UnsignedInt m_stateEnd;
	UnsignedInt m_nextOrder;
	Bool m_ordered;
	Bool m_ra3Counted = FALSE;
	Bool m_ra3Fire = FALSE;
	Int m_ra3Hits = 0;

	Bool ra3MovesToObject() const;
	void ra3Bounce();
	Bool ra3PairMeets(Object *target);
	UnsignedInt m_ra3ContactFrame = 0;
	Bool m_ra3EndNoIdle = FALSE;
	ObjectID m_ra3ArmedID = INVALID_ID;
	static std::vector<ObjectID> s_ra3RamIDs;
};
