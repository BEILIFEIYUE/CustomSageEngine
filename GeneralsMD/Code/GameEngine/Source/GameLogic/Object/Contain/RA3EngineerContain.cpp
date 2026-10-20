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

// RA3EngineerContain.cpp -- Red Alert 3's EngineerContain: engineers capture and repair buildings (RA3EngineerContain.h)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/Team.h"
#include "Common/Xfer.h"
#include "GameClient/FXList.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3EngineerContain.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
RA3EngineerContainModuleData::RA3EngineerContainModuleData() : m_fxForCapture(nullptr), m_fxForRepair(nullptr)
{
	m_containMax = 1;
}

//-------------------------------------------------------------------------------------------------
void RA3EngineerContainModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	OpenContainModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "FXForCapture", INI::parseFXList, nullptr, offsetof(RA3EngineerContainModuleData, m_fxForCapture) },
		{ "FXForRepair", INI::parseFXList, nullptr, offsetof(RA3EngineerContainModuleData, m_fxForRepair) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3EngineerContain::RA3EngineerContain( Thing *thing, const ModuleData *moduleData ) : OpenContain( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3EngineerContain::~RA3EngineerContain()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3EngineerContain::isFriendly( const Object *engineer ) const
{
	const Object *us = getObject();
	return engineer->getControllingPlayer() == us->getControllingPlayer() || engineer->getRelationship(us) == ALLIES;
}

//-------------------------------------------------------------------------------------------------
/** Who may get in: whom the PassengerFilter takes; one at a time; not into a building going up, sold or dead; for his
	* own side's only a damaged one. */
//-------------------------------------------------------------------------------------------------
Bool RA3EngineerContain::isValidContainerFor( const Object *obj, Bool checkCapacity ) const
{
	if (!obj || !OpenContain::isValidContainerFor(obj, checkCapacity))
		return FALSE;
	const Object *us = getObject();
	if (us->isEffectivelyDead() || us->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || us->testStatus(OBJECT_STATUS_SOLD))
		return FALSE;
	if (checkCapacity && getContainCount() > 0)
		return FALSE;
	if (isFriendly(obj))
	{
		const BodyModuleInterface *body = us->getBodyModule();
		return body && body->getHealth() < body->getMaxHealth();
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** The engineers that got in do their work and are used up. */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3EngineerContain::update()
{
	OpenContain::update();
	Object *us = getObject();
	const RA3EngineerContainModuleData *d = getRA3EngineerContainModuleData();
	ContainedItemsList::const_iterator it = getContainList().begin();
	while (it != getContainList().end())
	{
		Object *engineer = *it;
		++it;
		if (!us->isEffectivelyDead())
		{
			if (isFriendly(engineer))
			{
				if (BodyModuleInterface *body = us->getBodyModule())
				{
					DamageInfo heal;
					heal.in.m_damageType = DAMAGE_HEALING;
					heal.in.m_deathType = DEATH_NONE;
					heal.in.m_sourceID = engineer->getID();
					heal.in.m_amount = body->getMaxHealth();
					body->attemptHealing(&heal);
				}
				FXList::doFXObj(d->m_fxForRepair, us);
			}
			else if (Player *p = engineer->getControllingPlayer())
			{
				us->defect(p->getDefaultTeam(), 0);
				FXList::doFXObj(d->m_fxForCapture, us);
			}
		}
		removeFromContain(engineer);
		TheGameLogic->destroyObject(engineer);
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3EngineerContain::crc( Xfer *xfer )
{
	OpenContain::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3EngineerContain::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	OpenContain::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3EngineerContain::loadPostProcess()
{
	OpenContain::loadPostProcess();
}
