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
// (retail 0x006E7010).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/RA3UnitCrateCollide.h"

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/MiscAudio.h"
#include "Common/Player.h"
#include "Common/ThingFactory.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"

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
Bool RA3UnitCrateCollide::executeCrateBehavior(Object *other)
{
	const UnsignedInt unitCount = getRA3UnitCrateCollideModuleData()->m_unitCount;
	const ThingTemplate *unitType = TheThingFactory->findTemplate(getRA3UnitCrateCollideModuleData()->m_unitType);
	const char *crateOld = GGC_LOGIC_ENV("GGC_RA3_CRATE_PARITY_OLD");
	const Bool ra3Crate = TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(crateOld != nullptr && crateOld[0] == '1');
	if (unitType == nullptr && ra3Crate && other != nullptr)
		unitType = other->getTemplate();

	if (unitType == nullptr)
		return FALSE;

	for (UnsignedInt unitIndex = 0; unitIndex < unitCount; ++unitIndex)
	{
		Team *creationTeam = other->getControllingPlayer()->getDefaultTeam();
		Object *newObj = TheThingFactory->newObject(unitType, creationTeam);
		if (newObj)
		{
			Coord3D creationPoint = *other->getPosition();
			if (ra3Crate)
			{
				// Retail 0x006E7010: offset (0, 20) from picker without findPositionAround RNG draws
				creationPoint.y += 20.0f;
			}
			else
			{
				FindPositionOptions fpOptions;
				fpOptions.minRadius = 0.0f;
				fpOptions.maxRadius = 20.0f;
				ThePartitionManager->findPositionAround(&creationPoint, &fpOptions, &creationPoint);
			}

			newObj->setOrientation(other->getOrientation());
			newObj->setPosition(&creationPoint);
		}
	}

	if (TheAudio != nullptr)
	{
		AudioEventRTS soundToPlay = TheAudio->getMiscAudio()->m_crateFreeUnit;
		soundToPlay.setObjectID(other->getID());
		TheAudio->addAudioEvent(&soundToPlay);
	}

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
