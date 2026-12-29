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

// FILE: RA3Radar.cpp
// Desc: Red Alert 3's radar (RA3Radar.h)

#include "Common/AudioEventRTS.h"
#include "Common/Debug.h"
#include "Common/GlobalData.h"
#include "Common/RA3Game.h"
#include "Common/GameUtility.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/SageAssetDatabase.h"
#include "Common/SageAssetManager.h"
#include "Common/SageEnums.h"
#include "Common/SageGame.h"
#include "Common/Team.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3SpecialDisguiseUpdate.h"
#include "GameLogic/Module/RA3TiberiumCrystalBehavior.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameClient/ClientRandomValue.h"
#include "GameClient/Color.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameWindow.h"
#include "GameClient/Image.h"
#include "GameClient/Line2D.h"
#include "GameClient/TerrainRoads.h"
#include "GameClient/TerrainVisual.h"
#include "GameClient/Water.h"
#include "GameClient/RA3TacticalUIData.h"
#include "GameClient/RA3UIData.h"
#include "W3DDevice/GameClient/Module/RA3ModelDraw.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"
#include "W3DDevice/Common/W3DRadar.h"
#include "W3DDevice/Common/RA3Radar.h"
#include "Common/SageW3D.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/RA3/RA3Terrain.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "WW3D2/texture.h"
#include "WW3D2/gfxcaps.h"
#include "WW3D2/vulkan/vk8_core.h"
#include "WWMath/vector2i.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>

static Bool cc3RadarOn()
{
	const char *v = getenv("GGC_CC3_RADAR_OLD");
	return Sage::tiberiumGame() && TheGlobalData && TheGlobalData->m_ra3Only && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
W3DRadar *W3DRadar::create()
{
	if( TheGlobalData && TheGlobalData->m_ra3Only )
		return NEW RA3Radar;
	return NEW W3DRadar;
}

//-------------------------------------------------------------------------------------------------
RA3Radar::RA3Radar() : m_ra3ArtTexture( nullptr ), m_ra3ArtImage( nullptr ), m_ra3SpecialFrame( 0 )
{
}

//-------------------------------------------------------------------------------------------------
RA3Radar::~RA3Radar()
{
	releaseArt();
}

//-------------------------------------------------------------------------------------------------
void RA3Radar::releaseArt()
{
	if( m_ra3ArtTexture )
		m_ra3ArtTexture->Release_Ref();
	m_ra3ArtTexture = nullptr;
	deleteInstance(m_ra3ArtImage);
	m_ra3ArtImage = nullptr;
	m_ra3ArtMap.clear();
	m_ra3Border = nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3Radar::deleteResources()
{
	W3DRadar::deleteResources();
	releaseArt();
}

//-------------------------------------------------------------------------------------------------
void RA3Radar::reset()
{
	W3DRadar::reset();
	// OpenCNC (Red Alert 3, R10.8): what the player has seen of the objects
	m_ra3Seen.clear();
	m_ra3Special.clear();
	m_cc3ObjectsFrame = ~0u;
}

void RA3Radar::newMap( TerrainLogic *terrain )
{
	W3DRadar::newMap( terrain );
	m_cc3ObjectsFrame = ~0u;
	if( cc3RadarOn() && terrain != nullptr && m_ra3ArtImage == nullptr )
		cc3BuildTerrainTexture( terrain );
}

void RA3Radar::refreshTerrain( TerrainLogic *terrain )
{
	W3DRadar::refreshTerrain( terrain );
	if( cc3RadarOn() && terrain != nullptr && m_ra3ArtImage == nullptr )
		cc3BuildTerrainTexture( terrain );
}

void RA3Radar::refreshObjects()
{
	if( cc3RadarOn() )
	{
		cc3UpdateObjectsTexture();
		return;
	}
	W3DRadar::refreshObjects();
}

void RA3Radar::draw( Int pixelX, Int pixelY, Int width, Int height )
{
	if( cc3RadarOn() && !rts::localPlayerHasRadar() )
	{
		Player *seenBy = rts::getObservedOrLocalPlayer();
		if( seenBy && RA3Player::of( seenBy )->ra3RadarJamSeconds() > 0 )
		{
			m_drawRegion.lo.x = pixelX;
			m_drawRegion.lo.y = pixelY;
			m_drawRegion.hi.x = pixelX + width;
			m_drawRegion.hi.y = pixelY + height;
			ICoord2D ul, lr;
			findDrawPositions( pixelX, pixelY, width, height, &ul, &lr );
			cc3DrawOwnLook( ul, lr );
			return;
		}
	}
	W3DRadar::draw( pixelX, pixelY, width, height );
}

/// a TGA file's pixels (uncompressed or run-length, 24 or 32 bits): ARGB, the top row first
static Bool decodeTga( const std::vector<uint8_t> &f, Int &width, Int &height, std::vector<UnsignedInt> &argb )
{
	if( f.size() < 18 )
		return FALSE;
	const Int idLength = f[ 0 ], colorMapType = f[ 1 ], type = f[ 2 ];
	width = f[ 12 ] | (f[ 13 ] << 8);
	height = f[ 14 ] | (f[ 15 ] << 8);
	const Int bits = f[ 16 ];
	const Bool topFirst = (f[ 17 ] & 0x20) != 0;
	if( colorMapType != 0 || (type != 2 && type != 10) || (bits != 24 && bits != 32) || width <= 0 || height <= 0 ||
			width > 4096 || height > 4096 )
		return FALSE;
	const size_t bytes = bits / 8, total = static_cast<size_t>( width ) * height;
	size_t p = 18 + idLength;
	auto pixel = [&]( size_t at ) -> UnsignedInt
	{
		const UnsignedInt a = bytes == 4 ? f[ at + 3 ] : 255;
		return (a << 24) | (static_cast<UnsignedInt>( f[ at + 2 ] ) << 16) | (static_cast<UnsignedInt>( f[ at + 1 ] ) << 8) | f[ at ];
	};
	std::vector<UnsignedInt> read( total );
	size_t n = 0;
	if( type == 2 )
	{
		if( p + total * bytes > f.size() )
			return FALSE;
		for( ; n < total; ++n, p += bytes )
			read[ n ] = pixel( p );
	}
	else
	{
		while( n < total && p < f.size() )
		{
			const Int head = f[ p++ ];
			const size_t count = (head & 0x7f) + 1;
			if( head & 0x80 )
			{
				if( p + bytes > f.size() )
					return FALSE;
				const UnsignedInt v = pixel( p );
				p += bytes;
				for( size_t k = 0; k < count && n < total; ++k )
					read[ n++ ] = v;
			}
			else
			{
				if( p + count * bytes > f.size() )
					return FALSE;
				for( size_t k = 0; k < count && n < total; ++k, p += bytes )
					read[ n++ ] = pixel( p );
			}
		}
		if( n < total )
			return FALSE;
	}
	argb.resize( total );
	for( Int y = 0; y < height; ++y )
	{
		const Int from = topFirst ? y : height - 1 - y;
		memcpy( &argb[ static_cast<size_t>( y ) * width ], &read[ static_cast<size_t>( from ) * width ], width * sizeof( UnsignedInt ) );
	}
	return TRUE;
}

// ------------------------------------------------------------------------------------------------
/** The map's picture, <map>_art.tga beside its .map in the game's archives (also its preview in the skirmish's
	* setup): Red Alert 3's radar shows it over the map's extent, as it is. None: the terrain built from the map */
// ------------------------------------------------------------------------------------------------
void RA3Radar::loadMapPicture( TerrainLogic *terrain )
{
	AsciiString map = terrain ? terrain->getSourceFilename() : AsciiString::TheEmptyString;
	if( map.isEmpty() )
		map = TheGlobalData->m_mapName;
	map = RA3Game::originalMap( map );
	const Sage::Asset *border = borderPicture();
	if( map == m_ra3ArtMap && m_ra3ArtImage && border == m_ra3Border )
	{
		ra3PlacePicture( terrain );
		return;
	}
	if( m_ra3ArtTexture )
		m_ra3ArtTexture->Release_Ref();
	m_ra3ArtTexture = nullptr;
	deleteInstance( m_ra3ArtImage );
	m_ra3ArtImage = nullptr;
	m_ra3ArtMap = map;
	m_ra3Border = border;
	if( map.isEmpty() || TheSageAssetManager == nullptr )
		return;
	if( border )
	{
		const Sage::Asset *texture = border->reference( 8 );
		const uint8_t *dds = nullptr;
		uint32_t size = 0;
		Int w = 0, h = 0;
		std::vector<uint8_t> bgra;
		if( texture && Sage::textureDDS( *texture, dds, size ) && RA3Terrain::ddsPixels( dds, size, w, h, bgra ) )
		{
			std::vector<UnsignedInt> argb( static_cast<size_t>( w ) * h );
			memcpy( argb.data(), bgra.data(), bgra.size() );
			for( UnsignedInt &c : argb )
				c |= 0xff000000;
			ra3MakePicture( w, h, argb, border->instanceName() );
			ra3PlacePicture( terrain );
			return;
		}
	}

	// <folder>\<name>.map -> <folder>\<name>_art.tga
	std::string path = map.str();
	const size_t slash = path.find_last_of( "\\/" );
	std::string name = slash == std::string::npos ? path : path.substr( slash + 1 );
	if( name.size() > 4 && _stricmp( name.c_str() + name.size() - 4, ".map" ) == 0 )
		name.resize( name.size() - 4 );
	path = (slash == std::string::npos ? std::string() : path.substr( 0, slash + 1 )) + name + "_art.tga";

	std::vector<uint8_t> file;
	SageAssetManager *mgr = SageAssetManager::mapManager();
	bool ok = mgr && mgr->files().read( path, file ) && !file.empty();
	if( !ok && TheSageAssetManager && mgr != TheSageAssetManager )
		ok = TheSageAssetManager->files().read( path, file ) && !file.empty();
	if( !ok && TheRauAssetManager && mgr != TheRauAssetManager )
		ok = TheRauAssetManager->files().read( path, file ) && !file.empty();
	if( !ok )
	{
		DEBUG_LOG(( "[ra3radar] no picture of the map (%s)", path.c_str() ));
		fprintf( stderr, "[ra3radar] no picture of the map (%s): the terrain's colours\n", path.c_str() );
		return;
	}
	if( Sage::isRefPack( file.data(), file.size() ) )
	{
		std::vector<uint8_t> plain;
		std::string error;
		if( !Sage::refPackDecompress( file.data(), file.size(), plain, error ) )
			return;
		file.swap( plain );
	}
	Int w = 0, h = 0;
	std::vector<UnsignedInt> argb;
	if( !decodeTga( file, w, h, argb ) )
	{
		fprintf( stderr, "[ra3radar] %s: not a picture it reads\n", path.c_str() );
		return;
	}

	ra3MakePicture( w, h, argb, path.c_str() );
	ra3PlacePicture( terrain );
}

// ------------------------------------------------------------------------------------------------
/** (A85870, A99B30) of the map's own pictures, RadarTerrainImage: +4 the number of the border it is of, +8 its texture, +12 its size
	* and +20 its place there (pixels), +28 the texture's size, +36 turned (no map has it so): the one whose border holds what is played
	* in now, that covers most of it; nullptr: none */
// ------------------------------------------------------------------------------------------------
const Sage::Asset *RA3Radar::borderPicture() const
{
	SageAssetManager *mgr = SageAssetManager::mapManager();
	const Sage::Asset *best = nullptr;
	Real most = 0.0f;
	if( mgr == nullptr || !RA3Scripts::mapBordersOn() )
		return nullptr;
	for( const Sage::Asset *a : mgr->database().all( Sage::hash( "RadarTerrainImage" ) ) )
	{
		Region3D b;
		if( !mgr->database().ensureData( a ) || a->size < 37 || !RA3Scripts::mapBorderWorldRegion( static_cast<Int>( a->u32( 4 ) ), b ) ||
				b.lo.x > m_mapExtent.lo.x || b.lo.y > m_mapExtent.lo.y || b.hi.x < m_mapExtent.hi.x || b.hi.y < m_mapExtent.hi.y )
			continue;
		const Real part = m_mapExtent.width() * m_mapExtent.height() / ((b.hi.x - b.lo.x) * (b.hi.y - b.lo.y));
		if( part > most )
		{
			most = part;
			best = a;
		}
	}
	return best;
}

void RA3Radar::ra3MakePicture( Int w, Int h, const std::vector<UnsignedInt> &argb, const char *what )
{
	m_ra3ArtTexture = MSGNEW("TextureClass") TextureClass( w, h, m_terrainTextureFormat, MIP_LEVELS_1 );
	SurfaceClass *surface = m_ra3ArtTexture ? m_ra3ArtTexture->Get_Surface_Level() : nullptr;
	if( surface == nullptr )
		return;
	SurfaceClass::SurfaceDescription surfaceDesc;
	surface->Get_Description( surfaceDesc );
	int pitch;
	void *pBits = surface->Lock( &pitch );
	const unsigned int bytesPerPixel = Get_Bytes_Per_Pixel( surfaceDesc.Format );
	for( Int y = 0; y < h; ++y )
		for( Int x = 0; x < w; ++x )
			surface->Draw_Pixel( x, y, ARGB_Color_To_WW3D_Color( surfaceDesc.Format, argb[ static_cast<size_t>( y ) * w + x ] ),
													 bytesPerPixel, pBits, pitch );
	surface->Unlock();
	REF_PTR_RELEASE( surface );

	// (its top row the map's top: unlike the terrain texture, not turned over)
	m_ra3ArtImage = newInstance(Image);
	Region2D uv;
	uv.lo.x = 0.0f;
	uv.lo.y = 0.0f;
	uv.hi.x = 1.0f;
	uv.hi.y = 1.0f;
	m_ra3ArtImage->setStatus( IMAGE_STATUS_RAW_TEXTURE );
	m_ra3ArtImage->setRawTextureData( m_ra3ArtTexture );
	m_ra3ArtImage->setUV( &uv );
	m_ra3ArtImage->setTextureWidth( w );
	m_ra3ArtImage->setTextureHeight( h );
	ICoord2D size;
	size.x = w;
	size.y = h;
	m_ra3ArtImage->setImageSize( &size );
	fprintf( stderr, "[ra3radar] the map's picture %s (%d x %d)\n", what, w, h );
}

// ------------------------------------------------------------------------------------------------
/** (A99B30, E1) the picture is of the whole map, its rim too (5C6360): the part of it that is played in now */
// ------------------------------------------------------------------------------------------------
void RA3Radar::ra3PlacePicture( TerrainLogic *terrain )
{
	if( m_ra3ArtImage == nullptr || terrain == nullptr || !RA3Scripts::mapBordersOn() )
		return;
	// CC3 1.9 IDA 0x007E9B01 + 0x00A12603 (E2): CC3 <map>_art.tga covers playable mapExtent directly with full (0..1) UVs.
	if( cc3RadarOn() && m_ra3Border == nullptr )
	{
		Region2D fullUv;
		fullUv.lo.x = 0.0f;
		fullUv.lo.y = 0.0f;
		fullUv.hi.x = 1.0f;
		fullUv.hi.y = 1.0f;
		m_ra3ArtImage->setUV( &fullUv );
		return;
	}
	Region3D all;
	if( m_ra3Border == nullptr || !RA3Scripts::mapBorderWorldRegion( static_cast<Int>( m_ra3Border->u32( 4 ) ), all ) )
		terrain->getExtentIncludingBorder( &all );
	const Real w = all.hi.x - all.lo.x, h = all.hi.y - all.lo.y;
	if( w <= 0.0f || h <= 0.0f )
		return;
	Region2D uv;
	uv.lo.x = (m_mapExtent.lo.x - all.lo.x) / w;
	uv.hi.x = (m_mapExtent.hi.x - all.lo.x) / w;
	uv.lo.y = (all.hi.y - m_mapExtent.hi.y) / h;
	uv.hi.y = (all.hi.y - m_mapExtent.lo.y) / h;
	if( m_ra3Border )
	{
		// (its part of the texture)
		const Real tw = static_cast<Real>( std::max( 1u, m_ra3Border->u32( 28 ) ) ), th = static_cast<Real>( std::max( 1u, m_ra3Border->u32( 32 ) ) );
		const Real x = m_ra3Border->u32( 20 ) / tw, y = m_ra3Border->u32( 24 ) / th, sx = m_ra3Border->u32( 12 ) / tw, sy = m_ra3Border->u32( 16 ) / th;
		uv.lo.x = x + uv.lo.x * sx;
		uv.hi.x = x + uv.hi.x * sx;
		uv.lo.y = y + uv.lo.y * sy;
		uv.hi.y = y + uv.hi.y * sy;
	}
	m_ra3ArtImage->setUV( &uv );
}

// ------------------------------------------------------------------------------------------------
/** A point of the world in the window (the radar's map at ul, width x height) */
// ------------------------------------------------------------------------------------------------
Bool RA3Radar::ra3InArea( const Coord3D &pos ) const	///< (6FC1A0) not what stands outside the area that is played in
{
	return !RA3Scripts::mapBordersOn() || (pos.x > m_mapExtent.lo.x && pos.x < m_mapExtent.hi.x && pos.y > m_mapExtent.lo.y && pos.y < m_mapExtent.hi.y);
}

void RA3Radar::ra3PixelOf( const Coord3D *world, const ICoord2D &ul, Int width, Int height, Real &x, Real &y ) const
{
	const Real ex = m_mapExtent.width() > 0 ? m_mapExtent.width() : 1.0f;
	const Real ey = m_mapExtent.height() > 0 ? m_mapExtent.height() : 1.0f;
	x = ul.x + (world->x - m_mapExtent.lo.x) / ex * width;
	y = ul.y + (1.0f - (world->y - m_mapExtent.lo.y) / ey) * height;
}

// ------------------------------------------------------------------------------------------------
/** UIRadarObjectsLayer's special icons: an ore mine (ORE_NODE: here the supply sources) Radar_icon_resourcenode, a
	* tech building (NEUTRAL_TECH: here TECH_BUILDING) Radar_icon_techstructure; the image's top left at its position
	* plus ImageOffset. (Its commandos' Radar_icon_commando: the engine has no COMMANDO kind) */
// ------------------------------------------------------------------------------------------------
struct RA3RadarIcon
{
	const char *image;
	Real dx, dy;
};
static const RA3RadarIcon *ra3IconOf( const Object *obj )
{
	static const RA3RadarIcon ORE = { "Radar_icon_resourcenode", -6.5f, -6.5f };
	static const RA3RadarIcon TECH = { "Radar_icon_techstructure", -6.5f, -5.0f };
	// (a tech building first: an oil derrick is a supply source too, the original shows it as a tech building)
	if( obj->isKindOf( KINDOF_TECH_BUILDING ) )
		return &TECH;
	if( obj->isKindOf( KINDOF_SUPPLY_SOURCE ) )
		return &ORE;
	return nullptr;
}

void RA3Radar::ra3FindSpecial()
{
	m_ra3Special.clear();
	for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
		if( ra3IconOf( obj ) && !obj->isEffectivelyDead() )
			m_ra3Special.push_back( static_cast<UnsignedInt>( obj->getID() ) );
}

// ------------------------------------------------------------------------------------------------
/** The objects on it: the structures, then the units, as squares with a black edge */
// ------------------------------------------------------------------------------------------------
void RA3Radar::ra3DrawObjects( const ICoord2D &ul, Int width, Int height )
{
	Player *player = rts::getObservedOrLocalPlayer();
	if( player == nullptr )
		return;
	// (B198A0; 7D32C1, A19DAC) hacked: not drawn anew
	if( RA3Player::of( player )->isRA3RadarHacked() )
	{
		for( const Dot &d : m_ra3Dots )
			TheDisplay->drawFillRect( ul.x + d.x, ul.y + d.y, d.w, d.h, d.color );
		return;
	}
	m_ra3Dots.clear();
	const auto dot = [&]( Int x, Int y, Int w, Int h, Color color )
	{
		m_ra3Dots.push_back( Dot{ x - ul.x, y - ul.y, w, h, color } );
		TheDisplay->drawFillRect( x, y, w, h, color );
	};
	const Int playerIndex = player->getPlayerIndex();
	const Real perWorld = m_mapExtent.width() > 0 ? width / m_mapExtent.width() : 0.0f;
	// (UIRadarObjectsLayer: MinUnitDotSize 3, MinStructureDotSize 5)
	enum { MIN_UNIT = 3, MIN_STRUCTURE = 5 };
	const Color black = GameMakeColor( 0, 0, 0, 255 );
	const Color white = GameMakeColor( 255, 255, 255, 255 );
	const Color bracket = GameMakeColor( 200, 200, 200, 255 );
	const RadarObject *lists[ 2 ] = { m_objectList, m_localObjectList };
	for( Int pass = 0; pass < 2; ++pass )
	{
		const Bool structures = pass == 0;
		for( Int l = 0; l < 2; ++l )
		{
			for( const RadarObject *rObj = lists[ l ]; rObj; rObj = rObj->friend_getNext() )
			{
				const Object *obj = rObj->friend_getObject();
				if( obj == nullptr || obj->isKindOf( KINDOF_STRUCTURE ) != structures || ra3IconOf( obj ) || !ra3InArea( *obj->getPosition() ) )
					continue;
				if( rObj->isTemporarilyHidden() )
					continue;
				// under the fog: only the neutral structures (the civilians' buildings) stay on it, half as bright again
				// while the player has never seen them (the original's: 0.25 of their colour far off, 0.5 by its base).
				// (R11.4, the user's issue 33) as the player last saw them: neutral then, in their colour then (one taken
				// in the fog stays as it was until he sees it again)
				const ObjectShroudStatus shroud = obj->getShroudedStatus( playerIndex );
				const RA3GhostSnapshot *ghost = shroud == OBJECTSHROUD_FOGGED ? RA3GhostSnapshot::shownFor( obj->getID() ) : nullptr;
				const Bool neutral = ghost ? ghost->wasNeutral() : player->getRelationship( obj->getTeam() ) == NEUTRAL;
				if( shroud > OBJECTSHROUD_PARTIAL_CLEAR && (shroud != OBJECTSHROUD_FOGGED || !structures || !neutral) )
					continue;
				const UnsignedInt id = static_cast<UnsignedInt>( obj->getID() );
				Bool unseen = FALSE;
				if( shroud <= OBJECTSHROUD_PARTIAL_CLEAR )
					m_ra3Seen.insert( id );
				else
					unseen = m_ra3Seen.find( id ) == m_ra3Seen.end();
				if( obj->getRadarPriority() == RADAR_PRIORITY_LOCAL_UNIT_ONLY && obj->getControllingPlayer() != player &&
						player->isPlayerActive() )
					continue;
				if( player->getRelationship( obj->getTeam() ) == ENEMIES && obj->testStatus( OBJECT_STATUS_STEALTHED ) &&
						!obj->testStatus( OBJECT_STATUS_DETECTED ) && !obj->testStatus( OBJECT_STATUS_DISGUISED ) )
					continue;

				Real x, y;
				ra3PixelOf( obj->getPosition(), ul, width, height, x, y );
				const GeometryInfo &g = obj->getGeometryInfo();
				const Real across = 2.0f * (std::max)( g.getMajorRadius(), g.getMinorRadius() ) * perWorld;
				const Drawable *d = obj->getDrawable();
				const Bool selected = d && d->isSelected();
				// (a selected structure 4 pixels larger, in brackets: the original's selected construction yard, 120 units
				// across, is 8 white pixels where it would be 5; a selected unit only white, the units close together)
				const Bool bracketed = selected && structures;
				const Int side = (std::max)( structures ? (Int)MIN_STRUCTURE : (Int)MIN_UNIT, (Int)REAL_TO_INT( across + 0.5f ) ) +
												 (bracketed ? 4 : 0);
				const Int x0 = REAL_TO_INT_FLOOR( x - side * 0.5f + 0.5f ), y0 = REAL_TO_INT_FLOOR( y - side * 0.5f + 0.5f );
				dot( x0 - 1, y0 - 1, side + 2, side + 2, black );
				Color color = selected ? white : ((ghost ? (Color)ghost->color() : rObj->getColor()) | 0xff000000);
				if( unseen )
					color = 0xff000000 | ((color >> 1) & 0x007f7f7f);
				dot( x0, y0, side, side, color );
				if( bracketed )
				{
					// in four brackets just outside its edge
					const Int arm = 5, thick = 2, out = 1;
					const Int bx0 = x0 - out - thick, by0 = y0 - out - thick, bx1 = x0 + side + out, by1 = y0 + side + out;
					const Int xs[ 2 ] = { bx0, bx1 - arm + thick }, ys[ 2 ] = { by0, by1 - arm + thick };
					for( Int c = 0; c < 2; ++c )
						for( Int r = 0; r < 2; ++r )
						{
							const Int hx = xs[ c ], vy = ys[ r ];
							const Int hy = r == 0 ? by0 : by1, vx = c == 0 ? bx0 : bx1;
							dot( hx - 1, hy - 1, arm + 2, thick + 2, black );
							dot( vx - 1, vy - 1, thick + 2, arm + 2, black );
						}
					for( Int c = 0; c < 2; ++c )
						for( Int r = 0; r < 2; ++r )
						{
							const Int hx = xs[ c ], vy = ys[ r ];
							const Int hy = r == 0 ? by0 : by1, vx = c == 0 ? bx0 : bx1;
							dot( hx, hy, arm, thick, bracket );
							dot( vx, vy, thick, arm, bracket );
						}
				}
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** The view's box: where the window's corners meet the ground, an orange-yellow line glowing */
// ------------------------------------------------------------------------------------------------
void RA3Radar::ra3DrawViewBox( const ICoord2D &ul, Int width, Int height )
{
	Coord3D world[ 4 ];
	if( TheTacticalView->getScreenCornerWorldPointsAtZ( &world[ 0 ], &world[ 1 ], &world[ 2 ], &world[ 3 ],
																										getTerrainAverageZ() ) == PlaneClass::NO_INTERSECTION )
		return;
	ICoord2D corner[ 4 ];
	for( Int k = 0; k < 4; ++k )
	{
		Real x, y;
		ra3PixelOf( &world[ k ], ul, width, height, x, y );
		corner[ k ].x = REAL_TO_INT_FLOOR( x + 0.5f );
		corner[ k ].y = REAL_TO_INT_FLOOR( y + 0.5f );
	}
	// (the original's: an orange glow, a yellow line, its middle pale)
	const Real widths[ 3 ] = { 6.0f, 3.0f, 1.0f };
	const Color colors[ 3 ] = { GameMakeColor( 230, 130, 30, 100 ), GameMakeColor( 250, 210, 70, 255 ),
															GameMakeColor( 255, 255, 190, 255 ) };
	for( Int pass = 0; pass < 3; ++pass )
		for( Int k = 0; k < 4; ++k )
		{
			ICoord2D a = corner[ k ], b = corner[ (k + 1) % 4 ], ca, cb;
			if( ClipLine2D( &a, &b, &ca, &cb, &m_drawRegion ) )
				TheDisplay->drawLine( ca.x, ca.y, cb.x, cb.y, widths[ pass ], colors[ pass ] );
		}
}

void RA3Radar::ra3DrawEvents( const ICoord2D &ul, Int width, Int height )
{
	if (!TheGameLogic || !TheDisplay)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	for (Int i = 0; i < MAX_RADAR_EVENTS; ++i)
	{
		RadarEvent &ev = m_event[i];
		if (!ev.active || ev.type == RADAR_EVENT_FAKE || !ra3InArea(ev.worldLoc))
			continue;
		if (!ev.soundPlayed && ev.type != RADAR_EVENT_BEACON_PULSE)
		{
			static AudioEventRTS eventSound("RadarEvent");
			TheAudio->addAudioEvent(&eventSound);
		}
		ev.soundPlayed = TRUE;
		Real cx = 0.0f, cy = 0.0f;
		ra3PixelOf(&ev.worldLoc, ul, width, height, cx, cy);
		const UnsignedInt span = ev.dieFrame > ev.createFrame ? (ev.dieFrame - ev.createFrame) : 1u;
		const Real lifeT = clamp(0.0f, 1.0f, (Real)(now > ev.createFrame ? (now - ev.createFrame) : 0u) / (Real)span);
		const Real envFade = now > ev.fadeFrame && ev.dieFrame > ev.fadeFrame
			? clamp(0.0f, 1.0f, 1.0f - (Real)(now - ev.fadeFrame) / (Real)(ev.dieFrame - ev.fadeFrame))
			: 1.0f;
		Int baseR = ev.color1.red, baseG = ev.color1.green, baseB = ev.color1.blue;
		if (ev.type == RADAR_EVENT_UNDER_ATTACK || ev.type == RADAR_EVENT_INFILTRATION || ev.type == RADAR_EVENT_STEALTH_DISCOVERED)
		{
			baseR = 255; baseG = 70; baseB = 45;
		}
		else if (ev.type == RADAR_EVENT_UPGRADE || ev.type == RADAR_EVENT_CONSTRUCTION)
		{
			baseR = 255; baseG = 220; baseB = 75;
		}
		else if (ev.type == RADAR_EVENT_INFORMATION || ev.type == RADAR_EVENT_BEACON_PULSE)
		{
			baseR = 110; baseG = 235; baseB = 255;
		}
		// Two staggered expanding concentric circular radar pulses (RA3 style, replacing ZH's spinning triangle)
		const Int SEGS = 20;
		for (Int wave = 0; wave < 2; ++wave)
		{
			Real phase = fmodf(lifeT * 2.5f + wave * 0.5f, 1.0f);
			const Real radius = 2.5f + phase * 18.5f;
			const Real alphaF = (1.0f - phase) * envFade;
			const Int aGlow = REAL_TO_INT_FLOOR(alphaF * 110.0f);
			const Int aCore = REAL_TO_INT_FLOOR(alphaF * 245.0f);
			if (aCore <= 4)
				continue;
			const Color cGlow = GameMakeColor(baseR, baseG, baseB, aGlow);
			const Color cCore = GameMakeColor(std::min(255, baseR + 40), std::min(255, baseG + 40), std::min(255, baseB + 40), aCore);
			for (Int seg = 0; seg < SEGS; ++seg)
			{
				const Real a0 = (Real)seg * (2.0f * PI / (Real)SEGS);
				const Real a1 = (Real)(seg + 1) * (2.0f * PI / (Real)SEGS);
				ICoord2D p0, p1, ca, cb;
				p0.x = REAL_TO_INT_FLOOR(cx + cosf(a0) * radius + 0.5f);
				p0.y = REAL_TO_INT_FLOOR(cy + sinf(a0) * radius + 0.5f);
				p1.x = REAL_TO_INT_FLOOR(cx + cosf(a1) * radius + 0.5f);
				p1.y = REAL_TO_INT_FLOOR(cy + sinf(a1) * radius + 0.5f);
				if (ClipLine2D(&p0, &p1, &ca, &cb, &m_drawRegion))
				{
					if (aGlow > 4)
						TheDisplay->drawLine(ca.x, ca.y, cb.x, cb.y, 3.0f, cGlow);
					TheDisplay->drawLine(ca.x, ca.y, cb.x, cb.y, 1.4f, cCore);
				}
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** Red Alert 3's radar: the map's picture (else the terrain's), the objects, the fog over them (the fogged half as
	* bright: the original's screenshots, 0.5 of its picture), the events, the view's box; the special icons are left
	* to the interface (pictures()) */
// ------------------------------------------------------------------------------------------------
Bool RA3Radar::drawOwnLook( const ICoord2D &ul, const ICoord2D &lr )
{
	if( cc3RadarOn() )
		return cc3DrawOwnLook( ul, lr );
	const Int pixelX = m_drawRegion.lo.x, pixelY = m_drawRegion.lo.y;
	const Int width = m_drawRegion.hi.x - pixelX, height = m_drawRegion.hi.y - pixelY;
	const Int scaledWidth = lr.x - ul.x, scaledHeight = lr.y - ul.y;
	Player *seenBy = rts::getObservedOrLocalPlayer();
	const Bool hacked = seenBy != nullptr && RA3Player::of( seenBy )->isRA3RadarHacked();
	if( !hacked )
		m_ra3Pictures.clear();
	if( scaledWidth <= 0 || scaledHeight <= 0 )
		return TRUE;

	// black where the map is not
	const Color fillColor = GameMakeColor( 0, 0, 0, 255 );
	if( ul.y > pixelY )
		TheDisplay->drawFillRect( pixelX, pixelY, width, ul.y - pixelY, fillColor );
	if( lr.y < pixelY + height )
		TheDisplay->drawFillRect( pixelX, lr.y, width, pixelY + height - lr.y, fillColor );
	if( ul.x > pixelX )
		TheDisplay->drawFillRect( pixelX, ul.y, ul.x - pixelX, scaledHeight, fillColor );
	if( lr.x < pixelX + width )
		TheDisplay->drawFillRect( lr.x, ul.y, pixelX + width - lr.x, scaledHeight, fillColor );

	TheDisplay->drawImage( m_ra3ArtImage ? m_ra3ArtImage : m_terrainImage, ul.x, ul.y, lr.x, lr.y );
	ra3DrawObjects( ul, scaledWidth, scaledHeight );
	TheDisplay->drawImage( m_shroudImage, ul.x, ul.y, lr.x, lr.y );
	const char *radarEvOld = getenv("GGC_RA3_RADAR_EVENT_PARITY_OLD");
	if (!(radarEvOld && radarEvOld[0] == '1'))
		ra3DrawEvents( ul, scaledWidth, scaledHeight );
	else
		drawEvents( ul.x, ul.y, scaledWidth, scaledHeight );
	ra3DrawViewBox( ul, scaledWidth, scaledHeight );

	// the special icons, white (a captured one: its owner's colour), half as bright under the fog
	const UnsignedInt frame = TheGameClient->getFrame();
	if( m_ra3Special.empty() || frame - m_ra3SpecialFrame >= 30 || frame < m_ra3SpecialFrame )
	{
		ra3FindSpecial();
		m_ra3SpecialFrame = frame;
	}
	Player *player = rts::getObservedOrLocalPlayer();
	if( player == nullptr || ThePartitionManager == nullptr || hacked )
		return TRUE;
	for( UnsignedInt id : m_ra3Special )
	{
		const Object *obj = TheGameLogic->findObjectByID( static_cast<ObjectID>( id ) );
		const RA3RadarIcon *icon = obj ? ra3IconOf( obj ) : nullptr;
		if( icon == nullptr || obj->isEffectivelyDead() )
			continue;
		const CellShroudStatus shroud = ThePartitionManager->getShroudStatusForPlayer( player->getPlayerIndex(), obj->getPosition() );
		if( shroud == CELLSHROUD_SHROUDED )
			continue;
		UnsignedInt color = 0xffffffff;
		const Player *owner = obj->getControllingPlayer();
		// (R11.4, the user's issue 33) in the fog: as the player last saw it (captured in the fog: still white)
		const RA3GhostSnapshot *ghost = shroud == CELLSHROUD_FOGGED ? RA3GhostSnapshot::shownFor( obj->getID() ) : nullptr;
		if( ghost )
		{
			if( !ghost->wasNeutral() )
				color = ghost->color() | 0xff000000;
		}
		else if( owner && player->getRelationship( obj->getTeam() ) != NEUTRAL )
			color = owner->getPlayerColor() | 0xff000000;
		if( shroud == CELLSHROUD_FOGGED )
			color = (color & 0xff000000) | ((color >> 1) & 0x007f7f7f);
		Real x, y;
		if( !ra3InArea( *obj->getPosition() ) )
			continue;
		ra3PixelOf( obj->getPosition(), ul, scaledWidth, scaledHeight, x, y );
		Picture p;
		p.image = icon->image;
		p.x = x + icon->dx;
		p.y = y + icon->dy;
		p.color = color;
		m_ra3Pictures.push_back( p );
	}
	return TRUE;
}

const std::vector<Radar::Picture> *RA3Radar::pictures() const
{
	return &m_ra3Pictures;
}

// ------------------------------------------------------------------------------------------------
// CC3 1.9 IDA retail minimap / radar implementation (GGC_CC3_RADAR_OLD)
// ------------------------------------------------------------------------------------------------
namespace
{

/// CC3 1.9 IDA 0x00A0F53A (E1 + E2): elevation shading around average terrain Z (0.60 darken below, 0.95 brighten above)
void cc3ShadeForHeight( RGBColor &c, Real z, Real avgZ, Real maxZ, Real minZ )
{
	if( maxZ == avgZ )
		maxZ = avgZ + 0.1f;
	if( avgZ == minZ )
		minZ = avgZ - 0.1f;
	if( maxZ == minZ )
		maxZ = minZ + 0.2f;
	Real k = 0.0f, t = 0.0f, target = 0.0f;
	if( z < avgZ )
	{
		k = 0.60000002f;
		target = 0.0f;
		t = (avgZ - z) / (avgZ - minZ);
	}
	else
	{
		k = 0.94999999f;
		target = 1.0f;
		t = (z - avgZ) / (maxZ - avgZ);
	}
	const Real r1 = c.red + (target - c.red) * k;
	const Real g1 = c.green + (target - c.green) * k;
	const Real b1 = c.blue + (target - c.blue) * k;
	c.red   = clamp( 0.0f, 1.0f, c.red   + (r1 - c.red)   * t );
	c.green = clamp( 0.0f, 1.0f, c.green + (g1 - c.green) * t );
	c.blue  = clamp( 0.0f, 1.0f, c.blue  + (b1 - c.blue)  * t );
}

/// CC3 1.9 IDA 0x00A0F2E0 (E1 + E2): RGB -> HSV, V = min(1.0, V * 1.6), HSV -> RGB
UnsignedInt cc3BoostRadarColor( UnsignedInt argb )
{
	const float a = ((argb >> 24) & 0xFFu) / 255.0f;
	float r = ((argb >> 16) & 0xFFu) / 255.0f;
	float g = ((argb >> 8) & 0xFFu) / 255.0f;
	float b = (argb & 0xFFu) / 255.0f;
	const float maxC = std::max( r, std::max( g, b ) );
	const float minC = std::min( r, std::min( g, b ) );
	const float delta = maxC - minC;
	if( maxC > 1e-5f )
	{
		float h = 0.0f;
		const float s = delta / maxC;
		float v = std::min( 1.0f, maxC * 1.6f );
		if( s <= 1e-5f )
		{
			r = g = b = v;
		}
		else
		{
			if( r == maxC )
				h = (g - b) / delta;
			else if( g == maxC )
				h = 2.0f + (b - r) / delta;
			else
				h = 4.0f + (r - g) / delta;
			if( h < 0.0f )
				h += 6.0f;
			const int sector = static_cast<int>( floorf( h ) ) % 6;
			const float f = h - floorf( h );
			const float p = v * (1.0f - s);
			const float q = v * (1.0f - s * f);
			const float tv = v * (1.0f - s * (1.0f - f));
			switch( sector )
			{
			case 0: r = v;  g = tv; b = p;  break;
			case 1: r = q;  g = v;  b = p;  break;
			case 2: r = p;  g = v;  b = tv; break;
			case 3: r = p;  g = q;  b = v;  break;
			case 4: r = tv; g = p;  b = v;  break;
			default: r = v; g = p;  b = q;  break;
			}
		}
	}
	const UnsignedInt oa = static_cast<UnsignedInt>( clamp( 0, 255, static_cast<int>( a * 255.0f ) ) );
	const UnsignedInt or_ = static_cast<UnsignedInt>( clamp( 0, 255, static_cast<int>( r * 255.0f ) ) );
	const UnsignedInt og = static_cast<UnsignedInt>( clamp( 0, 255, static_cast<int>( g * 255.0f ) ) );
	const UnsignedInt ob = static_cast<UnsignedInt>( clamp( 0, 255, static_cast<int>( b * 255.0f ) ) );
	return (oa << 24) | (or_ << 16) | (og << 8) | ob;
}

/// CC3 1.9 IDA 0x00A0F4B0 (E1 + E2): 2-second triangle-wave alpha pulse (64..255) while recently damaged
UnsignedInt cc3ApplyUnderAttackPulse( const Object *obj, UnsignedInt argb )
{
	if( !obj || !TheGameLogic )
		return argb;
	const BodyModuleInterface *body = obj->getBodyModule();
	if( !body )
		return argb;
	const DamageInfo *lastDmg = body->getLastDamageInfo();
	const UnsignedInt *dmgTs = body->getLastDamageTimestamp();
	const UnsignedInt dmgFrame = dmgTs ? *dmgTs : 0u;
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt fps = static_cast<UnsignedInt>( std::max( 1, (int)LOGICFRAMES_PER_SECOND ) );
	if( !lastDmg || dmgFrame == 0 || dmgFrame == ~0u || now < dmgFrame || (now - dmgFrame) > 2u * fps )
		return argb;
	if( lastDmg->in.m_damageType == DAMAGE_HEALING || lastDmg->in.m_amount <= 0.0f )
		return argb;
	const UnsignedInt v3 = now % (2u * fps);
	UnsignedInt alpha = 255u;
	if( v3 < fps )
		alpha = (191u * v3) / fps + 64u;
	else
		alpha = 255u - (191u * (v3 - fps)) / fps;
	return (argb & 0x00FFFFFFu) | ((alpha & 0xFFu) << 24);
}

inline void cc3PutPixel( UnsignedInt *buf, Int x, Int y, UnsignedInt argb )
{
	if( x >= 0 && x < RADAR_CELL_WIDTH && y >= 0 && y < RADAR_CELL_HEIGHT )
		buf[ y * RADAR_CELL_WIDTH + x ] = argb;
}

/// CC3 1.9 IDA 0x007E8512: normalize angle into [-PI, PI]
float cc3NormAngle( float a )
{
	const float kPi = 3.14159265f, kTwoPi = 6.28318531f;
	while( a > kPi )
		a -= kTwoPi;
	while( a < -kPi )
		a += kTwoPi;
	return a;
}

/// CC3 1.9 IDA 0x007E854E (E1 + E2): corner miter offset along angle bisector for ViewBoxLayer
void cc3MiterCorner( const float prev[2], const float cur[2], const float next[2], float thickness, float outOuter[2], float outInner[2] )
{
	outOuter[0] = outInner[0] = cur[0];
	outOuter[1] = outInner[1] = cur[1];
	if( (cur[0] == prev[0] && cur[1] == prev[1]) || (cur[0] == next[0] && cur[1] == next[1]) )
		return;
	const float a1 = cc3NormAngle( atan2f( prev[1] - cur[1], prev[0] - cur[0] ) );
	float a2 = cc3NormAngle( atan2f( next[1] - cur[1], next[0] - cur[0] ) );
	if( a1 > a2 )
		a2 += 6.28318531f;
	const float mid = cc3NormAngle( a1 + (a2 - a1) * 0.5f );
	float midAdj = mid;
	if( a1 > midAdj )
		midAdj += 6.28318531f;
	const float diff = midAdj - a1;
	if( fabsf( diff ) > 1e-5f )
	{
		const float s = sinf( diff );
		if( fabsf( s ) > 1e-3f )
		{
			float len = (thickness * 0.5f) / s;
			// Clamp extreme acute-angle spikes when camera pitches near horizon
			const float maxMiter = thickness * 3.0f;
			if( len > maxMiter )
				len = maxMiter;
			else if( len < -maxMiter )
				len = -maxMiter;
			const float dx = cosf( mid ) * len;
			const float dy = sinf( mid ) * len;
			outOuter[0] += dx;
			outOuter[1] += dy;
			outInner[0] -= dx;
			outInner[1] -= dy;
		}
	}
}

struct CC3ClipVert
{
	float x, y, u, v;
};

void cc3ClipPolygonAxis( std::vector<CC3ClipVert> &poly, int axis, float bound, bool greaterEqual )
{
	if( poly.empty() )
		return;
	std::vector<CC3ClipVert> out;
	out.reserve( poly.size() + 2 );
	auto val = [axis]( const CC3ClipVert &p ) { return axis == 0 ? p.x : p.y; };
	auto inside = [&]( const CC3ClipVert &p ) { return greaterEqual ? (val( p ) >= bound) : (val( p ) <= bound); };
	for( size_t i = 0; i < poly.size(); ++i )
	{
		const CC3ClipVert &cur = poly[ i ];
		const CC3ClipVert &nxt = poly[ (i + 1) % poly.size() ];
		const bool inCur = inside( cur ), inNxt = inside( nxt );
		if( inCur )
			out.push_back( cur );
		if( inCur != inNxt )
		{
			const float vc = val( cur ), vn = val( nxt );
			const float t = (fabsf( vn - vc ) > 1e-6f) ? ((bound - vc) / (vn - vc)) : 0.0f;
			CC3ClipVert inter;
			inter.x = cur.x + (nxt.x - cur.x) * t;
			inter.y = cur.y + (nxt.y - cur.y) * t;
			inter.u = cur.u + (nxt.u - cur.u) * t;
			inter.v = cur.v + (nxt.v - cur.v) * t;
			out.push_back( inter );
		}
	}
	poly.swap( out );
}

} // namespace

//-------------------------------------------------------------------------------------------------
/// CC3 1.9 IDA 0x00A15D75 + 0x00A0F53A (E1 + E2): procedural 128x128 3x3 supersampled terrain + (0.55, 0.55, 1.0) water
void RA3Radar::cc3BuildTerrainTexture( TerrainLogic *terrain )
{
	if( !terrain || !m_terrainTexture || !TheTerrainVisual )
		return;
	SurfaceClass *surface = m_terrainTexture->Get_Surface_Level();
	if( !surface )
		return;
	SurfaceClass::SurfaceDescription surfaceDesc;
	surface->Get_Description( surfaceDesc );
	int pitch = 0;
	void *pBits = surface->Lock( &pitch );
	const unsigned int bytesPerPixel = Get_Bytes_Per_Pixel( surfaceDesc.Format );
	const RGBColor cc3Water = { 0.55000001f, 0.55000001f, 1.0f };
	const Real avgZ = getTerrainAverageZ();

	for( Int y = 0; y < m_textureHeight; ++y )
	{
		for( Int x = 0; x < m_textureWidth; ++x )
		{
			ICoord2D rp = { x, y };
			Coord3D wp;
			radarToWorld2D( &rp, &wp );

			Bridge *bridge = TheTerrainLogic ? TheTerrainLogic->findBridgeAt( &wp ) : nullptr;
			Object *bridgeObj = nullptr;
			Bool workingBridge = FALSE;
			if( bridge && TheGameLogic )
			{
				bridgeObj = TheGameLogic->findObjectByID( bridge->peekBridgeInfo()->bridgeObjectID );
				if( bridgeObj && bridgeObj->getBodyModule() && bridgeObj->getBodyModule()->getDamageState() != BODY_RUBBLE )
					workingBridge = TRUE;
			}

			Real waterZ = 0.0f;
			RGBColor outCol = { 0.0f, 0.0f, 0.0f };
			if( !workingBridge && terrain->isUnderwater( wp.x, wp.y, &waterZ ) )
			{
				RGBColor sum = { 0.0f, 0.0f, 0.0f };
				Int samples = 0;
				for( Int j = y - 1; j <= y + 1; ++j )
				{
					if( j < 0 || j >= m_textureHeight )
						continue;
					for( Int i = x - 1; i <= x + 1; ++i )
					{
						if( i < 0 || i >= m_textureWidth )
							continue;
						ICoord2D sp = { i, j };
						Coord3D sw;
						radarToWorld2D( &sp, &sw );
						Real uwZ = 0.0f;
						if( terrain->isUnderwater( sw.x, sw.y, nullptr, &uwZ ) )
						{
							RGBColor c = cc3Water;
							cc3ShadeForHeight( c, uwZ, waterZ, waterZ, m_mapExtent.lo.z );
							sum.red += c.red;
							sum.green += c.green;
							sum.blue += c.blue;
							++samples;
						}
					}
				}
				if( samples <= 0 )
					outCol = cc3Water;
				else
				{
					outCol.red = sum.red / samples;
					outCol.green = sum.green / samples;
					outCol.blue = sum.blue / samples;
				}
			}
			else
			{
				RGBColor sum = { 0.0f, 0.0f, 0.0f };
				Int samples = 0;
				for( Int j = y - 1; j <= y + 1; ++j )
				{
					if( j < 0 || j >= m_textureHeight )
						continue;
					for( Int i = x - 1; i <= x + 1; ++i )
					{
						if( i < 0 || i >= m_textureWidth )
							continue;
						ICoord2D sp = { i, j };
						Coord3D sw;
						radarToWorld( &sp, &sw );
						RGBColor c = { 0.0f, 0.0f, 0.0f };
						Real shadeZ = sw.z;
						if( workingBridge && bridge )
						{
							if( bridgeObj && bridgeObj->getControllingPlayer() )
								c.setFromInt( bridgeObj->getControllingPlayer()->getPlayerColor() );
							else
								c.setFromInt( 0xFF808080u );
							shadeZ = 0.25f * (bridge->peekBridgeInfo()->fromLeft.z + bridge->peekBridgeInfo()->fromRight.z +
							                  bridge->peekBridgeInfo()->toLeft.z + bridge->peekBridgeInfo()->toRight.z);
						}
						else
						{
							TheTerrainVisual->getTerrainColorAt( sw.x, sw.y, &c );
						}
						cc3ShadeForHeight( c, shadeZ, avgZ, m_mapExtent.hi.z, m_mapExtent.lo.z );
						sum.red += c.red;
						sum.green += c.green;
						sum.blue += c.blue;
						++samples;
					}
				}
				if( samples > 0 )
				{
					outCol.red = sum.red / samples;
					outCol.green = sum.green / samples;
					outCol.blue = sum.blue / samples;
				}
			}

			const Color argb = GameMakeColor( static_cast<Int>( outCol.red * 255.0f ),
			                                  static_cast<Int>( outCol.green * 255.0f ),
			                                  static_cast<Int>( outCol.blue * 255.0f ), 255 );
			surface->Draw_Pixel( x, y, ARGB_Color_To_WW3D_Color( surfaceDesc.Format, argb ), bytesPerPixel, pBits, pitch );
		}
	}
	surface->Unlock();
	REF_PTR_RELEASE( surface );
}

//-------------------------------------------------------------------------------------------------
/// CC3 1.9 IDA 0x00A19DAC / 0x00A19C38 / 0x00A18A03 / 0x00A199B4 / 0x00A183B5 / 0x00A17BA3 / 0x00A16EC8 (E1 + E2):
/// Rasterizes filtered radar objects into 128x128 ARGB m_overlayTexture in 10 priority buckets.
void RA3Radar::cc3UpdateObjectsTexture()
{
	if( !m_overlayTexture || !TheGameLogic )
		return;
	Player *seenBy = rts::getObservedOrLocalPlayer();
	if( !seenBy )
		return;

	static const Sage::EnumName *s_kinds = nullptr;
	static Int bStructure = -1, bCommandCenter = -1, bBridge = -1, bLinkedToFlag = -1;
	static Int bWalkOnWall = -1, bDefWall = -1, bFsPower = -1, bFsFactory = -1;
	static Int bFsBaseDef = -1, bFsTech = -1, bGarrison = -1, bWallSegment = -1;
	static Int bFsMoney = -1, bBridgeSeg = -1, bTiberium = -1, bNeutralTech = -1, bSuperWeapon = -1;
	if( s_kinds != Sage::KindOfNames )
	{
		s_kinds         = Sage::KindOfNames;
		bStructure      = RA3GameObjectTemplate::gameKindOfBit( "STRUCTURE" );
		bCommandCenter  = RA3GameObjectTemplate::gameKindOfBit( "COMMANDCENTER" );
		bBridge         = RA3GameObjectTemplate::gameKindOfBit( "BRIDGE" );
		bLinkedToFlag   = RA3GameObjectTemplate::gameKindOfBit( "LINKED_TO_FLAG" );
		bWalkOnWall     = RA3GameObjectTemplate::gameKindOfBit( "WALK_ON_TOP_OF_WALL" );
		bDefWall        = RA3GameObjectTemplate::gameKindOfBit( "DEFENSIVE_WALL" );
		bFsPower        = RA3GameObjectTemplate::gameKindOfBit( "FS_POWER" );
		bFsFactory      = RA3GameObjectTemplate::gameKindOfBit( "FS_FACTORY" );
		bFsBaseDef      = RA3GameObjectTemplate::gameKindOfBit( "FS_BASE_DEFENSE" );
		bFsTech         = RA3GameObjectTemplate::gameKindOfBit( "FS_TECHNOLOGY" );
		bGarrison       = RA3GameObjectTemplate::gameKindOfBit( "GARRISON" );
		bWallSegment    = RA3GameObjectTemplate::gameKindOfBit( "WALL_SEGMENT" );
		bFsMoney        = RA3GameObjectTemplate::gameKindOfBit( "FS_MONEY_STORAGE" );
		bBridgeSeg      = RA3GameObjectTemplate::gameKindOfBit( "BRIDGE_SEGMENT" );
		bTiberium       = RA3GameObjectTemplate::gameKindOfBit( "TIBERIUM" );
		bNeutralTech    = RA3GameObjectTemplate::gameKindOfBit( "NEUTRAL_TECH" );
		bSuperWeapon    = RA3GameObjectTemplate::gameKindOfBit( "SUPER_WEAPON" );
	}

	auto hasBit = []( const RA3GameObjectTemplate &t, Int bit ) -> Bool
	{
		return bit >= 0 && t.hasGameKindOfBit( bit );
	};

	struct CC3Item
	{
		const Object *obj = nullptr;
		UnsignedInt color = 0;
		Real scale = 1.0f;
		Bool isCommandCenter = FALSE;
	};
	std::vector<CC3Item> buckets[ 10 ];

	const Int playerIndex = seenBy->getPlayerIndex();
	const Player *civilian = ThePlayerList ? ThePlayerList->getNeutralPlayer() : nullptr;
	const RadarObject *lists[ 2 ] = { m_objectList, m_localObjectList };

	for( Int li = 0; li < 2; ++li )
	{
		for( const RadarObject *rObj = lists[ li ]; rObj; rObj = rObj->friend_getNext() )
		{
			if( rObj->isTemporarilyHidden() )
				continue;
			const Object *obj = rObj->friend_getObject();
			if( !obj || obj->isEffectivelyDead() || obj->getContainedBy() != nullptr || !ra3InArea( *obj->getPosition() ) )
				continue;

			const RadarPriorityType prio = obj->getRadarPriority();
			if( prio <= RADAR_PRIORITY_INVALID )
				continue;
			if( prio == RADAR_PRIORITY_LOCAL_UNIT_ONLY && obj->getControllingPlayer() != seenBy && seenBy->isPlayerActive() )
				continue;

			const RA3GameObjectTemplate &gt = RA3GameObjectTemplate::of( obj->getTemplate() );
			const Bool isStruct = obj->isKindOf( KINDOF_STRUCTURE ) || hasBit( gt, bStructure );
			const Bool isTiberium = hasBit( gt, bTiberium ) || RA3TiberiumCrystalBehavior::of( obj ) != nullptr;
			const Bool isNeutralTech = hasBit( gt, bNeutralTech ) || obj->isKindOf( KINDOF_TECH_BUILDING );

			// 0x00A18A03 lines 207-244: KindOf & neutral/civilian STRUCTURE filtering
			if( isStruct )
			{
				const Bool whitelisted =
					hasBit( gt, bCommandCenter ) || hasBit( gt, bGarrison ) || hasBit( gt, bLinkedToFlag ) ||
					isNeutralTech || hasBit( gt, bBridge ) || hasBit( gt, bBridgeSeg ) ||
					hasBit( gt, bFsPower ) || hasBit( gt, bFsFactory ) || hasBit( gt, bFsBaseDef ) ||
					hasBit( gt, bFsTech ) || hasBit( gt, bFsMoney ) || hasBit( gt, bSuperWeapon );
				if( !whitelisted )
				{
					if( obj->getControllingPlayer() == civilian )
						continue;
					if( seenBy->isPlayerActive() && seenBy->getRelationship( obj->getTeam() ) == NEUTRAL )
						continue;
				}
			}
			else
			{
				if( hasBit( gt, bWalkOnWall ) || hasBit( gt, bDefWall ) )
					continue;
			}

			// Shroud / fog / stealth visibility (0x00A18D70 + 0x00A11661 + ShroudLayer 0x007E9796):
			// ShroudLayer covers CELLSHROUD_SHROUDED with alpha=255 and dims CELLSHROUD_FOGGED with alpha=127.
			const ObjectShroudStatus objShroud = obj->getShroudedStatus( playerIndex );
			const CellShroudStatus cellShroud = ThePartitionManager
				? ThePartitionManager->getShroudStatusForPlayer( playerIndex, obj->getPosition() )
				: CELLSHROUD_CLEAR;
			const RA3GhostSnapshot *ghost = (isStruct && objShroud == OBJECTSHROUD_FOGGED)
				? RA3GhostSnapshot::shownFor( obj->getID() )
				: nullptr;
			if( isTiberium || isNeutralTech )
			{
				if( cellShroud == CELLSHROUD_SHROUDED )
					continue;
			}
			else if( objShroud > OBJECTSHROUD_PARTIAL_CLEAR && ghost == nullptr )
			{
				continue;
			}

			if( seenBy->getRelationship( obj->getTeam() ) == ENEMIES &&
			    obj->testStatus( OBJECT_STATUS_STEALTHED ) &&
			    !obj->testStatus( OBJECT_STATUS_DETECTED ) &&
			    !obj->testStatus( OBJECT_STATUS_DISGUISED ) )
			{
				continue;
			}

			// 0x00A18A03 lines 245-305: apparent owner & color calculation
			const Player *apparentOwner = obj->getControllingPlayer();
			if( const RA3SpecialDisguiseUpdate *disg = RA3SpecialDisguiseUpdate::of( obj ) )
			{
				const Int disgIdx = disg->getDisguisedPlayerIndex();
				if( disgIdx >= 0 && ThePlayerList && seenBy->isPlayerActive() && seenBy->getRelationship( obj->getTeam() ) != ALLIES )
					if( const Player *dp = ThePlayerList->getNthPlayer( disgIdx ) )
						apparentOwner = dp;
			}

			UnsignedInt argb = 0xFFFFFFFFu;
			if( isTiberium )
			{
				const RA3TiberiumCrystalBehavior *tcb = RA3TiberiumCrystalBehavior::of( obj );
				if( !tcb || !tcb->hasRadarColor() )
					continue;
				const RGBAColorInt &rc = tcb->getRadarColor();
				argb = (0xFFu << 24) |
				       ((static_cast<UnsignedInt>( clamp( 0, 255, static_cast<Int>( rc.red ) ) ) & 0xFFu) << 16) |
				       ((static_cast<UnsignedInt>( clamp( 0, 255, static_cast<Int>( rc.green ) ) ) & 0xFFu) << 8) |
				       (static_cast<UnsignedInt>( clamp( 0, 255, static_cast<Int>( rc.blue ) ) ) & 0xFFu);
			}
			else if( isNeutralTech )
			{
				Bool ownedByActive = FALSE;
				UnsignedInt rawCol = 0xFFFFFFFFu;
				if( ghost )
				{
					if( !ghost->wasNeutral() )
					{
						ownedByActive = TRUE;
						rawCol = static_cast<UnsignedInt>( ghost->color() ) | 0xFF000000u;
					}
				}
				else if( apparentOwner && apparentOwner != civilian && apparentOwner->isPlayerActive() &&
				         seenBy->getRelationship( apparentOwner->getDefaultTeam() ) != NEUTRAL )
				{
					ownedByActive = TRUE;
					rawCol = static_cast<UnsignedInt>( apparentOwner->getPlayerColor() ) | 0xFF000000u;
				}
				argb = ownedByActive ? cc3BoostRadarColor( rawCol ) : 0xFFFFFFFFu;
			}
			else
			{
				UnsignedInt rawCol = 0xFF000000u;
				if( ghost )
					rawCol = static_cast<UnsignedInt>( ghost->color() ) | 0xFF000000u;
				else if( apparentOwner )
					rawCol = static_cast<UnsignedInt>( apparentOwner->getPlayerColor() ) | 0xFF000000u;
				else
					rawCol = static_cast<UnsignedInt>( rObj->getColor() ) | 0xFF000000u;
				argb = cc3BoostRadarColor( rawCol );
			}

			argb = cc3ApplyUnderAttackPulse( obj, argb );

			// 0x00A19C38: 10 priority buckets: clamp(prio, 0..4) + (apparentOwner == seenBy ? 5 : 0)
			Int bucket = clamp( 0, 4, static_cast<Int>( prio ) );
			if( apparentOwner == seenBy )
				bucket += 5;

			CC3Item item;
			item.obj = obj;
			item.color = argb;
			item.scale = isNeutralTech ? 1.5f : 1.0f;
			item.isCommandCenter = hasBit( gt, bCommandCenter ) || hasBit( gt, bWallSegment ) ? hasBit( gt, bCommandCenter ) : FALSE;
			buckets[ bucket ].push_back( item );
		}
	}

	UnsignedInt pixels[ RADAR_CELL_WIDTH * RADAR_CELL_HEIGHT ];
	memset( pixels, 0, sizeof( pixels ) );

	const Real extW = std::max( 1.0f, m_mapExtent.width() );
	const Real extH = std::max( 1.0f, m_mapExtent.height() );
	const Real scaleX = static_cast<Real>( RADAR_CELL_WIDTH ) / extW;
	const Real scaleY = static_cast<Real>( RADAR_CELL_HEIGHT ) / extH;

	for( Int b = 0; b < 10; ++b )
	{
		for( const CC3Item &it : buckets[ b ] )
		{
			const Object *obj = it.obj;
			const Coord3D *pos = obj->getPosition();
			const Real cx = (pos->x - m_mapExtent.lo.x) * scaleX;
			const Real cy = (pos->y - m_mapExtent.lo.y) * scaleY;
			const Int icx = static_cast<Int>( cx );
			const Int icy = static_cast<Int>( cy );
			const GeometryInfo &geom = obj->getGeometryInfo();

			if( it.isCommandCenter )
			{
				// 0x00A16EC8: open midpoint circle ring of radius max(2, int(boundingRadius * scaleX + 0.5))
				Real br = geom.getBoundingCircleRadius();
				if( br <= 0.0f )
					br = std::max( geom.getMajorRadius(), geom.getMinorRadius() );
				const Int rad = std::max( 2, static_cast<Int>( br * it.scale * scaleX + 0.5f ) );
				Int x = 0, y = rad, d = 1 - rad;
				while( x <= y )
				{
					cc3PutPixel( pixels, icx + x, icy + y, it.color );
					cc3PutPixel( pixels, icx - x, icy + y, it.color );
					cc3PutPixel( pixels, icx + x, icy - y, it.color );
					cc3PutPixel( pixels, icx - x, icy - y, it.color );
					cc3PutPixel( pixels, icx + y, icy + x, it.color );
					cc3PutPixel( pixels, icx - y, icy + x, it.color );
					cc3PutPixel( pixels, icx + y, icy - x, it.color );
					cc3PutPixel( pixels, icx - y, icy - x, it.color );
					if( d < 0 )
						d += 2 * x + 3;
					else
					{
						d += 2 * (x - y) + 5;
						--y;
					}
					++x;
				}
				continue;
			}

			// 0x00A183B5 + 0x00A17BA3: cylinder/sphere filled circle vs rotated box footprint
			Bool wroteAny = FALSE;
			if( geom.getGeomType() == GEOMETRY_BOX )
			{
				const Real hx = std::max( 1.0f, geom.getMajorRadius() * it.scale );
				const Real hy = std::max( 1.0f, geom.getMinorRadius() * it.scale );
				const Real ang = obj->getOrientation();
				const Real cs = cosf( ang ), sn = sinf( ang );
				Real minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
				const Real corners[4][2] = { {-hx, -hy}, {hx, -hy}, {hx, hy}, {-hx, hy} };
				for( int k = 0; k < 4; ++k )
				{
					const Real wx = (pos->x - m_mapExtent.lo.x) + corners[k][0] * cs - corners[k][1] * sn;
					const Real wy = (pos->y - m_mapExtent.lo.y) + corners[k][0] * sn + corners[k][1] * cs;
					const Real rx = wx * scaleX;
					const Real ry = wy * scaleY;
					if( rx < minX ) minX = rx;
					if( rx > maxX ) maxX = rx;
					if( ry < minY ) minY = ry;
					if( ry > maxY ) maxY = ry;
				}
				const Int x0 = std::max( 0, static_cast<Int>( floorf( minX ) ) );
				const Int x1 = std::min( RADAR_CELL_WIDTH - 1, static_cast<Int>( ceilf( maxX ) ) );
				const Int y0 = std::max( 0, static_cast<Int>( floorf( minY ) ) );
				const Int y1 = std::min( RADAR_CELL_HEIGHT - 1, static_cast<Int>( ceilf( maxY ) ) );
				const Real padWorldX = 0.4f / std::max( 1e-4f, scaleX );
				const Real padWorldY = 0.4f / std::max( 1e-4f, scaleY );
				for( Int py = y0; py <= y1; ++py )
				{
					const Real dy = ((static_cast<Real>( py ) + 0.5f) / scaleY) - (pos->y - m_mapExtent.lo.y);
					for( Int px = x0; px <= x1; ++px )
					{
						const Real dx = ((static_cast<Real>( px ) + 0.5f) / scaleX) - (pos->x - m_mapExtent.lo.x);
						const Real lx =  dx * cs + dy * sn;
						const Real ly = -dx * sn + dy * cs;
						if( fabsf( lx ) <= hx + padWorldX && fabsf( ly ) <= hy + padWorldY )
						{
							cc3PutPixel( pixels, px, py, it.color );
							wroteAny = TRUE;
						}
					}
				}
			}
			else
			{
				const Real rWorld = std::max( geom.getMajorRadius(), geom.getMinorRadius() ) * it.scale;
				const Real rPx = rWorld * scaleX + 0.40000001f;
				const Real rSq = rPx * rPx;
				const Int x0 = std::max( 0, static_cast<Int>( floorf( cx - rPx ) ) - 1 );
				const Int x1 = std::min( RADAR_CELL_WIDTH - 1, static_cast<Int>( ceilf( cx + rPx ) ) + 1 );
				const Int y0 = std::max( 0, static_cast<Int>( floorf( cy - rPx ) ) - 1 );
				const Int y1 = std::min( RADAR_CELL_HEIGHT - 1, static_cast<Int>( ceilf( cy + rPx ) ) + 1 );
				for( Int py = y0; py <= y1; ++py )
				{
					const Real dy = (static_cast<Real>( py ) + 0.5f) - cy;
					for( Int px = x0; px <= x1; ++px )
					{
						const Real dx = (static_cast<Real>( px ) + 0.5f) - cx;
						if( dx * dx + dy * dy <= rSq )
						{
							cc3PutPixel( pixels, px, py, it.color );
							wroteAny = TRUE;
						}
					}
				}
			}
			if( !wroteAny )
				cc3PutPixel( pixels, icx, icy, it.color );
		}
	}

	SurfaceClass *surface = m_overlayTexture->Get_Surface_Level();
	if( !surface )
		return;
	SurfaceClass::SurfaceDescription surfaceDesc;
	surface->Get_Description( surfaceDesc );
	int pitch = 0;
	void *pBits = surface->Lock( &pitch );
	const unsigned int bytesPerPixel = Get_Bytes_Per_Pixel( surfaceDesc.Format );
	for( Int y = 0; y < RADAR_CELL_HEIGHT; ++y )
	{
		for( Int x = 0; x < RADAR_CELL_WIDTH; ++x )
		{
			const UnsignedInt argb = pixels[ y * RADAR_CELL_WIDTH + x ];
			surface->Draw_Pixel( x, y, ARGB_Color_To_WW3D_Color( surfaceDesc.Format, argb ), bytesPerPixel, pBits, pitch );
		}
	}
	surface->Unlock();
	REF_PTR_RELEASE( surface );
}

//-------------------------------------------------------------------------------------------------
/// CC3 1.9 IDA 0x007E8A02 / 0x007E8795 / 0x007E8820 / 0x007E854E / 0x007E86EF (E1 + E2):
/// 4 mitered textured quads using PackedTextureImage "RadarViewBoxEdge", clipped to m_drawRegion.
void RA3Radar::cc3DrawViewBox( const ICoord2D &ul, Int width, Int height )
{
	if( !TheTacticalView || !TheDisplay )
		return;
	Coord3D world[ 4 ];
	if( TheTacticalView->getScreenCornerWorldPointsAtZ( &world[ 0 ], &world[ 1 ], &world[ 2 ], &world[ 3 ],
	                                                    getTerrainAverageZ() ) == PlaneClass::NO_INTERSECTION )
		return;

	float pts[ 4 ][ 2 ];
	for( Int k = 0; k < 4; ++k )
	{
		Real rx = 0.0f, ry = 0.0f;
		ra3PixelOf( &world[ k ], ul, width, height, rx, ry );
		pts[ k ][ 0 ] = rx;
		pts[ k ][ 1 ] = ry;
	}

	const Sage::Asset *texAsset = nullptr;
	float rect[ 4 ] = {};
	unsigned texW = 0, texH = 0;
	unsigned long long vkTex = 0;
	if( RA3UIData::packedImage( "RadarViewBoxEdge", texAsset, rect ) && texAsset )
		vkTex = RA3Render::assetTexture( texAsset, texW, texH );

	if( !vkTex || texW == 0 || texH == 0 )
	{
		const Color fallbackCol = GameMakeColor( 160, 255, 160, 230 );
		for( Int k = 0; k < 4; ++k )
		{
			ICoord2D a = { REAL_TO_INT_FLOOR( pts[k][0] + 0.5f ), REAL_TO_INT_FLOOR( pts[k][1] + 0.5f ) };
			ICoord2D b = { REAL_TO_INT_FLOOR( pts[(k + 1) % 4][0] + 0.5f ), REAL_TO_INT_FLOOR( pts[(k + 1) % 4][1] + 0.5f ) };
			ICoord2D ca, cb;
			if( ClipLine2D( &a, &b, &ca, &cb, &m_drawRegion ) )
				TheDisplay->drawLine( ca.x, ca.y, cb.x, cb.y, 1.5f, fallbackCol );
		}
		return;
	}

	// 0x007E8820: shortest trapezoid edge length & thickness = min(minEdgeLen, imgWidth * displayHeight * (1/768))
	float minLen = 1e9f;
	for( Int k = 0; k < 4; ++k )
	{
		const Int prv = (k + 3) % 4;
		const float dx = pts[ k ][ 0 ] - pts[ prv ][ 0 ];
		const float dy = pts[ k ][ 1 ] - pts[ prv ][ 1 ];
		const float len = sqrtf( dx * dx + dy * dy );
		if( len < minLen )
			minLen = len;
	}
	float thickness = rect[ 2 ] * static_cast<float>( TheDisplay->getHeight() ) * 0.0013020834f;
	if( thickness > minLen )
		thickness = minLen;
	if( thickness < 1.0f )
		thickness = 1.0f;

	float outer[ 4 ][ 2 ], inner[ 4 ][ 2 ];
	for( Int k = 0; k < 4; ++k )
		cc3MiterCorner( pts[ (k + 3) % 4 ], pts[ k ], pts[ (k + 1) % 4 ], thickness, outer[ k ], inner[ k ] );

	const float u0 = rect[ 0 ] / static_cast<float>( texW );
	const float v0 = rect[ 1 ] / static_cast<float>( texH );
	const float u1 = (rect[ 0 ] + rect[ 2 ]) / static_cast<float>( texW );
	const float v1 = (rect[ 1 ] + rect[ 3 ]) / static_cast<float>( texH );

	struct RHWVert
	{
		float x, y, z, rhw;
		uint32_t color;
		float u, v;
	};
	std::vector<RHWVert> tris;
	tris.reserve( 48 );

	const float clipLoX = static_cast<float>( m_drawRegion.lo.x );
	const float clipLoY = static_cast<float>( m_drawRegion.lo.y );
	const float clipHiX = static_cast<float>( m_drawRegion.hi.x );
	const float clipHiY = static_cast<float>( m_drawRegion.hi.y );

	for( Int k = 0; k < 4; ++k )
	{
		const Int nxt = (k + 1) % 4;
		// 0x007E8A02: U (u0..u1) spans across thickness (outer -> inner), V (v0..v1) runs along edge (k -> nxt)
		std::vector<CC3ClipVert> poly( 4 );
		poly[ 0 ] = { outer[ k ][ 0 ],   outer[ k ][ 1 ],   u0, v0 };
		poly[ 1 ] = { outer[ nxt ][ 0 ], outer[ nxt ][ 1 ], u0, v1 };
		poly[ 2 ] = { inner[ nxt ][ 0 ], inner[ nxt ][ 1 ], u1, v1 };
		poly[ 3 ] = { inner[ k ][ 0 ],   inner[ k ][ 1 ],   u1, v0 };

		cc3ClipPolygonAxis( poly, 0, clipLoX, true );
		cc3ClipPolygonAxis( poly, 0, clipHiX, false );
		cc3ClipPolygonAxis( poly, 1, clipLoY, true );
		cc3ClipPolygonAxis( poly, 1, clipHiY, false );

		for( size_t i = 1; i + 1 < poly.size(); ++i )
		{
			const CC3ClipVert tri[ 3 ] = { poly[ 0 ], poly[ i ], poly[ i + 1 ] };
			for( int t = 0; t < 3; ++t )
			{
				RHWVert gv;
				gv.x = tri[ t ].x;
				gv.y = tri[ t ].y;
				gv.z = 0.0f;
				gv.rhw = 1.0f;
				gv.color = 0xFFFFFFFFu;
				gv.u = tri[ t ].u;
				gv.v = tri[ t ].v;
				tris.push_back( gv );
			}
		}
	}

	if( tris.empty() )
		return;

	VK8_DrawCall call;
	memset( &call, 0, sizeof( call ) );
	call.layout.stride = sizeof( RHWVert );
	call.layout.positionType = VK8_POSITION_XYZRHW;
	call.layout.diffuseOffset = 16;
	call.layout.specularOffset = -1;
	call.layout.normalOffset = 0;
	call.layout.texCoordOffset[ 0 ] = 20;
	call.layout.texCoordSize[ 0 ] = 2;
	for( int t = 1; t < VK8_MAX_TEXCOORDS; ++t )
		call.layout.texCoordOffset[ t ] = -1;
	call.topology = VK8_TOPOLOGY_TRIANGLE_LIST;
	call.vertices = tris.data();
	call.vertexCount = static_cast<unsigned>( tris.size() );
	for( int i = 0; i < 4; ++i )
		call.wvp[ i * 5 ] = call.worldView[ i * 5 ] = 1.0f;
	call.viewport.width = static_cast<unsigned>( std::max<UnsignedInt>( 1u, TheDisplay->getWidth() ) );
	call.viewport.height = static_cast<unsigned>( std::max<UnsignedInt>( 1u, TheDisplay->getHeight() ) );
	call.viewport.maxZ = 1.0f;

	VK8_RenderState &s = call.state;
	s.cullMode = VK8_CULL_NONE;
	s.fillMode = 3; // GFXFILL_SOLID
	s.zEnable = 0;
	s.zWriteEnable = 0;
	s.zFunc = 8; // GFXCMP_ALWAYS
	s.alphaBlendEnable = 1;
	s.srcBlend = 5;  // GFXBLEND_SRCALPHA
	s.destBlend = 6; // GFXBLEND_INVSRCALPHA
	s.blendOp = 1;   // GFXBLENDOP_ADD
	s.alphaFunc = 8;
	s.colorWriteMask = 0xF;
	s.textureFactor = 0xFFFFFFFFu;
	s.stencilEnable = 0;

	for( int t = 0; t < VK8_MAX_STAGES; ++t )
	{
		VK8_TextureStage &st = call.stages[ t ];
		st.colorOp = 1; // GFXTOP_DISABLE
		st.alphaOp = 1;
		st.colorArg1 = st.alphaArg1 = 2; // GFXTA_TEXTURE
		st.colorArg2 = st.alphaArg2 = 1; // GFXTA_CURRENT
		st.resultArg = 1;
		st.texCoordIndex = static_cast<unsigned>( t );
		st.addressU = st.addressV = 3; // GFXTADDRESS_CLAMP
		st.magFilter = st.minFilter = 2; // GFXTEXF_LINEAR
		st.mipFilter = 0;
		st.maxAnisotropy = 1;
	}
	call.stages[ 0 ].texture = vkTex;
	call.stages[ 0 ].colorOp = call.stages[ 0 ].alphaOp = 4; // GFXTOP_MODULATE
	call.stages[ 0 ].colorArg1 = call.stages[ 0 ].alphaArg1 = 2; // GFXTA_TEXTURE
	call.stages[ 0 ].colorArg2 = call.stages[ 0 ].alphaArg2 = 0; // GFXTA_DIFFUSE
	VK8_DrawPrimitives( &call );
}

//-------------------------------------------------------------------------------------------------
/// CC3 1.9 IDA 0x007E8319 (E1 + E2): horizontal animated TV static interference scanlines when radar is jammed
void RA3Radar::cc3DrawStatic( const ICoord2D &ul, Int width, Int height, Int jamSeverity )
{
	if( !TheDisplay || width <= 0 || height <= 0 || jamSeverity <= 0 )
		return;
	Bool drawSeg = TRUE;
	for( Int row = 0; row < height; ++row )
	{
		Real curX = 0.0f;
		while( static_cast<Real>( width ) > curX )
		{
			const Int step = GameClientRandomValue( 0, 15 );
			Real nextX = curX + static_cast<Real>( step );
			if( nextX > static_cast<Real>( width ) )
				nextX = static_cast<Real>( width );
			if( drawSeg && nextX > curX )
			{
				const Int alpha = std::min( 200, jamSeverity * GameClientRandomValue( 0, 50 ) );
				const Int r = 255 - GameClientRandomValue( 0, 70 );
				const Int g = 255 - GameClientRandomValue( 0, 70 );
				const Int b = 255 - GameClientRandomValue( 0, 70 );
				TheDisplay->drawLine( ul.x + static_cast<Int>( curX ), ul.y + row,
				                      ul.x + static_cast<Int>( nextX ), ul.y + row,
				                      1.0f, GameMakeColor( r, g, b, alpha ) );
			}
			drawSeg = !drawSeg;
			curX = nextX + 1.0f;
		}
	}
}

//-------------------------------------------------------------------------------------------------
/// CC3 1.9 IDA 0x007D32C1 + 0x00AB41B8..0x00ABA83C (E1 + E2):
/// Layer stack: Terrain -> 128x128 ObjectsTexture (every 6 frames) -> 128x128 Shroud -> Ping -> RadarViewBoxEdge -> Static
Bool RA3Radar::cc3DrawOwnLook( const ICoord2D &ul, const ICoord2D &lr )
{
	m_ra3Pictures.clear(); // CC3 has zero RA3 Radar_icon_* sprite overlays
	const Int pixelX = m_drawRegion.lo.x, pixelY = m_drawRegion.lo.y;
	const Int width = m_drawRegion.hi.x - pixelX, height = m_drawRegion.hi.y - pixelY;
	const Int scaledWidth = lr.x - ul.x, scaledHeight = lr.y - ul.y;
	if( scaledWidth <= 0 || scaledHeight <= 0 || !TheDisplay )
		return TRUE;

	const Color fillColor = GameMakeColor( 0, 0, 0, 255 );
	if( ul.y > pixelY )
		TheDisplay->drawFillRect( pixelX, pixelY, width, ul.y - pixelY, fillColor );
	if( lr.y < pixelY + height )
		TheDisplay->drawFillRect( pixelX, lr.y, width, pixelY + height - lr.y, fillColor );
	if( ul.x > pixelX )
		TheDisplay->drawFillRect( pixelX, ul.y, ul.x - pixelX, scaledHeight, fillColor );
	if( lr.x < pixelX + width )
		TheDisplay->drawFillRect( lr.x, ul.y, pixelX + width - lr.x, scaledHeight, fillColor );

	Player *seenBy = rts::getObservedOrLocalPlayer();
	const Bool hacked = seenBy != nullptr && RA3Player::of( seenBy )->isRA3RadarHacked();
	const Int jamSec = seenBy ? static_cast<Int>( RA3Player::of( seenBy )->ra3RadarJamSeconds() ) : 0;
	const Bool jammed = jamSec > 0;

	// 1. TerrainLayer (0x007E9B01)
	TheDisplay->drawImage( m_ra3ArtImage ? m_ra3ArtImage : m_terrainImage, ul.x, ul.y, lr.x, lr.y );

	// 2. ObjectsLayer (0x00A19DAC: refreshed every 6 logic frames when not jammed/hacked)
	const UnsignedInt nowFrame = TheGameLogic ? TheGameLogic->getFrame() : 0;
	if( !jammed && !hacked && (m_cc3ObjectsFrame == ~0u || nowFrame < m_cc3ObjectsFrame || (nowFrame - m_cc3ObjectsFrame) >= 6u) )
	{
		cc3UpdateObjectsTexture();
		m_cc3ObjectsFrame = nowFrame;
	}
	if( !jammed && m_overlayImage )
		TheDisplay->drawImage( m_overlayImage, ul.x, ul.y, lr.x, lr.y );

	// 3. ShroudLayer (0x007E9796: 128x128 255/127/0)
	if( !jammed && m_shroudImage )
		TheDisplay->drawImage( m_shroudImage, ul.x, ul.y, lr.x, lr.y );

	// 4. PingLayer (0x007E7837: hidden while jammed)
	if( !jammed )
		ra3DrawEvents( ul, scaledWidth, scaledHeight );

	// 5. ViewBoxLayer (0x007E8A02: always drawn in 0x007D32C1 when open)
	cc3DrawViewBox( ul, scaledWidth, scaledHeight );

	// 6. StaticLayer (0x007E8319: animated TV static interference scanlines when jammed)
	if( jammed )
		cc3DrawStatic( ul, scaledWidth, scaledHeight, 4 );

	return TRUE;
}
