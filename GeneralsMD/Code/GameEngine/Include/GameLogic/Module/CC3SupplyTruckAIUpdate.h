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

// CC3SupplyTruckAIUpdate.h -- Command & Conquer 3: a harvester (SupplyTruckAIUpdate; 1.9: made 666A63).
// Its supply states (5E8552) and what leads from one to the next (A8BF78 .. A8C050): idle, it looks for work by itself unless
// the last order was the player's (5C4D26); looking for it (61C054): full, or its last field without crystals and something
// aboard, to a refinery; else to a crystal. Harvesting (588191): to the crystal (592885, 58DAEF), HarvestPreparationTime to
// turn to it (57BECB, 588230), HarvestActionTime to take its boxes a few at a time (5884C5, 5945E2, 594877).
// (Harvesting is a state of the AI there; here it is this module's, given up as soon as another order comes. Not here: the
// regrouping state, reached only without a player or AI.)

#pragma once

#include "GameLogic/Module/CC3AIUpdateInterface.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class CC3SupplyTruckAIUpdateModuleData : public RA3AIUpdateModuleData
{
public:
	Int m_maxBoxes = 0;
	Real m_supplyCenterActionDelay = 0.0f;		///< seconds
	Real m_supplyWarehouseScanDistance = 0.0f;
	Real m_harvestActivationRange = 0.0f;
	Real m_harvestPreparationTime = 0.0f;		///< seconds
	Real m_harvestActionTime = 0.0f;			///< seconds
	Bool m_harvestsFromRearEnd = FALSE;
	Bool m_canPathThroughUnitsWhileHarvesting = TRUE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class CC3SupplyTruckAIUpdate : public CC3AIUpdateInterface, public SupplyTruckAIInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3SupplyTruckAIUpdate, "CC3SupplyTruckAIUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3SupplyTruckAIUpdate, CC3SupplyTruckAIUpdateModuleData )

public:
	CC3SupplyTruckAIUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's AI, if it is one of these
	static CC3SupplyTruckAIUpdate *of( const Object *obj );

	virtual SupplyTruckAIInterface *getSupplyTruckAIInterface() override { return this; }
	virtual const SupplyTruckAIInterface *getSupplyTruckAIInterface() const override { return this; }

	virtual Int getNumberBoxes() const override { return (Int)m_boxes.size(); }
	virtual Int getMaxBoxes() const override { return getCC3SupplyTruckAIUpdateModuleData()->m_maxBoxes; }
	virtual Bool loseOneBox() override;
	virtual Bool gainOneBox( Int remainingStock ) override;
	virtual Bool isAvailableForSupplying() const override { return TRUE; }
	virtual Bool isCurrentlyFerryingSupplies() const override { return m_supply == SUPPLY_WANTING || m_supply == SUPPLY_DOCKING || m_supply == SUPPLY_HARVESTING; }
	virtual Real getWarehouseScanDistance() const override { return getCC3SupplyTruckAIUpdateModuleData()->m_supplyWarehouseScanDistance; }
	virtual void setForceWantingState( Bool v ) override { m_forceWanting = v; }
	virtual Bool isForcedIntoWantingState() const override { return m_forceWanting; }
	virtual void setForceBusyState( Bool v ) override { m_forceBusy = v; }
	virtual Bool isForcedIntoBusyState() const override { return m_forceBusy; }
	virtual ObjectID getPreferredDockID() const override { return m_preferredDock; }
	virtual UnsignedInt getActionDelayForDock( Object *dock ) override;
	virtual Int getUpgradedSupplyBoost() const override { return 0; }
	virtual void addCargoValue( Int value ) override;
	virtual Int takeCargoValue() override;
	virtual Int getCargoValue() const override;

	/// one box off: what it is worth
	UnsignedInt takeBox();
	/// what a refinery has taken off it and not paid yet, and what a box of that is worth
	UnsignedInt getUnloadMoney() const { return m_unloadMoney; }
	UnsignedInt getUnloadPerBox() const { return m_unloadPerBox; }
	void setUnload( UnsignedInt money, UnsignedInt perBox ) { m_unloadMoney = money; m_unloadPerBox = perBox; }
	/// (49F69C) the refinery to go to; empty: with nothing to unload too (496BF1's last argument)
	Object *findRefinery( Bool empty = FALSE ) const;

	virtual void aiDoCommand( const AICommandParms *parms ) override;
	virtual UpdateSleepTime update() override;

protected:
	virtual void privateDock( Object *obj, CommandSourceType cmdSource ) override;
	virtual void privateIdle( CommandSourceType cmdSource ) override;

private:
	enum Supply { SUPPLY_IDLE = 0, SUPPLY_BUSY = 1, SUPPLY_WANTING = 2, SUPPLY_DOCKING = 4, SUPPLY_HARVESTING = 5 };
	enum Harvest { HARVEST_NONE, HARVEST_APPROACH, HARVEST_PREPARE, HARVEST_WORK };

	void enterSupply( Supply state );
	void updateSupply();
	/// TRUE: it has given itself an order
	Bool lookForWork();
	Object *findCrystal();

	void startHarvest( Object *crystal );
	void endHarvest();
	void updateHarvest();
	void enterPrepare();
	Bool enterWork();
	void gainBoxes( Int count, UnsignedInt value );
	void showBoxes() const;

	std::vector<UnsignedInt> m_boxes;	///< what each is worth
	Supply m_supply;
	Bool m_forceWanting;
	Bool m_forceBusy;
	ObjectID m_preferredDock;		///< the refinery the player sent it to
	ObjectID m_preferredField;		///< the field of the crystal the player sent it to
	ObjectID m_lastField;			///< the field of the last crystal it was sent to
	UnsignedInt m_unloadMoney;
	UnsignedInt m_unloadPerBox;

	Harvest m_harvest;
	ObjectID m_crystal;
	Coord3D m_goal;
	Bool m_inRange;					///< (approaching) it has been within HarvestActivationRange
	UnsignedInt m_start;			///< (at work) when it began
	UnsignedInt m_end;				///< (preparing, at work) when that is over
	Int m_toTake;
	Int m_taken;
	Real m_part;					///< of the next box
	Bool m_pathedThroughUnits;		///< before it harvested
	Bool m_ownOrder;				///< an order it gives itself while it harvests
};
