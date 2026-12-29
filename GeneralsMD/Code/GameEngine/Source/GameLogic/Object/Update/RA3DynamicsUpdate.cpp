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
//
// Uprising alone comes here: only its FLINGABLE_PROPs are thrown, on Yuriko's three maps. (Red Alert 3's bodies are all TRACKED: they follow their
// objects and move none.) The original's thing is a rigid body of a world of its own. In 1.12, then in Uprising's executable, which has the same
// code (the ten calls of the world's step in the same order; E2):
// - 8E4770 / 925680 makes the body from the module's Volume (its shapes, Mass, LinearDrag, AngularDrag, Spinniness, ContactTag) or, without
//   one, from the object's geometry, and 8E45A0 puts it into the world by Collision, one of four lists;
// - 8E2250 -> 8E1090 / 922B00 throws it: the velocity, and a turn by chance, each axis up to its Spinniness;
// - 8E4110 (GameLogic's 4F85DE) steps the world: the TRACKED ones that moved are put in (8E1C20), then 8E3F80 / 924A40: the ones too many go
//   (8E3D00, 8E3B10), the broad phase (A02780, 8DD980, 8DDA40), each pair's contacts (A2A440 -> A29CE0, A28260), those with the ground
//   (8E1F90 -> 8E1CD0 -> 8DF570: the height map's triangles), the solver (A1BD00 -> A1F0F0, A1EDA0, A1EA40, A1E0D0; made by 8E2850);
//   then each contact's speed goes to the two (8DD3A0);
// - 8E3180 (phase 2): 8E1C70 gives the object the body's place and turn, 8E25F0 slows it down after its lifetime and takes it out.
// The same here (E2):
// - its flight, step by step: A1F910, stepOn;
// - what it can meet: the height map (no bridge, no water) and what has a body itself, by the four lists: 8DD8B0, 8DD5E0, meets;
// - the end of what dies at its first touch: each _FlingableProp that a vehicle is made (but the dolphin's) and the barrels that explode or freeze have a
//   nugget with OnlyKillOwnerWhenTriggered, which 0x7E8CB0 goes through at any contact, the ground's too (0x925039).
// Not here, all of it the body's own:
// - what lives on: the FLINGABLE_PROPs that stand on these maps (SS_Fling*, ClientFlingableCrate01, Truck01, Rock01: BaseClientFlingableProp) have the
//   300 CRUSH alone. The original's bounce, roll, hurt what they meet again and come to rest; ours end where they first touch, on the ground or in the air
//   beside what they hit;
// - it turns as it flies: 0x9217F0 pushes it at a random point of its box and gives it a random turn, up to its Spinniness on each axis (10000
//   against a box of 200 heavy: under a radian a second), so in the original it leans over on its way; ours stays level, and its box touches where
//   the level one does;
// - a contact's strength: 0x7E8CB0 takes as much of the damage as the contact changed the speed along its normal, of MaxMagnitude, 10; more than that
//   once it has fallen a third of a unit, so all of it but for a graze. Each contact point deals it: how many there are is the solver's;
// - one more than 450 from the camera waits (0x91F120), in a game for one player alone: what the rules do does not hang on the camera here.
// The rest is about 140 functions, 92 KB of machine code of a library of its own (A0xxxx to A3xxxx), single precision with approximate roots
// (rsqrtps, as in 8DF570), which are not the same on every processor.
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3DynamicsUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/TerrainLogic.h"

/// DynamicsCollisionType
enum
{
	COLLIDES_NOT_WITH_ITS_LIKE,		// NONINTERCOLLIDING
	COLLIDES_WITH_ITS_LIKE,			// INTERCOLLIDING
	COLLIDES_WITH_ALL,				// OMNICOLLIDING
	COLLIDES_WITH_NONE				// NONCOLLIDING
};

static const Real THE_WORLDS_FALL = -160.0f;	// (0xCC6A44, read by 0x923E0D; a second squared)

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
		{ "LinearDrag",         INI::parseReal, nullptr, offsetof(RA3DynamicsUpdateModuleData, m_linearDrag) },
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
	m_stepped = RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RAU_THROWN_STEPS_OLD") );
	m_step = velocity;
	m_step.scale( 1.0f / (Real)LOGICFRAMES_PER_SECOND );		// (0x9217F0: by the step's length, +B0h)
	RA3WeaponStatuses::set( getObject(), "DYNAMICS_SIMULATION_ACTIVE", TRUE );	// (status 74)
	setWakeFrame( getObject(), UPDATE_SLEEP_NONE );
	if (throwLog())
		fprintf( stderr, "[ra3throw] frame %u %u %s from %.0f %.0f %.0f at %.0f %.0f %.0f a second\n", m_launched, (unsigned)getObject()->getID(),
			getObject()->getTemplate()->getName().str(), m_from.x, m_from.y, m_from.z, velocity.x, velocity.y, velocity.z );
}

//-------------------------------------------------------------------------------------------------
/** (8E45A0, 8DD8B0, 8DD5E0, E1) the world knows only what has a DynamicsUpdate. One that moves meets each OMNICOLLIDING one (vehicles, on Yuriko's maps
	* also infantry and buildings), and an INTERCOLLIDING one its like. Who threw it is not asked, nor NO_COLLISIONS */
Bool RA3DynamicsUpdate::meets( const Object *other ) const
{
	const RA3DynamicsUpdate *its = of( other );
	if (its == nullptr)
		return FALSE;
	const Int list = its->getRA3DynamicsUpdateModuleData()->m_collision;
	return list == COLLIDES_WITH_ALL ||
		(list == COLLIDES_WITH_ITS_LIKE && getRA3DynamicsUpdateModuleData()->m_collision == COLLIDES_WITH_ITS_LIKE);
}

//-------------------------------------------------------------------------------------------------
/** what it runs into there (nullptr: nothing): not another one flying (Uprising's 0x7E8CB0: status 74, E2).
	* GGC_RAU_THROWN_ALL_OLD=1: anything but its thrower and what has no collisions */
Object *RA3DynamicsUpdate::touched( const Coord3D &at ) const
{
	const Object *obj = getObject();
	const Bool byBodies = RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RAU_THROWN_ALL_OLD") );
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( &at, obj->getGeometryInfo().getBoundingSphereRadius(),
		FROM_BOUNDINGSPHERE_3D, nullptr, ITER_SORTED_NEAR_TO_FAR );
	MemoryPoolObjectHolder hold( iter );
	for (Object *o = iter->first(); o; o = iter->next())
		if (o != obj && !o->isEffectivelyDead() && !RA3WeaponStatuses::isOn( o, "DYNAMICS_SIMULATION_ACTIVE" ) &&
			(byBodies ? meets( o ) : o->getID() != m_thrower && !o->isKindOf( KINDOF_NO_COLLIDE ) &&
				!o->getStatusBits().test( OBJECT_STATUS_NO_COLLISIONS )) &&
			ThePartitionManager->geomCollidesWithGeom( &at, obj->getGeometryInfo(), obj->getOrientation(), o->getPosition(),
				o->getGeometryInfo(), o->getOrientation() ))
			return o;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/** (8E1A20 -> 8DF570, E1; Uprising's 922180, 9227B0, E2) the ground these bodies meet is the height map alone, 10 a cell and 0.0390625 a
	* step: no bridge and no water is in their world. GGC_RAU_THROWN_WATER_OLD=1: it stops on the water */
static Real thrownFloor( const Coord3D &at, Coord3D *up )
{
	Real floor = TheTerrainLogic->getGroundHeight( at.x, at.y, up );
	Real water = 0.0f;
	const char *waterOld = GGC_LOGIC_ENV("GGC_RAU_THROWN_WATER_OLD");
	if (waterOld != nullptr && waterOld[0] == '1' && TheTerrainLogic->isUnderwater( at.x, at.y, &water ) && water > floor)
	{
		floor = water;
		if (up != nullptr)
			up->set( 0.0f, 0.0f, 1.0f );
	}
	return floor;
}

//-------------------------------------------------------------------------------------------------
/// done with: its collide modules are told
void RA3DynamicsUpdate::ends( Object *other, const Coord3D &at, Real floor )
{
	Object *obj = getObject();
	if (throwLog())
		fprintf( stderr, "[ra3throw] frame %u %u down at %.0f %.0f %.0f (floor %.0f): %s\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			at.x, at.y, at.z, floor, other ? other->getTemplate()->getName().str() : "the ground" );
	m_flying = FALSE;
	Coord3D up = { 0.0f, 0.0f, 1.0f };
	obj->onCollide( other, &at, &up );
	RA3WeaponStatuses::set( obj, "DYNAMICS_SIMULATION_ACTIVE", FALSE );
}

//-------------------------------------------------------------------------------------------------
/** One step of the world (924A40), 1/15 s. First the contacts where it is (8DD980, 8DDA40, 8E1F90), so it is seen for a frame in what it hits, then on
	* (A1F910, E1): the world's fall is added to its speed, it goes on by that, and what it has left is that less its LinearDrag. Its speed was worked out with one
	* and a half times that fall (0x7F4360) and without the drag: it goes a good deal past the place. A contact counts only where the two come nearer
	* (A1D0E0: its push is above 0): not the ground it is flung up from, nor in its first step what it stood among */
UpdateSleepTime RA3DynamicsUpdate::stepOn()
{
	Object *obj = getObject();
	Coord3D at = *obj->getPosition();
	const Real one = 1.0f / (Real)LOGICFRAMES_PER_SECOND;
	Coord3D next = m_step;
	next.z += one * one * THE_WORLDS_FALL;
	Coord3D up = { 0.0f, 0.0f, 1.0f };
	const Real floor = thrownFloor( at, &up );
	const Bool down = at.z <= floor && next.x * up.x + next.y * up.y + next.z * up.z < 0.0f;
	Object *other = TheGameLogic->getFrame() > m_launched + 1 ? touched( at ) : nullptr;
	if (down || other != nullptr)
	{
		ends( other, at, floor );
		if (down && !obj->isDestroyed() && !obj->isEffectivelyDead())		// (A1F910: what a contact puts right of its place, +10h of the solver's four)
		{
			at.z = floor;
			obj->setPosition( &at );
		}
		return UPDATE_SLEEP_FOREVER;
	}
	at.add( next );
	next.scale( 1.0f - getRA3DynamicsUpdateModuleData()->m_linearDrag );
	m_step = next;
	obj->setPosition( &at );
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/// GGC_RAU_THROWN_STEPS_OLD=1: along the parabola its speed was worked out for, and done with in the frame it touches
UpdateSleepTime RA3DynamicsUpdate::update()
{
	if (!m_flying)
		return UPDATE_SLEEP_FOREVER;
	if (m_stepped)
		return stepOn();
	Object *obj = getObject();
	const Real t = (Real)(TheGameLogic->getFrame() - m_launched) / (Real)LOGICFRAMES_PER_SECOND;
	Coord3D at;
	at.x = m_from.x + m_velocity.x * t;
	at.y = m_from.y + m_velocity.y * t;
	at.z = m_from.z + m_velocity.z * t - m_gravity * 0.5f * t * t;
	const Real floor = thrownFloor( at, nullptr );
	const Bool down = at.z <= floor;
	if (down)
		at.z = floor;
	obj->setPosition( &at );
	Object *other = t > 0.0f ? touched( at ) : nullptr;
	if (!down && other == nullptr)
		return UPDATE_SLEEP_NONE;
	ends( other, at, floor );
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
/** Xfer Method (8E48D0 -> 8E1730, E1: the body's place, velocity, turning and whether it rests are saved too; ours: its flight)
	* Version Info
	* 1: UpdateModule's alone (one in the air as it was saved stays where it was)
	* 2: the flight
	* 3: its step (one saved in the air before flies its parabola on)
	*/
void RA3DynamicsUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 3;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	if (version >= 2)
	{
		xfer->xferBool( &m_flying );
		xfer->xferCoord3D( &m_from );
		xfer->xferCoord3D( &m_velocity );
		xfer->xferReal( &m_gravity );
		xfer->xferUnsignedInt( &m_launched );
		xfer->xferObjectID( &m_thrower );
	}
	if (version >= 3)
	{
		xfer->xferBool( &m_stepped );
		xfer->xferCoord3D( &m_step );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3DynamicsUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
