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

#include "PreRTS.h"

#include "GameLogic/Module/RA3RadarBehavior.h"
#include "Common/INI.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3Player.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"

// ================================================================================================
// RA3RadarBehavior
// ================================================================================================

//-------------------------------------------------------------------------------------------------
RA3RadarBehavior::RA3RadarBehavior( Thing *thing, const ModuleData *moduleData ) : CreateModule( thing, moduleData ),
	m_giving(FALSE)
{
}

//-------------------------------------------------------------------------------------------------
RA3RadarBehavior::~RA3RadarBehavior()
{
}

//-------------------------------------------------------------------------------------------------
/// (6E47B0, E1)
void RA3RadarBehavior::onBuildComplete()
{
	if (!shouldDoOnBuildComplete())
		return;
	CreateModule::onBuildComplete();
	RA3Player *owner = RA3Player::of(getObject()->getControllingPlayer());
	if (owner && !m_giving)
	{
		owner->addRadarProducer(getObject()->getID());
		m_giving = TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
/// (6E47E0, E1)
void RA3RadarBehavior::onDelete()
{
	RA3Player *owner = RA3Player::of(getObject()->getControllingPlayer());
	if (owner && m_giving)
		owner->removeRadarProducer(getObject()->getID());
	m_giving = FALSE;
	CreateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
/// (6D5180, E1) whether it is built or not
void RA3RadarBehavior::onCapture( Player *oldOwner, Player *newOwner )
{
	if (!m_giving && !RA3Player::radarProducersOn())
		return;
	if (RA3Player *from = RA3Player::of(oldOwner))
		from->removeRadarProducer(getObject()->getID());
	RA3Player *to = RA3Player::of(newOwner);
	if (to)
		to->addRadarProducer(getObject()->getID());
	m_giving = to != nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3RadarBehavior::crc( Xfer *xfer )
{
	CreateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3RadarBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	CreateModule::xfer( xfer );
	xfer->xferBool( &m_giving );
}

//-------------------------------------------------------------------------------------------------
void RA3RadarBehavior::loadPostProcess()
{
	CreateModule::loadPostProcess();
	if (m_giving)
		if (RA3Player *owner = RA3Player::of(getObject()->getControllingPlayer()))
			owner->addRadarProducer(getObject()->getID());
}
