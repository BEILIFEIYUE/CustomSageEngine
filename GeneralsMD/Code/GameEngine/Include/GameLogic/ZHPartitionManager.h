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

// ZHPartitionManager.h -- Zero Hour's partition manager: how it finds a place, the threat in the cells. Its code is in
// PartitionManager.cpp.

#pragma once

#include "GameLogic/PartitionManager.h"

class AIUpdateInterface;

class ZHPartitionManager : public PartitionManager
{
public:
	virtual void getGridExtent( Region3D *extent ) const override;
	virtual Bool findPositionAround( const Coord3D *center,
													 const FindPositionOptions *options,
													 Coord3D *result ) override;
	virtual void doThreatAffect( Real centerX, Real centerY, Real radius, UnsignedInt threatVal, PlayerMaskType playerMask ) override;
	virtual void undoThreatAffect( Real centerX, Real centerY, Real radius, UnsignedInt threatVal, PlayerMaskType playerMask ) override;

private:
	/// used to validate the positions for findPositionAround family of methods
	Bool tryPosition( const Coord3D *center, Real dist, Real angle,
										const FindPositionOptions *options, Coord3D *result );
	/// whether obj, with its ai, may find a path to pos
	Bool mayReach( const Object *obj, const AIUpdateInterface *ai, const Coord3D &pos ) const;
};
