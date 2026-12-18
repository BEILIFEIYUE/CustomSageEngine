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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: ProductionPrerequisite.cpp /////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//
//                       Westwood Studios Pacific.
//
//                       Confidential Information
//                Copyright (C) 2001 - All Rights Reserved
//
//-----------------------------------------------------------------------------
//
// Project:   RTS3
//
// File name: ProductionPrerequisite.cpp
//
// Created:   Steven Johnson, October 2001
//
// Desc:      @todo
//
//-----------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/ProductionPrerequisite.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameLogic/Object.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameText.h"
#include "Common/LogicSwitch.h"
#include "Common/PlayerList.h"
#include "GameLogic/AIPathfind.h"	// (rules 4, E91 11-29: Pathfinder::ra3Rules4Game)
#include "GameLogic/WeaponEffect.h"	// (rules 4, E91 11-29, GD-6: WeaponObjectFilter)
#include "GameLogic/Module/RA3Upgrades.h"	// (rules 4, E91 11-29, GD-5: RA3TechUpgradeReceiver::ra3SourceBrokenFor)


//-----------------------------------------------------------------------------
ProductionPrerequisite::ProductionPrerequisite()
{
	init();
}

//-----------------------------------------------------------------------------
ProductionPrerequisite::~ProductionPrerequisite()
{
}

//-----------------------------------------------------------------------------
void ProductionPrerequisite::init()
{
	m_prereqUnits.clear();
	m_prereqSciences.clear();
	m_prereqUpgrades.clear();
	m_ra3ForbiddenUpgrades.clear();
	m_ra3DepForbiddenConditions.clear();
	m_ra3DepRequiredConditionsAny.clear();
	m_ra3DepRequiredStatusAny.clear();
	m_ra3AnyOf = FALSE;

}

//=============================================================================
void ProductionPrerequisite::resolveNames()
{
	for (size_t i = 0; i < m_prereqUnits.size(); i++)
	{

		//
		// note that this will find the template at the "top most" level (not override
		// sub-templates), which is what we want ... we conceptually only have one
		// template for any given thing, it's only the *data* that is overridden
		//
		if( m_prereqUnits[ i ].name.isNotEmpty() )
		{
			m_prereqUnits[i].unit = TheThingFactory->findTemplate(m_prereqUnits[i].name);	// might be null

 			/** @todo for now removing this assert until we can completely remove
 			the GDF stuff, the problem is that some INI files refer to GDF names, and they
 			aren't yet loaded in the world builder but will all go away later anyway etc */
			DEBUG_ASSERTCRASH(m_prereqUnits[i].unit,("could not find prereq %s",m_prereqUnits[i].name.str()));

			m_prereqUnits[i].name.clear(); // we're done with it
		}

	}

}

//-----------------------------------------------------------------------------
Bool ProductionPrerequisite::isSatisfiedByProducer(const Object *producer) const
{
	for (size_t u = 0; u < m_prereqUpgrades.size(); ++u)
	{
		const UpgradeTemplate *upgrade = TheUpgradeCenter->findUpgrade(m_prereqUpgrades[u]);
		if (upgrade && upgrade->getUpgradeType() == UPGRADE_TYPE_OBJECT && (!producer || !producer->hasUpgrade(upgrade)))
			return false;
		// OpenCNC (rules 4, E91 11-29, GD-5 / R42C-11; 4D7C00 / 741E70, E1) nor one it has whose tech source is broken (code 6: not
		// queued, the button grey; ProductionUpdate passes over those queued). GGC_RA3_DEP_TECH_SOURCE_OLD=1: met
		if (upgrade && upgrade->getUpgradeType() == UPGRADE_TYPE_OBJECT && RA3TechUpgradeReceiver::ra3SourceBrokenFor(producer, upgrade))
			return false;
	}
	// OpenCNC (rules 4, MC-1 GD-8) a forbidden object upgrade the factory has
	if (!m_ra3ForbiddenUpgrades.empty() && UpgradeTemplate::ra3DepOn())
		for (const AsciiString &name : m_ra3ForbiddenUpgrades)
			if (const UpgradeTemplate *u = TheUpgradeCenter->findUpgrade(name))
				if (u->getUpgradeType() == UPGRADE_TYPE_OBJECT && producer && producer->hasUpgrade(u))
					return false;
	// OpenCNC (GameDependencyType.@ForbiddenModelConditions / @RequiredModelConditionsAny / @RequiredObjectStatusAny, 0x004E2C10)
	if ((!m_ra3DepForbiddenConditions.empty() || !m_ra3DepRequiredConditionsAny.empty() || !m_ra3DepRequiredStatusAny.empty()) &&
	    UpgradeTemplate::ra3DepOn())
	{
		if (!UpgradeTemplate::ra3DepConditionsAllow(producer, m_ra3DepForbiddenConditions, m_ra3DepRequiredConditionsAny, m_ra3DepRequiredStatusAny))
			return false;
	}
	return true;
}

//-----------------------------------------------------------------------------
/** OpenCNC (rules 4, E91 11-29, GD-5): see ProductionPrerequisite.h */
Int ProductionPrerequisite::ra3NeededUpgradeCode(const Player *player, const Object *producer) const
{
	for (size_t u = 0; u < m_prereqUpgrades.size(); ++u)
	{
		const UpgradeTemplate *upgrade = TheUpgradeCenter->findUpgrade(m_prereqUpgrades[u]);
		if (!upgrade)
			return 2;
		if (upgrade->getUpgradeType() == UPGRADE_TYPE_PLAYER)
		{
			if (!player || !player->hasUpgradeComplete(upgrade))
				return 2;
			continue;
		}
		if (!producer || !producer->hasUpgrade(upgrade))
			return 2;
		if (RA3TechUpgradeReceiver::ra3SourceBrokenFor(producer, upgrade))
			return 6;
	}
	return 0;
}

//-----------------------------------------------------------------------------
/** OpenCNC (rules 4, E91 11-29, GD-6): see ProductionPrerequisite.h */
Bool ProductionPrerequisite::ra3DepObjFilterOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DEP_OBJFILTER_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-----------------------------------------------------------------------------
/** OpenCNC (rules 4, E91 11-29, GD-6): see ProductionPrerequisite.h */
void ProductionPrerequisite::parseRA3DepFilter(INI *ini)
{
	std::shared_ptr<WeaponObjectFilter> f = std::make_shared<WeaponObjectFilter>();
	f->parse(ini);
	m_ra3DepFilterAllies = (f->getRA3Relationships() & 1) != 0;
	m_ra3DepFilter = f;
}

void ProductionPrerequisite::setRA3DepFilterFromSageString(const std::string &filterSpec)
{
	std::shared_ptr<WeaponObjectFilter> f = std::make_shared<WeaponObjectFilter>();
	f->parseString(filterSpec.c_str());
	m_ra3DepFilterAllies = (f->getRA3Relationships() & 1) != 0;
	m_ra3DepFilter = f;
}

namespace
{
struct Ra3DepFilterArgs
{
	const WeaponObjectFilter *filter;
	Int mine;
	Bool found;
};

/// (6FC510 with {0, b == 0, 0}, its third argument 1; E1) not one dead (+0x471), DESTROYED (status 0) or a MINE (KindOf word 1 bit
/// 24), nor one UNDERPOWERED (its disable 6, b being 0); one under construction, unpacking, not in the world or EMP'd counts
void ra3DepFilterOne(Object *obj, void *userData)
{
	Ra3DepFilterArgs *a = static_cast<Ra3DepFilterArgs *>(userData);
	if (a->found || obj->isEffectivelyDead() || obj->getStatusBits().test(OBJECT_STATUS_DESTROYED))
		return;
	const ThingTemplate *t = obj->getTemplate();
	if (t->hasRA3KindOf() ? a->mine >= 0 && t->hasRA3KindOfBit(a->mine) : obj->isKindOf(KINDOF_MINE))
		return;
	if (obj->isDisabledByType(DISABLED_UNDERPOWERED))
		return;
	if (a->filter->matches(obj, nullptr))
		a->found = TRUE;
}
} // namespace

//-----------------------------------------------------------------------------
/** OpenCNC (rules 4, E91 11-29, GD-6 / R42C-13; 4DB800 -> 83B890 (the player's objects: 6FC510, then the filter 4E39C0), E1): no
	filter (the original does not ask it: Rule not ALL / ANY and nothing included) passes; else one of the player's objects the
	filter takes (ra3DepFilterOne), none: when the filter names ALLIES each allied player's the same way. STAND-IN: 845090 (the
	player's table 13, its filler not known: E0) not looked at; the filter's relationships taken as passing (no source object:
	the data's three filters name none) */
Bool ProductionPrerequisite::ra3DepFilterFinds(const Player *player) const
{
	if (!m_ra3DepFilter)
		return TRUE;
	if (!player)
		return FALSE;
	Ra3DepFilterArgs a = { m_ra3DepFilter.get(), ThingTemplate::ra3KindOfBit("MINE"), FALSE };
	player->iterateObjects(ra3DepFilterOne, &a);
	if (a.found || !m_ra3DepFilterAllies || !ThePlayerList)
		return a.found;
	for (Int i = 0; i < ThePlayerList->getPlayerCount() && !a.found; ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (p && p != player && player->getRelationship(p->getDefaultTeam()) == ALLIES)
			p->iterateObjects(ra3DepFilterOne, &a);
	}
	return a.found;
}

//-----------------------------------------------------------------------------
const ThingTemplate *ProductionPrerequisite::unitAt(size_t i) const
{
	const PrereqUnitRec &r = m_prereqUnits[i];
	return r.unit ? r.unit : (r.name.isNotEmpty() ? TheThingFactory->findTemplate(r.name) : nullptr);
}

//-----------------------------------------------------------------------------
Int ProductionPrerequisite::calcNumPrereqUnitsOwned(const Player *player, Int counts[MAX_PREREQ]) const
{
	const ThingTemplate *tmpls[MAX_PREREQ];
	Int cnt = m_prereqUnits.size();
	if (cnt > MAX_PREREQ)
		cnt = MAX_PREREQ;
	for (int i = 0; i < cnt; i++)
		tmpls[i] = unitAt(i);
	// OpenCNC (Red Alert 3, V1: the original's test2 replay, a refinery ordered 1 s after its power plant was put down):
	// a building being put up (unpacking where it was put down) counts already
	// (rules 4, GD-1; 4D7D70 -> 83B740, E2) a RequiredObject's count: Player::ra3DepCountObjects (GGC_RA3_DEP_HASOBJ_OLD=1: as
	// before); the ObjectFilter's line (RA3AnyObject) as before (GD-6)
	if (m_ra3AnyOf)
		player->countObjectsByThingTemplate(cnt, tmpls, false, counts, !TheGlobalData->m_ra3Only);
	else
		player->ra3DepCountObjects(cnt, tmpls, counts, false, !TheGlobalData->m_ra3Only);
	return cnt;
}

//-----------------------------------------------------------------------------
Int ProductionPrerequisite::getAllPossibleBuildFacilityTemplates(const ThingTemplate* tmpls[], Int maxtmpls) const
{
	Int count = 0;
	for (size_t i = 0; i < m_prereqUnits.size(); i++)
	{
		if (i > 0 && !(m_prereqUnits[i].flags & UNIT_OR_WITH_PREV))
			break;
		if (count >= maxtmpls)
			break;
		tmpls[count++] = unitAt(i);
	}
	return count;
}

//-----------------------------------------------------------------------------
const ThingTemplate *ProductionPrerequisite::getExistingBuildFacilityTemplate( const Player *player ) const
{
	DEBUG_ASSERTCRASH(player, ("player may not be null"));
	if (!m_prereqUnits.empty())
	{
		Int ownCount[MAX_PREREQ];
		Int cnt = calcNumPrereqUnitsOwned(player, ownCount);
		for (int i = 0; i < cnt; i++)
		{
			if (i > 0 && !(m_prereqUnits[i].flags & UNIT_OR_WITH_PREV))
				break;
			if (ownCount[i])
				return unitAt(i);
		}
	}
	return nullptr;
}

//-----------------------------------------------------------------------------
Bool ProductionPrerequisite::isSatisfied(const Player *player) const
{
	Int i;

	if (!player)
		return false;
	// OpenCNC (rules 4, E91 11-29, GD-6 / R42C-13; 4DB800, E1) the ObjectFilter's line as the original counts (ra3DepFilterFinds),
	// not its things by template (below). GGC_RA3_DEP_OBJFILTER_OLD=1: as before
	if (m_ra3AnyOf && ra3DepObjFilterOn())
		return ra3DepFilterFinds(player);

	// gotta have all the prereq sciences.
	for (i = 0; i < m_prereqSciences.size(); i++)
	{
		if (!player->hasScience(m_prereqSciences[i]))
			return false;
	}

	// OpenCNC (Red Alert 3): and every player upgrade it needs (an object upgrade: on the factory, isSatisfiedByProducer)
	for (size_t u = 0; u < m_prereqUpgrades.size(); ++u)
	{
		const UpgradeTemplate *upgrade = TheUpgradeCenter->findUpgrade(m_prereqUpgrades[u]);
		if (!upgrade)
			return false;
		if (upgrade->getUpgradeType() == UPGRADE_TYPE_PLAYER && !player->hasUpgradeComplete(upgrade))
			return false;
	}
	// OpenCNC (rules 4, MC-1 GD-8) a forbidden player upgrade the player has (an object upgrade: isSatisfiedByProducer)
	if (!m_ra3ForbiddenUpgrades.empty() && UpgradeTemplate::ra3DepOn())
		for (const AsciiString &name : m_ra3ForbiddenUpgrades)
			if (const UpgradeTemplate *u = TheUpgradeCenter->findUpgrade(name))
				if (u->getUpgradeType() == UPGRADE_TYPE_PLAYER && player->hasUpgradeComplete(u))
					return false;

	// the player must have at least one instance of each prereq unit.
	Int ownCount[MAX_PREREQ];
	Int cnt = calcNumPrereqUnitsOwned(player, ownCount);

	// fix up the "or" cases. (start at 1!)
	for (i = 1; i < cnt; i++)
	{
		if (m_prereqUnits[i].flags & UNIT_OR_WITH_PREV)
		{
			ownCount[i] += ownCount[i-1];	// lump 'em together for prereq purposes
			ownCount[i-1] = -1;						// flag for "ignore me"
		}
	}

	for (i = 0; i < cnt; i++)
	{
		if (ownCount[i] == -1)	// the magic "ignore me" flag
			continue;
		if (ownCount[i] == 0)		// everything not ignored, is required
			return false;
	}

	return true;
}

//-------------------------------------------------------------------------------------------------
/** Add a unit prerequisite, if 'orWithPrevious' is set then this unit is said
	* to be an alternate prereq to the previously added unit, otherwise this becomes
	* a new 'block' and is required in ADDITION to other entries.
	* Return FALSE if no space left to add unit */
//-------------------------------------------------------------------------------------------------
void ProductionPrerequisite::addUnitPrereq( AsciiString unit, Bool orUnitWithPrevious )
{
	PrereqUnitRec info;
	info.name = unit;
	info.flags = orUnitWithPrevious ? UNIT_OR_WITH_PREV : 0;
	info.unit = nullptr;
	m_prereqUnits.push_back(info);

}

//-------------------------------------------------------------------------------------------------
/** Add a unit prerequisite, if 'orWithPrevious' is set then this unit is said
	* to be an alternate prereq to the previously added unit, otherwise this becomes
	* a new 'block' and is required in ADDITION to other entries.
	* Return FALSE if no space left to add unit */
//-------------------------------------------------------------------------------------------------
void ProductionPrerequisite::addUnitPrereq( const std::vector<AsciiString>& units )
{
	Bool orWithPrevious = false;
	for (size_t i = 0; i < units.size(); ++i)
	{
		addUnitPrereq(units[i], orWithPrevious);
		orWithPrevious = true;
	}

}

//-------------------------------------------------------------------------------------------------
// returns an asciistring which is a list of all the prerequisites
// not satisfied yet
UnicodeString ProductionPrerequisite::getRequiresList(const Player *player) const
{

	// if player is invalid, return empty string
	if (!player)
		return UnicodeString::TheEmptyString;

	UnicodeString requiresList = UnicodeString::TheEmptyString;

	// check the prerequired units
	Int ownCount[MAX_PREREQ];
	Int cnt = calcNumPrereqUnitsOwned(player, ownCount);
	Int i;

	Bool orRequirements[MAX_PREREQ];
	for (i = 0; i < MAX_PREREQ; i++)
	{
		orRequirements[i] = FALSE;
	}
	// account for the "or" unit cases, start for loop at 1
	for (i = 1; i < cnt; i++)
	{
		if (m_prereqUnits[i].flags & UNIT_OR_WITH_PREV)
		{
			orRequirements[i] = TRUE;     // set the flag for this unit to be "ored" with previous
			ownCount[i] += ownCount[i-1];	// lump 'em together for prereq purposes
			ownCount[i-1] = -1;						// flag for "ignore me"
		}
	}

	// check to see if anything is required
	const ThingTemplate *unit;
	UnicodeString unitName;
	Bool firstRequirement = true;
	for (i = 0; i < cnt; i++)
	{
		// we have an unfulfilled requirement
		if (ownCount[i] == 0) {

			if(orRequirements[i])
			{
				unit = unitAt(i-1);
				unitName = unit->getDisplayName();
				unitName.concat( L" " );
				unitName.concat(TheGameText->fetch("CONTROLBAR:OrRequirement", nullptr));
				unitName.concat( L" " );
				requiresList.concat(unitName);
			}

			// get the requirement and then its name
			unit = unitAt(i);
			unitName = unit->getDisplayName();

			// gets command button, and then modifies unitName
			//CommandButton *cmdButton = TheControlBar->findCommandButton(unit->getName());
			//if (cmdButton)
				//unitName.translate(TheGameText->fetch(cmdButton->m_textLabel.str()));

			// format name appropriately with 'returns' if necessary
			if (firstRequirement)
				firstRequirement = false;
			else
				unitName.concat(L"\n");

			// add it to the list
			requiresList.concat(unitName);
		}
	}

	Bool hasSciences = TRUE;
	// gotta have all the prereq sciences.
	for (i = 0; i < m_prereqSciences.size(); i++)
	{
		if (!player->hasScience(m_prereqSciences[i]))
			hasSciences = FALSE;
	}

	if (hasSciences == FALSE) {
		if (firstRequirement) {
			firstRequirement = false;
		} else {
			unitName.concat(L"\n");
		}
		requiresList.concat(TheGameText->fetch("CONTROLBAR:GeneralsPromotion", nullptr));
	}

	// return final list
	return requiresList;
}
