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

// RA3GrantUpgradeAreaSpecialPower.h -- a power that gives upgrades to what is round a place
// (GrantUpgradeAreaOfEffectSpecialPower; Red Alert 3 1.12: 7C7E50, 7C7E80: none of its units has it; the same in Command &
// Conquer 3 1.9: 640F30, 630A9B: Nod's cloaking field)

#pragma once

#include "GameLogic/Module/RA3SpecialPowerModule.h"

class RA3UpgradeTemplate;

//-------------------------------------------------------------------------------------------------
class RA3GrantUpgradeAreaSpecialPowerModuleData : public RA3SpecialPowerModuleData
{
public:
	Real m_radius = 0.0f;	///< Radius
	RA3ObjectFilter m_filter;	///< AcceptObjectFilter
	std::vector<AsciiString> m_upgrades;	///< UpgradeTemplate

	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class RA3GrantUpgradeAreaSpecialPower : public RA3SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3GrantUpgradeAreaSpecialPower, "RA3GrantUpgradeAreaSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3GrantUpgradeAreaSpecialPower, RA3GrantUpgradeAreaSpecialPowerModuleData )

public:
	RA3GrantUpgradeAreaSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) override;

private:
	void grant( Object *obj ) const;
};
