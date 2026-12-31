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

#include "GameLogic/Module/CC3KWContainExtensions.h"
#include "GameLogic/Module/RA3StatusBitsUpgrade.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/AIPathfind.h"	// (rules 4, E91 11-29, GD-5: RA3Pathfinder::ra3Rules4Game)
#include "Common/LogicSwitch.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

//-------------------------------------------------------------------------------------------------
void RA3StatusBitsUpgradeModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3UpgradeModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "StatusToSet", INI::parseAsciiStringVector, nullptr, offsetof(RA3StatusBitsUpgradeModuleData, m_statusToSet) },
		{ "StatusToClear", INI::parseAsciiStringVector, nullptr, offsetof(RA3StatusBitsUpgradeModuleData, m_statusToClear) },
		{ "ApplyToContained", INI::parseBool, nullptr, offsetof(RA3StatusBitsUpgradeModuleData, m_applyToContained) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3StatusBitsUpgrade::RA3StatusBitsUpgrade( Thing *thing, const ModuleData *moduleData ) : RA3UpgradeModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3StatusBitsUpgrade::~RA3StatusBitsUpgrade()
{
}

//-------------------------------------------------------------------------------------------------
void RA3StatusBitsUpgrade::setStatus(Object *obj, const AsciiString &name, Bool on)
{
	// (R5.9) for its weapons (RA3WeaponStatuses), and the engine's status of that name if it has one
	RA3WeaponStatuses::setByData(obj, name.str(), on);
}

//-------------------------------------------------------------------------------------------------
void RA3StatusBitsUpgrade::upgradeImplementation()
{
	const RA3StatusBitsUpgradeModuleData *d = getRA3StatusBitsUpgradeModuleData();
	for (const AsciiString &n : d->m_statusToClear)
		setStatus(getObject(), n, FALSE);
	for (const AsciiString &n : d->m_statusToSet)
		setStatus(getObject(), n, TRUE);
	CC3KWContainExtensions::applyStatusBitsToContained(
		getObject(), d->m_statusToSet, d->m_statusToClear, d->m_applyToContained, FALSE);
}

//-------------------------------------------------------------------------------------------------
void RA3StatusBitsUpgrade::undoUpgrade()
{
	// CustomSageEngine (rules 4, E104 11-30, UG-4; R42C-14: 79B140, E1: Mask_apply128 with 0 on StatusToSet (data +0x24), then with 1
	// on StatusToClear (+0x40); then data +8's model condition, not imported (UG-11)): the IFV's REPAIR_ALLIES_WHEN_IDLE /
	// WEAPON_UPGRADED_02 / ENABLE_TRACER_DRAW go with its passenger, the Hammer's WEAPON_UPGRADED_01 / _02 with the weapon it
	// leeched. Whoever else set them (another module, the veterancy's): cleared too, as the original
	const RA3StatusBitsUpgradeModuleData *d = getRA3StatusBitsUpgradeModuleData();
	for (const AsciiString &n : d->m_statusToSet)
		setStatus(getObject(), n, FALSE);
	for (const AsciiString &n : d->m_statusToClear)
		setStatus(getObject(), n, TRUE);
	CC3KWContainExtensions::applyStatusBitsToContained(
		getObject(), d->m_statusToSet, d->m_statusToClear, d->m_applyToContained, TRUE);
}

//-------------------------------------------------------------------------------------------------
void RA3StatusBitsUpgrade::crc( Xfer *xfer )
{
	RA3UpgradeModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/// (6F8130, E1) its version, and what every upgrade module saves
void RA3StatusBitsUpgrade::xfer( Xfer *xfer ) { xferPlain(xfer); }

//-------------------------------------------------------------------------------------------------
void RA3StatusBitsUpgrade::loadPostProcess()
{
	RA3UpgradeModule::loadPostProcess();
}

