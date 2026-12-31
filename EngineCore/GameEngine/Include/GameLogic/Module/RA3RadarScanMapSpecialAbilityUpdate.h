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

// RA3RadarScanMapSpecialAbilityUpdate.h -- an ability that finds things all over the map (RadarScanMapSpecialAbilityUpdate; Red
// Alert 3 1.12: 7C9990, 76AF80, 784A40; none of its units has it; the same in Command & Conquer 3 1.9: 631303, 619840, 631414)
// As it triggers, every thing one of its filters takes (719960): the player's memory of it in the fog goes, and the cell an
// IMMOBILE one stands on is uncovered for him till the ability is over

#pragma once

#include "Common/ModelState.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3RadarScanMapSpecialAbilityUpdateModuleData : public RA3SpecialAbilityUpdateModuleData
{
public:
	/// (6FE620) IntersectionFlagsFilter: one of each of those it names
	struct ScanFilter
	{
		Bool notOwn = TRUE;		///< (6FE690) UseLocalPlayerFilter: not the player's own things
		std::vector<Int> kinds;	///< KindOf, the game's own numbers
		std::vector<AsciiString> statuses;
		ModelConditionFlags conditions;
	};
	std::vector<ScanFilter> m_filters;	///< any of them

	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class RA3RadarScanMapSpecialAbilityUpdate : public RA3SpecialAbilityUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3RadarScanMapSpecialAbilityUpdate, "RA3RadarScanMapSpecialAbilityUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3RadarScanMapSpecialAbilityUpdate, RA3RadarScanMapSpecialAbilityUpdateModuleData )

public:
	RA3RadarScanMapSpecialAbilityUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void onDelete() override;

protected:
	virtual void onTriggered( Object *target, const Coord3D &at ) override;
	virtual void onEnded() override;
	/// a thing it has found, or is done with
	virtual void mark( Object *obj, Bool on ) { (void)obj; (void)on; }

private:
	Bool takes( const Object *obj ) const;

	std::vector<ObjectID> m_found;
	std::vector<Coord2D> m_uncovered;	///< whose cells it uncovered
	Int m_player = -1;					///< for whom
};
