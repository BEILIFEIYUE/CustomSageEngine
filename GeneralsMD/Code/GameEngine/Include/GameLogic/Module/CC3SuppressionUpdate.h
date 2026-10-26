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
