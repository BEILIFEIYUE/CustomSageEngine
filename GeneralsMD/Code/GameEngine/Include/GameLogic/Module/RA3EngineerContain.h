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
// RA3EngineerContain.h -- OpenCNC (Red Alert 3, R5.8): Red Alert 3's EngineerContain. An engineer (who its
// PassengerFilter takes: the CanEnterFilter) gets in and is used up: an enemy's or a neutral building (a tech
// building) becomes his player's; his own or an ally's, when damaged, is repaired to full (and only then may he get
// in). The work is done the frame after he got in (update). FXForCapture / FXForRepair play on the building.
// (R6.9 (4)) The announcer: to the engineer's player the building's own "taken" announcement (RA3Eva defectingTowards:
// "hospital captured") or else EvaForCapture, to the one who lost it the building's defectingAway ("building stolen");
// a repair: EvaForRepair.
//
//   Behavior = RA3EngineerContain ModuleTag_RA3Contain
//     PassengerFilter = NONE +THING:AlliedEngineer +THING:SovietEngineer +THING:JapanEngineer
//     FXForCapture = RA3FX_FX_Building_Captured
//     FXForRepair = RA3FX_FX_Building_Repaired
//     EvaForCapture = EnemyBuildingCaptured
//     EvaForRepair = BuildingRepaired
//   End
//
// (R6.9 (2)) And Red Alert 3's InfiltratorContain (one or more on a building): a spy (who InfiltratorFilter takes, an
// enemy) gets in and is used up, and the building's player suffers each Infiltrate effect:
//   RADAR_FREEZE  his radar is off for Duration;
//   DISABLE       the building is off (disabled) for Duration;
//   STEAL_MONEY   Amount of his money goes to the spy's player (all he has when less; a fraction when below 1);
//   VISION        the spy's player sees what the building sees, for Duration (-1: while it stands);
//   ENERGY        his structures that Structures takes are off for Duration (no power from them);
//   RESET         the building's powers start charging again from nothing (a superweapon's);
//   VISION_UNITS  the spy's player sees what his units that Units takes see (for UnitDuration) and his structures that
//                 Structures takes (for Duration), the ones made meanwhile too;
//   PARALYZE      his units that Units takes are paralyzed for Duration;
//   KILL          the building dies.
// After it, no spy gets in for InfiltrateBlocked; FX plays on the building, the two players hear InfiltrateEva (the
// spy's, the building's). The effects are the building's: when it is gone, what it still does (vision, radar) ends.
//
//     InfiltratorFilter = NONE +THING:AlliedInfiltrationInfantry
//     InfiltrateBlocked = 2000
//     InfiltrateFX = RA3FX_FX_Building_Infiltrated_Generic
//     InfiltrateEva = EnemyBuildingInfiltrated OurBuildingInfiltrated
//     Infiltrate = VISION_UNITS                (each effect, with what follows it)
//     InfiltrateDuration = 30000
//     InfiltrateUnitDuration = 30000
//     InfiltrateAmount = 0
//     InfiltrateUnits = NONE +INFANTRY
//     InfiltrateStructures = NONE +THING:AlliedBarracks
//
// (R11.1 (2)) Captured, the building gets CaptureStatus; infiltrated, InfiltrateStatus (Red Alert 3's statuses: their
// ObjectStatusToSet, NO_REFUND).
//
//     CaptureStatus = NO_REFUND
//     InfiltrateStatus = NO_REFUND
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/OpenContain.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class FXList;

//-------------------------------------------------------------------------------------------------
class RA3EngineerContainModuleData : public OpenContainModuleData
{
public:
	const FXList *m_fxForCapture;
	const FXList *m_fxForRepair;
	AsciiString m_evaForCapture;   ///< (R6.9 (4))
	AsciiString m_evaForRepair;

	/// (R6.9 (2)) Red Alert 3's InfiltratorContain
	enum InfiltrateEffect { RADAR_FREEZE, DISABLE, STEAL_MONEY, VISION, ENERGY, RESET, VISION_UNITS, PARALYZE, KILL };
	struct Infiltration
	{
		Int effect = RADAR_FREEZE;
		UnsignedInt duration = 0;        ///< frames
		Bool forever = FALSE;            ///< (Duration -1)
		UnsignedInt unitDuration = 0;
		Real amount = 0.0f;
		WeaponObjectFilter units;
		WeaponObjectFilter structures;
	};
	std::vector<Infiltration> m_infiltrations;
	WeaponObjectFilter m_infiltratorFilter;
	UnsignedInt m_infiltrateBlocked;
	const FXList *m_infiltrateFX;
	AsciiString m_evaInfiltrating;
	AsciiString m_evaInfiltrated;
	/// (R11.1 (2)) Red Alert 3's statuses the building gets when captured (EngineerContain ObjectStatusToSet) or
	/// infiltrated (InfiltratorContain's): NO_REFUND (the Production Kickbacks pay nothing for it)
	std::vector<AsciiString> m_captureStatus;
	std::vector<AsciiString> m_infiltrateStatus;

	RA3EngineerContainModuleData();
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3EngineerContain : public OpenContain
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3EngineerContain, "RA3EngineerContain" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3EngineerContain, RA3EngineerContainModuleData )

public:
	RA3EngineerContain( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// (R6.9 (2)) also while the building is off (low on power: the battle lab, a superweapon)
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;
	virtual Bool isValidContainerFor( const Object *obj, Bool checkCapacity ) const override;
	virtual Bool isRA3EngineerContain() const override { return TRUE; }

	virtual void onDelete() override;

private:
	/// whether the engineer works for the building's player (or an ally): a repair, else a capture
	Bool isFriendly( const Object *engineer ) const;
	/// (R6.9 (2)) a spy (InfiltratorFilter takes him, an enemy)
	Bool isInfiltrator( const Object *obj ) const;
	/// (R6.9 (2)) what his getting in does
	void infiltrate( Object *spy );
	/// (R6.9 (2)) the effects that last: their end, and what to undo then
	void updateInfiltrations();
	void endInfiltration( size_t i );

	struct Lasting
	{
		Int entry = 0;                   ///< its Infiltration
		Int spy = -1;                    ///< the spy's player (index)
		Int victim = -1;                 ///< the building's player then
		UnsignedInt end = 0;             ///< (0: while the building stands)
		UnsignedInt unitEnd = 0;
		std::vector<ObjectID> spied;     ///< VISION, VISION_UNITS: whose vision the spy's player has
	};
	std::vector<Lasting> m_lasting;
	UnsignedInt m_blockedUntil;
	UnsignedInt m_nextScan;
};
