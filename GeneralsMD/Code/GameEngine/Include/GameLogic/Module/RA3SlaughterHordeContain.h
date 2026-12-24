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

#include "GameLogic/Module/RA3OpenContain.h"
#include "GameLogic/WeaponEffect.h"

class SageFXList;
//-------------------------------------------------------------------------------------------------
// RA3SlaughterHordeContain -- 1:1 module for SlaughterHordeContain.xsd (IDA 0x007E01E0 / 0x007D37F0)
//-------------------------------------------------------------------------------------------------
class RA3SlaughterHordeContainModuleData : public RA3OpenContainModuleData
{
public:
	WeaponObjectFilter m_slaughterFilter;   ///< CanAlwaysEnterObjectFilter
	Real m_cashBackPercent;                 ///< CashBackPercent
	const SageFXList *m_slaughterFX;            ///< SlaughterFX

	RA3SlaughterHordeContainModuleData();
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3SlaughterHordeContain : public RA3OpenContain
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SlaughterHordeContain, "RA3SlaughterHordeContain" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SlaughterHordeContain, RA3SlaughterHordeContainModuleData )

public:
	RA3SlaughterHordeContain( Thing *thing, const ModuleData *moduleData );

	virtual Bool isValidContainerFor( const Object *obj, Bool checkCapacity ) const override;
	virtual void addToContain( Object *obj ) override;
	virtual Bool isSlaughterContain() const override { return TRUE; }
	virtual Bool canAlwaysEnter( const Object *obj ) const override;
	virtual Bool isKickOutOnCapture() override { return FALSE; }

	static Bool ra3On();

private:
	Bool isVictim( const Object *obj ) const;
	void slaughter( Object *obj );
};
