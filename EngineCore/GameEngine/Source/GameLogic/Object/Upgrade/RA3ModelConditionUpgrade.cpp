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

// RA3ModelConditionUpgrade.cpp -- Red Alert 3's ModelConditionUpgrade (1:1 module).

#include "PreRTS.h"

#include "GameLogic/Module/RA3ModelConditionUpgrade.h"

#include "Common/BitFlagsIO.h"
#include "Common/Xfer.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3ModelConditionUpgradeModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3UpgradeModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "AddConditionFlags", ModelConditionFlags::parseFromINI, nullptr, offsetof(RA3ModelConditionUpgradeModuleData, m_addFlags) },
		{ "RemoveConditionFlags", ModelConditionFlags::parseFromINI, nullptr, offsetof(RA3ModelConditionUpgradeModuleData, m_removeFlags) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3ModelConditionUpgrade::RA3ModelConditionUpgrade( Thing *thing, const ModuleData *moduleData )
	: RA3UpgradeModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3ModelConditionUpgrade::~RA3ModelConditionUpgrade()
{
}

//-------------------------------------------------------------------------------------------------
/// (7598F0, E1) its RemoveConditionFlags off, then its AddConditionFlags on. (TempConditionFlag and its time: nothing in the data has them)
void RA3ModelConditionUpgrade::upgradeImplementation()
{
	const RA3ModelConditionUpgradeModuleData *d = getRA3ModelConditionUpgradeModuleData();
	if (d->m_removeFlags.any())
		getObject()->clearModelConditionFlags(d->m_removeFlags);
	if (d->m_addFlags.any())
		getObject()->setModelConditionFlags(d->m_addFlags);
}

//-------------------------------------------------------------------------------------------------
/// (712310, E1) the ones it took on, then the ones it gave off
void RA3ModelConditionUpgrade::undoUpgrade()
{
	const RA3ModelConditionUpgradeModuleData *d = getRA3ModelConditionUpgradeModuleData();
	if (d->m_removeFlags.any())
		getObject()->setModelConditionFlags(d->m_removeFlags);
	if (d->m_addFlags.any())
		getObject()->clearModelConditionFlags(d->m_addFlags);
}

//-------------------------------------------------------------------------------------------------
void RA3ModelConditionUpgrade::crc( Xfer *xfer )
{
	RA3UpgradeModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/// (6F8130, E1) its version, and what every upgrade module saves
void RA3ModelConditionUpgrade::xfer( Xfer *xfer ) { xferPlain(xfer); }

//-------------------------------------------------------------------------------------------------
void RA3ModelConditionUpgrade::loadPostProcess()
{
	RA3UpgradeModule::loadPostProcess();
}
