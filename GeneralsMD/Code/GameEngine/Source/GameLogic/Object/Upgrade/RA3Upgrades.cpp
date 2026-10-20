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


// RA3Upgrades.cpp -- Red Alert 3's LevelUpUpgrade and AttributeModifierUpgrade (RA3Upgrades.h, R5.7)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Xfer.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
#include "GameLogic/Module/RA3Upgrades.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3LevelUpUpgradeModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpgradeModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "LevelsToGain", INI::parseInt, nullptr, offsetof(RA3LevelUpUpgradeModuleData, m_levelsToGain) },
		{ "LevelCap", INI::parseInt, nullptr, offsetof(RA3LevelUpUpgradeModuleData, m_levelCap) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3LevelUpUpgrade::RA3LevelUpUpgrade( Thing *thing, const ModuleData *moduleData ) : UpgradeModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3LevelUpUpgrade::~RA3LevelUpUpgrade()
{
}

//-------------------------------------------------------------------------------------------------
void RA3LevelUpUpgrade::upgradeImplementation()
{
	// done before the levels come: a level change runs the upgrade modules again (Object::onVeterancyLevelChanged),
	// and this one would gain its levels once more
	setUpgradeExecuted(true);
	const RA3LevelUpUpgradeModuleData *d = getRA3LevelUpUpgradeModuleData();
	ExperienceTracker *xp = getObject()->getExperienceTracker();
	if (!xp || !xp->isTrainable())
		return;
	// Red Alert 3's rank is the engine's level + 1
	const Int rank = (Int)xp->getVeterancyLevel() + 1;
	Int levels = d->m_levelsToGain;
	if (rank + levels > d->m_levelCap)
		levels = d->m_levelCap - rank;
	if (levels > 0)
		xp->gainExpForLevel(levels, FALSE);
}

//-------------------------------------------------------------------------------------------------
void RA3LevelUpUpgrade::crc( Xfer *xfer )
{
	UpgradeModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3LevelUpUpgrade::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpgradeModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3LevelUpUpgrade::loadPostProcess()
{
	UpgradeModule::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierUpgradeModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpgradeModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "AttributeModifier", INI::parseAsciiString, nullptr, offsetof(RA3AttributeModifierUpgradeModuleData, m_attributeModifier) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3AttributeModifierUpgrade::RA3AttributeModifierUpgrade( Thing *thing, const ModuleData *moduleData ) : UpgradeModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3AttributeModifierUpgrade::~RA3AttributeModifierUpgrade()
{
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierUpgrade::upgradeImplementation()
{
	if (RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(getObject()))
		pool->add(getRA3AttributeModifierUpgradeModuleData()->m_attributeModifier);
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierUpgrade::crc( Xfer *xfer )
{
	UpgradeModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierUpgrade::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpgradeModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierUpgrade::loadPostProcess()
{
	UpgradeModule::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
void RA3StatusBitsUpgradeModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpgradeModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "StatusToSet", INI::parseAsciiStringVector, nullptr, offsetof(RA3StatusBitsUpgradeModuleData, m_statusToSet) },
		{ "StatusToClear", INI::parseAsciiStringVector, nullptr, offsetof(RA3StatusBitsUpgradeModuleData, m_statusToClear) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3StatusBitsUpgrade::RA3StatusBitsUpgrade( Thing *thing, const ModuleData *moduleData ) : UpgradeModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3StatusBitsUpgrade::~RA3StatusBitsUpgrade()
{
}

//-------------------------------------------------------------------------------------------------
void RA3StatusBitsUpgrade::setStatus(Object *obj, const AsciiString &name, Bool on)
{
	AsciiString flagName("RA3_");
	flagName.concat(name);
	const Int flag = WeaponSetFlags::getSingleBitFromName(flagName.str());
	if (flag >= 0)
	{
		obj->setRA3WeaponSetFlag((WeaponSetType)flag, on);
		return;
	}
	const Int status = ObjectStatusMaskType::getSingleBitFromName(name.str());
	if (status >= 0)
		obj->setStatus(MAKE_OBJECT_STATUS_MASK((ObjectStatusTypes)status), on);
}

//-------------------------------------------------------------------------------------------------
void RA3StatusBitsUpgrade::upgradeImplementation()
{
	const RA3StatusBitsUpgradeModuleData *d = getRA3StatusBitsUpgradeModuleData();
	for (const AsciiString &n : d->m_statusToClear)
		setStatus(getObject(), n, FALSE);
	for (const AsciiString &n : d->m_statusToSet)
		setStatus(getObject(), n, TRUE);
}

//-------------------------------------------------------------------------------------------------
void RA3StatusBitsUpgrade::crc( Xfer *xfer )
{
	UpgradeModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3StatusBitsUpgrade::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpgradeModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3StatusBitsUpgrade::loadPostProcess()
{
	UpgradeModule::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponSetUpgradeModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpgradeModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Index", INI::parseInt, nullptr, offsetof(RA3WeaponSetUpgradeModuleData, m_index) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3WeaponSetUpgrade::RA3WeaponSetUpgrade( Thing *thing, const ModuleData *moduleData ) : UpgradeModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3WeaponSetUpgrade::~RA3WeaponSetUpgrade()
{
}

namespace
{
const Int UPGRADE_BIT_COUNT = 5;
const WeaponSetType UPGRADE_BITS[UPGRADE_BIT_COUNT] = {WEAPONSET_RA3_UPGRADE_BIT0, WEAPONSET_RA3_UPGRADE_BIT1,
                                                      WEAPONSET_RA3_UPGRADE_BIT2, WEAPONSET_RA3_UPGRADE_BIT3,
                                                      WEAPONSET_RA3_UPGRADE_BIT4};
const Int UPGRADE_INDEX_MASK = (1 << UPGRADE_BIT_COUNT) - 1;

Int upgradeIndexOn(const Object *obj)
{
	Int index = 0;
	for (Int b = 0; b < UPGRADE_BIT_COUNT; ++b)
		if (obj->getWeaponSetFlags().test(UPGRADE_BITS[b]))
			index |= 1 << b;
	return index;
}

void setUpgradeIndex(Object *obj, Int index)
{
	WeaponSetFlags which, on;
	for (Int b = 0; b < UPGRADE_BIT_COUNT; ++b)
	{
		which.set(UPGRADE_BITS[b]);
		if (index >> b & 1)
			on.set(UPGRADE_BITS[b]);
	}
	obj->setRA3WeaponSetFlags(which, on);
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3WeaponSetUpgrade::upgradeImplementation()
{
	setUpgradeIndex(getObject(), getRA3WeaponSetUpgradeModuleData()->m_index & UPGRADE_INDEX_MASK);
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponSetUpgrade::resetUpgrade( const UpgradeMaskType& keyMask )
{
	if (!UpgradeModule::resetUpgrade(keyMask))
		return FALSE;
	if (upgradeIndexOn(getObject()) == (getRA3WeaponSetUpgradeModuleData()->m_index & UPGRADE_INDEX_MASK))
		setUpgradeIndex(getObject(), 0);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponSetUpgrade::crc( Xfer *xfer )
{
	UpgradeModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponSetUpgrade::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpgradeModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponSetUpgrade::loadPostProcess()
{
	UpgradeModule::loadPostProcess();
}
