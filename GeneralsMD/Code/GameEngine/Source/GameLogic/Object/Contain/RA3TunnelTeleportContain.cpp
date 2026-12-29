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
// RA3TunnelTeleportContain.cpp -- Red Alert 3 1.12 TunnelTeleportContain
// (0x7E0180 create, 0x734850 findPartner, 0x751C30 addToContain, 0x7C6620 xfer;
// CC3 1.9 0x66EB1F create, 0x5FC49E findPartner, 0x62F743 addToContain, 0x65F6CB xfer).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/TunnelTracker.h"
#include "Common/Xfer.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/RA3TunnelTeleportContain.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/TerrainLogic.h"
#include "WWMath/DetMath.h"

namespace
{
Coord3D rotateOffsetInWorld(const Object *obj, const Coord3D &offset)
{
	const Real c = Cos(obj->getOrientation());
	const Real s = Sin(obj->getOrientation());
	Coord3D at = *obj->getPosition();
	at.x += offset.x * c - offset.y * s;
	at.y += offset.x * s + offset.y * c;
	at.z += offset.z;
	return at;
}
}

//-------------------------------------------------------------------------------------------------
void RA3TunnelTeleportContainModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3TunnelContainModuleData::buildFieldParse(p);
}

//-------------------------------------------------------------------------------------------------
RA3TunnelTeleportContain::RA3TunnelTeleportContain(Thing *thing, const ModuleData *moduleData)
	: RA3TunnelContain(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3TunnelTeleportContain::~RA3TunnelTeleportContain()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3TunnelTeleportContain::tunnelTeleportOn()
{
	if (Sage::tiberiumGame())
	{
		const char *old = GGC_LOGIC_ENV("GGC_CC3_TUNNEL_TELEPORT_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	if (Sage::isRedAlert3Family())
	{
		const char *old = GGC_LOGIC_ENV("GGC_RA3_TUNNEL_TELEPORT_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
RA3TunnelTeleportContain *RA3TunnelTeleportContain::of(const Object *obj)
{
	if (obj == nullptr || !tunnelTeleportOn())
		return nullptr;
	return dynamic_cast<RA3TunnelTeleportContain *>(obj->getContain());
}

//-------------------------------------------------------------------------------------------------
/// 0x5FC49E (CC3 E2) / 0x734850 (RA3 E2): scan controlling player's TunnelTracker for another
/// alive tunnel container created on the exact same logic frame.
Object *RA3TunnelTeleportContain::findPartner() const
{
	const Object *us = getObject();
	if (us == nullptr || !tunnelTeleportOn())
		return nullptr;
	const TunnelTracker *tracker = network();
	if (tracker == nullptr)
		return nullptr;

	const UnsignedInt myFrame = RA3ObjectExtension::creationFrame(us);
	const std::list<ObjectID> *containers = tracker->getContainerList();
	if (containers == nullptr)
		return nullptr;

	for (std::list<ObjectID>::const_iterator it = containers->begin(); it != containers->end(); ++it)
	{
		const ObjectID otherID = *it;
		if (otherID == us->getID())
			continue;
		Object *other = TheGameLogic->findObjectByID(otherID);
		if (other != nullptr && !other->isEffectivelyDead() && RA3ObjectExtension::creationFrame(other) == myFrame)
			return other;
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3TunnelTeleportContain::teleportRiderToPartner(Object *rider, Object *partner, const Coord3D &partnerEntry,
                                                      const Coord3D &partnerExit, CommandSourceType cmdSource)
{
	AIUpdateInterface *ai = rider->getAI();
	rider->setPosition(&partnerEntry);
	rider->setOrientation(partner->getOrientation());
	if (ai == nullptr)
		return;
	ai->ignoreObstacle(partner);
	ai->setIgnoreCollisionTime(LOGICFRAMES_PER_SECOND);
	Coord3D exitDest = partnerExit;
	if (RA3Pathfinder::get() != nullptr)
		RA3Pathfinder::get()->adjustExitPoint(rider, ai->getPathfindLocoProps(), &exitDest);
	RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_SQUAD, &exitDest, cmdSource);
}

//-------------------------------------------------------------------------------------------------
/// 0x62F743 (CC3 E2) / 0x751C30 (RA3 E2): immediately teleport entering unit/squad to partner wormhole.
void RA3TunnelTeleportContain::addToContain(Object *rider)
{
	if (!tunnelTeleportOn())
	{
		RA3TunnelContain::addToContain(rider);
		return;
	}
	if (rider == nullptr)
		return;
	if (RA3HordeTransportContain::isSquadMember(rider))
	{
		Object *sq = RA3HordeMemberUpdate::squadOf(rider);
		if (sq != nullptr && sq->getContainedBy() == nullptr)
			rider = sq;
		else
			return;
	}

	Object *partner = findPartner();
	if (partner == nullptr)
		return;

	AIUpdateInterface *ai = rider->getAI();
	if (ai == nullptr)
		return;

	const CommandSourceType cmdSource = ai->getLastCommandSource();
	ai->aiIdle(CMD_FROM_AI);

	Coord3D entryOff;
	Coord3D exitOff;
	entryOff.zero();
	exitOff.zero();
	const Coord3D *partnerRally = nullptr;
	if (const RA3TunnelContain *partnerTunnel = RA3TunnelContain::of(partner))
	{
		entryOff = partnerTunnel->getTunnelEntryPosition();
		exitOff = partnerTunnel->getTunnelExitOffset();
		partnerRally = partnerTunnel->getRallyPoint();
	}

	Coord3D partnerEntry = rotateOffsetInWorld(partner, entryOff);
	if (TheTerrainLogic != nullptr)
		partnerEntry.z = TheTerrainLogic->getGroundHeight(partnerEntry.x, partnerEntry.y);

	Coord3D partnerExit;
	if (partnerRally != nullptr)
	{
		partnerExit = *partnerRally;
	}
	else if (exitOff.x != 0.0f || exitOff.y != 0.0f)
	{
		exitOff.z = 0.0f;
		partnerExit = rotateOffsetInWorld(partner, exitOff);
		if (TheTerrainLogic != nullptr)
			partnerExit.z = TheTerrainLogic->getGroundHeight(partnerExit.x, partnerExit.y);
	}
	else
	{
		const Real clearDist = partner->getGeometryInfo().getBoundingCircleRadius() +
		                       rider->getGeometryInfo().getBoundingCircleRadius() + 10.0f;
		partnerExit = *partner->getPosition();
		partnerExit.x += Cos(partner->getOrientation()) * clearDist;
		partnerExit.y += Sin(partner->getOrientation()) * clearDist;
		if (TheTerrainLogic != nullptr)
			partnerExit.z = TheTerrainLogic->getGroundHeight(partnerExit.x, partnerExit.y);
	}

	teleportRiderToPartner(rider, partner, partnerEntry, partnerExit, cmdSource);

	doLoadSound();
	if (TheAudio != nullptr)
	{
		AudioEventRTS exitSound = getRA3TunnelTeleportContainModuleData()->m_exitSound;
		exitSound.setObjectID(partner->getID());
		TheAudio->addAudioEvent(&exitSound);
	}
	if (TheInGameUI != nullptr && rider->getDrawable() != nullptr)
		TheInGameUI->deselectDrawable(rider->getDrawable());
}

//-------------------------------------------------------------------------------------------------
void RA3TunnelTeleportContain::crc(Xfer *xfer)
{
	RA3TunnelContain::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
/// 0x65F6CB (CC3 E2) / 0x7C6620 (RA3 E2)
void RA3TunnelTeleportContain::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3TunnelContain::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3TunnelTeleportContain::loadPostProcess()
{
	RA3TunnelContain::loadPostProcess();
}
