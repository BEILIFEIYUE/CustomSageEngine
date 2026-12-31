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
// RA3SpecialPowerDispatchSpecialPower.h -- SAGE 2.0 SpecialPowerDispatchSpecialPower
// (CC3 1.9: 0x5D45A6 / 0x5D4506 / 0x5D4465, isReady 0x5D4639, getPercentReady 0x5E6FE4).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3SpecialPowerModule.h"

//-------------------------------------------------------------------------------------------------
class RA3SpecialPowerDispatchSpecialPowerModuleData : public RA3SpecialPowerModuleData
{
public:
	std::vector<const RA3SpecialPowerTemplate *> m_powers;	///< SpecialPower list, in order
	Bool m_requireAllPowersToFunction = FALSE;

	static void buildFieldParse( MultiIniFieldParse &p );
	static void parsePower( INI *ini, void *instance, void *store, const void *userData );
	static void parsePowerFilterIgnore( INI *ini, void *instance, void *store, const void *userData );
};

//-------------------------------------------------------------------------------------------------
class RA3SpecialPowerDispatchSpecialPower : public RA3SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SpecialPowerDispatchSpecialPower, "RA3SpecialPowerDispatchSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SpecialPowerDispatchSpecialPower, RA3SpecialPowerDispatchSpecialPowerModuleData )

public:
	RA3SpecialPowerDispatchSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void doSpecialPower( UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) override;
	virtual Bool isReady() const override;
	virtual Real getPercentReady() const override;
	virtual Bool ra3CanUse( const Coord3D *at ) const override;
};
