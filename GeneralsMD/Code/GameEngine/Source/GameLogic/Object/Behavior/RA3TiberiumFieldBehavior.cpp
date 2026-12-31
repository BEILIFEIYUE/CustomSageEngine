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
// RA3TiberiumFieldBehavior.cpp -- Red Alert 3 1.12 & Command & Conquer 3 1.9
// TiberiumFieldBehavior (0x652574, 0x65C67C, 0x61474A, 0x61480E, 0x5D134B).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/RandomValue.h"
#include "Common/SageGame.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CC3SupplyTruckAIUpdate.h"
#include "GameLogic/Module/CC3TiberiumFieldModBehavior.h"
#include "GameLogic/Module/RA3DistributedMoney.h"
#include "GameLogic/Module/RA3FireWeaponUpdate.h"
#include "GameLogic/Module/RA3PassiveAreaEffect.h"
#include "GameLogic/Module/RA3TiberiumCrystalBehavior.h"
#include "GameLogic/Module/RA3TiberiumFieldBehavior.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/TerrainLogic.h"
#include "WWMath/DetMath.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace
{
const Real CELL_JITTER = 0.15000001f;	// (6148F5, 5F87D3)

void parseFieldFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

UnsignedInt freqFramesOf(Real seconds)
{
	const UnsignedInt f = seconds > 0.0f ? (UnsignedInt)(seconds * LOGICFRAMES_PER_SECOND) : 0;
	return f > 0 ? f : (UnsignedInt)std::max(1, LOGICFRAMES_PER_SECOND);
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3TiberiumFieldBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3TiberiumFieldBehaviorModuleData, m_radius) },
		{ "FieldResolution", INI::parseInt, nullptr, offsetof(RA3TiberiumFieldBehaviorModuleData, m_fieldResolution) },
		{ "MaxFieldMoney", INI::parseInt, nullptr, offsetof(RA3TiberiumFieldBehaviorModuleData, m_maxFieldMoney) },
		{ "StartingFieldMoney", INI::parseInt, nullptr, offsetof(RA3TiberiumFieldBehaviorModuleData, m_startingFieldMoney) },
		{ "ThingToSpawn", INI::parseAsciiString, nullptr, offsetof(RA3TiberiumFieldBehaviorModuleData, m_thingToSpawn) },
		{ "SpawnOffset", INI::parseReal, nullptr, offsetof(RA3TiberiumFieldBehaviorModuleData, m_spawnOffset) },
		{ "ClusterScaleFactor", INI::parseReal, nullptr, offsetof(RA3TiberiumFieldBehaviorModuleData, m_clusterScaleFactor) },
		{ "ClusterPowerFactor", INI::parseReal, nullptr, offsetof(RA3TiberiumFieldBehaviorModuleData, m_clusterPowerFactor) },
		{ "CrystalGrowthRate", INI::parseInt, nullptr, offsetof(RA3TiberiumFieldBehaviorModuleData, m_crystalGrowthRate) },
		{ "LifetimeFieldMoney", INI::parseUnsignedInt, nullptr, offsetof(RA3TiberiumFieldBehaviorModuleData, m_lifetimeFieldMoney) },
		{ "KillWhenEmptyAndFinishedSpawning", INI::parseBool, nullptr, offsetof(RA3TiberiumFieldBehaviorModuleData, m_killWhenEmpty) },
		{ "AllowStartingFieldCrystalsToGrow", INI::parseBool, nullptr, offsetof(RA3TiberiumFieldBehaviorModuleData, m_allowStartingGrow) },
		{ "DamageUpdateFrequencySeconds", INI::parseReal, nullptr, offsetof(RA3TiberiumFieldBehaviorModuleData, m_damageUpdateFrequencySeconds) },
		{ "HealUpdateFrequencySeconds", INI::parseReal, nullptr, offsetof(RA3TiberiumFieldBehaviorModuleData, m_healUpdateFrequencySeconds) },
		{ "DamageRadiusAdd", INI::parseReal, nullptr, offsetof(RA3TiberiumFieldBehaviorModuleData, m_damageRadiusAdd) },
		{ "HealRadiusAdd", INI::parseReal, nullptr, offsetof(RA3TiberiumFieldBehaviorModuleData, m_healRadiusAdd) },
		{ "DamageFilter", parseFieldFilter, nullptr, offsetof(RA3TiberiumFieldBehaviorModuleData, m_damageFilter) },
		{ "HealFilter", parseFieldFilter, nullptr, offsetof(RA3TiberiumFieldBehaviorModuleData, m_healFilter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3TiberiumFieldBehavior::RA3TiberiumFieldBehavior(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData),
	  m_side(0),
	  m_started(FALSE),
	  m_spawnedMoney(0),
	  m_nextFrame(0)
{
	const RA3TiberiumFieldBehaviorModuleData *d = getRA3TiberiumFieldBehaviorModuleData();
	m_maxMoney = d->m_maxFieldMoney;
	m_startingMoney = d->m_startingFieldMoney;
	m_lifetimeMoney = d->m_lifetimeFieldMoney;
	if (d->m_fieldResolution > 0)
		m_side = std::max(0, (Int)(d->m_radius * 2.0f / (Real)d->m_fieldResolution));
	m_cells.resize((size_t)m_side * m_side);
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3TiberiumFieldBehavior::~RA3TiberiumFieldBehavior()
{
}

//-------------------------------------------------------------------------------------------------
RA3TiberiumFieldBehavior *RA3TiberiumFieldBehavior::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3TiberiumFieldBehavior");
	return obj ? static_cast<RA3TiberiumFieldBehavior *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3TiberiumFieldBehavior::fieldFilterExtOn()
{
	if (Sage::tiberiumGame())
	{
		const char *old = CSE_LOGIC_ENV("CSE_CC3_TIBERIUM_FIELD_EXT_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TIBERIUM_ECONOMY_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void RA3TiberiumFieldBehavior::takeMoneyFrom(Object *field, const Object *source)
{
	const char *old = CSE_LOGIC_ENV("CSE_CC3_DEATH_FIELD_OLD");
	RA3TiberiumFieldBehavior *f = of(field);
	if (f == nullptr || source == nullptr || (old != nullptr && old[0] == '1'))
		return;
	Int money = 0;
	if (const RA3DistributedMoney *storage = RA3DistributedMoney::of(source))
		money = (Int)storage->getSpill();
	else if (const CC3SupplyTruckAIUpdate *truck = CC3SupplyTruckAIUpdate::of(source))
		money = truck->getCargoValue();
	else if (const AIUpdateInterface *ai = source->getAI())
	{
		if (const SupplyTruckAIInterface *zhTruck = ai->getSupplyTruckAIInterface())
			money = zhTruck->getCargoValue();
		else
			return;
	}
	else
	{
		return;
	}
	f->m_maxMoney = f->m_startingMoney = money;
	f->m_lifetimeMoney = (UnsignedInt)money;
}

//-------------------------------------------------------------------------------------------------
Object *RA3TiberiumFieldBehavior::crystalOf(const Cell &cell) const
{
	Object *c = cell.crystal != INVALID_ID ? TheGameLogic->findObjectByID(cell.crystal) : nullptr;
	return c != nullptr && !c->isEffectivelyDead() ? c : nullptr;
}

//-------------------------------------------------------------------------------------------------
Coord3D RA3TiberiumFieldBehavior::middleOf(Int x, Int y) const
{
	const RA3TiberiumFieldBehaviorModuleData *d = getRA3TiberiumFieldBehaviorModuleData();
	const Coord3D *pos = getObject()->getPosition();
	const Real half = (Real)(d->m_fieldResolution / 2);
	Coord3D at;
	at.x = pos->x - d->m_radius + (Real)(x * d->m_fieldResolution) + half;
	at.y = pos->y - d->m_radius + (Real)(y * d->m_fieldResolution) + half;
	at.z = pos->z;
	return at;
}

//-------------------------------------------------------------------------------------------------
Bool RA3TiberiumFieldBehavior::isGround(Real x, Real y) const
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
void RA3TiberiumFieldBehavior::checkCells()
{
	const RA3TiberiumFieldBehaviorModuleData *d = getRA3TiberiumFieldBehaviorModuleData();
	const Coord3D *pos = getObject()->getPosition();
	const Real res = (Real)d->m_fieldResolution, half = (Real)(d->m_fieldResolution / 2);
	for (Int x = 0; x < m_side; ++x)
		for (Int y = 0; y < m_side; ++y)
		{
			Cell &cell = m_cells[x + y * m_side];
			if (cell.state == CELL_NO_PLACE)
				continue;
			if (cell.state == CELL_CRYSTAL && crystalOf(cell) == nullptr)
				cell = Cell();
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
Bool RA3TiberiumFieldBehavior::nearestCell(const Coord3D &from, Int state, Int *x, Int *y) const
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
				const RA3TiberiumCrystalBehavior *c = RA3TiberiumCrystalBehavior::of(crystalOf(cell));
				if (c == nullptr || c->isHeld())
					continue;
			}
			const Coord3D at = middleOf(cx, cy);
			const Real dx = from.x - at.x, dy = from.y - at.y;
			const Real dist = (GameLogicRandomValueReal(-CELL_JITTER, CELL_JITTER) + 1.0f) * (dx * dx + dy * dy);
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
Bool RA3TiberiumFieldBehavior::placeIn(Int x, Int y, Coord3D *pos) const
{
	const RA3TiberiumFieldBehaviorModuleData *d = getRA3TiberiumFieldBehaviorModuleData();
	*pos = middleOf(x, y);
	pos->x += GameLogicRandomValueReal(-d->m_spawnOffset, d->m_spawnOffset);
	pos->y += GameLogicRandomValueReal(-d->m_spawnOffset, d->m_spawnOffset);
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
void RA3TiberiumFieldBehavior::spawn(Bool fullGrown)
{
	const RA3TiberiumFieldBehaviorModuleData *d = getRA3TiberiumFieldBehaviorModuleData();
	const ThingTemplate *tmpl = TheThingFactory->findTemplate(d->m_thingToSpawn);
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
	CC3TiberiumFieldModBehavior::onCrystalSpawned(getObject(), crystal);
	const char *rmcOld = CSE_LOGIC_ENV("CSE_CC3_RANDOM_MODEL_COND_OLD");
	if (rmcOld != nullptr && rmcOld[0] == '1')
		crystal->setModelConditionState((ModelConditionFlagType)(MODELCONDITION_TIBERIUM_CRYSTAL_TYPE1 + crystal->getID() % 5));
	if (RA3TiberiumCrystalBehavior *c = RA3TiberiumCrystalBehavior::of(crystal))
	{
		m_spawnedMoney += c->getBoxes() * c->getValuePerBox();
		c->start(fullGrown);
	}
	if (fieldFilterExtOn())
	{
		if (d->m_damageFilter.isSet())
			RA3FireWeaponUpdate::setFieldActive(crystal, m_damageActive);
		if (d->m_healFilter.isSet())
			RA3PassiveAreaEffect::setFieldActive(crystal, m_healActive);
	}
	cell.state = CELL_CRYSTAL;
	cell.crystal = crystal->getID();
}

//-------------------------------------------------------------------------------------------------
/// 0x5F8424 (CC3 E2): toggle FireWeaponUpdate on all active crystals of this field.
void RA3TiberiumFieldBehavior::setCrystalsDamageActive(Bool active)
{
	if (m_damageActive == active)
		return;
	m_damageActive = active;
	for (const Cell &cell : m_cells)
		if (cell.state == CELL_CRYSTAL)
			if (Object *c = crystalOf(cell))
				RA3FireWeaponUpdate::setFieldActive(c, active);
}

//-------------------------------------------------------------------------------------------------
/// 0x5E40FD (CC3 E2): toggle PassiveAreaEffect on all active crystals of this field.
void RA3TiberiumFieldBehavior::setCrystalsHealActive(Bool active)
{
	if (m_healActive == active)
		return;
	m_healActive = active;
	for (const Cell &cell : m_cells)
		if (cell.state == CELL_CRYSTAL)
			if (Object *c = crystalOf(cell))
				RA3PassiveAreaEffect::setFieldActive(c, active);
}

//-------------------------------------------------------------------------------------------------
/// 0x61474A (CC3 E2) / 0x71D6D0 (RA3 E2): scan Radius + DamageRadiusAdd for live non-IGNORED_IN_GUI
/// objects matching DamageFilter.
void RA3TiberiumFieldBehavior::checkDamageFilter()
{
	const RA3TiberiumFieldBehaviorModuleData *d = getRA3TiberiumFieldBehaviorModuleData();
	if (!d->m_damageFilter.isSet())
		return;
	if (!hasCrystals() || ThePartitionManager == nullptr)
	{
		setCrystalsDamageActive(FALSE);
		return;
	}
	const Object *me = getObject();
	static const Int s_ignored = RA3GameObjectTemplate::kindOfBit("IGNORED_IN_GUI");
	PartitionFilterAlive filterAlive;
	PartitionFilter *filters[] = { &filterAlive, nullptr };
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(
		me->getPosition(), d->m_radius + d->m_damageRadiusAdd, FROM_CENTER_2D, filters);
	MemoryPoolObjectHolder hold(iter);
	Bool any = FALSE;
	for (Object *o = iter->first(); o != nullptr; o = iter->next())
	{
		if (o == me || o->isEffectivelyDead() || o->isDestroyed())
			continue;
		if (o->isKindOf(KINDOF_IGNORED_IN_GUI) || RA3GameObjectTemplate::of(o->getTemplate()).hasKindOfBit(s_ignored))
			continue;
		if (d->m_damageFilter.matches(o, me))
		{
			any = TRUE;
			break;
		}
	}
	setCrystalsDamageActive(any);
}

//-------------------------------------------------------------------------------------------------
/// 0x61480E (CC3 E2) / 0x72E330 (RA3 E2): scan Radius + HealRadiusAdd for live wounded non-IGNORED_IN_GUI
/// objects matching HealFilter.
void RA3TiberiumFieldBehavior::checkHealFilter()
{
	const RA3TiberiumFieldBehaviorModuleData *d = getRA3TiberiumFieldBehaviorModuleData();
	if (!d->m_healFilter.isSet())
		return;
	if (!hasCrystals() || ThePartitionManager == nullptr)
	{
		setCrystalsHealActive(FALSE);
		return;
	}
	const Object *me = getObject();
	static const Int s_ignored = RA3GameObjectTemplate::kindOfBit("IGNORED_IN_GUI");
	PartitionFilterAlive filterAlive;
	PartitionFilter *filters[] = { &filterAlive, nullptr };
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(
		me->getPosition(), d->m_radius + d->m_healRadiusAdd, FROM_CENTER_2D, filters);
	MemoryPoolObjectHolder hold(iter);
	Bool any = FALSE;
	for (Object *o = iter->first(); o != nullptr; o = iter->next())
	{
		if (o == me || o->isEffectivelyDead() || o->isDestroyed())
			continue;
		if (o->isKindOf(KINDOF_IGNORED_IN_GUI) || RA3GameObjectTemplate::of(o->getTemplate()).hasKindOfBit(s_ignored))
			continue;
		const BodyModuleInterface *body = o->getBodyModule();
		if (body == nullptr || body->getHealth() >= body->getMaxHealth())
			continue;
		if (d->m_healFilter.matches(o, me))
		{
			any = TRUE;
			break;
		}
	}
	setCrystalsHealActive(any);
}

//-------------------------------------------------------------------------------------------------
Bool RA3TiberiumFieldBehavior::hasFreeCell() const
{
	for (const Cell &cell : m_cells)
		if (cell.state == CELL_FREE)
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3TiberiumFieldBehavior::hasCrystals() const
{
	return getCrystalCount() > 0;
}

//-------------------------------------------------------------------------------------------------
Int RA3TiberiumFieldBehavior::getCrystalCount() const
{
	Int n = 0;
	for (const Cell &cell : m_cells)
		if (cell.state == CELL_CRYSTAL && crystalOf(cell) != nullptr)
			++n;
	return n;
}

//-------------------------------------------------------------------------------------------------
Int RA3TiberiumFieldBehavior::getCrystalMoney() const
{
	Int money = 0;
	for (const Cell &cell : m_cells)
		if (const RA3TiberiumCrystalBehavior *c = RA3TiberiumCrystalBehavior::of(crystalOf(cell)))
			money += (Int)(c->getBoxes() * c->getValuePerBox());
	return money;
}

//-------------------------------------------------------------------------------------------------
Object *RA3TiberiumFieldBehavior::findCrystal(const Coord3D &from) const
{
	Int x, y;
	return hasCrystals() && nearestCell(from, CELL_CRYSTAL, &x, &y) ? crystalOf(m_cells[x + y * m_side]) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Object *RA3TiberiumFieldBehavior::anyCrystal() const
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
void RA3TiberiumFieldBehavior::setGrowthMod(Real mod)
{
	m_growthMod = mod > 0.0f ? mod : 0.0f;
	if (!m_started || TheGameLogic == nullptr)
		return;
	const RA3TiberiumFieldBehaviorModuleData *d = getRA3TiberiumFieldBehaviorModuleData();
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
/// 0x65C67C + 0x5D134B (CC3 E2)
UpdateSleepTime RA3TiberiumFieldBehavior::update()
{
	const RA3TiberiumFieldBehaviorModuleData *d = getRA3TiberiumFieldBehaviorModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool extOn = fieldFilterExtOn();
	const Bool hasDmgFilter = extOn && d->m_damageFilter.isSet();
	const Bool hasHealFilter = extOn && d->m_healFilter.isSet();

	if (now >= m_nextFrame)
	{
		const Bool ends = m_lifetimeMoney != 0;
		checkCells();
		if (!m_started)
		{
			while (hasFreeCell() && getCrystalMoney() < m_startingMoney && !(ends && m_spawnedMoney >= m_lifetimeMoney))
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
		{
			spawn(FALSE);
		}
		const Real baseFrames = (Real)(d->m_crystalGrowthRate * LOGICFRAMES_PER_SECOND);
		const UnsignedInt growthWait = std::max<UnsignedInt>(1,
			m_growthMod > 0.0f ? (UnsignedInt)((1.0f / m_growthMod) * baseFrames) : (UnsignedInt)baseFrames);
		m_nextFrame = now + growthWait;
	}

	if (hasDmgFilter && now >= m_nextDamageCheckFrame)
	{
		checkDamageFilter();
		m_nextDamageCheckFrame = now + freqFramesOf(d->m_damageUpdateFrequencySeconds);
	}
	if (hasHealFilter && now >= m_nextHealCheckFrame)
	{
		checkHealFilter();
		m_nextHealCheckFrame = now + freqFramesOf(d->m_healUpdateFrequencySeconds);
	}

	UnsignedInt nextWake = m_nextFrame;
	if (hasDmgFilter && m_nextDamageCheckFrame < nextWake)
		nextWake = m_nextDamageCheckFrame;
	if (hasHealFilter && m_nextHealCheckFrame < nextWake)
		nextWake = m_nextHealCheckFrame;
	const UnsignedInt sleepFrames = nextWake > now ? (nextWake - now) : 1u;
	return UPDATE_SLEEP(sleepFrames);
}

//-------------------------------------------------------------------------------------------------
void RA3TiberiumFieldBehavior::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
	xfer->xferUnsignedInt(&m_spawnedMoney);
}

//-------------------------------------------------------------------------------------------------
void RA3TiberiumFieldBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 3;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);
	for (Cell &cell : m_cells)
	{
		xfer->xferInt(&cell.state);
		xfer->xferObjectID(&cell.crystal);
	}
	xfer->xferBool(&m_started);
	xfer->xferUnsignedInt(&m_spawnedMoney);
	xfer->xferUnsignedInt(&m_nextFrame);
	if (version >= 2)
	{
		xfer->xferInt(&m_maxMoney);
		xfer->xferInt(&m_startingMoney);
		xfer->xferUnsignedInt(&m_lifetimeMoney);
	}
	if (version >= 3)
	{
		xfer->xferUnsignedInt(&m_nextDamageCheckFrame);
		xfer->xferUnsignedInt(&m_nextHealCheckFrame);
		xfer->xferBool(&m_damageActive);
		xfer->xferBool(&m_healActive);
		xfer->xferReal(&m_growthMod);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3TiberiumFieldBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
