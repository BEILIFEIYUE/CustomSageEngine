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
// RA3DynamicsUpdate.cpp -- 1:1 module for DynamicsUpdate.xsd
// (retail DynamicsUpdate ctor 0x008E4770, hash 0x155A87BB).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3DynamicsUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"

//-------------------------------------------------------------------------------------------------
void RA3DynamicsUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Motion",             INI::parseInt,  nullptr, offsetof(RA3DynamicsUpdateModuleData, m_motion) },
		{ "Collision",          INI::parseInt,  nullptr, offsetof(RA3DynamicsUpdateModuleData, m_collision) },
		{ "IntuitiveCollision", INI::parseInt,  nullptr, offsetof(RA3DynamicsUpdateModuleData, m_intuitiveCollision) },
		{ "ContactTag",         INI::parseInt,  nullptr, offsetof(RA3DynamicsUpdateModuleData, m_contactTag) },
		{ "DrawPriority",       INI::parseInt,  nullptr, offsetof(RA3DynamicsUpdateModuleData, m_drawPriority) },
		{ "HasVolume",          INI::parseBool, nullptr, offsetof(RA3DynamicsUpdateModuleData, m_hasVolume) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3DynamicsUpdate::RA3DynamicsUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	setWakeFrame( getObject(), UPDATE_SLEEP_FOREVER );
}

//-------------------------------------------------------------------------------------------------
RA3DynamicsUpdate::~RA3DynamicsUpdate()
{
}

//-------------------------------------------------------------------------------------------------
RA3DynamicsUpdate *RA3DynamicsUpdate::of( const Object *obj )
{
	static const NameKeyType key = NAMEKEY("RA3DynamicsUpdate");
	return obj ? static_cast<RA3DynamicsUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
/// (a test aid, prints only) GGC_RAU_THROW_LOG=1
static Bool throwLog()
{
	static const Bool on = getenv( "GGC_RAU_THROW_LOG" ) != nullptr && getenv( "GGC_RAU_THROW_LOG" )[0] == '1';
	return on;
}

void RA3DynamicsUpdate::launch( const Coord3D &velocity, Real gravity, ObjectID thrower )
{
	m_from = *getObject()->getPosition();
	m_velocity = velocity;
	m_gravity = gravity;
	m_thrower = thrower;
	m_launched = TheGameLogic->getFrame();
	m_flying = TRUE;
	RA3WeaponStatuses::set( getObject(), "DYNAMICS_SIMULATION_ACTIVE", TRUE );	// (status 74)
	setWakeFrame( getObject(), UPDATE_SLEEP_NONE );
	if (throwLog())
		fprintf( stderr, "[ra3throw] frame %u %u %s from %.0f %.0f %.0f at %.0f %.0f %.0f a second\n", m_launched, (unsigned)getObject()->getID(),
			getObject()->getTemplate()->getName().str(), m_from.x, m_from.y, m_from.z, velocity.x, velocity.y, velocity.z );
}

//-------------------------------------------------------------------------------------------------
/// what it runs into there (nullptr: nothing): not its thrower nor another one flying (0x7E8CB0 leaves those out)
Object *RA3DynamicsUpdate::touched( const Coord3D &at ) const
{
	const Object *obj = getObject();
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( &at, obj->getGeometryInfo().getBoundingSphereRadius(),
		FROM_BOUNDINGSPHERE_3D, nullptr, ITER_SORTED_NEAR_TO_FAR );
	MemoryPoolObjectHolder hold( iter );
	for (Object *o = iter->first(); o; o = iter->next())
		if (o != obj && o->getID() != m_thrower && !o->isEffectivelyDead() && !o->isKindOf( KINDOF_NO_COLLIDE ) &&
			!o->getStatusBits().test( OBJECT_STATUS_NO_COLLISIONS ) && !RA3WeaponStatuses::isOn( o, "DYNAMICS_SIMULATION_ACTIVE" ) &&
			ThePartitionManager->geomCollidesWithGeom( &at, obj->getGeometryInfo(), obj->getOrientation(), o->getPosition(),
				o->getGeometryInfo(), o->getOrientation() ))
			return o;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3DynamicsUpdate::update()
{
	if (!m_flying)
		return UPDATE_SLEEP_FOREVER;
	Object *obj = getObject();
	const Real t = (Real)(TheGameLogic->getFrame() - m_launched) / (Real)LOGICFRAMES_PER_SECOND;
	Coord3D at;
	at.x = m_from.x + m_velocity.x * t;
	at.y = m_from.y + m_velocity.y * t;
	at.z = m_from.z + m_velocity.z * t - m_gravity * 0.5f * t * t;
	Real floor = TheTerrainLogic->getGroundHeight( at.x, at.y );
	Real water = 0.0f;
	if (TheTerrainLogic->isUnderwater( at.x, at.y, &water ) && water > floor)
		floor = water;
	const Bool down = at.z <= floor;
	if (down)
		at.z = floor;
	obj->setPosition( &at );
	Object *other = t > 0.0f ? touched( at ) : nullptr;
	if (!down && other == nullptr)
		return UPDATE_SLEEP_NONE;
	if (throwLog())
		fprintf( stderr, "[ra3throw] frame %u %u down at %.0f %.0f %.0f (floor %.0f): %s\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			at.x, at.y, at.z, floor, other ? other->getTemplate()->getName().str() : "the ground" );
	m_flying = FALSE;
	Coord3D up = { 0.0f, 0.0f, 1.0f };
	obj->onCollide( other, &at, &up );
	RA3WeaponStatuses::set( obj, "DYNAMICS_SIMULATION_ACTIVE", FALSE );
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3DynamicsUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	if (m_flying)
		xfer->xferUnsignedInt( &m_launched );
}

//-------------------------------------------------------------------------------------------------
void RA3DynamicsUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3DynamicsUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
