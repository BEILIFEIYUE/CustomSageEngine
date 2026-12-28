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

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/ModelState.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3Eva.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3ModuleCast.h"
#include "GameLogic/Module/RA3OreMinerBehavior.h"
#include "GameLogic/Module/RA3OreNodeBehavior.h"
#include "GameLogic/Module/RA3QueueDockBehavior.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/PartitionManager.h"

//-------------------------------------------------------------------------------------------------
RA3OreNodeBehaviorModuleData::RA3OreNodeBehaviorModuleData()
{
	m_deliveryCondition = MODELCONDITION_INVALID;
	m_returnCondition = MODELCONDITION_INVALID;
	m_extractCondition = MODELCONDITION_INVALID;
	m_moveBackCondition = MODELCONDITION_INVALID;
}

//-------------------------------------------------------------------------------------------------
void RA3OreNodeBehaviorModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	BehaviorModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "StartingBoxes", INI::parseInt, nullptr, offsetof( RA3OreNodeBehaviorModuleData, m_startingBoxesData ) },
		{ "DeliveryAmount", INI::parseInt, nullptr, offsetof( RA3OreNodeBehaviorModuleData, m_deliveryAmount ) },
		{ "DeliveryAmountWhenEmpty", INI::parseInt, nullptr, offsetof( RA3OreNodeBehaviorModuleData, m_deliveryAmountWhenEmpty ) },
		{ "CashMultiplier", INI::parsePercentToReal, nullptr, offsetof( RA3OreNodeBehaviorModuleData, m_cashMultiplier ) },
		{ "ActionTime", INI::parseDurationUnsignedInt, nullptr, offsetof( RA3OreNodeBehaviorModuleData, m_actionTime ) },
		{ "DeliveryTime", INI::parseDurationUnsignedInt, nullptr, offsetof( RA3OreNodeBehaviorModuleData, m_deliveryTime ) },
		{ "MoveToExtractTime", INI::parseDurationUnsignedInt, nullptr, offsetof( RA3OreNodeBehaviorModuleData, m_moveToExtractTime ) },
		{ "ExtractTime", INI::parseDurationUnsignedInt, nullptr, offsetof( RA3OreNodeBehaviorModuleData, m_extractTime ) },
		{ "MoveToDeliverTime", INI::parseDurationUnsignedInt, nullptr, offsetof( RA3OreNodeBehaviorModuleData, m_moveToDeliverTime ) },
		{ "DeliveryCondition", ModelConditionFlags::parseSingleBitFromINI, nullptr, offsetof( RA3OreNodeBehaviorModuleData, m_deliveryCondition ) },
		{ "ReturnCondition", ModelConditionFlags::parseSingleBitFromINI, nullptr, offsetof( RA3OreNodeBehaviorModuleData, m_returnCondition ) },
		{ "ExtractCondition", ModelConditionFlags::parseSingleBitFromINI, nullptr, offsetof( RA3OreNodeBehaviorModuleData, m_extractCondition ) },
		{ "MoveBackCondition", ModelConditionFlags::parseSingleBitFromINI, nullptr, offsetof( RA3OreNodeBehaviorModuleData, m_moveBackCondition ) },
		{ "MaxGatheredValue", INI::parseInt, nullptr, offsetof( RA3OreNodeBehaviorModuleData, m_maxGatheredValue ) },
		{ "LowNotificationPercent", INI::parsePercentToReal, nullptr, offsetof( RA3OreNodeBehaviorModuleData, m_lowNotificationPercent ) },
		{ "LowNotificationEva", INI::parseAsciiString, nullptr, offsetof( RA3OreNodeBehaviorModuleData, m_lowNotificationEva ) },
		{ "DepletedNotificationEva", INI::parseAsciiString, nullptr, offsetof( RA3OreNodeBehaviorModuleData, m_depletedNotificationEva ) },
		{ "DepletedAudio", INI::parseAsciiString, nullptr, offsetof( RA3OreNodeBehaviorModuleData, m_depletedAudio ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3OreNodeBehavior::RA3OreNodeBehavior( Thing *thing, const ModuleData *moduleData )
	: BehaviorModule( thing, moduleData )
{
	m_boxesStored = getRA3OreNodeBehaviorModuleData()->m_startingBoxesData;
}

//-------------------------------------------------------------------------------------------------
RA3OreNodeBehavior::~RA3OreNodeBehavior()
{
}

//-------------------------------------------------------------------------------------------------
RA3OreNodeBehavior *RA3OreNodeBehavior::of( Object *obj )
{
	if ( obj == nullptr )
		return nullptr;
	for ( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
		if ( RA3OreNodeBehavior *b = ra3ModuleAs<RA3OreNodeBehavior>( *m ) )
			return b;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3OreNodeBehavior *RA3OreNodeBehavior::of( const Object *obj )
{
	return of( const_cast<Object *>( obj ) );
}

//-------------------------------------------------------------------------------------------------
const RA3OreNodeBehaviorModuleData *RA3OreNodeBehavior::dataOf( const ThingTemplate *t )
{
	if ( t == nullptr )
		return nullptr;
	const ModuleInfo &mi = t->getBehaviorModuleInfo();
	for ( Int i = 0; i < mi.getCount(); ++i )
		if ( const RA3OreNodeBehaviorModuleData *d = dynamic_cast<const RA3OreNodeBehaviorModuleData *>( mi.getNthData( i ) ) )
			return d;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3OreNodeBehavior::onObjectCreated()
{
	BehaviorModule::onObjectCreated();
	if ( Drawable *draw = getObject()->getDrawable() )
		draw->updateDrawableSupplyStatus( getRA3OreNodeBehaviorModuleData()->m_startingBoxesData, m_boxesStored );
}

//-------------------------------------------------------------------------------------------------
void RA3OreNodeBehavior::setCashValue( Int cashValue )
{
	Int boxes = cashValue / TheGlobalData->m_baseValuePerSupplyBox;
	m_boxesStored = boxes;
	if ( Drawable *draw = getObject()->getDrawable() )
		draw->updateDrawableSupplyStatus( getRA3OreNodeBehaviorModuleData()->m_startingBoxesData, m_boxesStored );
}

//-------------------------------------------------------------------------------------------------
void RA3OreNodeBehavior::setMaxGatheredValue( Int value )
{
	// the trips the maximum is good for, as the data's own (ceil(maximum / a trip's)); those made count
	const Int amount = max( 1, getDeliveryAmount() );
	const auto trips = []( Int maximum, Int a ) { return maximum > 0 ? ( maximum + a - 1 ) / a : 0; };
	const Int made = max( 0, trips( getMaxGatheredValue(), amount ) - m_boxesStored );
	m_maxGathered = max( 0, value );
	m_boxesStored = max( 0, trips( m_maxGathered, amount ) - made );
	if ( Drawable *draw = getObject()->getDrawable() )
		draw->updateDrawableSupplyStatus( getRA3OreNodeBehaviorModuleData()->m_startingBoxesData, m_boxesStored );
}

//-------------------------------------------------------------------------------------------------
void RA3OreNodeBehavior::onDockReached( Object * /*docker*/ )
{
	if ( hasRA3Crane() )
		getObject()->clearModelConditionState( MODELCONDITION_DOCKING_ACTIVE );
}

//-------------------------------------------------------------------------------------------------
void RA3OreNodeBehavior::cancelDock( Object *docker )
{
	if ( hasRA3Crane() && docker && ra3NodeDriven() )
		ra3MinerLeaves( docker->getID() );
	else if ( hasRA3Crane() && docker && docker->getID() == m_deliveryDocker )
		craneDelivered();
}

//-------------------------------------------------------------------------------------------------
void RA3OreNodeBehavior::craneDelivered()
{
	m_deliveryDocker = INVALID_ID;
	const RA3OreNodeBehaviorModuleData *d = getRA3OreNodeBehaviorModuleData();
	m_craneTripStart = TheGameLogic->getFrame();
	m_craneReady = m_craneTripStart + d->m_moveToExtractTime + d->m_extractTime + d->m_moveToDeliverTime;
	setCraneCondition( m_craneReady > m_craneTripStart ? 2 : 0 );
}

//-------------------------------------------------------------------------------------------------
void RA3OreNodeBehavior::setCraneCondition( Int phase )
{
	if ( phase == m_cranePhase )
		return;
	const RA3OreNodeBehaviorModuleData *d = getRA3OreNodeBehaviorModuleData();
	const ModelConditionFlagType flags[5] = { MODELCONDITION_INVALID, d->m_deliveryCondition, d->m_returnCondition,
		d->m_extractCondition, d->m_moveBackCondition };
	ModelConditionFlags clear, set;
	for ( Int i = 1; i < 5; ++i )
		if ( flags[i] != MODELCONDITION_INVALID )
			clear.set( flags[i] );
	if ( phase > 0 && phase < 5 && flags[phase] != MODELCONDITION_INVALID )
	{
		clear.set( flags[phase], 0 );
		set.set( flags[phase] );
	}
	getObject()->clearAndSetModelConditionFlags( clear, set );
	m_cranePhase = phase;
	static const bool log = getenv("GGC_RA3_DOCK_LOG") && getenv("GGC_RA3_DOCK_LOG")[0] == '1';
	if ( log )
		fprintf( stderr, "ra3dock: frame %u %s crane phase %d\n", TheGameLogic->getFrame(),
			getObject()->getTemplate()->getName().str(), phase );
}

//-------------------------------------------------------------------------------------------------
Bool RA3OreNodeBehavior::ra3NodeDriven()
{
	if ( !m_nodeDriven )
		return FALSE;
	AIUpdateInterface *ai = getObject()->getAI();
	StateMachine *machine = ai ? ai->getRootStateMachine() : nullptr;
	const StateID id = machine ? machine->getCurrentStateID() : INVALID_STATE_ID;
	return id >= 2000 && id <= 2004;
}

static Bool ra3OreRecentUserOn();

//-------------------------------------------------------------------------------------------------
/** (81F4C0, 81F620, 7EDEC0, 7EDFC0, 7EDF60 E1) the node knows only that a miner has come; which one it loads is whoever has the dock's
	place 1 then. GGC_RA3_ORE_DOCK_USER_OLD=1 (or the old dock): the node's own note of the miner, as before */
Bool RA3OreNodeBehavior::ra3DockHasMiner()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ORE_DOCK_USER_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !RA3QueueDockBehavior::isOld() && !( old != nullptr && old[0] == '1' );
}

/// the one at the dock, nullptr: nobody, or one that is disabled (it gets nothing then)
Object *RA3OreNodeBehavior::ra3MinerAtDock()
{
	const RA3QueueDockBehavior *dock = RA3QueueDockBehavior::of( getObject() );
	Object *miner = dock != nullptr ? TheGameLogic->findObjectByID( dock->userOf( RA3QueueDockBehavior::PLACE_DOCK ) ) : nullptr;
	return miner != nullptr && !miner->isDisabled() ? miner : nullptr;
}

/// (6D4960) what a load is worth now: less from a node that is empty
Int RA3OreNodeBehavior::ra3LoadWorth() const
{
	const RA3OreNodeBehaviorModuleData *d = getRA3OreNodeBehaviorModuleData();
	if ( d->m_deliveryAmount <= 0 )
		return 0;
	return (Int)( ( m_boxesStored == 0 ? d->m_deliveryAmountWhenEmpty : d->m_deliveryAmount ) * d->m_cashMultiplier + 0.5f );
}

/// (81F620) each frame of the delivery: the whole units of a frame's share
void RA3OreNodeBehavior::ra3LoadStep()
{
	const Int frames = (Int)ra3WholeSecondsFrames( getRA3OreNodeBehaviorModuleData()->m_deliveryTime );
	Object *miner = ra3MinerAtDock();
	if ( miner == nullptr || frames <= 0 )
		return;
	if ( ra3OreRecentUserOn() )
		ra3NoteRecentUser( miner->getID() );
	const Int step = ra3LoadWorth() / frames;
	AIUpdateInterface *ai = miner->getAIUpdateInterface();
	SupplyTruckAIInterface *truck = ai != nullptr ? ai->getSupplyTruckAIInterface() : nullptr;
	if ( truck != nullptr && step > 0 )
	{
		truck->addCargoValue( step );
		m_valueGiven += step;
	}
}

/// (81F620's last frame, 71C990, E1) the miner's load is the whole, also for one that came halfway, another having left; the node is that
/// much poorer with nobody there to have it, too. GGC_RA3_ORE_LAST_LOAD_OLD=1: only what the steps left out, whoever got them, as before
void RA3OreNodeBehavior::ra3LoadDone()
{
	const RA3OreNodeBehaviorModuleData *d = getRA3OreNodeBehaviorModuleData();
	const Bool empty = m_boxesStored == 0;
	const Int left = empty ? 0 : m_boxesStored - 1;
	if ( Object *miner = ra3MinerAtDock() )
	{
		// (81F75F, E1: ahead of the look at the time, 81F78B) it is the recent user in the last frame too. GGC_RA3_ORE_USER_LAST_OLD=1: not
		if ( ra3OreRecentUserOn() && RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_ORE_USER_LAST_OLD") ) )
			ra3NoteRecentUser( miner->getID() );
		AIUpdateInterface *ai = miner->getAIUpdateInterface();
		SupplyTruckAIInterface *truck = ai != nullptr ? ai->getSupplyTruckAIInterface() : nullptr;
		RA3OreMinerBehavior *load = RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_ORE_LAST_LOAD_OLD") ) ? RA3OreMinerBehavior::of( miner ) : nullptr;
		if ( load != nullptr )
			load->setLastLoad( ra3LoadWorth() );
		else if ( truck != nullptr && truck->gainOneBox( left ) && ra3LoadWorth() > m_valueGiven )
			truck->addCargoValue( ra3LoadWorth() - m_valueGiven );
		miner->clearModelConditionState( MODELCONDITION_DOCKING_ACTIVE );
		m_loadedMiner = miner->getID();
	}
	m_valueGiven = 0;
	m_boxesStored = left;
	advanceGatheredAndNotify( empty );
	if ( Drawable *draw = getObject()->getDrawable() )
		draw->updateDrawableSupplyStatus( d->m_startingBoxesData, m_boxesStored );
}

//-------------------------------------------------------------------------------------------------
/// (7EDF30) its load is on
Bool RA3OreNodeBehavior::ra3MinerLoaded( ObjectID miner ) const
{
	return ra3DockHasMiner() ? m_loadedMiner == miner : m_waitingMiner == miner && m_loaded;
}

//-------------------------------------------------------------------------------------------------
void RA3OreNodeBehavior::ra3MinerWaits( ObjectID miner )
{
	m_waitingMiner = miner;
	m_loaded = FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3OreNodeBehavior::ra3MinerLeaves( ObjectID miner )
{
	if ( m_loadedMiner == miner )
		m_loadedMiner = INVALID_ID;
	if ( ra3DockHasMiner() )
		return;		// (7EDF60: that it had come is not taken back)
	if ( m_waitingMiner == miner )
	{
		m_waitingMiner = INVALID_ID;
		m_loaded = FALSE;
	}
	if ( m_deliveryDocker == miner && ra3NodeDriven() )
	{
		if ( RA3QueueDockBehavior *dock = RA3QueueDockBehavior::of( getObject() ) )
			dock->finishTurn();
		m_deliveryDocker = INVALID_ID;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3OreNodeBehavior::ra3NodePhase( Int phase, UnsignedInt frames )
{
	setCraneCondition( phase );
	m_nodeEnd = TheGameLogic->getFrame() + frames;
}

//-------------------------------------------------------------------------------------------------
Bool RA3OreNodeBehavior::ra3NodePhaseDone() const
{
	return TheGameLogic->getFrame() >= m_nodeEnd;
}

//-------------------------------------------------------------------------------------------------
Bool RA3OreNodeBehavior::ra3NodeMinerWaiting()
{
	if ( ra3DockHasMiner() )
	{
		// (7EDFC0) told once, it is forgotten
		const Bool came = m_waitingMiner != INVALID_ID;
		m_waitingMiner = INVALID_ID;
		return came;
	}
	if ( m_waitingMiner == INVALID_ID || m_loaded )
		return FALSE;
	if ( TheGameLogic->findObjectByID( m_waitingMiner ) == nullptr )
	{
		m_waitingMiner = INVALID_ID;
		return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3OreNodeBehavior::ra3NodeStartDelivery()
{
	const RA3OreNodeBehaviorModuleData *d = getRA3OreNodeBehaviorModuleData();
	const UnsignedInt time = ra3WholeSecondsFrames( d->m_deliveryTime );
	ra3NodePhase( 1, time );
	if ( ra3DockHasMiner() )
	{
		m_valueGiven = 0;
		return;
	}
	const Bool emptyTrip = d->m_deliveryAmount > 0 && m_boxesStored == 0;
	m_deliverValue = d->m_deliveryAmount > 0
		? (Int)( ( emptyTrip ? d->m_deliveryAmountWhenEmpty : d->m_deliveryAmount ) * d->m_cashMultiplier + 0.5f ) : 0;
	m_valueGiven = 0;
	Object *miner = m_waitingMiner != INVALID_ID && !m_loaded ? TheGameLogic->findObjectByID( m_waitingMiner ) : nullptr;
	if ( miner == nullptr )
		return;
	m_deliveryDocker = miner->getID();
	m_deliveryEnd = m_nodeEnd;
	if ( RA3QueueDockBehavior *dock = RA3QueueDockBehavior::of( getObject() ) )
		dock->startTurn( miner, time );
}

//-------------------------------------------------------------------------------------------------
void RA3OreNodeBehavior::ra3NoteRecentUser( ObjectID miner )
{
	m_recentUser = miner;
	m_recentFrame = TheGameLogic->getFrame();
}

//-------------------------------------------------------------------------------------------------
Object *RA3OreNodeBehavior::ra3RecentUser() const
{
	if ( m_recentUser == INVALID_ID || TheGameLogic->getFrame() - m_recentFrame >= 450 )
		return nullptr;
	return TheGameLogic->findObjectByID( m_recentUser );
}

//-------------------------------------------------------------------------------------------------
static Bool ra3OreRecentUserOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_LOCATENODE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

static Bool ra3OreDockRegisterOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DOCK_REGISTER_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

/// (81F620 E1) the load goes to the miner that waits, wherever it stands. GGC_RA3_ORE_GIVE_OLD=1: through action(), which moves one that
/// is too far by a random step instead, as before
static Bool ra3OreGiveOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_ORE_GIVE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !( v != nullptr && v[0] == '1' );
}

static Bool ra3OreNotifyOn()
{
	if ( !TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() )
		return FALSE;
	const char *v = GGC_LOGIC_ENV("GGC_RA3_ORENODE_NOTIFY_OLD");
	return !( v != nullptr && v[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
void RA3OreNodeBehavior::ra3NodeDeliverStep()
{
	if ( ra3DockHasMiner() )
	{
		ra3LoadStep();
		return;
	}
	const UnsignedInt time = ra3WholeSecondsFrames( getRA3OreNodeBehaviorModuleData()->m_deliveryTime );
	Object *miner = m_deliveryDocker != INVALID_ID ? TheGameLogic->findObjectByID( m_deliveryDocker ) : nullptr;
	if ( ra3OreDockRegisterOn() && m_waitingMiner != INVALID_ID && !m_loaded && m_waitingMiner != m_deliveryDocker )
		miner = TheGameLogic->findObjectByID( m_waitingMiner );
	AIUpdateInterface *ai = miner ? miner->getAIUpdateInterface() : nullptr;
	SupplyTruckAIInterface *truck = ai ? ai->getSupplyTruckAIInterface() : nullptr;
	if ( miner != nullptr && ra3OreRecentUserOn() )
		ra3NoteRecentUser( miner->getID() );
	if ( truck == nullptr || time == 0 || m_deliverValue <= 0 )
		return;
	const Int step = m_deliverValue / (Int)time;
	if ( step > 0 )
	{
		truck->addCargoValue( step );
		m_valueGiven += step;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3OreNodeBehavior::advanceGatheredAndNotify( Bool wasEmpty )
{
	if ( !ra3OreNotifyOn() )
		return;
	const RA3OreNodeBehaviorModuleData *d = getRA3OreNodeBehaviorModuleData();
	const Int maximum = getMaxGatheredValue();
	if ( maximum <= 0 )
		return;
	if ( !wasEmpty && d->m_deliveryAmount > 0 )
		m_gatheredValue += d->m_deliveryAmount;
	if ( m_maxGathered < 0 && d->m_startingBoxesData > 0 && d->m_deliveryAmount > 0 && m_boxesStored >= 0 && m_boxesStored <= d->m_startingBoxesData )
	{
		const Int fromBoxes = ( d->m_startingBoxesData - m_boxesStored ) * d->m_deliveryAmount;
		if ( fromBoxes > m_gatheredValue )
			m_gatheredValue = fromBoxes > maximum ? maximum : fromBoxes;
	}
	// (71CA13, 71CA91, E1) both are said with the node's place. GGC_RA3_ORE_SAID_AT_OLD=1 (sound only): with none, as before
	const Coord3D *saidAt = RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_ORE_SAID_AT_OLD") ) ? getObject()->getPosition() : nullptr;
	if ( m_notifyState == 0 )
	{
		const double rem = 1.0 - (double)(UnsignedInt)m_gatheredValue / (double)(UnsignedInt)maximum;
		if ( (double)d->m_lowNotificationPercent >= rem )
		{
			if ( TheEva && d->m_lowNotificationEva.isNotEmpty() )
				RA3Eva::get()->playRA3( d->m_lowNotificationEva, saidAt );
			m_notifyState = 1;
		}
	}
	else if ( m_notifyState == 1 )
	{
		if ( (UnsignedInt)m_gatheredValue >= (UnsignedInt)maximum )
		{
			if ( TheEva && d->m_depletedNotificationEva.isNotEmpty() )
				RA3Eva::get()->playRA3( d->m_depletedNotificationEva, saidAt );
			if ( TheAudio && d->m_depletedAudio.isNotEmpty() )
			{
				AudioEventRTS ev( d->m_depletedAudio );
				ev.setObjectID( getObject()->getID() );
				TheAudio->addAudioEvent( &ev );
			}
			m_notifyState = 2;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3OreNodeBehavior::ra3NodeDeliver()
{
	if ( ra3DockHasMiner() )
	{
		ra3LoadDone();
		return;
	}
	const RA3OreNodeBehaviorModuleData *d = getRA3OreNodeBehaviorModuleData();
	const Bool wasEmpty = d->m_deliveryAmount > 0 && m_boxesStored == 0;
	Object *miner = m_deliveryDocker != INVALID_ID ? TheGameLogic->findObjectByID( m_deliveryDocker ) : nullptr;
	if ( ra3OreDockRegisterOn() && m_waitingMiner != INVALID_ID && !m_loaded && m_waitingMiner != m_deliveryDocker )
		miner = TheGameLogic->findObjectByID( m_waitingMiner );
	RA3QueueDockBehavior *dock = RA3QueueDockBehavior::of( getObject() );
	if ( m_deliveryDocker != INVALID_ID && dock != nullptr )
		dock->finishTurn();
	m_deliveryDocker = INVALID_ID;
	if ( miner == nullptr || miner->getID() != m_waitingMiner )
	{
		advanceGatheredAndNotify( wasEmpty );
		return;
	}
	miner->clearModelConditionState( MODELCONDITION_DOCKING_ACTIVE );
	m_giving = TRUE;
	const Bool more = ra3OreGiveOn() ? ra3GiveLoad( miner ) : action( miner, dock );
	m_giving = FALSE;
	m_valueGiven = 0;
	if ( !more )
		m_loaded = TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (81F620's last frame, 71C990 E1) the miner's load is made up to the whole amount, what the steps left out of it included. An empty node
	still gives, its smaller amount, and stays empty. TRUE: the miner takes more */
Bool RA3OreNodeBehavior::ra3GiveLoad( Object *miner )
{
	const RA3OreNodeBehaviorModuleData *d = getRA3OreNodeBehaviorModuleData();
	AIUpdateInterface *ai = miner->getAIUpdateInterface();
	SupplyTruckAIInterface *truck = ai != nullptr ? ai->getSupplyTruckAIInterface() : nullptr;
	if ( truck == nullptr || !hasSupplies() )
		return FALSE;

	const Bool priced = d->m_deliveryAmount > 0;
	const Bool empty = priced && m_boxesStored == 0;
	const Int left = empty ? 0 : m_boxesStored - 1;
	if ( !truck->gainOneBox( left ) )
		return FALSE;
	m_boxesStored = left;

	if ( priced )
	{
		const Int worth = (Int)( ( empty ? d->m_deliveryAmountWhenEmpty : d->m_deliveryAmount ) * d->m_cashMultiplier + 0.5f );
		if ( worth > 0 )
		{
			truck->addCargoValue( worth - m_valueGiven );
			advanceGatheredAndNotify( empty );
		}
	}
	if ( Drawable *draw = getObject()->getDrawable() )
		draw->updateDrawableSupplyStatus( d->m_startingBoxesData, m_boxesStored );
	return !priced || truck->getNumberBoxes() < truck->getMaxBoxes();
}

//-------------------------------------------------------------------------------------------------
void RA3OreNodeBehavior::tickLegacyCrane()
{
	if ( ra3NodeDriven() )
		return;
	if ( hasRA3Crane() && m_deliveryDocker == INVALID_ID && m_cranePhase >= 2 )
	{
		const RA3OreNodeBehaviorModuleData *d = getRA3OreNodeBehaviorModuleData();
		const UnsignedInt t = TheGameLogic->getFrame() - m_craneTripStart;
		Int phase = 0;
		if ( t < d->m_moveToExtractTime )
			phase = 2;
		else if ( t < d->m_moveToExtractTime + d->m_extractTime )
			phase = 3;
		else if ( t < d->m_moveToExtractTime + d->m_extractTime + d->m_moveToDeliverTime )
			phase = 4;
		setCraneCondition( phase );
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3OreNodeBehavior::action( Object *docker, RA3QueueDockBehavior *dock )
{
	if ( !hasSupplies() )
		return FALSE;

	if ( hasRA3Crane() && !m_giving && ra3NodeDriven() )
	{
		if ( m_waitingMiner != docker->getID() )
			ra3MinerWaits( docker->getID() );
		if ( !m_loaded )
			return TRUE;
		ra3MinerLeaves( docker->getID() );
		return FALSE;
	}
	if ( hasRA3Crane() && !m_giving )
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		if ( m_deliveryDocker != docker->getID() )
		{
			if ( now < m_craneReady || m_deliveryDocker != INVALID_ID )
				return TRUE;
			const UnsignedInt time = getRA3OreNodeBehaviorModuleData()->m_deliveryTime;
			m_deliveryDocker = docker->getID();
			m_deliveryEnd = now + time;
			setCraneCondition( 1 );
			if ( dock != nullptr )
				dock->startTurn( docker, time );
			return TRUE;
		}
		if ( ra3OreRecentUserOn() )
			ra3NoteRecentUser( docker->getID() );
		if ( now < m_deliveryEnd )
			return TRUE;
		if ( dock != nullptr )
			dock->finishTurn();
		craneDelivered();
		docker->clearModelConditionState( MODELCONDITION_DOCKING_ACTIVE );
	}

	const Real closeEnoughSqr = sqr( docker->getGeometryInfo().getBoundingCircleRadius() * 2 );
	const Real curDistSqr = ThePartitionManager->getDistanceSquared( docker, getObject(), FROM_BOUNDINGSPHERE_2D );
	if ( curDistSqr > closeEnoughSqr )
	{
		Coord3D newPos = *docker->getPosition();
		const Real range = 0.4f * PATHFIND_CELL_SIZE_F;
		newPos.x += GameLogicRandomValue( -range, range );
		newPos.y += GameLogicRandomValue( -range, range );
		docker->setPosition( &newPos );
		return FALSE;
	}

	const RA3OreNodeBehaviorModuleData *d = getRA3OreNodeBehaviorModuleData();
	Int ra3Value = 0;
	const Bool emptyTrip = d->m_deliveryAmount > 0 && m_boxesStored == 0;
	if ( d->m_deliveryAmount > 0 )
	{
		ra3Value = (Int)( ( emptyTrip ? d->m_deliveryAmountWhenEmpty : d->m_deliveryAmount ) * d->m_cashMultiplier + 0.5f );
		if ( emptyTrip )
			++m_boxesStored;
	}

	--m_boxesStored;

	SupplyTruckAIInterface *ai = docker->getAIUpdateInterface() ? docker->getAIUpdateInterface()->getSupplyTruckAIInterface() : nullptr;
	if ( ai && ai->gainOneBox( m_boxesStored ) )
	{
		if ( ra3Value > 0 )
		{
			ai->addCargoValue( ra3Value - ( m_giving ? m_valueGiven : 0 ) );
			advanceGatheredAndNotify( emptyTrip );
		}
		if ( Drawable *draw = getObject()->getDrawable() )
			draw->updateDrawableSupplyStatus( d->m_startingBoxesData, m_boxesStored );

		if ( d->m_deliveryAmount > 0 && ai->getNumberBoxes() >= ai->getMaxBoxes() )
			return FALSE;
		return TRUE;
	}
	else
	{
		++m_boxesStored;
	}
	if ( emptyTrip && m_boxesStored > 0 )
		--m_boxesStored;

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3OreNodeBehavior::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3OreNodeBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	if ( xfer->getXferMode() != XFER_CRC && ( m_nodeDriven || m_recentFrame != 0 ) )
		currentVersion = 2;
	if ( xfer->getXferMode() != XFER_CRC && m_recentFrame != 0 )
		currentVersion = 3;
	if ( xfer->getXferMode() != XFER_CRC && ( m_gatheredValue != 0 || m_notifyState != 0 ) )
		currentVersion = 4;
	if ( xfer->getXferMode() != XFER_CRC && m_maxGathered >= 0 )
		currentVersion = 5;
	if ( xfer->getXferMode() != XFER_CRC && m_loadedMiner != INVALID_ID )
		currentVersion = 6;
	if ( xfer->getXferMode() == XFER_LOAD )		// (what is saved says which it is; this one is still new)
		currentVersion = 6;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	BehaviorModule::xfer( xfer );
	xfer->xferInt( &m_boxesStored );

	if ( version >= 2 )
	{
		xfer->xferBool( &m_nodeDriven );
		xfer->xferObjectID( &m_waitingMiner );
		xfer->xferBool( &m_loaded );
		xfer->xferUnsignedInt( &m_nodeEnd );
		xfer->xferObjectID( &m_deliveryDocker );
		xfer->xferUnsignedInt( &m_deliveryEnd );
		xfer->xferInt( &m_cranePhase );
		xfer->xferInt( &m_deliverValue );
		xfer->xferInt( &m_valueGiven );
	}
	if ( version >= 3 )
	{
		xfer->xferObjectID( &m_recentUser );
		xfer->xferUnsignedInt( &m_recentFrame );
	}
	if ( version >= 4 )
	{
		xfer->xferInt( &m_gatheredValue );
		xfer->xferInt( &m_notifyState );
	}
	if ( version >= 5 )
		xfer->xferInt( &m_maxGathered );
	if ( version >= 6 )
		xfer->xferObjectID( &m_loadedMiner );
}

//-------------------------------------------------------------------------------------------------
void RA3OreNodeBehavior::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
	if ( Drawable *draw = getObject()->getDrawable() )
		draw->updateDrawableSupplyStatus( getRA3OreNodeBehaviorModuleData()->m_startingBoxesData, m_boxesStored );
}
