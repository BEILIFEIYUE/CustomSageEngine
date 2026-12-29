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
// CC3DominateEnemySpecialPower.h -- Command & Conquer 3 / Kane's Wrath
// DominateEnemySpecialPower module (KW 1.02 IDA: ModuleHandler 0x006A36E1,
// vtable 0x00A7DD14, trigger 0x0069C664, dominate 0x0069C532,
// HordeContain::playFXOnMembers 0x00626B07).
// Used by AlienBlinkMastermind / Traveler59BlinkMastermind (SpecialPower_AOEMindControl).
// Gated by GGC_LOGIC_ENV("GGC_CC3_DOMINATE_ENEMY_OLD").
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3DominateEnemySpecialPower.h"

//-------------------------------------------------------------------------------------------------
class CC3DominateEnemySpecialPower : public RA3DominateEnemySpecialPower
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3DominateEnemySpecialPower, "CC3DominateEnemySpecialPower" )
	MAKE_CC3_MODULE_MACRO( CC3DominateEnemySpecialPower )

public:
	CC3DominateEnemySpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static Bool cc3DominateOn();

	virtual void trigger() override;

protected:
	virtual void onTriggered( Object *target, const Coord3D &at ) override;

private:
	/// (KW 0x0069C532) Applies AttributeModifierAffects, squad-member handling,
	/// changeHandsOrDefect (0x0069B3FF), AI idle (0x0069C5ED), and DominatedFX (0x0069C617).
	void dominateCC3( Object *target, Bool isDirectTarget );
};
