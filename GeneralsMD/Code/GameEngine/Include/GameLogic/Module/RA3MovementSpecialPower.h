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
#include "GameLogic/Module/SpecialPowerUpdateModule.h"

#include <vector>

class SpecialPowerTemplate;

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
class RA3MovementSpecialPower : public SpecialPowerUpdateModule,
                                public SpecialPowerModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3MovementSpecialPower, "RA3MovementSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3MovementSpecialPower, RA3MovementSpecialPowerModuleData )

public:
	RA3MovementSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | MODULEINTERFACE_SPECIAL_POWER; }

	// BehaviorModule
	virtual SpecialPowerModuleInterface *getSpecialPower() override { return this; }
	virtual SpecialPowerUpdateInterface *getSpecialPowerUpdateInterface() override { return this; }

	// SpecialPowerModuleInterface (delegated to internal m_spHelper)
	virtual Bool isModuleForPower( const SpecialPowerTemplate *specialPowerTemplate ) const override { return m_spHelper->isModuleForPower(specialPowerTemplate); }
	virtual Bool isReady() const override { return m_spHelper->isReady(); }
	virtual Real getPercentReady() const override { return m_spHelper->getPercentReady(); }
	virtual UnsignedInt getReadyFrame() const override { return m_spHelper->getReadyFrame(); }
	virtual AsciiString getPowerName() const override { return m_spHelper->getPowerName(); }
	virtual const SpecialPowerTemplate *getSpecialPowerTemplate() const override { return m_spHelper->getSpecialPowerTemplate(); }
	virtual ScienceType getRequiredScience() const override { return m_spHelper->getRequiredScience(); }
	virtual void onSpecialPowerCreation() override { m_spHelper->onSpecialPowerCreation(); }
	virtual void setReadyFrame( UnsignedInt frame ) override { m_spHelper->setReadyFrame(frame); }
	virtual void pauseCountdown( Bool pause ) override { m_spHelper->pauseCountdown(pause); }
	virtual void doSpecialPower( UnsignedInt commandOptions ) override { m_spHelper->doSpecialPower(commandOptions); }
	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override { m_spHelper->doSpecialPowerAtObject(obj, commandOptions); }
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) override { m_spHelper->doSpecialPowerAtLocation(loc, angle, commandOptions); }
	virtual void doSpecialPowerUsingWaypoints( const Waypoint *way, UnsignedInt commandOptions ) override { m_spHelper->doSpecialPowerUsingWaypoints(way, commandOptions); }
	virtual void markSpecialPowerTriggered( const Coord3D *location ) override { m_spHelper->markSpecialPowerTriggered(location); }
	virtual void startPowerRecharge() override { m_spHelper->startPowerRecharge(); }
	virtual const AudioEventRTS &getInitiateSound() const override { return m_spHelper->getInitiateSound(); }
	virtual Bool startsReady() const override { return m_spHelper->startsReady(); }
	virtual Bool isScriptOnly() const override { return m_spHelper->isScriptOnly(); }
	virtual const ThingTemplate *getReferenceThingTemplate() const override { return m_spHelper->getReferenceThingTemplate(); }

	RA3SpecialPowerModule *getSpecialPowerHelper() { return m_spHelper; }
	const RA3SpecialPowerModule *getSpecialPowerHelper() const { return m_spHelper; }

	// SpecialPowerUpdateInterface
	virtual Bool initiateIntentToDoSpecialPower( const SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj,
		const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions ) override;
	virtual Bool isSpecialAbility() const override { return TRUE; }
	virtual Bool isSpecialPower() const override { return TRUE; }
	virtual Bool isActive() const override { return m_state != STATE_IDLE; }
	virtual CommandOption getCommandOption() const override { return (CommandOption)0; }
	virtual Bool doesSpecialPowerHaveOverridableDestinationActive() const override { return FALSE; }
	virtual Bool doesSpecialPowerHaveOverridableDestination() const override { return FALSE; }
	virtual void setSpecialPowerOverridableDestination( const Coord3D * ) override {}
	virtual Bool isPowerCurrentlyInUse( const CommandButton * = nullptr ) const override { return m_state != STATE_IDLE; }
	Bool ra3IsForPower( const SpecialPowerTemplate *sp ) const { return sp != nullptr && getRA3MovementSpecialPowerModuleData()->m_spData.m_specialPowerTemplate == sp; }

	virtual UpdateSleepTime update() override;

	static void ra3OnContact(Object *obj, Object *other);
	static Bool ra3RamCollideFireOn();
	static Bool ra3RamMoveObjectOn();
	static Bool ra3RamBounceOn();
	static Bool ra3RamContactPairOn();
	static void ra3SweepRams();

private:
	enum State { STATE_IDLE, STATE_MOVING, STATE_BUSY };

	void apply( Bool on );
	void endMovement();
	void ra3Contact(Object *other);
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
