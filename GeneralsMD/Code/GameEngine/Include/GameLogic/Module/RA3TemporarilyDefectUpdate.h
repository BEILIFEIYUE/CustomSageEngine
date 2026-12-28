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
// RA3TemporarilyDefectUpdate.h -- 1:1 SAGE 2.0 base module for
// TemporarilyDefectUpdate.xsd (RA3 1.12 IDA: create 0x007E19E0, ctor 0x006F7710,
// xfer 0x006F77B0, update 0x007D7740, temporarilyDefect 0x007BC870,
// isDefectionOver 0x00741390, changeHandsOrDefect 0x007C2C60,
// stopTemporarilyDefecting 0x007D0A00).
// Gated by GGC_LOGIC_ENV("GGC_RA3_TEMP_DEFECT_OLD").
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"

class Team;

//-------------------------------------------------------------------------------------------------
class RA3TemporarilyDefectUpdateModuleData : public UpdateModuleData
{
public:
	/// Binary offset +8 (XV_UINT): raw logic frame count at 15 FPS (e.g. 300 = 20s, 100 = 6.67s).
	UnsignedInt m_defectionFrameCount = 0;

	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class RA3TemporarilyDefectUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3TemporarilyDefectUpdate, "RA3TemporarilyDefectUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3TemporarilyDefectUpdate, RA3TemporarilyDefectUpdateModuleData )

public:
	RA3TemporarilyDefectUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3TemporarilyDefectUpdate *of( const Object *obj );
	static Bool ra3TempDefectOn();

	/// (RA3 0x007BC870, KW 0x0069A300) Begins temporary defection to sourceObj's team.
	/// Ignored if already defecting (m_returnFrame != 0 or status TEMPORARILY_DEFECTED on).
	void temporarilyDefect( Object *sourceObj, UnsignedInt overrideReturnFrame = 0 );

	/// (RA3 0x007C2C60, KW 0x0069B3FF) Shared entry point used by DominateEnemySpecialPower
	/// and container/horde defection propagation.
	static void changeHandsOrDefect( Object *target, Object *caster, Bool permanentlyConvert );

	/// (RA3 0x007D0A00, KW 0x0069F363) Restores original team and clears TEMPORARILY_DEFECTED.
	static void stopTemporarilyDefecting( Object *obj );

	/// (KW 0x0069B52A) Synchronizes a newly spawned/added horde member with a defecting squad.
	static void transferMemberDefection( Object *squad, Object *member );

	Bool isActivelyDefecting() const { return m_returnFrame != 0; }
	UnsignedInt getReturnFrame() const { return m_returnFrame; }
	ObjectID getDefectorSourceID() const { return m_defectorSourceID; }
	void markExternallyRestored() { m_externallyRestored = TRUE; }

	virtual UpdateSleepTime update() override;
	/// (RA3 0x007114B0, KW 0x00665AA8) Processes while DISABLED_HELD (bit 3 = 0x8).
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return MAKE_DISABLED_MASK( DISABLED_HELD ); }

protected:
	const RA3TemporarilyDefectUpdateModuleData *defectData() const { return getRA3TemporarilyDefectUpdateModuleData(); }

	virtual Bool tempDefectEnabled() const;
	virtual Team *resolveDefectorTeam( Object *sourceObj ) const;
	virtual Team *resolvePermanentTeam( Object *caster ) const;
	virtual Team *resolveFallbackOriginalTeam( Object *obj ) const;
	virtual void propagateDefectionToContained( Object *target, Object *caster ) const;
	virtual void onDefectionEnteredAI( Object *target, Bool permanentlyConvert ) const;
	virtual void onDefectionStoppedAI( Object *obj ) const;

	Bool isDefectionOver();
	void restoreSavedOriginalTeam( Object *obj );

	UnsignedInt m_returnFrame = 0;          ///< (RA3 +0x24, KW +0x28) Expiration frame
	UnsignedInt m_startFrame = 0;           ///< (RA3 +0x28, KW +0x2C) Frame defection started
	ObjectID m_defectorSourceID = INVALID_ID; ///< (RA3 +0x2C, KW +0x30) Dominator/caster ObjectID
	Bool m_externallyRestored = FALSE;      ///< (RA3 +0x30, KW +0x34) Set by stopTemporarilyDefecting
	AsciiString m_savedOriginalTeamName;    ///< Preserved pre-defection team name for safe restoration
};
