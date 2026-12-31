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

// RA3UnitCrateCollideOld.inl -- what a crate did before 1.12's was read: Command & Conquer 3's, and Red Alert 3's
// with CSE_RA3_CRATE_PICKUP_OLD=1 (who may have it) or CSE_RA3_CRATE_EFFECT_OLD=1 (what it does).
// Included by RA3UnitCrateCollide.cpp.

#pragma once

//-------------------------------------------------------------------------------------------------
Bool RA3UnitCrateCollide::executeCrateBehaviorOld(Object *other)
{
	const UnsignedInt unitCount = getRA3UnitCrateCollideModuleData()->m_unitCount;
	const ThingTemplate *unitType = TheThingFactory->findTemplate(getRA3UnitCrateCollideModuleData()->m_unitType);
	const char *crateOld = CSE_LOGIC_ENV("CSE_RA3_CRATE_PARITY_OLD");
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
