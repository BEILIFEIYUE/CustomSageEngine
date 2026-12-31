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

#include "GameLogic/Module/RA3SlaveWatcher.h"
#include "GameLogic/Module/RA3SlavedUpdate.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/RA3Pathfinder.h"	// (S-E2a: RA3Pathfinder::ra3Rules4Game)
#include "GameLogic/RA3Mover.h"	// (S-E1: RA3Mover::wingsOn)
#include "GameLogic/SageFsm.h"	// (F10 third: ra3NativeAircraft)
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Module/RA3SpawnBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "Common/RandomValue.h"
#include "GameLogic/Weapon.h"
#include <algorithm>
#include <set>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

namespace
{
const UnsignedInt CHECK_FRAMES = 3;
const UnsignedInt WATCH_FRAMES = 15;
}

// ================================================================================================
// RA3SlaveWatcher
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3SlaveWatcherModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "RemoveUpgrade", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SlaveWatcherModuleData, m_removeUpgrades) },
		{ "LetSlaveLive", INI::parseBool, nullptr, offsetof(RA3SlaveWatcherModuleData, m_letSlaveLive) },
		{ "ForceSameTeam", INI::parseBool, nullptr, offsetof(RA3SlaveWatcherModuleData, m_forceSameTeam) },
		{ "WatchingSpawnedSlave", INI::parseBool, nullptr, offsetof(RA3SlaveWatcherModuleData, m_watchingSpawnedSlave) },
		{ "RequiredStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SlaveWatcherModuleData, m_requiredStatus) },
		{ "ForbiddenStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SlaveWatcherModuleData, m_forbiddenStatus) },
		{ "RA3LetSlaveLive", INI::parseBool, nullptr, offsetof(RA3SlaveWatcherModuleData, m_ra3LetSlaveLive) },
		{ "RA3ShareUpgrades", INI::parseBool, nullptr, offsetof(RA3SlaveWatcherModuleData, m_ra3ShareUpgrades) },
		{ "RA3GrantUpgrade", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SlaveWatcherModuleData, m_ra3GrantUpgrades) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SlaveWatcher::RA3SlaveWatcher( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	const RA3SlaveWatcherModuleData *d = getRA3SlaveWatcherModuleData();
	const Bool poll = !d->m_letSlaveLive || d->m_forceSameTeam || d->m_watchingSpawnedSlave;
	setWakeFrame(getObject(), poll ? UPDATE_SLEEP(CHECK_FRAMES) : UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3SlaveWatcher::~RA3SlaveWatcher()
{
}

//-------------------------------------------------------------------------------------------------
RA3SlaveWatcher *RA3SlaveWatcher::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3SlaveWatcher");
	return obj ? static_cast<RA3SlaveWatcher *>(obj->findUpdateModule(key)) : nullptr;
}

static Bool ra3SlaveWatcherOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SLAVE_WATCHER_RA3_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

static void ra3SyncSlaveUpgrades( const Object *master, Object *slave )
{
	if (master == nullptr || slave == nullptr || TheRA3UpgradeCenter == nullptr)
		return;
	for (const RA3UpgradeTemplate *u : TheRA3UpgradeCenter->getAllUpgrades())
	{
		if (!u || u->getUpgradeType() != RA3_UPGRADE_TYPE_OBJECT)
			continue;
		const Bool mHas = RA3ObjectExtension::hasUpgrade(master, u);
		const Bool sHas = RA3ObjectExtension::hasUpgrade(slave, u);
		if (mHas && !sHas)
			RA3ObjectExtension::giveUpgrade(slave, u);
		else if (!mHas && sHas)
			RA3ObjectExtension::removeUpgrade(slave, u);
	}
}

//-------------------------------------------------------------------------------------------------
/// (77C980, 77CA90, E1) Red Alert 3's module knows one slave, the last, and looks at it every frame. What Uprising's has more (its fields of
/// WatchingSpawnedSlave, ForceSameTeam, ObjectStatusValidation) goes the old way: 1.12 has none of them. CSE_RA3_SLAVE_WATCHER_STEPS_OLD=1:
/// several, looked at every third frame, and one that has an upgrade its master has not loses it
Bool RA3SlaveWatcher::ownSteps() const
{
	const RA3SlaveWatcherModuleData *d = getRA3SlaveWatcherModuleData();
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SLAVE_WATCHER_STEPS_OLD");
	return ra3SlaveWatcherOn() && Sage::isRedAlert3Family() && !d->m_watchingSpawnedSlave && !d->m_forceSameTeam && d->m_requiredStatus.empty() &&
		d->m_forbiddenStatus.empty() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// (77C980, E1) while its slave lives: with ShareUpgrades, whenever the object's own upgrades are others than before, the slave has them too
/// (none is taken from it). It is gone: RemoveUpgrade off, GrantUpgrade on, the modules look again; nothing more to watch
UpdateSleepTime RA3SlaveWatcher::watchOne()
{
	if (m_slaves.empty())
		return UPDATE_SLEEP_FOREVER;
	const RA3SlaveWatcherModuleData *d = getRA3SlaveWatcherModuleData();
	Object *obj = getObject();
	Object *slave = TheGameLogic->findObjectByID(m_slaves.back());
	if (slave != nullptr && !slave->isEffectivelyDead())
	{
		const RA3UpgradeMaskType &own = RA3ObjectExtension::completedUpgrades(obj);
		if (d->m_ra3ShareUpgrades && !(m_shared == own))
		{
			m_shared = own;
			RA3ObjectExtension::giveUpgradesOf(slave, obj);
		}
		return UPDATE_SLEEP(1);
	}
	for (const AsciiString &name : d->m_removeUpgrades)
		RA3ObjectExtension::removeUpgrade(obj, TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(name) : nullptr);
	for (const AsciiString &name : d->m_ra3GrantUpgrades)
		RA3ObjectExtension::giveUpgrade(obj, TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(name) : nullptr);
	obj->updateUpgradeModules();
	m_slaves.clear();
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3SlaveWatcher::addSlave( ObjectID slave )
{
	if (ownSteps())		// (77CA90) the one before is forgotten
	{
		m_slaves.assign(1, slave);
		m_shared = RA3UpgradeMaskType();
		Object *its = TheGameLogic->findObjectByID(slave);
		if (getRA3SlaveWatcherModuleData()->m_ra3ShareUpgrades && its != nullptr)
		{
			m_shared = RA3ObjectExtension::completedUpgrades(getObject());
			RA3ObjectExtension::giveUpgradesOf(its, getObject());
		}
		setWakeFrame(getObject(), UPDATE_SLEEP(1));
		return;
	}
	if (std::find(m_slaves.begin(), m_slaves.end(), slave) == m_slaves.end())
		m_slaves.push_back(slave);
	const RA3SlaveWatcherModuleData *d = getRA3SlaveWatcherModuleData();
	if (ra3SlaveWatcherOn() && d->m_ra3ShareUpgrades)
		if (Object *s = TheGameLogic->findObjectByID(slave))
			ra3SyncSlaveUpgrades(getObject(), s);
	const Bool poll = !d->m_letSlaveLive || d->m_forceSameTeam || d->m_watchingSpawnedSlave || (ra3SlaveWatcherOn() && d->m_ra3ShareUpgrades);
	setWakeFrame(getObject(), UPDATE_SLEEP(poll ? CHECK_FRAMES : WATCH_FRAMES));
}

//-------------------------------------------------------------------------------------------------
void RA3SlaveWatcher::onDelete( void )
{
	UpdateModule::onDelete();
	const RA3SlaveWatcherModuleData *d = getRA3SlaveWatcherModuleData();
	if (ra3SlaveWatcherOn() && !d->m_ra3LetSlaveLive && TheGameLogic != nullptr)
	{
		// CustomSageEngine (rules 4, Route 1 R1-1 SLAVE_WATCHER_RA3: 0x7A29D0 SlaveWatcherBehavior_dtorBody kills watched slave with
		// DAMAGE_PENALTY (0) / DEATH_DETONATED (27) when LetSlaveLive (+17) is false, E1 + E2)
		for (ObjectID sid : m_slaves)
		{
			Object *slave = TheGameLogic->findObjectByID(sid);
			if (slave != nullptr && !slave->isEffectivelyDead())
			{
				if (RA3AttachUpdate *att = RA3AttachUpdate::of(slave))
					att->forceDetach();
				slave->kill(DAMAGE_PENALTY, DEATH_DETONATED);
			}
		}
		m_slaves.clear();
	}
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SlaveWatcher::update()
{
	if (ownSteps())
		return watchOne();
	const RA3SlaveWatcherModuleData *d = getRA3SlaveWatcherModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	if (d->m_watchingSpawnedSlave)
	{
		std::vector<ObjectID> spawned;
		RA3SpawnBehavior::slavesOf(obj, spawned);
		for (ObjectID sid : spawned)
			if (std::find(m_slaves.begin(), m_slaves.end(), sid) == m_slaves.end())
				m_slaves.push_back(sid);
	}
	Bool valid = TRUE;
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(obj, st.str()))
			valid = FALSE;
	for (const AsciiString &st : d->m_forbiddenStatus)
		if (RA3WeaponStatuses::isOn(obj, st.str()))
			valid = FALSE;
	Bool lost = FALSE;
	for (size_t i = 0; i < m_slaves.size();)
	{
		Object *slave = TheGameLogic->findObjectByID(m_slaves[i]);
		if (slave == nullptr || slave->isEffectivelyDead())
		{
			m_slaves.erase(m_slaves.begin() + i);
			lost = TRUE;
			continue;
		}
		if (!valid && !d->m_letSlaveLive)
		{
			if (RA3AttachUpdate *att = RA3AttachUpdate::of(slave))
				att->forceDetach();
			slave->kill();
			m_slaves.erase(m_slaves.begin() + i);
			lost = TRUE;
			continue;
		}
		if (d->m_forceSameTeam && obj->getTeam() != nullptr && slave->getTeam() != obj->getTeam())
			slave->setTeam(obj->getTeam());
		if (ra3SlaveWatcherOn() && d->m_ra3ShareUpgrades)
			ra3SyncSlaveUpgrades(obj, slave);
		++i;
	}
	// a slave gone: what gave it, again to be had; and 0x77C980 GrantUpgrade (+8) granted
	if (lost && TheRA3UpgradeCenter)
	{
		for (const AsciiString &name : d->m_removeUpgrades)
			if (const RA3UpgradeTemplate *up = TheRA3UpgradeCenter->findUpgrade(name))
				if (RA3ObjectExtension::hasUpgrade(obj, up))
					RA3ObjectExtension::removeUpgrade(obj, up);
		if (ra3SlaveWatcherOn())
			for (const AsciiString &name : d->m_ra3GrantUpgrades)
				if (const RA3UpgradeTemplate *up = TheRA3UpgradeCenter->findUpgrade(name))
					if (!RA3ObjectExtension::hasUpgrade(obj, up))
						RA3ObjectExtension::giveUpgrade(obj, up);
	}
	const Bool poll = !d->m_letSlaveLive || d->m_forceSameTeam || d->m_watchingSpawnedSlave || (ra3SlaveWatcherOn() && d->m_ra3ShareUpgrades && !m_slaves.empty());
	if (m_slaves.empty())
		return poll ? UPDATE_SLEEP(CHECK_FRAMES) : UPDATE_SLEEP_FOREVER;
	return UPDATE_SLEEP(poll ? CHECK_FRAMES : WATCH_FRAMES);
}

//-------------------------------------------------------------------------------------------------
void RA3SlaveWatcher::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: its slaves */
//-------------------------------------------------------------------------------------------------
void RA3SlaveWatcher::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	UnsignedShort count = (UnsignedShort)m_slaves.size();
	xfer->xferUnsignedShort( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		m_slaves.resize(count);
	for (UnsignedShort i = 0; i < count; ++i)
		xfer->xferObjectID( &m_slaves[i] );
}

//-------------------------------------------------------------------------------------------------
void RA3SlaveWatcher::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
