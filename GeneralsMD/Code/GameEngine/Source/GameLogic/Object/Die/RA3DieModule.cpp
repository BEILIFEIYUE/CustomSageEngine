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

// RA3DieModule.cpp -- Red Alert 3 DieMuxData and abstract RA3DieModule base

#include "PreRTS.h"

#include "Common/Player.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3DieModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

namespace
{
Bool ra3DieStatusOn(const Object *obj, const AsciiString &status)
{
	if (RA3WeaponStatuses::isOn(obj, status.str()))
		return TRUE;
	const Int bit = ObjectStatusMaskType::getSingleBitFromName(status.str());
	return bit >= 0 && obj->testStatus((ObjectStatusTypes)bit);
}

Bool ra3DieHasUpgrade(const Object *obj, const AsciiString &name)
{
	const RA3UpgradeTemplate *u = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(name) : nullptr;
	if (!u)
		return FALSE;
	if (u->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER)
		return obj->getControllingPlayer() && obj->getControllingPlayer()->hasRA3UpgradeComplete(u);
	return RA3ObjectExtension::hasUpgrade(obj, u);
}
}

//-------------------------------------------------------------------------------------------------
RA3DieMuxData::RA3DieMuxData() :
	m_deathTypes(DEATH_TYPE_FLAGS_ALL),
	m_veterancyLevels(VETERANCY_LEVEL_FLAGS_ALL)
{
}

//-------------------------------------------------------------------------------------------------
const FieldParse *RA3DieMuxData::getFieldParse()
{
	static const FieldParse dataFieldParse[] =
	{
		{ "DeathTypes",          INI::parseDeathTypeFlags,          nullptr, offsetof(RA3DieMuxData, m_deathTypes) },
		{ "VeterancyLevels",     INI::parseVeterancyLevelFlags,     nullptr, offsetof(RA3DieMuxData, m_veterancyLevels) },
		{ "ExemptStatus",        ObjectStatusMaskType::parseFromINI, nullptr, offsetof(RA3DieMuxData, m_exemptStatus) },
		{ "RequiredStatus",      ObjectStatusMaskType::parseFromINI, nullptr, offsetof(RA3DieMuxData, m_requiredStatus) },
		{ "RA3ExemptStatus",     INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3DieMuxData, m_ra3ExemptStatus) },
		{ "RA3RequiredStatus",   INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3DieMuxData, m_ra3RequiredStatus) },
		{ "RA3UpgradeRequired",  INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3DieMuxData, m_ra3UpgradeRequired) },
		{ "RA3UpgradeForbidden", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3DieMuxData, m_ra3UpgradeForbidden) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	return dataFieldParse;
}

//-------------------------------------------------------------------------------------------------
Bool RA3DieMuxData::isDieApplicable(const Object *obj, const DamageInfo *damageInfo) const
{
	if (!getDeathTypeFlag(m_deathTypes, damageInfo->in.m_deathType))
		return FALSE;

	if (!getVeterancyLevelFlag(m_veterancyLevels, obj->getVeterancyLevel()))
		return FALSE;

	if (!obj->getStatusBits().testForNone(m_exemptStatus))
		return FALSE;

	if (!obj->getStatusBits().testForAll(m_requiredStatus))
		return FALSE;

	for (const AsciiString &st : m_ra3ExemptStatus)
		if (ra3DieStatusOn(obj, st))
			return FALSE;
	for (const AsciiString &st : m_ra3RequiredStatus)
		if (!ra3DieStatusOn(obj, st))
			return FALSE;
	for (const AsciiString &u : m_ra3UpgradeRequired)
		if (!ra3DieHasUpgrade(obj, u))
			return FALSE;
	for (const AsciiString &u : m_ra3UpgradeForbidden)
		if (ra3DieHasUpgrade(obj, u))
			return FALSE;

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3DieModule::crc(Xfer *xfer)
{
	BehaviorModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3DieModule::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	BehaviorModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3DieModule::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
