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

// RA3Invisibility.h -- Red Alert 3's InvisibilityManager (GameLogic +0x18C; 4EEC90): the objects that have a reason to be
// invisible (a Mirage tank's field; a building's InvisibilityBehavior), looked at once a frame before every module. A reason
// is an InvisibilityTemplate and how long it lasts. Also where a detector's look at an object is kept (4F9A00).
// Red Alert 3 and Uprising. CSE_RA3_INVIS_MANAGER_OLD=1: RA3WeaponStatuses' field state, as before.
// ---------------------------------------------------------------------------

#pragma once

#include <vector>

#include "Common/AsciiString.h"
#include "Common/GameType.h"
#include "Common/ModelState.h"
#include "GameLogic/WeaponSetFlags.h"

class Object;
class SageFXList;
class Xfer;

//-------------------------------------------------------------------------------------------------
/// an InvisibilityTemplate asset (RA3 4832C0) or CC3 inline InvisibilityNugget (CC3 1.9 4E0141, 4DC095, 4BB21B)
struct RA3InvisibilityTemplate
{
	enum Options
	{
		OPT_ALLOW_NEAR_TREES                     = 1u << 0,
		OPT_DETECTED_BY_FRIENDLIES               = 1u << 1,
		OPT_DISCONTINUE_WHEN_REVEALED            = 1u << 2,
		OPT_UNTOGGLE_HIDDEN_WHEN_LEAVING_STEALTH = 1u << 3,
	};

	AsciiString m_name;
	std::vector<Int> m_forbiddenStatus;			///< +124 (RA3) / +184 (CC3): visible while it has one of them
	std::vector<Int> m_requiredStatus;			///< +204 (RA3): if any, visible without one of them
	Bool m_forbidsWeaponStates = TRUE;			///< +4 (RA3): the 15 weapon model conditions, the default

	// CC3 1.9 InvisibilityNugget fields (+0x00..+0xF8):
	ModelConditionFlags m_forbiddenConditions;			///< +0x00 (84 bytes)
	ModelConditionFlags m_forbiddenConditionExceptions;	///< +0x54 (84 bytes)
	WeaponSetFlags m_forbiddenWeaponSets;				///< +0xA8 (16 bytes)
	std::vector<Int> m_hintDetectableStates;			///< +0xE0
	const SageFXList *m_enteringStealthFX = nullptr;	///< +0xD8
	const SageFXList *m_leavingStealthFX = nullptr;		///< +0xDC
	Real m_camouflageDetectorOverride = -1.0f;			///< +0xCC
	Int m_invisibilityType = 0;							///< +0xD0: 0 STEALTH, 1 CAMOUFLAGE
	UnsignedInt m_options = 0;							///< +0xD4
	Real m_noStealthForAttackWindow = 0.0f;				///< +0xF4 (seconds)
	Bool m_requiresCanStealth = FALSE;					///< CC3 4DC095: requires OBJECT_STATUS_CAN_STEALTH
	Bool m_hasCustomConditions = FALSE;					///< CC3 4BB21B: evaluates m_forbiddenConditions / Exceptions

	void initCC3Defaults();
};

//-------------------------------------------------------------------------------------------------
class RA3InvisibilityManager
{
public:
	static Bool on();
	static Bool cc3On();

	static const RA3InvisibilityTemplate *find(const AsciiString &name);	///< nullptr: the game's data have none
	static void registerInlineTemplate(const RA3InvisibilityTemplate *tmpl);

	static void add(Object *obj, const RA3InvisibilityTemplate *why, UnsignedInt frames);	///< 4F98B0; 0: for good
	static void addCC3(Object *obj, const RA3InvisibilityTemplate *why, UnsignedInt frames, Real opacityMin, Real opacityMax);	///< CC3 4EFA34
	static Bool detect(Object *obj, const Object *by, UnsignedInt frames);	///< 4F9A00; TRUE: it was invisible until now
	static void update();																						///< 4EEC90

	static Bool isInvisible(const Object *obj);		///< 6FDA40 (the model condition INVISIBLE_STEALTH / CAMOUFLAGE)
	static Bool isDetected(const Object *obj);		///< 6FDA20 (the statuses 99, 100)
	static Bool getCC3FriendlyOpacity(const Object *obj, Real &opacity);	///< CC3 4C7042

	static void xfer(Xfer *xfer, const Object *obj);	///< the object's record
	static void reset();
};
