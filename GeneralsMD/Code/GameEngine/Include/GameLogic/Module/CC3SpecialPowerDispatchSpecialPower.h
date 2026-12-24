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

// CC3SpecialPowerDispatchSpecialPower.h -- Command & Conquer 3: a power that uses others of its object
// (SpecialPowerDispatchSpecialPower; 1.9: 5D45A6 / 5D4506 / 5D4465). It does not go off itself: each power of its list
// that takes such a target and may be used at it is used there; ready when one of them is (5D4639), as charged as the
// least charged of them and itself (5E6FE4).

#pragma once

#include "GameLogic/Module/RA3SpecialPowerModule.h"

//-------------------------------------------------------------------------------------------------
class CC3SpecialPowerDispatchSpecialPowerModuleData : public RA3SpecialPowerModuleData
{
public:
	std::vector<const RA3SpecialPowerTemplate *> m_powers;	///< its SpecialPower list, in order
};

//-------------------------------------------------------------------------------------------------
class CC3SpecialPowerDispatchSpecialPower : public RA3SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3SpecialPowerDispatchSpecialPower, "CC3SpecialPowerDispatchSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3SpecialPowerDispatchSpecialPower, CC3SpecialPowerDispatchSpecialPowerModuleData )

public:
	CC3SpecialPowerDispatchSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void doSpecialPower( UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) override;
	virtual Bool isReady() const override;
	virtual Real getPercentReady() const override;
};
