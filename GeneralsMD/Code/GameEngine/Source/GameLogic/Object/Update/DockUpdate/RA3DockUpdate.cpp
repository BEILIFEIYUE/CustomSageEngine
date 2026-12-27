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

// RA3DockUpdate.cpp -- a dock with a line of approach points (RA3DockUpdate.h)

#include "PreRTS.h"

#include <algorithm>

#include "Common/INI.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3DockUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"

namespace
{
enum { AS_MANY_AS_COME = -1, MAX_APPROACH_BONES = 10 };

Bool isZero( const Coord3D &c )
{
	return c.x == 0.0f && c.y == 0.0f && c.z == 0.0f;
}
}

//-------------------------------------------------------------------------------------------------
void RA3DockUpdateModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	UpdateModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "NumberApproachPositions", INI::parseInt, nullptr, offsetof( RA3DockUpdateModuleData, m_numberApproachPositions ) },
		{ "AllowsPassthrough", INI::parseBool, nullptr, offsetof( RA3DockUpdateModuleData, m_allowsPassthrough ) },
		{ "GoToRallyPointAfterDock", INI::parseBool, nullptr, offsetof( RA3DockUpdateModuleData, m_goToRallyPointAfterDock ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3DockUpdate::RA3DockUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_numberApproachPositionBones( -1 ), m_positionsLoaded( FALSE ), m_activeDocker( INVALID_ID ), m_dockerInside( FALSE ),
	m_dockCrippled( FALSE ), m_dockOpen( TRUE )
{
	m_enterPosition.zero();
	m_dockPosition.zero();
	m_exitPosition.zero();
	m_numberApproachPositions = dockData()->m_numberApproachPositions;
	const size_t size = m_numberApproachPositions == AS_MANY_AS_COME ? (size_t)MAX_APPROACH_BONES : (size_t)m_numberApproachPositions;
	Coord3D zero;
	zero.zero();
	m_approachPositions.assign( size, zero );
	m_approachPositionOwners.assign( size, INVALID_ID );
	m_approachPositionReached.assign( size, FALSE );
}

//-------------------------------------------------------------------------------------------------
RA3DockUpdate::~RA3DockUpdate()
{
}

//-------------------------------------------------------------------------------------------------
Int RA3DockUpdate::indexOf( const Object *docker ) const
{
	for (size_t i = 0; i < m_approachPositionOwners.size(); ++i)
		if (m_approachPositionOwners[i] == docker->getID())
			return (Int)i;
	return -1;
}

//-------------------------------------------------------------------------------------------------
/** (6EDEA0; 5F2574) those behind it move up, as far as the next empty point; the last point is empty */
//-------------------------------------------------------------------------------------------------
void RA3DockUpdate::leaveLine( Int positionIndex )
{
	const Int last = (Int)m_approachPositionOwners.size() - 1;
	for (; positionIndex < last && m_approachPositionOwners[positionIndex] != INVALID_ID; ++positionIndex)
	{
		m_approachPositionOwners[positionIndex] = m_approachPositionOwners[positionIndex + 1];
		m_approachPositionReached[positionIndex] = m_approachPositionReached[positionIndex + 1];
	}
	m_approachPositionOwners[last] = INVALID_ID;
	m_approachPositionReached[last] = FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (6EDD90; 5D7286) */
//-------------------------------------------------------------------------------------------------
Bool RA3DockUpdate::isClearToApproach( Object const *docker ) const
{
	if (dockData()->m_numberApproachPositions == AS_MANY_AS_COME)
		return TRUE;
	for (const ObjectID id : m_approachPositionOwners)
		if (id == INVALID_ID || id == docker->getID())
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (785F60; 632DFE) */
//-------------------------------------------------------------------------------------------------
Bool RA3DockUpdate::reserveApproachPosition( Object *docker, Coord3D *position, Int *index )
{
	if (!m_positionsLoaded)
		loadDockPositions();
	if (position == nullptr)
		return FALSE;
	size_t at = 0;
	while (at < m_approachPositionOwners.size() && m_approachPositionOwners[at] != INVALID_ID && m_approachPositionOwners[at] != docker->getID())
		++at;
	if (at == m_approachPositionOwners.size())
	{
		if (dockData()->m_numberApproachPositions != AS_MANY_AS_COME)
			return FALSE;
		m_approachPositions.push_back( m_enterPosition );
		m_approachPositionOwners.push_back( INVALID_ID );
		m_approachPositionReached.push_back( FALSE );
		loadDockPositions();
	}
	m_approachPositionOwners[at] = docker->getID();
	*position = computeApproachPosition( (Int)at, docker );
	*index = (Int)at;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (720D60; 5F242B) */
//-------------------------------------------------------------------------------------------------
Bool RA3DockUpdate::advanceApproachPosition( Object *docker, Coord3D *position, Int *index )
{
	if (!m_positionsLoaded)
		loadDockPositions();
	if (position == nullptr || *index <= 0 || m_approachPositionOwners[*index - 1] != INVALID_ID)
		return FALSE;
	const Int from = *index, to = from - 1;
	m_approachPositionOwners[to] = docker->getID();
	m_approachPositionReached[to] = FALSE;
	m_approachPositionOwners[from] = INVALID_ID;
	m_approachPositionReached[from] = FALSE;
	*position = computeApproachPosition( to, docker );
	*index = to;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (6D8B50; 5C54CE) */
//-------------------------------------------------------------------------------------------------
Bool RA3DockUpdate::isClearToEnter( Object const *docker ) const
{
	return docker->getID() == m_activeDocker;
}

//-------------------------------------------------------------------------------------------------
/** (6EDDF0; 5F24CD) */
//-------------------------------------------------------------------------------------------------
Bool RA3DockUpdate::isClearToAdvance( Object const *docker, Int dockerIndex ) const
{
	return dockerIndex > 0 && m_approachPositionOwners[dockerIndex] == docker->getID() && m_approachPositionReached[dockerIndex] &&
		m_approachPositionOwners[dockerIndex - 1] == INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
/** (70BEF0; 5E8A6F) */
//-------------------------------------------------------------------------------------------------
void RA3DockUpdate::getEnterPosition( Object *docker, Coord3D *position )
{
	if (!m_positionsLoaded)
		loadDockPositions();
	if (position == nullptr)
		return;
	if (isZero( m_enterPosition ))
		*position = docker->isUsingAirborneLocomotor() ? *getObject()->getPosition() : *docker->getPosition();
	else
		getObject()->convertBonePosToWorldPos( &m_enterPosition, nullptr, position, nullptr );
}

//-------------------------------------------------------------------------------------------------
/** (70BFA0; 5E8AE6) without an entry it stays where it is */
//-------------------------------------------------------------------------------------------------
void RA3DockUpdate::getDockPosition( Object *docker, Coord3D *position )
{
	if (!m_positionsLoaded)
		loadDockPositions();
	if (position == nullptr)
		return;
	if (isZero( m_enterPosition ))
		*position = *docker->getPosition();
	else
		getObject()->convertBonePosToWorldPos( &m_dockPosition, nullptr, position, nullptr );
}

//-------------------------------------------------------------------------------------------------
/** (70C020; 5E8B49) */
//-------------------------------------------------------------------------------------------------
void RA3DockUpdate::getExitPosition( Object *docker, Coord3D *position )
{
	if (!m_positionsLoaded)
		loadDockPositions();
	if (position == nullptr)
		return;
	if (isZero( m_enterPosition ))
		*position = *docker->getPosition();
	else
		getObject()->convertBonePosToWorldPos( &m_exitPosition, nullptr, position, nullptr );
}

//-------------------------------------------------------------------------------------------------
/** (6EDE50; 5F2523) */
//-------------------------------------------------------------------------------------------------
void RA3DockUpdate::onApproachReached( Object *docker )
{
	const Int at = indexOf( docker );
	if (at >= 0)
		m_approachPositionReached[at] = TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (739D00; 5FFA61) */
//-------------------------------------------------------------------------------------------------
void RA3DockUpdate::onEnterReached( Object *docker )
{
	const ModelConditionFlags on = MAKE_MODELCONDITION_MASK2( MODELCONDITION_DOCKING_BEGINNING, MODELCONDITION_DOCKING );
	getObject()->setModelConditionFlags( on );
	docker->setModelConditionFlags( on );
	RA3WeaponStatuses::setByEngine( docker, "DOCKING", TRUE );
	m_dockerInside = TRUE;
	const Int at = indexOf( docker );
	if (at >= 0)
		leaveLine( at );
}

//-------------------------------------------------------------------------------------------------
/** (70C0A0; 5E8BAC) */
//-------------------------------------------------------------------------------------------------
void RA3DockUpdate::onDockReached( Object *docker )
{
	getObject()->clearAndSetModelConditionState( MODELCONDITION_DOCKING_BEGINNING, MODELCONDITION_DOCKING_ACTIVE );
	docker->clearAndSetModelConditionState( MODELCONDITION_DOCKING_BEGINNING, MODELCONDITION_DOCKING_ACTIVE );
}

//-------------------------------------------------------------------------------------------------
/** (739DF0; 5FFAE9) */
//-------------------------------------------------------------------------------------------------
void RA3DockUpdate::onExitReached( Object *docker )
{
	const ModelConditionFlags off = MAKE_MODELCONDITION_MASK2( MODELCONDITION_DOCKING_ACTIVE, MODELCONDITION_DOCKING );
	getObject()->clearModelConditionFlags( off );
	docker->clearModelConditionFlags( off );
	RA3WeaponStatuses::setByEngine( docker, "DOCKING", FALSE );
	m_dockerInside = FALSE;
	if (docker->getID() == m_activeDocker)
		m_activeDocker = INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
/** (739ED0; 5FFB52) */
//-------------------------------------------------------------------------------------------------
void RA3DockUpdate::cancelDock( Object *docker )
{
	const ObjectID id = docker->getID();
	const Int at = indexOf( docker );
	if (at >= 0)
		leaveLine( at );
	if (m_activeDocker != id)
		return;
	Object *active = TheGameLogic->findObjectByID( id );
	m_activeDocker = INVALID_ID;
	m_dockerInside = FALSE;
	ModelConditionFlags off;
	off.set( MODELCONDITION_DOCKING );
	off.set( MODELCONDITION_DOCKING_BEGINNING );
	off.set( MODELCONDITION_DOCKING_ACTIVE );
	getObject()->clearModelConditionFlags( off );
	if (active != nullptr)
	{
		active->clearModelConditionFlags( off );
		RA3WeaponStatuses::setByEngine( active, "DOCKING", FALSE );
	}
}

//-------------------------------------------------------------------------------------------------
/** (73A020; 5FFC09) the first of the line that has reached its point is the next to dock */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3DockUpdate::update()
{
	if (m_activeDocker == INVALID_ID && !m_dockCrippled)
	{
		for (size_t i = 0; i < m_approachPositionReached.size(); ++i)
			if (m_approachPositionReached[i])
			{
				m_activeDocker = m_approachPositionOwners[i];
				break;
			}
	}
	else if (getObject()->isKindOf( KINDOF_SUPPLY_SOURCE ))
	{
		// (a worker at a pile stands while it starts)
		const Object *docker = TheGameLogic->findObjectByID( m_activeDocker );
		Drawable *draw = docker != nullptr && docker->isKindOf( KINDOF_DOZER ) && docker->isKindOf( KINDOF_HARVESTER ) ? docker->getDrawable() : nullptr;
		if (draw != nullptr && draw->getModelConditionFlags().test( MODELCONDITION_DOCKING_BEGINNING ))
			draw->clearModelConditionFlags( MAKE_MODELCONDITION_MASK( MODELCONDITION_MOVING ) );
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/** (70C120; 5E8C64) a clear place within 100 of its point; a dock with no points: half its radius from its middle toward
	* the docker */
//-------------------------------------------------------------------------------------------------
Coord3D RA3DockUpdate::computeApproachPosition( Int positionIndex, Object *forWhom )
{
	if (!m_positionsLoaded)
		loadDockPositions();
	Object *us = getObject();
	Coord3D from, to;
	us->convertBonePosToWorldPos( &m_approachPositions[positionIndex], nullptr, &from, nullptr );
	if (m_numberApproachPositionBones == 0 && isZero( m_approachPositions[positionIndex] ))
	{
		const Coord3D &mine = *us->getPosition(), &his = *forWhom->getPosition();
		Vector3 offset( his.x - mine.x, his.y - mine.y, his.z - mine.z );
		offset.Normalize();
		offset = offset * ( us->getGeometryInfo().getMajorRadius() * 0.5f );
		from.x += offset.X;
		from.y += offset.Y;
		from.z += offset.Z;
	}
	FindPositionOptions options;
	const AIUpdateInterface *ai = forWhom->getAI();
	if (ai != nullptr && ai->canPathThroughUnits())
		options.flags = FPF_IGNORE_ALLY_OR_NEUTRAL_UNITS;
	options.minRadius = 0.0f;
	options.maxRadius = 100.0f;
	options.sourceToPathToDest = forWhom;
	if (forWhom->isUsingAirborneLocomotor())
		options.ignoreObject = us;
	return ThePartitionManager->findPositionAround( &from, &options, &to ) ? to : from;
}

//-------------------------------------------------------------------------------------------------
/** (6EDFA0; Command & Conquer 3's 5D734F is not to be read, the protection's) */
//-------------------------------------------------------------------------------------------------
void RA3DockUpdate::loadDockPositions()
{
	const Drawable *draw = getObject()->getDrawable();
	if (draw == nullptr)
		return;
	draw->getPristineBonePositions( "DockStart", 0, &m_enterPosition, nullptr, 1 );
	draw->getPristineBonePositions( "DockAction", 0, &m_dockPosition, nullptr, 1 );
	draw->getPristineBonePositions( "DockEnd", 0, &m_exitPosition, nullptr, 1 );
	if (dockData()->m_numberApproachPositions == AS_MANY_AS_COME)
	{
		m_numberApproachPositionBones = 0;
		if (!isZero( m_enterPosition ))
			for (Coord3D &at : m_approachPositions)
				at = m_enterPosition;
	}
	else
	{
		Coord3D bones[MAX_APPROACH_BONES];
		for (Coord3D &b : bones)
			b.zero();
		const Int count = std::min<Int>( dockData()->m_numberApproachPositions, MAX_APPROACH_BONES );
		m_numberApproachPositionBones = draw->getPristineBonePositions( "DockWaiting", 1, bones, nullptr, count );
		for (Int i = 0; i < count && i < (Int)m_approachPositions.size(); ++i)
			m_approachPositions[i] = bones[i];
	}
	m_positionsLoaded = TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3DockUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method: version 1, initial version (as Zero Hour's DockUpdate: older saves of a refinery are read) */
//-------------------------------------------------------------------------------------------------
void RA3DockUpdate::xfer( Xfer *xfer )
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
	Int size = (Int)m_approachPositions.size();
	xfer->xferInt( &size );
	m_approachPositions.resize( size );
	for (Coord3D &at : m_approachPositions)
		xfer->xferCoord3D( &at );
	size = (Int)m_approachPositionOwners.size();
	xfer->xferInt( &size );
	m_approachPositionOwners.resize( size );
	for (ObjectID &id : m_approachPositionOwners)
		xfer->xferObjectID( &id );
	size = (Int)m_approachPositionReached.size();
	xfer->xferInt( &size );
	m_approachPositionReached.resize( size );
	for (Int i = 0; i < size; ++i)
	{
		Bool reached = m_approachPositionReached[i];
		xfer->xferBool( &reached );
		m_approachPositionReached[i] = reached;
	}
	xfer->xferObjectID( &m_activeDocker );
	xfer->xferBool( &m_dockerInside );
	xfer->xferBool( &m_dockCrippled );
	xfer->xferBool( &m_dockOpen );
}

//-------------------------------------------------------------------------------------------------
void RA3DockUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
	if (m_positionsLoaded)
		loadDockPositions();
}
