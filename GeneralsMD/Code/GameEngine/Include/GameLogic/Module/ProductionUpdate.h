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

// FILE: ProductionUpdate.h ///////////////////////////////////////////////////////////////////////
// Author: Colin Day, March 2002
// Desc:   This module allows things to be "constructed" from a building
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// USER INCLUDES //////////////////////////////////////////////////////////////////////////////////
#include "Common/ModelState.h"
#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/UpdateModule.h"

// FORWARD REFERENCES //////////////////////////////////////////////////////////////////////////////
class ProductionEntry;
class ThingTemplate;
class UpgradeTemplate;

///////////////////////////////////////////////////////////////////////////////////////////////////
enum ProductionID CPP_11(: Int)
{
	PRODUCTIONID_INVALID = 0
};

enum ProductionType CPP_11(: Int)
{
	PRODUCTION_INVALID = 0,
	PRODUCTION_UNIT,
	PRODUCTION_UPGRADE
};

//-------------------------------------------------------------------------------------------------
/** A ProductionEntry is a single entry representing something that we are supposed to
	* produce */
//-------------------------------------------------------------------------------------------------
class ProductionEntry : public MemoryPoolObject
{

friend class ProductionUpdate;

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( ProductionEntry, "ProductionEntry" )

public:

	ProductionEntry();
	// virtual destructor provided by memory pool object

	/// query what kind of thing is being produced by this entry
	const ThingTemplate *getProductionObject() const { return m_objectToProduce; }

	/// query what kind of upgrade is being produced by this entry
	const UpgradeTemplate *getProductionUpgrade() const { return m_upgradeToResearch; }

	/// query the production type
	ProductionType getProductionType() const { return m_type; }

	/// how much progress is done on this entry
	Real getPercentComplete() const { return m_percentComplete; }

	/// get the unique (to the producer object) production ID
	ProductionID getProductionID() const { return m_productionID; }

	Int getProductionQuantity() const { return m_productionQuantityTotal; } //How many I try to make
	Int getProductionQuantityRemaining() const { return m_productionQuantityTotal - m_productionQuantityProduced; }//How many I have made

	void oneProductionSuccessful() { ++m_productionQuantityProduced; m_exitDoor = DOOR_NONE_AVAILABLE; }//increment, and mark door to re-reserve

	ExitDoorType getExitDoor() const { return m_exitDoor; }
	void setExitDoor(ExitDoorType exitDoor) { m_exitDoor = exitDoor; }

	/// OpenCNC (Red Alert 3, R6.10 (3)): whether making it is on hold (ProductionUpdate::ra3Hold)
	Bool isRA3OnHold() const { return m_ra3OnHold; }

	/// OpenCNC (Red Alert 3, IDA round 15, 15.6.5): what is still to be paid for it (a unit paid for as it is made)
	Int getRA3Unpaid() const { return m_ra3PaysAsBuilt ? m_ra3Cost - m_ra3Paid : 0; }

protected:

	ProductionType m_type;														///< production type
	union
	{
		const ThingTemplate *m_objectToProduce;					///< what we're going to produce
		const UpgradeTemplate *m_upgradeToResearch;			///< what upgrade we're researching
	};
	ProductionID m_productionID;											///< our very own production ID!
	Real m_percentComplete;														///< percent our construction is complete
	Int m_framesUnderConstruction;										///< counter for how many frames we've been under construction (incremented once per update)
	Int m_productionQuantityTotal;										///< it is now possible to construct multiple units simultaneously.
	Int m_productionQuantityProduced;									///< And we need to allow pausing within an entry, so we keep track of number of sub-successes
	ExitDoorType m_exitDoor;
	Bool m_ra3OnHold;																	///< OpenCNC (Red Alert 3, R6.10 (3)): on hold
	// OpenCNC (Red Alert 3, IDA round 15, 15.6.5): a unit paid for as it is made: its price when queued, what is paid
	Bool m_ra3PaysAsBuilt;
	Int m_ra3Cost;
	Int m_ra3Paid;

	ProductionEntry *m_next;													///< next in list
	ProductionEntry *m_prev;													///< prev in list

};

//-------------------------------------------------------------------------------------------------
struct QuantityModifier
{
	AsciiString m_templateName;
	Int					m_quantity;
};

//-------------------------------------------------------------------------------------------------
class ProductionUpdateModuleData : public UpdateModuleData
{

public:
  Int														m_numDoorAnimations;						///< has a door animation(s) upon unit built and exit
	UnsignedInt										m_doorOpeningTime;							///< in frames, time it takes the door to open
	UnsignedInt										m_doorWaitOpenTime;							///< in frames, time we should leave the door open
	UnsignedInt										m_doorClosingTime;							///< in frames, time it takes to close the door
	UnsignedInt										m_constructionCompleteDuration; ///< in frames, how long we state in "construction complete" condition after making something
	std::vector<QuantityModifier>	m_quantityModifiers;						///< Quantity modifiers modify the number of specified object to created whenever produced.
  Int														m_maxQueueEntries;							///< max things that can be queued at once.
	DisabledMaskType							m_disabledTypesToProcess;
	std::vector<std::pair<AsciiString, AsciiString> > m_ra3GiveUpgrades;	///< OpenCNC (Red Alert 3, R6.5): GiveUpgradeToProduced: what it makes gets the second when it has the first (the veteran factory)
	// OpenCNC (rules 4, E90 11-29, T42-3; 70F600, E2) the door's times as the original's, truncated to frames (the import's
	// DoorOpeningTimeR4 / DoorWaitOpenTimeR4 / DoorCloseTimeR4); updateDoors reads them unless GGC_RA3_DOOR_TRUNC_OLD=1
	UnsignedInt										m_ra3DoorOpeningTimeR4;
	UnsignedInt										m_ra3DoorWaitOpenTimeR4;
	UnsignedInt										m_ra3DoorClosingTimeR4;
	Bool													m_ra3DoorTimesR4;							///< any of the three given
	Bool													m_ra3GiveNoXP;								///< OpenCNC (rules 4, E151 12-05, XP-2): GiveNoXP (the import's RA3GiveNoXP)
	UnsignedInt										m_ra3NewObjectFadeInFrames;		///< OpenCNC (rules 4, Phase 1B-1 SPAWN_PRODUCE_FADE: 0x7BA770, E1 + E2)

	ProductionUpdateModuleData();
	static void buildFieldParse(MultiIniFieldParse& p);
	static void parseAppendQuantityModifier( INI* ini, void *instance, void *store, const void *userData );
	static void parseRA3GiveUpgrade( INI* ini, void *instance, void *store, const void *userData );
	static void parseRA3DoorTimeR4( INI* ini, void *instance, void *store, const void *userData );
};

//-------------------------------------------------------------------------------------------------
enum CanMakeType CPP_11(: Int);

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
class ProductionUpdateInterface
{

public:

	virtual CanMakeType canQueueCreateUnit( const ThingTemplate *unitType ) const = 0;
	virtual CanMakeType canQueueUpgrade( const UpgradeTemplate *upgrade ) const = 0;

	virtual ProductionID requestUniqueUnitID() = 0;

	virtual Bool queueUpgrade( const UpgradeTemplate *upgrade ) = 0;
	virtual Bool cancelUpgrade( const UpgradeTemplate *upgrade ) = 0;
	virtual Bool isUpgradeInQueue( const UpgradeTemplate *upgrade ) const = 0;
	virtual UnsignedInt countUnitTypeInQueue( const ThingTemplate *unitType ) const = 0;

	virtual Bool queueCreateUnit( const ThingTemplate *unitType, ProductionID productionID ) = 0;
	virtual Bool cancelUnitCreate( ProductionID productionID ) = 0;
	virtual void cancelAllUnitsOfType( const ThingTemplate *unitType) = 0;

	virtual void cancelAndRefundAllProduction() = 0;

	virtual UnsignedInt getProductionCount() const = 0;

	virtual const ProductionEntry *firstProduction() const = 0;
	virtual const ProductionEntry *nextProduction( const ProductionEntry *p ) const = 0;

	virtual void setHoldDoorOpen(ExitDoorType exitDoor, Bool holdIt) = 0;

	/// OpenCNC (Red Alert 3, R6.10 (3)): puts the first of that unit (or upgrade) it makes on hold -- while the first of its
	/// queue is on hold, nothing is made (the announcer: buildOnHold) -- or goes on with it; null when it does, else why not
	/// (rules 4, ProductionUpdate::ra3HoldByType: a unit by its type, the right click's fall-back cancel; see there)
	virtual const char *ra3Hold( const ThingTemplate *unitType, const UpgradeTemplate *upgrade, Bool onHold ) { return "no hold here"; }

	//These functions keep track of the special power construction of a new building via a special power instead of standard production interface.
	//This was added for the sneak attack building functionality.
	virtual const CommandButton* getSpecialPowerConstructionCommandButton() const = 0;
	virtual void setSpecialPowerConstructionCommandButton( const CommandButton *commandButton ) = 0;

};

//-------------------------------------------------------------------------------------------------
/** Production modules do actual unit construction */
//-------------------------------------------------------------------------------------------------
class ProductionUpdate : public UpdateModule, public ProductionUpdateInterface, public DieModuleInterface
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( ProductionUpdate, "ProductionUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( ProductionUpdate, ProductionUpdateModuleData )

public:

	ProductionUpdate( Thing *thing, const ModuleData* moduleData );
	// virtual destructor prototype provided by MemoryPoolObject

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | (MODULEINTERFACE_DIE); }

	// Disabled conditions to process (AI will still process held status)
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return getProductionUpdateModuleData()->m_disabledTypesToProcess; }

	virtual ProductionUpdateInterface* getProductionUpdateInterface() override { return this; }
	virtual DieModuleInterface* getDie() override { return this; }
	static ProductionUpdateInterface *getProductionUpdateInterfaceFromObject( Object *obj );

	virtual CanMakeType canQueueCreateUnit( const ThingTemplate *unitType ) const override;
	virtual CanMakeType canQueueUpgrade( const UpgradeTemplate *upgrade ) const override;

	/** this method is used to request a unique ID to assign to the production of a single
	unit.  It is unique to all units that can be created from this source object, but is
	not unique among multiple source objects */
	virtual ProductionID requestUniqueUnitID() override { ProductionID tmp = m_uniqueID; m_uniqueID = (ProductionID)(m_uniqueID+1); return tmp; }

	virtual Bool queueUpgrade( const UpgradeTemplate *upgrade ) override;				///< queue upgrade "research"
	virtual Bool cancelUpgrade( const UpgradeTemplate *upgrade ) override;				///< cancel upgrade "research"
	virtual Bool isUpgradeInQueue( const UpgradeTemplate *upgrade ) const override;		///< is the upgrade in our production queue already
	virtual UnsignedInt countUnitTypeInQueue( const ThingTemplate *unitType ) const override;  ///< count number of units with matching unit type in the production queue

	virtual Bool queueCreateUnit( const ThingTemplate *unitType, ProductionID productionID ) override;					///< queue unit to be produced
	virtual Bool cancelUnitCreate( ProductionID productionID ) override;		      ///< cancel construction of unit with matching production ID
	virtual void cancelAllUnitsOfType( const ThingTemplate *unitType) override;	///< cancel all production of type unitType

	virtual void cancelAndRefundAllProduction() override;									///< cancel and refund anything in the production queue

	virtual UnsignedInt getProductionCount() const override { return m_productionCount; }    ///< return # of things in the production queue

	// walking the production list from outside
	virtual const ProductionEntry *firstProduction() const override { return m_productionQueue; }
	virtual const ProductionEntry *nextProduction( const ProductionEntry *p ) const override { return p ? p->m_next : nullptr; }

	virtual void setHoldDoorOpen(ExitDoorType exitDoor, Bool holdIt) override;
	virtual const char *ra3Hold( const ThingTemplate *unitType, const UpgradeTemplate *upgrade, Bool onHold ) override;

	/// OpenCNC (Red Alert 3, IDA round 15, 15.6.5): units this factory makes are paid for as they are made, not when
	/// queued (the Red Alert 3 rule set; GGC_RA3_PAY_OLD=1: when queued, as Generals)
	static Bool ra3PaysAsBuilt( const Object *factory );
	/// OpenCNC (rules 4, E83 11-29, UG-1; 7898A0 / 70F440 / 799250, E1 + E2) upgrades it researches are queued without the
	/// money (only their price noted), paid for step by step as they are made and given back as paid; also the research
	/// button and command (Q2 not answered: STAND-IN as the units', 723F50). GGC_RA3_UPGRADE_PAY_OLD=1: as before (all paid
	/// when queued, all given back)
	static Bool ra3UpgradePaysAsBuilt( const Object *factory );
	/// OpenCNC (rules 4, E90 11-29, R42C-9b; 6DA800 / 6DA780 / 757C10 / 6F4BA0, E2; the user's original test, E3) a unit is
	/// held and set going by its type (ra3Hold: every one of them; a right click with none left to hold takes the last of
	/// them off), a click on its button first sets those on hold going (none queued then: RA3Commands, the scenario's
	/// produce), and update makes the first entry not on hold. GGC_RA3_PROD_HOLD_SKIP_OLD=1: as before (the first of them;
	/// the head on hold stops all)
	static Bool ra3HoldByType();

	virtual UpdateSleepTime update() override;					///< the update

	//These functions keep track of the special power construction of a new building via a special power instead of standard production interface.
	//This was added for the sneak attack building functionality.
	virtual const CommandButton* getSpecialPowerConstructionCommandButton() const override { return m_specialPowerConstructionCommandButton; }
	virtual void setSpecialPowerConstructionCommandButton( const CommandButton *commandButton ) override { m_specialPowerConstructionCommandButton = commandButton; }

	// DieModuleInterface
	virtual void onDie( const DamageInfo *damageInfo ) override;

protected:

	void addToProductionQueue( ProductionEntry *production );				///< add to *END* of production queue list
	void removeFromProductionQueue( ProductionEntry *production );	///< remove production from the queue list

	Bool cancelUpgrade( ProductionEntry *production );
	Bool cancelUnitCreate( ProductionEntry *production );

	void updateDoors();														///< update the door behavior

	struct DoorInfo
	{
		UnsignedInt m_doorOpenedFrame;											///< for producer objects that have a door open/close animation when they make something
		UnsignedInt m_doorWaitOpenFrame;										///< frame we entered into wait open state
		UnsignedInt m_doorClosedFrame;											///< frame any door was closed on
		Bool				m_holdOpen;															///< if T, don't allow door to close
	};

	const CommandButton *m_specialPowerConstructionCommandButton; ///< In a mode to construct a specific building via a special power. (NO NEED TO SAVE DATA ON THIS FIELD)
	ProductionEntry*		m_productionQueue;							///< queue of things we want to build
	ProductionEntry*		m_productionQueueTail;					///< tail pointer for m_productionQueue
	ProductionID				m_uniqueID;											///< unique ID counter for producing units
	UnsignedInt					m_productionCount;							///< # of things in the production queue
	UnsignedInt					m_constructionCompleteFrame;		///< frame construction was complete on
	DoorInfo						m_doors[DOOR_COUNT_MAX];
	ModelConditionFlags m_clearFlags;										///< flags to clear from model
	ModelConditionFlags m_setFlags;											///< flags to set in model
	Bool								m_flagsDirty;										///< clearFlags/setFlags needs to be set into the model

};
