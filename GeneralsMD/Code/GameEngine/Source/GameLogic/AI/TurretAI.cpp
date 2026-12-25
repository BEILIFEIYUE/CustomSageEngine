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

// TurretAI.cpp
// What both engines' turrets share (TurretAI.h); Zero Hour's is ZHTurretAI.cpp, SAGE 2's RA3TurretAI.cpp

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/INI.h"

#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/ZHTurretAI.h"

//----------------------------------------------------------------------------------------------------------
TurretAIData::Factory TurretAIData::s_factory = nullptr;

//----------------------------------------------------------------------------------------------------------
/*static*/ TurretAIData *TurretAIData::create()
{
	TurretAIData *data = s_factory != nullptr ? s_factory() : nullptr;
	return data != nullptr ? data : newInstance(ZHTurretAIData);
}

//----------------------------------------------------------------------------------------------------------
TurretAI::TurretAI(Object* owner, const TurretAIData* data, WhichTurretType tur) :
	m_data(data),
	m_whichTurret(tur),
	m_owner(owner),
	m_angle(data->m_naturalTurretAngle),
	m_pitch(data->m_naturalTurretPitch),
	m_target(TARGET_NONE),
	m_enabled(!data->m_initiallyDisabled)
{
	if (m_data->m_turretWeaponSlots == 0 && !m_data->mayHoldNoWeapon())
	{
		DEBUG_CRASH(("TurretAI MUST specify controlled weapon slots!"));
		throw INI_INVALID_DATA;
	}
}
