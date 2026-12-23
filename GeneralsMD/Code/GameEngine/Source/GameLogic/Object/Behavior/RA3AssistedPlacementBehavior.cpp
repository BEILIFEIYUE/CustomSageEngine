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

#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3AssistedPlacementBehavior.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
static AsciiString ra3RestOfFilterLine( INI *ini )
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

//-------------------------------------------------------------------------------------------------
void RA3AssistedPlacementBehaviorModuleData::parseHintFlags( INI *ini, void *, void *store, const void * )
{
	static const char *const NAMES[] = { "NONE", "FACING_TOWARDS", "FACING_AWAY", "ALLOW_SHROUDED" };
	UnsignedInt bits = 0;
	for ( const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull() )
		for ( Int i = 0; i < 4; ++i )
			if ( stricmp( token, NAMES[i] ) == 0 )
				bits |= 1u << i;
	*static_cast<UnsignedInt *>( store ) = bits;
}

//-------------------------------------------------------------------------------------------------
void RA3AssistedPlacementBehaviorModuleData::parseRest( INI *ini, void *, void *store, const void * )
{
	*static_cast<AsciiString *>( store ) = ra3RestOfFilterLine( ini );
}

//-------------------------------------------------------------------------------------------------
void RA3AssistedPlacementBehaviorModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	BehaviorModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "PlacementHint", RA3AssistedPlacementBehaviorModuleData::parseHintFlags, nullptr, offsetof( RA3AssistedPlacementBehaviorModuleData, m_placementHintFlags ) },
		{ "SnappingDistance", INI::parseReal, nullptr, offsetof( RA3AssistedPlacementBehaviorModuleData, m_snappingDistance ) },
		{ "RequirementObjectFilter", RA3AssistedPlacementBehaviorModuleData::parseRest, nullptr, offsetof( RA3AssistedPlacementBehaviorModuleData, m_requirementFilter ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3AssistedPlacementBehavior::RA3AssistedPlacementBehavior( Thing *thing, const ModuleData *moduleData )
	: BehaviorModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3AssistedPlacementBehavior::~RA3AssistedPlacementBehavior()
{
}

//-------------------------------------------------------------------------------------------------
const RA3AssistedPlacementBehaviorModuleData *RA3AssistedPlacementBehavior::dataOf( const ThingTemplate *t )
{
	if ( t == nullptr )
		return nullptr;
	const ModuleInfo &mi = t->getBehaviorModuleInfo();
	for ( Int i = 0; i < mi.getCount(); ++i )
		if ( const RA3AssistedPlacementBehaviorModuleData *d = dynamic_cast<const RA3AssistedPlacementBehaviorModuleData *>( mi.getNthData( i ) ) )
			return d;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
RA3AssistedPlacementBehavior *RA3AssistedPlacementBehavior::of( Object *obj )
{
	if ( obj == nullptr )
		return nullptr;
	for ( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
		if ( RA3AssistedPlacementBehavior *b = dynamic_cast<RA3AssistedPlacementBehavior *>( *m ) )
			return b;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3AssistedPlacementBehavior *RA3AssistedPlacementBehavior::of( const Object *obj )
{
	return of( const_cast<Object *>( obj ) );
}

//-------------------------------------------------------------------------------------------------
void RA3AssistedPlacementBehavior::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3AssistedPlacementBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	BehaviorModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3AssistedPlacementBehavior::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
