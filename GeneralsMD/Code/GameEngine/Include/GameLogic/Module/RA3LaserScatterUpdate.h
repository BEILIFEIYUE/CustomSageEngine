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

#pragma once

#include "GameLogic/Module/UpdateModule.h"

//-------------------------------------------------------------------------------------------------
// RA3LaserScatterUpdate -- 1:1 module for LaserScatterUpdate.xsd (IDA 0x007E1580 / 0x006F2E50)
//-------------------------------------------------------------------------------------------------
class RA3LaserScatterUpdateModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_laserLifetime = LOGICFRAMES_PER_SECOND;
	Real m_groundWidthMultiplier = 0.1f;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3LaserScatterUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3LaserScatterUpdate, "RA3LaserScatterUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3LaserScatterUpdate, RA3LaserScatterUpdateModuleData )

public:
	RA3LaserScatterUpdate( Thing *thing, const ModuleData *moduleData );

	static RA3LaserScatterUpdate *of( const Object *obj );
	UnsignedInt getLaserLifetime() const { return getRA3LaserScatterUpdateModuleData()->m_laserLifetime; }
	void activateScatterLaser( ObjectID targetID, const Coord3D &to );
	void scheduleDestroyAfterLifetime();

	static Bool ownNodes();		///< Red Alert 3's nodes live and die as 1.12's do
	static UnsignedInt lifetimeFrames(UnsignedInt ms);	///< LaserLifetime in frames

	virtual UpdateSleepTime update() override;

private:
	UnsignedInt m_endFrame;
};
