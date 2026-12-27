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
// RA3TrackDamage.h -- 1:1 module for TrackDamage.xsd
// (retail TrackDamage ctor 0x007092E0, hash 0xD554889D).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/DamageModule.h"
#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3TrackDamageModuleData : public DamageModuleData
{
public:
	UnsignedInt m_timeToTrackFrames = 0;
	Bool m_instantWeaponsOnly = FALSE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3TrackDamage : public DamageModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3TrackDamage, "RA3TrackDamage" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3TrackDamage, RA3TrackDamageModuleData )

public:
	struct DamageRecord
	{
		ObjectID attackerID = INVALID_ID;
		Real amount = 0.0f;
		UnsignedInt frame = 0;
		Bool instant = TRUE;		///< (+8) its weapon hit by itself, not what the weapon threw
	};
	/** 752050 (E1): the damage of the last so many frames, all of it or the instant one's alone. The skirmish AI asks it in 1.12 (8999C0);
		ours does not yet */
	Real damageOf( UnsignedInt frames, Bool all );

	RA3TrackDamage( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3TrackDamage *of( const Object *obj );
	static Bool knowsShots();		///< by the weapon that was fired and the one that did it. GGC_RA3_TRACK_INSTANT_OLD=1: not

	virtual void onDamage( DamageInfo *damageInfo ) override;
	virtual void onHealing( DamageInfo *damageInfo ) override { (void)damageInfo; }
	virtual void onBodyDamageStateChange( const DamageInfo *, BodyDamageType, BodyDamageType ) override {}

	const std::vector<DamageRecord> &getRecords() const { return m_records; }

private:
	void dropOld();
	std::vector<DamageRecord> m_records;
};
