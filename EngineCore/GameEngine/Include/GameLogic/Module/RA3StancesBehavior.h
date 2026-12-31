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
// RA3StancesBehavior.h -- Red Alert 3's StancesBehavior (R5.7): the stances a unit (or a building with weapons, or
// one that makes units) may be put on, from its StanceTemplate (globaldata/stances.xml): Generic (all four),
// OffensiveStructures (HOLD_POSITION, HOLD_FIRE), OnlyAggressive. It starts on GUARD when it has all four, else on
// the first one. What the stances do: AIUpdateInterface::setRA3Stance. Saves the stance with the object.
//
//   Behavior = RA3StancesBehavior ModuleTag_RA3Stances
//     Stances = AGGRESSIVE GUARD HOLD_POSITION HOLD_FIRE
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3StancesBehaviorModuleData : public UpdateModuleData
{
public:
	std::vector<AsciiString> m_stances;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3StancesBehavior : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StancesBehavior, "RA3StancesBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3StancesBehavior, RA3StancesBehaviorModuleData )

public:
	RA3StancesBehavior( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's, if it has one
	static RA3StancesBehavior *of(const Object *obj);

	/// whether the unit may be put on that stance (AIUpdateInterface::RA3Stance)
	Bool allows(Int stance) const;
	/// the stance it starts on
	Int initialStance() const;
	/// puts it on that stance (by name), if it may be; FALSE otherwise
	Bool setStance(const char *name);
	/// (R6.3) by number (AIUpdateInterface::RA3Stance)
	Bool setStance(Int stance);
	/// its stance now: its AI's, or (a factory, R6.3: what it gives what it makes) its own
	Int currentStance() const;

	virtual void onObjectCreated() override;
	/// (rules 4, E47 11-24, STRUCT_STANCE) a structure's: once, in the frame it is made (77D260); else never called
	virtual UpdateSleepTime update() override;
	/// (rules 4, E47) a structure, rules 4, CSE_RA3_STRUCT_STANCE_OLD not 1: its first update in the frame it is made
	static Bool ra3PlacedFrame(const Object *obj);
	/// (7F23C0) the object has a stance: it has the module, and that has given it one. CSE_RA3_STANCE_UNTOLD_OLD=1: every object has
	static Bool hasStance(const Object *obj);
	/// it is made: none till its first update (71D3DA: 4)
	void waitForFirst() { m_waits = TRUE; }
	/// (77D260) that update
	void giveFirst() { m_waits = FALSE; }

private:
	Bool m_waits = FALSE;
	Int m_stance;	///< (R6.3) the stance of an object without an AI (a factory)
};
