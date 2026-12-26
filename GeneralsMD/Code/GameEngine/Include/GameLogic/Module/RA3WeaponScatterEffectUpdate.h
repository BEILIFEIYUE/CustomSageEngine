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

#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
// RA3WeaponScatterEffectUpdate -- 1:1 module for WeaponScatterEffectUpdate.xsd (IDA 0x007E1560 / 0x00775560)
//-------------------------------------------------------------------------------------------------
class RA3WeaponScatterEffectUpdateModuleData : public UpdateModuleData
{
public:
	AsciiString m_weaponName;
	Int m_amount = 0;
	UnsignedInt m_delay = 0;
	WeaponObjectFilter m_filter;
	Bool m_ra3Scatter3D = FALSE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3WeaponScatterEffectUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3WeaponScatterEffectUpdate, "RA3WeaponScatterEffectUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3WeaponScatterEffectUpdate, RA3WeaponScatterEffectUpdateModuleData )

public:
	RA3WeaponScatterEffectUpdate( Thing *thing, const ModuleData *moduleData );

	static RA3WeaponScatterEffectUpdate *of( const Object *obj );
	void setExcluded(ObjectID id) { m_excluded = id; }
	void ra3Made(const Object *victim);		///< (775560, 7BD5D0) it is made, and where it is to be

	virtual UpdateSleepTime update() override;

	static Bool ra3PickOn();

private:
	void scatter();
	void ra3Scatter();
	struct RA3Pick { ObjectID id; Coord3D pos; };
	void ra3Collect(Object *mainTarget, const Coord3D &c, Real r, UnsignedInt amount, Int rel);
	Coord3D ra3Point(const Coord3D &c, Real r, const std::vector<Object *> &around, Int *tries);
	void activateBeamTo(Object *target, const Coord3D &fallbackPos);

	ObjectID m_excluded;
	UnsignedInt m_endFrame;
	std::vector<RA3Pick> m_ra3Picks;
	std::vector<RA3Pick> m_ra3Taken;
	ObjectID m_ra3FiringID = INVALID_ID;
	Bool m_lit = FALSE;			///< (78A7C0) a beam ends here: its LaserScatterUpdate ends it
	static RA3WeaponScatterEffectUpdate *s_ra3Firing;
};
