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

#include "GameLogic/Module/RA3TechUpgrade.h"
#include "GameLogic/Module/RA3TechUpgradeReceiver.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3Pathfinder.h"	// (rules 4, E91 11-29, GD-5: RA3Pathfinder::ra3Rules4Game)
#include "Common/LogicSwitch.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace
{
static Bool ra3TechRotatedRangeLinesOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_TECH_ROTATED_RANGE_LINES_OLD");
	return (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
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
	RA3UpgradeModuleData::buildFieldParse(p);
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

RA3TechUpgrade::RA3TechUpgrade( Thing *thing, const ModuleData *moduleData ) : RA3UpgradeModule( thing, moduleData )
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

const AsciiString &RA3TechUpgrade::sourceBoneNameFor( const Object *sourceObj, const RA3UpgradeTemplate *u )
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
				RA3UpgradeMaskType activation, conflicting;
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
	RA3UpgradeMaskType activation, conflicting;
	d->m_upgradeMuxData.getUpgradeActivationMasks(activation, conflicting);
	std::vector<const RA3UpgradeTemplate *> give;
	if (TheRA3UpgradeCenter)
	{
		for (const RA3UpgradeTemplate *u : TheRA3UpgradeCenter->getAllUpgrades())
			if (u && activation.testForAny(u->getUpgradeMask()) && RA3ObjectExtension::hasUpgrade(obj, u))
				give.push_back(u);
	}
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
		for (const RA3UpgradeTemplate *u : give)
			if (u->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT && !RA3ObjectExtension::hasUpgrade(o, u))
				RA3ObjectExtension::giveUpgrade(o, u);
}

void RA3TechUpgrade::crc( Xfer *xfer )
{
	RA3UpgradeModule::crc( xfer );
}

void RA3TechUpgrade::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3UpgradeModule::xfer( xfer );
}

void RA3TechUpgrade::loadPostProcess()
{
	RA3UpgradeModule::loadPostProcess();
}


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

std::vector<const RA3UpgradeTemplate *> RA3TechUpgrade::ra3Gives() const
{
	const RA3TechUpgradeModuleData *d = getRA3TechUpgradeModuleData();
	RA3UpgradeMaskType activation, conflicting;
	d->m_upgradeMuxData.getUpgradeActivationMasks(activation, conflicting);
	std::vector<const RA3UpgradeTemplate *> give;
	if (TheRA3UpgradeCenter)
	{
		for (const RA3UpgradeTemplate *u : TheRA3UpgradeCenter->getAllUpgrades())
			if (u && u->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT && activation.testForAny(u->getUpgradeMask()) && RA3ObjectExtension::hasUpgrade(getObject(), u))
				give.push_back(u);
	}
	return give;
}

void RA3TechUpgrade::ra3HandOn(const Player *player)
{
	if (ra3TechRotatedRangeLinesOn() && cannotSource(getObject()))
		return;
	const ObjectID self = getObject()->getID();
	const std::vector<const RA3UpgradeTemplate *> give = ra3Gives();
	if (give.empty())
		return;
	for (Object *o : ra3InReach(player))
		for (const RA3UpgradeTemplate *u : give)
		{
			RA3TechUpgradeReceiver *r = RA3TechUpgradeReceiver::ra3ReceiverFor(o, u);
			if (!r || (RA3ObjectExtension::hasUpgrade(o, u) && (r->ra3SourceID() == self || !r->ra3SourceBroken())))
				continue;
			if (!RA3ObjectExtension::hasUpgrade(o, u))
				RA3ObjectExtension::giveUpgrade(o, u);
			r->ra3SetSource(self);
		}
}

void RA3TechUpgrade::ra3TakeBack(const Player *player)
{
	const ObjectID self = getObject()->getID();
	const std::vector<const RA3UpgradeTemplate *> give = ra3Gives();
	if (give.empty())
		return;
	if (ra3TechRotatedRangeLinesOn())
	{
		for (Object *o : objectsOf(player))
		{
			if (!o || o == getObject() || o->isEffectivelyDead())
				continue;
			for (const RA3UpgradeTemplate *u : give)
			{
				RA3TechUpgradeReceiver *r = RA3TechUpgradeReceiver::ra3ReceiverFor(o, u);
				if (!r || r->ra3SourceID() != self)
					continue;
				r->ra3SetSource(INVALID_ID);
				if (r->ra3FindSource())
					continue;
				if (RA3ObjectExtension::hasUpgrade(o, u))
					RA3ObjectExtension::removeUpgrade(o, u);
				if (getenv("GGC_RA3_TECH"))
					fprintf(stderr, "[ra3tech] frame %u %s %u: %s taken back (its source %u gone)\n", TheGameLogic->getFrame(),
					        o->getTemplate()->getName().str(), (unsigned)o->getID(), u->getUpgradeName().str(), (unsigned)self);
			}
		}
		return;
	}
	for (Object *o : ra3InReach(player))
		for (const RA3UpgradeTemplate *u : give)
		{
			RA3TechUpgradeReceiver *r = RA3TechUpgradeReceiver::ra3ReceiverFor(o, u);
			if (!r)
				continue;
			if (RA3ObjectExtension::hasUpgrade(o, u))
				RA3ObjectExtension::removeUpgrade(o, u);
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
			const RA3UpgradeTemplate *u = r->ra3Upgrade();
			if (u && (!RA3ObjectExtension::hasUpgrade(o, u) || r->ra3SourceBroken()))
				r->ra3FindSource();
		});
}

void RA3TechUpgrade::onDelete()
{
	RA3UpgradeModule::onDelete();
	if (RA3TechUpgradeReceiver::ra3TechSourceOn() && TheGameLogic && !TheGameLogic->isClearingGameData())
		ra3TakeBack(getObject()->getControllingPlayer());
}

void RA3TechUpgrade::onCapture( Player *oldOwner, Player *newOwner )
{
	RA3UpgradeModule::onCapture(oldOwner, newOwner);
	if (!RA3TechUpgradeReceiver::ra3TechSourceOn() || oldOwner == newOwner)
		return;
	ra3TakeBack(oldOwner);
	ra3HandOn(newOwner);
}

void RA3TechUpgrade::ra3NoteDisabled( Object *obj, DisabledType type, Bool on )
{
	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) the freeze (type 1) too
	if ((type != DISABLED_EMP && type != DISABLED_PARALYZED && !(type == DISABLED_SUBDUED && RA3ObjectExtension::freezeTypeOn())) || !obj ||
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
