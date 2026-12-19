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
	/// OpenCNC (rules 4, Phase 1B-1 ORENODE_NOTIFY: 0x71C990 + 0x6D48F0, E1 + E2) low/depleted notifications
	Int m_ra3MaxGatheredValue;
	Real m_ra3LowNotificationPercent;
	AsciiString m_ra3LowNotificationEva;
	AsciiString m_ra3DepletedNotificationEva;
	AsciiString m_ra3DepletedAudio;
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
	/// OpenCNC (E231 12-12, UI-4: the interface's ore left, RA3UIData::oreLeft) what the delivery under way has given so far (rules 4's
	/// mine machine, ra3NodeDeliverStep; 0 between deliveries). Read only
	Int ra3ValueGiven() const { return m_ra3ValueGiven; }
	/// (Red Alert 3 scenarios, R6.1) how many trips are left in an ore mine
	void setBoxesStored( Int boxes ) { m_boxesStored = boxes; }
	/// boxes left, or (Red Alert 3) still something when empty
	Bool hasSupplies() const { return m_boxesStored > 0 || getSupplyWarehouseDockUpdateModuleData()->m_ra3DeliveryAmountWhenEmpty > 0; }
	/// (Red Alert 3) how long a miner takes at the dock, 0: its own delay
	UnsignedInt getRA3ActionTime() const { return getSupplyWarehouseDockUpdateModuleData()->m_ra3ActionTime; }
	/// (Red Alert 3, the miner module) the crane serves the miner (action() is asked each frame till it is done)
	Bool hasRA3Crane() const { return getSupplyWarehouseDockUpdateModuleData()->m_ra3DeliveryTime > 0; }
	/// OpenCNC (rules 4, M4 / SM-11) the mine's own machine (810440: RA3OreNodeState, RA3FsmTable.cpp) drives the crane: set by
	/// its states (GGC_RA3_ORENODE_OLD=1: never; the crane's timeline here, R6.1). The miner's 801070 2009 (7EDEC0 / 7EDF30 /
	/// 7EDF60, E1) sets the flag that it waits (the original's crane +24), waits for its load (its module's +56), clears them
	void ra3SetNodeDriven() { m_ra3NodeDriven = TRUE; }
	Bool ra3NodeDriven();							///< (M4) set, and the machine now in the crane's loop (2000-2004); else the timeline here
	void ra3MinerWaits( ObjectID miner );
	Bool ra3MinerLoaded( ObjectID miner ) const { return m_ra3WaitingMiner == miner && m_ra3Loaded; }
	void ra3MinerLeaves( ObjectID miner );
	void ra3NodePhase( Int phase, UnsignedInt frames );	///< (M4) a state of the mine's machine: its animation and its time
	Bool ra3NodePhaseDone() const;
	Bool ra3NodeMinerWaiting();						///< (M4) 2002: a miner waits on the table, not loaded yet
	void ra3NodeStartDelivery();						///< (M4) 2003's enter: to the waiting miner over DeliveryTime
	void ra3NodeDeliverStep();						///< (M4) 2003's update before its end: the worth / D this frame
	void ra3NodeDeliver();							///< (M4) 2003's end: the load is the miner's (action()'s amounts)
	/// OpenCNC (rules 4, M4 / MR-7; IDA round 38 R38-10 (b): OreNodeBehavior +0x1C / +0x20, written only by 6D4980, E1 + E2) the
	/// node's recent user: the miner loaded here and the frame (81F620, each loading frame), INVALID_ID when a miner's 105 is
	/// reset here (7F3DC0, exit type 1); 2000 LocateNode reads it (72CE80: the object, within trunc(450 x G) frames, else
	/// none). Written only with GGC_RA3_LOCATENODE_OLD unset; saved (version 3), not in the CRC (as the module's other RA3
	/// fields and AIUpdate's: xfer skips them in XFER_CRC, crc() is the base's only)
	void ra3NoteRecentUser( ObjectID miner );
	Object *ra3RecentUser() const;
	/// (M4; Q36 R36-04, 810474: trunc(seconds) x 15, the seconds cut to whole ones first) a time of the mine's machine in
	/// frames: our parsed frames (ceil of the seconds' frames) back to whole seconds. STAND-IN: exact for the data's
	/// 3.5 / 2 / 3.5 / 2 s (45 / 30 / 45 / 30); a time just under a whole second would come out one second long
	static UnsignedInt ra3WholeSecondsFrames( UnsignedInt frames )
	{
		const UnsignedInt f = (UnsignedInt)LOGICFRAMES_PER_SECOND;
		return f > 0 ? frames / f * f : frames;
	}
	UnsignedInt ra3MoveToExtractTime() const { return getSupplyWarehouseDockUpdateModuleData()->m_ra3MoveToExtractTime; }
	UnsignedInt ra3ExtractTime() const { return getSupplyWarehouseDockUpdateModuleData()->m_ra3ExtractTime; }
	UnsignedInt ra3MoveToDeliverTime() const { return getSupplyWarehouseDockUpdateModuleData()->m_ra3MoveToDeliverTime; }

	virtual void onDockReached( Object* docker ) override;
	virtual void cancelDock( Object* docker ) override;
	virtual UpdateSleepTime update() override;

	void setCashValue( Int cashValue );

	virtual void onObjectCreated() override;
protected:


	Int m_boxesStored;
	ObjectID m_ra3RecentUser;		///< OpenCNC (rules 4, M4) the recent user (ra3NoteRecentUser)
	UnsignedInt m_ra3RecentFrame;	///< OpenCNC (rules 4, M4) its frame (0: none written)

	/// OpenCNC (Red Alert 3, the miner module): the crane (not saved)
	void ra3CraneDelivered();			///< the load is in (or the miner went): off for the next
	void ra3SetCraneCondition( Int phase );	///< the mine's crane animation for a phase (0 none, 1 delivery, 2..4 the trip)
	ObjectID m_ra3DeliveryDocker;		///< the miner the crane is giving its load to
	UnsignedInt m_ra3DeliveryEnd;		///< when it is in
	UnsignedInt m_ra3CraneTripStart;	///< when the crane went for the next load
	UnsignedInt m_ra3CraneReady;		///< when it is back over the table with it
	Int m_ra3CranePhase;				///< the animation shown
	/// OpenCNC (rules 4, M4) the mine's machine's crane (saved, version 2, when it drives it)
	Bool m_ra3NodeDriven;				///< set by the mine's machine's states (ra3NodeDriven: and it is in the crane's loop now)
	ObjectID m_ra3WaitingMiner;			///< the miner whose 2009 waits on the table
	Bool m_ra3Loaded;					///< it has its load (the original's miner module +56)
	UnsignedInt m_ra3NodeEnd;			///< the frame the machine's timed state is done
	Int m_ra3DeliverValue;				///< (M4) this delivery's worth (as action() reckons it)
	Int m_ra3ValueGiven;				///< what 2003 has given of it frame by frame
	Bool m_ra3Giving;					///< action() called by ra3NodeDeliver: the load only (not saved: within a call)
	Int m_ra3GatheredValue;				///< (Phase 1B-1 ORENODE_NOTIFY: 0x71C990 this[5]) cumulative gathered ore value
	Int m_ra3NotifyState;				///< (Phase 1B-1 ORENODE_NOTIFY: 0x71C990 this[9]) 0 -> 1 (low) -> 2 (depleted)
	void ra3AdvanceGatheredAndNotify( Bool wasEmpty );

};
