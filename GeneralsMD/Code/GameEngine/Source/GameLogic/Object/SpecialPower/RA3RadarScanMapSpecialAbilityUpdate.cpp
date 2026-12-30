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

// RA3RadarScanMapSpecialAbilityUpdate.cpp -- things found all over the map (RA3RadarScanMapSpecialAbilityUpdate.h)

#include "PreRTS.h"

#include "Common/GameUtility.h"
#include "Common/INI.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/GhostObject.h"
#include "GameLogic/Module/RA3RadarScanMapSpecialAbilityUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3ObjectStatuses.h"

/// ScanFilter = <1: not the player's own> [K:<kind's number> | S:<status> | C:<model condition>]...
static void parseScanFilter( INI *ini, void *, void *store, const void * )
{
	RA3RadarScanMapSpecialAbilityUpdateModuleData::ScanFilter f;
	f.notOwn = INI::scanInt( ini->getNextToken() ) != 0;
	for (const char *t = ini->getNextTokenOrNull(); t != nullptr; t = ini->getNextTokenOrNull())
		if (t[0] == 'K')
			f.kinds.push_back( atoi( t + 2 ) );
		else if (t[0] == 'S')
			f.statuses.push_back( AsciiString( t + 2 ) );
		else if (const Int bit = ModelConditionFlags::getSingleBitFromName( t + 2 ); bit >= 0)
			f.conditions.set( bit, 1 );
	static_cast<std::vector<RA3RadarScanMapSpecialAbilityUpdateModuleData::ScanFilter> *>( store )->push_back( f );
}

//-------------------------------------------------------------------------------------------------
void RA3RadarScanMapSpecialAbilityUpdateModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3SpecialAbilityUpdateModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "ScanFilter", parseScanFilter, nullptr, offsetof( RA3RadarScanMapSpecialAbilityUpdateModuleData, m_filters ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3RadarScanMapSpecialAbilityUpdate::RA3RadarScanMapSpecialAbilityUpdate( Thing *thing, const ModuleData *moduleData ) : RA3SpecialAbilityUpdate( thing, moduleData ) { }
RA3RadarScanMapSpecialAbilityUpdate::~RA3RadarScanMapSpecialAbilityUpdate() { }

//-------------------------------------------------------------------------------------------------
/// (719960, 6FE690, 6FE620; 5EE9DA, 5E0E7D, 5E0E0D)
Bool RA3RadarScanMapSpecialAbilityUpdate::takes( const Object *obj ) const
{
	for (const RA3RadarScanMapSpecialAbilityUpdateModuleData::ScanFilter &f : getRA3RadarScanMapSpecialAbilityUpdateModuleData()->m_filters)
	{
		if (f.notOwn && obj->getControllingPlayer() == getObject()->getControllingPlayer())
			continue;
		Bool ok = f.kinds.empty();
		for (size_t i = 0; i < f.kinds.size() && !ok; ++i)
			ok = RA3GameObjectTemplate::of( obj->getTemplate() ).hasGameKindOfBit( f.kinds[i] );
		if (ok && !f.statuses.empty())
		{
			ok = FALSE;
			for (size_t i = 0; i < f.statuses.size() && !ok; ++i)
				ok = RA3WeaponStatuses::has( obj, f.statuses[i].str() );
		}
		if (ok && f.conditions.any())
			ok = obj->getDrawable() != nullptr && obj->getDrawable()->getModelConditionFlags().anyIntersectionWith( f.conditions );
		if (ok)
			return TRUE;
	}
	return FALSE;
}

/// the one cell there (7FB870 with the radius 0), uncovered or covered again
static void look( Int player, const Coord2D &at, Bool on )
{
	Int x, y;
	ThePartitionManager->worldToCell( at.x, at.y, &x, &y );
	if (PartitionCell *cell = ThePartitionManager->getCellAt( x, y ))
	{
		if (on)
			cell->addLooker( player );
		else
			cell->removeLooker( player );
	}
}

//-------------------------------------------------------------------------------------------------
/// (7C9990, 76AF80; 631303, 619840) its tint on the player's screen: how fast it comes and goes is not known (CDBC50, BEA534): none
void RA3RadarScanMapSpecialAbilityUpdate::onTriggered( Object *, const Coord3D & )
{
	Player *player = getObject()->getControllingPlayer();
	if (player == nullptr)
		return;
	m_found.clear();
	const RA3RadarScanMapSpecialAbilityUpdateModuleData *d = getRA3RadarScanMapSpecialAbilityUpdateModuleData();
	RA3Player::of( player )->setRA3ScanTime( d->m_prepTime + d->m_packTime );
	m_player = player->getPlayerIndex();
	for (Object *o = TheGameLogic->getFirstObject(); o != nullptr; o = o->getNextObject())
	{
		PartitionData *where = o->friend_getPartitionData();
		if (where == nullptr || o->isDestroyed() || !takes( o ))
			continue;
		mark( o, TRUE );
		if (GhostObject *ghost = where->getGhostObject())
			ghost->freeSnapShot( m_player );
		if (RA3Player::pausePersonalityOn() && rts::getObservedOrLocalPlayer() == player)
		{
			// (0x76AF80, E1 + E2) local radar scan reveals matching drawables through setFullyObscuredByShroud(FALSE) -> 0x538540
			if (Drawable *draw = o->getDrawable())
				draw->setFullyObscuredByShroud( FALSE );
		}
		if (o->isKindOf( KINDOF_IMMOBILE ))
		{
			const Coord2D at = { o->getPosition()->x, o->getPosition()->y };
			look( m_player, at, TRUE );
			m_uncovered.push_back( at );
		}
		m_found.push_back( o->getID() );
	}
}

//-------------------------------------------------------------------------------------------------
/// (784A40; 631414)
void RA3RadarScanMapSpecialAbilityUpdate::onEnded()
{
	for (const ObjectID id : m_found)
		if (Object *o = TheGameLogic->findObjectByID( id ))
			mark( o, FALSE );
	m_found.clear();
	for (const Coord2D &at : m_uncovered)
		look( m_player, at, FALSE );
	m_uncovered.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3RadarScanMapSpecialAbilityUpdate::onDelete()
{
	onEnded();
	RA3SpecialAbilityUpdate::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3RadarScanMapSpecialAbilityUpdate::crc( Xfer *xfer )
{
	RA3SpecialAbilityUpdate::crc( xfer );
	Int count = (Int)m_found.size();
	xfer->xferInt( &count );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method: version 1, initial version (784B90). The cells' lookers are saved with the cells */
void RA3RadarScanMapSpecialAbilityUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialAbilityUpdate::xfer( xfer );
	UnsignedShort found = (UnsignedShort)m_found.size(), uncovered = (UnsignedShort)m_uncovered.size();
	xfer->xferUnsignedShort( &found );
	xfer->xferUnsignedShort( &uncovered );
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_found.assign( found, INVALID_ID );
		m_uncovered.resize( uncovered );
	}
	for (ObjectID &id : m_found)
		xfer->xferObjectID( &id );
	for (Coord2D &at : m_uncovered)
	{
		xfer->xferReal( &at.x );
		xfer->xferReal( &at.y );
	}
	xfer->xferInt( &m_player );
}
void RA3RadarScanMapSpecialAbilityUpdate::loadPostProcess() { RA3SpecialAbilityUpdate::loadPostProcess(); }
