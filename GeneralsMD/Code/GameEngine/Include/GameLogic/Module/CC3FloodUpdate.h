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

// -------------------------------------------------------------------------------------------------
// CC3FloodUpdate.h -- Kane's Wrath 1.02 FloodUpdate (NODVeinDetonation -> VeinDetonationChunk).
//
// IDA Contract (kw_agent3.i64, E1/E2 verified):
//   - TypeDescriptor: 0x00B7D6D0, ModuleHandler: 0x006A2619 (sizeof = 0x30)
//   - ctor: 0x0062B65B..0x0062B694, dtor: 0x0065A5C9..0x0065A614 (deleting dtor: 0x0066D07A)
//   - VTABLE(this+0x00 ObjectModule)         = 0x00A79D24 ([0]=0x0066D07A, [2]=0x0062B697 "FloodUpdate",
//                                                          [3]=0x0065A619 xfer, [4]=0x0062B69D nameKey)
//   - VTABLE(this+0x10 BehaviorModule)       = 0x00A79C3C ([9]=0x004B7EA8 getUpdate -> this+0x14)
//   - VTABLE(this+0x14 UpdateModuleInterface)= 0x00A79C24 ([0]=0x0068FFD1 update, [1]=0x00718A7C phase=2,
//                                                          [2]=0x004BAFBF disabledMask=NONE,
//                                                          [3]=0x005F38C7 sleepy priority)
//   - ModuleData layout (SageXmlLayout_KW.inl):
//       FloodUpdateModuleData (0x7BB5E0ADu, 24 bytes):
//         +0x08 float AngleOfFlow (XV_REAL, raw radians, default 0.0f)
//         +0x0C DataList (list of FloodMemberData)
//         +0x14 bool IsDirectionRelative (default false)
//       FloodMemberData (0x8CFB9267u, 56 bytes):
//         +0x00 UnitType (GameObjectWeakRef)
//         +0x04 float Speed (XV_REAL, world distance per logic frame -- NOT divided by 15!)
//         +0x08..+0x37 Coord3D ControlPointOffsetOne..Four (4 x 12 bytes)
//   - Exact runtime behavior (0x0068FFD1 -> 0x006355B7 -> 0x00604927):
//       1. On first update() (!m_initialized, 0x006355B7): spawns ONE UnitType object per DataList
//          entry on getObject()->getTeam() (0x006A6DC5, no setProducer), computes 2D-rotated cubic
//          Bezier control points around getObject()->getPosition() (z forced to 0.0f), samples
//          numSegments = max(2, ceil(approxLength / Speed)) points via BezierSegment (0x00752B1B,
//          0x00752F65, 0x0075371A), and orients the unit from point[0] toward point[1] (0x0089BA89).
//       2. On EVERY update() (including frame 0 immediately after initFloodRays()): pre-increments
//          currentIndex (++ray.m_currentIndex at 0x0069002F). While idx < pathPoints.size(), snaps
//          point[idx].z to terrain ground height (0x00690086), calls unit->setPosition(&pos), and if
//          idx + 1 < pathPoints.size() rotates unit in 2D toward point[idx + 1] (0x0060BAC4). Once
//          idx >= pathPoints.size(), calls unit->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL) (0x006863B8
//          with damageType=8, deathType=1). Always returns UPDATE_SLEEP_NONE (1 at 0x00690107);
//          NODVeinDetonation itself expires via DeletionUpdate (MinFrames=60, MaxFrames=60).
//   - Logic switch: GGC_KW_FLOOD_UPDATE_OLD=1 disables all runtime behavior (HEAD parity).
// -------------------------------------------------------------------------------------------------

#pragma once

#include "Common/STLTypedefs.h"
#include "GameLogic/Module/UpdateModule.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
struct CC3FloodMemberData
{
	AsciiString m_unitType;
	Real m_speed = 0.0f;
	Coord3D m_controlPointOffsetOne = { 0.0f, 0.0f, 0.0f };
	Coord3D m_controlPointOffsetTwo = { 0.0f, 0.0f, 0.0f };
	Coord3D m_controlPointOffsetThree = { 0.0f, 0.0f, 0.0f };
	Coord3D m_controlPointOffsetFour = { 0.0f, 0.0f, 0.0f };
};

//-------------------------------------------------------------------------------------------------
class CC3FloodUpdateModuleData : public UpdateModuleData
{
public:
	Real m_angleOfFlow = 0.0f;
	std::vector<CC3FloodMemberData> m_dataList;
	Bool m_isDirectionRelative = FALSE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class CC3FloodUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3FloodUpdate, "CC3FloodUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3FloodUpdate, CC3FloodUpdateModuleData )

public:
	struct FloodRayState
	{
		ObjectID m_unitID = INVALID_ID;		///< KW node+0x00
		VecCoord3D m_pathPoints;			///< KW node+0x04..0x0C
		Int m_currentIndex = 0;				///< KW node+0x10
	};

	CC3FloodUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;

private:
	static Bool isEnabled();
	void initFloodRays();
	void buildBezierPathPoints( const CC3FloodMemberData &member, VecCoord3D &outPoints ) const;

	std::vector<FloodRayState> m_rays;		///< KW this+0x28: active spawned ray state nodes
	Bool m_initialized;						///< KW this+0x2C: set TRUE at end of initFloodRays()
};
