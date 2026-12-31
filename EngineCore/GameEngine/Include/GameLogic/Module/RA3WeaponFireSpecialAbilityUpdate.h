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

#pragma once

#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"

//-------------------------------------------------------------------------------------------------
// RA3WeaponFireSpecialAbilityUpdate -- 1:1 module for WeaponFireSpecialAbilityUpdate.xsd
//-------------------------------------------------------------------------------------------------
class RA3WeaponFireSpecialAbilityUpdateModuleData : public RA3SpecialAbilityUpdateModuleData
{
public:
	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3WeaponFireSpecialAbilityUpdate : public RA3SpecialAbilityUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3WeaponFireSpecialAbilityUpdate, "RA3WeaponFireSpecialAbilityUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3WeaponFireSpecialAbilityUpdate, RA3WeaponFireSpecialAbilityUpdateModuleData )

public:
	RA3WeaponFireSpecialAbilityUpdate( Thing *thing, const ModuleData *moduleData );

	virtual void startUnpacking() override;
	virtual void startPacking() override;
	virtual Bool stepAnimation() override;
	virtual void trigger() override;

protected:
	virtual Bool step() override;
	virtual void end( Bool over, Bool aborted ) override;
	virtual Bool isHeldUp() const override { return isThrown( getObject() ); }		///< (6ED4E0)

private:
	Bool mayFire() const;
	void load();
	Int m_shots = -1;						///< (its weapon's +28) left in the clip; -1: it has not fired yet, or has no clip
	Bool m_loads = FALSE;				///< (its weapon's state 5)
	UnsignedInt m_loadedOn = 0;
};
