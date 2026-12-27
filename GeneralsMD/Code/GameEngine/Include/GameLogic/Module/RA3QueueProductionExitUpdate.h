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
#include "Common/INI.h"
#include "Lib/BaseType.h"

class Object;

//-------------------------------------------------------------------------------------------------
// RA3QueueProductionExitUpdate -- how what a building makes comes out: QueueProductionExitUpdate (Red Alert 3 1.12: 7E0BC0, vtable C27D40, its
// way out C1EB3C; 72 bytes)
//-------------------------------------------------------------------------------------------------
class RA3QueueProductionExitUpdateModuleData : public UpdateModuleData
{
public:
	Coord3D m_unitCreatePoint;
	Coord3D m_naturalRallyPoint;
	UnsignedInt m_exitDelayData;
	UnsignedInt m_exitDelayR4 = ~0u;
	Bool m_allowAirborneCreationData;
	UnsignedInt m_initialBurst;
	Real m_placementViewAngle = 0.0f;		///< (+8) how it is turned from the building as it comes out

	RA3QueueProductionExitUpdateModuleData()
	{
		m_unitCreatePoint.zero();
		m_naturalRallyPoint.zero();
		m_exitDelayData = 0;
		m_allowAirborneCreationData = FALSE;
		m_initialBurst = 0;
	}

	static void buildFieldParse( MultiIniFieldParse &p )
	{
		UpdateModuleData::buildFieldParse( p );
		static const FieldParse dataFieldParse[] =
		{
			{ "UnitCreatePoint",       INI::parseCoord3D,             nullptr, offsetof( RA3QueueProductionExitUpdateModuleData, m_unitCreatePoint ) },
			{ "NaturalRallyPoint",     INI::parseCoord3D,             nullptr, offsetof( RA3QueueProductionExitUpdateModuleData, m_naturalRallyPoint ) },
			{ "ExitDelay",             INI::parseDurationUnsignedInt, nullptr, offsetof( RA3QueueProductionExitUpdateModuleData, m_exitDelayData ) },
			{ "ExitDelayR4",           INI::parseDurationUnsignedInt, nullptr, offsetof( RA3QueueProductionExitUpdateModuleData, m_exitDelayR4 ) },
			{ "AllowAirborneCreation", INI::parseBool,                nullptr, offsetof( RA3QueueProductionExitUpdateModuleData, m_allowAirborneCreationData ) },
			{ "PlacementViewAngle",    INI::parseAngleReal,           nullptr, offsetof( RA3QueueProductionExitUpdateModuleData, m_placementViewAngle ) },
			{ "InitialBurst",          INI::parseUnsignedInt,         nullptr, offsetof( RA3QueueProductionExitUpdateModuleData, m_initialBurst ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		p.add( dataFieldParse );
	}
};

//-------------------------------------------------------------------------------------------------
class RA3QueueProductionExitUpdate : public UpdateModule, public ExitInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3QueueProductionExitUpdate, "RA3QueueProductionExitUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3QueueProductionExitUpdate, RA3QueueProductionExitUpdateModuleData )

public:
	virtual ExitInterface *getUpdateExitInterface() override { return this; }

	RA3QueueProductionExitUpdate( Thing *thing, const ModuleData *moduleData );

	virtual Bool isExitBusy() const override { return FALSE; }
	virtual ExitDoorType reserveDoorForExit( const ThingTemplate *objType, Object *specificObject ) override;
	virtual void exitObjectViaDoor( Object *newObj, ExitDoorType exitDoor ) override;
	virtual void exitObjectByBudding( Object *newObj, Object *budHost ) override;
	virtual void unreserveDoorForExit( ExitDoorType exitDoor ) override;

	virtual void setRallyPoint( const Coord3D *pos ) override;
	virtual const Coord3D *getRallyPoint() const override;
	virtual Bool getExitPosition( Coord3D &exitPosition ) const override;
	virtual Bool getNaturalRallyPoint( Coord3D &rallyPoint, Bool offset = TRUE ) const override;

	virtual UpdateSleepTime update() override;

protected:
	UnsignedInt m_currentDelay;
	Coord3D m_rallyPoint;
	Bool m_rallyPointExists;
	Real m_creationClearDistance;		///< (+60: 0 for ever, only saved)
	UnsignedInt m_currentBurstCount;

	Bool isFreeToExit() const;
	void oneCameOut();
};

/// (7210A0, E1: with CanRallyToSlaughter, 720F10, a point within 15 of an ally that slaughters is that one's place; no data sets it)
/// nullptr: none any more (the exit's +32, 4D84C0)
inline void RA3QueueProductionExitUpdate::setRallyPoint( const Coord3D *pos )
{
	m_rallyPointExists = pos != nullptr;
	if ( pos != nullptr )
		m_rallyPoint = *pos;
}

inline const Coord3D *RA3QueueProductionExitUpdate::getRallyPoint() const
{
	if ( m_rallyPointExists )
		return &m_rallyPoint;

	return nullptr;
}
