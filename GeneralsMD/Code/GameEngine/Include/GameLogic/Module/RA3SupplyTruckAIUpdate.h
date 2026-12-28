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
// RA3SupplyTruckAIUpdate.h -- SAGE 2.0 SupplyTruckAIUpdate
// (CC3 1.9: 0x666A63, 0x5E8552, 0x5C4D26, 0x61C054, 0x588191, 0x588230, 0x5884C5).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3SupplyTruckAIUpdateModuleData : public RA3AIUpdateModuleData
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
class RA3SupplyTruckAIUpdate : public RA3AIUpdateInterface, public SupplyTruckAIInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SupplyTruckAIUpdate, "RA3SupplyTruckAIUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SupplyTruckAIUpdate, RA3SupplyTruckAIUpdateModuleData )

public:
	RA3SupplyTruckAIUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3SupplyTruckAIUpdate *of( const Object *obj );

	virtual SupplyTruckAIInterface *getSupplyTruckAIInterface() override { return this; }
	virtual const SupplyTruckAIInterface *getSupplyTruckAIInterface() const override { return this; }

	virtual Int getNumberBoxes() const override { return (Int)m_boxes.size(); }
	virtual Int getMaxBoxes() const override { return getRA3SupplyTruckAIUpdateModuleData()->m_maxBoxes; }
	virtual Bool loseOneBox() override;
	virtual Bool gainOneBox( Int remainingStock ) override;
	virtual Bool isAvailableForSupplying() const override { return TRUE; }
	virtual Bool isCurrentlyFerryingSupplies() const override { return m_supply == SUPPLY_WANTING || m_supply == SUPPLY_DOCKING || m_supply == SUPPLY_HARVESTING; }
	virtual Real getWarehouseScanDistance() const override { return getRA3SupplyTruckAIUpdateModuleData()->m_supplyWarehouseScanDistance; }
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

	UnsignedInt takeBox();
	UnsignedInt getUnloadMoney() const { return m_unloadMoney; }
	UnsignedInt getUnloadPerBox() const { return m_unloadPerBox; }
	void setUnload( UnsignedInt money, UnsignedInt perBox ) { m_unloadMoney = money; m_unloadPerBox = perBox; }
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
	Bool lookForWork();
	Object *findCrystal();

	void startHarvest( Object *crystal );
	void endHarvest();
	void updateHarvest();
	void enterPrepare();
	Bool enterWork();
	void gainBoxes( Int count, UnsignedInt value );
	void showBoxes() const;

	std::vector<UnsignedInt> m_boxes;
	Supply m_supply;
	Bool m_forceWanting;
	Bool m_forceBusy;
	ObjectID m_preferredDock;
	ObjectID m_preferredField;
	ObjectID m_lastField;
	UnsignedInt m_unloadMoney;
	UnsignedInt m_unloadPerBox;

	Harvest m_harvest;
	ObjectID m_crystal;
	Coord3D m_goal;
	Bool m_inRange;
	UnsignedInt m_start;
	UnsignedInt m_end;
	Int m_toTake;
	Int m_taken;
	Real m_part;
	Bool m_pathedThroughUnits;
	Bool m_ownOrder;
};
