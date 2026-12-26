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
// RA3ParabolicCurveNugget.cpp -- Standalone 1:1 ParabolicCurveNugget for
// Red Alert 3 & Uprising ObjectCreationList (AssetTypeObjectCreationList.xsd,
// TypeId=0xAEF4E262, exec=0x0073D8E0).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingFactory.h"
#include "GameLogic/Module/RA3OCLSpecialPower.h"
#include "GameLogic/Module/RA3ParabolicCurveUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"
#include "GameLogic/RA3OCL/RA3ParabolicCurveNugget.h"

#include <cmath>
#include "WWMath/DetMath.h"

//-------------------------------------------------------------------------------------------------
RA3ParabolicCurveNugget::RA3ParabolicCurveNugget()
{
	m_offset.zero();
}

//-------------------------------------------------------------------------------------------------
Object *RA3ParabolicCurveNugget::create(const Object *primaryObj, const Coord3D *primary, const Coord3D *secondary, Real angle, UnsignedInt /*lifetimeFrames*/) const
{
	// (746C60) primary: what it flies over; secondary: where it comes from, else where its maker is
	const Bool ownWay = RA3OCLSpecialPower::ownSteps();
	const Coord3D *at = secondary && !ownWay ? secondary : primary;
	if (!at)
		return nullptr;
	const ThingTemplate *tt = TheThingFactory ? TheThingFactory->findTemplate(m_objectName) : nullptr;
	if (!tt)
		return nullptr;
	Team *team = primaryObj && primaryObj->getControllingPlayer()
		? primaryObj->getControllingPlayer()->getDefaultTeam()
		: ThePlayerList->getNeutralPlayer()->getDefaultTeam();
	// (746C60, E2) its maker's own team; the player's default one only for a team without a table of relations (+504), and every team has one (84E750).
	// GGC_RA3_CURVE_TEAM_OLD=1: always the default one
	Team *makers = primaryObj ? const_cast<Object *>(primaryObj)->getTeam() : nullptr;
	if (makers && !Sage::tiberiumGame() && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_CURVE_TEAM_OLD")))
		team = makers;

	// Retail 0x00746C60 -> 0x0073D8E0 curve setup:
	if (m_ra3InitialDelay >= 0.0f && RA3ParabolicCurveUpdate::ra3CurveOn())
	{
		Object *made = TheThingFactory->newObject(tt, team);
		if (!made)
			return nullptr;
		made->setProducer(primaryObj);
		Coord3D park;
		park.x = -200.0f;
		park.y = -200.0f;
		park.z = 0.0f;
		made->setPosition(&park);
		if (RA3ParabolicCurveUpdate *curve = RA3ParabolicCurveUpdate::of(made))
		{
			RA3ParabolicCurveUpdate::RA3Curve c;
			c.target = *at;
			c.source = *at;
			if (ownWay && secondary)
				c.source = *secondary;
			else if (angle != INVALID_ANGLE && !ownWay)
			{
				c.source.x -= DETMATH_cosf(angle) * 1000.0f;
				c.source.y -= DETMATH_sinf(angle) * 1000.0f;
			}
			else if (primaryObj)
			{
				c.source = *primaryObj->getPosition();
			}
			c.offset = m_offset;
			c.targetID = m_trackTarget ? RA3ParabolicCurveUpdate::powerTarget() : INVALID_ID;
			c.initialDelay = m_ra3InitialDelay;
			c.approachTime = m_ra3ApproachTime;
			c.startDistance = m_startDistance;
			c.endDistance = m_endDistance;
			c.cruiseHeight = m_cruiseHeight;
			c.attackHeight = m_attackHeight;
			c.approachRoll = m_ra3ApproachRoll;
			c.leaveRoll = m_ra3LeaveRoll;
			curve->ra3Launch(c);
		}
		return made;
	}

	RA3ParabolicCurveUpdate::Flight f;
	if (angle != INVALID_ANGLE)
	{
		f.dirX = DETMATH_cosf(angle);
		f.dirY = DETMATH_sinf(angle);
	}
	else if (primaryObj)
	{
		const Real dx = at->x - primaryObj->getPosition()->x;
		const Real dy = at->y - primaryObj->getPosition()->y;
		if (dx * dx + dy * dy > 1.0f)
		{
			f.dirX = dx;
			f.dirY = dy;
		}
	}
	const Real len = sqrtf(f.dirX * f.dirX + f.dirY * f.dirY);
	f.dirX /= len;
	f.dirY /= len;
	f.offset = m_offset;
	f.target = *at;
	f.target.x += m_offset.x * f.dirX - m_offset.y * f.dirY;
	f.target.y += m_offset.x * f.dirY + m_offset.y * f.dirX;
	f.targetID = m_trackTarget ? RA3ParabolicCurveUpdate::powerTarget() : INVALID_ID;
	f.delay = m_initialDelay;
	f.approach = m_approachTime;
	f.startDistance = m_startDistance;
	f.endDistance = m_endDistance;
	f.cruiseHeight = m_cruiseHeight;
	f.attackHeight = m_attackHeight;

	Object *obj = TheThingFactory->newObject(tt, team);
	if (!obj)
		return nullptr;
	obj->setProducer(primaryObj);
	if (RA3ParabolicCurveUpdate *curve = RA3ParabolicCurveUpdate::of(obj))
		curve->launch(f);
	else
		obj->setPosition(&f.target);
	return obj;
}

//-------------------------------------------------------------------------------------------------
void RA3ParabolicCurveNugget::parse(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	static const FieldParse kFieldParse[] =
	{
		{ "ObjectName",             INI::parseAsciiString,         nullptr, offsetof(RA3ParabolicCurveNugget, m_objectName) },
		{ "InitialDelay",           INI::parseDurationUnsignedInt, nullptr, offsetof(RA3ParabolicCurveNugget, m_initialDelay) },
		{ "ApproachTime",           INI::parseDurationUnsignedInt, nullptr, offsetof(RA3ParabolicCurveNugget, m_approachTime) },
		{ "StartDistance",          INI::parseReal,                nullptr, offsetof(RA3ParabolicCurveNugget, m_startDistance) },
		{ "EndDistance",            INI::parseReal,                nullptr, offsetof(RA3ParabolicCurveNugget, m_endDistance) },
		{ "CruiseHeight",           INI::parseReal,                nullptr, offsetof(RA3ParabolicCurveNugget, m_cruiseHeight) },
		{ "AttackHeight",           INI::parseReal,                nullptr, offsetof(RA3ParabolicCurveNugget, m_attackHeight) },
		{ "Offset",                 INI::parseCoord3D,             nullptr, offsetof(RA3ParabolicCurveNugget, m_offset) },
		{ "TrackTarget",            INI::parseBool,                nullptr, offsetof(RA3ParabolicCurveNugget, m_trackTarget) },
		{ "RA3InitialDelaySeconds", INI::parseReal,                nullptr, offsetof(RA3ParabolicCurveNugget, m_ra3InitialDelay) },
		{ "RA3ApproachSeconds",     INI::parseReal,                nullptr, offsetof(RA3ParabolicCurveNugget, m_ra3ApproachTime) },
		{ "RA3ApproachRoll",        INI::parseReal,                nullptr, offsetof(RA3ParabolicCurveNugget, m_ra3ApproachRoll) },
		{ "RA3LeaveRoll",           INI::parseReal,                nullptr, offsetof(RA3ParabolicCurveNugget, m_ra3LeaveRoll) },
		{ nullptr, nullptr, nullptr, 0 }
	};

	RA3ParabolicCurveNugget *nugget = new RA3ParabolicCurveNugget();
	ini->initFromINI(nugget, kFieldParse);
	static_cast<RA3ObjectCreationList *>(instance)->addNugget(nugget);
}

//-------------------------------------------------------------------------------------------------
void RA3ParabolicCurveNugget::bindFromSageBinary(const Sage::BinaryOCLParabolicNugget &pn)
{
	m_objectName.set(pn.objectName.c_str());
	m_initialDelay = SageBinaryBinder::msToFramesDuration(pn.initialDelayMs);
	m_approachTime = SageBinaryBinder::msToFramesDuration(pn.approachTimeMs);
	m_ra3InitialDelay = pn.ra3InitialDelaySeconds;
	m_ra3ApproachTime = pn.ra3ApproachSeconds;
	m_ra3ApproachRoll = pn.ra3ApproachRoll;
	m_ra3LeaveRoll = pn.ra3LeaveRoll;
	m_startDistance = SageBinaryBinder::iniQuantizeNum(pn.startDistance);
	m_endDistance = SageBinaryBinder::iniQuantizeNum(pn.endDistance);
	m_cruiseHeight = SageBinaryBinder::iniQuantizeNum(pn.cruiseHeight);
	m_attackHeight = SageBinaryBinder::iniQuantizeNum(pn.attackHeight);
	if (pn.hasOffset)
	{
		m_offset.x = SageBinaryBinder::iniQuantizeNum(pn.offsetX);
		m_offset.y = SageBinaryBinder::iniQuantizeNum(pn.offsetY);
		m_offset.z = SageBinaryBinder::iniQuantizeNum(pn.offsetZ);
	}
	m_trackTarget = pn.trackTarget ? TRUE : FALSE;
}
