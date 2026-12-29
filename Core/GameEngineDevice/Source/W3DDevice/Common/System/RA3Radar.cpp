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
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Scripts.h"
#include "GameClient/Color.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameWindow.h"
#include "GameClient/Image.h"
#include "GameClient/Line2D.h"
#include "GameClient/TerrainVisual.h"
#include "GameClient/Water.h"
#include "GameClient/RA3TacticalUIData.h"
#include "W3DDevice/GameClient/Module/RA3ModelDraw.h"
#include "W3DDevice/Common/W3DRadar.h"
#include "W3DDevice/Common/RA3Radar.h"
#include "W3DDevice/Common/CC3Radar.h"
#include "Common/SageW3D.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/RA3/RA3Terrain.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "WW3D2/texture.h"
#include "WW3D2/gfxcaps.h"
#include "WWMath/vector2i.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <set>

//-------------------------------------------------------------------------------------------------
W3DRadar *W3DRadar::create()
{
	if( TheGlobalData && TheGlobalData->m_ra3Only )
	{
		if( CC3Radar::radarOn() )
			return NEW CC3Radar;
		return NEW RA3Radar;
	}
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
