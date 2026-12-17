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

// SupplyTruckAIUpdate.h ////////////
// Author: Graham Smallwood, February 2002
// Desc:   State machine that controls when and with who a Truck docks

#pragma once

#include "Common/StateMachine.h"
#include "GameLogic/Module/AIUpdate.h"
#include "Common/ModelState.h"	// (rules 4, MT-9) RA3MonitorConditionUpdate's ModelConditionFlags

#include <vector>

//-------------------------------------------------------------------------------------------------
class SupplyTruckStateMachine : public StateMachine
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SupplyTruckStateMachine, "SupplyTruckStateMachine" );
public:
	SupplyTruckStateMachine( Object *owner );

// state transition conditions

	static Bool ownerDocking( State *thisState, void* userData );
	static Bool ownerIdle( State *thisState, void* userData );
	static Bool ownerAvailableForSupplying( State *thisState, void* userData );
	static Bool ownerNotDockingOrIdle( State *thisState, void* userData );
	static Bool isForcedIntoWantingState( State *thisState, void* userData );
	static Bool isForcedIntoBusyState( State *thisState, void* userData );
	static Bool ownerPlayerCommanded( State *thisState, void* userData );

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
};

//-------------------------------------------------------------------------------------------------
class SupplyTruckWantsToPickUpOrDeliverBoxesState :  public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SupplyTruckWantsToPickUpOrDeliverBoxesState, "SupplyTruckWantsToPickUpOrDeliverBoxesState")
protected:
	// snapshot interface STUBBED.
	virtual void crc( Xfer *xfer ) override {};
	virtual void xfer( Xfer *xfer ) override {XferVersion cv = 1;	XferVersion v = cv; xfer->xferVersion( &v, cv );}
	virtual void loadPostProcess() override {};

public:
	SupplyTruckWantsToPickUpOrDeliverBoxesState( StateMachine *machine ) : State( machine, "SupplyTruckWantsToPickUpOrDeliverBoxesState" ) {}
	virtual StateReturnType update() override;
	virtual StateReturnType onEnter() override;
	virtual void onExit(StateExitType status) override;
};
EMPTY_DTOR(SupplyTruckWantsToPickUpOrDeliverBoxesState)

//-------------------------------------------------------------------------------------------------
class RegroupingState :  public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RegroupingState, "RegroupingState")
protected:
	// snapshot interface STUBBED.
	virtual void crc( Xfer *xfer ) override {};
	virtual void xfer( Xfer *xfer ) override {XferVersion cv = 1;	XferVersion v = cv; xfer->xferVersion( &v, cv );}
	virtual void loadPostProcess() override {};
public:
	RegroupingState( StateMachine *machine ) : State( machine, "RegroupingState" ) {}
	virtual StateReturnType update() override;
	virtual StateReturnType onEnter() override;// Will tell me to aiMove back to base.
	virtual void onExit(StateExitType status) override;
};
EMPTY_DTOR(RegroupingState)

//-------------------------------------------------------------------------------------------------
class DockingState :  public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(DockingState, "DockingState")
protected:
	// snapshot interface STUBBED.
	virtual void crc( Xfer *xfer ) override {};
	virtual void xfer( Xfer *xfer ) override {XferVersion cv = 1;	XferVersion v = cv; xfer->xferVersion( &v, cv );}
	virtual void loadPostProcess() override {};
public:
	DockingState( StateMachine *machine ) :State( machine, "DockingState" ) {}
	virtual StateReturnType update() override;
	virtual StateReturnType onEnter() override;
	virtual void onExit(StateExitType status) override;
};
EMPTY_DTOR(DockingState)

//-------------------------------------------------------------------------------------------------
enum
{
	ST_IDLE,						///< Not doing anything.  Should I autopilot?
	ST_BUSY,						///< Direct player involvement (move) has taken me off autopilot
	ST_WANTING,					///< Search for warehouse or center and dock with it
	ST_REGROUPING,			///< Wanting failed, so hang out at base until something changes.  Autopilot will turn off.
	ST_DOCKING					///< Docking substates are running, wait for them to finish
};

//-------------------------------------------------------------------------------------------------
class SupplyTruckAIUpdateModuleData : public AIUpdateModuleData
{
public:
	Int m_maxBoxesData;
	UnsignedInt m_centerDelay;
	UnsignedInt m_warehouseDelay;
	Real m_warehouseScanDistance;
	Bool m_ra3StartsGathering;	///< OpenCNC (Red Alert 3, R6.1): a miner goes to work by itself once it is made
	std::vector<AsciiString> m_ra3ForbiddenStatus;	///< (R6.1) and does not while it has one of these (RA3WeaponStatuses' names)
	/// OpenCNC (multi-game 1.4.1): a Command & Conquer 3 harvester: a crystal's boxes take it this long (frames), and it
	/// goes on to the next crystal within CC3HarvestNearRange before it goes back (0: as the engine's trucks, back with what it has)
	UnsignedInt m_cc3HarvestTime;
	Real m_cc3HarvestNearRange;
	/// OpenCNC (rules 4, E234 12-12, P1 REFINE_STEP: R50C-2, 7F3AD0 E1 + E2) a Red Alert 3 miner's OreMinerBehavior DeliveryCapacity: the
	/// refinery takes it / D of the load each frame of the unload (0: not a Red Alert 3 miner, the load paid at once)
	Int m_ra3DeliveryCapacity;
 	AudioEventRTS m_suppliesDepletedVoice;						///< Sound played when I take the last box.

	SupplyTruckAIUpdateModuleData()
	{
		m_maxBoxesData = 0;
		m_centerDelay = 0;
		m_warehouseDelay = 0;
		m_warehouseScanDistance = 100;
		m_ra3StartsGathering = FALSE;
		m_cc3HarvestTime = 0;
		m_cc3HarvestNearRange = 0.0f;
		m_ra3DeliveryCapacity = 0;
	}

	static void buildFieldParse(MultiIniFieldParse& p)
	{
    AIUpdateModuleData::buildFieldParse(p);

		static const FieldParse dataFieldParse[] =
		{
			{ "MaxBoxes",					INI::parseInt,		nullptr, offsetof( SupplyTruckAIUpdateModuleData, m_maxBoxesData ) },
			{ "SupplyCenterActionDelay", INI::parseDurationUnsignedInt, nullptr, offsetof( SupplyTruckAIUpdateModuleData, m_centerDelay ) },
			{ "SupplyWarehouseActionDelay", INI::parseDurationUnsignedInt, nullptr, offsetof( SupplyTruckAIUpdateModuleData, m_warehouseDelay ) },
			{ "SupplyWarehouseScanDistance", INI::parseReal, nullptr, offsetof( SupplyTruckAIUpdateModuleData, m_warehouseScanDistance ) },
 			{ "SuppliesDepletedVoice", INI::parseAudioEventRTS, nullptr, offsetof( SupplyTruckAIUpdateModuleData, m_suppliesDepletedVoice) },
			{ "RA3StartsGathering", INI::parseBool, nullptr, offsetof( SupplyTruckAIUpdateModuleData, m_ra3StartsGathering ) },
			{ "RA3ForbiddenStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof( SupplyTruckAIUpdateModuleData, m_ra3ForbiddenStatus ) },
			{ "CC3HarvestTime", INI::parseDurationUnsignedInt, nullptr, offsetof( SupplyTruckAIUpdateModuleData, m_cc3HarvestTime ) },
			{ "CC3HarvestNearRange", INI::parseReal, nullptr, offsetof( SupplyTruckAIUpdateModuleData, m_cc3HarvestNearRange ) },
			{ "RA3DeliveryCapacity", INI::parseInt, nullptr, offsetof( SupplyTruckAIUpdateModuleData, m_ra3DeliveryCapacity ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
    p.add(dataFieldParse);

	}
};

//-------------------------------------------------------------------------------------------------
class SupplyTruckAIInterface
{
	// This is no longer a leaf behavior.  Someone else needs to combine this
	// with another major AIUpdate.  So provide an interface to satisfy the people
	// who look this up by name.
public:
	virtual Int getNumberBoxes() const = 0;
	virtual Int getMaxBoxes() const = 0;
	virtual Bool loseOneBox() = 0;
	virtual Bool gainOneBox( Int remainingStock ) = 0;

	// returns true if we can fetch/deliver supplies. normally returns true
	// if the AI is idle, but subclasses might add further restrictions.
	virtual Bool isAvailableForSupplying() const = 0;
	virtual Bool isCurrentlyFerryingSupplies() const = 0;
	virtual Real getWarehouseScanDistance() const = 0; ///< How far can I look for a warehouse?

	virtual void setForceWantingState(Bool v) = 0;
	virtual Bool isForcedIntoWantingState() const = 0;
	virtual void setForceBusyState(Bool v) = 0;
	virtual Bool isForcedIntoBusyState() const = 0;
	virtual ObjectID getPreferredDockID() const = 0;
	virtual UnsignedInt getActionDelayForDock( Object *dock ) = 0;
	virtual Int getUpgradedSupplyBoost() const = 0;

	/// OpenCNC (Red Alert 3, R6.1): what its load is worth (the ore mine's; the engine's boxes are worth the player's box value)
	virtual void ra3AddCargo( Int value ) {}
	/// that worth, given up at the refinery (0: none, the boxes count)
	virtual Int ra3TakeCargo() { return 0; }
	/// what its load is worth now
	virtual Int ra3Cargo() const { return 0; }
	/// OpenCNC (rules 4, E234 12-12, P1 REFINE_STEP: R50C-2) up to that much of its load's worth given up (the refinery's step payment;
	/// the rest stays in it); its DeliveryCapacity (0: not a Red Alert 3 miner)
	virtual Int ra3TakeCargoUpTo( Int /*most*/ ) { return 0; }
	virtual Int ra3DeliveryCapacity() const { return 0; }
	/// OpenCNC (multi-game 1.4.1): a Command & Conquer 3 harvester fills up at the crystals within this of it first (0: no)
	virtual Real cc3HarvestNearRange() const { return 0.0f; }
};

//-------------------------------------------------------------------------------------------------
class SupplyTruckAIUpdate : public AIUpdateInterface, public SupplyTruckAIInterface
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SupplyTruckAIUpdate, "SupplyTruckAIUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( SupplyTruckAIUpdate, SupplyTruckAIUpdateModuleData )

private:

public:

	SupplyTruckAIUpdate( Thing *thing, const ModuleData* moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual SupplyTruckAIInterface* getSupplyTruckAIInterface() override {return this;}
	virtual const SupplyTruckAIInterface* getSupplyTruckAIInterface() const override {return this;}

	virtual Int getNumberBoxes() const override { return m_numberBoxes; }
	virtual Int getMaxBoxes() const override { return getSupplyTruckAIUpdateModuleData()->m_maxBoxesData; }
	virtual Bool loseOneBox() override;
	virtual Bool gainOneBox( Int remainingStock ) override;

	// this is present for subclasses (eg, Chinook) to override, to
	// prevent supply-ferry behavior in some cases (eg, when toting passengers)
	virtual Bool isAvailableForSupplying() const override;
	/// OpenCNC (rules 4, R40D-10) one of its forbidding statuses (RA3ForbiddenStatus) on now (RA3FsmTable's minerBlocked: 7ED9D0)
	Bool ra3ForbiddenNow() const;
	virtual Bool isCurrentlyFerryingSupplies() const override;
	virtual Real getWarehouseScanDistance() const override; ///< How far can I look for a warehouse?

	virtual void setForceWantingState(Bool v) override { m_forcePending = v; } // When a Supply Center creates us (or maybe other sources later), we need to hop into autopilot mode.
	virtual Bool isForcedIntoWantingState() const override { return m_forcePending && !m_ra3Suspended; }

	virtual void setForceBusyState(Bool v) override { m_forcedBusyPending = v; }
	virtual Bool isForcedIntoBusyState() const override { return m_forcedBusyPending; }

	virtual ObjectID getPreferredDockID() const override { return m_preferredDock; }
	virtual UnsignedInt getActionDelayForDock( Object *dock ) override;
	virtual Int getUpgradedSupplyBoost() const override { return 0; }

	virtual void ra3AddCargo( Int value ) override { m_ra3Cargo += value; }
	virtual Int ra3TakeCargo() override { const Int v = m_ra3Cargo; m_ra3Cargo = 0; return v; }
	virtual Int ra3Cargo() const override { return m_ra3Cargo; }
	virtual Int ra3TakeCargoUpTo( Int most ) override { const Int v = most < m_ra3Cargo ? ( most > 0 ? most : 0 ) : m_ra3Cargo; m_ra3Cargo -= v; return v; }
	virtual Int ra3DeliveryCapacity() const override { return getSupplyTruckAIUpdateModuleData()->m_ra3DeliveryCapacity; }
	virtual Real cc3HarvestNearRange() const override { return getSupplyTruckAIUpdateModuleData()->m_cc3HarvestNearRange; }

	virtual UpdateSleepTime update() override;

protected:

	virtual AIStateMachine* makeStateMachine() override;
	virtual void privateDock( Object *obj, CommandSourceType cmdSource ) override;
	virtual void privateIdle(CommandSourceType cmdSource) override;						///< Enter idle state.
	/// OpenCNC (rules 4, E265 12-16, the fifth cycle's no. 1: EXIT_LEG1; R52TA-2: the command kept while 93 was on is run once the
	/// first leg is done, 787500 / 7DA034, every unit's, E2 + E3) a command that takes a miner's native loop out of 7 (the factory
	/// exit path) drops its pending "go to work" (m_forcePending, kept while the root is 7: update), or update would put it back in
	/// 2000 over the command in the same frame (e265xk1: exit_held_clear's move lost). STAND-IN: the wanting itself is ours (the
	/// original's miner comes to 2000 by 7's reset; after a command its machine's own rows decide). Only under
	/// AIUpdateInterface::ra3ExitLeg1On (GGC_RA3_EXIT_LEG1_OLD=1: no command is run in 7, 93 lasts to its end: as before)
	virtual void aiDoCommand(const AICommandParms* parms) override;

private:
	SupplyTruckStateMachine*	m_supplyTruckStateMachine;
	ObjectID									m_preferredDock;			///< Instead of searching, try this one first
	Int												m_numberBoxes;
	Bool											m_forcePending;				// To prevent a function from doing a setState,
																									// forceWanting will latch into here until serviced.
	Bool											m_forcedBusyPending;	// A supply truck can't tell the difference between Idle since
																									// I'm between docking states, or a Stop command without help.
 	AudioEventRTS m_suppliesDepletedVoice;						///< Sound played when I take the last box.
	Int												m_ra3Cargo;			///< OpenCNC (Red Alert 3, R6.1): what its load is worth
	Bool											m_ra3Suspended;		///< (R6.1) not mining while a status forbids it (RA3ForbiddenStatus)
	Bool											m_ra3ResumeAfter;	///< and back to work once it is off

};

class ObjectCreationList;
class ThingTemplate;

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E82 11-29, MT-9 / R41B-16; GGC_RA3_DUMP_ORE_OLD; claude_docs/oredump_1129.md) Red Alert 3's
	* MonitorConditionUpdate (757220 / 723E30 / 71C8D0, E1: mine39.c; t22d-2 992 f1783 / f1790, E3), what the data uses of it
	* (the Japanese miners only, JapanMiner.xml 835-841: ModelConditionFlags CARRYING WEAPONSTATE_ONE, ActionsOnTriggered
	* DUMP_ORE, OCL_DroppedOrePile, PreDelay 0.5 s, PostDelay 5 s). A sleeping update. Not triggered: all of its
	* ModelConditionFlags on (51CC70) -> triggered, asleep PreDelay (7 frames); else again the next frame. Woken triggered (the
	* conditions not looked at again): DUMP_ORE (723E30) makes its OCL at the object (the pile) and empties its load (the look
	* with it: CARRYING off, 71C8D0); not triggered, asleep PostDelay (75 frames). The AI is not touched. CARRYING is read from
	* the logic: a load, boxes > 0 (as the miner's look, updateDrawableSupplyStatus; 71C8D0's load > 0); the other conditions
	* from its drawable (none without one). STAND-IN: the original reads the object's own model conditions, and zeroes the
	* last entry of the load's list (a load from one mine: all of it), ours the whole load. Not rules 4: no update (getUpdate
	* gives nullptr once the object is made, before GameLogic::registerObject: never in the update heap or arrays);
	* GGC_RA3_DUMP_ORE_OLD=1: not imported at all (as before)
	*
	*   Behavior = RA3MonitorConditionUpdate ModuleTag_RA3MonitorCondition1
	*     ModelConditionFlags = CARRYING WEAPONSTATE_ONE
	*     PreDelay = 466                  (the original's frames, truncated, as milliseconds)
	*     PostDelay = 5000
	*     DumpOre = Yes                   (ActionsOnTriggered DUMP_ORE)
	*     OCL = <the OCL>
	*     LaterObject = DroppedOrePile    (what the OCL makes: defined last, by RA3Game's prepareMap)
	*   End */
class RA3MonitorConditionUpdateModuleData : public UpdateModuleData
{
public:
	ModelConditionFlags m_conditions;
	UnsignedInt m_preDelay = 0;		///< frames
	UnsignedInt m_postDelay = 0;	///< frames
	Bool m_dumpOre = FALSE;			///< ActionsOnTriggered DUMP_ORE
	const ObjectCreationList *m_ocl = nullptr;
	std::vector<AsciiString> m_laterObjects;	///< the objects its OCL makes (the engine's names)

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseNames(INI *ini, void *instance, void *store, const void *userData);
};

class RA3MonitorConditionUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3MonitorConditionUpdate, "RA3MonitorConditionUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3MonitorConditionUpdate, RA3MonitorConditionUpdateModuleData )

public:
	RA3MonitorConditionUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the objects the OCLs of a template's such modules make (LaterObject): RA3Game's prepareMap defines them last
	static std::vector<AsciiString> laterObjectsOf( const ThingTemplate *t );

	virtual void onObjectCreated() override;
	virtual UpdateModuleInterface* getUpdate() override { return m_off ? nullptr : this; }
	virtual UpdateSleepTime update() override;

private:
	Bool conditionsOn();
	Bool m_off;			///< (set as the object is made) not rules 4, or GGC_RA3_DUMP_ORE_OLD=1: no update
	Bool m_triggered;	///< asleep its PreDelay: its actions when it wakes
};
