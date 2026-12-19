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

// FILE: DockUpdate.cpp /////////////////////////////////////////////////////////////////////////////
// Author: Graham Smallwood Feb 2002
// Desc:   Behavior common to all DockUpdates is here.  Everything but action()
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/Debug.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Module/DockUpdate.h"
#include "GameLogic/AIPathfind.h"	// (the dock package: Pathfinder::ra3Rules4Game)
#include "Common/PerfStats.h"	// (the dock package) -perfReport's counts (reads only)

static Bool ra3QueueDockBonesOn()
{
	if( !TheGlobalData || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game() )
		return FALSE;
	const char *v = GGC_LOGIC_ENV("GGC_RA3_QUEUEDOCK_BONES_OLD");
	return !( v != nullptr && v[0] == '1' );
}

// OpenCNC (Red Alert 3, the miner module) GGC_RA3_DOCK_LOG=1: a dock's steps (a docker reaching its places), for docks
// with a turntable
static void ra3DockLog( const Object *dock, const char *what, const Object *docker )
{
	static const bool log = getenv("GGC_RA3_DOCK_LOG") && getenv("GGC_RA3_DOCK_LOG")[0] == '1';
	if( log && dock && docker )
		fprintf( stderr, "ra3dock: frame %u %s: %s (id %u) %s at %.0f,%.0f facing %.0f\n", TheGameLogic->getFrame(),
			dock->getTemplate()->getName().str(), docker->getTemplate()->getName().str(), (unsigned)docker->getID(), what, docker->getPosition()->x,
			docker->getPosition()->y, docker->getOrientation() * 180.0f / PI );
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
DockUpdateModuleData::DockUpdateModuleData()
{
	m_numberApproachPositionsData = 0;
	m_isAllowPassthrough = TRUE;
	m_approachBonePrefix = "DockWaiting";
	m_ra3PlacementInfo = FALSE;
	m_ra3PlacementOffset.zero();
	m_ra3AssistedPlacement = FALSE;
	m_ra3PlacementAllowShrouded = TRUE;	// (base package 1: the XSD's default)
	m_ra3PlacementHintFlags = 0;
	m_ra3SnappingDistance = 0.0f;
	m_ra3QueueDock = FALSE;
	m_ra3DockingCondition = MODELCONDITION_INVALID;
}

/*static*/ void DockUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{

	UpdateModuleData::buildFieldParse( p );

	static const FieldParse dataFieldParse[] =
	{
		{ "NumberApproachPositions"	,INI::parseInt,		nullptr, offsetof( DockUpdateModuleData, m_numberApproachPositionsData ) },
		{ "AllowsPassthrough"				,INI::parseBool,	nullptr, offsetof( DockUpdateModuleData, m_isAllowPassthrough ) },
		{ "ApproachBonePrefix"			,INI::parseAsciiString,	nullptr, offsetof( DockUpdateModuleData, m_approachBonePrefix ) },
		{ "RA3TurnTableBone"			,INI::parseAsciiString,	nullptr, offsetof( DockUpdateModuleData, m_ra3TurnTableBone ) },
		{ "RA3QueueDock"				,INI::parseBool,	nullptr, offsetof( DockUpdateModuleData, m_ra3QueueDock ) },
		{ "RA3DockStartBone"			,INI::parseAsciiString,	nullptr, offsetof( DockUpdateModuleData, m_ra3DockStartBone ) },
		{ "RA3DockActionBone"			,INI::parseAsciiString,	nullptr, offsetof( DockUpdateModuleData, m_ra3DockActionBone ) },
		{ "RA3DockEndBone"				,INI::parseAsciiString,	nullptr, offsetof( DockUpdateModuleData, m_ra3DockEndBone ) },
		{ "RA3DockingCondition"			,ModelConditionFlags::parseSingleBitFromINI,	nullptr, offsetof( DockUpdateModuleData, m_ra3DockingCondition ) },
		{ "RA3PlacementInfo"			,INI::parseBool,	nullptr, offsetof( DockUpdateModuleData, m_ra3PlacementInfo ) },
		{ "RA3PlacementOffset"			,INI::parseCoord3D,	nullptr, offsetof( DockUpdateModuleData, m_ra3PlacementOffset ) },
		{ "RA3AssistedPlacement"		,INI::parseBool,	nullptr, offsetof( DockUpdateModuleData, m_ra3AssistedPlacement ) },
		{ "RA3PlacementAllowShrouded", INI::parseBool, nullptr, offsetof( DockUpdateModuleData, m_ra3PlacementAllowShrouded ) },
		{ "RA3PlacementRestriction", DockUpdateModuleData::parseRA3Restriction, nullptr, offsetof( DockUpdateModuleData, m_ra3PlacementRestriction ) },
		{ "RA3PlacementHintObject", DockUpdateModuleData::parseRA3HintObject, nullptr, offsetof( DockUpdateModuleData, m_ra3PlacementHints ) },
		{ "RA3PlacementHint", DockUpdateModuleData::parseRA3HintFlags, nullptr, offsetof( DockUpdateModuleData, m_ra3PlacementHintFlags ) },
		{ "RA3SnappingDistance", INI::parseReal, nullptr, offsetof( DockUpdateModuleData, m_ra3SnappingDistance ) },
		{ "RA3PlacementRequirement", DockUpdateModuleData::parseRA3Rest, nullptr, offsetof( DockUpdateModuleData, m_ra3PlacementRequirement ) },
		{ nullptr, nullptr, nullptr, 0 }

	};

  p.add(dataFieldParse);

}

//-------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, base package 1 / M-43) the assisted placement's lines (DockUpdate.h)
//-------------------------------------------------------------------------------------------------
/// the rest of the line, its words joined by one space (a filter line); "-": none
static AsciiString ra3RestOfLine( INI *ini )
{
	AsciiString s;
	for ( const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull() )
	{
		if ( s.isNotEmpty() )
			s.concat( ' ' );
		s.concat( token );
	}
	return strcmp( s.str(), "-" ) == 0 ? AsciiString() : s;
}

/// RA3PlacementHintObject = <HintDisplayObject> <HintOpacity> <HintUsesShaders> <PlayerTemplate, "-" any> [<its ObjectFilter>]
/*static*/ void DockUpdateModuleData::parseRA3HintObject( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
{
	RA3HintObject h;
	h.displayObject = ini->getNextToken();
	h.opacity = INI::scanReal( ini->getNextToken() );
	h.shaders = INI::scanBool( ini->getNextToken() );
	const char *player = ini->getNextToken();
	if ( strcmp( player, "-" ) != 0 )
		h.playerTemplate = player;
	h.filter = ra3RestOfLine( ini );
	static_cast<std::vector<RA3HintObject> *>( store )->push_back( h );
}

/// RA3PlacementRestriction = <FilterRadius> <its RestrictedObjectFilter, "-" none>
/*static*/ void DockUpdateModuleData::parseRA3Restriction( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
{
	RA3Restriction *r = static_cast<RA3Restriction *>( store );
	r->set = TRUE;
	r->radius = INI::scanReal( ini->getNextToken() );
	r->filter = ra3RestOfLine( ini );
}

/// RA3PlacementHint = <AssistanceHintType names>: bit i for the i-th of NONE FACING_TOWARDS FACING_AWAY ALLOW_SHROUDED
/*static*/ void DockUpdateModuleData::parseRA3HintFlags( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
{
	static const char *const NAMES[] = { "NONE", "FACING_TOWARDS", "FACING_AWAY", "ALLOW_SHROUDED" };
	UnsignedInt bits = 0;
	for ( const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull() )
		for ( Int i = 0; i < 4; ++i )
			if ( stricmp( token, NAMES[i] ) == 0 )
				bits |= 1u << i;
	*static_cast<UnsignedInt *>( store ) = bits;
}

/// the rest of a line as one string (RA3PlacementRequirement: a filter line)
/*static*/ void DockUpdateModuleData::parseRA3Rest( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
{
	*static_cast<AsciiString *>( store ) = ra3RestOfLine( ini );
}

/*static*/ const DockUpdateModuleData *DockUpdate::ra3PlacementDataOf( const ThingTemplate *t )
{
	if ( !t )
		return nullptr;
	const ModuleInfo &mi = t->getBehaviorModuleInfo();
	for ( Int i = 0; i < mi.getCount(); ++i )
		if ( const DockUpdateModuleData *d = dynamic_cast<const DockUpdateModuleData *>( mi.getNthData( i ) ) )
			return d;
	return nullptr;
}

DockUpdate::DockUpdate( Thing *thing, const ModuleData* moduleData ) : UpdateModule( thing, moduleData )
{

	m_dockOpen = TRUE;

	m_positionsLoaded = FALSE;
	m_numberApproachPositionBones = -1;
	m_activeDocker = INVALID_ID;
	m_dockerInside = FALSE;
	m_dockCrippled = FALSE;

	m_ra3TurnDocker = INVALID_ID;
	m_ra3TurnStart = m_ra3TurnEnd = 0;
	m_ra3TurnFrom = m_ra3TurnBy = 0.0f;
	m_ra3TurnFromPos.zero();
	m_ra3TableAngle = 0.0f;
	m_ra3TableShown = 0.0f;	// OpenCNC (rules 4, E169 12-06, tbl47)

	const DockUpdateModuleData *md = (const DockUpdateModuleData *)moduleData;

	m_exitPosition.zero();
	m_dockPosition.zero();
	m_enterPosition.zero();

	m_numberApproachPositions = md->m_numberApproachPositionsData;
	if( m_numberApproachPositions != DYNAMIC_APPROACH_VECTOR_FLAG )
	{
		// Not dynamic, so make this the size
		m_approachPositions.resize(m_numberApproachPositions);
		m_approachPositionOwners.resize(m_numberApproachPositions);
		m_approachPositionReached.resize(m_numberApproachPositions);
	}
	else
	{
		//Otherwise, make a default size, and plan on growing it later
		m_approachPositions.resize(DEFAULT_APPROACH_VECTOR_SIZE);
		m_approachPositionOwners.resize(DEFAULT_APPROACH_VECTOR_SIZE);
		m_approachPositionReached.resize(DEFAULT_APPROACH_VECTOR_SIZE);
	}

	for( size_t vectorIndex = 0; vectorIndex < m_approachPositions.size(); ++vectorIndex )
	{
		// Whatever size we are, init everything.
		m_approachPositions[vectorIndex].zero();
		m_approachPositionOwners[vectorIndex] = INVALID_ID;
		m_approachPositionReached[vectorIndex] = FALSE;
	}
}

DockUpdate::~DockUpdate()
{
}

void DockUpdate::onObjectCreated()
{
	if( m_positionsLoaded == FALSE && getDockUpdateModuleData()->m_ra3QueueDock && ra3QueueDockBonesOn() )
		loadDockPositions();
}

/// OpenCNC (rules 4, F11 follow-up): with no active docker (and not crippled) this one becomes it; TRUE when it is it
Bool DockUpdate::ra3ClaimDock( Object const* docker )
{
	if ( m_activeDocker == INVALID_ID && !m_dockCrippled )
		m_activeDocker = docker->getID();
	return m_activeDocker == docker->getID();
}

/// OpenCNC (rules 4, M3 / MR-5; 6D4EF0 bone38.c 4-133, E1: the first place k of the line free or its own and (the last, or
/// its own, or k + 1 free or its own) is the best place; the first one and the bones free -> 0; a docker in place v > 0 only
/// moves up one) the enter bone may be the docker's now: TRUE
Bool DockUpdate::ra3LineHeadFree( const Object *docker ) const
{
	const ObjectID id = docker->getID();
	const size_t n = m_approachPositionOwners.size();
	if( n == 0 )
		return FALSE;
	for( size_t k = 1; k < n; ++k )
		if( m_approachPositionOwners[k] == id )
			return FALSE;
	if( m_approachPositionOwners[0] == id )
		return TRUE;
	if( m_approachPositionOwners[0] != INVALID_ID )
		return FALSE;
	return n == 1 || m_approachPositionOwners[1] == INVALID_ID;
}

/// OpenCNC (rules 4, M3b) the bones free for the docker (STAND-IN for 6D4EF0's bones: no other active docker), read only
Bool DockUpdate::ra3DockFreeFor( const Object *docker ) const
{
	return !m_dockCrippled && ( m_activeDocker == INVALID_ID || m_activeDocker == docker->getID() );
}

/// OpenCNC (rules 4, T22C-5) see DockUpdate.h
void DockUpdate::ra3TakeDock( const Object *docker )
{
	if ( !m_dockCrippled )
		m_activeDocker = docker->getID();
}

Bool DockUpdate::isClearToApproach( Object const* docker ) const
{
	if( m_positionsLoaded == FALSE && getDockUpdateModuleData()->m_ra3QueueDock && ra3QueueDockBonesOn() )
		const_cast<DockUpdate *>( this )->loadDockPositions();

	// If we allow infinite approaches, we don't even need to look up.  Just say yes.
	// The reserve code will handle appending a free spot to the end.
	if( m_numberApproachPositions == DYNAMIC_APPROACH_VECTOR_FLAG )
		return TRUE;

	ObjectID dockerID = docker->getID();

	for( size_t positionIndex = 0; positionIndex < m_approachPositionOwners.size(); ++positionIndex )
	{
		if( m_approachPositionOwners[positionIndex] == INVALID_ID )
		{
			return TRUE;
		}
		if( m_approachPositionOwners[positionIndex] == dockerID )
		{
			return TRUE;
		}
	}

	return FALSE;
}

Bool DockUpdate::reserveApproachPosition( Object* docker, Coord3D *position, Int *index )
{

	// load dock positions if not loaded yet
	if( m_positionsLoaded == FALSE )
		loadDockPositions();

	// sanity
	if( position == nullptr )
		return FALSE;

	ObjectID dockerID = docker->getID();

	Int positionIndex = 0;
	for( ; positionIndex < m_approachPositionOwners.size(); ++positionIndex )
	{
		if( m_approachPositionOwners[positionIndex] == dockerID )
		{
			*position = computeApproachPosition( positionIndex, docker );
			*index = positionIndex;
			ra3ApproachStraightIn( docker, positionIndex, position );
			return TRUE;
		}
		if( m_approachPositionOwners[positionIndex] == INVALID_ID )
		{
			m_approachPositionOwners[positionIndex] = dockerID;
			*position = computeApproachPosition( positionIndex, docker );
			*index = positionIndex;
			ra3ApproachStraightIn( docker, positionIndex, position );
			return TRUE;
		}
	}

	// If I make it out of the loop, I am full, so dynamic approach buildings should make a new entry instead of saying no
	if( m_numberApproachPositions == DYNAMIC_APPROACH_VECTOR_FLAG )
	{
		Coord3D zero;
		zero.zero();
		m_approachPositions.push_back( zero );
		m_approachPositionOwners.push_back( INVALID_ID );
		m_approachPositionReached.push_back( FALSE );

		loadDockPositions();// refresh this new one

		positionIndex = m_approachPositionOwners.size() - 1;// The new last spot
		m_approachPositionOwners[positionIndex] = dockerID;
		*position = computeApproachPosition( positionIndex, docker );
		*index = positionIndex;
		return TRUE;
	}

	return FALSE;
}

Bool DockUpdate::advanceApproachPosition( Object* docker, Coord3D *position, Int *index )
{
	// load dock positions if not loaded yet
	if( m_positionsLoaded == FALSE )
		loadDockPositions();

	// sanity
	if( position == nullptr )
		return FALSE;
	if( *index <= 0 )
		return FALSE;
	if( m_approachPositionOwners[(*index) - 1] != INVALID_ID )
		return FALSE;

	Int hisIndex = *index;
	Int previousIndex = hisIndex - 1;

	m_approachPositionOwners[previousIndex] = docker->getID();
	m_approachPositionReached[previousIndex] = FALSE;

	m_approachPositionOwners[hisIndex] = INVALID_ID;
	m_approachPositionReached[hisIndex] = FALSE;

	*position = computeApproachPosition( previousIndex, docker );
	*index = previousIndex;
	return TRUE;
}

Bool DockUpdate::isClearToEnter( Object const* docker ) const
{
	ObjectID dockerID = docker->getID();
	return dockerID == m_activeDocker;
}

Bool DockUpdate::isClearToAdvance( Object const* docker, Int dockerIndex ) const
{
	if( dockerIndex < 0 )
		return FALSE;

	ObjectID dockerID = docker->getID();
	Bool correctRequest = dockerID == m_approachPositionOwners[dockerIndex];
	Bool approachReached = m_approachPositionReached[dockerIndex];
	Bool nextSpotFree = (dockerIndex > 0)  &&  (m_approachPositionOwners[dockerIndex - 1] == INVALID_ID);

	return correctRequest && approachReached && nextSpotFree;
}

void DockUpdate::getEnterPosition( Object* docker, Coord3D *position )
{

	// load dock positions if not loaded yet
	if( m_positionsLoaded == FALSE )
		loadDockPositions();

	// sanity
	if( position == nullptr )
		return;

	// If I don't have a bone, you are fine where you are, unless you fly, in which case I should recenter you
	Coord3D zero;
	zero.zero();
	if( m_enterPosition == zero )
	{
		if( docker->isUsingAirborneLocomotor() )
		{
			*position = *getObject()->getPosition();
			return;
		}
		*position = *docker->getPosition();
		return;
	}

	// take local space position and convert to world space
	getObject()->convertBonePosToWorldPos( &m_enterPosition, nullptr, position, nullptr );

}

void DockUpdate::getDockPosition( Object* docker, Coord3D *position )
{

	// load dock positions if not loaded yet
	if( m_positionsLoaded == FALSE )
		loadDockPositions();

	// sanity
	if( position == nullptr )
		return;

	// If I don't have a bone, you are fine where you are.
	Coord3D zero;
	zero.zero();
	const Bool useOwnDockBone = getDockUpdateModuleData()->m_ra3QueueDock && ra3QueueDockBonesOn();
	if( ( useOwnDockBone ? m_dockPosition : m_enterPosition ) == zero )
	{
		*position = *docker->getPosition();
		return;
	}

	// take local space position and convert to world space
	getObject()->convertBonePosToWorldPos( &m_dockPosition, nullptr, position, nullptr );

}

void DockUpdate::getExitPosition( Object* docker, Coord3D *position )
{

	// load dock positions if not loaded yet
	if( m_positionsLoaded == FALSE )
		loadDockPositions();

	// sanity
	if( position == nullptr )
		return;

	// If I don't have a bone, you are fine where you are.
	Coord3D zero;
	zero.zero();
	const Bool useOwnExitBone = getDockUpdateModuleData()->m_ra3QueueDock && ra3QueueDockBonesOn();
	if( ( useOwnExitBone ? m_exitPosition : m_enterPosition ) == zero )
	{
		*position = *docker->getPosition();
		return;
	}

	// take local space position and convert to world space
	getObject()->convertBonePosToWorldPos( &m_exitPosition, nullptr, position, nullptr );

}

void DockUpdate::onApproachReached( Object* docker )
{
	if( hasRA3TurnTable() )
		ra3DockLog( getObject(), "reached its waiting place", docker );
	ObjectID dockerID = docker->getID();
	for( size_t positionIndex = 0; positionIndex < m_approachPositionOwners.size(); ++positionIndex )
	{
		if( m_approachPositionOwners[positionIndex] == dockerID )
		{
			m_approachPositionReached[positionIndex] = TRUE;
			return;
		}
	}
}

void DockUpdate::onEnterReached( Object* docker )
{
	if( hasRA3TurnTable() )
		ra3DockLog( getObject(), "reached the entry", docker );
	Object *me = getObject();
	if( !( getDockUpdateModuleData()->m_ra3QueueDock && ra3QueueDockBonesOn() ) )
	{
		me->clearAndSetModelConditionFlags( MAKE_MODELCONDITION_MASK(MODELCONDITION_DOCKING_ENDING),
																				MAKE_MODELCONDITION_MASK2(MODELCONDITION_DOCKING_BEGINNING, MODELCONDITION_DOCKING) );
		docker->clearAndSetModelConditionFlags( MAKE_MODELCONDITION_MASK(MODELCONDITION_DOCKING_ENDING),
																						MAKE_MODELCONDITION_MASK2(MODELCONDITION_DOCKING_BEGINNING, MODELCONDITION_DOCKING) );
	}
	m_dockerInside = TRUE;

	ObjectID dockerID = docker->getID();
	for( size_t positionIndex = 0; positionIndex < m_approachPositionOwners.size(); ++positionIndex )
	{
		if( m_approachPositionOwners[positionIndex] == dockerID )
		{
			m_approachPositionOwners[positionIndex] = INVALID_ID;
			m_approachPositionReached[positionIndex] = FALSE;
			return;
		}
	}
}

void DockUpdate::onDockReached( Object* docker )
{
	if( hasRA3TurnTable() )
		ra3DockLog( getObject(), "reached the dock", docker );
	if( !( getDockUpdateModuleData()->m_ra3QueueDock && ra3QueueDockBonesOn() ) )
	{
		Object *me = getObject();
		me->clearAndSetModelConditionState( MODELCONDITION_DOCKING_BEGINNING, MODELCONDITION_DOCKING_ACTIVE );
		docker->clearAndSetModelConditionState( MODELCONDITION_DOCKING_BEGINNING, MODELCONDITION_DOCKING_ACTIVE );
	}
}

void DockUpdate::onExitReached( Object* docker )
{
	if( hasRA3TurnTable() )
		ra3DockLog( getObject(), "reached the exit", docker );
	if( !( getDockUpdateModuleData()->m_ra3QueueDock && ra3QueueDockBonesOn() ) )
	{
		Object *me = getObject();
		me->clearAndSetModelConditionFlags( MAKE_MODELCONDITION_MASK2(MODELCONDITION_DOCKING_ACTIVE, MODELCONDITION_DOCKING),
																				MAKE_MODELCONDITION_MASK(MODELCONDITION_DOCKING_ENDING) );
		docker->clearAndSetModelConditionFlags( MAKE_MODELCONDITION_MASK2(MODELCONDITION_DOCKING_ACTIVE, MODELCONDITION_DOCKING),
																						MAKE_MODELCONDITION_MASK(MODELCONDITION_DOCKING_ENDING) );
	}
	m_dockerInside = FALSE;

	ObjectID dockerID = docker->getID();
	if( dockerID == m_activeDocker )
		m_activeDocker = INVALID_ID;
	else
	{

		//
		// we only assert here if the dock is open, for closed docks it's OK to allow somebody
		// to continue moving to the exit position cause they are leaving after all
		//
		if( isDockOpen() )
			DEBUG_CRASH( ("Fiddle.  Someone said goodbye to a dock when the dock didn't think it was talking to that someone."));

	}
}

void DockUpdate::cancelDock( Object* docker )
{
	ObjectID dockerID = docker->getID();
	for( size_t positionIndex = 0; positionIndex < m_approachPositionOwners.size(); ++positionIndex )
	{
		if( m_approachPositionOwners[positionIndex] == dockerID )
		{
			m_approachPositionOwners[positionIndex] = INVALID_ID;
			m_approachPositionReached[positionIndex] = FALSE;
		}
	}
	// OpenCNC (Red Alert 3, the miner module): not turned any further
	if( m_ra3TurnDocker == dockerID )
		ra3FinishTurn();
	if( m_activeDocker == dockerID )
	{
		Object *dockingObject = TheGameLogic->findObjectByID(m_activeDocker);
		m_activeDocker = INVALID_ID;
		m_dockerInside = FALSE;
		// clear any model conditions related to docking that may be set on us and them.
		// (Normal clear is part of each stage, but we won't get there.)
		ModelConditionFlags clear;
		clear.set( MODELCONDITION_DOCKING_ENDING );
		clear.set( MODELCONDITION_DOCKING_BEGINNING );
		clear.set( MODELCONDITION_DOCKING_ACTIVE );
		clear.set( MODELCONDITION_DOCKING );
		getObject()->clearModelConditionFlags( clear );
		if( dockingObject )
			dockingObject->clearModelConditionFlags( clear );
	}
}

void DockUpdate::setDockCrippled( Bool setting )
{
	// At this level, Crippling means I will accept Approach requests, but I will never grant Enter clearance.
	m_dockCrippled = setting;
}

UpdateSleepTime DockUpdate::update()
{
	// OpenCNC (Red Alert 3, the miner module): the docker on the turntable
	if( m_ra3TurnDocker != INVALID_ID )
		ra3UpdateTurn();

	if( m_activeDocker == INVALID_ID  &&  !m_dockCrippled )
	{
		// if setDockCrippled has been called, I will never give entrance permission.
		for( size_t positionIndex = 0; positionIndex < m_approachPositionReached.size(); ++positionIndex )
		{
			if( m_approachPositionReached[positionIndex] )
			{
				m_activeDocker = m_approachPositionOwners[positionIndex];
				return UPDATE_SLEEP_NONE;
			}
		}
	}
	else if ( getObject()->isKindOf( KINDOF_SUPPLY_SOURCE ) )
	{
		Object *docker = TheGameLogic->findObjectByID( m_activeDocker );
		if ( docker && docker->isKindOf( KINDOF_DOZER ) && docker->isKindOf( KINDOF_HARVESTER ))// a worker
		{
			ModelConditionFlags test;
			test.set( MODELCONDITION_DOCKING_BEGINNING );
			Drawable *dockerDraw = docker->getDrawable();
			if ( dockerDraw && dockerDraw->getModelConditionFlags().anyIntersectionWith( test ) )
				dockerDraw->clearModelConditionFlags( MAKE_MODELCONDITION_MASK(MODELCONDITION_MOVING) );
		}
	}


	return UPDATE_SLEEP_NONE;
}

// ------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, the miner module): the turntable. The docker came in to the dock position facing in (from
	* DockStart, the way the dock's DockAction bone faces); it is turned to face out (the dock's own facing, the way DockEnd
	* faces), the short way round past half a turn counterclockwise, and drawn to the dock position meanwhile; the table
	* (m_ra3TurnTableBone, RA3ModelDraw) turns as far. */
// ------------------------------------------------------------------------------------------------
void DockUpdate::ra3ApproachStraightIn( Object *docker, Int positionIndex, Coord3D *position )
{
	// OpenCNC (Red Alert 3, the miner module): a miner coming to a free dock with a turntable drives straight to its entry
	// (DockStart), not to the first waiting place beside it first (QueueBonePrefix01: only while another is served)
	if( positionIndex == 0 && hasRA3TurnTable() && m_activeDocker == INVALID_ID && !m_dockCrippled )
		getEnterPosition( docker, position );
}

void DockUpdate::ra3StartTurn( Object *docker, UnsignedInt frames )
{
	if( !docker || !hasRA3TurnTable() )
		return;
	if( m_ra3TurnDocker != INVALID_ID )
		ra3FinishTurn();
	m_ra3TurnDocker = docker->getID();
	m_ra3TurnStart = TheGameLogic->getFrame();
	m_ra3TurnEnd = m_ra3TurnStart + frames;
	m_ra3TurnFrom = docker->getOrientation();
	m_ra3TurnFromPos = *docker->getPosition();
	// from its facing to the dock's, counterclockwise; one already facing (nearly) out turns back the short way
	Real by = normalizeAngle( getObject()->getOrientation() - m_ra3TurnFrom );	// (-PI, PI]
	if( by < -0.5f * PI )
		by += 2.0f * PI;
	m_ra3TurnBy = by;
	// GGC_RA3_DOCK_LOG=1: the turns
	static const bool log = getenv("GGC_RA3_DOCK_LOG") && getenv("GGC_RA3_DOCK_LOG")[0] == '1';
	if( log )
		fprintf( stderr, "ra3dock: frame %u %s turns %s %u from facing %.1f by %.1f (dock facing %.1f) at %.0f,%.0f\n",
			m_ra3TurnStart, getObject()->getTemplate()->getName().str(), docker->getTemplate()->getName().str(), frames,
			m_ra3TurnFrom * 180.0f / PI, by * 180.0f / PI, getObject()->getOrientation() * 180.0f / PI,
			m_ra3TurnFromPos.x, m_ra3TurnFromPos.y );
	if( frames == 0 )
		ra3FinishTurn();
}

// ------------------------------------------------------------------------------------------------
void DockUpdate::ra3UpdateTurn()
{
	Object *docker = TheGameLogic->findObjectByID( m_ra3TurnDocker );
	if( !docker || docker->isEffectivelyDead() )
	{
		ra3FinishTurn();
		return;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	if( now >= m_ra3TurnEnd )
	{
		ra3FinishTurn();
		return;
	}
	const Real p = (Real)( now - m_ra3TurnStart ) / (Real)( m_ra3TurnEnd - m_ra3TurnStart );
	Coord3D middle;
	getDockPosition( docker, &middle );
	Coord3D pos = m_ra3TurnFromPos;
	pos.x += ( middle.x - pos.x ) * p;
	pos.y += ( middle.y - pos.y ) * p;
	docker->setPosition( &pos );
	docker->setOrientation( normalizeAngle( m_ra3TurnFrom + m_ra3TurnBy * p ) );
}

// ------------------------------------------------------------------------------------------------
void DockUpdate::ra3FinishTurn()
{
	if( m_ra3TurnDocker == INVALID_ID )
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	Real p = 1.0f;
	if( now < m_ra3TurnEnd && m_ra3TurnEnd > m_ra3TurnStart )
		p = (Real)( now - m_ra3TurnStart ) / (Real)( m_ra3TurnEnd - m_ra3TurnStart );
	Object *docker = TheGameLogic->findObjectByID( m_ra3TurnDocker );
	if( docker && !docker->isEffectivelyDead() && p >= 1.0f )
	{
		Coord3D middle;
		getDockPosition( docker, &middle );
		middle.z = docker->getPosition()->z;
		docker->setPosition( &middle );
		docker->setOrientation( normalizeAngle( m_ra3TurnFrom + m_ra3TurnBy ) );
	}
	// OpenCNC (rules 4, E169 12-06, tbl47 / PT6-6 / U-2: claude_docs/pkg_pwr_1206.md; r47_result_D 2: 7B1790 / 6D50E0 / 6D5160 / 7F3AD0 /
	// 81F620, E2) the original's table angle is not added up: each frame its bone is set to (flip ? PI : 0) + PI x the turn's share,
	// the flip turned only when a turn ends; one cut short leaves the bone where it got to, and the next miner's first frame sets it
	// from 0 / PI again. So the base (m_ra3TableAngle) moves by whole turns only; between turns the bone shows m_ra3TableShown.
	// STAND-IN: the ore node as the refinery (the original's turns its flip at its own state's end, the miner gone or not, 81F620:
	// not told apart for a table of half-turn symmetry). GGC_RA3_TABLE_RESET_OLD=1: the share of one cut short added to the base
	const Bool tableReset = Pathfinder::ra3Rules4Game() &&
		!( GGC_LOGIC_ENV("GGC_RA3_TABLE_RESET_OLD") && GGC_LOGIC_ENV("GGC_RA3_TABLE_RESET_OLD")[0] == '1' );
	if( tableReset && p < 1.0f )
		m_ra3TableShown = normalizeAngle( m_ra3TableAngle + ra3TableTurn() * p );
	else
	{
		m_ra3TableAngle = normalizeAngle( m_ra3TableAngle + ra3TableTurn() * p );
		m_ra3TableShown = m_ra3TableAngle;
	}
	m_ra3TurnDocker = INVALID_ID;
	static const bool log = getenv("GGC_RA3_DOCK_LOG") && getenv("GGC_RA3_DOCK_LOG")[0] == '1';
	if( log )
		fprintf( stderr, "ra3dock: frame %u %s's table now at %.1f (the miner turned %.1f), shown at %.1f\n", now,
			getObject()->getTemplate()->getName().str(),
			m_ra3TableAngle * 180.0f / PI, m_ra3TurnBy * p * 180.0f / PI, m_ra3TableShown * 180.0f / PI );
}

// ------------------------------------------------------------------------------------------------
/** (2026-10-29) the table turns a whole half turn each time (or none, for one turned back the short way), not as far as
	* the miner (who came in a little askew: 170-190 degrees): its rails stay in line with the building's. Before, the
	* small differences added up, the table drawn more and more askew. GGC_RA3_TABLE_TURN_OLD=1: as far as the miner */
// ------------------------------------------------------------------------------------------------
Real DockUpdate::ra3TableTurn() const
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_TABLE_TURN_OLD") && GGC_LOGIC_ENV("GGC_RA3_TABLE_TURN_OLD")[0] == '1';
	if( old )
		return m_ra3TurnBy;
	const Real halves = floorf( m_ra3TurnBy / PI + 0.5f );
	return halves * PI;
}

// ------------------------------------------------------------------------------------------------
Bool DockUpdate::getRA3TurnTable( AsciiString &bone, Real logicFrame, Real &angle ) const
{
	if( !hasRA3TurnTable() )
		return FALSE;
	bone = getDockUpdateModuleData()->m_ra3TurnTableBone;
	angle = m_ra3TableAngle;
	// OpenCNC (rules 4, E169 12-06, tbl47) between turns: where the bone stopped (the base, or half-way after a turn cut short; = the
	// base with GGC_RA3_TABLE_RESET_OLD=1)
	if( m_ra3TurnDocker == INVALID_ID )
		angle = m_ra3TableShown;
	if( m_ra3TurnDocker != INVALID_ID && m_ra3TurnEnd > m_ra3TurnStart )
	{
		Real p = ( logicFrame - (Real)m_ra3TurnStart ) / (Real)( m_ra3TurnEnd - m_ra3TurnStart );
		p = p < 0.0f ? 0.0f : p > 1.0f ? 1.0f : p;
		angle += ra3TableTurn() * p;
	}
	return TRUE;
}

// ------------------------------------------------------------------------------------------------
Bool DockUpdate::getRA3PlacementOffset( Coord3D &offset ) const
{
	if( !getDockUpdateModuleData()->m_ra3PlacementInfo )
		return FALSE;
	offset = getDockUpdateModuleData()->m_ra3PlacementOffset;
	return TRUE;
}

Coord3D DockUpdate::computeApproachPosition( Int positionIndex, Object *forWhom )
{
	// load dock positions if not loaded yet
	if( m_positionsLoaded == FALSE )
		loadDockPositions();

	Coord3D bestPosition;// This answer is the best, as it includes findPositionAround
	Coord3D workingPosition;// But if findPositionAround fails, we need to say something.

	FindPositionOptions fpOptions;
	// Start with the pristine bone, then convert it to the world, then find a clean spot around it.

	Object *us = getObject();
	us->convertBonePosToWorldPos( &m_approachPositions[positionIndex], nullptr, &workingPosition, nullptr );

	if( m_numberApproachPositionBones == 0 )
	{
		Coord3D ourPosition = *us->getPosition();
		Coord3D theirPosition = *forWhom->getPosition();
		// A Boneless building wants to bias towards the caller for the arbitrary position
		Vector3 offset( theirPosition.x - ourPosition.x, theirPosition.y - ourPosition.y, theirPosition.z - ourPosition.z );
		offset.Normalize();
		offset = offset * (us->getGeometryInfo().getMajorRadius() / 2);

		workingPosition.x += offset.X;
		workingPosition.y += offset.Y;
		workingPosition.z += offset.Z;
	}

	// OpenCNC (rules 4, the dock package; T4: 6D4EF0's line places are the dock's bones 1000+, moved to with the +124 1,
	// 7F3E40, E1; e28a: findPositionAround moved 12.6 % of them, by up to 55, differently each frame) the bone's own point:
	// the move there snaps it (85's pick, 6114D0's stand-in; W2). No findPositionAround, so no quick path on Generals'
	// zones. STAND-IN: what the original does with a line bone that is blocked is not known (the pick's spiral takes it).
	// GGC_RA3_DOCK_LINE_BONES_OLD=1 (and rules 2 / 3): findPositionAround round it, as before
	PerfStats::count( PerfStats::CNT_DOCK_LINE );
	const char *lineBonesOld = GGC_LOGIC_ENV("GGC_RA3_DOCK_LINE_BONES_OLD");
	if( Pathfinder::ra3Rules4Game() && !( lineBonesOld && lineBonesOld[0] == '1' ) )
		return workingPosition;
	PerfStats::count( PerfStats::CNT_DOCK_LINE_FIND );

	fpOptions.minRadius = 0.0f;
	fpOptions.maxRadius = 100.0f;
	fpOptions.sourceToPathToDest = forWhom;// This makes it find a place forWhom can get to.
	if( forWhom->isUsingAirborneLocomotor() )
		fpOptions.ignoreObject = getObject();// Flyers can ignore us, so they can approach right over us if they want.

	Bool spotFound = ThePartitionManager->findPositionAround( &workingPosition, &fpOptions, &bestPosition );

	if( spotFound)
		return bestPosition;

	return workingPosition;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void DockUpdate::loadDockPositions()
{
	Object *obj = getObject();
	Drawable *myDrawable = obj->getDrawable();

	if (myDrawable)
	{
		//Patch 1.03 - Kris - Jan 19, 2005
		//Some of the GLASupplyStash assets still have docking bones in them. When found, the docking positions must be
		//observed. This occurs when upgrading to fortified structures which still have the bones. This has the negative
		//side-effect of workers suddenly slowing down their gathering rate. The proper fix would be to remove the bones
		//from the assets, but the artists could not find the original max files, hence the code solution.
		if( !obj->isKindOf( KINDOF_IGNORE_DOCKING_BONES ) )
		{
			const DockUpdateModuleData *md = getDockUpdateModuleData();
			if( md->m_ra3QueueDock && ra3QueueDockBonesOn() )
			{
				if( md->m_ra3DockStartBone.isNotEmpty() )
					myDrawable->getPristineBonePositions( md->m_ra3DockStartBone.str(), 0, &m_enterPosition, nullptr, 1 );
				if( md->m_ra3DockActionBone.isNotEmpty() )
					myDrawable->getPristineBonePositions( md->m_ra3DockActionBone.str(), 0, &m_dockPosition, nullptr, 1 );
				if( md->m_ra3DockEndBone.isNotEmpty() )
					myDrawable->getPristineBonePositions( md->m_ra3DockEndBone.str(), 0, &m_exitPosition, nullptr, 1 );
				enum { RA3_MAX_QUEUE_BONES = 28 };
				Coord3D approachBones[RA3_MAX_QUEUE_BONES] = {0};
				const Int found = md->m_approachBonePrefix.isEmpty() ? 0
					: myDrawable->getPristineBonePositions( md->m_approachBonePrefix.str(), 1, approachBones, nullptr, RA3_MAX_QUEUE_BONES );
				m_numberApproachPositionBones = found;
				m_numberApproachPositions = found;
				m_approachPositions.assign( approachBones, approachBones + found );
				m_approachPositionOwners.resize( found, INVALID_ID );
				m_approachPositionReached.resize( found, FALSE );
				m_positionsLoaded = TRUE;
				return;
			}

			myDrawable->getPristineBonePositions( "DockStart", 0, &m_enterPosition, nullptr, 1);
			myDrawable->getPristineBonePositions( "DockAction", 0, &m_dockPosition, nullptr, 1);
			myDrawable->getPristineBonePositions( "DockEnd", 0, &m_exitPosition, nullptr, 1);
			if( m_numberApproachPositions != DYNAMIC_APPROACH_VECTOR_FLAG )
			{
				// Dynamic means no bones

				// TheSuperHackers @logic-client-separation helmutbuhler 11/04/2025
				// We shouldn't depend on bones of a drawable here!

				// TheSuperHackers @fix helmutbuhler 19/04/2025 Zero initialize array to prevent uninitialized memory reads.
				// Important: the entire target vector is used for serialization and crc and must not contain random data.
				Coord3D approachBones[DEFAULT_APPROACH_VECTOR_SIZE] = {0};
				m_numberApproachPositionBones = myDrawable->getPristineBonePositions( getDockUpdateModuleData()->m_approachBonePrefix.str(), 1, approachBones, nullptr, m_numberApproachPositions);
				if( m_numberApproachPositions == m_approachPositions.size() )//safeguard: will always be true
				{
					for( Int copyIndex = 0; copyIndex < m_numberApproachPositions; ++copyIndex )
					{
						m_approachPositions[copyIndex] = approachBones[copyIndex];
					}
				}
			}
			else
				m_numberApproachPositionBones = 0;

			m_positionsLoaded = TRUE;
		}
		else
		{
			m_numberApproachPositionBones = 0;
			m_positionsLoaded = TRUE;
		}
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Bool DockUpdate::isAllowPassthroughType()
{
	return getDockUpdateModuleData()->m_isAllowPassthrough;
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void DockUpdate::crc( Xfer *xfer )
{

	// extend base class
	UpdateModule::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer Method
	* Version Info:
	* 1: Initial version
	*/
// ------------------------------------------------------------------------------------------------
void DockUpdate::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// call base class
	UpdateModule::xfer( xfer );

	// enter position
	xfer->xferCoord3D( &m_enterPosition );

	// dock position
	xfer->xferCoord3D( &m_dockPosition );

	// exit position
	xfer->xferCoord3D( &m_exitPosition );

	// # approach positions
	xfer->xferInt( &m_numberApproachPositions );

	// positions loaded
	xfer->xferBool( &m_positionsLoaded );

	// approach positions
	Int vectorSize = m_approachPositions.size();
	xfer->xferInt( &vectorSize );
	m_approachPositions.resize(vectorSize);
	Int vectorIndex = 0;
	for( ; vectorIndex < vectorSize; ++vectorIndex )
	{
		// Okay, this is cool.  On save, the size and a bunch of coords will be written.
		// on load, vectorSize will be at 0 from the .size, but will then get set
		// by the xfer, and properly control the number of Coords.
		xfer->xferCoord3D( &m_approachPositions[vectorIndex] );
	}

	// approach position owners
	vectorSize = m_approachPositionOwners.size();
	xfer->xferInt( &vectorSize );
	m_approachPositionOwners.resize(vectorSize);
	for( vectorIndex = 0; vectorIndex < vectorSize; ++vectorIndex )
	{
		xfer->xferObjectID( &m_approachPositionOwners[vectorIndex] );
	}

	// approach positions reached
	vectorSize = m_approachPositionReached.size();
	xfer->xferInt( &vectorSize );
	m_approachPositionReached.resize(vectorSize);
	for( vectorIndex = 0; vectorIndex < vectorSize; ++vectorIndex )
	{
		// Vector of Bool gets packed as bitfield internally
		Bool unpack = m_approachPositionReached[vectorIndex];
		xfer->xferBool( &unpack );
		m_approachPositionReached[vectorIndex] = unpack;
	}

	// active docker
	xfer->xferObjectID( &m_activeDocker );

	// docker inside
	xfer->xferBool( &m_dockerInside );

	// docker crippled
	xfer->xferBool( &m_dockCrippled );

	// dock open
	xfer->xferBool( &m_dockOpen );

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void DockUpdate::loadPostProcess()
{

	// call base class
	UpdateModule::loadPostProcess();

	// TheSuperHackers @bugfix bobtista 30/09/2026 Restore the unsaved approach bone count.
	if( m_positionsLoaded )
	{
		loadDockPositions();
	}

}

