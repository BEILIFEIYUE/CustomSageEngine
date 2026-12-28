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
// RA3DominateEnemySpecialPower -- 1:1 module for DominateEnemySpecialPower.xsd
//-------------------------------------------------------------------------------------------------
class RA3DominateEnemySpecialPowerModuleData : public RA3SpecialAbilityUpdateModuleData
{
public:
	const SageFXList *m_triggerFX = nullptr;	///< (RA3 +244 / 0xF4, KW +240 / 0xF0) TriggerFX
	const SageFXList *m_firingFX = nullptr;		///< (KW +248 / 0xF8) FiringFX played on caster
	Bool m_permanentlyConvert = TRUE;			///< (RA3/KW +256 / 0x100) PermanentlyConvert (importer emits XSD value; INI fallback TRUE)

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3DominateEnemySpecialPower : public RA3SpecialAbilityUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3DominateEnemySpecialPower, "RA3DominateEnemySpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3DominateEnemySpecialPower, RA3DominateEnemySpecialPowerModuleData )

public:
	RA3DominateEnemySpecialPower( Thing *thing, const ModuleData *moduleData );

	virtual void trigger() override;
	Real radius() const { return getRA3DominateEnemySpecialPowerModuleData()->m_dominateRadius; }	///< (6D7440)

protected:
	const RA3DominateEnemySpecialPowerModuleData *dominateData() const { return getRA3DominateEnemySpecialPowerModuleData(); }
	void dominate( Object *target );
	void changeHands( Object *target );
};
