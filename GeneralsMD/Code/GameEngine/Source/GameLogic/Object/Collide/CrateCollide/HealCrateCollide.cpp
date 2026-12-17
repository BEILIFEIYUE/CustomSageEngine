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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: MoneyCrateCollide.cpp ///////////////////////////////////////////////////////////////////////
// Author: Graham Smallwood, March 2002
// Desc:   A crate that heals everything owned by the collider
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/AudioEventRTS.h"
#include "Common/MiscAudio.h"
#include "Common/Player.h"
#include "Common/Xfer.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/HealCrateCollide.h"

namespace
{
void parseHealCrateFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}
}

void HealCrateCollideModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	CrateCollideModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Range", INI::parseReal, nullptr, offsetof(HealCrateCollideModuleData, m_range) },
		{ "Filter", parseHealCrateFilter, nullptr, offsetof(HealCrateCollideModuleData, m_filter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
HealCrateCollide::HealCrateCollide( Thing *thing, const ModuleData* moduleData ) : CrateCollide( thing, moduleData )
{

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
HealCrateCollide::~HealCrateCollide()
{

}

//-------------------------------------------------------------------------------------------------
Bool HealCrateCollide::executeCrateBehavior( Object *other )
{
	const HealCrateCollideModuleData *d = getHealCrateCollideModuleData();
	if (d && d->m_range >= 0.0f)
	{
		// OpenCNC (RAU 0x00731AF0): Range == 0 heals collider to full; Range > 0 heals units within Range matching ObjectFilter
		if (d->m_range <= 0.0f)
		{
			if (BodyModuleInterface *body = other->getBodyModule())
				other->attemptHealing(body->getMaxHealth(), getObject());
		}
		else
		{
			PartitionFilterAlive filterAlive;
			PartitionFilterSameMapStatus filterMapStatus(other);
			PartitionFilter *filters[] = { &filterAlive, &filterMapStatus, nullptr };
			ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(getObject()->getPosition(), d->m_range, FROM_CENTER_2D, filters);
			MemoryPoolObjectHolder hold(iter);
			for (Object *u = iter->first(); u; u = iter->next())
			{
				if (d->m_filter.isSet() ? !d->m_filter.matches(u, other) : (other->getRelationship(u) != ALLIES))
					continue;
				if (BodyModuleInterface *body = u->getBodyModule())
					u->attemptHealing(body->getMaxHealth(), getObject());
			}
		}
	}
	else
	{
		Player* cratePlayer = other->getControllingPlayer();
		if (cratePlayer)
			cratePlayer->healAllObjects();
	}

	//Play a crate pickup sound.
	if (!d || d->m_executeAudioEvent.isEmpty())
	{
		AudioEventRTS soundToPlay = TheAudio->getMiscAudio()->m_crateHeal;
		soundToPlay.setPosition( other->getPosition() );
		TheAudio->addAudioEvent(&soundToPlay);
	}

	return TRUE;
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void HealCrateCollide::crc( Xfer *xfer )
{

	// extend base class
	CrateCollide::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void HealCrateCollide::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	CrateCollide::xfer( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void HealCrateCollide::loadPostProcess()
{

	// extend base class
	CrateCollide::loadPostProcess();

}

