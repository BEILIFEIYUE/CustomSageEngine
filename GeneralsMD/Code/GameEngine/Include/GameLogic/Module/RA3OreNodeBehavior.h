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
// RA3OreNodeBehavior.h -- Standalone 1:1 RA3 OreNodeBehavior
// (retail ctor 0x006E39D0, sizeof=40, hash=0x8E220EE2).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/INI.h"
#include "GameLogic/Module/BehaviorModule.h"

enum ModelConditionFlagType CPP_11(: Int);
class RA3QueueDockBehavior;
class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class RA3OreNodeBehaviorModuleData : public BehaviorModuleData
{
public:
	Int m_startingBoxesData = 1;
	Int m_deliveryAmount = 0;
	Int m_deliveryAmountWhenEmpty = 0;
	Real m_cashMultiplier = 1.0f;
	UnsignedInt m_actionTime = 0;
	UnsignedInt m_deliveryTime = 0;
	UnsignedInt m_moveToExtractTime = 0;
	UnsignedInt m_extractTime = 0;
	UnsignedInt m_moveToDeliverTime = 0;
	ModelConditionFlagType m_deliveryCondition;
	ModelConditionFlagType m_returnCondition;
	ModelConditionFlagType m_extractCondition;
	ModelConditionFlagType m_moveBackCondition;
	Int m_maxGatheredValue = 0;
	Real m_lowNotificationPercent = 0.0f;
	AsciiString m_lowNotificationEva;
	AsciiString m_depletedNotificationEva;
	AsciiString m_depletedAudio;

	RA3OreNodeBehaviorModuleData();
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3OreNodeBehavior : public BehaviorModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3OreNodeBehavior, "RA3OreNodeBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3OreNodeBehavior, RA3OreNodeBehaviorModuleData )

public:
	RA3OreNodeBehavior( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void onObjectCreated() override;

	static RA3OreNodeBehavior *of( Object *obj );
	static const RA3OreNodeBehavior *of( const Object *obj );
	static const RA3OreNodeBehaviorModuleData *dataOf( const ThingTemplate *t );

	Int getBoxesStored() const { return m_boxesStored; }
	Int getStartingBoxes() const { return getRA3OreNodeBehaviorModuleData()->m_startingBoxesData; }
	Int getDeliveryAmount() const { return getRA3OreNodeBehaviorModuleData()->m_deliveryAmount; }
	Int ra3ValueGiven() const { return m_valueGiven; }
	void setBoxesStored( Int boxes ) { m_boxesStored = boxes; }
	void setCashValue( Int cashValue );
	/// (Uprising, ORE_NODE_SET_MAX_GATHER_VALUE 0x59CDB0: +40, from the data at first) what can be gathered here in all
	void setMaxGatheredValue( Int value );
	Int getMaxGatheredValue() const { return m_maxGathered >= 0 ? m_maxGathered : getRA3OreNodeBehaviorModuleData()->m_maxGatheredValue; }
	Bool hasSupplies() const { return m_boxesStored > 0 || getRA3OreNodeBehaviorModuleData()->m_deliveryAmountWhenEmpty > 0; }
	UnsignedInt getRA3ActionTime() const { return getRA3OreNodeBehaviorModuleData()->m_actionTime; }
	Bool hasRA3Crane() const { return getRA3OreNodeBehaviorModuleData()->m_deliveryTime > 0; }

	void ra3SetNodeDriven() { m_nodeDriven = TRUE; }
	Bool ra3NodeDriven();
	void ra3MinerWaits( ObjectID miner );
	Bool ra3MinerLoaded( ObjectID miner ) const;
	void ra3MinerLeaves( ObjectID miner );
	void ra3NodePhase( Int phase, UnsignedInt frames );
	Bool ra3NodePhaseDone() const;
	Bool ra3NodeMinerWaiting();
	void ra3NodeStartDelivery();
	void ra3NodeDeliverStep();
	void ra3NodeDeliver();

	void ra3NoteRecentUser( ObjectID miner );
	Object *ra3RecentUser() const;

	static UnsignedInt ra3WholeSecondsFrames( UnsignedInt frames )
	{
		const UnsignedInt f = (UnsignedInt)LOGICFRAMES_PER_SECOND;
		return f > 0 ? frames / f * f : frames;
	}
	UnsignedInt ra3MoveToExtractTime() const { return getRA3OreNodeBehaviorModuleData()->m_moveToExtractTime; }
	UnsignedInt ra3ExtractTime() const { return getRA3OreNodeBehaviorModuleData()->m_extractTime; }
	UnsignedInt ra3MoveToDeliverTime() const { return getRA3OreNodeBehaviorModuleData()->m_moveToDeliverTime; }

	// Called by sibling RA3QueueDockBehavior
	void onDockReached( Object *docker );
	void cancelDock( Object *docker );
	void tickLegacyCrane();
	Bool action( Object *docker, RA3QueueDockBehavior *dock );

private:
	void craneDelivered();
	void setCraneCondition( Int phase );
	void advanceGatheredAndNotify( Bool wasEmpty );
	Bool ra3GiveLoad( Object *miner );
	static Bool ra3DockHasMiner();
	Object *ra3MinerAtDock();
	Int ra3LoadWorth() const;
	void ra3LoadStep();
	void ra3LoadDone();

	Int m_boxesStored = 0;
	ObjectID m_recentUser = INVALID_ID;
	UnsignedInt m_recentFrame = 0;

	ObjectID m_deliveryDocker = INVALID_ID;
	UnsignedInt m_deliveryEnd = 0;
	UnsignedInt m_craneTripStart = 0;
	UnsignedInt m_craneReady = 0;
	Int m_cranePhase = 0;

	Bool m_nodeDriven = FALSE;
	ObjectID m_waitingMiner = INVALID_ID;
	Bool m_loaded = FALSE;
	UnsignedInt m_nodeEnd = 0;
	Int m_deliverValue = 0;
	Int m_valueGiven = 0;
	Bool m_giving = FALSE;
	Int m_gatheredValue = 0;
	Int m_notifyState = 0;
	Int m_maxGathered = -1;			///< a script's maximum; -1: the data's
	ObjectID m_loadedMiner = INVALID_ID;	///< the one the last load went to, till it leaves (the miner's own +56 in the original)
};
