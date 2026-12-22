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
#include "GameLogic/Damage.h"
#include <vector>

//-------------------------------------------------------------------------------------------------
// RA3HitReactionBehavior -- 1:1 module for HitReactionBehavior.xsd (0x006E3490 / 0x0072C4F0)
//-------------------------------------------------------------------------------------------------
class RA3HitReactionBehaviorModuleData : public UpdateModuleData
{
public:
	Int m_lightFrames = 0;
	Int m_mediumFrames = 0;
	Int m_heavyFrames = 0;
	Real m_lightThreshold = 0.0f;
	Real m_mediumThreshold = 0.0f;
	Real m_heavyThreshold = 0.0f;
	UnsignedInt m_deathTypes = 0xffffffffu;
	std::vector<AsciiString> m_requiredStatus;
	std::vector<AsciiString> m_forbiddenStatus;
	Bool m_rotateToSource = FALSE;
	Bool m_ignoreIdleCheck = FALSE;
	Bool m_goIdleWhenDamaged = FALSE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3HitReactionBehavior : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3HitReactionBehavior, "RA3HitReactionBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3HitReactionBehavior, RA3HitReactionBehaviorModuleData )

public:
	RA3HitReactionBehavior( Thing *thing, const ModuleData *moduleData );

	virtual UpdateSleepTime update() override;

	static void ra3HitReaction(Object *obj, const DamageInfo *damageInfo);
	static Bool ra3HitReactionOn();
	static UnsignedInt ra3HitUntil(const Object *obj);
	static Bool ra3HitKeepsTurn(Object *obj);
	static Bool ra3HitTurnPending(const Object *obj);

private:
	UnsignedInt m_hitUntil = 0;
	Bool m_hitKeepTurn = FALSE;
};
