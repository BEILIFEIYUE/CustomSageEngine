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

// CC3ActiveBody.h -- Command & Conquer 3: the body of the units and buildings (ActiveBody).
// Its parameters are Red Alert 3's of the same names (RA3ActiveBody); what is the game's own goes here.

#pragma once

#include "GameLogic/Module/RA3ActiveBody.h"

class SageAssetManager;

//-------------------------------------------------------------------------------------------------
class CC3ActiveBody : public RA3ActiveBody
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3ActiveBody, "CC3ActiveBody" )
	MAKE_CC3_MODULE_MACRO( CC3ActiveBody )

public:
	CC3ActiveBody( Thing *thing, const ModuleData *moduleData );

	static Bool cc3DamageFXOn( const SageAssetManager *mgr );
	static void doCC3DamageFX( const Object *victim, const DamageInfo *damageInfo,
		UnsignedInt damageFXId, UnsignedInt &nextFrame, Int &lastType );
	static void playCC3ObjectDamageFX( UnsignedInt damageFX, Int fxType, Real amount, const Object *source,
		const Object *victim, UnsignedInt &nextFrame, Int &lastType, const Coord3D *fallbackHitPos = nullptr );
	static Bool tryPlayGroundDamageFX( Int fxType, Real amount, const Object *source, const Coord3D &pos );

protected:
	virtual void doDamageFX( const DamageInfo *damageInfo ) override;
};
