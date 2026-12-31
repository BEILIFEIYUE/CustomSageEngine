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

// RA3HordeContainers.cpp -- the containers that take infantry squads (RA3HordeContainers.h)

#include "PreRTS.h"

#include <algorithm>
#include <vector>

#include "Common/GameState.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/SageGame.h"
#include "Common/ThingTemplate.h"
#include "Common/TunnelTracker.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/RA3HordeContainers.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/TerrainLogic.h"
#include "WWMath/DetMath.h"

namespace
{
/// what is inside, the squads' members left out
UnsignedInt countWithoutMembers( const ContainedItemsList &list )
{
	UnsignedInt count = 0;
	for (const Object *rider : list)
		if (!RA3HordeTransportContain::isSquadMember( rider ))
			++count;
	return count;
}

/// status INSIDE_GARRISON of whoever is in a building or a vehicle for squads, a squad or a member of one alike: the longer
/// range of SageUnitAISettings (Red Alert 3 7D3730, 7A4E30; Command & Conquer 3 buildings 61751F, 62E245, 65ECAC, vehicles
/// 653F7A, 649589)
void markInside( Object *obj, Bool in )
{
	const char *old = CSE_LOGIC_ENV("CSE_CC3_GAMEDATA_OLD");
	if (obj != nullptr && !( Sage::tiberiumGame() && old != nullptr && old[0] == '1' ))
		RA3WeaponStatuses::setByEngine( obj, "INSIDE_GARRISON", in );
}

/// a squad in: its members with it; a member in: its squad is told
void tellSquadIn( Object *container, Object *obj )
{
	if (RA3HordeContain *horde = RA3HordeContain::of( obj ))
		horde->membersIn( container );
	else if (RA3HordeContain *squad = RA3HordeContain::of( RA3HordeMemberUpdate::squadOf( obj ) ))
		squad->onMemberIn( obj->getID() );
}

/// a point in an object's own frame, in the world (5C1EE6)
Coord3D pointOf( const Object *obj, const Coord3D &offset )
{
	const Real c = Cos( obj->getOrientation() ), s = Sin( obj->getOrientation() );
	Coord3D at = *obj->getPosition();
	at.x += offset.x * c - offset.y * s;
	at.y += offset.x * s + offset.y * c;
	at.z += offset.z;
	return at;
}

/// (7675D0; 62E46A) one out of a building: at its entry, turned as it is; a unit or a squad walks to its way out, a squad's
/// member gets no order (its squad drives it: 6054EE). Not here: the object it was told to go to while inside (its AI's +1024)
void outOfBuilding( RA3OpenContain *contain, Object *me, Object *obj, const Coord3D &entry, const Coord3D &exit )
{
	const Bool member = RA3HordeTransportContain::isSquadMember( obj );
	contain->removeFromContain( obj, FALSE );
	Coord3D start = pointOf( me, entry );
	AIUpdateInterface *ai = obj->getAI();
	if (ai != nullptr && ai->hasCurLocomotor())
	{
		const LocomotorSurfaceTypeMask surfaces = ai->getCurLocomotorLegalSurfaces();
		const Real c = Cos( me->getOrientation() ), s = Sin( me->getOrientation() );
		const Real radius = me->getGeometryInfo().getBoundingCircleRadius();
		// (68B0B0, E1: its current locomotor's own surfaces. Command & Conquer 3's: as before)
		const Bool byMover = RA3Pathfinder::ra3ExitTerrainOn();
		auto mayStand = [&]( const Coord3D &at ) -> Bool
		{
			return byMover ? RA3Pathfinder::get()->ra3MoverMayBeOver( LAYER_GROUND, obj, at )
				: TheAI->pathfinder()->validMovementTerrain( LAYER_GROUND, surfaces, &at );
		};
		if (!mayStand( start ))
		{
			start.x -= c * radius;
			start.y -= s * radius;
			if (!mayStand( start ))
			{
				start.x += 2 * c * radius;
				start.y += 2 * s * radius;
				if (!mayStand( start ))
					start = *me->getPosition();
			}
		}
	}
	start.z = TheTerrainLogic->getGroundHeight( start.x, start.y );
	obj->setPosition( &start );
	obj->setOrientation( me->getOrientation() );
	TheAI->pathfinder()->addObjectToPathfindMap( obj );
	if (ai == nullptr || member)
		return;
	Coord3D end;
	if (const Coord3D *rally = contain->getRallyPoint())
		end = *rally;
	else
	{
		end = pointOf( me, exit );
		RA3Pathfinder::get()->adjustExitPoint( obj, ai->getPathfindLocoProps(), &end );
	}
	std::vector<Coord3D> path;
	path.push_back( end );
	ai->aiFollowPath( &path, me, CMD_FROM_AI );
	TheAI->pathfinder()->updateGoal( obj, &end, TheTerrainLogic->getLayerForDestination( &end ) );
}

/// (7814C0; 63F996) a squad's members first, then the squad; with an ExitDelay one of them each time (the squad's 53 asks again)
void squadOutOfBuilding( RA3OpenContain *contain, Object *me, Object *exitObj, const Coord3D &entry, const Coord3D &exit, UnsignedInt delay )
{
	RA3HordeContain *horde = RA3HordeContain::of( exitObj );
	while (Object *member = horde ? horde->nextInside( me ) : nullptr)
	{
		horde->letOut( member->getID() );
		outOfBuilding( contain, me, member, entry, exit );
		if (delay > 0 && horde->nextInside( me ) != nullptr)
			return;
	}
	outOfBuilding( contain, me, exitObj, entry, exit );
}

/// everyone out (as OpenContain's, the members left out: they go with their squads; who first: a squad that goes out at once
/// takes its members out of the list)
void orderOutWithoutMembers( Object *container, const ContainedItemsList &list, CommandSourceType commandSource, Bool instantly )
{
	std::vector<ObjectID> riders;
	for (const Object *rider : list)
		if (!RA3HordeTransportContain::isSquadMember( rider ))
			riders.push_back( rider->getID() );
	for (ObjectID id : riders)
	{
		Object *rider = TheGameLogic->findObjectByID( id );
		if (rider == nullptr || !RA3TunnelContain::holds( container, rider ) || rider->getAI() == nullptr)
			continue;
		// (75 is 53's class: a squad goes out as its door lets its members)
		if (instantly && !( RA3HordeContain::enterOn() && RA3HordeContain::of( rider ) != nullptr ))
			RA3Orders::aiExitInstantly( rider->getAI(), RA3Orders::ORIGIN_SQUAD, container, commandSource );
		else
			RA3Orders::aiExit( rider->getAI(), RA3Orders::ORIGIN_SQUAD, container, commandSource );
	}
}
}

// ================================================================================================
// RA3HordeTransportContain
// ================================================================================================

//-------------------------------------------------------------------------------------------------
RA3HordeTransportContain::RA3HordeTransportContain( Thing *thing, const ModuleData *moduleData ) : RA3TransportContain( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3HordeTransportContain::~RA3HordeTransportContain()
{
}

//-------------------------------------------------------------------------------------------------
RA3HordeTransportContain *RA3HordeTransportContain::of( const Object *obj )
{
	static const NameKeyType key = NAMEKEY("RA3HordeTransportContain");
	return obj ? static_cast<RA3HordeTransportContain *>( obj->findUpdateModule( key ) ) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3HordeTransportContain::isSquadMember( const Object *obj )
{
	if (obj == nullptr || !obj->isKindOf( KINDOF_IGNORED_IN_GUI ))
		return FALSE;
	const RA3HordeMemberUpdate *m = RA3HordeMemberUpdate::of( obj );
	return m != nullptr && m->getSlaverID() != INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3HordeTransportContain::getContainCount() const
{
	return countWithoutMembers( getContainList() );
}

//-------------------------------------------------------------------------------------------------
/** (7D3730; 653F7A) */
//-------------------------------------------------------------------------------------------------
void RA3HordeTransportContain::onContaining( Object *obj, Bool wasSelected )
{
	// (a member takes TransportSlotCount - 1 = 0 extra slots, and is not counted: its squad takes the slots)
	RA3TransportContain::onContaining( obj, wasSelected );
	markInside( obj, TRUE );
	tellSquadIn( getObject(), obj );
}

//-------------------------------------------------------------------------------------------------
/** (7A4E30; 649589) */
//-------------------------------------------------------------------------------------------------
void RA3HordeTransportContain::onRemoving( Object *obj )
{
	RA3TransportContain::onRemoving( obj );
	markInside( obj, FALSE );
	if (RA3HordeContain *horde = RA3HordeContain::of( obj ))
		horde->membersOut( getObject() );
}

//-------------------------------------------------------------------------------------------------
/** (707630; 5F0AED) */
//-------------------------------------------------------------------------------------------------
Bool RA3HordeTransportContain::isValidContainerFor( const Object *obj, Bool checkCapacity ) const
{
	if (RA3HordeContain::enterOn() && isSquadMember( obj ))
		return RA3HordeContain::isMemberOfOneInside( obj, getObject() ) && RA3TransportContain::isValidContainerFor( obj, FALSE );
	return RA3TransportContain::isValidContainerFor( obj, checkCapacity );
}

//-------------------------------------------------------------------------------------------------
/** (782490; 63FB68) a squad's members first, each its way out, then the squad; a member gets no order there (62EB9B, 6054EE) */
//-------------------------------------------------------------------------------------------------
void RA3HordeTransportContain::exitObjectViaDoor( Object *exitObj, ExitDoorType exitDoor )
{
	RA3HordeContain *horde = RA3HordeContain::enterOn() ? RA3HordeContain::of( exitObj ) : nullptr;
	while (Object *member = horde ? horde->nextInside( getObject() ) : nullptr)
	{
		horde->letOut( member->getID() );
		RA3TransportContain::exitObjectViaDoor( member, exitDoor );
		if (AIUpdateInterface *mai = member->getAI())
			RA3Orders::aiIdle( mai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI );
	}
	RA3TransportContain::exitObjectViaDoor( exitObj, exitDoor );
}

//-------------------------------------------------------------------------------------------------
/** CC3 1.9 HordeTransportContain::onDie (0x65E376 -> 0x65E1FF, E1 + E2): when KillPassengersOnDeath is active,
	* removes, hides, and kills each squad's members and non-squad riders before removing any squad shell so
	* onRemoving(squad) does not pull living members out first. */
//-------------------------------------------------------------------------------------------------
void RA3HordeTransportContain::onDie( const DamageInfo *damageInfo )
{
	if (Sage::sage2PathsOn())
	{
		const RA3OpenContainModuleData *d = static_cast<const RA3OpenContainModuleData *>( getModuleData() );
		if (!d->m_dieMuxData.isDieApplicable( getObject(), damageInfo ))
			return;
		if (d->m_killPassengersOnDeath)
		{
			std::vector<ObjectID> ids;
			for (const Object *rider : getContainList())
				if (rider != nullptr && RA3HordeContain::of( rider ) == nullptr)
					ids.push_back( rider->getID() );
			for (ObjectID id : ids)
			{
				Object *rider = TheGameLogic->findObjectByID( id );
				if (rider == nullptr || !isContained( rider ))
					continue;
				removeFromContain( rider, FALSE );
				if (Drawable *draw = rider->getDrawable())
					draw->setDrawableHidden( TRUE );
				rider->kill( DAMAGE_UNRESISTABLE, DEATH_NORMAL );
			}
			removeAllContained( FALSE );
			return;
		}
	}
	RA3TransportContain::onDie( damageInfo );
}

//-------------------------------------------------------------------------------------------------
void RA3HordeTransportContain::orderAllPassengersToExit( CommandSourceType commandSource, Bool instantly )
{
	orderOutWithoutMembers( getObject(), getContainList(), commandSource, instantly );
}

//-------------------------------------------------------------------------------------------------
void RA3HordeTransportContain::crc( Xfer *xfer )
{
	RA3TransportContain::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 2: over RA3TransportContain (1 was over Zero Hour's: not to be read) */
//-------------------------------------------------------------------------------------------------
void RA3HordeTransportContain::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	if (version < 2)
		throw SC_INVALID_DATA;
	RA3TransportContain::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3HordeTransportContain::loadPostProcess()
{
	RA3TransportContain::loadPostProcess();
}

// ================================================================================================
// RA3HordeGarrisonContain
// ================================================================================================

//-------------------------------------------------------------------------------------------------
RA3HordeGarrisonContainModuleData::RA3HordeGarrisonContainModuleData()
{
	m_entryPosition.zero();
	m_exitOffset.zero();
}

//-------------------------------------------------------------------------------------------------
void RA3HordeGarrisonContainModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3GarrisonContainModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "EntryPosition", INI::parseCoord3D, nullptr, offsetof( RA3HordeGarrisonContainModuleData, m_entryPosition ) },
		{ "ExitOffset", INI::parseCoord3D, nullptr, offsetof( RA3HordeGarrisonContainModuleData, m_exitOffset ) },
		{ "ExitDelayFrames", INI::parseUnsignedInt, nullptr, offsetof( RA3HordeGarrisonContainModuleData, m_exitDelay ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3HordeGarrisonContain::RA3HordeGarrisonContain( Thing *thing, const ModuleData *moduleData ) : RA3GarrisonContain( thing, moduleData ),
	m_exitBusyUntil( 0 )
{
}

//-------------------------------------------------------------------------------------------------
RA3HordeGarrisonContain::~RA3HordeGarrisonContain()
{
}

//-------------------------------------------------------------------------------------------------
RA3HordeGarrisonContain *RA3HordeGarrisonContain::of( const Object *obj )
{
	if (obj == nullptr)
		return nullptr;
	if (RA3HordeGarrisonContain *c = dynamic_cast<RA3HordeGarrisonContain *>( obj->getContain() ))
		return c;
	static const NameKeyType key = NAMEKEY("RA3HordeGarrisonContain");
	return static_cast<RA3HordeGarrisonContain *>( obj->findUpdateModule( key ) );
}

//-------------------------------------------------------------------------------------------------
/** how full it is, whose it is: RA3GarrisonContain counts with this */
//-------------------------------------------------------------------------------------------------
UnsignedInt RA3HordeGarrisonContain::getContainCount() const
{
	return countWithoutMembers( getContainList() );
}

//-------------------------------------------------------------------------------------------------
/** (74F840; 5FB7E7) */
//-------------------------------------------------------------------------------------------------
void RA3HordeGarrisonContain::onContaining( Object *obj, Bool wasSelected )
{
	RA3GarrisonContain::onContaining( obj, wasSelected );
	markInside( obj, TRUE );
	tellSquadIn( getObject(), obj );
}

//-------------------------------------------------------------------------------------------------
/** (707250; 5FB86A) */
//-------------------------------------------------------------------------------------------------
Bool RA3HordeGarrisonContain::isValidContainerFor( const Object *obj, Bool checkCapacity ) const
{
	if (RA3HordeContain::enterOn() && RA3HordeTransportContain::isSquadMember( obj ))
		return RA3HordeContain::isMemberOfOneInside( obj, getObject() ) && RA3GarrisonContain::isValidContainerFor( obj, FALSE );
	return RA3GarrisonContain::isValidContainerFor( obj, checkCapacity );
}

//-------------------------------------------------------------------------------------------------
Bool RA3HordeGarrisonContain::isExitBusy() const
{
	return RA3HordeContain::enterOn() && TheGameLogic->getFrame() < m_exitBusyUntil;
}

//-------------------------------------------------------------------------------------------------
void RA3HordeGarrisonContain::exitObjectViaDoor( Object *exitObj, ExitDoorType exitDoor )
{
	if (!RA3HordeContain::enterOn())
	{
		RA3GarrisonContain::exitObjectViaDoor( exitObj, exitDoor );
		return;
	}
	const RA3HordeGarrisonContainModuleData *d = getRA3HordeGarrisonContainModuleData();
	squadOutOfBuilding( this, getObject(), exitObj, d->m_entryPosition, d->m_exitOffset, d->m_exitDelay );
}

//-------------------------------------------------------------------------------------------------
/** (7C55F0; 6660D1) */
//-------------------------------------------------------------------------------------------------
void RA3HordeGarrisonContain::onRemoving( Object *obj )
{
	// (a squad out: the building is empty by its count already; its members out after it, each one leaving it empty again:
	// RA3GarrisonContain gives it back to its own team each time, the one it noted again, no harm)
	RA3GarrisonContain::onRemoving( obj );
	markInside( obj, FALSE );
	m_exitBusyUntil = TheGameLogic->getFrame() + getRA3HordeGarrisonContainModuleData()->m_exitDelay;
	if (RA3HordeContain *horde = RA3HordeContain::of( obj ))
		horde->membersOut( getObject() );
}

//-------------------------------------------------------------------------------------------------
void RA3HordeGarrisonContain::orderAllPassengersToExit( CommandSourceType commandSource, Bool instantly )
{
	orderOutWithoutMembers( getObject(), getContainList(), commandSource, instantly );
}

//-------------------------------------------------------------------------------------------------
void RA3HordeGarrisonContain::crc( Xfer *xfer )
{
	RA3GarrisonContain::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 3: over RA3GarrisonContain (1, 2 were over Zero Hour's: not to be read) */
//-------------------------------------------------------------------------------------------------
void RA3HordeGarrisonContain::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 3;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	if (version < 3)
		throw SC_INVALID_DATA;
	RA3GarrisonContain::xfer( xfer );
	xfer->xferUnsignedInt( &m_exitBusyUntil );
}

//-------------------------------------------------------------------------------------------------
void RA3HordeGarrisonContain::loadPostProcess()
{
	RA3GarrisonContain::loadPostProcess();
}

// ================================================================================================
// RA3TunnelContain
// ================================================================================================

//-------------------------------------------------------------------------------------------------
RA3TunnelContainModuleData::RA3TunnelContainModuleData()
{
	m_entryPosition.zero();
	m_exitOffset.zero();
}

//-------------------------------------------------------------------------------------------------
void RA3TunnelContainModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3OpenContainModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "EntryPosition", INI::parseCoord3D, nullptr, offsetof( RA3TunnelContainModuleData, m_entryPosition ) },
		{ "ExitOffset", INI::parseCoord3D, nullptr, offsetof( RA3TunnelContainModuleData, m_exitOffset ) },
		{ "ExitDelayFrames", INI::parseUnsignedInt, nullptr, offsetof( RA3TunnelContainModuleData, m_exitDelay ) },
		{ "TunnelMasterObject", INI::parseAsciiString, nullptr, offsetof( RA3TunnelContainModuleData, m_masterObject ) },
		{ "DeleteRemoved", INI::parseBool, nullptr, offsetof( RA3TunnelContainModuleData, m_deleteRemoved ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
/** (7B54D0) */
//-------------------------------------------------------------------------------------------------
RA3TunnelContain::RA3TunnelContain( Thing *thing, const ModuleData *moduleData ) : RA3OpenContain( thing, moduleData ),
	m_needToRunOnBuildComplete( TRUE ), m_registered( FALSE ), m_master( INVALID_ID ), m_exitBusyUntil( 0 )
{
}

//-------------------------------------------------------------------------------------------------
RA3TunnelContain::~RA3TunnelContain()
{
}

//-------------------------------------------------------------------------------------------------
RA3TunnelContain *RA3TunnelContain::of( const Object *obj )
{
	if (obj == nullptr)
		return nullptr;
	if (RA3TunnelContain *c = dynamic_cast<RA3TunnelContain *>( obj->getContain() ))
		return c;
	static const NameKeyType key = NAMEKEY("RA3TunnelContain");
	return static_cast<RA3TunnelContain *>( obj->findUpdateModule( key ) );
}

//-------------------------------------------------------------------------------------------------
Bool RA3TunnelContain::holds( const Object *container, const Object *obj )
{
	if (obj->getContainedBy() == container)
		return TRUE;
	const RA3TunnelContain *station = of( container );
	return station != nullptr && station->isContained( obj );
}

//-------------------------------------------------------------------------------------------------
TunnelTracker *RA3TunnelContain::network() const
{
	Player *owner = getObject()->getControllingPlayer();
	return owner ? owner->getTunnelSystem() : nullptr;
}

//-------------------------------------------------------------------------------------------------
/** (708F00, 708F60; 5D352D) one of its player's network. The neutral player has none */
//-------------------------------------------------------------------------------------------------
void RA3TunnelContain::join()
{
	TunnelTracker *tracker = m_registered ? nullptr : network();
	if (tracker == nullptr)
		return;
	tracker->onTunnelCreated( getObject() );
	m_registered = TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (708E80; 5E6263) out of the network: the last one lets those inside out of it, and with DeleteRemoved they are deleted as
	* they come out (TunnelTracker deletes who is still in it); else they are in one of the others */
//-------------------------------------------------------------------------------------------------
void RA3TunnelContain::leave( Player *owner )
{
	TunnelTracker *tracker = m_registered && owner ? owner->getTunnelSystem() : nullptr;
	if (tracker == nullptr)
		return;
	if (tracker->friend_getTunnelCount() == 1 && !getRA3TunnelContainModuleData()->m_deleteRemoved)
	{
		// (the network's list emptied first: a squad going out then takes nothing out of it under this loop; its members come
		// out after it, each in its turn)
		ContainedItemsList list;
		tracker->swapContainedItemsList( list );
		for (ContainedItemsList::iterator it = list.begin(); it != list.end(); )
		{
			Object *rider = *it++;
			removeFromContain( rider, FALSE );
			walkOut( rider );
		}
	}
	m_registered = FALSE;
	tracker->onTunnelDestroyed( getObject() );
}

//-------------------------------------------------------------------------------------------------
/** (71F860; 617FCD) */
//-------------------------------------------------------------------------------------------------
void RA3TunnelContain::onCreate()
{
	const AsciiString &name = getRA3TunnelContainModuleData()->m_masterObject;
	if (name.isEmpty())
		return;
	for (const Object *o = TheGameLogic->getFirstObject(); o != nullptr; o = o->getNextObject())
		if (o->getTemplate()->getName() == name)
		{
			m_master = o->getID();
			return;
		}
}

//-------------------------------------------------------------------------------------------------
void RA3TunnelContain::onObjectCreated()
{
	// (made by a script or an object list, it is never told that it is built)
	onBuildComplete();
}

//-------------------------------------------------------------------------------------------------
/** (708F00; 5E62D3) */
//-------------------------------------------------------------------------------------------------
void RA3TunnelContain::onBuildComplete()
{
	if (!shouldDoOnBuildComplete())
		return;
	m_needToRunOnBuildComplete = FALSE;
	join();
}

//-------------------------------------------------------------------------------------------------
/** (768DC0; 65F651) */
//-------------------------------------------------------------------------------------------------
void RA3TunnelContain::onDelete()
{
	leave( getObject()->getControllingPlayer() );
}

//-------------------------------------------------------------------------------------------------
/** (751C00; 609BB8) */
//-------------------------------------------------------------------------------------------------
void RA3TunnelContain::onDie( const DamageInfo *damageInfo )
{
	if (getRA3TunnelContainModuleData()->m_dieMuxData.isDieApplicable( getObject(), damageInfo ))
		leave( getObject()->getControllingPlayer() );
}

//-------------------------------------------------------------------------------------------------
/** (708F50 before, 708F60 after it is taken; 5E62F1, 5E62F9) */
//-------------------------------------------------------------------------------------------------
void RA3TunnelContain::onCapture( Player *oldOwner, Player *newOwner )
{
	if (oldOwner == newOwner)
		return;
	leave( oldOwner );
	m_registered = FALSE;
	join();
	RA3OpenContain::onCapture( oldOwner, newOwner );
}

//-------------------------------------------------------------------------------------------------
/** (7C6340; 66901C) */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3TunnelContain::update()
{
	RA3OpenContain::update();
	Object *me = getObject();
	TunnelTracker *tracker = network();
	if (tracker == nullptr)
		return UPDATE_SLEEP_NONE;
	if (const BodyModuleInterface *body = me->getBodyModule())
	{
		const DamageInfo *last = body->getLastDamageInfo();
		const UnsignedInt *when = last ? body->getLastDamageTimestamp() : nullptr;
		if (when != nullptr && *when + LOGICFRAMES_PER_SECOND > TheGameLogic->getFrame())
		{
			const Object *attacker = TheGameLogic->findObjectByID( last->in.m_sourceID );
			if (attacker != nullptr && me->getRelationship( attacker ) == ENEMIES)
				tracker->updateNemesis( attacker );
		}
	}
	if (m_master == INVALID_ID)
		return UPDATE_SLEEP_NONE;
	const Object *master = TheGameLogic->findObjectByID( m_master );
	if (master == nullptr || master->isEffectivelyDead())
	{
		// (those inside, then itself)
		std::vector<ObjectID> riders;
		for (const Object *rider : *tracker->getContainedItemsList())
			riders.push_back( rider->getID() );
		for (ObjectID id : riders)
			if (Object *rider = TheGameLogic->findObjectByID( id ))
				if (!rider->isEffectivelyDead())
					rider->kill();
		if (!me->isEffectivelyDead())
			me->kill();
	}
	else if (master->isDisabledByType( DISABLED_EMP ) && !me->isDisabledByType( DISABLED_EMP ))
		me->setDisabledUntil( DISABLED_EMP, master->getDisabledUntil( DISABLED_EMP ) );
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/** (708E20, 8403B0; 5FC450) not while it is disabled; as many as the network takes (the games' MaxTunnelCapacity, 3; the
	* station's own ContainMax is the same) */
//-------------------------------------------------------------------------------------------------
Bool RA3TunnelContain::isValidContainerFor( const Object *obj, Bool checkCapacity ) const
{
	if (obj == nullptr || getObject()->isDisabled() || network() == nullptr || obj->isKindOf( KINDOF_AIRCRAFT ) ||
	    !RA3OpenContain::isValidContainerFor( obj, FALSE ))
		return FALSE;
	const Bool member = RA3HordeTransportContain::isSquadMember( obj );
	if (member && RA3HordeContain::enterOn())
		return RA3HordeContain::isMemberOfOneInside( obj, getObject() );
	return !checkCapacity || member || (Int)getContainCount() < getContainMax();
}

//-------------------------------------------------------------------------------------------------
/** (6E9000; 5D3468) */
//-------------------------------------------------------------------------------------------------
UnsignedInt RA3TunnelContain::getContainCount() const
{
	const TunnelTracker *tracker = getObject()->isDisabled() ? nullptr : network();
	return tracker ? countWithoutMembers( *tracker->getContainedItemsList() ) : 0;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3TunnelContain::getHeroUnitsContained() const
{
	const TunnelTracker *tracker = network();
	return tracker ? tracker->getHeroUnitsContained() : 0;
}

//-------------------------------------------------------------------------------------------------
const ContainedItemsList *RA3TunnelContain::getContainedItemsList() const
{
	const TunnelTracker *tracker = network();
	return tracker ? tracker->getContainedItemsList() : RA3OpenContain::getContainedItemsList();
}

//-------------------------------------------------------------------------------------------------
/** (708DC0) */
//-------------------------------------------------------------------------------------------------
Bool RA3TunnelContain::isContained( const Object *obj ) const
{
	const ContainedItemsList *items = getContainedItemsList();
	return RA3OpenContain::isContained( obj ) || std::find( items->begin(), items->end(), obj ) != items->end();
}

//-------------------------------------------------------------------------------------------------
/** (6E8F80) */
//-------------------------------------------------------------------------------------------------
void RA3TunnelContain::iterateContained( ContainIterateFunc func, void *userData, Bool reverse )
{
	if (TunnelTracker *tracker = network())
		tracker->iterateContained( func, userData, reverse );
}

//-------------------------------------------------------------------------------------------------
/** (6E8F60) */
//-------------------------------------------------------------------------------------------------
void RA3TunnelContain::addToContainList( Object *obj )
{
	if (TunnelTracker *tracker = network())
		tracker->addToContainList( obj );
}

//-------------------------------------------------------------------------------------------------
/** (7C6290; 666380) */
//-------------------------------------------------------------------------------------------------
void RA3TunnelContain::removeFromContain( Object *obj, Bool exposeStealthUnits )
{
	if (obj == nullptr)
		return;
	onRemoving( obj );
	obj->onRemovedFrom( getObject() );
	if (TunnelTracker *tracker = network())
		tracker->removeFromContain( obj, exposeStealthUnits );
}

//-------------------------------------------------------------------------------------------------
void RA3TunnelContain::removeAllContained( Bool exposeStealthUnits )
{
	TunnelTracker *tracker = network();
	if (tracker == nullptr)
		return;
	ContainedItemsList list;
	tracker->swapContainedItemsList( list );
	for (ContainedItemsList::iterator it = list.begin(); it != list.end(); )
		removeFromContain( *it++, exposeStealthUnits );
}

//-------------------------------------------------------------------------------------------------
void RA3TunnelContain::killAllContained()
{
	TunnelTracker *tracker = network();
	if (tracker == nullptr)
		return;
	ContainedItemsList list;
	tracker->swapContainedItemsList( list );
	for (ContainedItemsList::iterator it = list.begin(); it != list.end(); )
	{
		Object *obj = *it++;
		removeFromContain( obj, TRUE );
		obj->kill();
	}
}

//-------------------------------------------------------------------------------------------------
void RA3TunnelContain::harmAndForceExitAllContained( DamageInfo *info )
{
	TunnelTracker *tracker = network();
	if (tracker == nullptr)
		return;
	// (from the front each time: what the damage does may take others out of the list)
	const ContainedItemsList *list = tracker->getContainedItemsList();
	while (!list->empty())
	{
		Object *obj = list->front();
		removeFromContain( obj, TRUE );
		obj->attemptDamage( info );
	}
}

//-------------------------------------------------------------------------------------------------
/** (7C6310) */
//-------------------------------------------------------------------------------------------------
void RA3TunnelContain::onContaining( Object *obj, Bool wasSelected )
{
	RA3OpenContain::onContaining( obj, wasSelected );
	obj->setDisabled( DISABLED_HELD );
	obj->handlePartitionCellMaintenance();
	tellSquadIn( getObject(), obj );
}

//-------------------------------------------------------------------------------------------------
/** (7B55C0, 7C55F0; 666380) in the world again, at its middle */
//-------------------------------------------------------------------------------------------------
void RA3TunnelContain::onRemoving( Object *obj )
{
	RA3OpenContain::onRemoving( obj );
	obj->clearDisabled( DISABLED_HELD );
	obj->setPosition( getObject()->getPosition() );
	obj->setSafeOcclusionFrame( TheGameLogic->getFrame() + obj->getTemplate()->getOcclusionDelay() );
	addOrRemoveObjFromWorldOld( obj, TRUE );
	doUnloadSound();
	m_exitBusyUntil = TheGameLogic->getFrame() + getRA3TunnelContainModuleData()->m_exitDelay;
	if (RA3HordeContain *horde = RA3HordeContain::of( obj ))
		horde->membersOut( getObject() );
}

//-------------------------------------------------------------------------------------------------
void RA3TunnelContain::onSelling()
{
	const TunnelTracker *tracker = network();
	if (tracker != nullptr && tracker->friend_getTunnelCount() == 1)
		removeAllContained( FALSE );
	leave( getObject()->getControllingPlayer() );
}

//-------------------------------------------------------------------------------------------------
/** (751B00; 609B27) those inside the network out of this one: the squads and the units of their own */
//-------------------------------------------------------------------------------------------------
void RA3TunnelContain::orderAllPassengersToExit( CommandSourceType commandSource, Bool instantly )
{
	if (const TunnelTracker *tracker = network())
		orderOutWithoutMembers( getObject(), *tracker->getContainedItemsList(), commandSource, instantly );
}

//-------------------------------------------------------------------------------------------------
void RA3TunnelContain::orderAllPassengersToIdle( CommandSourceType commandSource )
{
	if (network() != nullptr)
		RA3OpenContain::orderAllPassengersToIdle( commandSource );
}

//-------------------------------------------------------------------------------------------------
Bool RA3TunnelContain::isExitBusy() const
{
	return RA3HordeContain::enterOn() && TheGameLogic->getFrame() < m_exitBusyUntil;
}

//-------------------------------------------------------------------------------------------------
/** (7814C0; 63F996: as a garrison's) */
//-------------------------------------------------------------------------------------------------
void RA3TunnelContain::exitObjectViaDoor( Object *exitObj, ExitDoorType )
{
	if (RA3HordeContain::enterOn())
	{
		const RA3TunnelContainModuleData *d = getRA3TunnelContainModuleData();
		squadOutOfBuilding( this, getObject(), exitObj, d->m_entryPosition, d->m_exitOffset, d->m_exitDelay );
		return;
	}
	// (in the world at its middle: onRemoving)
	removeFromContain( exitObj );
	TheAI->pathfinder()->addObjectToPathfindMap( exitObj );
	walkOut( exitObj );
}

//-------------------------------------------------------------------------------------------------
/** one out of it (in the world at its middle): on foot to its way out */
//-------------------------------------------------------------------------------------------------
void RA3TunnelContain::walkOut( Object *obj )
{
	Object *me = getObject();
	Coord3D offset = getRA3TunnelContainModuleData()->m_exitOffset;
	offset.z = 0.0f;
	Coord3D out = pointOf( me, offset );
	out.z = TheTerrainLogic->getGroundHeight( out.x, out.y );
	AIUpdateInterface *ai = obj->getAI();
	if (ai == nullptr)
	{
		obj->setPosition( &out );
		return;
	}
	ai->ignoreObstacle( me );
	ai->setIgnoreCollisionTime( LOGICFRAMES_PER_SECOND );
	RA3Pathfinder::get()->adjustExitPoint( obj, ai->getPathfindLocoProps(), &out );
	RA3Orders::aiMoveToPosition( ai, RA3Orders::ORIGIN_SQUAD, &out, CMD_FROM_AI );
}

//-------------------------------------------------------------------------------------------------
void RA3TunnelContain::crc( Xfer *xfer )
{
	RA3OpenContain::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method (7C65B0)
	* Version Info:
	* 3: over RA3OpenContain (1, 2 were over Zero Hour's: not to be read), the TunnelMasterObject */
//-------------------------------------------------------------------------------------------------
void RA3TunnelContain::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 3;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	if (version < 3)
		throw SC_INVALID_DATA;
	RA3OpenContain::xfer( xfer );
	xfer->xferBool( &m_needToRunOnBuildComplete );
	xfer->xferBool( &m_registered );
	xfer->xferObjectID( &m_master );
	xfer->xferUnsignedInt( &m_exitBusyUntil );
}

//-------------------------------------------------------------------------------------------------
void RA3TunnelContain::loadPostProcess()
{
	RA3OpenContain::loadPostProcess();
}
