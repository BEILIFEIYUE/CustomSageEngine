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
// RA3DisguiseUpdate.h -- OpenCNC (Red Alert 3, R5.10): Red Alert 3's SpecialDisguiseUpdate. The disguise itself is
// the engine's (the object's StealthUpdate with DisguisesAsTeam: it looks like what it is disguised as, and the players
// that one is not an enemy of do not take it as a target); this module says when:
//   - its special power at an object (the spy at an infantryman, the Sudden transport at a vehicle): after UnpackTime
//     it is disguised as that one (as what that one is disguised as, if it is);
//   - PropDisguise (the Mirage tank: a tree, the neutral player's): once it has stood still and not attacked for
//     AutoDelay, it is disguised as that by itself; moving or attacking ends it. Which tree (2026-10-28,
//     ScanRadiusForPropDisguise and TerrainData): the nearest tree within PropScanRadius (a map object that topples:
//     Red Alert 3's KindOf CAN_TOPPLE, which the import files as EditorSorting SHRUBBERY), as the original disguises
//     next to a palm as a palm (test2 f7186); without one, the TerrainDisguise for the kind of ground it stands on
//     (TerrainClassType, asked of the terrain drawing: setTerrainClassQuery); else PropDisguise;
//   - never while one of PreventStatus is on (its special power's PreventConditions: Red Alert 3's statuses, the
//     engine's, or REALLYDAMAGED).
//
//   Behavior = RA3DisguiseUpdate ModuleTag_RA3Disguise
//     SpecialPowerTemplate = RA3_SpecialPower_PrimageDisguise
//     UnpackTime = 0
//     PropDisguise = PrimageDisguise_Tree01
//     PropScanRadius = 250
//     TerrainDisguise = 4 PrimageDisguise_Tree01     ; (TerrainClassType: Grass)
//     AutoDelay = 1000
//     PreventStatus = GENERIC_TOGGLE_STATE REALLYDAMAGED INVISIBLE_DETECTED
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "GameLogic/Module/SpecialPowerUpdateModule.h"
#include "Common/DisabledTypes.h"	// OpenCNC (rules 4, E256 12-14, DISGUISE_DISABLE_REVEAL) ra3NoteDisabled

#include <vector>

class SpecialPowerTemplate;

//-------------------------------------------------------------------------------------------------
class RA3DisguiseUpdateModuleData : public UpdateModuleData
{
public:
	const SpecialPowerTemplate *m_specialPowerTemplate = nullptr;
	UnsignedInt m_unpackTime = 0;           ///< frames
	AsciiString m_propDisguise;
	Real m_propScanRadius = 0.0f;           ///< (2026-10-28) where it looks for a tree to look like
	std::vector<std::pair<Int, AsciiString>> m_terrainDisguise;   ///< (2026-10-28) TerrainClassType, the prop
	UnsignedInt m_autoDelay = 30;           ///< frames
	std::vector<AsciiString> m_preventStatus;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, round 24 D 24.9 (c)): the object's disguise as a prop is its state machine's (mode 12's 2000:
/// RA3FsmTable.cpp), not the module's own AutoDelay; FALSE with GGC_RA3_DISGUISE_FSM_OLD=1 or without that machine
Bool ra3DisguiseByMachine( const Object *obj );

class RA3DisguiseUpdate : public SpecialPowerUpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3DisguiseUpdate, "RA3DisguiseUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3DisguiseUpdate, RA3DisguiseUpdateModuleData )

public:
	RA3DisguiseUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual SpecialPowerUpdateInterface *getSpecialPowerUpdateInterface() override { return this; }

	// SpecialPowerUpdateInterface
	virtual Bool initiateIntentToDoSpecialPower( const SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj,
		const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions ) override;
	virtual Bool isSpecialAbility() const override { return TRUE; }
	virtual Bool isSpecialPower() const override { return TRUE; }
	virtual Bool isActive() const override { return m_target != INVALID_ID; }
	virtual CommandOption getCommandOption() const override { return (CommandOption)0; }
	virtual Bool doesSpecialPowerHaveOverridableDestinationActive() const override { return FALSE; }
	virtual Bool doesSpecialPowerHaveOverridableDestination() const override { return FALSE; }
	virtual void setSpecialPowerOverridableDestination( const Coord3D * ) override {}
	virtual Bool isPowerCurrentlyInUse( const CommandButton * = nullptr ) const override { return m_target != INVALID_ID; }
	virtual Bool ra3IsForPower( const SpecialPowerTemplate *sp ) const override { return sp != nullptr && getRA3DisguiseUpdateModuleData()->m_specialPowerTemplate == sp; }

	virtual UpdateSleepTime update() override;

	/// (2026-10-28) the terrain drawing's answer to what kind of ground is at a place (Red Alert 3's TerrainClassType;
	/// 0 unknown). Without one (headless), TerrainDisguise is not used
	typedef Int (*TerrainClassQuery)(Real x, Real y);
	static void setTerrainClassQuery(TerrainClassQuery q);

	/// OpenCNC (rules 4, round 24 D 24.9 (c)): for mode 12's 2000 UnitAIDisguiseState (RA3FsmTable.cpp): the object's
	/// module (nullptr: none), whether its disguise as a prop may be used now (7F54F0's 83FA00: it has one, a stealth
	/// module, and none of PreventStatus is on), whether it is disguised, and the disguise on / off
	static RA3DisguiseUpdate *of( Object *obj );
	Bool ra3PropUsable() const;
	Bool ra3PropDisguised() const;
	void ra3DisguiseAsProp() { disguiseAsProp(); }
	void ra3Undisguise();
	/// OpenCNC (rules 4, E256 12-14, the fourth cycle's no. 6 DISGUISE_DISABLE_REVEAL: R51-80 = R51E-60, 753C70, E2 + E1) obj was just put
	/// disabled by type (Object::setDisabledUntil, the type's bit from off to on): a non-infantry obj with this module loses its disguise
	/// now for the original's types 1 / 2 / 4 / 5 (USER_PARALYZED, EMP, PARALYZED, UNMANNED: ours PARALYZED, EMP, UNMANNED and the
	/// freeze's SUBDUED, FREEZE_TYPE's type 1). A Red Alert 3 game of rules 4 with GGC_RA3_DISGUISE_DISABLE_REVEAL_OLD not 1
	static void ra3NoteDisabled( Object *obj, DisabledType type );

private:
	Bool prevented() const;
	Bool busy() const;
	const ThingTemplate *propToLookLike() const;
	void disguiseAsProp();

	ObjectID m_target = INVALID_ID;   ///< the object it is about to look like
	UnsignedInt m_triggerFrame = 0;   ///< when (unpacked)
	UnsignedInt m_stillSince = 0;     ///< (PropDisguise) since when it has stood still and not attacked; 0 not
};
