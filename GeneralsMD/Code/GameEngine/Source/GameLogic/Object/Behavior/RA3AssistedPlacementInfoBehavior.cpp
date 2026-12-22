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
#include "GameLogic/Module/RA3AssistedPlacementInfoBehavior.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
static AsciiString ra3InfoRestOfLine( INI *ini )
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
void RA3AssistedPlacementInfoBehaviorModuleData::parseHintObject( INI *ini, void *, void *store, const void * )
{
	HintObject h;
	h.displayObject = ini->getNextToken();
	h.opacity = INI::scanReal( ini->getNextToken() );
	h.shaders = INI::scanBool( ini->getNextToken() );
	const char *player = ini->getNextToken();
	if ( strcmp( player, "-" ) != 0 )
		h.playerTemplate = player;
	h.filter = ra3InfoRestOfLine( ini );
	static_cast<std::vector<HintObject> *>( store )->push_back( h );
}

//-------------------------------------------------------------------------------------------------
void RA3AssistedPlacementInfoBehaviorModuleData::parseRestriction( INI *ini, void *, void *store, const void * )
{
	Restriction *r = static_cast<Restriction *>( store );
	r->set = TRUE;
	r->radius = INI::scanReal( ini->getNextToken() );
	r->filter = ra3InfoRestOfLine( ini );
}

//-------------------------------------------------------------------------------------------------
void RA3AssistedPlacementInfoBehaviorModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	BehaviorModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "SuggestedOffset", INI::parseCoord3D, nullptr, offsetof( RA3AssistedPlacementInfoBehaviorModuleData, m_suggestedOffset ) },
		{ "AllowShrouded", INI::parseBool, nullptr, offsetof( RA3AssistedPlacementInfoBehaviorModuleData, m_allowShrouded ) },
		{ "PlacementRestriction", RA3AssistedPlacementInfoBehaviorModuleData::parseRestriction, nullptr, offsetof( RA3AssistedPlacementInfoBehaviorModuleData, m_restriction ) },
		{ "HintObject", RA3AssistedPlacementInfoBehaviorModuleData::parseHintObject, nullptr, offsetof( RA3AssistedPlacementInfoBehaviorModuleData, m_hints ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3AssistedPlacementInfoBehavior::RA3AssistedPlacementInfoBehavior( Thing *thing, const ModuleData *moduleData )
	: BehaviorModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3AssistedPlacementInfoBehavior::~RA3AssistedPlacementInfoBehavior()
{
}

//-------------------------------------------------------------------------------------------------
const RA3AssistedPlacementInfoBehaviorModuleData *RA3AssistedPlacementInfoBehavior::dataOf( const ThingTemplate *t )
{
	if ( t == nullptr )
		return nullptr;
	const ModuleInfo &mi = t->getBehaviorModuleInfo();
	for ( Int i = 0; i < mi.getCount(); ++i )
		if ( const RA3AssistedPlacementInfoBehaviorModuleData *d = dynamic_cast<const RA3AssistedPlacementInfoBehaviorModuleData *>( mi.getNthData( i ) ) )
			return d;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
RA3AssistedPlacementInfoBehavior *RA3AssistedPlacementInfoBehavior::of( Object *obj )
{
	if ( obj == nullptr )
		return nullptr;
	for ( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
		if ( RA3AssistedPlacementInfoBehavior *b = dynamic_cast<RA3AssistedPlacementInfoBehavior *>( *m ) )
			return b;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3AssistedPlacementInfoBehavior *RA3AssistedPlacementInfoBehavior::of( const Object *obj )
{
	return of( const_cast<Object *>( obj ) );
}

//-------------------------------------------------------------------------------------------------
void RA3AssistedPlacementInfoBehavior::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3AssistedPlacementInfoBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	BehaviorModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3AssistedPlacementInfoBehavior::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
