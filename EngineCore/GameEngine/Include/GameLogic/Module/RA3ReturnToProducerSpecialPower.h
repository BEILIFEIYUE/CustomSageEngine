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
// RA3ReturnToProducerSpecialPower.h -- 1:1 module for ReturnToProducerSpecialPower.xsd
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3SpecialPowerModule.h"

//-------------------------------------------------------------------------------------------------
class RA3ReturnToProducerSpecialPowerModuleData : public RA3SpecialPowerModuleData
{
public:
	RA3ReturnToProducerSpecialPowerModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p) { RA3SpecialPowerModuleData::buildFieldParse(p); }
};

//-------------------------------------------------------------------------------------------------
class RA3ReturnToProducerSpecialPower : public RA3SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ReturnToProducerSpecialPower, "RA3ReturnToProducerSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ReturnToProducerSpecialPower, RA3ReturnToProducerSpecialPowerModuleData )

public:
	RA3ReturnToProducerSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void doSpecialPower( UnsignedInt commandOptions ) override;
	virtual Bool ra3CanUse( const Coord3D *at ) const override;

	/// what it gives its own aircraft (its data's +16)
	const AsciiString &getGivenModifier() const
	{
		const RA3ReturnToProducerSpecialPowerModuleData *d = getRA3ReturnToProducerSpecialPowerModuleData();
		return d->m_selfAttributeModifier.isNotEmpty() ? d->m_selfAttributeModifier : d->m_areaModifier;
	}

protected:
	virtual void onTriggerSpecialPower( const Coord3D *location ) override;
};
