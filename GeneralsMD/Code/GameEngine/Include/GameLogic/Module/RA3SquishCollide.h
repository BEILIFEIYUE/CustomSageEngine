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

// ---------------------------------------------------------------------------
// RA3SquishCollide.h -- Red Alert 3's SquishCollide (1:1 module per XML
// <SquishCollide>, owning CrushAnimTime, CrushKillDelay, UseDirectionCheck,
// UseVehicleStyleCrush, and AllowAllyCrush, matching retail 0x007A34E0).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/CollideModule.h"

//-------------------------------------------------------------------------------------------------
class RA3SquishCollideModuleData : public CollideModuleData
{
public:
	UnsignedInt m_crushAnimTime = 30;       ///< CrushAnimTime (default 1.0s)
	Int m_crushKillDelayMs = 500;           ///< CrushKillDelay in ms (default 0.5s)
	Bool m_useDirectionCheck = TRUE;        ///< UseDirectionCheck (default true)
	Bool m_useVehicleStyleCrush = FALSE;    ///< UseVehicleStyleCrush (default false)
	Bool m_allowAllyCrush = FALSE;          ///< AllowAllyCrush (default false)
	Bool m_levelZeroSquish = FALSE;         ///< TRUE when object crushableLevel == 0

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3SquishCollide : public CollideModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SquishCollide, "RA3SquishCollide" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SquishCollide, RA3SquishCollideModuleData )

public:
	RA3SquishCollide( Thing *thing, const ModuleData *moduleData );

	static const RA3SquishCollide *of( const Object *obj );
	Int getCrushKillDelayMs() const { return getRA3SquishCollideModuleData()->m_crushKillDelayMs; }

	virtual void onCollide( Object *other, const Coord3D *loc, const Coord3D *normal ) override;
};
