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

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/CC3ConstructionQueue.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Object.h"

void CC3ConstructionQueueModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	UpdateModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "Queues", INI::parseAsciiStringVector, nullptr, offsetof( CC3ConstructionQueueModuleData, m_queues ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

CC3ConstructionQueue::CC3ConstructionQueue( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	m_queue = new RA3ConstructionQueue( getObject(), getCC3ConstructionQueueModuleData()->m_queues );
}

CC3ConstructionQueue::~CC3ConstructionQueue()
{
	delete m_queue;
	m_queue = nullptr;
}

RA3ConstructionQueue *CC3ConstructionQueue::queueOf( const Object *obj )
{
	if ( obj == nullptr )
		return nullptr;
	static const NameKeyType key = NAMEKEY( "CC3ConstructionQueue" );
	const CC3ConstructionQueue *mod = static_cast<const CC3ConstructionQueue *>( obj->findUpdateModule( key ) );
	return mod ? mod->getQueue() : nullptr;
}

UpdateSleepTime CC3ConstructionQueue::update()
{
	if ( m_queue && m_queue->isAwake() && !getObject()->getDisabledFlags().any() )
		m_queue->stepUpdate();
	return UPDATE_SLEEP_NONE;
}

void CC3ConstructionQueue::onDie( const DamageInfo *damageInfo )
{
	if ( m_queue )
		m_queue->onDie( damageInfo );
}

void CC3ConstructionQueue::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

void CC3ConstructionQueue::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	if ( m_queue )
		m_queue->xfer( xfer );
}

void CC3ConstructionQueue::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
