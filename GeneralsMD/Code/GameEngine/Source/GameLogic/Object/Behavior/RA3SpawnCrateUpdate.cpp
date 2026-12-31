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

#include "PreRTS.h"

#include "GameLogic/Module/RA3SpawnCrateUpdate.h"
#include "Common/Energy.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3LiftObjectUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/ToppleUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameNetwork/GameInfo.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include <algorithm>
#include <cmath>
#include "WWMath/DetMath.h"

namespace
{
void parseWeaponFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}
} // namespace

// =================================================================================================
// 9. RA3SpawnCrateUpdate (SpawnCrateUpdate, RAU 0x00784600 / 0x007849C0)
// =================================================================================================
void RA3SpawnCrateUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "MaxCrates", INI::parseInt, nullptr, offsetof(RA3SpawnCrateUpdateModuleData, m_maxCrates) },
		{ "CreateFrequency", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SpawnCrateUpdateModuleData, m_createFrequency) },
		{ "CrateLifetime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SpawnCrateUpdateModuleData, m_crateLifetime) },
		{ "MapExclusionMargin", INI::parseReal, nullptr, offsetof(RA3SpawnCrateUpdateModuleData, m_mapExclusionMargin) },
		{ "BlockingUnitRange", INI::parseReal, nullptr, offsetof(RA3SpawnCrateUpdateModuleData, m_blockingUnitRange) },
		{ "BlockingStartPositionRange", INI::parseReal, nullptr, offsetof(RA3SpawnCrateUpdateModuleData, m_blockingStartRange) },
		{ "DeleteExpiredCrates", INI::parseBool, nullptr, offsetof(RA3SpawnCrateUpdateModuleData, m_deleteExpiredCrates) },
		{ "CrateList", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SpawnCrateUpdateModuleData, m_crateList) },
		{ "BlockingFilter", parseWeaponFilter, nullptr, offsetof(RA3SpawnCrateUpdateModuleData, m_blockingFilter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3SpawnCrateUpdate::RA3SpawnCrateUpdate(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	const UnsignedInt freq = std::max<UnsignedInt>(1, getRA3SpawnCrateUpdateModuleData()->m_createFrequency);
	// (7734D0, E1) in a match without random crates it does nothing, ever. CSE_RA3_CRATE_PLACE_OLD=1: not asked
	const Bool wanted = TheGameInfo != nullptr && TheGameInfo->hasRandomCrates();
	if (!wanted && !Sage::tiberiumGame() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_CRATE_PLACE_OLD")))
		setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
	else
		setWakeFrame(getObject(), UPDATE_SLEEP(freq));
}

RA3SpawnCrateUpdate::~RA3SpawnCrateUpdate() {}

/// (6F5E30, 758310, E1) the dying are in nobody's way, and a crate counts till it is gone. CSE_RA3_CRATE_LIVING_OLD=1: they are, and it does till it dies
static Bool livingBlock()
{
	return RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_CRATE_LIVING_OLD"));
}

/** (773890, 690AD0, 6F5DB0, 6F5E30, 7734D0; E1) whether a crate may fall there: the ground's cell is open ground; it is not nearer than
	* BlockingStartPositionRange to one of the six players' starts, measured from height 0; and none of BlockingUnits reaches into BlockingUnitRange.
	* With no BlockingUnits nobody is in the way */
static Bool mayFallAt( const RA3SpawnCrateUpdateModuleData *d, const Object *spawner, const Coord3D &where )
{
	const RA3Pathfinder *grid = RA3Pathfinder::get();
	if (grid == nullptr || !grid->ra3OpenGroundAt( where ))
		return FALSE;
	const Coord3D at = { where.x, where.y, 0.0f };
	const Int STARTS = 6;
	for (Int player = 1; player <= STARTS; ++player)
	{
		AsciiString name;
		name.format( "Player_%d_Start", player );
		const Waypoint *start = TheTerrainLogic->getWaypointByName( name );
		if (start == nullptr)
			continue;
		Coord3D away = *start->getLocation();
		away.sub( at );
		if (away.lengthSqr() < d->m_blockingStartRange * d->m_blockingStartRange)
			return FALSE;
	}
	if (!d->m_blockingFilter.isSet() || d->m_blockingUnitRange <= 0.0f)
		return TRUE;
	SimpleObjectIterator *found = ThePartitionManager->iterateObjectsInRange( &at, d->m_blockingUnitRange, FROM_BOUNDINGSPHERE_2D );
	MemoryPoolObjectHolder hold( found );
	for (Object *one = found->first(); one != nullptr; one = found->next())
		if (!(livingBlock() && one->isEffectivelyDead()) && d->m_blockingFilter.matches( one, spawner ))
			return FALSE;
	return TRUE;
}

UpdateSleepTime RA3SpawnCrateUpdate::update()
{
	const RA3SpawnCrateUpdateModuleData *d = getRA3SpawnCrateUpdateModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt freq = std::max<UnsignedInt>(1, d->m_createFrequency);
	const char *crateOld = CSE_LOGIC_ENV("CSE_RA3_CRATE_PARITY_OLD");
	const Bool ra3Crate = TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(crateOld != nullptr && crateOld[0] == '1');

	for (size_t i = 0; i < m_crates.size();)
	{
		Object *c = TheGameLogic->findObjectByID(m_crates[i].id);
		if (!c || (!livingBlock() && c->isEffectivelyDead()))
		{
			m_crates.erase(m_crates.begin() + i);
			continue;
		}
		const Bool expired = ra3Crate ? (now > m_crates[i].expireFrame) : (now >= m_crates[i].expireFrame);
		if (d->m_deleteExpiredCrates && m_crates[i].expireFrame != 0 && expired)
		{
			TheGameLogic->destroyObject(c);
			m_crates.erase(m_crates.begin() + i);
			continue;
		}
		++i;
	}

	if (!d->m_crateList.empty() && (Int)m_crates.size() < d->m_maxCrates && TheTerrainLogic)
	{
		Region3D extent;
		TheTerrainLogic->getExtent(&extent);
		const Real minX = extent.lo.x + d->m_mapExclusionMargin;
		const Real maxX = extent.hi.x - d->m_mapExclusionMargin;
		const Real minY = extent.lo.y + d->m_mapExclusionMargin;
		const Real maxY = extent.hi.y - d->m_mapExclusionMargin;
		if (maxX > minX && maxY > minY)
		{
			if (ra3Crate)
			{
				// CustomSageEngine (Phase 1B-3: 773890 / 7736F0, E1 + E2) draw (x, y) first, validate passable ground cell + start pos + units;
				// blocked -> retry next frame (return 1) without consuming CrateList draw
				Coord3D pos;
				pos.x = GameLogicRandomValueReal(minX, maxX);
				pos.y = GameLogicRandomValueReal(minY, maxY);
				pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
				Bool blocked = FALSE;
				// CSE_RA3_CRATE_PLACE_OLD=1: the tests below
				const Bool asked = !Sage::tiberiumGame() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_CRATE_PLACE_OLD"));
				if (asked)
					blocked = !mayFallAt(d, getObject(), pos);
				else if (TheAI && TheAI->pathfinder())
				{
					Coord3D cellCtr;
					if (!RA3Pathfinder::get()->ra3NearestStand20(LOCOMOTORSURFACE_GROUND, 1u, pos, 0.0f, cellCtr))
						blocked = TRUE;
				}
				else if (TheTerrainLogic->isCliffCell(pos.x, pos.y) || TheTerrainLogic->isUnderwater(pos.x, pos.y))
				{
					blocked = TRUE;
				}
				if (!asked && !blocked && d->m_blockingStartRange > 0.0f)
				{
					const Real minSq = d->m_blockingStartRange * d->m_blockingStartRange;
					for (Int sp = 1; sp <= 16; ++sp)
					{
						AsciiString wpName;
						wpName.format("Player_%d_Start", sp);
						if (const Waypoint *wp = TheTerrainLogic->getWaypointByName(wpName))
						{
							const Coord3D *wpos = wp->getLocation();
							const Real dx = wpos->x - pos.x, dy = wpos->y - pos.y, dz = wpos->z - pos.z;
							if (dx * dx + dy * dy + dz * dz < minSq)
							{
								blocked = TRUE;
								break;
							}
						}
					}
				}
				if (!asked && !blocked && d->m_blockingUnitRange > 0.0f)
				{
					PartitionFilterAlive filterAlive;
					PartitionFilter *filters[] = { &filterAlive, nullptr };
					ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&pos, d->m_blockingUnitRange, FROM_CENTER_2D, filters);
					MemoryPoolObjectHolder hold(iter);
					for (Object *u = iter->first(); u; u = iter->next())
					{
						if (!d->m_blockingFilter.isSet() || d->m_blockingFilter.matches(u, getObject()))
						{
							blocked = TRUE;
							break;
						}
					}
				}
				if (blocked)
					return UPDATE_SLEEP(1);
				const Int idx = GameLogicRandomValue(0, (Int)d->m_crateList.size() - 1);
				if (const ThingTemplate *tmpl = TheThingFactory->findTemplate(d->m_crateList[idx]))
				{
					if (Object *cr = TheThingFactory->newObject(tmpl, getObject()->getTeam()))
					{
						cr->setPosition(&pos);
						cr->setOrientation(GameLogicRandomValueReal(0.0f, 2.0f * PI));
						SpawnedCrate sc;
						sc.id = cr->getID();
						sc.expireFrame = d->m_crateLifetime > 0 ? (now + d->m_crateLifetime) : 0;
						m_crates.push_back(sc);
					}
				}
				return UPDATE_SLEEP(freq);
			}
			const Int idx = GameLogicRandomValue(0, (Int)d->m_crateList.size() - 1);
			if (const ThingTemplate *tmpl = TheThingFactory->findTemplate(d->m_crateList[idx]))
			{
				Coord3D pos;
				pos.x = GameLogicRandomValueReal(minX, maxX);
				pos.y = GameLogicRandomValueReal(minY, maxY);
				pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
				Bool blocked = FALSE;
				if (d->m_blockingUnitRange > 0.0f)
				{
					PartitionFilterAlive filterAlive;
					PartitionFilter *filters[] = { &filterAlive, nullptr };
					ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&pos, d->m_blockingUnitRange, FROM_CENTER_2D, filters);
					MemoryPoolObjectHolder hold(iter);
					for (Object *u = iter->first(); u; u = iter->next())
					{
						if (!d->m_blockingFilter.isSet() || d->m_blockingFilter.matches(u, getObject()))
						{
							blocked = TRUE;
							break;
						}
					}
				}
				if (!blocked)
				{
					if (Object *cr = TheThingFactory->newObject(tmpl, getObject()->getTeam()))
					{
						cr->setPosition(&pos);
						SpawnedCrate sc;
						sc.id = cr->getID();
						sc.expireFrame = d->m_crateLifetime > 0 ? (now + d->m_crateLifetime) : 0;
						m_crates.push_back(sc);
					}
				}
			}
		}
	}
	return UPDATE_SLEEP(freq);
}

void RA3SpawnCrateUpdate::crc(Xfer *xfer) { UpdateModule::crc(xfer); }
void RA3SpawnCrateUpdate::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	UpdateModule::xfer(xfer);
	UnsignedShort count = (UnsignedShort)m_crates.size();
	xfer->xferUnsignedShort(&count);
	if (xfer->getXferMode() == XFER_LOAD)
		m_crates.resize(count);
	for (UnsignedShort i = 0; i < count; ++i)
	{
		xfer->xferObjectID(&m_crates[i].id);
		xfer->xferUnsignedInt(&m_crates[i].expireFrame);
	}
}
void RA3SpawnCrateUpdate::loadPostProcess() { UpdateModule::loadPostProcess(); }

