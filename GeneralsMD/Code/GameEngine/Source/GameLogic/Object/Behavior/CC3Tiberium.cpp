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
// CC3Tiberium.cpp -- Tiberium fields and storage (CC3Tiberium.h, multi-game 1.4.1)
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#define DEFINE_DEATH_NAMES

#include "Common/LogicSwitch.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LocomotorSet.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/CC3Tiberium.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Module/SupplyWarehouseDockUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace
{
/// GGC_CC3_TIBERIUM=1: the fields, what they grow, what the storage keeps, in the log
bool logTiberium()
{
	static const bool on = getenv("GGC_CC3_TIBERIUM") && getenv("GGC_CC3_TIBERIUM")[0] == '1';
	return on;
}

SupplyWarehouseDockUpdate *warehouseOf(Object *obj)
{
	static const NameKeyType key = NAMEKEY("SupplyWarehouseDockUpdate");
	return obj ? static_cast<SupplyWarehouseDockUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

/// a crystal's boxes changed: its look (the engine's supply piles)
void showBoxes(Object *crystal, Int full, Int boxes)
{
	if (Drawable *draw = crystal->getDrawable())
		draw->updateDrawableSupplyStatus(full, boxes);
}
} // namespace

//-------------------------------------------------------------------------------------------------
void CC3TiberiumFieldModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Crystal", INI::parseAsciiString, nullptr, offsetof(CC3TiberiumFieldModuleData, m_crystal) },
		{ "CrystalBoxes", INI::parseInt, nullptr, offsetof(CC3TiberiumFieldModuleData, m_crystalBoxes) },
		{ "CrystalBoxValue", INI::parseInt, nullptr, offsetof(CC3TiberiumFieldModuleData, m_crystalBoxValue) },
		{ "CrystalStages", INI::parseInt, nullptr, offsetof(CC3TiberiumFieldModuleData, m_crystalStages) },
		{ "StageTime", INI::parseDurationUnsignedInt, nullptr, offsetof(CC3TiberiumFieldModuleData, m_stageTime) },
		{ "Radius", INI::parseReal, nullptr, offsetof(CC3TiberiumFieldModuleData, m_radius) },
		{ "FieldResolution", INI::parseReal, nullptr, offsetof(CC3TiberiumFieldModuleData, m_resolution) },
		{ "SpawnOffset", INI::parseReal, nullptr, offsetof(CC3TiberiumFieldModuleData, m_spawnOffset) },
		{ "StartingFieldMoney", INI::parseInt, nullptr, offsetof(CC3TiberiumFieldModuleData, m_startingMoney) },
		{ "MaxFieldMoney", INI::parseInt, nullptr, offsetof(CC3TiberiumFieldModuleData, m_maxMoney) },
		{ "CrystalGrowthRate", INI::parseInt, nullptr, offsetof(CC3TiberiumFieldModuleData, m_growthRate) },
		{ "KillWhenEmptyAndFinishedSpawning", INI::parseBool, nullptr, offsetof(CC3TiberiumFieldModuleData, m_killWhenEmpty) },
		{ "AllowStartingFieldCrystalsToGrow", INI::parseBool, nullptr, offsetof(CC3TiberiumFieldModuleData, m_startingGrow) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
CC3TiberiumField::CC3TiberiumField( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_laidOut(FALSE), m_moneySet(FALSE), m_money(0), m_budget(0), m_nextGrowth(0)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
CC3TiberiumField::~CC3TiberiumField()
{
}

//-------------------------------------------------------------------------------------------------
CC3TiberiumField *CC3TiberiumField::of( const Object *obj )
{
	static const NameKeyType key = NAMEKEY("CC3TiberiumField");
	return obj ? static_cast<CC3TiberiumField *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
/** The field made where that one died has what it had: a storage building's spill, a harvester's load */
//-------------------------------------------------------------------------------------------------
void CC3TiberiumField::takeMoneyFrom( Object *field, const Object *source )
{
	CC3TiberiumField *f = of(field);
	if (f == nullptr || source == nullptr || f->m_laidOut)
		return;
	Int money = 0;
	if (const CC3DistributedMoney *storage = CC3DistributedMoney::of(source))
		money = (Int)storage->getSpill();
	else if (const AIUpdateInterface *ai = source->getAI())
		if (const SupplyTruckAIInterface *truck = ai->getSupplyTruckAIInterface())
			money = truck->getCargoValue();
	f->m_moneySet = TRUE;
	f->m_money = money;
	if (logTiberium())
		fprintf(stderr, "[cc3tiberium] frame %u %s %u left by %s %u: %d\n", TheGameLogic->getFrame(), field->getTemplate()->getName().str(),
		        (unsigned)field->getID(), source->getTemplate()->getName().str(), (unsigned)source->getID(), money);
}

//-------------------------------------------------------------------------------------------------
Int CC3TiberiumField::stageBoxes() const
{
	const CC3TiberiumFieldModuleData *d = getCC3TiberiumFieldModuleData();
	const Int stages = std::max(1, d->m_crystalStages);
	return std::max(1, (d->m_crystalBoxes + stages - 1) / stages);
}

//-------------------------------------------------------------------------------------------------
Object *CC3TiberiumField::crystalAt( const Cell &cell ) const
{
	if (cell.crystal == INVALID_ID)
		return nullptr;
	Object *c = TheGameLogic->findObjectByID(cell.crystal);
	return c && !c->isEffectivelyDead() ? c : nullptr;
}

//-------------------------------------------------------------------------------------------------
Int CC3TiberiumField::getCrystalMoney() const
{
	Int money = 0;
	for (const Cell &cell : m_cells)
		if (Object *c = crystalAt(cell))
			if (const SupplyWarehouseDockUpdate *w = warehouseOf(c))
				money += w->getBoxesStored() * getCC3TiberiumFieldModuleData()->m_crystalBoxValue;
	return money;
}

//-------------------------------------------------------------------------------------------------
Int CC3TiberiumField::getCrystalCount() const
{
	Int n = 0;
	for (const Cell &cell : m_cells)
		if (crystalAt(cell))
			++n;
	return n;
}

//-------------------------------------------------------------------------------------------------
Bool CC3TiberiumField::spawn( Cell &cell, Int boxes, Bool grows )
{
	const CC3TiberiumFieldModuleData *d = getCC3TiberiumFieldModuleData();
	const ThingTemplate *tmpl = TheThingFactory->findTemplate(d->m_crystal);
	Player *neutral = ThePlayerList ? ThePlayerList->getNeutralPlayer() : nullptr;
	if (tmpl == nullptr || neutral == nullptr || boxes <= 0)
		return FALSE;
	Object *crystal = TheThingFactory->newObject(tmpl, neutral->getDefaultTeam());
	if (crystal == nullptr)
		return FALSE;
	crystal->setPosition(&cell.pos);
	crystal->setOrientation(GameLogicRandomValueReal(0.0f, 2.0f * PI));
	crystal->setProducer(getObject());
	// its look: one of five (the games' RandomModelCondition), by its ID when GGC_CC3_RANDOM_MODEL_COND_OLD=1
	const char *rmcOld = GGC_LOGIC_ENV("GGC_CC3_RANDOM_MODEL_COND_OLD");
	if (rmcOld != nullptr && rmcOld[0] == '1')
		crystal->setModelConditionState((ModelConditionFlagType)(MODELCONDITION_TIBERIUM_CRYSTAL_TYPE1 + crystal->getID() % 5));
	if (SupplyWarehouseDockUpdate *w = warehouseOf(crystal))
	{
		w->setBoxesStored(boxes);
		showBoxes(crystal, d->m_crystalBoxes, boxes);
	}
	cell.crystal = crystal->getID();
	cell.grows = grows;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** Once: the places for its crystals (from the middle out), the first crystals in them */
//-------------------------------------------------------------------------------------------------
void CC3TiberiumField::layOut()
{
	const CC3TiberiumFieldModuleData *d = getCC3TiberiumFieldModuleData();
	const Coord3D center = *getObject()->getPosition();
	const Real step = std::max(1.0f, d->m_resolution);
	const Int n = (Int)floorf(d->m_radius / step);
	struct Place { Real dist; Int i, j; };
	std::vector<Place> places;
	for (Int i = -n; i <= n; ++i)
		for (Int j = -n; j <= n; ++j)
		{
			const Real dist = sqrtf((Real)(i * i + j * j)) * step;
			if (dist <= d->m_radius)
				places.push_back(Place{dist, i, j});
		}
	std::stable_sort(places.begin(), places.end(), [](const Place &a, const Place &b) { return a.dist < b.dist; });
	for (const Place &pl : places)
	{
		Cell cell;
		cell.pos.x = center.x + pl.i * step + GameLogicRandomValueReal(-d->m_spawnOffset, d->m_spawnOffset);
		cell.pos.y = center.y + pl.j * step + GameLogicRandomValueReal(-d->m_spawnOffset, d->m_spawnOffset);
		cell.pos.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(cell.pos.x, cell.pos.y) : center.z;
		cell.crystal = INVALID_ID;
		cell.grows = FALSE;
		// (ground the harvesters can drive on: not water, a cliff or a building)
		if (TheTerrainLogic && TheTerrainLogic->isUnderwater(cell.pos.x, cell.pos.y))
			continue;
		if (TheAI && TheAI->pathfinder())
		{
			PathfindCell *pc = TheAI->pathfinder()->getCell(LAYER_GROUND, &cell.pos);
			if (!TheAI->pathfinder()->validMovementPosition(FALSE, LOCOMOTORSURFACE_GROUND, pc))
				continue;
		}
		m_cells.push_back(cell);
	}
	const Int value = std::max(1, d->m_crystalBoxValue);
	const Int full = std::max(1, d->m_crystalBoxes);
	Int money = m_moneySet ? m_money : d->m_startingMoney;
	// (a field left behind gives at most what its places hold)
	if (d->m_killWhenEmpty)
		money = std::min<Int>(money, (Int)m_cells.size() * full * value);
	// full ones from the middle out; the first ones of one that grows them one stage each, the rest to grow with
	const Int first = d->m_startingGrow ? stageBoxes() : full;
	Int made = 0;
	for (Cell &cell : m_cells)
	{
		const Int boxes = std::min(first, money / value);
		if (boxes <= 0)
			break;
		if (spawn(cell, boxes, d->m_startingGrow))
		{
			money -= boxes * value;
			++made;
		}
	}
	m_budget = std::max(0, money);
	if (logTiberium())
		fprintf(stderr, "[cc3tiberium] frame %u %s %u laid out: %d places, %d crystals worth %d, %d to grow with\n",
		        TheGameLogic->getFrame(), getObject()->getTemplate()->getName().str(), (unsigned)getObject()->getID(),
		        (Int)m_cells.size(), made, getCrystalMoney(), m_budget);
}

//-------------------------------------------------------------------------------------------------
/** Every StageTime: what it has to grow with, a stage more from the middle out while that lasts */
//-------------------------------------------------------------------------------------------------
void CC3TiberiumField::grow()
{
	const CC3TiberiumFieldModuleData *d = getCC3TiberiumFieldModuleData();
	const Int value = std::max(1, d->m_crystalBoxValue);
	const Int full = std::max(1, d->m_crystalBoxes);
	const Int stage = stageBoxes();
	if (!d->m_killWhenEmpty && d->m_growthRate > 0)
	{
		m_budget += (Int)(d->m_growthRate * (Real)d->m_stageTime / LOGICFRAMES_PER_SECOND);
		m_budget = std::min(m_budget, std::max(0, d->m_maxMoney - getCrystalMoney()));
	}
	Int grown = 0;
	for (Cell &cell : m_cells)
	{
		if (m_budget < value)
			break;
		Object *c = crystalAt(cell);
		if (c == nullptr)
		{
			cell.crystal = INVALID_ID;
			const Int boxes = std::min(stage, m_budget / value);
			if (spawn(cell, boxes, TRUE))
			{
				m_budget -= boxes * value;
				++grown;
			}
			continue;
		}
		if (!cell.grows)
			continue;
		SupplyWarehouseDockUpdate *w = warehouseOf(c);
		if (w == nullptr || w->getBoxesStored() >= full)
			continue;
		const Int boxes = std::min(std::min(stage, full - w->getBoxesStored()), m_budget / value);
		w->setBoxesStored(w->getBoxesStored() + boxes);
		showBoxes(c, full, w->getBoxesStored());
		m_budget -= boxes * value;
		++grown;
	}
	if (logTiberium() && grown > 0)
		fprintf(stderr, "[cc3tiberium] frame %u %s %u grew %d: crystals worth %d, %d to grow with\n", TheGameLogic->getFrame(),
		        getObject()->getTemplate()->getName().str(), (unsigned)getObject()->getID(), grown, getCrystalMoney(), m_budget);
}

//-------------------------------------------------------------------------------------------------
void CC3TiberiumField::setGrowthMod( Real mod )
{
	m_growthMod = mod > 0.0f ? mod : 0.0f;
	if (!m_laidOut || TheGameLogic == nullptr)
		return;
	const CC3TiberiumFieldModuleData *d = getCC3TiberiumFieldModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt stepWait = std::max<UnsignedInt>(1,
		m_growthMod > 0.0f ? (UnsignedInt)((1.0f / m_growthMod) * (Real)d->m_stageTime) : d->m_stageTime);
	if (m_nextGrowth > now + stepWait)
	{
		m_nextGrowth = now + stepWait;
		if (Object *obj = getObject())
			setWakeFrame(obj, UPDATE_SLEEP(stepWait));
	}
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime CC3TiberiumField::update()
{
	const CC3TiberiumFieldModuleData *d = getCC3TiberiumFieldModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt stepWait = std::max<UnsignedInt>(1,
		m_growthMod > 0.0f ? (UnsignedInt)((1.0f / m_growthMod) * (Real)d->m_stageTime) : d->m_stageTime);
	if (!m_laidOut)
	{
		m_laidOut = TRUE;
		layOut();
		m_nextGrowth = now + stepWait;
	}
	else if (now >= m_nextGrowth)
	{
		grow();
		m_nextGrowth = now + stepWait;
	}
	// (one left behind: gone once all it had is harvested)
	if (d->m_killWhenEmpty && m_budget < std::max(1, d->m_crystalBoxValue) && getCrystalCount() == 0)
	{
		if (logTiberium())
			fprintf(stderr, "[cc3tiberium] frame %u %s %u is empty\n", now, obj->getTemplate()->getName().str(), (unsigned)obj->getID());
		TheGameLogic->destroyObject(obj);
		return UPDATE_SLEEP_FOREVER;
	}
	// (till it grows next; one left behind looks every second whether it is empty)
	UnsignedInt wait = m_nextGrowth > now ? m_nextGrowth - now : 1;
	if (d->m_killWhenEmpty)
		wait = std::min<UnsignedInt>(wait, LOGICFRAMES_PER_SECOND);
	return UPDATE_SLEEP(wait);
}

//-------------------------------------------------------------------------------------------------
void CC3TiberiumField::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferInt( &m_budget );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: its places and their crystals, what it has to grow with, when it grows next */
//-------------------------------------------------------------------------------------------------
void CC3TiberiumField::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_laidOut );
	xfer->xferBool( &m_moneySet );
	xfer->xferInt( &m_money );
	xfer->xferInt( &m_budget );
	xfer->xferUnsignedInt( &m_nextGrowth );
	UnsignedInt count = (UnsignedInt)m_cells.size();
	xfer->xferUnsignedInt( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		m_cells.resize(count);
	for (Cell &cell : m_cells)
	{
		xfer->xferCoord3D( &cell.pos );
		xfer->xferObjectID( &cell.crystal );
		xfer->xferBool( &cell.grows );
	}
}

//-------------------------------------------------------------------------------------------------
void CC3TiberiumField::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void CC3DistributedMoneyModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Capacity", INI::parseUnsignedInt, nullptr, offsetof(CC3DistributedMoneyModuleData, m_capacity) },
		{ "OnDieSpawnPercentage", INI::parsePercentToReal, nullptr, offsetof(CC3DistributedMoneyModuleData, m_spill) },
		{ "RedistributeMoneyOnDeathType", INI::parseIndexList, TheDeathNames, offsetof(CC3DistributedMoneyModuleData, m_redistributeOn) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
CC3DistributedMoney::CC3DistributedMoney( Thing *thing, const ModuleData *moduleData ) : BehaviorModule( thing, moduleData ),
	m_stored(0), m_spill(0), m_gone(FALSE)
{
}

//-------------------------------------------------------------------------------------------------
CC3DistributedMoney::~CC3DistributedMoney()
{
}

//-------------------------------------------------------------------------------------------------
CC3DistributedMoney *CC3DistributedMoney::of( const Object *obj )
{
	if (obj == nullptr)
		return nullptr;
	static const NameKeyType key = NAMEKEY("CC3DistributedMoney");
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			return static_cast<CC3DistributedMoney *>(*m);
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool CC3DistributedMoney::keeps() const
{
	const Object *obj = getObject();
	return !m_gone && !obj->isEffectivelyDead() && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) &&
	       !obj->testStatus(OBJECT_STATUS_SOLD);
}

void CC3DistributedMoney::syncContainTiberiumStatus()
{
	const char *old = GGC_LOGIC_ENV("GGC_CC3_TIBERIUM_THIEF_OLD");
	if (old != nullptr && old[0] == '1')
		return;
	RA3WeaponStatuses::set(getObject(), "DOES_CONTAIN_TIBERIUM", keeps() && m_stored > 0);
}

namespace
{
struct Storages
{
	std::vector<CC3DistributedMoney *> list;
};

void collectStorage(Object *obj, void *userData)
{
	if (CC3DistributedMoney *s = CC3DistributedMoney::of(obj))
		static_cast<Storages *>(userData)->list.push_back(s);
}

/// a player's storage buildings that keep money now
std::vector<CC3DistributedMoney *> storagesOf(Player *player)
{
	Storages s;
	if (player)
		player->iterateObjects(collectStorage, &s);
	return s.list;
}
} // namespace

//-------------------------------------------------------------------------------------------------
void CC3DistributedMoney::totals( Player *player, UnsignedInt *stored, UnsignedInt *capacity )
{
	UnsignedInt st = 0, cap = 0;
	for (CC3DistributedMoney *s : storagesOf(player))
		if (s->keeps())
		{
			st += s->m_stored;
			cap += s->getCC3DistributedMoneyModuleData()->m_capacity;
		}
	if (stored)
		*stored = st;
	if (capacity)
		*capacity = cap;
}

//-------------------------------------------------------------------------------------------------
/** What the player keeps is never more than what he has: what he spent came from what was not kept first, then from his
	* storage buildings (the last ones first) */
//-------------------------------------------------------------------------------------------------
void CC3DistributedMoney::clampToMoney( Player *player )
{
	if (player == nullptr)
		return;
	std::vector<CC3DistributedMoney *> list = storagesOf(player);
	UnsignedInt stored = 0;
	for (CC3DistributedMoney *s : list)
		if (s->keeps())
			stored += s->m_stored;
	const UnsignedInt money = player->getMoney()->countMoney();
	if (stored <= money)
		return;
	UnsignedInt excess = stored - money;
	for (auto it = list.rbegin(); it != list.rend() && excess > 0; ++it)
	{
		if (!(*it)->keeps())
			continue;
		const UnsignedInt take = std::min(excess, (*it)->m_stored);
		(*it)->m_stored -= take;
		(*it)->syncContainTiberiumStatus();
		excess -= take;
	}
}

//-------------------------------------------------------------------------------------------------
/** A harvester's load at that refinery: what fits in the player's storage buildings (the refinery's first) */
//-------------------------------------------------------------------------------------------------
UnsignedInt CC3DistributedMoney::store( Object *refinery, UnsignedInt value )
{
	CC3DistributedMoney *own = of(refinery);
	Player *player = refinery ? refinery->getControllingPlayer() : nullptr;
	if (own == nullptr || player == nullptr)
		return value;
	clampToMoney(player);
	std::vector<CC3DistributedMoney *> list = storagesOf(player);
	// (the refinery's own first)
	std::stable_partition(list.begin(), list.end(), [own](CC3DistributedMoney *s) { return s == own; });
	UnsignedInt left = value;
	for (CC3DistributedMoney *s : list)
	{
		if (!s->keeps() || left == 0)
			continue;
		const UnsignedInt cap = s->getCC3DistributedMoneyModuleData()->m_capacity;
		const UnsignedInt room = cap > s->m_stored ? cap - s->m_stored : 0;
		const UnsignedInt put = std::min(room, left);
		s->m_stored += put;
		s->syncContainTiberiumStatus();
		left -= put;
	}
	if (logTiberium())
	{
		UnsignedInt stored = 0, capacity = 0;
		totals(player, &stored, &capacity);
		fprintf(stderr, "[cc3tiberium] frame %u %s %u: %u brought, %u kept (%u of %u kept in all)\n", TheGameLogic->getFrame(),
		        refinery->getTemplate()->getName().str(), (unsigned)refinery->getID(), value, value - left, stored, capacity);
	}
	return value - left;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt CC3DistributedMoney::stealFrom( Object *storage, UnsignedInt amount )
{
	CC3DistributedMoney *own = of(storage);
	Player *player = storage ? storage->getControllingPlayer() : nullptr;
	if (own == nullptr || player == nullptr || amount == 0 || !own->keeps())
		return 0;
	clampToMoney(player);
	const UnsignedInt taken = std::min(amount, own->m_stored);
	if (taken == 0)
	{
		own->syncContainTiberiumStatus();
		return 0;
	}
	own->m_stored -= taken;
	own->syncContainTiberiumStatus();
	player->getMoney()->withdraw(taken, FALSE);
	return taken;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt CC3DistributedMoney::getSpill() const
{
	if (m_gone)
		return m_spill;
	return (UnsignedInt)floorf(m_stored * getCC3DistributedMoneyModuleData()->m_spill);
}

//-------------------------------------------------------------------------------------------------
/** Destroyed: what it kept is lost (OnDieSpawnPercentage of it the field there); sold: the others take it */
//-------------------------------------------------------------------------------------------------
void CC3DistributedMoney::onDie( const DamageInfo *damageInfo )
{
	if (m_gone)
		return;
	const CC3DistributedMoneyModuleData *d = getCC3DistributedMoneyModuleData();
	Player *player = getObject()->getControllingPlayer();
	clampToMoney(player);
	const UnsignedInt had = m_stored;
	const Bool sold = damageInfo && damageInfo->in.m_deathType == d->m_redistributeOn;
	m_spill = sold ? 0 : (UnsignedInt)floorf(had * d->m_spill);
	m_gone = TRUE;
	m_stored = 0;
	syncContainTiberiumStatus();
	if (player == nullptr || had == 0)
		return;
	if (sold)
	{
		// (to the others, as much as they hold; the rest stays his, not kept anywhere)
		UnsignedInt left = had;
		for (CC3DistributedMoney *s : storagesOf(player))
		{
			if (!s->keeps() || left == 0)
				continue;
			const UnsignedInt cap = s->getCC3DistributedMoneyModuleData()->m_capacity;
			const UnsignedInt put = std::min(cap > s->m_stored ? cap - s->m_stored : 0, left);
			s->m_stored += put;
			left -= put;
		}
	}
	else
		player->getMoney()->withdraw(had, FALSE);
	if (logTiberium())
		fprintf(stderr, "[cc3tiberium] frame %u %s %u %s with %u kept (%u left as Tiberium)\n", TheGameLogic->getFrame(),
		        getObject()->getTemplate()->getName().str(), (unsigned)getObject()->getID(), sold ? "sold" : "destroyed", had, m_spill);
}

//-------------------------------------------------------------------------------------------------
void CC3DistributedMoney::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
	xfer->xferUnsignedInt( &m_stored );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: what it keeps, its spill, whether it is gone */
//-------------------------------------------------------------------------------------------------
void CC3DistributedMoney::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	BehaviorModule::xfer( xfer );
	xfer->xferUnsignedInt( &m_stored );
	xfer->xferUnsignedInt( &m_spill );
	xfer->xferBool( &m_gone );
}

//-------------------------------------------------------------------------------------------------
void CC3DistributedMoney::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
