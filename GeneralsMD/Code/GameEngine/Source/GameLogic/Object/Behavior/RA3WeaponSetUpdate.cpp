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

// RA3WeaponSetUpdate.cpp -- Red Alert 3's WeaponSetUpdate (1:1 module).

#include "PreRTS.h"

#include "GameLogic/Module/RA3WeaponSetUpdate.h"

#include "Common/Player.h"
#include "Common/LogicSwitch.h"
#include "Common/RA3Player.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3PlayerTechManager.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameNetwork/NetworkDefs.h"
#include "GameLogic/RA3GameLogic.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"

namespace
{
const Int UPGRADE_BIT_COUNT = 5;
const WeaponSetType UPGRADE_BITS[UPGRADE_BIT_COUNT] = {
	WEAPONSET_UPGRADE_BIT0, WEAPONSET_UPGRADE_BIT1,
	WEAPONSET_UPGRADE_BIT2, WEAPONSET_UPGRADE_BIT3,
	WEAPONSET_UPGRADE_BIT4
};
const Int UPGRADE_INDEX_MASK = (1 << UPGRADE_BIT_COUNT) - 1;

void setUpgradeIndex(Object *obj, Int index)
{
	WeaponSetFlags which, on;
	for (Int b = 0; b < UPGRADE_BIT_COUNT; ++b)
	{
		which.set(UPGRADE_BITS[b]);
		if (index >> b & 1)
			on.set(UPGRADE_BITS[b]);
	}
	RA3ObjectExtension::setWeaponSetFlags(obj, which, on);
}

/// (776670, 776710, E1; C458E8, E2) the object's weapon slots ask for the upgrades themselves: the module has no part in it.
/// GGC_RA3_WEAPONSET_UPGRADES_OLD=1: it sets the index bits beside them, as before
Bool slotsAskThemselves(const Object *obj)
{
	return RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_WEAPONSET_UPGRADES_OLD")) && RA3WeaponSet::ra3NativeWeaponSlotsOn() &&
		!RA3GameObjectTemplate::of(obj->getTemplate()).getWeaponSlots().empty();
}

void parseWeaponUpgrades(INI *, void *, void *store, const void *)
{
	std::vector<RA3WeaponSetUpdateModuleData::Entry> &list =
		*static_cast<std::vector<RA3WeaponSetUpdateModuleData::Entry> *>(store);
	for (const char *tok = INI::getNextTokenOrNull(); tok; tok = INI::getNextTokenOrNull())
	{
		RA3WeaponSetUpdateModuleData::Entry e;
		e.upgradeName = tok;
		list.push_back(e);
	}
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3WeaponSetUpdateModuleData::Entry::resolveMask() const
{
	if (maskInit)
		return;
	maskInit = TRUE;
	mask.clear();
	if (upgradeName.isNotEmpty() && TheRA3UpgradeCenter != nullptr)
		if (const RA3UpgradeTemplate *ut = TheRA3UpgradeCenter->findUpgrade(upgradeName))
			mask = ut->getUpgradeMask();
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponSetUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "WeaponUpgrades", parseWeaponUpgrades, nullptr, offsetof(RA3WeaponSetUpdateModuleData, m_weaponUpgrades) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3WeaponSetUpdate::RA3WeaponSetUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	const RA3GameLogic *game = RA3GameLogic::get();
	m_runsWeapons = game != nullptr && game->weaponSetsRun() && RA3ObjectExtension::claimWeapons( getObject() );
	if ( !m_runsWeapons || !RA3ObjectExtension::looksWhenMade() )		// (79A2D0, E2: no frame)
		setWakeFrame( getObject(), m_runsWeapons ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER );
}

//-------------------------------------------------------------------------------------------------
RA3WeaponSetUpdate::~RA3WeaponSetUpdate()
{
}

//-------------------------------------------------------------------------------------------------
/// (7114B0: HELD alone; Uprising's data may name more) but in the frame its own reload begins to hold its unit
Bool RA3WeaponSetUpdate::worksWhileBusy() const
{
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( getObject() );
	return ai == nullptr || ai->ra3WeaponsWorkWhileBusy();
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponSetUpdate::testUpgradeConditions( const RA3UpgradeMaskType &keyMask ) const
{
	if (slotsAskThemselves( getObject() ))
		return FALSE;
	const RA3WeaponSetUpdateModuleData *d = getRA3WeaponSetUpdateModuleData();
	for (const RA3WeaponSetUpdateModuleData::Entry &e : d->m_weaponUpgrades)
	{
		e.resolveMask();
		if (e.mask.any() && keyMask.testForAll(e.mask))
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponSetUpdate::wouldUpgrade( const RA3UpgradeMaskType &keyMask ) const
{
	if (slotsAskThemselves( getObject() ))
		return FALSE;
	const RA3WeaponSetUpdateModuleData *d = getRA3WeaponSetUpdateModuleData();
	Int found = 0;
	for (size_t i = 0; i < d->m_weaponUpgrades.size(); ++i)
	{
		d->m_weaponUpgrades[i].resolveMask();
		if (d->m_weaponUpgrades[i].mask.any() && keyMask.testForAll(d->m_weaponUpgrades[i].mask))
			found = (Int)(i + 1);
	}
	return found > 0 && found != m_activeIndex;
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponSetUpdate::attemptUpgrade( const RA3UpgradeMaskType &keyMask )
{
	if (slotsAskThemselves( getObject() ))
		return FALSE;
	const RA3WeaponSetUpdateModuleData *d = getRA3WeaponSetUpdateModuleData();
	if (d->m_weaponUpgrades.empty())
		return FALSE;
	// Match original behavior: the latest granted upgrade wins; if m_activeIndex is still in keyMask,
	// check whether a different upgrade in keyMask was newly granted.
	Int chosen = 0;
	for (size_t i = 0; i < d->m_weaponUpgrades.size(); ++i)
	{
		d->m_weaponUpgrades[i].resolveMask();
		if (d->m_weaponUpgrades[i].mask.any() && keyMask.testForAll(d->m_weaponUpgrades[i].mask))
		{
			const Int idx = (Int)(i + 1);
			if (idx != m_activeIndex)
			{
				chosen = idx;
				break;
			}
			chosen = idx;
		}
	}
	if (chosen > 0 && chosen != m_activeIndex)
	{
		m_activeIndex = chosen;
		setUpgradeIndex(getObject(), m_activeIndex & UPGRADE_INDEX_MASK);
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponSetUpdate::resetUpgrade( const RA3UpgradeMaskType &keyMask )
{
	const RA3WeaponSetUpdateModuleData *d = getRA3WeaponSetUpdateModuleData();
	if (m_activeIndex <= 0 || (size_t)m_activeIndex > d->m_weaponUpgrades.size())
		return FALSE;
	const RA3WeaponSetUpdateModuleData::Entry &cur = d->m_weaponUpgrades[(size_t)(m_activeIndex - 1)];
	cur.resolveMask();
	if (!cur.mask.any() || !cur.mask.testForAny(keyMask))
		return FALSE;

	// Current weapon upgrade was removed: check if any other weapon upgrade is still active
	Object *obj = getObject();
	RA3UpgradeMaskType remaining = RA3ObjectExtension::completedUpgrades(obj);
	if (obj->getControllingPlayer() != nullptr && RA3Player::techManagerOf(obj->getControllingPlayer()) != nullptr)
		remaining.set(RA3Player::techManagerOf(obj->getControllingPlayer())->getCompletedUpgradeMask());
	remaining.clear(keyMask);

	Int fallback = 0;
	for (size_t i = 0; i < d->m_weaponUpgrades.size(); ++i)
	{
		d->m_weaponUpgrades[i].resolveMask();
		if (d->m_weaponUpgrades[i].mask.any() && remaining.testForAll(d->m_weaponUpgrades[i].mask))
		{
			fallback = (Int)(i + 1);
			break;
		}
	}
	m_activeIndex = fallback;
	setUpgradeIndex(obj, m_activeIndex & UPGRADE_INDEX_MASK);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponSetUpdate::forceRefreshUpgrade()
{
	if (m_activeIndex > 0)
		setUpgradeIndex(getObject(), m_activeIndex & UPGRADE_INDEX_MASK);
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponSetUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponSetUpdate::xfer( Xfer *xfer )
{
	// version 2: it is an update
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	if (version >= 2)
		UpdateModule::xfer( xfer );
	else
		BehaviorModule::xfer( xfer );
	xfer->xferInt( &m_activeIndex );
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponSetUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3WeaponSetUpdate::update()
{
	if (!m_runsWeapons)
		return UPDATE_SLEEP_FOREVER;
	Object *obj = getObject();
	// (6F7B30, 7AD200; E1) a slot does all it has to before the next begins. Only where something may fire does it matter which is first
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	// (SHOT_GOES) one asked for the last time goes now, though nothing is asked this time
	const RA3WeaponSet &weapons = RA3WeaponSet::of( obj );
	const Bool slotBySlot = ai != nullptr && ai->ra3RunsSlotBySlot() && (RA3GameLogic::get()->firesThisRound( obj ) ||
		((weapons.ra3AnyAsked() || weapons.ra3HasShotHanded()) && ai->ra3ShotsGo()));
	// (7AD200 asks 75A070 before it runs any weapon, E1)
	if (!slotBySlot && RA3AIUpdateInterface::ra3SetSyncsTargets( obj ))
	{
		RA3Weapon::ra3TargetSyncStep( obj );
		RA3Weapon::ra3ReacquireStep( obj );
		RA3WeaponSet::of( obj ).ra3ChoiceWithout( obj );
	}
	if (!slotBySlot)
		RA3WeaponSet::of( obj ).ra3RunWeapons( obj );
	if (obj->isDestroyed())
		return UPDATE_SLEEP_NONE;
	RA3GameLogic::get()->runFireRoundOf( obj, slotBySlot );
	if (!obj->isDestroyed())
		RA3ObjectExtension::lookAtWeaponsOf( obj );
	return UPDATE_SLEEP_NONE;
}
