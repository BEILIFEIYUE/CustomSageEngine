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
// RA3GiveProductionBonusSpecialPower.h -- 1:1 module for GiveProductionBonusSpecialPower.xsd
// (retail GiveProductionBonusSpecialPower ctor 0x007363C0, hash 0x8ED33E53).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3SpecialPowerModule.h"

//-------------------------------------------------------------------------------------------------
class RA3GiveProductionBonusSpecialPowerModuleData : public RA3SpecialPowerModuleData
{
public:
	Real m_buildCostBonus = 0.0f;
	Real m_buildCostBonusAllies = 0.0f;
	Real m_buildTimeBonus = 0.0f;
	Real m_buildTimeBonusAllies = 0.0f;
	Real m_harvesterBonus = 0.0f;
	Real m_harvesterBonusAllies = 0.0f;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3GiveProductionBonusSpecialPower : public RA3SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3GiveProductionBonusSpecialPower, "RA3GiveProductionBonusSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3GiveProductionBonusSpecialPower, RA3GiveProductionBonusSpecialPowerModuleData )

public:
	RA3GiveProductionBonusSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void doSpecialPower( UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) override;

	Bool isBonusActivated() const { return m_activated; }

protected:
	virtual void onTriggerSpecialPower( const Coord3D *location ) override;

private:
	void give();
	Bool m_activated = FALSE;
};
