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

// FILE: RA3Placing.cpp ////////////////////////////////////////////////////////////////////////////
// Desc:   where a thing of Red Alert 3 is: put somewhere, turned, how high it is
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Object/RA3Placing.h"
#include "GameLogic/TerrainLogic.h"

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3Placing::choose()
{
	static RA3Placing s_ownWay;
	const Bool own = RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_PLACING_OLD") );
	Thing::setPlacing( own ? &s_ownWay : nullptr );
}

//-------------------------------------------------------------------------------------------------
/// where it was, to be told of once it has moved
struct RA3Placing::Before
{
	explicit Before(const Thing &thing) : transform(thing.m_transform), at(thing.m_cachedPos), angle(thing.m_cachedAngle) {}
	void tell(Thing &thing) const { thing.reactToTransformChange( &transform, &at, angle ); }

	const Matrix3D transform;
	const Coord3D at;
	const Real angle;
};

//-------------------------------------------------------------------------------------------------
/** (7E3D00, E1) its turn stays; both heights are to be asked again. One with STICK_TO_TERRAIN_SLOPE lies along the ground there */
void RA3Placing::setPosition(Thing &thing, const Coord3D &at) const
{
	if (thing.m_template->isKindOf( KINDOF_STICK_TO_TERRAIN_SLOPE ))
	{
		Matrix3D along;
		TheTerrainLogic->alignOnTerrain( thing.m_cachedAngle, at, true, along );
		setTransform( thing, along );
		return;
	}
	const Before before( thing );
	thing.m_transform.Set_Translation( Vector3( at.x, at.y, at.z ) );
	thing.m_cachedPos = at;
	thing.m_cacheFlags &= ~(Thing::VALID_ALTITUDE_TERRAIN | Thing::VALID_ALTITUDE_SEALEVEL);
	before.tell( thing );
}

//-------------------------------------------------------------------------------------------------
/** (7E3170, E1) upright, or along the ground with STICK_TO_TERRAIN_SLOPE; where it is, and so its heights, stay.
	* The original brings the two axes to length 1 once more, which can only change their last bit: not here */
void RA3Placing::setOrientation(Thing &thing, Real angle) const
{
	const Before before( thing );
	Coord3D at;
	at.x = thing.m_transform.Get_X_Translation();
	at.y = thing.m_transform.Get_Y_Translation();
	at.z = thing.m_transform.Get_Z_Translation();
	if (thing.m_template->isKindOf( KINDOF_STICK_TO_TERRAIN_SLOPE ))
		TheTerrainLogic->alignOnTerrain( angle, at, true, thing.m_transform );
	else
	{
		const Coord3D up = { 0.0f, 0.0f, 1.0f };
		const Coord3D ahead = { Cos( angle ), Sin( angle ), 0.0f };
		Coord3D x, y;
		Coord3D::crossProduct( up, ahead, y );
		Coord3D::crossProduct( y, up, x );
		thing.m_transform.Set( x.x, y.x, up.x, at.x,
		                       x.y, y.y, up.y, at.y,
		                       x.z, y.z, up.z, at.z );
	}
	thing.m_cachedAngle = normalizeAngle( angle );
	thing.m_cachedPos = at;
	thing.m_cacheFlags &= ~Thing::VALID_DIRVECTOR;
	before.tell( thing );
}

//-------------------------------------------------------------------------------------------------
/** (7E3480, E1) its angle is the matrix's about the vertical; nothing asked before holds */
void RA3Placing::setTransform(Thing &thing, const Matrix3D &transform) const
{
	const Before before( thing );
	thing.m_transform = transform;
	thing.m_cachedPos.x = transform.Get_X_Translation();
	thing.m_cachedPos.y = transform.Get_Y_Translation();
	thing.m_cachedPos.z = transform.Get_Z_Translation();
	thing.m_cachedAngle = transform.Get_Z_Rotation();
	thing.m_cacheFlags = 0;
	before.tell( thing );
}

//-------------------------------------------------------------------------------------------------
/** (7DF6D0, E1) asked once a place. The original keeps the old one while another thread than the logic's asks: we ask from one */
Real RA3Placing::heightAboveTerrain(const Thing &thing) const
{
	if ((thing.m_cacheFlags & Thing::VALID_ALTITUDE_TERRAIN) == 0)
	{
		thing.m_cachedAltitudeAboveTerrain = thing.calculateHeightAboveTerrain();
		thing.m_cacheFlags |= Thing::VALID_ALTITUDE_TERRAIN;
	}
	return thing.m_cachedAltitudeAboveTerrain;
}

//-------------------------------------------------------------------------------------------------
/** (7E2A90, E1) over the water where there is some, else over the ground */
Real RA3Placing::heightAboveTerrainOrWater(const Thing &thing) const
{
	if ((thing.m_cacheFlags & Thing::VALID_ALTITUDE_SEALEVEL) == 0)
	{
		const Coord3D &at = thing.m_cachedPos;
		Real water;
		thing.m_cachedAltitudeAboveTerrainOrWater = TheTerrainLogic->isUnderwater( at.x, at.y, &water ) ? at.z - water : heightAboveTerrain( thing );
		thing.m_cacheFlags |= Thing::VALID_ALTITUDE_SEALEVEL;
	}
	return thing.m_cachedAltitudeAboveTerrainOrWater;
}
