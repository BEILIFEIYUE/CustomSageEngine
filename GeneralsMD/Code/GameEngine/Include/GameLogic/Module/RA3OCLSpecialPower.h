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
// RA3OCLSpecialPower.h -- 1:1 module for OCLSpecialPower.xsd (independent of
// Zero Hour OCLSpecialPower).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/RA3ObjectFilter.h"

#include <vector>

class RA3ObjectCreationList;
class RA3PlayerTech;

enum RA3OCLCreateLocType CPP_11(: Int)
{
	RA3_OCL_CREATE_AT_EDGE_NEAR_SOURCE,
	RA3_OCL_CREATE_AT_EDGE_NEAR_TARGET,
	RA3_OCL_CREATE_AT_LOCATION,
	RA3_OCL_USE_OWNER_OBJECT,
	RA3_OCL_CREATE_ABOVE_LOCATION,
	RA3_OCL_CREATE_AT_EDGE_FARTHEST_FROM_TARGET,
	RA3_OCL_CREATE_AT_EDGE_ALONG_PATH_LINE,
	RA3_OCL_CREATE_AT_EDGE_NEAR_TARGET_AND_MOVE,	///< (7C8BB0, 64A948: 2) as near the target, and what is made is told of it

	RA3_OCL_CREATE_LOC_COUNT
};

//-------------------------------------------------------------------------------------------------
class RA3OCLSpecialPowerModuleData : public RA3SpecialPowerModuleData
{
public:
	struct Upgrades
	{
		const RA3PlayerTech *m_playerTech = nullptr;
		const RA3ObjectCreationList *m_ocl = nullptr;
	};

	std::vector<Upgrades> m_upgradeOCL;
	const RA3ObjectCreationList *m_defaultOCL = nullptr;
	const RA3ObjectCreationList *m_destinationOCL = nullptr;
	RA3OCLCreateLocType m_createLoc = RA3_OCL_CREATE_AT_EDGE_NEAR_SOURCE;
	Real m_createOffset = 0.0f;
	Int m_place = -1;					///< CreateLocation by its number in Red Alert 3's data (Place)
	RA3ObjectFilter m_nearestSecondary;
	Bool m_isOCLAdjustPositionToPassable = FALSE;
	AsciiString m_referenceThingName;

	RA3OCLSpecialPowerModuleData();
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3OCLSpecialPower : public RA3SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3OCLSpecialPower, "RA3OCLSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3OCLSpecialPower, RA3OCLSpecialPowerModuleData )

public:
	RA3OCLSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void doSpecialPower( UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtPoints( const Coord3D *points, Int count, UnsignedInt commandOptions ) override;
	virtual const ThingTemplate *getReferenceThingTemplate() const override;

	/// 1.12's steps (7C8BB0). GGC_RA3_OCL_POWER_OLD=1, and Command & Conquer 3's games: RA3OCLSpecialPowerOld.inl
	static Bool ownSteps();

protected:
	/// OCLCreateLocType, in the schema's order
	enum Place { EDGE_NEAR_SOURCE, EDGE_NEAR_TARGET, EDGE_NEAR_TARGET_AND_MOVE, AT_TARGET, AT_OWNER, ABOVE_TARGET, EDGE_FARTHEST, NEAREST_SPAWN_POINT,
	             FROM_SECONDARY, AT_EACH_SECONDARY, EDGE_ALONG_PATH_LINE, EDGE_NEAR_SECONDARY, OFFSET, OFFSET_AND_MOVE, OFFSET_TO_SECONDARY_AND_MOVE };
	Place place() const;
	void make( const Coord3D &where, const Coord3D *second );
	void makeAt( const Coord3D &target );
	std::vector<ObjectID> keepMade( ObjectID first );
	const Object *nearestSecondary( const Coord3D &from ) const;
	Bool nearestSpawnPoint( const Coord3D &from, Coord3D &spot ) const;
	Coord3D offsetTowards( const Coord3D &target, const Coord3D &to ) const;
	void doSpecialPowerOld( UnsignedInt commandOptions );
	void doSpecialPowerAtObjectOld( Object *obj, UnsignedInt commandOptions );
	void doSpecialPowerAtLocationOld( const Coord3D *loc, Real angle, UnsignedInt commandOptions );
	const RA3ObjectCreationList *findOCL() const;
	static void ra3SnapToPathCell( Coord3D *p );
	/// (7C8BB0: 6940E0; Command & Conquer 3's 64A948: 6FF8D7) a place on the map's edge, to a free path cell near it
	virtual void snapEdgePlace( Coord3D *p ) const { ra3SnapToPathCell( p ); }
	static Bool ra3SecondaryOn();
	Bool ra3OffsetStart( const Coord3D &target, Coord3D *start ) const;
};
