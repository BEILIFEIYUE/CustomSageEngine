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

// RA3ActionManager.h -- Red Alert 3's part of what one object may do to another (ActionManager).

#pragma once

#include "Common/ActionManager.h"

class RA3ActionManager : public ActionManager
{
public:
	virtual ObjectShroudStatus getShroudOutOfReach() const override;

protected:
	virtual Bool isOtherSupplyDock( const Object *obj, const Object *dest, Int boxes, Bool &allows ) const override;
	virtual Bool subduedShutsDoors() const override;
	virtual Bool judgesParking( const Object *aircraft, const Object *airfield, Bool &parks ) const override;
	virtual Bool alwaysMayEnter( const ContainModuleInterface *contain, const Object *obj ) const override;
	virtual Bool squadMayEnter( const Object *obj, const Object *container ) const override;
	virtual Bool judgesAttack( const Object *obj, const Object *target, CommandSourceType commandSource, AbleToAttackType type, CanAttackResult &result ) const override;
	virtual Bool entersFactionStructures( const ContainModuleInterface *contain ) const override;
};
