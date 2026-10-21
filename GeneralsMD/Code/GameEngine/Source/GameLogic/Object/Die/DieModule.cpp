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

// FILE: DieModule.cpp ////////////////////////////////////////////////////////////////////////////
// Author:
// Desc:
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#define DEFINE_OBJECT_STATUS_NAMES
#include "Common/Player.h"
#include "Common/Upgrade.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"





//-------------------------------------------------------------------------------------------------
DieMuxData::DieMuxData() :
	m_deathTypes(DEATH_TYPE_FLAGS_ALL),
	m_veterancyLevels(VETERANCY_LEVEL_FLAGS_ALL)
{
}

//-------------------------------------------------------------------------------------------------
const FieldParse* DieMuxData::getFieldParse()
{
	static const FieldParse dataFieldParse[] =
	{
		{ "DeathTypes",				INI::parseDeathTypeFlags,						nullptr, offsetof( DieMuxData, m_deathTypes ) },
		{ "VeterancyLevels",	INI::parseVeterancyLevelFlags,			nullptr, offsetof( DieMuxData, m_veterancyLevels ) },
		{ "ExemptStatus",			ObjectStatusMaskType::parseFromINI,	nullptr,	offsetof( DieMuxData, m_exemptStatus ) },
		{ "RequiredStatus",		ObjectStatusMaskType::parseFromINI, nullptr,	offsetof( DieMuxData, m_requiredStatus ) },
		{ "RA3ExemptStatus",	INI::parseAsciiStringVectorAppend, nullptr,	offsetof( DieMuxData, m_ra3ExemptStatus ) },
		{ "RA3RequiredStatus",	INI::parseAsciiStringVectorAppend, nullptr,	offsetof( DieMuxData, m_ra3RequiredStatus ) },
		{ "RA3UpgradeRequired",	INI::parseAsciiStringVectorAppend, nullptr,	offsetof( DieMuxData, m_ra3UpgradeRequired ) },
		{ "RA3UpgradeForbidden",	INI::parseAsciiStringVectorAppend, nullptr,	offsetof( DieMuxData, m_ra3UpgradeForbidden ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
  return dataFieldParse;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R5.11): a Red Alert 3 status by name: one of its own (RA3WeaponStatuses), or one the engine keeps
	itself (AIRBORNE_TARGET) */
static Bool ra3StatusOn(const Object *obj, const AsciiString &status)
{
	if (RA3WeaponStatuses::isOn(obj, status.str()))
		return TRUE;
	const Int bit = ObjectStatusMaskType::getSingleBitFromName(status.str());
	return bit >= 0 && obj->testStatus((ObjectStatusTypes)bit);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R6.4): whether the object, or its player, has that upgrade (an unknown one: no) */
static Bool ra3HasUpgrade(const Object *obj, const AsciiString &name)
{
	const UpgradeTemplate *u = TheUpgradeCenter ? TheUpgradeCenter->findUpgrade(name) : nullptr;
	if (!u)
		return FALSE;
	if (u->getUpgradeType() == UPGRADE_TYPE_PLAYER)
		return obj->getControllingPlayer() && obj->getControllingPlayer()->hasUpgradeComplete(u);
	return obj->hasUpgrade(u);
}

//-------------------------------------------------------------------------------------------------
Bool DieMuxData::isDieApplicable(const Object* obj, const DamageInfo *damageInfo) const
{
	// wrong death type? punt
	if (!getDeathTypeFlag(m_deathTypes, damageInfo->in.m_deathType))
		return false;

	// wrong vet level? punt
	if (!getVeterancyLevelFlag(m_veterancyLevels, obj->getVeterancyLevel()))
		return false;

	// all 'exempt' bits must be clear for us to run.
	if( !obj->getStatusBits().testForNone( m_exemptStatus ) )
		return false;

	// all 'required' bits must be set for us to run.
	if( !obj->getStatusBits().testForAll( m_requiredStatus ) )
		return false;

	// OpenCNC (Red Alert 3, R5.11): the same with Red Alert 3's statuses (a frozen infantryman shatters)
	for (const AsciiString &st : m_ra3ExemptStatus)
		if (ra3StatusOn(obj, st))
			return false;
	for (const AsciiString &st : m_ra3RequiredStatus)
		if (!ra3StatusOn(obj, st))
			return false;
	// OpenCNC (Red Alert 3, R6.4): the upgrades it needs or forbids (UpgradeRequired, UpgradeForbidden)
	for (const AsciiString &u : m_ra3UpgradeRequired)
		if (!ra3HasUpgrade(obj, u))
			return false;
	for (const AsciiString &u : m_ra3UpgradeForbidden)
		if (ra3HasUpgrade(obj, u))
			return false;

	return true;
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void DieModule::crc( Xfer *xfer )
{

	// extend base class
	BehaviorModule::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer Method */
// ------------------------------------------------------------------------------------------------
void DieModule::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// call base class
	BehaviorModule::xfer( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void DieModule::loadPostProcess()
{

	// call base class
	BehaviorModule::loadPostProcess();

}
