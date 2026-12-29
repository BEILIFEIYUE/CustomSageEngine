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
// CC3FloodUpdate.cpp -- Kane's Wrath 1.02 FloodUpdate implementation.
// -------------------------------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/CC3FloodUpdate.h"

#include "Common/BezierSegment.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "WWMath/DetMath.h"
#include "WWMath/matrix3d.h"
#include "WWMath/vector3.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace
{

// KW 0x005905B2..0x005905FC: wraps angle in radians into (-PI, PI]
static Real normalizeAngleRad(Real angle)
{
	static const Real KW_PI = 3.1415927f;
	static const Real KW_TWO_PI = 6.2831855f;
	while (angle > KW_PI)
		angle -= KW_TWO_PI;
	while (angle <= -KW_PI)
		angle += KW_TWO_PI;
	return angle;
}

// KW 0x0060BAC4..0x0060BB9D: computes signed 2D yaw delta from unit->getUnitDirectionVector2D()
// toward targetPos in XY plane. Returns 0.0f if 2D distance is 0.0f.
static Real calcSignedAngleDelta2D(const Object *unit, const Coord3D &targetPos)
{
	const Coord3D *curPos = unit->getPosition();
	const Real dx = targetPos.x - curPos->x;
	const Real dy = targetPos.y - curPos->y;
	const Real len = sqrtf(dx * dx + dy * dy);
	if (len == 0.0f)
		return 0.0f;

	const Real invLen = 1.0f / len;
	const Real ux = dx * invLen;
	const Real uy = dy * invLen;

	const Coord3D *dir2D = unit->getUnitDirectionVector2D();
	Real dot = ux * dir2D->x + uy * dir2D->y;
	if (dot < -1.0f)
		dot = -1.0f;
	else if (dot > 1.0f)
		dot = 1.0f;

	Real delta = DETMATH_acosf(dot);
	// KW 0x0060BB87..0x0060BB98: cross = uy * dir2D->x - ux * dir2D->y; if (cross < 0.0f) delta = -delta
	if (uy * dir2D->x - ux * dir2D->y < 0.0f)
		delta = -delta;
	return delta;
}

// Flat single-line INI entry emitted by SageObjectImport (compatible with tryConvertCC3ModuleSpec):
//   DataListMember = <UnitType> <Speed> <x1> <y1> <z1> <x2> <y2> <z2> <x3> <y3> <z3> <x4> <y4> <z4>
static void parseDataListMemberLine(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	std::vector<CC3FloodMemberData> *list = static_cast<std::vector<CC3FloodMemberData> *>(store);
	CC3FloodMemberData member;
	member.m_unitType = ini->getNextToken();
	member.m_speed = INI::scanReal(ini->getNextToken());
	Coord3D *pts[4] =
	{
		&member.m_controlPointOffsetOne,
		&member.m_controlPointOffsetTwo,
		&member.m_controlPointOffsetThree,
		&member.m_controlPointOffsetFour
	};
	for (Int i = 0; i < 4; ++i)
	{
		pts[i]->x = INI::scanReal(ini->getNextToken());
		pts[i]->y = INI::scanReal(ini->getNextToken());
		pts[i]->z = INI::scanReal(ini->getNextToken());
	}
	list->push_back(std::move(member));
}

// Sub-block INI entry for standalone scenario readability:
//   FloodMemberData
//     UnitType = ...
//     Speed = ...
//     ControlPointOffsetOne = X:... Y:... Z:...
//     ...
//   End
static void parseFloodMemberBlock(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	static const FieldParse memberFieldParse[] =
	{
		{ "UnitType", INI::parseAsciiString, nullptr, offsetof(CC3FloodMemberData, m_unitType) },
		{ "Speed", INI::parseReal, nullptr, offsetof(CC3FloodMemberData, m_speed) },
		{ "ControlPointOffsetOne", INI::parseCoord3D, nullptr, offsetof(CC3FloodMemberData, m_controlPointOffsetOne) },
		{ "ControlPointOffsetTwo", INI::parseCoord3D, nullptr, offsetof(CC3FloodMemberData, m_controlPointOffsetTwo) },
		{ "ControlPointOffsetThree", INI::parseCoord3D, nullptr, offsetof(CC3FloodMemberData, m_controlPointOffsetThree) },
		{ "ControlPointOffsetFour", INI::parseCoord3D, nullptr, offsetof(CC3FloodMemberData, m_controlPointOffsetFour) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	std::vector<CC3FloodMemberData> *list = static_cast<std::vector<CC3FloodMemberData> *>(store);
	CC3FloodMemberData member;
	ini->initFromINI(&member, memberFieldParse);
	list->push_back(std::move(member));
}

} // namespace

//-------------------------------------------------------------------------------------------------
void CC3FloodUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "AngleOfFlow", INI::parseReal, nullptr, offsetof(CC3FloodUpdateModuleData, m_angleOfFlow) },
		{ "IsDirectionRelative", INI::parseBool, nullptr, offsetof(CC3FloodUpdateModuleData, m_isDirectionRelative) },
		{ "DataListMember", parseDataListMemberLine, nullptr, offsetof(CC3FloodUpdateModuleData, m_dataList) },
		{ "FloodMemberData", parseFloodMemberBlock, nullptr, offsetof(CC3FloodUpdateModuleData, m_dataList) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
Bool CC3FloodUpdate::isEnabled()
{
	const char *old = GGC_LOGIC_ENV("GGC_KW_FLOOD_UPDATE_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
// KW 0x0062B65B..0x0062B694: UpdateModule ctor (wakes immediately), m_rays empty, m_initialized = 0
//-------------------------------------------------------------------------------------------------
CC3FloodUpdate::CC3FloodUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData ),
	  m_initialized(FALSE)
{
	setWakeFrame(getObject(), isEnabled() ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
CC3FloodUpdate::~CC3FloodUpdate()
{
}

//-------------------------------------------------------------------------------------------------
// KW 0x00604927..0x00604B46:
//   1. angle = d->m_angleOfFlow; if (d->m_isDirectionRelative) angle = normalizeAngle(self->getOrientation() + angle);
//   2. Rotates each ControlPointOffsetOne..Four (x, y) in 2D by angle (0x004BAF3B), translates by
//      (self->getPosition()->x, self->getPosition()->y), and sets z = 0.0f (0x006049D0..0x00604AD0).
//   3. Builds BezierSegment(cp) (0x00752B1B), approxLen = seg.getApproximateLength(1.0f) (0x00752F65),
//      numSegments = max(2, (Int)ceil(approxLen / member.m_speed)) (0x00604B04..0x00604B2D),
//      and samples numSegments points into outPoints via seg.getSegmentPoints (0x0075371A).
//-------------------------------------------------------------------------------------------------
void CC3FloodUpdate::buildBezierPathPoints( const CC3FloodMemberData &member, VecCoord3D &outPoints ) const
{
	const CC3FloodUpdateModuleData *d = getCC3FloodUpdateModuleData();
	const Object *self = getObject();
	outPoints.clear();
	if (self == nullptr)
		return;

	Real angle = d->m_angleOfFlow;
	if (d->m_isDirectionRelative)
		angle = normalizeAngleRad(self->getOrientation() + angle);

	const Real c = DETMATH_cosf(angle);
	const Real s = DETMATH_sinf(angle);
	const Coord3D *origin = self->getPosition();
	const Real originX = origin->x;
	const Real originY = origin->y;

	const Coord3D *offsets[4] =
	{
		&member.m_controlPointOffsetOne,
		&member.m_controlPointOffsetTwo,
		&member.m_controlPointOffsetThree,
		&member.m_controlPointOffsetFour
	};

	Coord3D cp[4];
	for (Int i = 0; i < 4; ++i)
	{
		const Real ox = offsets[i]->x;
		const Real oy = offsets[i]->y;
		cp[i].x = (ox * c - oy * s) + originX;
		cp[i].y = (ox * s + oy * c) + originY;
		cp[i].z = 0.0f;
	}

	BezierSegment seg(cp);
	const Real approxLen = seg.getApproximateLength(1.0f);
	Int numSegments = 2;
	if (member.m_speed > 0.0f)
	{
		const Int steps = (Int)ceilf(approxLen / member.m_speed);
		if (steps > 2)
			numSegments = steps;
	}
	seg.getSegmentPoints(numSegments, &outPoints);
}

//-------------------------------------------------------------------------------------------------
// KW 0x006355B7..0x00635709:
//   Spawns one UnitType object per FloodMemberData on self->getTeam() (0x006A6DC5, no setProducer),
//   builds its Bezier path points (0x00604927), sets initial Matrix3D transform at point[0] facing
//   normalize(point[1] - point[0]) (0x0089BA89 -> 0x00619477), and marks m_initialized = TRUE.
//-------------------------------------------------------------------------------------------------
void CC3FloodUpdate::initFloodRays()
{
	const CC3FloodUpdateModuleData *d = getCC3FloodUpdateModuleData();
	Object *self = getObject();
	if (self == nullptr || TheThingFactory == nullptr)
	{
		m_initialized = TRUE;
		return;
	}

	m_rays.clear();
	m_rays.reserve(d->m_dataList.size());

	for (const CC3FloodMemberData &member : d->m_dataList)
	{
		if (member.m_unitType.isEmpty())
			continue;
		const ThingTemplate *tmpl = TheThingFactory->findTemplate(member.m_unitType);
		if (tmpl == nullptr)
			continue;
		Object *unit = TheThingFactory->newObject(tmpl, self->getTeam());
		if (unit == nullptr)
			continue;

		FloodRayState ray;
		ray.m_unitID = unit->getID();
		ray.m_currentIndex = 0;
		buildBezierPathPoints(member, ray.m_pathPoints);

		if (ray.m_pathPoints.size() >= 2)
		{
			const Coord3D &p0 = ray.m_pathPoints[0];
			const Coord3D &p1 = ray.m_pathPoints[1];
			Vector3 dir(p1.x - p0.x, p1.y - p0.y, p1.z - p0.z);
			if (dir.Length2() > 0.0f)
				dir.Normalize();
			Matrix3D mtx;
			mtx.buildTransformMatrix(Vector3(p0.x, p0.y, p0.z), dir);
			unit->setTransformMatrix(&mtx);
		}

		m_rays.push_back(std::move(ray));
	}

	m_initialized = TRUE;
}

//-------------------------------------------------------------------------------------------------
// KW 0x0068FFD1..0x0069010D:
//   - Calls initFloodRays() if !m_initialized, then immediately advances every ray on the same frame.
//   - Pre-increments ++ray.m_currentIndex (0x0069002F).
//   - If idx < count: snaps z to terrain height (0x00690086), calls unit->setPosition(&pos), and if
//     idx + 1 < count, rotates unit in 2D toward pathPoints[idx + 1] (0x0060BAC4 -> 0x006A515E).
//   - Else (idx >= count): kills unit with DAMAGE_UNRESISTABLE (8), DEATH_NORMAL (1) (0x006863B8).
//   - Always returns UPDATE_SLEEP_NONE (1 at 0x00690107..0x0069010A).
//-------------------------------------------------------------------------------------------------
UpdateSleepTime CC3FloodUpdate::update()
{
	if (!isEnabled())
		return UPDATE_SLEEP_FOREVER;

	if (!m_initialized)
		initFloodRays();

	for (FloodRayState &ray : m_rays)
	{
		if (ray.m_unitID == INVALID_ID || TheGameLogic == nullptr)
			continue;
		Object *unit = TheGameLogic->findObjectByID(ray.m_unitID);
		if (unit == nullptr)
			continue;

		const Int idx = ++ray.m_currentIndex;
		const Int count = (Int)ray.m_pathPoints.size();
		if (idx < count)
		{
			Coord3D pos = ray.m_pathPoints[(size_t)idx];
			pos.z = TheTerrainLogic != nullptr ? TheTerrainLogic->getGroundHeight(pos.x, pos.y) : 0.0f;
			unit->setPosition(&pos);

			if (idx + 1 < count)
			{
				const Real curOrient = unit->getOrientation();
				const Real delta = calcSignedAngleDelta2D(unit, ray.m_pathPoints[(size_t)(idx + 1)]);
				unit->setOrientation(curOrient + delta);
			}
		}
		else
		{
			unit->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
		}
	}

	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void CC3FloodUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
// KW 0x0065A619..0x0065A736: UpdateModule::xfer + version 1 + rayCount + per-ray (unitID,
// pathPoints vector, currentIndex) + m_initialized.
//-------------------------------------------------------------------------------------------------
void CC3FloodUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	UpdateModule::xfer( xfer );

	Int rayCount = (Int)m_rays.size();
	xfer->xferInt( &rayCount );
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_rays.clear();
		if (rayCount > 0)
			m_rays.resize((size_t)rayCount);
	}

	for (Int i = 0; i < rayCount; ++i)
	{
		FloodRayState &ray = m_rays[(size_t)i];
		xfer->xferObjectID( &ray.m_unitID );

		Int ptCount = (Int)ray.m_pathPoints.size();
		xfer->xferInt( &ptCount );
		if (xfer->getXferMode() == XFER_LOAD)
		{
			ray.m_pathPoints.clear();
			if (ptCount > 0)
				ray.m_pathPoints.resize((size_t)ptCount);
		}
		for (Int j = 0; j < ptCount; ++j)
			xfer->xferCoord3D( &ray.m_pathPoints[(size_t)j] );

		xfer->xferInt( &ray.m_currentIndex );
	}

	xfer->xferBool( &m_initialized );
}

//-------------------------------------------------------------------------------------------------
void CC3FloodUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
