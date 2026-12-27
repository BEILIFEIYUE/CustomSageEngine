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
// RA3PlayerUpgradeSpecialPower.h -- 1:1 module for PlayerUpgradeSpecialPower.xsd
// (retail PlayerUpgradeSpecialPower ctor 0x00736FD0, hash 0x005B408E).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3PlayerUpgradeSpecialPowerModuleData : public RA3SpecialPowerModuleData
{
public:
	std::vector<AsciiString> m_upgradeNames;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseUpgrades(INI *ini, void *instance, void *store, const void *userData);
};

//-------------------------------------------------------------------------------------------------
class RA3PlayerUpgradeSpecialPower : public RA3SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3PlayerUpgradeSpecialPower, "RA3PlayerUpgradeSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3PlayerUpgradeSpecialPower, RA3PlayerUpgradeSpecialPowerModuleData )

public:
	RA3PlayerUpgradeSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void doSpecialPower( UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) override;

protected:
	virtual void onTriggerSpecialPower( const Coord3D *location ) override;
};
