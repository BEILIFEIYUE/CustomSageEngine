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

// RA3InactiveBody.cpp -- the body of an object with no health (RA3InactiveBody.h)

#include "PreRTS.h"

#include "Common/Xfer.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/RA3InactiveBody.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
/** (7E2060) */
//-------------------------------------------------------------------------------------------------
RA3InactiveBody::RA3InactiveBody( Thing *thing, const ModuleData *moduleData ) : BodyModule( thing, moduleData )
{
	getObject()->setEffectivelyDead( true );
}

//-------------------------------------------------------------------------------------------------
RA3InactiveBody::~RA3InactiveBody()
{
}

//-------------------------------------------------------------------------------------------------
/** (6D5C40; Command & Conquer 3 5C1384) */
//-------------------------------------------------------------------------------------------------
Real RA3InactiveBody::estimateDamage( DamageInfoInput &damageInfo ) const
{
	return damageInfo.m_damageType == DAMAGE_UNRESISTABLE ? damageInfo.m_amount : 0.0f;
}

//-------------------------------------------------------------------------------------------------
/** (7A3270) */
//-------------------------------------------------------------------------------------------------
void RA3InactiveBody::attemptDamage( DamageInfo *damageInfo )
{
	if (damageInfo == nullptr)
		return;
	if (damageInfo->in.m_damageType == DAMAGE_HEALING)
	{
		attemptHealing( damageInfo );
		return;
	}
	damageInfo->out.m_actualDamageDealt = 0.0f;
	damageInfo->out.m_actualDamageClipped = 0.0f;
	damageInfo->out.m_noEffect = TRUE;
	if (damageInfo->in.m_damageType == DAMAGE_UNRESISTABLE)
	{
		damageInfo->out.m_noEffect = FALSE;
		if (!m_dieCalled)
		{
			getObject()->onDie( damageInfo );
			m_dieCalled = TRUE;
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** (6D5C70) */
//-------------------------------------------------------------------------------------------------
void RA3InactiveBody::attemptHealing( DamageInfo *damageInfo )
{
	if (damageInfo == nullptr)
		return;
	if (damageInfo->in.m_damageType != DAMAGE_HEALING)
	{
		attemptDamage( damageInfo );
		return;
	}
	damageInfo->out.m_actualDamageDealt = 0.0f;
	damageInfo->out.m_actualDamageClipped = 0.0f;
	damageInfo->out.m_noEffect = TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3InactiveBody::crc( Xfer *xfer )
{
	BodyModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** (6D5CB0) version 2: whether its death was told; 1: not saved */
//-------------------------------------------------------------------------------------------------
void RA3InactiveBody::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	BodyModule::xfer( xfer );
	if (version >= 2)
		xfer->xferBool( &m_dieCalled );
}

//-------------------------------------------------------------------------------------------------
void RA3InactiveBody::loadPostProcess()
{
	BodyModule::loadPostProcess();
}
