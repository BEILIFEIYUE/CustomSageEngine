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

#pragma once

#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3GatherEjectUpdateModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_lifetime = 0;       ///< frames
	Int m_slots = 1;
	UnsignedInt m_scanTime = 6;
	Real m_heightOffGround = 0.0f;
	Real m_effectDistance = 0.0f;
	Real m_liftOffGroundDistance = 75.0f;
	Real m_gatherAcceleration = 0.01f;
	Coord3D m_rotationSpeed = {0.0f, 0.0f, 0.0f};
	Coord3D m_unitSpacing = {20.0f, 20.0f, 20.0f};
	WeaponObjectFilter m_filter;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3GatherEjectUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3GatherEjectUpdate, "RA3GatherEjectUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3GatherEjectUpdate, RA3GatherEjectUpdateModuleData )

public:
	RA3GatherEjectUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;

private:
	/// the group crushed (crush: what was lifted into it dies), the others let go
	void release(Bool crush);

	struct Held
	{
		ObjectID id = INVALID_ID;
		Real speed = 0;
		Int cell = 0;            ///< its place in the group (the nearest cells first)
		Bool lifted = FALSE;     ///< in the air (not dragged along the ground any more)
	};
	std::vector<Held> m_held;

	/// (the 88 bytes 7DE3B0 makes) a place of the group. Who takes one another has left finds it as that one left it, as in 1.12
	struct Cell
	{
		Matrix3D from = Matrix3D(true);		///< how it lay as it was lifted
		Coord3D start = { 0, 0, 0 };
		Real pitch = 0, yaw = 0;			///< how what is in it is turned: by its place in the group
		Real speed = 0;						///< the part of the way it makes a frame
		Real part = 0;						///< the part of the way it has made
		ObjectID id = INVALID_ID;
		Int state = ON_THE_GROUND;
		Bool turned = FALSE;				///< pitch and yaw are known
		Bool noCollisions = FALSE;			///< it had the status before
	};
	enum { ON_THE_GROUND = 0, RISING = 1, IN_PLACE = 2 };
	static Bool stepsAsOriginal();
	UpdateSleepTime step();
	void scan();
	Bool holds(const Object *obj) const;
	Cell *freeCell();
	void take(Cell &cell, Object *obj);
	void lift(Cell &cell, Object *obj);
	Coord3D placeOf(Cell &cell, Object *obj, const Coord3D &to);
	void move(Cell &cell, Object *obj, const Coord3D &to, Real age);
	void crush(Cell &cell, Object *obj);
	void drop(Object *obj, Bool dies);
	void letGo(Cell &cell, Object *obj);
	std::vector<Cell> m_cells;		///< Slots x Slots x Slots: by z, y, x
	Coord3D m_spin = { 0, 0, 0 };	///< (+52) how far the group has turned

	UnsignedInt m_end;
	UnsignedInt m_nextScan;
};
