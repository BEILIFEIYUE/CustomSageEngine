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

// CC3Stealth.h -- Command & Conquer 3's and Kane's Wrath's InvisibilityUpdate is still Generals' StealthUpdate (the importer
// makes it for them alone). The classes they share with Red Alert 3 reach it here and nowhere else. A Red Alert 3 object
// has none: every answer is then no.
// ---------------------------------------------------------------------------

#pragma once

#include <vector>

#include "Common/GameType.h"
#include "GameLogic/Module/StealthUpdate.h"

class Object;
enum EvaMessage CPP_11(: Int);

enum
{
	CC3_STEALTH_NOT_WHILE_REALLY_DAMAGED = 0x00000200,
};

//-------------------------------------------------------------------------------------------------
/// Legacy GGC_CC3_INVISIBILITY_OLD=1 module data isolating CC3/KW fields out of ZH StealthUpdate
class CC3StealthUpdateOldModuleData : public StealthUpdateModuleData
{
public:
	Bool m_cc3Camouflage = FALSE;
	std::vector<AsciiString> m_kwRequiredUpgrades;

	CC3StealthUpdateOldModuleData() = default;
	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class CC3StealthUpdateOld : public StealthUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3StealthUpdateOld, "CC3StealthUpdateOld" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3StealthUpdateOld, CC3StealthUpdateOldModuleData )

public:
	CC3StealthUpdateOld( Thing *thing, const ModuleData *moduleData );
	virtual Bool allowedToStealth( Object *stealthOwner ) const override;
};

//-------------------------------------------------------------------------------------------------
class CC3Stealth
{
public:
	static Bool has(const Object *obj);
	static Bool isGranted(const Object *obj);						///< one that is given to it (by a field, a power)
	static Bool isAllowed(Object *obj);									///< it has one that may hide it now
	static void grant(Object *obj, UnsignedInt frames);	///< given for that long, when it is one that is given
	static void markAsDetected(Object *obj, UnsignedInt frames = 0);
	static Bool getFriendlyOpacity(const Object *obj, Real &opacity);	///< FALSE: none, or it says none
	static EvaMessage getEnemyDetectionEva(const Object *obj);
	static EvaMessage getOwnDetectionEva(const Object *obj);
};
