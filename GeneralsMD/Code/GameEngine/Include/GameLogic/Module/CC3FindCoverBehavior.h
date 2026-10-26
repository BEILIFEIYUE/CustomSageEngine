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
// CC3FindCoverBehavior.h -- OpenCNC (Command & Conquer 3, Kane's Wrath: multi-game 1.3.14): infantry in cover (the games'
// FindCoverBehavior). While something marked COVER (KindOf COVER: the buildings, walls, fences, crates...) is within
// CoverScanRange of it (between their bounding circles) and it is on the ground and not inside something,
// AttributeModifierInCover is on it (the games' Modifier_Cover: it takes 75% of the damage, a hundred times as much
// suppresses it: CC3SuppressionUpdate, it crouches: COVER). Looked at every second.
//
//   Behavior = CC3FindCoverBehavior ModuleTag_CC3FindCover
//     CoverScanRange = 10
//     AttributeModifierInCover = Modifier_Cover
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "GameLogic/Module/UpdateModule.h"

//-------------------------------------------------------------------------------------------------
class CC3FindCoverBehaviorModuleData : public UpdateModuleData
{
public:
	Real m_range = 0.0f;
	AsciiString m_modifier;	///< an AttributeModifier asset

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class CC3FindCoverBehavior : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3FindCoverBehavior, "CC3FindCoverBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3FindCoverBehavior, CC3FindCoverBehaviorModuleData )

public:
	CC3FindCoverBehavior( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	Bool isInCover() const { return m_inCover; }

	virtual UpdateSleepTime update() override;

private:
	Bool m_inCover;	///< AttributeModifierInCover on it
};
