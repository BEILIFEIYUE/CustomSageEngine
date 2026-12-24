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

// CC3SupplyCenterDockUpdate.h -- Command & Conquer 3: a refinery's dock (SupplyCenterDockUpdate; 1.9: 60AE3A). A full
// harvester unloads over MinDockTime, a little each frame; while the player's storage buildings have no room it waits there
// (DistributedDeposit, 494BF0). The line at it: 5D72FC.
// (Not here: 5D7561's other factors on what the boxes are worth: the attribute modifiers', the difficulty's, BonusScience's.)

#pragma once

#include "GameLogic/Module/SupplyCenterDockUpdate.h"

//-------------------------------------------------------------------------------------------------
class CC3SupplyCenterDockUpdateModuleData : public SupplyCenterDockUpdateModuleData
{
public:
	Real m_minDockTime = 0.0f;			///< seconds
	Real m_objectsInLineWeight = 13.0f;	///< seconds
	Real m_valueMultiplier = 1.0f;
	Bool m_distributedDeposit = FALSE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
/** its module name key stays SupplyCenterDockUpdate's: what looks a refinery up by it finds this */
class CC3SupplyCenterDockUpdate : public SupplyCenterDockUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3SupplyCenterDockUpdate, "CC3SupplyCenterDockUpdate" )
	MAKE_CC3_MODULE_MACRO( CC3SupplyCenterDockUpdate )
	static ModuleData *friend_newModuleData( INI *ini );

public:
	CC3SupplyCenterDockUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's, if it has one
	static CC3SupplyCenterDockUpdate *of( const Object *obj );

	virtual Bool action( Object *docker, Object *drone = nullptr ) override;

	/// (frames) what the harvesters in line and the one docked cost the next
	Real getLineCost() const;

private:
	const CC3SupplyCenterDockUpdateModuleData *data() const { return static_cast<const CC3SupplyCenterDockUpdateModuleData *>(getModuleData()); }
	Bool hasRoomFor( UnsignedInt money ) const;
};
