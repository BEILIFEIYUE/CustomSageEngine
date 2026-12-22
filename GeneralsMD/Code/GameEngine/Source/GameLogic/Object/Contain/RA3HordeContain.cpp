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
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
RA3HordeContainModuleData::RA3HordeContainModuleData()
	: m_useSlowHordeMovement( TRUE ),
	  m_frontAngle( 6.283f ),
	  m_flankedDelaySeconds( 0.0f ),
	  m_flankedDurationSeconds( 5.0f ),
	  m_meleeAttackLeashDistance( 60.0f ),
	  m_minimumHordeSize( 0 )
{
}

void RA3HordeContainModuleData::parseMember( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
{
	MemberSpec m;
	m.thing = ini->getNextToken();
	const char *cnt = ini->getNextTokenOrNull();
	m.count = cnt ? INI::scanInt( cnt ) : 1;
	static_cast<std::vector<MemberSpec> *>( store )->push_back( m );
}

void RA3HordeContainModuleData::parseRank( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
{
	RankSpec r;
	r.id = INI::scanInt( ini->getNextToken() );
	r.thing = ini->getNextToken();
	for ( const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull() )
	{
		Coord2D place;
		place.x = INI::scanReal( token );
		place.y = INI::scanReal( ini->getNextToken() );
		r.places.push_back( place );
	}
	static_cast<std::vector<RankSpec> *>( store )->push_back( r );
}

void RA3HordeContainModuleData::parseInts( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
{
	for ( const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull() )
		static_cast<std::vector<Int> *>( store )->push_back( INI::scanInt( token ) );
}

void RA3HordeContainModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3TransportContainModuleData::buildFieldParse( p );

	static const FieldParse dataFieldParse[] =
	{
		{ "Member",                   RA3HordeContainModuleData::parseMember, nullptr, offsetof( RA3HordeContainModuleData, m_members ) },
		{ "Rank",                     RA3HordeContainModuleData::parseRank,   nullptr, offsetof( RA3HordeContainModuleData, m_ranks ) },
		{ "ReleaseRanks",             RA3HordeContainModuleData::parseInts,   nullptr, offsetof( RA3HordeContainModuleData, m_releaseRanks ) },
		{ "SlowHordeMovement",        INI::parseBool,                         nullptr, offsetof( RA3HordeContainModuleData, m_useSlowHordeMovement ) },
		{ "UseSlowHordeMovement",     INI::parseBool,                         nullptr, offsetof( RA3HordeContainModuleData, m_useSlowHordeMovement ) },
		{ "FrontAngle",               INI::parseReal,                         nullptr, offsetof( RA3HordeContainModuleData, m_frontAngle ) },
		{ "FlankedDelaySeconds",      INI::parseReal,                         nullptr, offsetof( RA3HordeContainModuleData, m_flankedDelaySeconds ) },
		{ "FlankedDurationSeconds",   INI::parseReal,                         nullptr, offsetof( RA3HordeContainModuleData, m_flankedDurationSeconds ) },
		{ "MeleeAttackLeashDistance", INI::parseReal,                         nullptr, offsetof( RA3HordeContainModuleData, m_meleeAttackLeashDistance ) },
		{ "MinimumHordeSize",         INI::parseUnsignedInt,                  nullptr, offsetof( RA3HordeContainModuleData, m_minimumHordeSize ) },
		{ "Formation",                INI::parseAsciiString,                  nullptr, offsetof( RA3HordeContainModuleData, m_formation ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3HordeContain::RA3HordeContain( Thing *thing, const ModuleData *moduleData )
	: RA3TransportContain( thing, moduleData )
{
}

RA3HordeContain::~RA3HordeContain()
{
}

RA3HordeContain *RA3HordeContain::of( const Object *obj )
{
	static const NameKeyType key = NAMEKEY( "RA3HordeContain" );
	return obj ? static_cast<RA3HordeContain *>( obj->findUpdateModule( key ) ) : nullptr;
}

UpdateSleepTime RA3HordeContain::update()
{
	return RA3TransportContain::update();
}

void RA3HordeContain::crc( Xfer *xfer ) { RA3TransportContain::crc( xfer ); }

void RA3HordeContain::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3TransportContain::xfer( xfer );
}

void RA3HordeContain::loadPostProcess() { RA3TransportContain::loadPostProcess(); }
