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

// FILE: SupplyWarehouseDockUpdate.h /////////////////////////////////////////////////////////////////////////////
// Author: Graham Smallwood Feb 2002
// Desc:   The action of this dock update is identifying who is docking and either taking Boxes away or giving them
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "Common/INI.h"
#include "Common/GameMemory.h"
#include "GameLogic/Module/DockUpdate.h"

enum ModelConditionFlagType CPP_11(: Int);

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
class SupplyWarehouseDockUpdateModuleData : public DockUpdateModuleData
{
public:

  SupplyWarehouseDockUpdateModuleData();

	static void buildFieldParse(MultiIniFieldParse& p);

	Int m_startingBoxesData;
	Bool m_deleteWhenEmpty;
	/// OpenCNC (Red Alert 3, R6.1: its ore mine's OreNodeBehavior): what a miner gets a trip (a box: StartingBoxes are
	/// MaximumGatheredValue in trips), and once it is empty (DeliveryAmountWhenEmpty: still that much, without end),
	/// times CashMultiplier; how long a miner is at the dock for it (the mine's MoveToExtractTime, ExtractTime,
	/// MoveToDeliverTime and DeliveryTime). 0: none of this (the engine's boxes)
	Int m_ra3DeliveryAmount;
	Int m_ra3DeliveryAmountWhenEmpty;
	Real m_ra3CashMultiplier;
	UnsignedInt m_ra3ActionTime;
	/// OpenCNC (Red Alert 3, the miner module): the ore mine's crane (OreNodeBehavior). It waits over the turntable with a
	/// load; a miner on the table gets it in DeliveryTime (the mine shows DeliveryAnimation, the table turns the miner
	/// about meanwhile), then the crane goes for the next: MoveToExtractTime to the ore (ReturnAnimation), ExtractTime
	/// (ExtractAnimation), MoveToDeliverTime back (MoveBackAnimation). A miner on the table waits for it. Frames;
	/// m_ra3DeliveryTime 0: none of this (m_ra3ActionTime)
	UnsignedInt m_ra3DeliveryTime;
	UnsignedInt m_ra3MoveToExtractTime;
	UnsignedInt m_ra3ExtractTime;
	UnsignedInt m_ra3MoveToDeliverTime;
	ModelConditionFlagType m_ra3DeliveryCondition;
	ModelConditionFlagType m_ra3ReturnCondition;
	ModelConditionFlagType m_ra3ExtractCondition;
	ModelConditionFlagType m_ra3MoveBackCondition;
};

//-------------------------------------------------------------------------------------------------
class SupplyWarehouseDockUpdate : public DockUpdate
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SupplyWarehouseDockUpdate, "SupplyWarehouseDockUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( SupplyWarehouseDockUpdate, SupplyWarehouseDockUpdateModuleData )

public:

	virtual DockUpdateInterface* getDockUpdateInterface() override { return this; }

	SupplyWarehouseDockUpdate( Thing *thing, const ModuleData* moduleData );

	virtual void setDockCrippled( Bool setting ) override; ///< Game Logic can set me as inoperative.  I get to decide what that means.
	virtual Bool action( Object* docker, Object *drone = nullptr ) override;	///<For me, this means identifying who is docking and either taking Boxes away or giving them

	Int getBoxesStored() const { return m_boxesStored; }
	/// OpenCNC (multi-game 1.4.1): what it starts with (a full Command & Conquer 3 crystal's boxes)
	Int getStartingBoxes() const { return getSupplyWarehouseDockUpdateModuleData()->m_startingBoxesData; }
	/// (Red Alert 3 scenarios, R6.1) how many trips are left in an ore mine
	void setBoxesStored( Int boxes ) { m_boxesStored = boxes; }
	/// boxes left, or (Red Alert 3) still something when empty
	Bool hasSupplies() const { return m_boxesStored > 0 || getSupplyWarehouseDockUpdateModuleData()->m_ra3DeliveryAmountWhenEmpty > 0; }
	/// (Red Alert 3) how long a miner takes at the dock, 0: its own delay
	UnsignedInt getRA3ActionTime() const { return getSupplyWarehouseDockUpdateModuleData()->m_ra3ActionTime; }
	/// (Red Alert 3, the miner module) the crane serves the miner (action() is asked each frame till it is done)
	Bool hasRA3Crane() const { return getSupplyWarehouseDockUpdateModuleData()->m_ra3DeliveryTime > 0; }

	virtual void onDockReached( Object* docker ) override;
	virtual void cancelDock( Object* docker ) override;
	virtual UpdateSleepTime update() override;

	void setCashValue( Int cashValue );

	virtual void onObjectCreated() override;
protected:


	Int m_boxesStored;

	/// OpenCNC (Red Alert 3, the miner module): the crane (not saved)
	void ra3CraneDelivered();			///< the load is in (or the miner went): off for the next
	void ra3SetCraneCondition( Int phase );	///< the mine's crane animation for a phase (0 none, 1 delivery, 2..4 the trip)
	ObjectID m_ra3DeliveryDocker;		///< the miner the crane is giving its load to
	UnsignedInt m_ra3DeliveryEnd;		///< when it is in
	UnsignedInt m_ra3CraneTripStart;	///< when the crane went for the next load
	UnsignedInt m_ra3CraneReady;		///< when it is back over the table with it
	Int m_ra3CranePhase;				///< the animation shown

};
