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
// CC3SuppressionUpdate.h -- OpenCNC (Command & Conquer 3, Kane's Wrath: multi-game 1.3.14): infantry pinned down by fire
// (the games' SuppressionUpdate). A weapon's Suppression effect (the SuppressionNugget) gives what it reaches its Amount for
// Duration seconds. When what it was given and still lasts comes to more than its Suppressability (times its
// SUPPRESSABILITY attribute modifiers: in cover a hundred times as much) it is suppressed for SuppressionDuration from then:
// AttributeModifierSuppressed on it (the games': it takes 75% of the damage, moves at 25%, lies down: SUPPRESSED), and while
// its player (or a script) moves it (a move command of its own or of its squad, not its AI's) AttributeModifierForceMove as
// well (125%: up and running it is less hidden). Nothing while it has one of IgnoreSuppressionObjectStatus (the Shadow gliding:
// AIRBORNE_TARGET). Looked at every UpdateDelay while it has any.
//
//   Behavior = CC3SuppressionUpdate ModuleTag_CC3Suppression
//     Suppressability = 500
//     UpdateDelay = 1000
//     SuppressionDuration = 5000
//     AttributeModifierSuppressed = Modifier_Test_Suppression
//     AttributeModifierForceMove = Modifier_Test_Suppression_ForceMove
//     IgnoreSuppressionObjectStatus = AIRBORNE_TARGET
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/ObjectStatusTypes.h"
#include "GameLogic/Module/UpdateModule.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class CC3SuppressionUpdateModuleData : public UpdateModuleData
{
public:
	Real m_suppressability = 0.0f;
	UnsignedInt m_updateDelay = 30;            ///< frames
	UnsignedInt m_suppressionDuration = 90;    ///< frames
	AsciiString m_suppressedModifier;          ///< AttributeModifier assets
	AsciiString m_forceMoveModifier;
	ObjectStatusMaskType m_ignoreStatus;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class CC3SuppressionUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3SuppressionUpdate, "CC3SuppressionUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3SuppressionUpdate, CC3SuppressionUpdateModuleData )

public:
	CC3SuppressionUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's, if it has one
	static CC3SuppressionUpdate *of(const Object *obj);

	/// a Suppression effect reached it: `amount` for `frames`
	void suppress(Real amount, UnsignedInt frames);
	Bool isSuppressed() const { return m_suppressedOn; }

	virtual UpdateSleepTime update() override;

private:
	struct Given
	{
		Real amount;
		UnsignedInt until;	///< the frame it ends
	};
	std::vector<Given> m_given;
	UnsignedInt m_suppressedUntil;	///< the frame it ends (0: not)
	Bool m_suppressedOn;			///< AttributeModifierSuppressed on it
	Bool m_forceMoveOn;				///< AttributeModifierForceMove on it
	Bool m_looking;					///< awake (it sleeps when it has none)

	Bool ignores() const;
	void setModifier(const AsciiString &name, Bool &on, Bool want);
};

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E138 12-01, NBM-3 / NUG-1 / M-05: r34_results_C R34-10 (E2), r44_result_C-cont 8.2 (R44C-22: 839170's mask 4 the
	* enemies, E1; R44C-6: not a damage module, E2; SUPPRESSABILITY the attribute 29, E2); claude_docs/dmgpkg1_1201.md) Red Alert 3's
	* suppression, its own (not Command & Conquer 3's CC3SuppressionUpdate above): TheSuppressionManager ([CD8D10]) keeps the
	* SuppressionNuggets' entries by the firer's player (6F9D90: where it hit, its Radius times the firer's AREA_OF_EFFECT, its
	* Suppression, trunc(ceil(15 x DurationSeconds)) frames, the firer); each logic frame each entry a frame less, gone at 0 (4D99C0);
	* an object with a SuppressionUpdate (7112B0), every trunc(15 x UpdateDelay) frames, adds up the entries of the players its own
	* player has as enemies whose 2-D distance is under their radius (4E1110 / 4E0EC0: the data's TaperOff -1 and Arc 360, the whole
	* Suppression) and is hit when that comes to Suppressability x its SUPPRESSABILITY fold (29) or more; suppressed while hit or
	* before its end frame, the end frame SuppressionDuration from a hit only when it was in that state already (the original's: not
	* set the first time); suppressed, its AttributeModifierSuppressed on, off when not (6F75C0 / 6F7530; the force move modifier
	* never: dead in 1.12). No module (no new pooled class, the pool table stays 790): a table here of the objects whose Red Alert 3
	* GameObject has a SuppressionUpdate (read from the asset once a template, as RA3AI's DamageTracking, E132). STAND-IN: the entries'
	* frame and the looks due both before the objects' updates (the original's order: R44-01 (e), E0); the first look the frame after
	* the object was made; a disabled one looked at the next frame (as a sleepy update module); IgnoreSuppressionObjectStatus not read
	* (no data sets it); not saved (begins again after a load), not in the CRC (its modifier is). GGC_RA3_SUPPRESSION_OLD=1: none */
class RA3Suppression
{
public:
	/// rules 4 (Red Alert 3's) and GGC_RA3_SUPPRESSION_OLD not 1
	static Bool on();
	/// (6F9D90) a SuppressionNugget's entry for the firer's player: at that place, radius (times the firer's AREA_OF_EFFECT here),
	/// amount, seconds; nothing when off or without a firer
	static void addEntry(const Object *firer, const Coord3D &at, Real radius, Real amount, Real seconds);
	/// an object made (Object's constructor): kept when its GameObject has a SuppressionUpdate, looked at from the next frame
	static void created(const Object *obj);
	/// each logic frame before the objects' updates: the entries' frames (4D99C0), then the looks due (7112B0)
	static void update();
	/// (GameLogic::reset) none
	static void reset();
	/// (scenarios) suppressed now (the module's +0x28)
	static Bool isSuppressed(const Object *obj);
};
