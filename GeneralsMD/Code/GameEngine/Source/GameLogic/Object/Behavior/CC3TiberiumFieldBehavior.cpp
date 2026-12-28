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

// CC3TiberiumFieldBehavior.cpp -- Command & Conquer 3: a Tiberium field

#include "PreRTS.h"

#include "Common/LogicSwitch.h"
#include "Common/RandomValue.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CC3SupplyTruckAIUpdate.h"
#include "GameLogic/Module/CC3Tiberium.h"
#include "GameLogic/Module/CC3TiberiumCrystalBehavior.h"
#include "GameLogic/Module/CC3TiberiumFieldBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "WWMath/DetMath.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

static const Real CELL_JITTER = 0.15000001f;	// (6148F5, 5F87D3)

//-------------------------------------------------------------------------------------------------
void CC3TiberiumFieldBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Radius", INI::parseReal, nullptr, offsetof(CC3TiberiumFieldBehaviorModuleData, m_radius) },
		{ "FieldResolution", INI::parseInt, nullptr, offsetof(CC3TiberiumFieldBehaviorModuleData, m_fieldResolution) },
		{ "MaxFieldMoney", INI::parseInt, nullptr, offsetof(CC3TiberiumFieldBehaviorModuleData, m_maxFieldMoney) },
		{ "StartingFieldMoney", INI::parseInt, nullptr, offsetof(CC3TiberiumFieldBehaviorModuleData, m_startingFieldMoney) },
		{ "ThingToSpawn", INI::parseAsciiString, nullptr, offsetof(CC3TiberiumFieldBehaviorModuleData, m_thingToSpawn) },
		{ "SpawnOffset", INI::parseReal, nullptr, offsetof(CC3TiberiumFieldBehaviorModuleData, m_spawnOffset) },
		{ "ClusterScaleFactor", INI::parseReal, nullptr, offsetof(CC3TiberiumFieldBehaviorModuleData, m_clusterScaleFactor) },
		{ "ClusterPowerFactor", INI::parseReal, nullptr, offsetof(CC3TiberiumFieldBehaviorModuleData, m_clusterPowerFactor) },
		{ "CrystalGrowthRate", INI::parseInt, nullptr, offsetof(CC3TiberiumFieldBehaviorModuleData, m_crystalGrowthRate) },
		{ "LifetimeFieldMoney", INI::parseUnsignedInt, nullptr, offsetof(CC3TiberiumFieldBehaviorModuleData, m_lifetimeFieldMoney) },
		{ "KillWhenEmptyAndFinishedSpawning", INI::parseBool, nullptr, offsetof(CC3TiberiumFieldBehaviorModuleData, m_killWhenEmpty) },
		{ "AllowStartingFieldCrystalsToGrow", INI::parseBool, nullptr, offsetof(CC3TiberiumFieldBehaviorModuleData, m_allowStartingGrow) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
CC3TiberiumFieldBehavior::CC3TiberiumFieldBehavior( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_side(0), m_started(FALSE), m_spawnedMoney(0), m_nextFrame(0)
{
	const CC3TiberiumFieldBehaviorModuleData *d = getCC3TiberiumFieldBehaviorModuleData();
	m_maxMoney = d->m_maxFieldMoney;
	m_startingMoney = d->m_startingFieldMoney;
	m_lifetimeMoney = d->m_lifetimeFieldMoney;
	if (d->m_fieldResolution > 0)
		m_side = std::max(0, (Int)( d->m_radius * 2.0f / (Real)d->m_fieldResolution ));
	m_cells.resize((size_t)m_side * m_side);
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
CC3TiberiumFieldBehavior::~CC3TiberiumFieldBehavior()
{
}

//-------------------------------------------------------------------------------------------------
CC3TiberiumFieldBehavior *CC3TiberiumFieldBehavior::of( const Object *obj )
{
	static const NameKeyType key = NAMEKEY("CC3TiberiumFieldBehavior");
	return obj ? static_cast<CC3TiberiumFieldBehavior *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
void CC3TiberiumFieldBehavior::takeMoneyFrom( Object *field, const Object *source )
{
	const char *old = GGC_LOGIC_ENV("GGC_CC3_DEATH_FIELD_OLD");
	CC3TiberiumFieldBehavior *f = of(field);
	if (f == nullptr || source == nullptr || (old != nullptr && old[0] == '1'))
		return;
	Int money = 0;
	if (const CC3DistributedMoney *storage = CC3DistributedMoney::of(source))
		money = (Int)storage->getSpill();
	else if (const CC3SupplyTruckAIUpdate *truck = CC3SupplyTruckAIUpdate::of(source))
		money = truck->getCargoValue();
	else
		return;
	f->m_maxMoney = f->m_startingMoney = money;
	f->m_lifetimeMoney = (UnsignedInt)money;
}

//-------------------------------------------------------------------------------------------------
Object *CC3TiberiumFieldBehavior::crystalOf( const Cell &cell ) const
{
	Object *c = cell.crystal != INVALID_ID ? TheGameLogic->findObjectByID(cell.crystal) : nullptr;
	return c != nullptr && !c->isEffectivelyDead() ? c : nullptr;
}

//-------------------------------------------------------------------------------------------------
Coord3D CC3TiberiumFieldBehavior::middleOf( Int x, Int y ) const
{
	const CC3TiberiumFieldBehaviorModuleData *d = getCC3TiberiumFieldBehaviorModuleData();
	const Coord3D *pos = getObject()->getPosition();
	const Real half = (Real)( d->m_fieldResolution / 2 );
	Coord3D at;
	at.x = pos->x - d->m_radius + (Real)( x * d->m_fieldResolution ) + half;
	at.y = pos->y - d->m_radius + (Real)( y * d->m_fieldResolution ) + half;
	at.z = pos->z;
	return at;
}

//-------------------------------------------------------------------------------------------------
/** no building there, none of the map's planes against it (impassable, extra passability, Tiberium growth), on the map */
//-------------------------------------------------------------------------------------------------
Bool CC3TiberiumFieldBehavior::isGround( Real x, Real y ) const
{
	Coord3D at;
	at.set(x, y, 0.0f);
	if (TheAI && TheAI->pathfinder())
		if (const PathfindCell *cell = TheAI->pathfinder()->getCell(LAYER_GROUND, &at))
			if (const Object *there = TheGameLogic->findObjectByID(cell->getObstacleID()))
				if (there->isKindOf(KINDOF_STRUCTURE))
					return FALSE;
	if (TheTerrainLogic->isCliffCell(x, y) || TheTerrainLogic->isNoTiberiumCell(x, y))
		return FALSE;
	Region3D ext;
	TheTerrainLogic->getExtent(&ext);
	return x > ext.lo.x && x < ext.hi.x && y > ext.lo.y && y < ext.hi.y;
}

//-------------------------------------------------------------------------------------------------
/** (608599) the cells without a crystal: free if their middle is within the radius and it and their corners are on ground */
//-------------------------------------------------------------------------------------------------
void CC3TiberiumFieldBehavior::checkCells()
{
	const CC3TiberiumFieldBehaviorModuleData *d = getCC3TiberiumFieldBehaviorModuleData();
	const Coord3D *pos = getObject()->getPosition();
	const Real res = (Real)d->m_fieldResolution, half = (Real)( d->m_fieldResolution / 2 );
	for (Int x = 0; x < m_side; ++x)
		for (Int y = 0; y < m_side; ++y)
		{
			Cell &cell = m_cells[x + y * m_side];
			if (cell.state == CELL_NO_PLACE)
				continue;
			if (cell.state == CELL_CRYSTAL && crystalOf(cell) == nullptr)
				cell = Cell();	// (5F07C0: free again once its crystal is gone)
			if (cell.state == CELL_CRYSTAL)
				continue;
			const Coord3D at = middleOf(x, y);
			const Real dx = at.x - pos->x, dy = at.y - pos->y;
			const Real left = at.x - half, top = at.y + half;
			const Bool ground = sqrtf(dx * dx + dy * dy) < d->m_radius && isGround(at.x, at.y) && isGround(left, top) &&
				isGround(left + res, top) && isGround(left + res, top - res) && isGround(left, top - res);
			cell.state = ground ? CELL_FREE : CELL_BARRED;
			cell.crystal = INVALID_ID;
		}
}

//-------------------------------------------------------------------------------------------------
Bool CC3TiberiumFieldBehavior::nearestCell( const Coord3D &from, Int state, Int *x, Int *y ) const
{
	Real best = FLT_MAX;
	*x = *y = -1;
	for (Int cy = 0; cy < m_side; ++cy)
		for (Int cx = 0; cx < m_side; ++cx)
		{
			const Cell &cell = m_cells[cx + cy * m_side];
			if (cell.state != state)
				continue;
			if (state == CELL_CRYSTAL)
			{
				const CC3TiberiumCrystalBehavior *c = CC3TiberiumCrystalBehavior::of(crystalOf(cell));
				if (c == nullptr || c->isHeld())
					continue;
			}
			const Coord3D at = middleOf(cx, cy);
			const Real dx = from.x - at.x, dy = from.y - at.y;
			const Real dist = ( GameLogicRandomValueReal(-CELL_JITTER, CELL_JITTER) + 1.0f ) * ( dx * dx + dy * dy );
			if (dist < best)
			{
				best = dist;
				*x = cx;
				*y = cy;
			}
		}
	return *x >= 0;
}

//-------------------------------------------------------------------------------------------------
Bool CC3TiberiumFieldBehavior::placeIn( Int x, Int y, Coord3D *pos ) const
{
	const CC3TiberiumFieldBehaviorModuleData *d = getCC3TiberiumFieldBehaviorModuleData();
	*pos = middleOf(x, y);
	pos->x += GameLogicRandomValueReal(-d->m_spawnOffset, d->m_spawnOffset);
	pos->y += GameLogicRandomValueReal(-d->m_spawnOffset, d->m_spawnOffset);
	// each crystal in the eight cells around draws it, the less the farther: 1 / distance ^ ClusterPowerFactor
	static const Int AROUND[8][2] = { { -1, -1 }, { 0, -1 }, { 1, -1 }, { -1, 0 }, { 1, 0 }, { -1, 1 }, { 0, 1 }, { 1, 1 } };
	Real pullX = 0.0f, pullY = 0.0f, nearest = 0.0f;
	Bool any = FALSE;
	for (const auto &a : AROUND)
	{
		const Int nx = x + a[0], ny = y + a[1];
		if (nx < 0 || ny < 0 || nx >= m_side || ny >= m_side)
			continue;
		const Object *c = crystalOf(m_cells[nx + ny * m_side]);
		if (c == nullptr)
			continue;
		const Real dx = c->getPosition()->x - pos->x, dy = c->getPosition()->y - pos->y;
		const Real dist = sqrtf(dx * dx + dy * dy);
		nearest = any ? std::min(nearest, dist) : dist;
		any = TRUE;
		const Real part = 1.0f / DETMATH_powf(dist, d->m_clusterPowerFactor);
		pullX += part * dx;
		pullY += part * dy;
	}
	if (nearest != 0.0f)
	{
		pullX *= d->m_clusterScaleFactor;
		pullY *= d->m_clusterScaleFactor;
		const Real pull = sqrtf(pullX * pullX + pullY * pullY);
		if (pull > nearest)
		{
			pullX *= nearest / pull;
			pullY *= nearest / pull;
		}
		pos->x += pullX;
		pos->y += pullY;
	}
	return isGround(pos->x, pos->y);
}

//-------------------------------------------------------------------------------------------------
void CC3TiberiumFieldBehavior::spawn( Bool fullGrown )
{
	const ThingTemplate *tmpl = TheThingFactory->findTemplate(getCC3TiberiumFieldBehaviorModuleData()->m_thingToSpawn);
	Int x, y;
	if (tmpl == nullptr || !nearestCell(*getObject()->getPosition(), CELL_FREE, &x, &y))
		return;
	Cell &cell = m_cells[x + y * m_side];
	Coord3D pos;
	if (!placeIn(x, y, &pos))
	{
		cell.state = CELL_NO_PLACE;
		return;
	}
	const Real angle = GameLogicRandomValueReal(-PI, PI);
	Object *crystal = TheThingFactory->newObject(tmpl, getObject()->getTeam());
	if (crystal == nullptr)
		return;
	pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	crystal->setPosition(&pos);
	crystal->setOrientation(angle);
	crystal->setProducer(getObject());
	// (its look, one of five: handled by CC3RandomModelCondition unless GGC_CC3_RANDOM_MODEL_COND_OLD=1)
	const char *rmcOld = GGC_LOGIC_ENV("GGC_CC3_RANDOM_MODEL_COND_OLD");
	if (rmcOld != nullptr && rmcOld[0] == '1')
		crystal->setModelConditionState((ModelConditionFlagType)(MODELCONDITION_TIBERIUM_CRYSTAL_TYPE1 + crystal->getID() % 5));
	if (CC3TiberiumCrystalBehavior *c = CC3TiberiumCrystalBehavior::of(crystal))
	{
		m_spawnedMoney += c->getBoxes() * c->getValuePerBox();
		c->start(fullGrown);
	}
	cell.state = CELL_CRYSTAL;
	cell.crystal = crystal->getID();
}

//-------------------------------------------------------------------------------------------------
Bool CC3TiberiumFieldBehavior::hasFreeCell() const
{
	for (const Cell &cell : m_cells)
		if (cell.state == CELL_FREE)
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool CC3TiberiumFieldBehavior::hasCrystals() const
{
	return getCrystalCount() > 0;
}

//-------------------------------------------------------------------------------------------------
Int CC3TiberiumFieldBehavior::getCrystalCount() const
{
	Int n = 0;
	for (const Cell &cell : m_cells)
		if (cell.state == CELL_CRYSTAL && crystalOf(cell) != nullptr)
			++n;
	return n;
}

//-------------------------------------------------------------------------------------------------
Int CC3TiberiumFieldBehavior::getCrystalMoney() const
{
	Int money = 0;
	for (const Cell &cell : m_cells)
		if (const CC3TiberiumCrystalBehavior *c = CC3TiberiumCrystalBehavior::of(crystalOf(cell)))
			money += (Int)( c->getBoxes() * c->getValuePerBox() );
	return money;
}

//-------------------------------------------------------------------------------------------------
Object *CC3TiberiumFieldBehavior::findCrystal( const Coord3D &from ) const
{
	Int x, y;
	return hasCrystals() && nearestCell(from, CELL_CRYSTAL, &x, &y) ? crystalOf(m_cells[x + y * m_side]) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Object *CC3TiberiumFieldBehavior::anyCrystal() const
{
	const Int count = getCrystalCount();
	if (count == 0)
		return nullptr;
	Int n = GameLogicRandomValue(0, count - 1);
	for (const Cell &cell : m_cells)
		if (cell.state == CELL_CRYSTAL)
			if (Object *c = crystalOf(cell))
				if (n-- == 0)
					return c;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void CC3TiberiumFieldBehavior::setGrowthMod( Real mod )
{
	m_growthMod = mod > 0.0f ? mod : 0.0f;
	if (!m_started || TheGameLogic == nullptr)
		return;
	const CC3TiberiumFieldBehaviorModuleData *d = getCC3TiberiumFieldBehaviorModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	const Real baseFrames = (Real)(d->m_crystalGrowthRate * LOGICFRAMES_PER_SECOND);
	const UnsignedInt wait = std::max<UnsignedInt>(1,
		m_growthMod > 0.0f ? (UnsignedInt)((1.0f / m_growthMod) * baseFrames) : (UnsignedInt)baseFrames);
	if (m_nextFrame > now + wait)
	{
		m_nextFrame = now + wait;
		if (Object *obj = getObject())
			setWakeFrame(obj, UPDATE_SLEEP(wait));
	}
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime CC3TiberiumFieldBehavior::update()
{
	const CC3TiberiumFieldBehaviorModuleData *d = getCC3TiberiumFieldBehaviorModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_nextFrame)
		return UPDATE_SLEEP(m_nextFrame - now);
	const Bool ends = m_lifetimeMoney != 0;
	checkCells();
	if (!m_started)
	{
		while (hasFreeCell() && getCrystalMoney() < m_startingMoney && !( ends && m_spawnedMoney >= m_lifetimeMoney ))
			spawn(!d->m_allowStartingGrow);
		m_started = TRUE;
	}
	else if (ends && m_spawnedMoney >= m_lifetimeMoney)
	{
		if (d->m_killWhenEmpty && !hasCrystals())
		{
			getObject()->kill();
			return UPDATE_SLEEP_FOREVER;
		}
	}
	else if (hasFreeCell() && getCrystalMoney() < m_maxMoney)
		spawn(FALSE);
	const Real baseFrames = (Real)( d->m_crystalGrowthRate * LOGICFRAMES_PER_SECOND );
	const UnsignedInt wait = std::max<UnsignedInt>(1,
		m_growthMod > 0.0f ? (UnsignedInt)((1.0f / m_growthMod) * baseFrames) : (UnsignedInt)baseFrames);
	m_nextFrame = now + wait;
	return UPDATE_SLEEP(wait);
}

//-------------------------------------------------------------------------------------------------
void CC3TiberiumFieldBehavior::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferUnsignedInt( &m_spawnedMoney );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: its own money */
//-------------------------------------------------------------------------------------------------
void CC3TiberiumFieldBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	for (Cell &cell : m_cells)
	{
		xfer->xferInt( &cell.state );
		xfer->xferObjectID( &cell.crystal );
	}
	xfer->xferBool( &m_started );
	xfer->xferUnsignedInt( &m_spawnedMoney );
	xfer->xferUnsignedInt( &m_nextFrame );
	if (version >= 2)
	{
		xfer->xferInt( &m_maxMoney );
		xfer->xferInt( &m_startingMoney );
		xfer->xferUnsignedInt( &m_lifetimeMoney );
	}
}

//-------------------------------------------------------------------------------------------------
void CC3TiberiumFieldBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
