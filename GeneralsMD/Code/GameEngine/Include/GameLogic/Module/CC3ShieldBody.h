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
// CC3ShieldBody.h -- Command & Conquer 3 1.9 ShieldBody & ShieldBodyUpdate
// (0x671E7E, 0x65D54E, 0x5F0966, 0x5F0919, 0x5E4582, 0x67044D, 0x5F3C74),
// derived from RA3ShieldBody & RA3ShieldBodyUpdate.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3ShieldBody.h"

using CC3ShieldBodyModuleData = RA3ShieldBodyModuleData;

//-------------------------------------------------------------------------------------------------
class CC3ShieldBody : public RA3ShieldBody
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3ShieldBody, "CC3ShieldBody")
	MAKE_CC3_MODULE_MACRO(CC3ShieldBody)

public:
	CC3ShieldBody(Thing *thing, const ModuleData *moduleData);

	static CC3ShieldBody *of(const Object *obj);

protected:
	virtual void doDamageFX(const DamageInfo *damageInfo) override;
};

//-------------------------------------------------------------------------------------------------
class CC3ShieldBodyUpdate : public RA3ShieldBodyUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3ShieldBodyUpdate, "CC3ShieldBodyUpdate")
	MAKE_CC3_MODULE_MACRO(CC3ShieldBodyUpdate)

public:
	CC3ShieldBodyUpdate(Thing *thing, const ModuleData *moduleData);
};
