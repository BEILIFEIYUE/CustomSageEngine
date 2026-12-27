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

// RA3SupplyCenterDockUpdate.h -- a refinery's dock (SupplyCenterDockUpdate; Red Alert 3 1.12: 7E1140, vtable C32950; Command &
// Conquer 3 1.9: vtable A92BCC): what the two games' have alike. Red Alert 3's own data has none (its refineries are
// QueueDocks) and no truck to unload there: what is unloaded (755490; 60AE3A) is the class's of the game that has both.

#pragma once

#include "GameLogic/Module/RA3DockUpdate.h"

//-------------------------------------------------------------------------------------------------
class RA3SupplyCenterDockUpdateModuleData : public RA3DockUpdateModuleData
{
public:
	Real m_minDockTime = 0.0f;			///< (+12) seconds
	Real m_objectsInLineWeight = 13.0f;	///< (+16) seconds
	Bool m_distributedDeposit = FALSE;	///< (+32)

	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
/** its module name key is SupplyCenterDockUpdate: what looks a refinery up by it (ActionManager::canTransferSuppliesAt) finds
	* this one */
class RA3SupplyCenterDockUpdate : public RA3DockUpdate
{
	MEMORY_POOL_GLUE_ABC( RA3SupplyCenterDockUpdate )

public:
	RA3SupplyCenterDockUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual NameKeyType getModuleNameKey() const override;

	/// (7B6960; 6551DF) the harvester docked there goes with it
	virtual void onCapture( Player *oldOwner, Player *newOwner ) override;

	/// (6EDF30; 5D72FC) frames: what the harvesters in line and the one docked cost the next
	Real getLineCost() const;

protected:
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
};
