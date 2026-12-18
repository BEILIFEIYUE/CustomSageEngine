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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: OCLSpecialPower.h ////////////////////////////////////////////////////////////////////////
// Author: Colin Day, April 2002
// Desc:   Special powers that are driven by object creation lists
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// USER INCLUDES //////////////////////////////////////////////////////////////////////////////////
#include "GameLogic/Module/SpecialPowerModule.h"
#include "Common/Science.h"
#include "GameLogic/WeaponEffect.h"	// OpenCNC (rules 4, E270 12-16, PP_SECONDARY) the nearest secondary object's filter

// FORWARD REFERENCES /////////////////////////////////////////////////////////////////////////////
class ObjectCreationList;

enum OCLCreateLocType CPP_11(: Int)
{
	CREATE_AT_EDGE_NEAR_SOURCE,
	CREATE_AT_EDGE_NEAR_TARGET,
	CREATE_AT_LOCATION,
	USE_OWNER_OBJECT,
	CREATE_ABOVE_LOCATION,
	CREATE_AT_EDGE_FARTHEST_FROM_TARGET,
	RA3_CREATE_AT_EDGE_ALONG_PATH_LINE,	///< OpenCNC (Red Alert 3, R6.7 (5)): at the map's edge behind the target, on the line
	                                    ///< the power goes along (its angle, else from the user to the target)

	OCL_CREATE_LOC_COUNT
};

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
class OCLSpecialPowerModuleData : public SpecialPowerModuleData
{

public:

	struct Upgrades
	{
		ScienceType									m_science;
		const ObjectCreationList*		m_ocl;

		Upgrades() : m_science(SCIENCE_INVALID), m_ocl(nullptr)
		{
		}
	};

	std::vector<Upgrades>			m_upgradeOCL;
	const ObjectCreationList*	m_defaultOCL;
	const ObjectCreationList*	m_ra3DestinationOCL;	///< OpenCNC (Red Alert 3, R6.7): made at the target too (DestinationOCL: a beacon)
	OCLCreateLocType					m_createLoc;
	/// OpenCNC (rules 4, E270 12-16, the fifth cycle's no. 6 PP_SECONDARY: R52-26 = R52B-3; the data: PlayerSpellBook.xml's three
	/// ModuleTag_FinalSquadronL1..3, CreateLocation CREATE_AT_OFFSET_FROM_TARGET_ALONG_SECONDARY_OBJECT_VECTOR_AND_MOVE_TO_TARGET,
	/// CreateLocationOffset 3000, NearestSecondaryObjectFilter SAME_PLAYER JapanConstructionYard, E2) RA3CreateLocationOffset (0: not
	/// that CreateLocation) and RA3NearestSecondary (the filter). Read only under rules 4 (OCLSpecialPower::ra3OffsetStart)
	Real m_ra3CreateOffset = 0.0f;
	WeaponObjectFilter m_ra3NearestSecondary;
	Bool											m_isOCLAdjustPositionToPassable; ///< Adjust target to nearest Passable cell

	//We need to know what the final product is going to be for script placement calculations
	//for construction sites like the sneak attack.
	AsciiString				m_referenceThingName;

	OCLSpecialPowerModuleData();
	static void buildFieldParse(MultiIniFieldParse& p);

};

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
class OCLSpecialPower : public SpecialPowerModule
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( OCLSpecialPower, "OCLSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( OCLSpecialPower, OCLSpecialPowerModuleData )

public:

	OCLSpecialPower( Thing *thing, const ModuleData* moduleData );
	// virtual destructor prototype provided by memory pool object

	virtual void doSpecialPower( UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) override;
	/// OpenCNC (rules 4, E133 12-01, BTN-2's logic half / R44A-15: r44_result_A-cont 8.3; 709EB0; GGC_RA3_SWEEP_PATHLINE_OLD) at more
	/// places than one: RA3_CREATE_AT_EDGE_ALONG_PATH_LINE from its first two (the start at the playable area's edge behind the
	/// first, the OCL there to the second, then the power at the second); else each in turn (the base's)
	virtual void ra3DoSpecialPowerAtPoints( const Coord3D *points, Int count, UnsignedInt commandOptions ) override;

	//If the special power launches a construction site, we need to know the final product for placement purposes.
	virtual const ThingTemplate* getReferenceThingTemplate() const override;

protected:

	const ObjectCreationList* findOCL() const;
	/// OpenCNC (rules 4, E133 12-01; 6940E0: r44_result_A-cont 8.5) a place put on the original's 20-unit pathfinding cell (+2)
	static void ra3SnapToPathCell( Coord3D *p );
	/// OpenCNC (rules 4, E270 12-16, the fifth cycle's no. 6 PP_SECONDARY: R52-26 = R52B-3; 7C8BB0 case 14 -> 709D90 -> 6940E0, E2 + E1;
	/// t51e fs-1 / fs-2, E3) a Red Alert 3 game of rules 4 with GGC_RA3_PP_SECONDARY_OLD not 1
	static Bool ra3SecondaryOn();
	/// (E270, PP_SECONDARY) where its OCL's objects are made for the target: FALSE: no CreateLocationOffset, the switch 1, or the target
	/// on the secondary object (nothing done: at the target, as before)
	Bool ra3OffsetStart( const Coord3D &target, Coord3D *start ) const;
};
