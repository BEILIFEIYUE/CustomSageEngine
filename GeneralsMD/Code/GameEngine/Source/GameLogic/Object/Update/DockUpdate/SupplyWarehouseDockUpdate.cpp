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

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/Eva.h"
#include "GameLogic/Module/SupplyWarehouseDockUpdate.h"
#include "Common/LogicSwitch.h"	// OpenCNC (rules 4, M4: GGC_LOGIC_ENV)
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/AIPathfind.h"

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
SupplyWarehouseDockUpdateModuleData::SupplyWarehouseDockUpdateModuleData()
{
	m_startingBoxesData = 1;
	m_deleteWhenEmpty = FALSE;
	m_ra3DeliveryAmount = 0;
	m_ra3DeliveryAmountWhenEmpty = 0;
	m_ra3CashMultiplier = 1.0f;
	m_ra3ActionTime = 0;
	m_ra3DeliveryTime = 0;
	m_ra3MoveToExtractTime = 0;
	m_ra3ExtractTime = 0;
	m_ra3MoveToDeliverTime = 0;
	m_ra3DeliveryCondition = MODELCONDITION_INVALID;
	m_ra3ReturnCondition = MODELCONDITION_INVALID;
	m_ra3ExtractCondition = MODELCONDITION_INVALID;
	m_ra3MoveBackCondition = MODELCONDITION_INVALID;
	m_ra3MaxGatheredValue = 0;
	m_ra3LowNotificationPercent = 0.0f;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
/*static*/ void SupplyWarehouseDockUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{

	DockUpdateModuleData::buildFieldParse( p );

	static const FieldParse dataFieldParse[] =
	{
		{ "StartingBoxes",	INI::parseInt,	nullptr, offsetof( SupplyWarehouseDockUpdateModuleData, m_startingBoxesData ) },
		{ "DeleteWhenEmpty",	INI::parseBool,	nullptr, offsetof( SupplyWarehouseDockUpdateModuleData, m_deleteWhenEmpty ) },
		{ "RA3DeliveryAmount",	INI::parseInt,	nullptr, offsetof( SupplyWarehouseDockUpdateModuleData, m_ra3DeliveryAmount ) },
		{ "RA3DeliveryAmountWhenEmpty",	INI::parseInt,	nullptr, offsetof( SupplyWarehouseDockUpdateModuleData, m_ra3DeliveryAmountWhenEmpty ) },
		{ "RA3CashMultiplier",	INI::parsePercentToReal,	nullptr, offsetof( SupplyWarehouseDockUpdateModuleData, m_ra3CashMultiplier ) },
		{ "RA3ActionTime",	INI::parseDurationUnsignedInt,	nullptr, offsetof( SupplyWarehouseDockUpdateModuleData, m_ra3ActionTime ) },
		{ "RA3DeliveryTime",	INI::parseDurationUnsignedInt,	nullptr, offsetof( SupplyWarehouseDockUpdateModuleData, m_ra3DeliveryTime ) },
		{ "RA3MoveToExtractTime",	INI::parseDurationUnsignedInt,	nullptr, offsetof( SupplyWarehouseDockUpdateModuleData, m_ra3MoveToExtractTime ) },
		{ "RA3ExtractTime",	INI::parseDurationUnsignedInt,	nullptr, offsetof( SupplyWarehouseDockUpdateModuleData, m_ra3ExtractTime ) },
		{ "RA3MoveToDeliverTime",	INI::parseDurationUnsignedInt,	nullptr, offsetof( SupplyWarehouseDockUpdateModuleData, m_ra3MoveToDeliverTime ) },
		{ "RA3DeliveryCondition",	ModelConditionFlags::parseSingleBitFromINI,	nullptr, offsetof( SupplyWarehouseDockUpdateModuleData, m_ra3DeliveryCondition ) },
		{ "RA3ReturnCondition",	ModelConditionFlags::parseSingleBitFromINI,	nullptr, offsetof( SupplyWarehouseDockUpdateModuleData, m_ra3ReturnCondition ) },
		{ "RA3ExtractCondition",	ModelConditionFlags::parseSingleBitFromINI,	nullptr, offsetof( SupplyWarehouseDockUpdateModuleData, m_ra3ExtractCondition ) },
		{ "RA3MoveBackCondition",	ModelConditionFlags::parseSingleBitFromINI,	nullptr, offsetof( SupplyWarehouseDockUpdateModuleData, m_ra3MoveBackCondition ) },
		{ "RA3MaxGatheredValue",	INI::parseInt,	nullptr, offsetof( SupplyWarehouseDockUpdateModuleData, m_ra3MaxGatheredValue ) },
		{ "RA3LowNotificationPercent",	INI::parsePercentToReal,	nullptr, offsetof( SupplyWarehouseDockUpdateModuleData, m_ra3LowNotificationPercent ) },
		{ "RA3LowNotificationEva",	INI::parseAsciiString,	nullptr, offsetof( SupplyWarehouseDockUpdateModuleData, m_ra3LowNotificationEva ) },
		{ "RA3DepletedNotificationEva",	INI::parseAsciiString,	nullptr, offsetof( SupplyWarehouseDockUpdateModuleData, m_ra3DepletedNotificationEva ) },
		{ "RA3DepletedAudio",	INI::parseAsciiString,	nullptr, offsetof( SupplyWarehouseDockUpdateModuleData, m_ra3DepletedAudio ) },
		{ nullptr, nullptr, nullptr, 0 }
	};

  p.add(dataFieldParse);

}


// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
SupplyWarehouseDockUpdate::SupplyWarehouseDockUpdate( Thing *thing, const ModuleData* moduleData ) : DockUpdate( thing, moduleData )
{
	m_boxesStored = getSupplyWarehouseDockUpdateModuleData()->m_startingBoxesData;
	m_ra3DeliveryDocker = INVALID_ID;
	m_ra3DeliveryEnd = 0;
	m_ra3CraneTripStart = 0;
	m_ra3CraneReady = 0;
	m_ra3CranePhase = 0;
	m_ra3NodeDriven = FALSE;	// (rules 4, M4)
	m_ra3WaitingMiner = INVALID_ID;
	m_ra3Loaded = FALSE;
	m_ra3NodeEnd = 0;
	m_ra3DeliverValue = 0;
	m_ra3ValueGiven = 0;
	m_ra3Giving = FALSE;
	m_ra3RecentUser = INVALID_ID;	// (rules 4, M4)
	m_ra3RecentFrame = 0;
	m_ra3GatheredValue = 0;
	m_ra3NotifyState = 0;
}

SupplyWarehouseDockUpdate::~SupplyWarehouseDockUpdate()
{
}

void SupplyWarehouseDockUpdate::onObjectCreated()
{
	DockUpdate::onObjectCreated();
	Drawable *draw = getObject()->getDrawable();
	if( draw )
	{
		draw->updateDrawableSupplyStatus( getSupplyWarehouseDockUpdateModuleData()->m_startingBoxesData, m_boxesStored );
	}
}

// ------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, the miner module): the miner on the table; the mine's crane is not lowered for it yet (that
	* is its delivery, action()), the miner shows itself docked (empty: its ore is not in yet) */
// ------------------------------------------------------------------------------------------------
void SupplyWarehouseDockUpdate::onDockReached( Object* docker )
{
	DockUpdate::onDockReached( docker );
	if( hasRA3Crane() )
		getObject()->clearModelConditionState( MODELCONDITION_DOCKING_ACTIVE );
}

// ------------------------------------------------------------------------------------------------
void SupplyWarehouseDockUpdate::cancelDock( Object* docker )
{
	// (the load dropped for a miner that went is lost; the crane goes for the next)
	// OpenCNC (rules 4, M4) the mine's machine drives the crane: the miner no longer waits (its load, if on the way, lost)
	if( hasRA3Crane() && docker && ra3NodeDriven() )
		ra3MinerLeaves( docker->getID() );
	else
	if( hasRA3Crane() && docker && docker->getID() == m_ra3DeliveryDocker )
		ra3CraneDelivered();
	DockUpdate::cancelDock( docker );
}

// ------------------------------------------------------------------------------------------------
void SupplyWarehouseDockUpdate::ra3CraneDelivered()
{
	m_ra3DeliveryDocker = INVALID_ID;
	const SupplyWarehouseDockUpdateModuleData *d = getSupplyWarehouseDockUpdateModuleData();
	m_ra3CraneTripStart = TheGameLogic->getFrame();
	m_ra3CraneReady = m_ra3CraneTripStart + d->m_ra3MoveToExtractTime + d->m_ra3ExtractTime + d->m_ra3MoveToDeliverTime;
	ra3SetCraneCondition( m_ra3CraneReady > m_ra3CraneTripStart ? 2 : 0 );
}

// ------------------------------------------------------------------------------------------------
void SupplyWarehouseDockUpdate::ra3SetCraneCondition( Int phase )
{
	if( phase == m_ra3CranePhase )
		return;
	const SupplyWarehouseDockUpdateModuleData *d = getSupplyWarehouseDockUpdateModuleData();
	const ModelConditionFlagType flags[5] = { MODELCONDITION_INVALID, d->m_ra3DeliveryCondition, d->m_ra3ReturnCondition,
		d->m_ra3ExtractCondition, d->m_ra3MoveBackCondition };
	ModelConditionFlags clear, set;
	for( Int i = 1; i < 5; ++i )
		if( flags[i] != MODELCONDITION_INVALID )
			clear.set( flags[i] );
	if( phase > 0 && phase < 5 && flags[phase] != MODELCONDITION_INVALID )
	{
		clear.set( flags[phase], 0 );
		set.set( flags[phase] );
	}
	getObject()->clearAndSetModelConditionFlags( clear, set );
	m_ra3CranePhase = phase;
	// GGC_RA3_DOCK_LOG=1: the crane's phases
	static const bool log = getenv("GGC_RA3_DOCK_LOG") && getenv("GGC_RA3_DOCK_LOG")[0] == '1';
	if( log )
		fprintf( stderr, "ra3dock: frame %u %s crane phase %d\n", TheGameLogic->getFrame(),
			getObject()->getTemplate()->getName().str(), phase );
}

// ------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, M4 / SM-11) the mine's own machine's crane (RA3OreNodeState, RA3FsmTable.cpp) */
// ------------------------------------------------------------------------------------------------
Bool SupplyWarehouseDockUpdate::ra3NodeDriven()
{
	// (the coordinator 11-21) only while the mine's machine is in the crane's loop (2000-2004): one taken out of it (an
	// idle command) leaves the crane to the timeline here, as before (the worst case: the old way)
	if( !m_ra3NodeDriven )
		return FALSE;
	AIUpdateInterface *ai = getObject()->getAI();
	StateMachine *machine = ai ? ai->ra3RootMachine() : nullptr;
	const StateID id = machine ? machine->getCurrentStateID() : INVALID_STATE_ID;
	return id >= 2000 && id <= 2004;
}

void SupplyWarehouseDockUpdate::ra3MinerWaits( ObjectID miner )
{
	m_ra3WaitingMiner = miner;
	m_ra3Loaded = FALSE;
}

void SupplyWarehouseDockUpdate::ra3MinerLeaves( ObjectID miner )
{
	if( m_ra3WaitingMiner == miner )
	{
		m_ra3WaitingMiner = INVALID_ID;
		m_ra3Loaded = FALSE;
	}
	if( m_ra3DeliveryDocker == miner && ra3NodeDriven() )	// (the timeline's own delivery: cancelDock's, as before)
	{
		ra3FinishTurn();
		m_ra3DeliveryDocker = INVALID_ID;	// (the load for a miner that went is lost)
	}
}

void SupplyWarehouseDockUpdate::ra3NodePhase( Int phase, UnsignedInt frames )
{
	ra3SetCraneCondition( phase );
	m_ra3NodeEnd = TheGameLogic->getFrame() + frames;
}

Bool SupplyWarehouseDockUpdate::ra3NodePhaseDone() const
{
	return TheGameLogic->getFrame() >= m_ra3NodeEnd;
}

Bool SupplyWarehouseDockUpdate::ra3NodeMinerWaiting()
{
	if( m_ra3WaitingMiner == INVALID_ID || m_ra3Loaded )
		return FALSE;
	if( TheGameLogic->findObjectByID( m_ra3WaitingMiner ) == nullptr )
	{
		m_ra3WaitingMiner = INVALID_ID;
		return FALSE;
	}
	return TRUE;
}

void SupplyWarehouseDockUpdate::ra3NodeStartDelivery()
{
	const SupplyWarehouseDockUpdateModuleData *d = getSupplyWarehouseDockUpdateModuleData();
	const UnsignedInt time = ra3WholeSecondsFrames( d->m_ra3DeliveryTime );	// (81F4C0: trunc(DeliveryTime) x 15)
	ra3NodePhase( 1, time );
	// (as action() reckons a trip's worth)
	const Bool emptyTrip = d->m_ra3DeliveryAmount > 0 && m_boxesStored == 0;
	m_ra3DeliverValue = d->m_ra3DeliveryAmount > 0 ? (Int)(( emptyTrip ? d->m_ra3DeliveryAmountWhenEmpty : d->m_ra3DeliveryAmount ) * d->m_ra3CashMultiplier + 0.5f) : 0;
	m_ra3ValueGiven = 0;
	Object *miner = m_ra3WaitingMiner != INVALID_ID && !m_ra3Loaded ? TheGameLogic->findObjectByID( m_ra3WaitingMiner ) : nullptr;
	if( miner == nullptr )
		return;
	m_ra3DeliveryDocker = miner->getID();
	m_ra3DeliveryEnd = m_ra3NodeEnd;
	ra3StartTurn( miner, time );
}

/// OpenCNC (rules 4, M4 / MR-7) the recent user and its frame (6D4980)
void SupplyWarehouseDockUpdate::ra3NoteRecentUser( ObjectID miner )
{
	m_ra3RecentUser = miner;
	m_ra3RecentFrame = TheGameLogic->getFrame();
}

/// OpenCNC (rules 4, M4 / MR-7; 72CE80, E1: trunc(30 x 15 x G) = 450 frames with G 1) the recent user while it is recent:
/// the object of that id (gone: none), else none
Object *SupplyWarehouseDockUpdate::ra3RecentUser() const
{
	if( m_ra3RecentUser == INVALID_ID || TheGameLogic->getFrame() - m_ra3RecentFrame >= 450 )
		return nullptr;
	return TheGameLogic->findObjectByID( m_ra3RecentUser );
}

/// OpenCNC (rules 4, M4) GGC_RA3_LOCATENODE_OLD=1 (and rules 2 / 3): no recent user written
static Bool ra3RecentUserOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_LOCATENODE_OLD");
	return Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

/// OpenCNC (rules 4, T22C-5 = R39B-28, E3: t22c node 971 loaded 986 for 3 ticks, then 1029, which took the dock bone over it,
/// for 27; 81F620 gives each tick to the bone's miner) GGC_RA3_DOCK_REGISTER_OLD=1 (and rules 2 / 3): the delivery's own miner
static Bool ra3DockRegisterOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DOCK_REGISTER_OLD");
	return Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

void SupplyWarehouseDockUpdate::ra3NodeDeliverStep()
{
	const UnsignedInt time = ra3WholeSecondsFrames( getSupplyWarehouseDockUpdateModuleData()->m_ra3DeliveryTime );
	Object *miner = m_ra3DeliveryDocker != INVALID_ID ? TheGameLogic->findObjectByID( m_ra3DeliveryDocker ) : nullptr;
	// (rules 4, T22C-5) the load to the miner waiting at the dock bone now (the last to take it), not the one it began with
	if( ra3DockRegisterOn() && m_ra3WaitingMiner != INVALID_ID && !m_ra3Loaded && m_ra3WaitingMiner != m_ra3DeliveryDocker )
		miner = TheGameLogic->findObjectByID( m_ra3WaitingMiner );
	AIUpdateInterface *ai = miner ? miner->getAIUpdateInterface() : nullptr;
	SupplyTruckAIInterface *truck = ai ? ai->getSupplyTruckAIInterface() : nullptr;
	// OpenCNC (rules 4, M4 / MR-7; 81F620 -> 6D4980, E1 + E2: each loading frame of a miner on the table) the recent user
	if( miner != nullptr && ra3RecentUserOn() )
		ra3NoteRecentUser( miner->getID() );
	if( truck == nullptr || time == 0 || m_ra3DeliverValue <= 0 )
		return;
	const Int step = m_ra3DeliverValue / (Int)time;
	if( step > 0 )
	{
		truck->ra3AddCargo( step );
		m_ra3ValueGiven += step;
	}
}

static Bool ra3OreNodeNotifyOn()
{
	if( !TheGlobalData || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game() )
		return FALSE;
	const char *v = GGC_LOGIC_ENV("GGC_RA3_ORENODE_NOTIFY_OLD");
	return !( v != nullptr && v[0] == '1' );
}

void SupplyWarehouseDockUpdate::ra3AdvanceGatheredAndNotify( Bool wasEmpty )
{
	if( !ra3OreNodeNotifyOn() )
		return;
	const SupplyWarehouseDockUpdateModuleData *d = getSupplyWarehouseDockUpdateModuleData();
	if( d->m_ra3MaxGatheredValue <= 0 )
		return;
	if( !wasEmpty && d->m_ra3DeliveryAmount > 0 )
		m_ra3GatheredValue += d->m_ra3DeliveryAmount;
	if( d->m_startingBoxesData > 0 && d->m_ra3DeliveryAmount > 0 && m_boxesStored >= 0 && m_boxesStored <= d->m_startingBoxesData )
	{
		const Int fromBoxes = ( d->m_startingBoxesData - m_boxesStored ) * d->m_ra3DeliveryAmount;
		if( fromBoxes > m_ra3GatheredValue )
			m_ra3GatheredValue = fromBoxes > d->m_ra3MaxGatheredValue ? d->m_ra3MaxGatheredValue : fromBoxes;
	}
	// 0x71C990 + 0x6D48F0: state 0 -> LowNotificationEvaEventRef; else state 1 -> DepletedNotificationEvaEventRef + audio
	if( m_ra3NotifyState == 0 )
	{
		const double rem = 1.0 - (double)(UnsignedInt)m_ra3GatheredValue / (double)(UnsignedInt)d->m_ra3MaxGatheredValue;
		if( (double)d->m_ra3LowNotificationPercent >= rem )
		{
			if( TheEva && d->m_ra3LowNotificationEva.isNotEmpty() )
				TheEva->playRA3( d->m_ra3LowNotificationEva );
			m_ra3NotifyState = 1;
		}
	}
	else if( m_ra3NotifyState == 1 )
	{
		if( (UnsignedInt)m_ra3GatheredValue >= (UnsignedInt)d->m_ra3MaxGatheredValue )
		{
			if( TheEva && d->m_ra3DepletedNotificationEva.isNotEmpty() )
				TheEva->playRA3( d->m_ra3DepletedNotificationEva );
			if( TheAudio && d->m_ra3DepletedAudio.isNotEmpty() )
			{
				AudioEventRTS ev( d->m_ra3DepletedAudio );
				ev.setObjectID( getObject()->getID() );
				TheAudio->addAudioEvent( &ev );
			}
			m_ra3NotifyState = 2;
		}
	}
}

void SupplyWarehouseDockUpdate::ra3NodeDeliver()
{
	const SupplyWarehouseDockUpdateModuleData *d = getSupplyWarehouseDockUpdateModuleData();
	const Bool wasEmpty = d->m_ra3DeliveryAmount > 0 && m_boxesStored == 0;
	Object *miner = m_ra3DeliveryDocker != INVALID_ID ? TheGameLogic->findObjectByID( m_ra3DeliveryDocker ) : nullptr;
	// (rules 4, T22C-5) the load to the miner waiting at the dock bone now (the last to take it), not the one it began with
	if( ra3DockRegisterOn() && m_ra3WaitingMiner != INVALID_ID && !m_ra3Loaded && m_ra3WaitingMiner != m_ra3DeliveryDocker )
		miner = TheGameLogic->findObjectByID( m_ra3WaitingMiner );
	if( m_ra3DeliveryDocker != INVALID_ID )
		ra3FinishTurn();
	m_ra3DeliveryDocker = INVALID_ID;
	if( miner == nullptr || miner->getID() != m_ra3WaitingMiner )
	{
		// 0x81F620 -> 0x71C990 runs at end of AI_deliverStep even if the miner left mid-load
		ra3AdvanceGatheredAndNotify( wasEmpty );
		return;
	}
	// (the miner's ore shows: it is no longer docked)
	miner->clearModelConditionState( MODELCONDITION_DOCKING_ACTIVE );
	// (81F620 -> 6D48C0(miner module, 0, 1), E1: loaded) the amounts as action() gives them; one that takes more (action()
	// true) waits for the next delivery
	m_ra3Giving = TRUE;
	const Bool more = action( miner, nullptr );
	m_ra3Giving = FALSE;
	m_ra3ValueGiven = 0;
	if( !more )
		m_ra3Loaded = TRUE;
}

// ------------------------------------------------------------------------------------------------
UpdateSleepTime SupplyWarehouseDockUpdate::update()
{
	UpdateSleepTime result = DockUpdate::update();
	// OpenCNC (Red Alert 3, the miner module): the crane's trip for the next load, shown phase by phase
	if( !ra3NodeDriven() )	// OpenCNC (rules 4, M4: the mine's machine drives the crane then)
	if( hasRA3Crane() && m_ra3DeliveryDocker == INVALID_ID && m_ra3CranePhase >= 2 )
	{
		const SupplyWarehouseDockUpdateModuleData *d = getSupplyWarehouseDockUpdateModuleData();
		const UnsignedInt t = TheGameLogic->getFrame() - m_ra3CraneTripStart;
		Int phase = 0;
		if( t < d->m_ra3MoveToExtractTime )
			phase = 2;
		else if( t < d->m_ra3MoveToExtractTime + d->m_ra3ExtractTime )
			phase = 3;
		else if( t < d->m_ra3MoveToExtractTime + d->m_ra3ExtractTime + d->m_ra3MoveToDeliverTime )
			phase = 4;
		ra3SetCraneCondition( phase );
	}
	return result;
}

Bool SupplyWarehouseDockUpdate::action( Object* docker, Object *drone )
{
	if( !hasSupplies() )
		return FALSE;

	// OpenCNC (Red Alert 3, the miner module): the crane gives the miner on the table its load over DeliveryTime (when
	// it is back over the table with one), the table turning the miner about meanwhile; then the load is the miner's
	// (below) and it drives out
	// OpenCNC (rules 4, M4) the mine's machine drives the crane: its 2003 gives the load (calling this: m_ra3Giving); a miner
	// docked by Generals' machine (GGC_RA3_MINER_OLD=1) waits for it here as 801070's 2009 does
	if( hasRA3Crane() && !m_ra3Giving && ra3NodeDriven() )
	{
		if( m_ra3WaitingMiner != docker->getID() )
			ra3MinerWaits( docker->getID() );
		if( !m_ra3Loaded )
			return TRUE;
		ra3MinerLeaves( docker->getID() );
		return FALSE;
	}
	if( hasRA3Crane() && !m_ra3Giving )
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		if( m_ra3DeliveryDocker != docker->getID() )
		{
			if( now < m_ra3CraneReady || m_ra3DeliveryDocker != INVALID_ID )
				return TRUE;	// (waits for the crane)
			const UnsignedInt time = getSupplyWarehouseDockUpdateModuleData()->m_ra3DeliveryTime;
			m_ra3DeliveryDocker = docker->getID();
			m_ra3DeliveryEnd = now + time;
			ra3SetCraneCondition( 1 );
			ra3StartTurn( docker, time );
			return TRUE;
		}
		// OpenCNC (rules 4, M4 / MR-7) the crane's timeline here (GGC_RA3_ORENODE_OLD=1): each loading frame, the recent user
		if( ra3RecentUserOn() )
			ra3NoteRecentUser( docker->getID() );
		if( now < m_ra3DeliveryEnd )
			return TRUE;
		ra3FinishTurn();
		ra3CraneDelivered();
		// (the miner's ore shows: it is no longer docked)
		docker->clearModelConditionState( MODELCONDITION_DOCKING_ACTIVE );
	}

	// Make sure that the docker is at least reasonably close to the dock.
	// Basically, one bounding diameter of space or less between us.
	Real closeEnoughSqr = sqr(docker->getGeometryInfo().getBoundingCircleRadius()*2);
	Real curDistSqr = ThePartitionManager->getDistanceSquared(docker, getObject(), FROM_BOUNDINGSPHERE_2D);
	if (curDistSqr > closeEnoughSqr) {
		DEBUG_LOG(("Failing dock, dist %f, not close enough(%f).", sqrt(curDistSqr), sqrt(closeEnoughSqr)));
		// Make it twitch a little.
		Coord3D newPos = *docker->getPosition();
		Real range = 0.4*PATHFIND_CELL_SIZE_F;
		newPos.x += GameLogicRandomValue(-range, range);
		newPos.y += GameLogicRandomValue(-range, range);
		docker->setPosition(&newPos);
		return FALSE;  //not close enough.
	}

	// OpenCNC (Red Alert 3, R6.1): a trip's ore, its worth with it (when empty: DeliveryAmountWhenEmpty, the mine stays)
	const SupplyWarehouseDockUpdateModuleData *ra3 = getSupplyWarehouseDockUpdateModuleData();
	Int ra3Value = 0;
	const Bool ra3EmptyTrip = ra3->m_ra3DeliveryAmount > 0 && m_boxesStored == 0;
	if( ra3->m_ra3DeliveryAmount > 0 )
	{
		ra3Value = (Int)(( ra3EmptyTrip ? ra3->m_ra3DeliveryAmountWhenEmpty : ra3->m_ra3DeliveryAmount ) * ra3->m_ra3CashMultiplier + 0.5f);
		if( ra3EmptyTrip )
			++m_boxesStored;	// (none is taken from an empty one)
	}

	--m_boxesStored;// so the docker sees that I am shy by one box (or empty) from within his gainOneBox()

	SupplyTruckAIInterface *ai = docker->getAIUpdateInterface()->getSupplyTruckAIInterface();
	if( ai && ai->gainOneBox( m_boxesStored ) )
	{
		if( ra3Value > 0 )
		{
			// OpenCNC (rules 4, M4; Q36 R36-04, 81F620: the amount / D each frame, the rest at the end, 71C990) when the mine's
			// machine gives it (m_ra3Giving), what its 2003 has given frame by frame is in already
			ai->ra3AddCargo( ra3Value - ( m_ra3Giving ? m_ra3ValueGiven : 0 ) );
			ra3AdvanceGatheredAndNotify( ra3EmptyTrip );
		}
		if( m_boxesStored == 0 && getSupplyWarehouseDockUpdateModuleData()->m_deleteWhenEmpty )
		{
			TheGameLogic->destroyObject( getObject() );
			return FALSE; //Yer done.  And so am I.
		}
		else
		{
			Drawable *draw = getObject()->getDrawable();
			if( draw )
			{
				draw->updateDrawableSupplyStatus( getSupplyWarehouseDockUpdateModuleData()->m_startingBoxesData, m_boxesStored );
			}
		}

		// OpenCNC (Red Alert 3): loaded, off it goes (not another wait for the box that does not fit)
		if( ra3->m_ra3DeliveryAmount > 0 && ai->getNumberBoxes() >= ai->getMaxBoxes() )
			return FALSE;
		return TRUE;
	}
	else
		++m_boxesStored; //take it back, since there was noone to gain the box
  									 //this is important so that I have one less boxes as perceived by the docker when he gains one
	if( ra3EmptyTrip && m_boxesStored > 0 )
		--m_boxesStored;	// (OpenCNC: still empty)


	return FALSE;
}

void SupplyWarehouseDockUpdate::setDockCrippled( Bool setting )
{
	// At this level, Crippling means I kill any activeDocker between enter and exit.
	if( setting )
	{
		if( m_activeDocker != INVALID_ID )
		{
			Object *victim = TheGameLogic->findObjectByID( m_activeDocker );
			if( victim )
			{
				if( m_dockerInside )
				{
					if( !victim->isUsingAirborneLocomotor() )
						victim->kill();
				}
				else
				{
					// Else, he was between Approach and Enter.  Lucky guy.  Tell him to stop, but then
					// remind him that he wants to try again later
					SupplyTruckAIInterface* supplyTruckAI = victim->getAI()->getSupplyTruckAIInterface();
					if( supplyTruckAI )
					{
						victim->getAI()->aiIdle( CMD_FROM_AI );
						supplyTruckAI->setForceWantingState( TRUE );
					}
				}
			}
		}
	}

	DockUpdate::setDockCrippled( setting );
}

void SupplyWarehouseDockUpdate::setCashValue( Int cashValue )
{
	// A script can tell us our set value, and we need to figure out the boxes needed to provide that.
	m_boxesStored = ceil(cashValue / (float)TheGlobalData->m_baseValuePerSupplyBox);
	Drawable *draw = getObject()->getDrawable();
	if( draw )
	{
		draw->updateDrawableSupplyStatus( getSupplyWarehouseDockUpdateModuleData()->m_startingBoxesData, m_boxesStored );
	}
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void SupplyWarehouseDockUpdate::crc( Xfer *xfer )
{

	// extend base class
	DockUpdate::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void SupplyWarehouseDockUpdate::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	// OpenCNC (rules 4, M4) 2: the mine's machine's crane (below), written only when the machine drives it
	// OpenCNC (rules 4, M4 / MR-7) 3: the recent user too, written only when one was (GGC_RA3_LOCATENODE_OLD unset)
	if( xfer->getXferMode() != XFER_CRC && ( m_ra3NodeDriven || m_ra3RecentFrame != 0 ) )
		currentVersion = 2;
	if( xfer->getXferMode() != XFER_CRC && m_ra3RecentFrame != 0 )
		currentVersion = 3;
	if( xfer->getXferMode() != XFER_CRC && ( m_ra3GatheredValue != 0 || m_ra3NotifyState != 0 ) )
		currentVersion = 4;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	DockUpdate::xfer( xfer );

	// boxes stored
	xfer->xferInt( &m_boxesStored );

	// OpenCNC (rules 4, M4) the mine's machine's crane
	if( version >= 2 )
	{
		xfer->xferBool( &m_ra3NodeDriven );
		xfer->xferObjectID( &m_ra3WaitingMiner );
		xfer->xferBool( &m_ra3Loaded );
		xfer->xferUnsignedInt( &m_ra3NodeEnd );
		xfer->xferObjectID( &m_ra3DeliveryDocker );
		xfer->xferUnsignedInt( &m_ra3DeliveryEnd );
		xfer->xferInt( &m_ra3CranePhase );
		xfer->xferInt( &m_ra3DeliverValue );
		xfer->xferInt( &m_ra3ValueGiven );
	}
	// OpenCNC (rules 4, M4 / MR-7) the recent user
	if( version >= 3 )
	{
		xfer->xferObjectID( &m_ra3RecentUser );
		xfer->xferUnsignedInt( &m_ra3RecentFrame );
	}
	if( version >= 4 )
	{
		xfer->xferInt( &m_ra3GatheredValue );
		xfer->xferInt( &m_ra3NotifyState );
	}

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void SupplyWarehouseDockUpdate::loadPostProcess()
{

	// extend base class
	DockUpdate::loadPostProcess();

	// update the drawable supply status
	const SupplyWarehouseDockUpdateModuleData *modData = getSupplyWarehouseDockUpdateModuleData();
	Object *us = getObject();
	Drawable *draw = us->getDrawable();
	if( draw )
		draw->updateDrawableSupplyStatus( modData->m_startingBoxesData, m_boxesStored );

}
