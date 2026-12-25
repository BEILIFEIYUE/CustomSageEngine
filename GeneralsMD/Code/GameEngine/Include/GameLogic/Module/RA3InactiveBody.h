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

// RA3InactiveBody.h -- the body of an object with no health (InactiveBody; Red Alert 3 1.12: 7E2060, vtable C3AAA8; Command &
// Conquer 3 1.9: vtable A7953C). It is dead to its modules from the start; only an UNRESISTABLE damage does anything: the
// object's die modules, once. What the importer gives an object whose data has no Body (the rally flag).

#pragma once

#include "GameLogic/Module/BodyModule.h"

//-------------------------------------------------------------------------------------------------
class RA3InactiveBody : public BodyModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3InactiveBody, "RA3InactiveBody" )
	MAKE_STANDARD_MODULE_MACRO( RA3InactiveBody )

public:
	RA3InactiveBody( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void attemptDamage( DamageInfo *damageInfo ) override;
	virtual void attemptHealing( DamageInfo *damageInfo ) override;
	virtual Real estimateDamage( DamageInfoInput &damageInfo ) const override;
	virtual Real getHealth() const override { return 0.0f; }
	virtual BodyDamageType getDamageState() const override { return BODY_PRISTINE; }
	virtual void setDamageState( BodyDamageType ) override {}
	virtual void setAflame( Bool ) override {}
	virtual void onVeterancyLevelChanged( VeterancyLevel, VeterancyLevel, Bool ) override {}
	virtual void setArmorSetFlag( ArmorSetType ) override {}
	virtual void clearArmorSetFlag( ArmorSetType ) override {}
	virtual Bool testArmorSetFlag( ArmorSetType ) override { return FALSE; }
	virtual void internalChangeHealth( Real ) override {}

private:
	Bool m_dieCalled = FALSE;	///< (+20)
};
