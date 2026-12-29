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

// FILE: CC3Radar.cpp
// Desc: Command & Conquer 3 / Kane's Wrath 5-layer minimap radar (CC3Radar.h)

#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3Player.h"
#include "Common/SageAssetManager.h"
#include "Common/SageEnums.h"
#include "Common/SageGame.h"
#include "Common/Team.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3SpecialDisguiseUpdate.h"
#include "GameLogic/Module/RA3TiberiumCrystalBehavior.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameClient/ClientRandomValue.h"
#include "GameClient/Color.h"
#include "GameClient/Display.h"
#include "GameClient/Image.h"
#include "GameClient/Line2D.h"
#include "GameClient/RA3UIData.h"
#include "GameClient/TerrainRoads.h"
#include "GameClient/TerrainVisual.h"
#include "W3DDevice/Common/CC3Radar.h"
#include "W3DDevice/GameClient/Module/RA3ModelDraw.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"
#include "WW3D2/texture.h"
#include "WW3D2/vulkan/vk8_core.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

//-------------------------------------------------------------------------------------------------
Bool CC3Radar::radarOn()
{
	const char *v = getenv( "GGC_CC3_RADAR_OLD" );
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only &&
	       TheSageAssetManager != nullptr && Sage::structuredGame( TheSageAssetManager->game() ) &&
	       !(v != nullptr && v[ 0 ] == '1');
}

//-------------------------------------------------------------------------------------------------
CC3Radar::CC3Radar() : m_objectsFrame( ~0u )
{
}

//-------------------------------------------------------------------------------------------------
CC3Radar::~CC3Radar()
{
}

//-------------------------------------------------------------------------------------------------
void CC3Radar::reset()
{
	RA3Radar::reset();
	m_objectsFrame = ~0u;
}

//-------------------------------------------------------------------------------------------------
void CC3Radar::newMap( TerrainLogic *terrain )
{
	W3DRadar::newMap( terrain );
	m_objectsFrame = ~0u;
	if( terrain != nullptr && m_ra3ArtImage == nullptr )
		buildTerrainTexture( terrain );
}

//-------------------------------------------------------------------------------------------------
void CC3Radar::refreshTerrain( TerrainLogic *terrain )
{
	W3DRadar::refreshTerrain( terrain );
	if( terrain != nullptr && m_ra3ArtImage == nullptr )
		buildTerrainTexture( terrain );
}

//-------------------------------------------------------------------------------------------------
void CC3Radar::refreshObjects()
{
	updateObjectsTexture();
}

//-------------------------------------------------------------------------------------------------
void CC3Radar::draw( Int pixelX, Int pixelY, Int width, Int height )
{
	if( !rts::localPlayerHasRadar() )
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
			drawOwnLook( ul, lr );
			return;
		}
	}
	W3DRadar::draw( pixelX, pixelY, width, height );
}

//-------------------------------------------------------------------------------------------------
const std::vector<Radar::Picture> *CC3Radar::pictures() const
{
	static const std::vector<Picture> s_empty;
	return &s_empty;
}

//-------------------------------------------------------------------------------------------------
void CC3Radar::ra3PlacePicture( TerrainLogic *terrain )
{
	if( m_ra3ArtImage == nullptr || terrain == nullptr || !RA3Scripts::mapBordersOn() )
		return;
	// CC3 1.9 IDA 0x007E9B01 + 0x00A12603 (E2): CC3 <map>_art.tga covers playable mapExtent directly with full (0..1) UVs.
	if( m_ra3Border == nullptr )
	{
		Region2D fullUv;
		fullUv.lo.x = 0.0f;
		fullUv.lo.y = 0.0f;
		fullUv.hi.x = 1.0f;
		fullUv.hi.y = 1.0f;
		m_ra3ArtImage->setUV( &fullUv );
		return;
	}
	RA3Radar::ra3PlacePicture( terrain );
}

//-------------------------------------------------------------------------------------------------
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
void CC3Radar::buildTerrainTexture( TerrainLogic *terrain )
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
void CC3Radar::updateObjectsTexture()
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
void CC3Radar::drawViewBox( const ICoord2D &ul, Int width, Int height )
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
void CC3Radar::drawStatic( const ICoord2D &ul, Int width, Int height, Int jamSeverity )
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
Bool CC3Radar::drawOwnLook( const ICoord2D &ul, const ICoord2D &lr )
{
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
	if( !jammed && !hacked && (m_objectsFrame == ~0u || nowFrame < m_objectsFrame || (nowFrame - m_objectsFrame) >= 6u) )
	{
		updateObjectsTexture();
		m_objectsFrame = nowFrame;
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
	drawViewBox( ul, scaledWidth, scaledHeight );

	// 6. StaticLayer (0x007E8319: animated TV static interference scanlines when jammed)
	if( jammed )
		drawStatic( ul, scaledWidth, scaledHeight, 4 );

	return TRUE;
}
