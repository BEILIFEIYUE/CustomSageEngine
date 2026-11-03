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

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "Common/Xfer.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
#include "GameLogic/Module/RA3Upgrades.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/GameLogic.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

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
	// (R5.9) for its weapons (RA3WeaponStatuses), and the engine's status of that name if it has one
	RA3WeaponStatuses::set(obj, name.str(), on);
	const Int status = ObjectStatusMaskType::getSingleBitFromName(name.str());
	if (RA3WeaponStatuses::mirrorsToEngine(status))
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

//-------------------------------------------------------------------------------------------------
// (R6.5) RA3TechUpgrade, RA3TechUpgradeReceiver
//-------------------------------------------------------------------------------------------------
namespace
{
Bool named(const Object *obj, const std::vector<AsciiString> &names)
{
	for (const AsciiString &n : names)
		if (n.compareNoCase(obj->getTemplate()->getName()) == 0)
			return TRUE;
	return FALSE;
}

struct TechQuery
{
	const Object *from;
	const std::vector<AsciiString> *names;
	Real radius;
	Bool rectangular;
	std::vector<Object *> found;
};

void findTech(Object *obj, void *userData)
{
	TechQuery *q = static_cast<TechQuery *>(userData);
	if (obj == q->from || obj->isEffectivelyDead() || !named(obj, *q->names))
		return;
	if (RA3TechUpgrade::within(q->from, *obj->getPosition(), q->radius, q->rectangular))
		q->found.push_back(obj);
}

/// those named, its own and its allies' (in the players' order: the same on every machine), within reach of it
std::vector<Object *> techNear(const Object *from, const std::vector<AsciiString> &names, Real radius, Bool rectangular)
{
	TechQuery q = {from, &names, radius, rectangular, {}};
	const Player *mine = from->getControllingPlayer();
	if (!mine || !ThePlayerList)
		return q.found;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (p && (p == mine || mine->getRelationship(p->getDefaultTeam()) == ALLIES))
			p->iterateObjects(findTech, &q);
	}
	return q.found;
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3TechUpgradeModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpgradeModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3TechUpgradeModuleData, m_radius) },
		{ "Rectangular", INI::parseBool, nullptr, offsetof(RA3TechUpgradeModuleData, m_rectangular) },
		{ "Objects", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3TechUpgradeModuleData, m_objects) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3TechUpgrade::RA3TechUpgrade( Thing *thing, const ModuleData *moduleData ) : UpgradeModule( thing, moduleData )
{
}

RA3TechUpgrade::~RA3TechUpgrade()
{
}

Bool RA3TechUpgrade::within(const Object *from, const Coord3D &pos, Real radius, Bool rectangular)
{
	const Real dx = pos.x - from->getPosition()->x, dy = pos.y - from->getPosition()->y;
	if (rectangular)
		return fabs(dx) <= radius && fabs(dy) <= radius;
	return dx * dx + dy * dy <= radius * radius;
}

void RA3TechUpgrade::upgradeImplementation()
{
	const RA3TechUpgradeModuleData *d = getRA3TechUpgradeModuleData();
	const Object *obj = getObject();
	// (the upgrades that started it, those of its activation mask: what it hands on)
	UpgradeMaskType activation, conflicting;
	d->m_upgradeMuxData.getUpgradeActivationMasks(activation, conflicting);
	std::vector<const UpgradeTemplate *> give;
	for (const UpgradeTemplate *u = TheUpgradeCenter->firstUpgradeTemplate(); u; u = u->friend_getNext())
		if (activation.testForAny(u->getUpgradeMask()) && obj->hasUpgrade(u))
			give.push_back(u);
	const std::vector<Object *> targets = techNear(obj, d->m_objects, d->m_radius, d->m_rectangular);
	if (getenv("GGC_RA3_TECH"))
		fprintf(stderr, "[ra3tech] frame %u %s: %d upgrades to %d objects\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
		        (int)give.size(), (int)targets.size());
	for (Object *o : targets)
		for (const UpgradeTemplate *u : give)
			if (u->getUpgradeType() == UPGRADE_TYPE_OBJECT && !o->hasUpgrade(u))
				o->giveUpgrade(u);
}

void RA3TechUpgrade::crc( Xfer *xfer )
{
	UpgradeModule::crc( xfer );
}

void RA3TechUpgrade::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpgradeModule::xfer( xfer );
}

void RA3TechUpgrade::loadPostProcess()
{
	UpgradeModule::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
void RA3TechUpgradeReceiverModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Upgrade", INI::parseAsciiString, nullptr, offsetof(RA3TechUpgradeReceiverModuleData, m_upgrade) },
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3TechUpgradeReceiverModuleData, m_radius) },
		{ "Rectangular", INI::parseBool, nullptr, offsetof(RA3TechUpgradeReceiverModuleData, m_rectangular) },
		{ "Sources", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3TechUpgradeReceiverModuleData, m_sources) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3TechUpgradeReceiver::RA3TechUpgradeReceiver( Thing *thing, const ModuleData *moduleData ) : CreateModule( thing, moduleData )
{
}

RA3TechUpgradeReceiver::~RA3TechUpgradeReceiver()
{
}

void RA3TechUpgradeReceiver::onBuildComplete()
{
	if (!shouldDoOnBuildComplete())
		return;
	CreateModule::onBuildComplete();
	const RA3TechUpgradeReceiverModuleData *d = getRA3TechUpgradeReceiverModuleData();
	Object *obj = getObject();
	const UpgradeTemplate *u = TheUpgradeCenter->findUpgrade(d->m_upgrade);
	if (!u || u->getUpgradeType() != UPGRADE_TYPE_OBJECT || obj->hasUpgrade(u))
		return;
	// (a source that has it, near enough: within its reach of the source)
	for (const Object *src : techNear(obj, d->m_sources, d->m_radius, d->m_rectangular))
		if (src->hasUpgrade(u) && !src->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		{
			obj->giveUpgrade(u);
			return;
		}
}

void RA3TechUpgradeReceiver::crc( Xfer *xfer )
{
	CreateModule::crc( xfer );
}

void RA3TechUpgradeReceiver::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	CreateModule::xfer( xfer );
}

void RA3TechUpgradeReceiver::loadPostProcess()
{
	CreateModule::loadPostProcess();
}
