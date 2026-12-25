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
// RA3CaptureSpecialAbilityUpdate.cpp -- 1:1 module for CaptureSpecialAbilityUpdate.xsd
// (retail CaptureSpecialAbilityUpdate ctor 0x00769F60, hash 0x313998B5).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/Player.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3CaptureSpecialAbilityUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"

//-------------------------------------------------------------------------------------------------
void RA3CaptureSpecialAbilityUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate", RA3SpecialPowerStore::parseRA3SpecialPowerTemplateINI, nullptr, offsetof(RA3CaptureSpecialAbilityUpdateModuleData, m_specialPowerTemplate) },
		{ "StartAbilityRange",    INI::parseReal,                 nullptr, offsetof(RA3CaptureSpecialAbilityUpdateModuleData, m_startAbilityRange) },
		{ "PreparationTime",      INI::parseDurationUnsignedInt,  nullptr, offsetof(RA3CaptureSpecialAbilityUpdateModuleData, m_preparationFrames) },
		{ "UnpackTime",           INI::parseDurationUnsignedInt,  nullptr, offsetof(RA3CaptureSpecialAbilityUpdateModuleData, m_unpackFrames) },
		{ "PackTime",             INI::parseDurationUnsignedInt,  nullptr, offsetof(RA3CaptureSpecialAbilityUpdateModuleData, m_packFrames) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3CaptureSpecialAbilityUpdate::RA3CaptureSpecialAbilityUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	setWakeFrame( getObject(), UPDATE_SLEEP_FOREVER );
}

//-------------------------------------------------------------------------------------------------
RA3CaptureSpecialAbilityUpdate::~RA3CaptureSpecialAbilityUpdate()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3CaptureSpecialAbilityUpdate::initiateIntentToDoSpecialPower(
	const RA3SpecialPowerTemplate *specialPowerTemplate,
	const Object *targetObj,
	const Coord3D * /*targetPos*/,
	const Waypoint * /*way*/,
	UnsignedInt /*commandOptions*/ )
{
	if (specialPowerTemplate == nullptr || specialPowerTemplate != getRA3CaptureSpecialAbilityUpdateModuleData()->m_specialPowerTemplate)
		return FALSE;
	m_targetID = targetObj != nullptr ? targetObj->getID() : INVALID_ID;
	m_active = (m_targetID != INVALID_ID);
	setWakeFrame( getObject(), m_active ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER );
	return m_active;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3CaptureSpecialAbilityUpdate::update()
{
	if (!m_active || getObject()->isEffectivelyDead())
	{
		m_active = FALSE;
		m_targetID = INVALID_ID;
		return UPDATE_SLEEP_FOREVER;
	}
	Object *target = TheGameLogic->findObjectByID(m_targetID);
	if (target == nullptr || target->isEffectivelyDead())
	{
		m_active = FALSE;
		m_targetID = INVALID_ID;
		return UPDATE_SLEEP_FOREVER;
	}
	target->defect( getObject()->getControllingPlayer()->getDefaultTeam(), RA3ObjectExtension::capturedTime() );
	m_active = FALSE;
	m_targetID = INVALID_ID;
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3CaptureSpecialAbilityUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3CaptureSpecialAbilityUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_active );
	xfer->xferObjectID( &m_targetID );
}

//-------------------------------------------------------------------------------------------------
void RA3CaptureSpecialAbilityUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
