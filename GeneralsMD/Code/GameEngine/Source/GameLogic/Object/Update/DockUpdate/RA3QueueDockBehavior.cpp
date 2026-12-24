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

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/PerfStats.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/ResourceGatheringManager.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AssistedPlacementBehavior.h"
#include "GameLogic/Module/RA3AssistedPlacementInfoBehavior.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3OreMinerBehavior.h"
#include "GameLogic/Module/RA3OreNodeBehavior.h"
#include "GameLogic/Module/RA3QueueDockBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"

#include <stdio.h>

namespace
{

enum
{
	RA3_DEFAULT_APPROACH_VECTOR_SIZE = 10,
	RA3_DYNAMIC_APPROACH_VECTOR_FLAG = -1,
	RA3_MAX_QUEUE_BONES = 28
};

Bool queueDockBonesOn()
{
	if ( !TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() )
		return FALSE;
	const char *v = GGC_LOGIC_ENV("GGC_RA3_QUEUEDOCK_BONES_OLD");
	return !( v != nullptr && v[0] == '1' );
}

void queueDockLog( const Object *dock, const char *what, const Object *docker )
{
	static const bool log = getenv("GGC_RA3_DOCK_LOG") && getenv("GGC_RA3_DOCK_LOG")[0] == '1';
	if ( log && dock && docker )
		fprintf( stderr, "ra3dock: frame %u %s: %s (id %u) %s at %.0f,%.0f facing %.0f\n", TheGameLogic->getFrame(),
			dock->getTemplate()->getName().str(), docker->getTemplate()->getName().str(), (unsigned)docker->getID(), what,
			docker->getPosition()->x, docker->getPosition()->y, docker->getOrientation() * 180.0f / PI );
}

} // namespace

//-------------------------------------------------------------------------------------------------
RA3QueueDockBehaviorModuleData::RA3QueueDockBehaviorModuleData()
{
	m_numberApproachPositionsData = 5;
	m_isAllowPassthrough = FALSE;
	m_queueBonePrefix = "DockWaiting";
	m_dockingCondition = MODELCONDITION_INVALID;
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehaviorModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	UpdateModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "NumberApproachPositions", INI::parseInt, nullptr, offsetof( RA3QueueDockBehaviorModuleData, m_numberApproachPositionsData ) },
		{ "AllowsPassthrough", INI::parseBool, nullptr, offsetof( RA3QueueDockBehaviorModuleData, m_isAllowPassthrough ) },
		{ "ApproachBonePrefix", INI::parseAsciiString, nullptr, offsetof( RA3QueueDockBehaviorModuleData, m_queueBonePrefix ) },
		{ "QueueBonePrefix", INI::parseAsciiString, nullptr, offsetof( RA3QueueDockBehaviorModuleData, m_queueBonePrefix ) },
		{ "TurnTableBoneName", INI::parseAsciiString, nullptr, offsetof( RA3QueueDockBehaviorModuleData, m_turnTableBone ) },
		{ "DockStartBoneName", INI::parseAsciiString, nullptr, offsetof( RA3QueueDockBehaviorModuleData, m_dockStartBone ) },
		{ "DockActionBoneName", INI::parseAsciiString, nullptr, offsetof( RA3QueueDockBehaviorModuleData, m_dockActionBone ) },
		{ "DockEndBoneName", INI::parseAsciiString, nullptr, offsetof( RA3QueueDockBehaviorModuleData, m_dockEndBone ) },
		{ "DockingAnimation", ModelConditionFlags::parseSingleBitFromINI, nullptr, offsetof( RA3QueueDockBehaviorModuleData, m_dockingCondition ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3QueueDockBehavior::RA3QueueDockBehavior( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	const RA3QueueDockBehaviorModuleData *md = getRA3QueueDockBehaviorModuleData();
	m_enterPosition.zero();
	m_dockPosition.zero();
	m_exitPosition.zero();
	m_turnFromPos.zero();
	m_numberApproachPositions = md->m_numberApproachPositionsData;
	const Int initSize = ( m_numberApproachPositions != RA3_DYNAMIC_APPROACH_VECTOR_FLAG )
		? m_numberApproachPositions : RA3_DEFAULT_APPROACH_VECTOR_SIZE;
	m_approachPositions.resize( initSize );
	m_approachPositionOwners.resize( initSize, INVALID_ID );
	m_approachPositionReached.resize( initSize, FALSE );
	for ( size_t i = 0; i < m_approachPositions.size(); ++i )
		m_approachPositions[i].zero();
}

//-------------------------------------------------------------------------------------------------
RA3QueueDockBehavior::~RA3QueueDockBehavior()
{
}

//-------------------------------------------------------------------------------------------------
RA3QueueDockBehavior *RA3QueueDockBehavior::of( Object *obj )
{
	if ( obj == nullptr )
		return nullptr;
	for ( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
		if ( RA3QueueDockBehavior *b = dynamic_cast<RA3QueueDockBehavior *>( *m ) )
			return b;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3QueueDockBehavior *RA3QueueDockBehavior::of( const Object *obj )
{
	return of( const_cast<Object *>( obj ) );
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::onObjectCreated()
{
	if ( !m_positionsLoaded && queueDockBonesOn() )
		loadDockPositions();
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::onCreate()
{
	if ( RA3OreNodeBehavior::of( getObject() ) == nullptr || ThePlayerList == nullptr )
		return;
	for ( Int playerIndex = ThePlayerList->getPlayerCount() - 1; playerIndex >= 0; --playerIndex )
	{
		Player *currentPlayer = ThePlayerList->getNthPlayer( playerIndex );
		if ( currentPlayer == nullptr )
			continue;
		if ( ResourceGatheringManager *manager = currentPlayer->getResourceGatheringManager() )
			manager->addSupplyWarehouse( getObject() );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::onBuildComplete()
{
	if ( !m_needToRunOnBuildComplete )
		return;
	m_needToRunOnBuildComplete = FALSE;
	if ( RA3OreNodeBehavior::of( getObject() ) != nullptr || ThePlayerList == nullptr )
		return;
	for ( Int playerIndex = ThePlayerList->getPlayerCount() - 1; playerIndex >= 0; --playerIndex )
	{
		Player *currentPlayer = ThePlayerList->getNthPlayer( playerIndex );
		if ( currentPlayer == nullptr )
			continue;
		if ( ResourceGatheringManager *manager = currentPlayer->getResourceGatheringManager() )
			manager->addSupplyCenter( getObject() );
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3QueueDockBehavior::claimDock( Object const *docker )
{
	if ( m_activeDocker == INVALID_ID && !m_dockCrippled )
		m_activeDocker = docker->getID();
	return m_activeDocker == docker->getID();
}

//-------------------------------------------------------------------------------------------------
Bool RA3QueueDockBehavior::lineHeadFree( const Object *docker ) const
{
	const ObjectID id = docker->getID();
	const size_t n = m_approachPositionOwners.size();
	if ( n == 0 )
		return FALSE;
	for ( size_t k = 1; k < n; ++k )
		if ( m_approachPositionOwners[k] == id )
			return FALSE;
	if ( m_approachPositionOwners[0] == id )
		return TRUE;
	if ( m_approachPositionOwners[0] != INVALID_ID )
		return FALSE;
	return n == 1 || m_approachPositionOwners[1] == INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
Bool RA3QueueDockBehavior::dockFreeFor( const Object *docker ) const
{
	return !m_dockCrippled && ( m_activeDocker == INVALID_ID || m_activeDocker == docker->getID() );
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::takeDock( const Object *docker )
{
	if ( !m_dockCrippled )
		m_activeDocker = docker->getID();
}

//-------------------------------------------------------------------------------------------------
Bool RA3QueueDockBehavior::getPlacementOffset( Coord3D &offset ) const
{
	if ( const RA3AssistedPlacementInfoBehaviorModuleData *info = RA3AssistedPlacementInfoBehavior::dataOf( getObject()->getTemplate() ) )
	{
		offset = info->m_suggestedOffset;
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3QueueDockBehavior::hasAssistedPlacement() const
{
	return RA3AssistedPlacementBehavior::dataOf( getObject()->getTemplate() ) != nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3QueueDockBehavior::isClearToApproach( Object const *docker ) const
{
	if ( !m_positionsLoaded && queueDockBonesOn() )
		const_cast<RA3QueueDockBehavior *>( this )->loadDockPositions();
	if ( m_numberApproachPositions == RA3_DYNAMIC_APPROACH_VECTOR_FLAG )
		return TRUE;
	const ObjectID dockerID = docker->getID();
	for ( size_t i = 0; i < m_approachPositionOwners.size(); ++i )
		if ( m_approachPositionOwners[i] == INVALID_ID || m_approachPositionOwners[i] == dockerID )
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3QueueDockBehavior::reserveApproachPosition( Object *docker, Coord3D *position, Int *index )
{
	if ( !m_positionsLoaded )
		loadDockPositions();
	if ( position == nullptr )
		return FALSE;
	const ObjectID dockerID = docker->getID();
	Int positionIndex = 0;
	for ( ; positionIndex < (Int)m_approachPositionOwners.size(); ++positionIndex )
	{
		if ( m_approachPositionOwners[positionIndex] == dockerID )
		{
			*position = computeApproachPosition( positionIndex, docker );
			*index = positionIndex;
			approachStraightIn( docker, positionIndex, position );
			return TRUE;
		}
		if ( m_approachPositionOwners[positionIndex] == INVALID_ID )
		{
			m_approachPositionOwners[positionIndex] = dockerID;
			*position = computeApproachPosition( positionIndex, docker );
			*index = positionIndex;
			approachStraightIn( docker, positionIndex, position );
			return TRUE;
		}
	}
	if ( m_numberApproachPositions == RA3_DYNAMIC_APPROACH_VECTOR_FLAG )
	{
		Coord3D zero;
		zero.zero();
		m_approachPositions.push_back( zero );
		m_approachPositionOwners.push_back( INVALID_ID );
		m_approachPositionReached.push_back( FALSE );
		loadDockPositions();
		positionIndex = (Int)m_approachPositionOwners.size() - 1;
		m_approachPositionOwners[positionIndex] = dockerID;
		*position = computeApproachPosition( positionIndex, docker );
		*index = positionIndex;
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3QueueDockBehavior::advanceApproachPosition( Object *docker, Coord3D *position, Int *index )
{
	if ( !m_positionsLoaded )
		loadDockPositions();
	if ( position == nullptr || *index <= 0 || m_approachPositionOwners[( *index ) - 1] != INVALID_ID )
		return FALSE;
	const Int hisIndex = *index;
	const Int previousIndex = hisIndex - 1;
	m_approachPositionOwners[previousIndex] = docker->getID();
	m_approachPositionReached[previousIndex] = FALSE;
	m_approachPositionOwners[hisIndex] = INVALID_ID;
	m_approachPositionReached[hisIndex] = FALSE;
	*position = computeApproachPosition( previousIndex, docker );
	*index = previousIndex;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3QueueDockBehavior::isClearToEnter( Object const *docker ) const
{
	return docker->getID() == m_activeDocker;
}

//-------------------------------------------------------------------------------------------------
Bool RA3QueueDockBehavior::isClearToAdvance( Object const *docker, Int dockerIndex ) const
{
	if ( dockerIndex <= 0 || dockerIndex >= (Int)m_approachPositionOwners.size() )
		return FALSE;
	return docker->getID() == m_approachPositionOwners[dockerIndex]
		&& m_approachPositionReached[dockerIndex]
		&& m_approachPositionOwners[dockerIndex - 1] == INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::getEnterPosition( Object *docker, Coord3D *position )
{
	if ( !m_positionsLoaded )
		loadDockPositions();
	if ( position == nullptr )
		return;
	Coord3D zero;
	zero.zero();
	if ( m_enterPosition == zero )
	{
		*position = docker->isUsingAirborneLocomotor() ? *getObject()->getPosition() : *docker->getPosition();
		return;
	}
	getObject()->convertBonePosToWorldPos( &m_enterPosition, nullptr, position, nullptr );
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::getDockPosition( Object *docker, Coord3D *position )
{
	if ( !m_positionsLoaded )
		loadDockPositions();
	if ( position == nullptr )
		return;
	Coord3D zero;
	zero.zero();
	if ( ( queueDockBonesOn() ? m_dockPosition : m_enterPosition ) == zero )
	{
		*position = *docker->getPosition();
		return;
	}
	getObject()->convertBonePosToWorldPos( &m_dockPosition, nullptr, position, nullptr );
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::getExitPosition( Object *docker, Coord3D *position )
{
	if ( !m_positionsLoaded )
		loadDockPositions();
	if ( position == nullptr )
		return;
	Coord3D zero;
	zero.zero();
	if ( ( queueDockBonesOn() ? m_exitPosition : m_enterPosition ) == zero )
	{
		*position = *docker->getPosition();
		return;
	}
	getObject()->convertBonePosToWorldPos( &m_exitPosition, nullptr, position, nullptr );
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::onApproachReached( Object *docker )
{
	if ( hasTurnTable() )
		queueDockLog( getObject(), "reached its waiting place", docker );
	const ObjectID dockerID = docker->getID();
	for ( size_t i = 0; i < m_approachPositionOwners.size(); ++i )
	{
		if ( m_approachPositionOwners[i] == dockerID )
		{
			m_approachPositionReached[i] = TRUE;
			return;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::onEnterReached( Object *docker )
{
	if ( hasTurnTable() )
		queueDockLog( getObject(), "reached the entry", docker );
	if ( !queueDockBonesOn() )
	{
		Object *me = getObject();
		me->clearAndSetModelConditionFlags( MAKE_MODELCONDITION_MASK( MODELCONDITION_DOCKING_ENDING ),
			MAKE_MODELCONDITION_MASK2( MODELCONDITION_DOCKING_BEGINNING, MODELCONDITION_DOCKING ) );
		docker->clearAndSetModelConditionFlags( MAKE_MODELCONDITION_MASK( MODELCONDITION_DOCKING_ENDING ),
			MAKE_MODELCONDITION_MASK2( MODELCONDITION_DOCKING_BEGINNING, MODELCONDITION_DOCKING ) );
	}
	m_dockerInside = TRUE;
	const ObjectID dockerID = docker->getID();
	for ( size_t i = 0; i < m_approachPositionOwners.size(); ++i )
	{
		if ( m_approachPositionOwners[i] == dockerID )
		{
			m_approachPositionOwners[i] = INVALID_ID;
			m_approachPositionReached[i] = FALSE;
			return;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::onDockReached( Object *docker )
{
	if ( hasTurnTable() )
		queueDockLog( getObject(), "reached the dock", docker );
	if ( !queueDockBonesOn() )
	{
		Object *me = getObject();
		me->clearAndSetModelConditionState( MODELCONDITION_DOCKING_BEGINNING, MODELCONDITION_DOCKING_ACTIVE );
		docker->clearAndSetModelConditionState( MODELCONDITION_DOCKING_BEGINNING, MODELCONDITION_DOCKING_ACTIVE );
	}
	if ( RA3OreNodeBehavior *node = RA3OreNodeBehavior::of( getObject() ) )
	{
		node->onDockReached( docker );
		return;
	}
	const UnsignedInt delay = ( docker && docker->getAI() && docker->getAI()->getSupplyTruckAIInterface() )
		? docker->getAI()->getSupplyTruckAIInterface()->getActionDelayForDock( getObject() ) : 0;
	if ( hasTurnTable() && docker && delay > 0 )
		startTurn( docker, delay );
	const RA3QueueDockBehaviorModuleData *md = getRA3QueueDockBehaviorModuleData();
	if ( queueDockBonesOn() && md->m_dockingCondition != MODELCONDITION_INVALID && delay > 0 )
		RA3WeaponStatuses::setTimedCondition( getObject(), md->m_dockingCondition, TheGameLogic->getFrame() + delay );
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::onExitReached( Object *docker )
{
	if ( hasTurnTable() )
		queueDockLog( getObject(), "reached the exit", docker );
	if ( !queueDockBonesOn() )
	{
		Object *me = getObject();
		me->clearAndSetModelConditionFlags( MAKE_MODELCONDITION_MASK2( MODELCONDITION_DOCKING_ACTIVE, MODELCONDITION_DOCKING ),
			MAKE_MODELCONDITION_MASK( MODELCONDITION_DOCKING_ENDING ) );
		docker->clearAndSetModelConditionFlags( MAKE_MODELCONDITION_MASK2( MODELCONDITION_DOCKING_ACTIVE, MODELCONDITION_DOCKING ),
			MAKE_MODELCONDITION_MASK( MODELCONDITION_DOCKING_ENDING ) );
	}
	m_dockerInside = FALSE;
	if ( docker->getID() == m_activeDocker )
		m_activeDocker = INVALID_ID;
	else if ( isDockOpen() )
		DEBUG_CRASH(( "Fiddle. Someone said goodbye to a dock when the dock didn't think it was talking to that someone." ));
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::cancelDock( Object *docker )
{
	if ( RA3OreNodeBehavior *node = RA3OreNodeBehavior::of( getObject() ) )
		node->cancelDock( docker );
	const ObjectID dockerID = docker->getID();
	for ( size_t i = 0; i < m_approachPositionOwners.size(); ++i )
	{
		if ( m_approachPositionOwners[i] == dockerID )
		{
			m_approachPositionOwners[i] = INVALID_ID;
			m_approachPositionReached[i] = FALSE;
		}
	}
	if ( m_turnDocker == dockerID )
		finishTurn();
	if ( m_activeDocker == dockerID )
	{
		Object *dockingObject = TheGameLogic->findObjectByID( m_activeDocker );
		m_activeDocker = INVALID_ID;
		m_dockerInside = FALSE;
		ModelConditionFlags clear;
		clear.set( MODELCONDITION_DOCKING_ENDING );
		clear.set( MODELCONDITION_DOCKING_BEGINNING );
		clear.set( MODELCONDITION_DOCKING_ACTIVE );
		clear.set( MODELCONDITION_DOCKING );
		getObject()->clearModelConditionFlags( clear );
		if ( dockingObject )
			dockingObject->clearModelConditionFlags( clear );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::setDockCrippled( Bool setting )
{
	if ( RA3OreNodeBehavior::of( getObject() ) != nullptr )
	{
		if ( setting && m_activeDocker != INVALID_ID )
		{
			if ( Object *victim = TheGameLogic->findObjectByID( m_activeDocker ) )
			{
				if ( m_dockerInside )
					victim->kill();
				else
				{
					cancelDock( victim );
					if ( victim->getAIUpdateInterface() )
						victim->getAIUpdateInterface()->aiIdle( CMD_FROM_AI );
				}
			}
		}
	}
	m_dockCrippled = setting;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3QueueDockBehavior::update()
{
	if ( m_turnDocker != INVALID_ID )
		updateTurn();
	if ( m_activeDocker == INVALID_ID && !m_dockCrippled )
	{
		for ( size_t i = 0; i < m_approachPositionReached.size(); ++i )
		{
			if ( m_approachPositionReached[i] )
			{
				m_activeDocker = m_approachPositionOwners[i];
				break;
			}
		}
	}
	if ( RA3OreNodeBehavior *node = RA3OreNodeBehavior::of( getObject() ) )
		node->tickLegacyCrane();
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::approachStraightIn( Object *docker, Int positionIndex, Coord3D *position )
{
	if ( positionIndex == 0 && hasTurnTable() && m_activeDocker == INVALID_ID && !m_dockCrippled )
		getEnterPosition( docker, position );
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::startTurn( Object *docker, UnsignedInt frames )
{
	if ( !docker || !hasTurnTable() )
		return;
	if ( m_turnDocker != INVALID_ID )
		finishTurn();
	m_turnDocker = docker->getID();
	m_turnStart = TheGameLogic->getFrame();
	m_turnEnd = m_turnStart + frames;
	m_turnFrom = docker->getOrientation();
	m_turnFromPos = *docker->getPosition();
	Real by = normalizeAngle( getObject()->getOrientation() - m_turnFrom );
	if ( by < -0.5f * PI )
		by += 2.0f * PI;
	m_turnBy = by;
	static const bool log = getenv("GGC_RA3_DOCK_LOG") && getenv("GGC_RA3_DOCK_LOG")[0] == '1';
	if ( log )
		fprintf( stderr, "ra3dock: frame %u %s turns %s %u from facing %.1f by %.1f (dock facing %.1f) at %.0f,%.0f\n",
			m_turnStart, getObject()->getTemplate()->getName().str(), docker->getTemplate()->getName().str(), frames,
			m_turnFrom * 180.0f / PI, by * 180.0f / PI, getObject()->getOrientation() * 180.0f / PI,
			m_turnFromPos.x, m_turnFromPos.y );
	if ( frames == 0 )
		finishTurn();
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::updateTurn()
{
	Object *docker = TheGameLogic->findObjectByID( m_turnDocker );
	if ( !docker || docker->isEffectivelyDead() || TheGameLogic->getFrame() >= m_turnEnd )
	{
		finishTurn();
		return;
	}
	const Real p = (Real)( TheGameLogic->getFrame() - m_turnStart ) / (Real)( m_turnEnd - m_turnStart );
	Coord3D middle;
	getDockPosition( docker, &middle );
	Coord3D pos = m_turnFromPos;
	pos.x += ( middle.x - pos.x ) * p;
	pos.y += ( middle.y - pos.y ) * p;
	docker->setPosition( &pos );
	docker->setOrientation( normalizeAngle( m_turnFrom + m_turnBy * p ) );
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::finishTurn()
{
	if ( m_turnDocker == INVALID_ID )
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	Real p = 1.0f;
	if ( now < m_turnEnd && m_turnEnd > m_turnStart )
		p = (Real)( now - m_turnStart ) / (Real)( m_turnEnd - m_turnStart );
	Object *docker = TheGameLogic->findObjectByID( m_turnDocker );
	if ( docker && !docker->isEffectivelyDead() && p >= 1.0f )
	{
		Coord3D middle;
		getDockPosition( docker, &middle );
		middle.z = docker->getPosition()->z;
		docker->setPosition( &middle );
		docker->setOrientation( normalizeAngle( m_turnFrom + m_turnBy ) );
	}
	const Bool tableReset = RA3Pathfinder::ra3Rules4Game() &&
		!( GGC_LOGIC_ENV("GGC_RA3_TABLE_RESET_OLD") && GGC_LOGIC_ENV("GGC_RA3_TABLE_RESET_OLD")[0] == '1' );
	if ( tableReset && p < 1.0f )
		m_tableShown = normalizeAngle( m_tableAngle + tableTurn() * p );
	else
	{
		m_tableAngle = normalizeAngle( m_tableAngle + tableTurn() * p );
		m_tableShown = m_tableAngle;
	}
	m_turnDocker = INVALID_ID;
	static const bool log = getenv("GGC_RA3_DOCK_LOG") && getenv("GGC_RA3_DOCK_LOG")[0] == '1';
	if ( log )
		fprintf( stderr, "ra3dock: frame %u %s's table now at %.1f (the miner turned %.1f), shown at %.1f\n", now,
			getObject()->getTemplate()->getName().str(),
			m_tableAngle * 180.0f / PI, m_turnBy * p * 180.0f / PI, m_tableShown * 180.0f / PI );
}

//-------------------------------------------------------------------------------------------------
Real RA3QueueDockBehavior::tableTurn() const
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_TABLE_TURN_OLD") && GGC_LOGIC_ENV("GGC_RA3_TABLE_TURN_OLD")[0] == '1';
	if ( old )
		return m_turnBy;
	const Real halves = floorf( m_turnBy / PI + 0.5f );
	return halves * PI;
}

//-------------------------------------------------------------------------------------------------
Bool RA3QueueDockBehavior::getTurnTable( AsciiString &bone, Real logicFrame, Real &angle ) const
{
	if ( !hasTurnTable() )
		return FALSE;
	bone = getRA3QueueDockBehaviorModuleData()->m_turnTableBone;
	angle = ( m_turnDocker == INVALID_ID ) ? m_tableShown : m_tableAngle;
	if ( m_turnDocker != INVALID_ID && m_turnEnd > m_turnStart )
	{
		Real p = ( logicFrame - (Real)m_turnStart ) / (Real)( m_turnEnd - m_turnStart );
		p = p < 0.0f ? 0.0f : p > 1.0f ? 1.0f : p;
		angle += tableTurn() * p;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Coord3D RA3QueueDockBehavior::computeApproachPosition( Int positionIndex, Object *forWhom )
{
	if ( !m_positionsLoaded )
		loadDockPositions();
	Coord3D bestPosition;
	Coord3D workingPosition;
	Object *us = getObject();
	us->convertBonePosToWorldPos( &m_approachPositions[positionIndex], nullptr, &workingPosition, nullptr );
	if ( m_numberApproachPositionBones == 0 )
	{
		Coord3D ourPosition = *us->getPosition();
		Coord3D theirPosition = *forWhom->getPosition();
		Vector3 offset( theirPosition.x - ourPosition.x, theirPosition.y - ourPosition.y, theirPosition.z - ourPosition.z );
		offset.Normalize();
		offset = offset * ( us->getGeometryInfo().getMajorRadius() / 2 );
		workingPosition.x += offset.X;
		workingPosition.y += offset.Y;
		workingPosition.z += offset.Z;
	}
	PerfStats::count( PerfStats::CNT_DOCK_LINE );
	const char *lineBonesOld = GGC_LOGIC_ENV("GGC_RA3_DOCK_LINE_BONES_OLD");
	if ( RA3Pathfinder::ra3Rules4Game() && !( lineBonesOld && lineBonesOld[0] == '1' ) )
		return workingPosition;
	PerfStats::count( PerfStats::CNT_DOCK_LINE_FIND );
	FindPositionOptions fpOptions;
	fpOptions.minRadius = 0.0f;
	fpOptions.maxRadius = 100.0f;
	fpOptions.sourceToPathToDest = forWhom;
	if ( forWhom->isUsingAirborneLocomotor() )
		fpOptions.ignoreObject = us;
	if ( ThePartitionManager->findPositionAround( &workingPosition, &fpOptions, &bestPosition ) )
		return bestPosition;
	return workingPosition;
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::loadDockPositions()
{
	Object *obj = getObject();
	Drawable *myDrawable = obj->getDrawable();
	if ( !myDrawable )
		return;
	if ( !obj->isKindOf( KINDOF_IGNORE_DOCKING_BONES ) )
	{
		const RA3QueueDockBehaviorModuleData *md = getRA3QueueDockBehaviorModuleData();
		if ( queueDockBonesOn() )
		{
			if ( md->m_dockStartBone.isNotEmpty() )
				myDrawable->getPristineBonePositions( md->m_dockStartBone.str(), 0, &m_enterPosition, nullptr, 1 );
			if ( md->m_dockActionBone.isNotEmpty() )
				myDrawable->getPristineBonePositions( md->m_dockActionBone.str(), 0, &m_dockPosition, nullptr, 1 );
			if ( md->m_dockEndBone.isNotEmpty() )
				myDrawable->getPristineBonePositions( md->m_dockEndBone.str(), 0, &m_exitPosition, nullptr, 1 );
			Coord3D approachBones[RA3_MAX_QUEUE_BONES] = {0};
			const Int found = md->m_queueBonePrefix.isEmpty() ? 0
				: myDrawable->getPristineBonePositions( md->m_queueBonePrefix.str(), 1, approachBones, nullptr, RA3_MAX_QUEUE_BONES );
			m_numberApproachPositionBones = found;
			m_numberApproachPositions = found;
			m_approachPositions.assign( approachBones, approachBones + found );
			m_approachPositionOwners.resize( found, INVALID_ID );
			m_approachPositionReached.resize( found, FALSE );
			m_positionsLoaded = TRUE;
			return;
		}
		myDrawable->getPristineBonePositions( "DockStart", 0, &m_enterPosition, nullptr, 1 );
		myDrawable->getPristineBonePositions( "DockAction", 0, &m_dockPosition, nullptr, 1 );
		myDrawable->getPristineBonePositions( "DockEnd", 0, &m_exitPosition, nullptr, 1 );
		if ( m_numberApproachPositions != RA3_DYNAMIC_APPROACH_VECTOR_FLAG )
		{
			Coord3D approachBones[RA3_DEFAULT_APPROACH_VECTOR_SIZE] = {0};
			m_numberApproachPositionBones = myDrawable->getPristineBonePositions( md->m_queueBonePrefix.str(), 1, approachBones, nullptr, m_numberApproachPositions );
			if ( m_numberApproachPositions == (Int)m_approachPositions.size() )
				for ( Int i = 0; i < m_numberApproachPositions; ++i )
					m_approachPositions[i] = approachBones[i];
		}
		else
		{
			m_numberApproachPositionBones = 0;
		}
		m_positionsLoaded = TRUE;
	}
	else
	{
		m_numberApproachPositionBones = 0;
		m_positionsLoaded = TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
static Int ra3QueueDockIncomeScaled( const Object *refinery, Int load )
{
	if ( RA3QueueDockBehavior::ra3RefineNoFoldOn() )
		return load;
	const char *v = GGC_LOGIC_ENV("GGC_RA3_ATTRMOD_INCOME_OLD");
	if ( load <= 0 || !RA3Pathfinder::ra3Rules4Game() || ( v != nullptr && v[0] == '1' ) )
		return load;
	const SageAttributeModifierPool *pool = SageAttributeModifierPool::of( refinery );
	if ( pool == nullptr || !pool->has( SageAttributeModifierPool::PRODUCTION ) )
		return load;
	const double scaled = (double)load * (double)pool->multiplier( SageAttributeModifierPool::PRODUCTION );
	return (Int)(Real)( 1.0 * scaled );
}

//-------------------------------------------------------------------------------------------------
Bool RA3QueueDockBehavior::ra3RefineStepOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_REFINE_STEP_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

Bool RA3QueueDockBehavior::ra3RefineNoFoldOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_REFINE_NOFOLD_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

Bool RA3QueueDockBehavior::ra3RefineLog()
{
	static const Bool log = getenv( "GGC_RA3_REFINE_LOG" ) != nullptr && getenv( "GGC_RA3_REFINE_LOG" )[0] == '1';
	return log;
}

static Bool ra3QueueDockRefineCarryingOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_REFINE_CARRYING_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::ra3FoldLoad( Object *docker )
{
	AIUpdateInterface *ai = docker ? docker->getAI() : nullptr;
	SupplyTruckAIInterface *truck = ai ? ai->getSupplyTruckAIInterface() : nullptr;
	if ( truck == nullptr )
		return;
	const Int load = truck->getCargoValue();
	const Int folded = ra3QueueDockIncomeScaled( getObject(), load );
	if ( folded != load )
	{
		truck->takeCargoValue();
		truck->addCargoValue( folded );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::ra3PayStep( Object *docker, Int units )
{
	RA3OreMinerBehavior *miner = docker ? RA3OreMinerBehavior::of( docker ) : nullptr;
	Player *owner = getObject()->getControllingPlayer();
	if ( miner == nullptr || owner == nullptr || owner->getMoney() == nullptr )
		return;
	const Bool rest = units < 0;
	const Int taken = miner->takeCargoUpTo( rest ? miner->getCargoValue() : units );
	if ( rest )
		while ( miner->loseOneBox() )
			;
	if ( !rest && miner->getCargoValue() == 0 && ra3QueueDockRefineCarryingOn() )
	{
		Int dropped = 0;
		while ( miner->loseOneBox() )
			++dropped;
		if ( dropped > 0 && ra3RefineLog() )
			fprintf( stderr, "[ra3refine] f%u miner %u refinery %u: load 0, %d boxes dropped (CARRYING off)\n", TheGameLogic->getFrame(),
				(unsigned)docker->getID(), (unsigned)getObject()->getID(), dropped );
	}
	UnsignedInt paid = 0;
	if ( taken > 0 )
	{
		const Real bonus = RA3Player::of(owner)->getRA3ProductionBonus( 2 );
		const Real cheat = RA3Player::of(owner)->getRA3IncomeMultiplier();
		paid = RA3Player::of(owner)->ra3Whole( (Real)taken * ( 1.0f + bonus ) * cheat );
		if ( paid > 0 )
		{
			const RA3Player::NoCheatScope ra3NoCheat;
			RA3Player::of(owner)->depositRA3Category( paid, 2 );
			owner->getScoreKeeper()->addMoneyEarned( paid );
		}
	}
	if ( ra3RefineLog() )
		fprintf( stderr, "[ra3refine] f%u miner %u refinery %u: paid %u for %d%s, load left %d, money %u\n", TheGameLogic->getFrame(),
			(unsigned)docker->getID(), (unsigned)getObject()->getID(), paid, taken, rest ? " (the rest)" : "", miner->getCargoValue(),
			owner->getMoney()->countMoney() );
}

//-------------------------------------------------------------------------------------------------
Bool RA3QueueDockBehavior::action( Object *docker, Object * /*drone*/ )
{
	if ( RA3OreNodeBehavior *node = RA3OreNodeBehavior::of( getObject() ) )
		return node->action( docker, this );

	if ( docker == nullptr || docker->getAIUpdateInterface() == nullptr )
		return FALSE;

	if ( hasTurnTable() )
	{
		finishTurn();
		getObject()->clearModelConditionState( MODELCONDITION_DOCKING_ACTIVE );
		docker->clearModelConditionState( MODELCONDITION_DOCKING_ACTIVE );
	}

	SupplyTruckAIInterface *supplyTruckAI = docker->getAIUpdateInterface()->getSupplyTruckAIInterface();
	if ( supplyTruckAI == nullptr )
		return FALSE;

	UnsignedInt value = 0;
	Player *ownerPlayer = getObject()->getControllingPlayer();
	const Int ra3Cargo = supplyTruckAI->takeCargoValue();
	if ( ra3Cargo > 0 )
	{
		while ( supplyTruckAI->loseOneBox() )
			;
		const Real bonus = RA3Player::of(ownerPlayer)->getRA3ProductionBonus( 2 );
		const Real cheat = RA3Player::of(ownerPlayer)->getRA3IncomeMultiplier();
		const Int ra3Load = ra3QueueDockIncomeScaled( getObject(), ra3Cargo );
		value += bonus != 0.0f || cheat != 1.0f ? (UnsignedInt)floorf( ra3Load * ( 1.0f + bonus ) * cheat ) : (UnsignedInt)ra3Load;
		if ( ra3RefineLog() )
			fprintf( stderr, "[ra3refine] f%u miner %u refinery %u: the whole load %d (worth %d) paid at once, money before %u\n",
				TheGameLogic->getFrame(), (unsigned)docker->getID(), (unsigned)getObject()->getID(), ra3Cargo, ra3Load,
				ownerPlayer->getMoney()->countMoney() );
	}
	while ( supplyTruckAI->loseOneBox() )
		value += ownerPlayer->getSupplyBoxValue();

	if ( value > 0 )
	{
		const RA3Player::NoCheatScope ra3NoCheat;
		RA3Player::of(ownerPlayer)->depositRA3Category( value, 2 );
		ownerPlayer->getScoreKeeper()->addMoneyEarned( value );
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferCoord3D( &m_enterPosition );
	xfer->xferCoord3D( &m_dockPosition );
	xfer->xferCoord3D( &m_exitPosition );
	xfer->xferInt( &m_numberApproachPositions );
	xfer->xferBool( &m_positionsLoaded );
	Int vectorSize = (Int)m_approachPositions.size();
	xfer->xferInt( &vectorSize );
	m_approachPositions.resize( vectorSize );
	for ( Int i = 0; i < vectorSize; ++i )
		xfer->xferCoord3D( &m_approachPositions[i] );
	vectorSize = (Int)m_approachPositionOwners.size();
	xfer->xferInt( &vectorSize );
	m_approachPositionOwners.resize( vectorSize );
	for ( Int i = 0; i < vectorSize; ++i )
		xfer->xferObjectID( &m_approachPositionOwners[i] );
	vectorSize = (Int)m_approachPositionReached.size();
	xfer->xferInt( &vectorSize );
	m_approachPositionReached.resize( vectorSize );
	for ( Int i = 0; i < vectorSize; ++i )
	{
		Bool b = m_approachPositionReached[i];
		xfer->xferBool( &b );
		m_approachPositionReached[i] = b;
	}
	xfer->xferObjectID( &m_activeDocker );
	xfer->xferBool( &m_dockerInside );
	xfer->xferBool( &m_dockOpen );
	xfer->xferBool( &m_dockCrippled );
	xfer->xferBool( &m_needToRunOnBuildComplete );
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
