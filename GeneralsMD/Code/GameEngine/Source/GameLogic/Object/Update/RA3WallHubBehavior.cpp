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
// RA3WallHubBehavior.cpp -- Red Alert 3 1.12 WallHubBehavior (0x7DFB80 create,
// 0x764CC0 update; CC3 1.9 0x66E0C6 create, 0x5BFC07 update, 0x5D9EDC xfer).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include <algorithm>
#include <cmath>

#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/SageGame.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3WallHubBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "WWMath/DetMath.h"

//-------------------------------------------------------------------------------------------------
void RA3WallHubBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "HubCapTemplateId", INI::parseAsciiString, nullptr, offsetof(RA3WallHubBehaviorModuleData, m_hubCapTemplateId) },
		{ "DefaultSegmentTemplateId", INI::parseAsciiString, nullptr, offsetof(RA3WallHubBehaviorModuleData, m_defaultSegmentTemplateId) },
		{ "CliffCapTemplateId", INI::parseAsciiString, nullptr, offsetof(RA3WallHubBehaviorModuleData, m_cliffCapTemplateId) },
		{ "ShoreCapTemplateId", INI::parseAsciiString, nullptr, offsetof(RA3WallHubBehaviorModuleData, m_shoreCapTemplateId) },
		{ "BorderCapTemplateId", INI::parseAsciiString, nullptr, offsetof(RA3WallHubBehaviorModuleData, m_borderCapTemplateId) },
		{ "ElevatedSegmentTemplateId", INI::parseAsciiString, nullptr, offsetof(RA3WallHubBehaviorModuleData, m_elevatedSegmentTemplateId) },
		{ "BuilderRadius", INI::parseReal, nullptr, offsetof(RA3WallHubBehaviorModuleData, m_builderRadius) },
		{ "MaxBuildoutDistance", INI::parseReal, nullptr, offsetof(RA3WallHubBehaviorModuleData, m_maxBuildoutDistance) },
		{ "Options", INI::parseUnsignedInt, nullptr, offsetof(RA3WallHubBehaviorModuleData, m_options) },
		{ "StaggeredBuildFactor", INI::parseInt, nullptr, offsetof(RA3WallHubBehaviorModuleData, m_staggeredBuildFactor) },
		{ "SegmentPattern", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3WallHubBehaviorModuleData, m_segmentPattern) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3WallHubBehavior::RA3WallHubBehavior(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	m_targetPos.zero();
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3WallHubBehavior::~RA3WallHubBehavior()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3WallHubBehavior::wallHubOn()
{
	if (Sage::tiberiumGame())
	{
		const char *old = CSE_LOGIC_ENV("CSE_CC3_WALL_HUB_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	if (Sage::isRedAlert3Family())
	{
		const char *old = CSE_LOGIC_ENV("CSE_RA3_WALL_HUB_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
RA3WallHubBehavior *RA3WallHubBehavior::of(const Object *obj)
{
	if (obj == nullptr || !wallHubOn())
		return nullptr;
	static const NameKeyType ra3Key = NAMEKEY("RA3WallHubBehavior");
	static const NameKeyType cc3Key = NAMEKEY("CC3WallHubBehavior");
	for (BehaviorModule **m = obj->getBehaviorModules(); m != nullptr && *m != nullptr; ++m)
	{
		const NameKeyType k = (*m)->getModuleNameKey();
		if (k == ra3Key || k == cc3Key)
			return static_cast<RA3WallHubBehavior *>(*m);
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3WallHubBehaviorModuleData *RA3WallHubBehavior::dataOf(const ThingTemplate *tmpl)
{
	if (tmpl == nullptr || !wallHubOn())
		return nullptr;
	const ModuleInfo &mi = tmpl->getBehaviorModuleInfo();
	for (UnsignedInt i = 0; i < mi.getCount(); ++i)
	{
		const AsciiString &name = mi.getNthName(i);
		if (name == "RA3WallHubBehavior" || name == "CC3WallHubBehavior")
			return static_cast<const RA3WallHubBehaviorModuleData *>(mi.getNthData(i));
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/// 0x66E0C6 (CC3 E2): resolve BuilderRadius (fallback to object geometry major radius when unset / 9.876f).
void RA3WallHubBehavior::onObjectCreated()
{
	const RA3WallHubBehaviorModuleData *d = getRA3WallHubBehaviorModuleData();
	if (d->m_builderRadius > 0.0f && fabsf(d->m_builderRadius - 9.8760004f) > 0.001f)
		m_resolvedBuilderRadius = d->m_builderRadius;
	else if (const Object *obj = getObject())
		m_resolvedBuilderRadius = obj->getGeometryInfo().getMajorRadius();
}

//-------------------------------------------------------------------------------------------------
Real RA3WallHubBehavior::getBuilderRadius() const
{
	if (m_resolvedBuilderRadius > 0.0f)
		return m_resolvedBuilderRadius;
	const RA3WallHubBehaviorModuleData *d = getRA3WallHubBehaviorModuleData();
	if (d->m_builderRadius > 0.0f && fabsf(d->m_builderRadius - 9.8760004f) > 0.001f)
		return d->m_builderRadius;
	return getObject() ? getObject()->getGeometryInfo().getMajorRadius() : 0.0f;
}

//-------------------------------------------------------------------------------------------------
/// 0x5C1014 (CC3 E2) / 0x6E6450 (RA3 E2): returns TRUE when MaxBuildoutDistance is explicitly bounded.
Bool RA3WallHubBehavior::getMaxBuildoutDistance(Real *outDist) const
{
	const Real maxDist = getRA3WallHubBehaviorModuleData()->m_maxBuildoutDistance;
	if (maxDist > 0.0f && fabsf(maxDist - 54321.0f) > 0.5f)
	{
		if (outDist != nullptr)
			*outDist = maxDist;
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// 0x5D1467 / 0x5D14AD (CC3 E2): cyclic SegmentPattern lookup with DefaultSegmentTemplateId fallback.
AsciiString RA3WallHubBehavior::getSegmentTemplateName(UnsignedInt index) const
{
	const RA3WallHubBehaviorModuleData *d = getRA3WallHubBehaviorModuleData();
	if (!d->m_segmentPattern.empty())
		return d->m_segmentPattern[index % (UnsignedInt)d->m_segmentPattern.size()];
	return d->m_defaultSegmentTemplateId;
}

//-------------------------------------------------------------------------------------------------
Bool RA3WallHubBehavior::beginWallBuild(const Coord3D &endPos, ObjectID targetHubID)
{
	if (!wallHubOn())
		return FALSE;
	Object *me = getObject();
	if (me == nullptr || me->isEffectivelyDead())
		return FALSE;

	Coord3D target = endPos;
	if (targetHubID != INVALID_ID)
	{
		if (const Object *hub = TheGameLogic->findObjectByID(targetHubID))
			target = *hub->getPosition();
	}

	const Coord3D &start = *me->getPosition();
	Real dx = target.x - start.x;
	Real dy = target.y - start.y;
	Real dist = sqrtf(dx * dx + dy * dy);
	const Real hubRadius = std::max(1.0f, getBuilderRadius());
	if (dist <= hubRadius * 1.5f)
		return FALSE;

	Real maxDist = 0.0f;
	if (getMaxBuildoutDistance(&maxDist) && dist > maxDist)
	{
		const Real scale = maxDist / dist;
		dx *= scale;
		dy *= scale;
		dist = maxDist;
		target.x = start.x + dx;
		target.y = start.y + dy;
		target.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(target.x, target.y) : start.z;
		targetHubID = INVALID_ID;
	}

	const Real stepDist = std::max(4.0f, hubRadius * 2.0f);
	const UnsignedInt steps = (UnsignedInt)std::max(1, (Int)floorf((dist - hubRadius) / stepDist));

	m_segmentIDs.clear();
	m_endCapHubID = INVALID_ID;
	m_targetPos = target;
	m_targetHubID = targetHubID;
	m_nextStepIndex = 0;
	m_totalSteps = steps;
	m_building = TRUE;
	setWakeFrame(me, UPDATE_SLEEP_NONE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3WallHubBehavior::cancelWallBuild()
{
	m_building = FALSE;
	m_nextStepIndex = 0;
	m_totalSteps = 0;
	m_targetHubID = INVALID_ID;
	if (Object *me = getObject())
		setWakeFrame(me, UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
/// 0x5BFC07 (CC3 E2) / 0x764CC0 (RA3 E2)
UpdateSleepTime RA3WallHubBehavior::update()
{
	if (!wallHubOn() || !m_building)
		return UPDATE_SLEEP_FOREVER;

	Object *me = getObject();
	if (me == nullptr || me->isEffectivelyDead() || TheThingFactory == nullptr)
	{
		m_building = FALSE;
		return UPDATE_SLEEP_FOREVER;
	}

	const RA3WallHubBehaviorModuleData *d = getRA3WallHubBehaviorModuleData();
	const Coord3D &start = *me->getPosition();
	const Real dx = m_targetPos.x - start.x;
	const Real dy = m_targetPos.y - start.y;
	const Real dist = sqrtf(dx * dx + dy * dy);
	if (dist <= 0.01f || m_totalSteps == 0)
	{
		m_building = FALSE;
		return UPDATE_SLEEP_FOREVER;
	}

	const Real dirX = dx / dist;
	const Real dirY = dy / dist;
	const Real facing = DETMATH_atan2f(dirY, dirX);
	const Real hubRadius = std::max(1.0f, getBuilderRadius());
	const Real stepDist = std::max(4.0f, hubRadius * 2.0f);
	const Bool staggered = d->m_staggeredBuildFactor > 0;

	while (m_nextStepIndex < m_totalSteps)
	{
		const UnsignedInt idx = m_nextStepIndex++;
		const Bool isFinalFreeCap = (idx + 1 == m_totalSteps) && (m_targetHubID == INVALID_ID) && !d->m_hubCapTemplateId.isEmpty();
		const AsciiString tmplName = isFinalFreeCap ? d->m_hubCapTemplateId : getSegmentTemplateName(idx);
		const ThingTemplate *tmpl = tmplName.isEmpty() ? nullptr : TheThingFactory->findTemplate(tmplName);
		if (tmpl != nullptr)
		{
			const Real along = isFinalFreeCap ? dist : std::min(dist, hubRadius + ((Real)idx + 0.5f) * stepDist);
			Coord3D pos;
			pos.x = start.x + dirX * along;
			pos.y = start.y + dirY * along;
			pos.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(pos.x, pos.y) : start.z;
			if (Object *piece = TheThingFactory->newObject(tmpl, me->getTeam()))
			{
				piece->setPosition(&pos);
				piece->setOrientation(facing);
				piece->setProducer(me);
				if (Player *owner = piece->getControllingPlayer())
					owner->onStructureCreated(me, piece);
				if (isFinalFreeCap)
					m_endCapHubID = piece->getID();
				else
					m_segmentIDs.push_back(piece->getID());
			}
		}
		if (staggered && m_nextStepIndex < m_totalSteps)
			return UPDATE_SLEEP(std::max(1, d->m_staggeredBuildFactor));
	}

	m_building = FALSE;
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3WallHubBehavior::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3WallHubBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);

	xfer->xferReal(&m_resolvedBuilderRadius);
	xfer->xferBool(&m_building);
	xfer->xferCoord3D(&m_targetPos);
	xfer->xferObjectID(&m_targetHubID);
	xfer->xferObjectID(&m_endCapHubID);
	xfer->xferUnsignedInt(&m_nextStepIndex);
	xfer->xferUnsignedInt(&m_totalSteps);

	UnsignedShort segCount = (UnsignedShort)m_segmentIDs.size();
	xfer->xferUnsignedShort(&segCount);
	if (xfer->getXferMode() == XFER_LOAD)
		m_segmentIDs.assign(segCount, INVALID_ID);
	for (ObjectID &id : m_segmentIDs)
		xfer->xferObjectID(&id);
}

//-------------------------------------------------------------------------------------------------
void RA3WallHubBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
