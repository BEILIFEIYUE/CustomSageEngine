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
// RA3MoneyCrateCollide.cpp -- 1:1 Red Alert 3 module for MoneyCrateCollide.xsd.
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/RA3MoneyCrateCollide.h"

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/MiscAudio.h"
#include "Common/Player.h"
#include "Common/Xfer.h"
#include "GameClient/RA3InGameUI.h"
#include "GameLogic/Object.h"

#include "RA3MoneyCrateCollideOld.inl"

//-------------------------------------------------------------------------------------------------
RA3MoneyCrateCollide::RA3MoneyCrateCollide(Thing *thing, const ModuleData *moduleData)
	: RA3CrateCollide(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3MoneyCrateCollide::~RA3MoneyCrateCollide()
{
}

//-------------------------------------------------------------------------------------------------
/// (6E6ED0, E1) the money to the collector's player, counted as earned; what he got rises over the crate in the colour of whose it is (86A550,
/// ABEC80); then the crate's own sound
Bool RA3MoneyCrateCollide::executeCrateBehavior(Object *other)
{
	if (!ownEffect())
		return executeCrateBehaviorOld(other);

	if (Player *player = other->getControllingPlayer())
	{
		const UnsignedInt got = payFor(player, getRA3MoneyCrateCollideModuleData()->m_moneyProvided);
		RA3InGameUI::addCashFloatingText(getObject(), (Int)got, getObject()->getControllingPlayer());
	}
	soundFor(other);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3MoneyCrateCollide::crc(Xfer *xfer)
{
	RA3CrateCollide::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3MoneyCrateCollide::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	RA3CrateCollide::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3MoneyCrateCollide::loadPostProcess()
{
	RA3CrateCollide::loadPostProcess();
}
