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

// FILE: ProductionPrerequisite.h //////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//
//                       Westwood Studios Pacific.
//
//                       Confidential Information
//                Copyright (C) 2001 - All Rights Reserved
//
//-----------------------------------------------------------------------------
//
// Project:    RTS3
//
// File name:  ProductionPrerequisite.h
//
// Created:    Steven Johnson, October 2001
//
//-----------------------------------------------------------------------------

#pragma once

//-----------------------------------------------------------------------------
//           Includes
//-----------------------------------------------------------------------------
#include "Common/GameMemory.h"
#include "Common/GameCommon.h"
#include "Common/Science.h"
//#include "GameClient/ControlBar.h"

//-----------------------------------------------------------------------------
class ThingTemplate;
class Player;
class Object;

//-----------------------------------------------------------------------------
class ProductionPrerequisite
{
public:

	ProductionPrerequisite();
	~ProductionPrerequisite();

	/// init to safe default values.
	void init();

	void resetSciences() { m_prereqSciences.clear(); }
	void addSciencePrereq( ScienceType science ) { m_prereqSciences.push_back(science); }

	void resetUnits() { m_prereqUnits.clear(); }
	/// OpenCNC (Red Alert 3, R6.3): a player upgrade it needs (GameDependency NeededUpgrade), by name
	void addUpgradePrereq( AsciiString upgrade ) { m_prereqUpgrades.push_back(upgrade); }
	/// OpenCNC (rules 4, MC-1 GD-8; 4D7CC0, E2) an upgrade that keeps it from being made (GameDependency ForbiddenUpgrade; the
	/// data has none): a player upgrade the player has (isSatisfied), an object upgrade the factory has (isSatisfiedByProducer);
	/// only under UpgradeTemplate::ra3DepOn
	void addForbiddenUpgradePrereq( AsciiString upgrade ) { m_ra3ForbiddenUpgrades.push_back(upgrade); }
	/// OpenCNC (rules 4, GD-1) its units are a GameDependency's ObjectFilter's things ("RA3AnyObject ="): counted as before (4DB800
	/// -> 6FC510 counts its own way, GD-6), not with Player::ra3DepCountObjects (the RequiredObject's, 83B740)
	void setRA3AnyOf( Bool on ) { m_ra3AnyOf = on; }
	void addUnitPrereq( AsciiString units, Bool orUnitWithPrevious );
	void addUnitPrereq( const std::vector<AsciiString>& units );

	/// called after all ThingTemplates have been loaded.
	void resolveNames();

	/// returns an asciistring which is a list of all the prerequisites
	/// not satisfied yet
	UnicodeString getRequiresList(const Player *player) const;

	/// return true iff the player satisfies our set of prerequisites
	Bool isSatisfied(const Player *player) const;
	/// OpenCNC (Red Alert 3, R6.3): the object upgrades it needs, on the object that makes it (an Allied factory gets the
	/// construction yard's tech level: TechUpgrade; a Japanese one buys its own)
	Bool isSatisfiedByProducer(const Object *producer) const;

	/**
		return the BuildFacilityTemplate, if any.

		if this template needs no build facility, null is returned.

		if the template needs a build facility but the given player doesn't have any in existence,
		null will be returned.

		you may not pass 'null' for player.
	*/
	const ThingTemplate *getExistingBuildFacilityTemplate( const Player *player ) const;

	Int getAllPossibleBuildFacilityTemplates(const ThingTemplate* tmpls[], Int maxtmpls) const;

private:

	enum
	{
		UNIT_OR_WITH_PREV = 0x01	// if set, unit is "or-ed" with prev unit, so that either one's presence satisfies
	};

	struct PrereqUnitRec
	{
		const ThingTemplate*	unit;
		Int										flags;
		AsciiString						name;
	};

	enum { MAX_PREREQ = 32 };
	Int calcNumPrereqUnitsOwned(const Player *player, Int counts[MAX_PREREQ]) const;
	/// the template of the i-th unit; one loaded after the template that names it (Red Alert 3's objects, imported
	/// while the game runs: resolveNames is not called for them) is found by its name now
	const ThingTemplate *unitAt(size_t i) const;

	std::vector<PrereqUnitRec>	m_prereqUnits;
	ScienceVec									m_prereqSciences;
	std::vector<AsciiString>		m_prereqUpgrades;		///< (OpenCNC) player upgrades it needs
	std::vector<AsciiString>		m_ra3ForbiddenUpgrades;	///< (OpenCNC, rules 4, MC-1 GD-8) addForbiddenUpgradePrereq
	Bool												m_ra3AnyOf;			///< (OpenCNC, rules 4, GD-1) setRA3AnyOf
};

//-----------------------------------------------------------------------------
