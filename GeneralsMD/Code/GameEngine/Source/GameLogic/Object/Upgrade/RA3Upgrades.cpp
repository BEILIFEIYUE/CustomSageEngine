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
#include "Common/ThingFactory.h"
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
#include "GameLogic/AIPathfind.h"	// (rules 4, E91 11-29, GD-5: Pathfinder::ra3Rules4Game)
#include "Common/LogicSwitch.h"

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
void RA3AttributeModifierUpgrade::ra3UndoUpgrade()
{
	// OpenCNC (rules 4, E104 11-30, UG-4; R42C-14: 79AAF0, E1: run -> its model condition cleared, the modifier (data +0x24)
	// taken off by name (Obj_slot472OrFallback; STAND-IN our pool's remove: one layer under GGC_RA3_ATTRMOD_FOLD_OLD's new
	// way), not run). Object::removeUpgrade calls it only after a true resetUpgrade (it was run)
	if (RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(getObject()))
		pool->remove(getRA3AttributeModifierUpgradeModuleData()->m_attributeModifier);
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
void RA3StatusBitsUpgrade::ra3UndoUpgrade()
{
	// OpenCNC (rules 4, E104 11-30, UG-4; R42C-14: 79B140, E1: Mask_apply128 with 0 on StatusToSet (data +0x24), then with 1
	// on StatusToClear (+0x40); then data +8's model condition, not imported (UG-11)): the IFV's REPAIR_ALLIES_WHEN_IDLE /
	// WEAPON_UPGRADED_02 / ENABLE_TRACER_DRAW go with its passenger, the Hammer's WEAPON_UPGRADED_01 / _02 with the weapon it
	// leeched. Whoever else set them (another module, the veterancy's): cleared too, as the original
	const RA3StatusBitsUpgradeModuleData *d = getRA3StatusBitsUpgradeModuleData();
	for (const AsciiString &n : d->m_statusToSet)
		setStatus(getObject(), n, FALSE);
	for (const AsciiString &n : d->m_statusToClear)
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
static Bool ra3TechRotatedRangeLinesOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_TECH_ROTATED_RANGE_LINES_OLD");
	return (TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
	        !(v != nullptr && v[0] == '1')) ? TRUE : FALSE;
}

Bool named(const Object *obj, const std::vector<AsciiString> &names)
{
	const Bool equivOn = ra3TechRotatedRangeLinesOn();
	for (const AsciiString &n : names)
	{
		if (n.compareNoCase(obj->getTemplate()->getName()) == 0)
			return TRUE;
		if (equivOn && TheThingFactory)
			if (const ThingTemplate *nt = TheThingFactory->findTemplate(n, FALSE))
				if (obj->getTemplate()->isEquivalentTo(nt))
					return TRUE;
	}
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
		{ "FXLineBoneName", INI::parseAsciiString, nullptr, offsetof(RA3TechUpgradeModuleData, m_fxLineBoneName) },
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
	{
		if (ra3TechRotatedRangeLinesOn())
		{
			// IDA 0x0079B450: rotate delta into source building's local axes so rectangular TechUpgrade / Receiver
			// matches ProjectedBuildabilityInfo on the 45-degree RA3 build grid.
			const Real c = cosf(-from->getOrientation()), sn = sinf(-from->getOrientation());
			const Real lx = dx * c - dy * sn, ly = dx * sn + dy * c;
			return fabsf(lx) <= radius && fabsf(ly) <= radius;
		}
		return fabs(dx) <= radius && fabs(dy) <= radius;
	}
	return dx * dx + dy * dy <= radius * radius;
}

const AsciiString &RA3TechUpgrade::sourceBoneNameFor( const Object *sourceObj, const UpgradeTemplate *u )
{
	if (sourceObj != nullptr)
	{
		const AsciiString *fallback = nullptr;
		for (BehaviorModule **m = sourceObj->getBehaviorModules(); m && *m; ++m)
		{
			const RA3TechUpgrade *tu = dynamic_cast<const RA3TechUpgrade *>(*m);
			if (tu == nullptr)
				continue;
			const RA3TechUpgradeModuleData *d = tu->getRA3TechUpgradeModuleData();
			if (d->m_fxLineBoneName.isEmpty())
				continue;
			if (fallback == nullptr)
				fallback = &d->m_fxLineBoneName;
			if (u != nullptr)
			{
				UpgradeMaskType activation, conflicting;
				d->m_upgradeMuxData.getUpgradeActivationMasks(activation, conflicting);
				if (activation.testForAny(u->getUpgradeMask()))
					return d->m_fxLineBoneName;
			}
		}
		if (fallback != nullptr)
			return *fallback;
	}
	return AsciiString::TheEmptyString;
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
	// OpenCNC (rules 4, E91 11-29, GD-5 / R42C-11; 79B240, E1) handed on as the original's: to its own player's receivers within
	// its reach, each noting this as its source (ra3HandOn). GGC_RA3_DEP_TECH_SOURCE_OLD=1: to its own and its allies' objects
	// named, as before (below)
	if (RA3TechUpgradeReceiver::ra3TechSourceOn())
	{
		if (getenv("GGC_RA3_TECH"))
			fprintf(stderr, "[ra3tech] frame %u %s %u: %d upgrades handed on (sources noted)\n", TheGameLogic->getFrame(),
			        obj->getTemplate()->getName().str(), (unsigned)obj->getID(), (int)give.size());
		ra3HandOn(obj->getControllingPlayer());
		return;
	}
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
		{ "FXLineBoneName", INI::parseAsciiString, nullptr, offsetof(RA3TechUpgradeReceiverModuleData, m_fxLineBoneName) },
		{ "RadarDrawModule", INI::parseAsciiString, nullptr, offsetof(RA3TechUpgradeReceiverModuleData, m_radarDrawModule) },
		{ "RadarRotateSpeed", INI::parseReal, nullptr, offsetof(RA3TechUpgradeReceiverModuleData, m_radarRotateSpeed) },
		{ "RadarRotateOffset", INI::parseReal, nullptr, offsetof(RA3TechUpgradeReceiverModuleData, m_radarRotateOffset) },
		{ "Sources", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3TechUpgradeReceiverModuleData, m_sources) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3TechUpgradeReceiver::RA3TechUpgradeReceiver( Thing *thing, const ModuleData *moduleData ) : CreateModule( thing, moduleData )
{
	m_ra3SourceID = INVALID_ID;
}

RA3TechUpgradeReceiver::~RA3TechUpgradeReceiver()
{
}

void RA3TechUpgradeReceiver::onBuildComplete()
{
	if (!shouldDoOnBuildComplete())
		return;
	CreateModule::onBuildComplete();
	// OpenCNC (rules 4, E91 11-29, GD-5 / R42C-11; 7A01E0 -> 79B840 -> 79B450, E1) a source looked for as the original's
	// (ra3FindSource: its own player's, not EMP'd or frozen, that has it) and noted. GGC_RA3_DEP_TECH_SOURCE_OLD=1: its own or
	// its allies', finished, as before (below)
	if (ra3TechSourceOn())
	{
		ra3FindSource();
		return;
	}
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
	// (rules 4, E91 11-29, GD-5) 2: its source
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	CreateModule::xfer( xfer );
	if (version >= 2)
		xfer->xferObjectID(&m_ra3SourceID);
}

void RA3TechUpgradeReceiver::loadPostProcess()
{
	CreateModule::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, E91 11-29, GD-5 / R42C-11; 4D7C00 / 741E70 / 6F8620 / 79B450 / 79B240 / 79B360 / 79B7D0 / 7ACFD0 / 7AD0D0,
// E1; which module slot is which, E0) the Allied tech's source (claude_docs/r42_result_C.md three-(b), (continued) six-1; prodq2_1129.md)
//-------------------------------------------------------------------------------------------------
namespace
{
void collectObject(Object *obj, void *userData)
{
	static_cast<std::vector<Object *> *>(userData)->push_back(obj);
}

/// the objects of `player`, in its objects' order (the same on every machine)
std::vector<Object *> objectsOf(const Player *player)
{
	std::vector<Object *> v;
	if (player)
		player->iterateObjects(collectObject, &v);
	return v;
}

/// each of its receivers (a factory has one for each clearance)
template <class F> void eachReceiver(const Object *obj, F f)
{
	static const NameKeyType key = NAMEKEY("RA3TechUpgradeReceiver");
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			f(static_cast<RA3TechUpgradeReceiver *>(*m));
}

/// (79B450: EMP, status 141 POWERED_DOWN_EMP or 206 UNDER_FROZEN; under GGC_RA3_TECH_ROTATED_RANGE_LINES_OLD also UNDER_CONSTRUCTION / SOLD)
Bool cannotSource(const Object *src)
{
	if (ra3TechRotatedRangeLinesOn() &&
	    (src->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || src->testStatus(OBJECT_STATUS_SOLD)))
		return TRUE;
	return src->isDisabledByType(DISABLED_EMP) || RA3WeaponStatuses::isOn(src, "POWERED_DOWN_EMP") ||
	       RA3WeaponStatuses::isOn(src, "UNDER_FROZEN");
}
} // namespace

Bool RA3TechUpgradeReceiver::ra3TechSourceOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DEP_TECH_SOURCE_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

const UpgradeTemplate *RA3TechUpgradeReceiver::ra3Upgrade() const
{
	const UpgradeTemplate *u = TheUpgradeCenter ? TheUpgradeCenter->findUpgrade(getRA3TechUpgradeReceiverModuleData()->m_upgrade) : nullptr;
	return u && u->getUpgradeType() == UPGRADE_TYPE_OBJECT ? u : nullptr;
}

RA3TechUpgradeReceiver *RA3TechUpgradeReceiver::ra3ReceiverFor(const Object *obj, const UpgradeTemplate *u)
{
	RA3TechUpgradeReceiver *found = nullptr;
	if (obj && u)
		eachReceiver(obj, [&](RA3TechUpgradeReceiver *r) { if (!found && r->ra3Upgrade() == u) found = r; });
	return found;
}

Bool RA3TechUpgradeReceiver::ra3SourceBroken() const
{
	if (m_ra3SourceID == INVALID_ID)
		return TRUE;
	const Object *src = TheGameLogic->findObjectByID(m_ra3SourceID);
	if (!src || src->isEffectivelyDead())
		return TRUE;
	if (ra3TechRotatedRangeLinesOn() &&
	    (src->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || src->testStatus(OBJECT_STATUS_SOLD)))
		return TRUE;
	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) frozen (type 1) too
	return src->isDisabledByType(DISABLED_EMP) || src->isDisabledByType(DISABLED_PARALYZED) ||
		(src->isDisabledByType(DISABLED_SUBDUED) && Object::ra3FreezeTypeOn());
}

Bool RA3TechUpgradeReceiver::ra3SourceBrokenFor(const Object *obj, const UpgradeTemplate *u)
{
	if (!obj || !u || u->getUpgradeType() != UPGRADE_TYPE_OBJECT || (u->getRA3Options() & 3) == 0 || !obj->hasUpgrade(u) ||
	    !ra3TechSourceOn())
		return FALSE;
	const RA3TechUpgradeReceiver *r = ra3ReceiverFor(obj, u);
	return r && r->ra3SourceBroken();
}

void RA3TechUpgradeReceiver::collectActiveConnectionLines(std::vector<TechConnectionLine> &out)
{
	out.clear();
	if (!TheGameLogic || !ThePlayerList || !ra3TechSourceOn())
		return;
	const Bool cleanLines = ra3TechRotatedRangeLinesOn();
	// Retail RA3 1.12 IDA:
	// - TheConnectionLineManager (dword_CE1364, vtable 0x00C0A780: +0x04=0x005EEE50 deduplicated sync, +0x08=0x005EEF50 add,
	//   +0x10=0x005EEFF0 remove, +0x14=0x005F7260 -> 0x005F3D40 render validation) only registers tech lines while an
	//   endpoint is selected:
	//   * Broadcaster/sender TechUpgrade: onSelected 0x00741990 / addLinkedReceiver 0x007763B0 -> 0x00725290 checks
	//     (draw->flags+317 & 0x40) != 0 (draw->isSelected()) and adds ALL outgoing linked receiver lines; onUnselected
	//     0x006F85D0 / removeLinkedReceiver 0x00759C90 removes them.
	//   * Receiver TechUpgradeReceiver: onSelected 0x00741AB0 / setSourceID 0x0078B520 checks m_sourceID != 0 and
	//     draw->isSelected() and adds ONLY its single incoming line (m_sourceID, receiverID); onUnselected 0x006DBD80 removes it.
	//   * 0x005F3D40 skips lines if either object is missing/dead (+1137 & 1) or source is under construction (+152 & 0x4000)
	//     or sold (+144 & 0x2000).
	const char *selectOnlyOldEnv = GGC_LOGIC_ENV("GGC_RA3_TECH_LINE_SELECT_ONLY_OLD");
	const Bool selectOnly = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		!(selectOnlyOldEnv != nullptr && selectOnlyOldEnv[0] == '1');
	struct PairCollector
	{
		std::vector<TechConnectionLine> *out;
		Bool cleanLines;
		Bool selectOnly;
		static Bool endpointMakesLineVisible(const Object *src, const Object *dst, Bool selectOnlyRule)
		{
			if (!src || !dst || src->isEffectivelyDead() || dst->isEffectivelyDead())
				return FALSE;
			if (selectOnlyRule)
			{
				if (src->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || src->testStatus(OBJECT_STATUS_SOLD) ||
				    dst->testStatus(OBJECT_STATUS_SOLD))
					return FALSE;
				const Drawable *srcDraw = src->getDrawable();
				const Drawable *dstDraw = dst->getDrawable();
				const Bool srcSel = srcDraw && srcDraw->isSelected();
				const Bool dstSel = dstDraw && dstDraw->isSelected();
				if (!srcSel && !dstSel)
					return FALSE;
			}
			return TRUE;
		}
		static void visit(Object *obj, void *userData)
		{
			if (!obj || obj->isEffectivelyDead() || obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
				return;
			PairCollector *pc = static_cast<PairCollector *>(userData);
			if (pc->cleanLines)
			{
				RA3TechUpgradeReceiver *bestR = nullptr;
				const Object *bestSrc = nullptr;
				eachReceiver(obj, [&](RA3TechUpgradeReceiver *r)
				{
					const ObjectID srcID = r->ra3SourceID();
					const UpgradeTemplate *u = r->ra3Upgrade();
					if (srcID == INVALID_ID || !u || !obj->hasUpgrade(u) || r->ra3SourceBroken())
						return;
					const Object *src = TheGameLogic->findObjectByID(srcID);
					if (!endpointMakesLineVisible(src, obj, pc->selectOnly))
						return;
					bestR = r;
					bestSrc = src;
				});
				if (bestR && bestSrc)
				{
					TechConnectionLine line;
					line.sourceID = bestSrc->getID();
					line.receiverID = obj->getID();
					line.sourceBone = RA3TechUpgrade::sourceBoneNameFor(bestSrc, bestR->ra3Upgrade());
					line.receiverBone = bestR->fxLineBoneName();
					pc->out->push_back(line);
				}
				return;
			}
			eachReceiver(obj, [&](RA3TechUpgradeReceiver *r)
			{
				const ObjectID srcID = r->ra3SourceID();
				if (srcID == INVALID_ID || r->ra3SourceBroken())
					return;
				const Object *src = TheGameLogic->findObjectByID(srcID);
				if (!endpointMakesLineVisible(src, obj, pc->selectOnly))
					return;
				for (const TechConnectionLine &existing : *pc->out)
					if (existing.sourceID == srcID && existing.receiverID == obj->getID())
						return;
				TechConnectionLine line;
				line.sourceID = srcID;
				line.receiverID = obj->getID();
				line.sourceBone = RA3TechUpgrade::sourceBoneNameFor(src, r->ra3Upgrade());
				line.receiverBone = r->fxLineBoneName();
				pc->out->push_back(line);
			});
		}
	};
	PairCollector pc = { &out, cleanLines, selectOnly };
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		if (Player *p = ThePlayerList->getNthPlayer(i))
			p->iterateObjects(PairCollector::visit, &pc);
}

Bool RA3TechUpgradeReceiver::stepRadarForDrawModule( const Object *obj, const char *drawModuleTag, AsciiString &outBone, Real &outAngle )
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_TECH_RADAR_TURN_OLD");
	if (!obj || !drawModuleTag || !drawModuleTag[0] || !TheGlobalData || !TheGlobalData->m_ra3Only ||
	    !Pathfinder::ra3Rules4Game() || !TheGameLogic || (v != nullptr && v[0] == '1'))
		return FALSE;

	RA3TechUpgradeReceiver *holder = nullptr;
	RA3TechUpgradeReceiver *active = nullptr;
	const Object *activeSrc = nullptr;
	eachReceiver(obj, [&](RA3TechUpgradeReceiver *r)
	{
		const RA3TechUpgradeReceiverModuleData *d = r->getRA3TechUpgradeReceiverModuleData();
		if (d->m_radarDrawModule.isEmpty() || d->m_fxLineBoneName.isEmpty() ||
		    _stricmp(d->m_radarDrawModule.str(), drawModuleTag) != 0)
			return;
		if (!holder)
			holder = r;
		if (!active && r->ra3SourceID() != INVALID_ID && !r->ra3SourceBroken())
		{
			if (const Object *src = TheGameLogic->findObjectByID(r->ra3SourceID()))
				if (!src->isEffectivelyDead())
				{
					active = r;
					activeSrc = src;
				}
		}
	});
	if (!holder)
		return FALSE;

	const RA3TechUpgradeReceiverModuleData *d = (active ? active : holder)->getRA3TechUpgradeReceiverModuleData();
	outBone = d->m_fxLineBoneName;
	if (!activeSrc)
	{
		if (holder->m_radarStepFrame == 0)
			return FALSE;
		outAngle = holder->m_radarAngle;
		return TRUE;
	}

	// Retail 1.12 TechUpgradeReceiver::update (0x00741BA0): step FX_RADAR bone Z-rotation toward active tech source
	const UnsignedInt now = TheGameLogic->getFrame();
	if (holder->m_radarTrackID != activeSrc->getID())
	{
		holder->m_radarTrackID = activeSrc->getID();
		holder->m_radarPrevSign = 0.0f;
	}
	if (holder->m_radarStepFrame != now)
	{
		holder->m_radarStepFrame = now;
		const Coord3D *myPos = obj->getPosition();
		const Coord3D *srcPos = activeSrc->getPosition();
		const Real dx = srcPos->x - myPos->x;
		const Real dy = srcPos->y - myPos->y;
		const Real dz = srcPos->z - myPos->z;
		const Real lenSq = dx * dx + dy * dy + dz * dz;
		if (lenSq > 1e-6f)
		{
			const Real invLen = 1.0f / sqrtf(lenSq);
			const Real nx = dx * invLen;
			const Real ny = dy * invLen;
			const Real testAngle = d->m_radarRotateOffset + holder->m_radarAngle;
			const Real dot = -nx * sinf(testAngle) + ny * cosf(testAngle);
			const Real prev = holder->m_radarPrevSign;
			const Bool crossed = (prev < 0.0f && dot > 0.0f) || (prev > 0.0f && dot < 0.0f);
			if (!crossed)
			{
				if (dot < 0.0f)
				{
					holder->m_radarAngle += d->m_radarRotateSpeed;
					holder->m_radarPrevSign = -1.0f;
				}
				else
				{
					holder->m_radarAngle -= d->m_radarRotateSpeed;
					holder->m_radarPrevSign = 1.0f;
				}
			}
		}
	}
	outAngle = holder->m_radarAngle;
	return TRUE;
}

Bool RA3TechUpgradeReceiver::ra3FindSource()
{
	const RA3TechUpgradeReceiverModuleData *d = getRA3TechUpgradeReceiverModuleData();
	Object *obj = getObject();
	const UpgradeTemplate *u = ra3Upgrade();
	if (!u)
		return FALSE;
	const Bool rotatedOn = ra3TechRotatedRangeLinesOn();
	if (rotatedOn)
	{
		Object *bestSrc = nullptr;
		Real bestDistSq = 1e30f;
		for (Object *src : objectsOf(obj->getControllingPlayer()))
		{
			if (src == obj || src->isEffectivelyDead() || !named(src, d->m_sources) || cannotSource(src) || !src->hasUpgrade(u) ||
			    !RA3TechUpgrade::within(src, *obj->getPosition(), d->m_radius, d->m_rectangular))
				continue;
			const Real dx = src->getPosition()->x - obj->getPosition()->x;
			const Real dy = src->getPosition()->y - obj->getPosition()->y;
			const Real dsq = dx * dx + dy * dy;
			if (!bestSrc || dsq < bestDistSq)
			{
				bestSrc = src;
				bestDistSq = dsq;
			}
		}
		if (!bestSrc)
			return FALSE;
		if (!obj->hasUpgrade(u))
			obj->giveUpgrade(u);
		m_ra3SourceID = bestSrc->getID();
		if (getenv("GGC_RA3_TECH"))
			fprintf(stderr, "[ra3tech] frame %u %s %u: %s, source %s %u\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
			        (unsigned)obj->getID(), u->getUpgradeName().str(), bestSrc->getTemplate()->getName().str(), (unsigned)bestSrc->getID());
		return TRUE;
	}
	for (Object *src : objectsOf(obj->getControllingPlayer()))
	{
		if (src == obj || src->isEffectivelyDead() || !named(src, d->m_sources) || cannotSource(src) || !src->hasUpgrade(u) ||
		    !RA3TechUpgrade::within(obj, *src->getPosition(), d->m_radius, d->m_rectangular))
			continue;
		if (!obj->hasUpgrade(u))
			obj->giveUpgrade(u);
		m_ra3SourceID = src->getID();
		if (getenv("GGC_RA3_TECH"))
			fprintf(stderr, "[ra3tech] frame %u %s %u: %s, source %s %u\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
			        (unsigned)obj->getID(), u->getUpgradeName().str(), src->getTemplate()->getName().str(), (unsigned)src->getID());
		return TRUE;
	}
	return FALSE;
}

void RA3TechUpgradeReceiver::onCapture( Player *oldOwner, Player *newOwner )
{
	if (!ra3TechSourceOn() || oldOwner == newOwner)
		return;
	const UpgradeTemplate *u = ra3Upgrade();
	m_ra3SourceID = INVALID_ID;
	if (u && getObject()->hasUpgrade(u))
		getObject()->removeUpgrade(u);
	ra3FindSource();
}

std::vector<Object *> RA3TechUpgrade::ra3InReach(const Player *player) const
{
	const RA3TechUpgradeModuleData *d = getRA3TechUpgradeModuleData();
	const Object *obj = getObject();
	std::vector<Object *> v;
	for (Object *o : objectsOf(player))
		if (o != obj && !o->isEffectivelyDead() && named(o, d->m_objects) && within(obj, *o->getPosition(), d->m_radius, d->m_rectangular))
			v.push_back(o);
	return v;
}

std::vector<const UpgradeTemplate *> RA3TechUpgrade::ra3Gives() const
{
	const RA3TechUpgradeModuleData *d = getRA3TechUpgradeModuleData();
	UpgradeMaskType activation, conflicting;
	d->m_upgradeMuxData.getUpgradeActivationMasks(activation, conflicting);
	std::vector<const UpgradeTemplate *> give;
	for (const UpgradeTemplate *u = TheUpgradeCenter->firstUpgradeTemplate(); u; u = u->friend_getNext())
		if (u->getUpgradeType() == UPGRADE_TYPE_OBJECT && activation.testForAny(u->getUpgradeMask()) && getObject()->hasUpgrade(u))
			give.push_back(u);
	return give;
}

void RA3TechUpgrade::ra3HandOn(const Player *player)
{
	if (ra3TechRotatedRangeLinesOn() && cannotSource(getObject()))
		return;
	const ObjectID self = getObject()->getID();
	const std::vector<const UpgradeTemplate *> give = ra3Gives();
	if (give.empty())
		return;
	for (Object *o : ra3InReach(player))
		for (const UpgradeTemplate *u : give)
		{
			RA3TechUpgradeReceiver *r = RA3TechUpgradeReceiver::ra3ReceiverFor(o, u);
			if (!r || (o->hasUpgrade(u) && (r->ra3SourceID() == self || !r->ra3SourceBroken())))
				continue;
			if (!o->hasUpgrade(u))
				o->giveUpgrade(u);
			r->ra3SetSource(self);
		}
}

void RA3TechUpgrade::ra3TakeBack(const Player *player)
{
	const ObjectID self = getObject()->getID();
	const std::vector<const UpgradeTemplate *> give = ra3Gives();
	if (give.empty())
		return;
	if (ra3TechRotatedRangeLinesOn())
	{
		for (Object *o : objectsOf(player))
		{
			if (!o || o == getObject() || o->isEffectivelyDead())
				continue;
			for (const UpgradeTemplate *u : give)
			{
				RA3TechUpgradeReceiver *r = RA3TechUpgradeReceiver::ra3ReceiverFor(o, u);
				if (!r || r->ra3SourceID() != self)
					continue;
				r->ra3SetSource(INVALID_ID);
				if (r->ra3FindSource())
					continue;
				if (o->hasUpgrade(u))
					o->removeUpgrade(u);
				if (getenv("GGC_RA3_TECH"))
					fprintf(stderr, "[ra3tech] frame %u %s %u: %s taken back (its source %u gone)\n", TheGameLogic->getFrame(),
					        o->getTemplate()->getName().str(), (unsigned)o->getID(), u->getUpgradeName().str(), (unsigned)self);
			}
		}
		return;
	}
	for (Object *o : ra3InReach(player))
		for (const UpgradeTemplate *u : give)
		{
			RA3TechUpgradeReceiver *r = RA3TechUpgradeReceiver::ra3ReceiverFor(o, u);
			if (!r)
				continue;
			if (o->hasUpgrade(u))
				o->removeUpgrade(u);
			if (r->ra3SourceID() == self)
				r->ra3SetSource(INVALID_ID);
			if (getenv("GGC_RA3_TECH"))
				fprintf(stderr, "[ra3tech] frame %u %s %u: %s taken back (its source %u gone)\n", TheGameLogic->getFrame(),
				        o->getTemplate()->getName().str(), (unsigned)o->getID(), u->getUpgradeName().str(), (unsigned)self);
		}
}

void RA3TechUpgrade::ra3SourceWell()
{
	for (Object *o : ra3InReach(getObject()->getControllingPlayer()))
		eachReceiver(o, [&](RA3TechUpgradeReceiver *r)
		{
			const UpgradeTemplate *u = r->ra3Upgrade();
			if (u && (!o->hasUpgrade(u) || r->ra3SourceBroken()))
				r->ra3FindSource();
		});
}

void RA3TechUpgrade::onDelete()
{
	UpgradeModule::onDelete();
	if (RA3TechUpgradeReceiver::ra3TechSourceOn() && TheGameLogic && !TheGameLogic->isClearingGameData())
		ra3TakeBack(getObject()->getControllingPlayer());
}

void RA3TechUpgrade::onCapture( Player *oldOwner, Player *newOwner )
{
	UpgradeModule::onCapture(oldOwner, newOwner);
	if (!RA3TechUpgradeReceiver::ra3TechSourceOn() || oldOwner == newOwner)
		return;
	ra3TakeBack(oldOwner);
	ra3HandOn(newOwner);
}

void RA3TechUpgrade::ra3NoteDisabled( Object *obj, DisabledType type, Bool on )
{
	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) the freeze (type 1) too
	if ((type != DISABLED_EMP && type != DISABLED_PARALYZED && !(type == DISABLED_SUBDUED && Object::ra3FreezeTypeOn())) || !obj ||
		!RA3TechUpgradeReceiver::ra3TechSourceOn())
		return;
	static const NameKeyType key = NAMEKEY("RA3TechUpgrade");
	Bool source = FALSE;
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
		{
			source = TRUE;
			if (!on)
				static_cast<RA3TechUpgrade *>(*m)->ra3SourceWell();
		}
	if (!source || !on)
		return;
	const ObjectID id = obj->getID();
	for (Object *o : objectsOf(obj->getControllingPlayer()))
		eachReceiver(o, [&](RA3TechUpgradeReceiver *r)
		{
			if (r->ra3SourceID() == id)
				r->ra3FindSource();
		});
	if (getenv("GGC_RA3_TECH"))
		fprintf(stderr, "[ra3tech] frame %u %s %u: a source %s\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
		        (unsigned)obj->getID(), on ? "broken" : "well");
}
