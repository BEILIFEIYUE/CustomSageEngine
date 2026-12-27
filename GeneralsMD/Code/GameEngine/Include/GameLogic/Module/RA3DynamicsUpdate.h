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
// RA3DynamicsUpdate.h -- 1:1 module for DynamicsUpdate.xsd
// (retail DynamicsUpdate ctor 0x008E4770, hash 0x155A87BB).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"

//-------------------------------------------------------------------------------------------------
class RA3DynamicsUpdateModuleData : public UpdateModuleData
{
public:
	Int m_motion = 0;
	Int m_collision = 0;
	Int m_intuitiveCollision = 0;
	Int m_contactTag = 0;
	Int m_drawPriority = 0;
	Bool m_hasVolume = FALSE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3DynamicsUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3DynamicsUpdate, "RA3DynamicsUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3DynamicsUpdate, RA3DynamicsUpdateModuleData )

public:
	RA3DynamicsUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3DynamicsUpdate *of( const Object *obj );

	/// (Uprising 0x922B00) thrown: with that velocity (a second), falling by gravity (a second squared), till it touches the ground or
	/// something; then its collide modules are told. thrower: what it does not touch. STAND-IN for a rigid body: see the .cpp's head
	void launch( const Coord3D &velocity, Real gravity, ObjectID thrower );
	Bool isFlying() const { return m_flying; }

	virtual UpdateSleepTime update() override;

private:
	Object *touched( const Coord3D &at ) const;

	Bool m_flying = FALSE;
	Coord3D m_from = { 0.0f, 0.0f, 0.0f };
	Coord3D m_velocity = { 0.0f, 0.0f, 0.0f };
	Real m_gravity = 0.0f;
	UnsignedInt m_launched = 0;
	ObjectID m_thrower = INVALID_ID;
};
