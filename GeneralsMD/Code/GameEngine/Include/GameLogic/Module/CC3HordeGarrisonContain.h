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
// CC3HordeGarrisonContain.h -- OpenCNC (Command & Conquer 3, Kane's Wrath: multi-game 1.3.9): a building infantry squads
// garrison (the games' HordeGarrisonContain: the civilian buildings, the bunkers).
//
// The engine's GarrisonContain with its fields (the import writes the games' module as this one), and the squads'
// members going with their squads, as in a transport (CC3HordeTransportContain.h):
//   - a squad gets in taking one place of ContainMax; its members get in with it (CC3HordeContain::membersIn) and take
//     none: what is inside, as the building counts it (how full it is, whose it is, neutral again when it is empty), is
//     the squads and the units of their own;
//   - inside, the members take targets and fire from its fire points (FirePointBone) as any garrison's soldiers;
//   - an order to everyone to get out goes to the squads and the units of their own: when a squad gets out its members
//     come out with it (CC3HordeContain::membersOut) and go back to their places; when the building is destroyed they
//     come out alive (unless it kills its passengers).
//
//   Behavior = CC3HordeGarrisonContain ModuleTag_RA3Contain
//     ContainMax = 3
//     PassengerFilter = ANY +INFANTRY
//     AllowNeutralInside = Yes
//     AllowOwnPlayerInsideOverride = Yes
//     FirePointBone = BONEGARRISON
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/GarrisonContain.h"

//-------------------------------------------------------------------------------------------------
class CC3HordeGarrisonContainModuleData : public GarrisonContainModuleData
{
public:
	Coord3D m_entryPosition;		///< (5D27B4) where one gets in and comes out at, from its middle, turned as it is
	Coord3D m_exitOffset;			///< (5D2826) where one that comes out walks to
	UnsignedInt m_exitDelay;		///< (5C1ED3) frames between two that come out (0: all at once)

	CC3HordeGarrisonContainModuleData() : m_exitDelay(0)
	{
		m_entryPosition.zero();
		m_exitOffset.zero();
	}

	static void buildFieldParse( MultiIniFieldParse &p )
	{
		GarrisonContainModuleData::buildFieldParse( p );
		static const FieldParse dataFieldParse[] =
		{
			{ "EntryPosition", INI::parseCoord3D, nullptr, offsetof( CC3HordeGarrisonContainModuleData, m_entryPosition ) },
			{ "ExitOffset", INI::parseCoord3D, nullptr, offsetof( CC3HordeGarrisonContainModuleData, m_exitOffset ) },
			{ "ExitDelayFrames", INI::parseUnsignedInt, nullptr, offsetof( CC3HordeGarrisonContainModuleData, m_exitDelay ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		p.add( dataFieldParse );
	}
};

//-------------------------------------------------------------------------------------------------
class CC3HordeGarrisonContain : public GarrisonContain
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3HordeGarrisonContain, "CC3HordeGarrisonContain" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3HordeGarrisonContain, CC3HordeGarrisonContainModuleData )

public:
	CC3HordeGarrisonContain( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's module of this kind, if it has one
	static CC3HordeGarrisonContain *of(const Object *obj);

	/// what is inside, the squads' members left out
	virtual UnsignedInt getContainCount() const override;
	/// a member: when its squad is in it (5FB86A)
	virtual Bool isValidContainerFor( const Object *obj, Bool checkCapacity ) const override;
	virtual Bool isExitBusy() const override;
	/// a squad: its members first (63F996)
	virtual void exitObjectViaDoor( Object *exitObj, ExitDoorType exitDoor ) override;
	virtual void onContaining( Object *obj, Bool wasSelected ) override;
	virtual void onRemoving( Object *obj ) override;
	/// everyone out: the squads and the units of their own (the members go with their squads)
	virtual void orderAllPassengersToExit( CommandSourceType commandSource, Bool instantly ) override;

private:
	UnsignedInt m_exitBusyUntil;
};
