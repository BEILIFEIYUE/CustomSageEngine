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
#include "Common/RA3Player.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3DieModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <algorithm>

namespace
{
Bool ra3DieStatusOn(const Object *obj, const AsciiString &status)
{
	return RA3WeaponStatuses::has(obj, status.str());
}

Bool ra3DieHasUpgrade(const Object *obj, const AsciiString &name)
{
	const RA3UpgradeTemplate *u = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(name) : nullptr;
	if (!u)
		return FALSE;
	if (u->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER)
		return obj->getControllingPlayer() && RA3Player::of(obj->getControllingPlayer())->hasRA3UpgradeComplete(u);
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
/** (734E00, E1) the kind of death, then every status it must have, then none that it must not. (769120, E1) CreateObjectDie's
	* upgrades: all it must have, none that it must not. DamageAmountRequired and the killer's angles have no data; the levels
	* are Zero Hour's and Command & Conquer 3's data only */
Bool RA3DieMuxData::isDieApplicable(const Object *obj, const DamageInfo *damageInfo) const
{
	const auto on = [obj](const AsciiString &status) { return ra3DieStatusOn(obj, status); };
	const auto has = [obj](const AsciiString &upgrade) { return ra3DieHasUpgrade(obj, upgrade); };
	return getDeathTypeFlag(m_deathTypes, damageInfo->in.m_deathType) &&
		getVeterancyLevelFlag(m_veterancyLevels, obj->getVeterancyLevel()) &&
		obj->getStatusBits().testForAll(m_requiredStatus) &&
		std::all_of(m_ra3RequiredStatus.begin(), m_ra3RequiredStatus.end(), on) &&
		obj->getStatusBits().testForNone(m_exemptStatus) &&
		std::none_of(m_ra3ExemptStatus.begin(), m_ra3ExemptStatus.end(), on) &&
		std::all_of(m_ra3UpgradeRequired.begin(), m_ra3UpgradeRequired.end(), has) &&
		std::none_of(m_ra3UpgradeForbidden.begin(), m_ra3UpgradeForbidden.end(), has);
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
