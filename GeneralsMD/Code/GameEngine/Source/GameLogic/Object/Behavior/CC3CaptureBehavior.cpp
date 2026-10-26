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
// CC3CaptureBehavior.cpp -- what a building does for the player who takes it (CC3CaptureBehavior.h, multi-game 1.3.13)
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CC3CaptureBehavior.h"
#include "GameLogic/Object.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
void CC3CaptureBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "GrantMoney", INI::parseUnsignedInt, nullptr, offsetof(CC3CaptureBehaviorModuleData, m_grantMoney) },
		{ "GrantMoneyOneTime", INI::parseBool, nullptr, offsetof(CC3CaptureBehaviorModuleData, m_grantMoneyOneTime) },
		{ "SlavedCaptureObject", INI::parseAsciiString, nullptr, offsetof(CC3CaptureBehaviorModuleData, m_slaved) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
CC3CaptureBehavior::CC3CaptureBehavior( Thing *thing, const ModuleData *moduleData )
	: BehaviorModule( thing, moduleData ), m_granted(FALSE)
{
}

//-------------------------------------------------------------------------------------------------
CC3CaptureBehavior::~CC3CaptureBehavior()
{
}

//-------------------------------------------------------------------------------------------------
void CC3CaptureBehavior::onCapture( Player *oldOwner, Player *newOwner )
{
	const CC3CaptureBehaviorModuleData *d = getCC3CaptureBehaviorModuleData();
	if (newOwner == nullptr || newOwner == oldOwner || newOwner == ThePlayerList->getNeutralPlayer())
		return;
	if (d->m_grantMoney > 0 && !(d->m_grantMoneyOneTime && m_granted))
	{
		newOwner->getMoney()->deposit(d->m_grantMoney);
		m_granted = TRUE;
	}
	const ThingTemplate *slaved = d->m_slaved.isEmpty() ? nullptr : TheThingFactory->findTemplate(d->m_slaved);
	if (slaved == nullptr)
		return;
	// (all of them first: a new team for one changes nothing in the list, but to be safe)
	std::vector<Object *> taken;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (o != getObject() && !o->isEffectivelyDead() && o->getTemplate()->isEquivalentTo(slaved) &&
		    o->getControllingPlayer() != newOwner)
			taken.push_back(o);
	for (Object *o : taken)
		o->setTeam(newOwner->getDefaultTeam());
}

//-------------------------------------------------------------------------------------------------
void CC3CaptureBehavior::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
	xfer->xferBool( &m_granted );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: whether the money was given */
//-------------------------------------------------------------------------------------------------
void CC3CaptureBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	BehaviorModule::xfer( xfer );
	xfer->xferBool( &m_granted );
}

//-------------------------------------------------------------------------------------------------
void CC3CaptureBehavior::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
