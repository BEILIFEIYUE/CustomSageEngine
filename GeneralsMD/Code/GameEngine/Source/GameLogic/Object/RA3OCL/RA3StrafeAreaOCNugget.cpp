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
// RA3StrafeAreaOCNugget.cpp -- Standalone 1:1 StrafeAreaNugget (<StrafeAreaSquad>)
// for Red Alert 3 & Uprising ObjectCreationList (AssetTypeObjectCreationList.xsd,
// TypeId=0xECEA0467, exec=0x007AF3C0).
// ---------------------------------------------------------------------------

#include "PreRTS.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "Common/SageGame.h"
#include "Common/LogicSwitch.h"

#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingFactory.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Module/RA3StrafeAreaUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"
#include "GameLogic/RA3OCL/RA3StrafeAreaOCNugget.h"
#include "GameLogic/TerrainLogic.h"

#include <cmath>
#include "WWMath/DetMath.h"

//-------------------------------------------------------------------------------------------------
RA3StrafeAreaOCNugget::RA3StrafeAreaOCNugget()
{
	m_interOffset.zero();
	m_intraOffset.zero();
}

//-------------------------------------------------------------------------------------------------
Object *RA3StrafeAreaOCNugget::create(const Object *primaryObj, const Coord3D *primary, const Coord3D *secondary, Real angle, UnsignedInt /*lifetimeFrames*/) const
{
	const Coord3D *at = secondary ? secondary : primary;
	if (!at)
		return nullptr;
	const ThingTemplate *tt = TheThingFactory ? TheThingFactory->findTemplate(m_objectName) : nullptr;
	if (!tt)
		return nullptr;
	Team *team = primaryObj && primaryObj->getControllingPlayer()
		? RA3Player::madeTeam(primaryObj)
		: ThePlayerList->getNeutralPlayer()->getDefaultTeam();

	Real dirX = 1.0f, dirY = 0.0f;
	if (angle != INVALID_ANGLE)
	{
		dirX = DETMATH_cosf(angle);
		dirY = DETMATH_sinf(angle);
	}
	else if (primaryObj)
	{
		const Real dx = at->x - primaryObj->getPosition()->x;
		const Real dy = at->y - primaryObj->getPosition()->y;
		const Real len = sqrtf(dx * dx + dy * dy);
		if (len > 1.0f)
		{
			dirX = dx / len;
			dirY = dy / len;
		}
	}

	auto shift = [&](Coord3D &p, const Coord3D &off, Real times)
	{
		p.x += (off.x * dirX - off.y * dirY) * times;
		p.y += (off.x * dirY + off.y * dirX) * times;
	};

	Coord3D squad = *at;
	shift(squad, m_interOffset, 1.0f);

	// Retail 0x007AF3C0 squad formation & cell claim:
	if (RA3StrafeAreaUpdate::ra3SquadOn())
	{
		Coord3D start = squad;
		start.x -= dirX * m_distance;
		start.y -= dirY * m_distance;

		const Bool ra3World = RA3StrafeAreaUpdate::ra3SquadWorldOn();
		if (ra3World)
		{
			squad = *at;
			squad.x += m_interOffset.x;
			squad.y += m_interOffset.y;
			start = squad;
			start.x -= dirX * m_distance;
			start.y -= dirY * m_distance;
		}
		if (RA3StrafeAreaUpdate::s_ra3SecondaryMade && primary != nullptr && secondary != nullptr)
		{
			start = *primary;
			if (ra3World)
			{
				start.x += m_interOffset.x;
				start.y += m_interOffset.y;
			}
			else
			{
				shift(start, m_interOffset, 1.0f);
			}
		}

		const Real ra3StartZ = TheTerrainLogic->getGroundHeight(start.x, start.y) + m_height;
		std::vector<Coord3D> points;
		Object *lead = nullptr;
		for (Int k = 0; k < m_count; ++k)
		{
			const Int r = (k + 1) / 2;
			const Real s = (k & 1) != 0 ? 1.0f : -1.0f;
			const Real ox = m_intraOffset.x * (Real)r;
			const Real oy = m_intraOffset.y * s * (Real)r;
			Coord3D p2 = squad;
			p2.x += ox;
			p2.y += oy;
			const Real t = DETMATH_atan2f(p2.y - (start.y - oy), p2.x - (start.x - ox));
			const Real ct = DETMATH_cosf(t), st = DETMATH_sinf(t);
			Coord3D from = start;
			from.x -= ox * ct - oy * st;
			from.y -= ox * st + oy * ct;
			from.z = ra3World ? ra3StartZ : (TheTerrainLogic->getGroundHeight(from.x, from.y) + m_height);

			Coord3D aim = p2;
			aim.x = 20.0f * floorf(p2.x / 20.0f + 0.5f) + 1.0f;
			aim.y = 20.0f * floorf(p2.y / 20.0f + 0.5f) + 1.0f;
			for (Bool moved = TRUE; moved;)
			{
				moved = FALSE;
				for (const Coord3D &q : points)
				{
					if (fabsf(aim.x - q.x) <= 20.0f && fabsf(aim.y - q.y) <= 20.0f)
					{
						aim.x += 20.0f;
						moved = TRUE;
						break;
					}
				}
			}
			points.push_back(aim);

			Object *obj = TheThingFactory->newObject(tt, team);
			if (!obj)
				continue;
			// (7AF3C0, E1: 6FB9B0 is not called here as it is for CreateObject's, 7C0650; it does not know who made it) GGC_RA3_STRAFE_MAKER_OLD=1: it does
			if (Sage::isUprisingData() || !RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_STRAFE_MAKER_OLD")))
				obj->setProducer(primaryObj);
			obj->setPosition(&from);

			if (RA3StrafeAreaUpdate::ra3SquadClaimOn() && TheAI != nullptr && TheAI->pathfinder() != nullptr)
			{
				Coord3D ra3Pick = p2;
				if (RA3Pathfinder::get()->ra3AirGoalSpread(obj, &ra3Pick))
				{
					aim.x = ra3Pick.x;
					aim.y = ra3Pick.y;
					points.back() = aim;
				}
			}
			if (RA3StrafeAreaUpdate *strafe = RA3StrafeAreaUpdate::of(obj))
			{
				strafe->strafe(*at, aim, aim.x - from.x, aim.y - from.y, m_height, k);
				strafe->ra3SquadStart();
			}
			if (!lead)
				lead = obj;
		}
		return lead;
	}

	Object *first = nullptr;
	for (Int i = 0; i < m_count; ++i)
	{
		Coord3D aim = squad;
		shift(aim, m_intraOffset, (Real)i);
		Coord3D from = aim;
		from.x -= dirX * m_distance;
		from.y -= dirY * m_distance;
		from.z = TheTerrainLogic->getGroundHeight(from.x, from.y) + m_height;
		Object *obj = TheThingFactory->newObject(tt, team);
		if (!obj)
			continue;
		obj->setProducer(primaryObj);
		obj->setPosition(&from);
		if (RA3StrafeAreaUpdate *strafe = RA3StrafeAreaUpdate::of(obj))
			strafe->strafe(*at, aim, dirX, dirY, m_height, i);
		if (!first)
			first = obj;
	}
	return first;
}

//-------------------------------------------------------------------------------------------------
void RA3StrafeAreaOCNugget::parse(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	static const FieldParse kFieldParse[] =
	{
		{ "ObjectName",             INI::parseAsciiString, nullptr, offsetof(RA3StrafeAreaOCNugget, m_objectName) },
		{ "Count",                  INI::parseInt,         nullptr, offsetof(RA3StrafeAreaOCNugget, m_count) },
		{ "Height",                 INI::parseReal,        nullptr, offsetof(RA3StrafeAreaOCNugget, m_height) },
		{ "DistanceFromTarget",     INI::parseReal,        nullptr, offsetof(RA3StrafeAreaOCNugget, m_distance) },
		{ "InterOffset",            INI::parseCoord3D,     nullptr, offsetof(RA3StrafeAreaOCNugget, m_interOffset) },
		{ "IntraOffset",            INI::parseCoord3D,     nullptr, offsetof(RA3StrafeAreaOCNugget, m_intraOffset) },
		{ "MaintainOffsetToTarget", INI::parseBool,        nullptr, offsetof(RA3StrafeAreaOCNugget, m_maintainOffset) },
		{ nullptr, nullptr, nullptr, 0 }
	};

	RA3StrafeAreaOCNugget *nugget = new RA3StrafeAreaOCNugget();
	ini->initFromINI(nugget, kFieldParse);
	static_cast<RA3ObjectCreationList *>(instance)->addNugget(nugget);
}

//-------------------------------------------------------------------------------------------------
void RA3StrafeAreaOCNugget::bindFromSageBinary(const Sage::BinaryOCLStrafeNugget &sn)
{
	m_objectName.set(sn.objectName.c_str());
	m_count = sn.count;
	m_height = SageBinaryBinder::iniQuantizeNum(sn.height);
	m_distance = SageBinaryBinder::iniQuantizeNum(sn.distanceFromTarget);
	if (sn.hasInterOffset)
	{
		m_interOffset.x = SageBinaryBinder::iniQuantizeNum(sn.interX);
		m_interOffset.y = SageBinaryBinder::iniQuantizeNum(sn.interY);
		m_interOffset.z = SageBinaryBinder::iniQuantizeNum(sn.interZ);
	}
	if (sn.hasIntraOffset)
	{
		m_intraOffset.x = SageBinaryBinder::iniQuantizeNum(sn.intraX);
		m_intraOffset.y = SageBinaryBinder::iniQuantizeNum(sn.intraY);
		m_intraOffset.z = SageBinaryBinder::iniQuantizeNum(sn.intraZ);
	}
	m_maintainOffset = sn.maintainOffsetToTarget ? TRUE : FALSE;
}
