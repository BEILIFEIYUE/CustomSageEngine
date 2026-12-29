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
#include "Common/RA3Game.h"
#include "Common/RA3Player.h"
#include "Common/SageGame.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3Pathfinder.h"	// (rules 4, E91 11-29, GD-5: RA3Pathfinder::ra3Rules4Game)
#include "Common/LogicSwitch.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include <cmath>
#include <algorithm>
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
} // namespace

namespace
{
Bool isOneOf(const Object *obj, const std::vector<AsciiString> &things)
{
	const ThingTemplate *its = obj->getTemplate();
	return std::any_of(things.begin(), things.end(), [its](const AsciiString &name)
	{
		const ThingTemplate *thing = its->getName().compareNoCase(name) != 0 ? TheThingFactory->findTemplate(name, FALSE) : its;
		return thing == its || (thing != nullptr && its->isEquivalentTo(thing));
	});
}
} // namespace

//-------------------------------------------------------------------------------------------------
/// Red Alert 3's own steps (79B240, 79B360, 79B450, 7ACF20, 7ACF50, 7ACFD0, 7AD0D0). GGC_RA3_TECH_STEPS_OLD=1, one of the older switches,
/// Command & Conquer 3 and Kane's Wrath: RA3TechUpgradeOld.inl, RA3TechUpgradeReceiverOld.inl
Bool RA3TechUpgrade::ownSteps()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TECH_STEPS_OLD");
	return Sage::isRedAlert3Family() && RA3TechUpgradeReceiver::ra3TechSourceOn() && ra3TechRotatedRangeLinesOn() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// (78B1D1, 79B52F -> 4D5400, 6DE540, E1; Uprising 4DBCE0, 7A0520, 7A0631, E1 + E2) between players only his own. In a mission nobody asks whose it is
/// but the ObjectFilter, and the data's eight all say ALLIES (4D93C0: himself too): an ally's as well. GGC_RA3_TECH_ALLY_OLD=1 / GGC_RA3_TECH_ALLIES_OLD=1: only his own
static Bool techServes(const Object *obj, const Player *of)
{
	const Player *its = obj->getControllingPlayer();
	if (its == of)
		return TRUE;
	if (its == nullptr || of == nullptr || !Sage::isRedAlert3Family() ||
	    !(TheGameLogic->isInSinglePlayerGame() || RA3Game::isTestMission()) ||
	    !RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_TECH_ALLY_OLD")) ||
	    !RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_TECH_ALLIES_OLD")))
		return FALSE;
	return of->getRelationship(obj->getTeam()) == ALLIES;
}

//-------------------------------------------------------------------------------------------------
/// (78B0C0, 79B450, E1) those of a player's within its reach, its ObjectFilter's (the data's: Rule ANY and the things it names): a ball about it, about the square's corners when it is
/// RECTANGULAR; of those the ones inside the square, which turns with it
std::vector<Object *> RA3TechUpgrade::reach(const Object *from, const Player *of, const std::vector<AsciiString> &things, Real radius, Bool rectangular, IterOrderType order)
{
	std::vector<Object *> in;
	const Real ball = rectangular ? sqrtf(radius * radius + radius * radius) : radius;
	// TECH_REACH (78B0C0, 79B450; 9946B0, E1): the living whose circle comes that near on the ground, however high they are, with their middle no
	// farther than the radius along either axis: the map's, or its own when it is RECTANGULAR. Before (=1): by their middle, in a ball
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TECH_REACH_OLD");
	if (Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1'))
	{
		SimpleObjectIterator *about = ThePartitionManager->iterateObjectsInRange(from->getPosition(), ball, FROM_BOUNDINGSPHERE_2D, nullptr, order);
		MemoryPoolObjectHolder held(about);
		for (Object *o = about->first(); o != nullptr; o = about->next())
		{
			if (o == from || o->isEffectivelyDead() || !techServes(o, of) || !isOneOf(o, things))
				continue;
			const Coord3D &at = *o->getPosition(), &middle = *from->getPosition();
			const Real reaches = ball + o->getGeometryInfo().getBoundingCircleRadius();
			const Bool near2 = sqr(at.x - middle.x) + sqr(at.y - middle.y) <= sqr(reaches);
			if (near2 && (rectangular ? within(from, at, radius, TRUE) : fabs(at.x - middle.x) <= radius && fabs(at.y - middle.y) <= radius))
				in.push_back(o);
		}
		return in;
	}
	SimpleObjectIterator *near3 = ThePartitionManager->iterateObjectsInRange(from->getPosition(), ball, FROM_CENTER_3D, nullptr, order);
	MemoryPoolObjectHolder hold(near3);
	for (Object *o = near3->first(); o != nullptr; o = near3->next())
		if (o != from && o->getControllingPlayer() == of && within(from, *o->getPosition(), radius, rectangular) && isOneOf(o, things))
			in.push_back(o);
	return in;
}

//-------------------------------------------------------------------------------------------------
/// the first of its TriggeredBy: what it hands on
const RA3UpgradeTemplate *RA3TechUpgrade::handsOn() const
{
	const RA3UpgradeMuxData &d = getRA3TechUpgradeModuleData()->m_upgradeMuxData;
	RA3UpgradeMaskType start, conflict;
	d.getUpgradeActivationMasks(start, conflict);
	return d.m_triggerUpgradeNames.empty() || TheRA3UpgradeCenter == nullptr ? nullptr : TheRA3UpgradeCenter->findUpgrade(d.m_triggerUpgradeNames.front());
}

//-------------------------------------------------------------------------------------------------
/// f( its object, the receiver, the upgrade ) for each receiver of what it hands on, of a player's, within its reach, the nearest first
template <class F> void RA3TechUpgrade::eachInReach(const Player *of, F f) const
{
	const RA3TechUpgradeModuleData *d = getRA3TechUpgradeModuleData();
	const RA3UpgradeTemplate *upgrade = handsOn();
	if (upgrade != nullptr)
		for (Object *o : reach(getObject(), of, d->m_objects, d->m_radius, d->m_rectangular, ITER_SORTED_NEAR_TO_FAR))
			if (RA3TechUpgradeReceiver *its = RA3TechUpgradeReceiver::ra3ReceiverFor(o, upgrade))
				f(o, its, upgrade);
}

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

//-------------------------------------------------------------------------------------------------
/// (7ACFB0, E1)
void RA3TechUpgrade::upgradeImplementation()
{
	if (ownSteps())
		ra3HandOn(getObject()->getControllingPlayer());
	else
		upgradeImplementationOld();
}

void RA3TechUpgrade::crc( Xfer *xfer )
{
	RA3UpgradeModule::crc( xfer );
}

/// (6F8130, E1) its version, and what every upgrade module saves
void RA3TechUpgrade::xfer( Xfer *xfer ) { xferPlain(xfer); }

void RA3TechUpgrade::loadPostProcess()
{
	RA3UpgradeModule::loadPostProcess();
}



//-------------------------------------------------------------------------------------------------
/// (79B240, E1) to each that has not got it, or whose source is another and broken; this is its source from now on
void RA3TechUpgrade::ra3HandOn(const Player *player)
{
	if (!ownSteps())
	{
		ra3HandOnOld(player);
		return;
	}
	const ObjectID self = getObject()->getID();
	eachInReach(player, [self, this](Object *o, RA3TechUpgradeReceiver *its, const RA3UpgradeTemplate *upgrade)
	{
		const Bool served = its->ra3SourceID() == self || !its->ra3SourceBroken();
		if (served && RA3ObjectExtension::hasUpgrade(o, upgrade))
			return;
		RA3ObjectExtension::giveUpgrade(o, upgrade);
		its->ra3SetSource(self);
		if (std::find(m_handedTo.begin(), m_handedTo.end(), o->getID()) == m_handedTo.end())
			m_handedTo.push_back(o->getID());
	});
}

//-------------------------------------------------------------------------------------------------
/// (79B360, E1) each loses it, looks for another source as it does (its undoing, 7AD1B0), and is not this one's any more. (Whether the original
/// can find the one that is going once more is not known: ours does not)
void RA3TechUpgrade::ra3TakeBack(const Player *player)
{
	if (!ownSteps())
	{
		ra3TakeBackOld(player);
		return;
	}
	const Object *us = getObject();
	eachInReach(player, [us](Object *o, RA3TechUpgradeReceiver *its, const RA3UpgradeTemplate *upgrade)
	{
		if (RA3ObjectExtension::hasUpgrade(o, upgrade))
		{
			RA3ObjectExtension::removeUpgrade(o, upgrade);
			its->ra3FindSource(us);
		}
		if (its->ra3SourceID() == us->getID())
			its->ra3SetSource(INVALID_ID);
	});
	m_handedTo.clear();
}

//-------------------------------------------------------------------------------------------------
/// (7AD0D0, E1) one that works again: those without it, or whose source is broken, look for one
void RA3TechUpgrade::ra3SourceWell()
{
	if (!ownSteps())
	{
		ra3SourceWellOld();
		return;
	}
	if (isAlreadyUpgraded())
		eachInReach(getObject()->getControllingPlayer(), [](Object *o, RA3TechUpgradeReceiver *its, const RA3UpgradeTemplate *upgrade)
		{
			if (!RA3ObjectExtension::hasUpgrade(o, upgrade) || its->ra3SourceBroken())
				its->ra3FindSource();
		});
}

//-------------------------------------------------------------------------------------------------
/// (78B520, 776430, E1) a receiver takes a source or leaves it, whoever saw to that: it goes on that one's list (7763B0) or off it (759C90).
/// GGC_RA3_TECH_LIST_OLD=1: only those it handed it to are on it, and they stay on it
Bool RA3TechUpgrade::listsAllItServes()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TECH_LIST_OLD");
	return ownSteps() && !(old != nullptr && old[0] == '1');
}

/// (7AE860: 7AEB2F before 7AEBA4; 745A50: 745CDE before 745D59, E1: the original's own fault) a disabling and its end are told before the status 141
/// POWERED_DOWN_EMP is put on or taken off, and 79B450 asks the status only: one that is just being stopped may still be chosen, one that has just
/// come back is not, and what was built meanwhile goes without. GGC_RA3_TECH_EMP_ORDER_OLD=1: the other way round
Bool RA3TechUpgrade::statusAfterNotice()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TECH_EMP_ORDER_OLD");
	return ownSteps() && !(old != nullptr && old[0] == '1');
}

void RA3TechUpgrade::noteServed(ObjectID source, const RA3UpgradeTemplate *upgrade, ObjectID receiver, Bool on)
{
	const Object *obj = source != INVALID_ID ? TheGameLogic->findObjectByID(source) : nullptr;
	if (obj == nullptr || upgrade == nullptr)
		return;
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
	{
		RA3TechUpgrade *its = dynamic_cast<RA3TechUpgrade *>(*m);
		if (its == nullptr || its->handsOn() != upgrade)
			continue;
		std::vector<ObjectID> &list = its->m_handedTo;
		const std::vector<ObjectID>::iterator at = std::find(list.begin(), list.end(), receiver);
		if (on && at == list.end())
			list.push_back(receiver);
		else if (!on && at != list.end())
			list.erase(at);
		return;		// (6F8540: the first)
	}
}

//-------------------------------------------------------------------------------------------------
/// (7ACFD0, E1) one that does not work now: those it is the source of look for another. (None: they keep it, of a broken source.) Only those on
/// its list, and none after a loaded game: the original's own. GGC_RA3_TECH_HANDED_OLD=1: all in its reach
void RA3TechUpgrade::sourceOut()
{
	const ObjectID self = getObject()->getID();
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TECH_HANDED_OLD");
	if (Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1'))
	{
		const RA3UpgradeTemplate *upgrade = isAlreadyUpgraded() ? handsOn() : nullptr;
		// (7AD006-7AD0BB, E1: the original's own fault) it goes through the list's memory to the end it had at first, while 759C90 moves the rest one
		// down for each that leaves: the one after such a one is passed over. (With TECH_LIST_OLD none leaves: all are asked)
		std::vector<ObjectID> memory(m_handedTo);
		for (size_t i = 0; upgrade != nullptr && i < memory.size(); ++i)
			if (Object *o = TheGameLogic->findObjectByID(memory[i]))
				if (RA3TechUpgradeReceiver *its = RA3TechUpgradeReceiver::ra3ReceiverFor(o, upgrade))
					if (its->ra3SourceID() == self)
					{
						its->ra3FindSource();
						std::copy_n(m_handedTo.begin(), std::min(m_handedTo.size(), memory.size()), memory.begin());
					}
		return;
	}
	if (isAlreadyUpgraded())
		eachInReach(getObject()->getControllingPlayer(), [self](Object *, RA3TechUpgradeReceiver *its, const RA3UpgradeTemplate *)
		{
			if (its->ra3SourceID() == self)
				its->ra3FindSource();
		});
}

//-------------------------------------------------------------------------------------------------
/// (7ACF20, E1)
void RA3TechUpgrade::onDelete()
{
	RA3UpgradeModule::onDelete();
	const Bool ending = TheGameLogic == nullptr || TheGameLogic->isClearingGameData();
	if (!ending && RA3TechUpgradeReceiver::ra3TechSourceOn() && (isAlreadyUpgraded() || !ownSteps()))
		ra3TakeBack(getObject()->getControllingPlayer());
}

//-------------------------------------------------------------------------------------------------
/// (7ACF50, E1) not while it is disabled
void RA3TechUpgrade::onCapture( Player *oldOwner, Player *newOwner )
{
	RA3UpgradeModule::onCapture(oldOwner, newOwner);
	if (oldOwner == newOwner || !RA3TechUpgradeReceiver::ra3TechSourceOn())
		return;
	if (ownSteps() && (!isAlreadyUpgraded() || getObject()->isDisabled()))
		return;
	if (oldOwner != nullptr || !ownSteps())
		ra3TakeBack(oldOwner);
	if (newOwner != nullptr || !ownSteps())
		ra3HandOn(newOwner);
}

//-------------------------------------------------------------------------------------------------
/// (7ACFD0, 7AD0D0, E1: types 1 and 2 only)
void RA3TechUpgrade::ra3NoteDisabled( Object *obj, DisabledType type, Bool on )
{
	if (!ownSteps())
	{
		ra3NoteDisabledOld(obj, type, on);
		return;
	}
	const Bool counts = type == DISABLED_EMP || type == RA3ObjectExtension::userParalyzed() || (type == DISABLED_SUBDUED && RA3ObjectExtension::freezeTypeOn());
	if (obj == nullptr || !counts)
		return;
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		if (RA3TechUpgrade *its = dynamic_cast<RA3TechUpgrade *>(*m))
		{
			if (on)
				its->sourceOut();
			else
				its->ra3SourceWell();
		}
}

//-------------------------------------------------------------------------------------------------
// GGC_RA3_TECH_STEPS_OLD=1, Command & Conquer 3 and Kane's Wrath
#include "RA3TechUpgradeOld.inl"
