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
// RA3UnitCrateCollide.cpp -- 1:1 Red Alert 3 module for UnitCrateCollide.xsd
// (1.12: vtable C408F8).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/RA3UnitCrateCollide.h"

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/MiscAudio.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/ThingFactory.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"

#include "RA3UnitCrateCollideOld.inl"

//-------------------------------------------------------------------------------------------------
RA3UnitCrateCollide::RA3UnitCrateCollide(Thing *thing, const ModuleData *moduleData)
	: RA3CrateCollide(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3UnitCrateCollide::~RA3UnitCrateCollide()
{
}

//-------------------------------------------------------------------------------------------------
/// (6E7010, E1) UnitCount of UnitType, or of the collector's own kind when there is no such type, for the team the collector's player
/// gets things in (83B300); each at a free place found within 20 of the collector (866350: Generals' findPositionAround, as here), turned as he is
Bool RA3UnitCrateCollide::executeCrateBehavior(Object *other)
{
	if (!ownEffect())
		return executeCrateBehaviorOld(other);

	const RA3UnitCrateCollideModuleData *d = getRA3UnitCrateCollideModuleData();
	const ThingTemplate *kind = TheThingFactory->findTemplate(d->m_unitType);
	if (kind == nullptr)
		kind = other->getTemplate();
	if (kind == nullptr)
		return FALSE;

	for (UnsignedInt left = d->m_unitCount; left != 0; --left)
	{
		Object *unit = TheThingFactory->newObject(kind, RA3Player::givenTeam(other->getControllingPlayer()));
		if (unit == nullptr)
			continue;
		Coord3D place = *other->getPosition();
		FindPositionOptions around;
		around.minRadius = 0.0f;
		around.maxRadius = 20.0f;
		ThePartitionManager->findPositionAround(&place, &around, &place);
		unit->setOrientation(other->getOrientation());
		unit->setPosition(&place);
	}
	soundFor(other);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3UnitCrateCollide::crc(Xfer *xfer)
{
	RA3CrateCollide::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3UnitCrateCollide::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	RA3CrateCollide::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3UnitCrateCollide::loadPostProcess()
{
	RA3CrateCollide::loadPostProcess();
}
