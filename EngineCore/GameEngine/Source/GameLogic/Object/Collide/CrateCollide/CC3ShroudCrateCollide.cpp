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

// CC3ShroudCrateCollide.cpp -- Command & Conquer 3 1.9 ShroudCrateCollide (0x671CC2, 0x5D1F9E).

#include "PreRTS.h"

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/MiscAudio.h"
#include "Common/Player.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/CC3ShroudCrateCollide.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"

//-------------------------------------------------------------------------------------------------
CC3ShroudCrateCollide::CC3ShroudCrateCollide(Thing *thing, const ModuleData *moduleData)
	: RA3CrateCollide(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
CC3ShroudCrateCollide::~CC3ShroudCrateCollide()
{
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x5D1F9E -> 0x7FB820 -> 0x7FEE61: clear shroud across all map cells for picker's player
// and play MiscAudio shroud crate pickup sound on the picker object.
Bool CC3ShroudCrateCollide::executeCrateBehavior(Object *other)
{
	if (other == nullptr)
		return FALSE;

	Player *cratePlayer = other->getControllingPlayer();
	if (cratePlayer != nullptr && ThePartitionManager != nullptr)
		ThePartitionManager->revealMapForPlayer(cratePlayer->getPlayerIndex());

	if (TheAudio != nullptr && TheAudio->getMiscAudio() != nullptr)
	{
		AudioEventRTS soundToPlay = TheAudio->getMiscAudio()->m_crateShroud;
		soundToPlay.setObjectID(other->getID());
		TheAudio->addAudioEvent(&soundToPlay);
	}
	soundFor(other);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void CC3ShroudCrateCollide::crc(Xfer *xfer)
{
	RA3CrateCollide::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void CC3ShroudCrateCollide::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3CrateCollide::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void CC3ShroudCrateCollide::loadPostProcess()
{
	RA3CrateCollide::loadPostProcess();
}
