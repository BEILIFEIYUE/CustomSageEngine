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
// RA3GiveProductionBonusSpecialPower.cpp -- 1:1 module for GiveProductionBonusSpecialPower.xsd
// (retail GiveProductionBonusSpecialPower ctor 0x007363C0, hash 0x8ED33E53).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/Xfer.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/RA3GiveProductionBonusSpecialPower.h"

//-------------------------------------------------------------------------------------------------
void RA3GiveProductionBonusSpecialPowerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SpecialPowerModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "BuildCostBonus",       INI::parseReal, nullptr, offsetof(RA3GiveProductionBonusSpecialPowerModuleData, m_buildCostBonus) },
		{ "BuildCostBonusAllies", INI::parseReal, nullptr, offsetof(RA3GiveProductionBonusSpecialPowerModuleData, m_buildCostBonusAllies) },
		{ "BuildTimeBonus",       INI::parseReal, nullptr, offsetof(RA3GiveProductionBonusSpecialPowerModuleData, m_buildTimeBonus) },
		{ "BuildTimeBonusAllies", INI::parseReal, nullptr, offsetof(RA3GiveProductionBonusSpecialPowerModuleData, m_buildTimeBonusAllies) },
		{ "HarvesterBonus",       INI::parseReal, nullptr, offsetof(RA3GiveProductionBonusSpecialPowerModuleData, m_harvesterBonus) },
		{ "HarvesterBonusAllies", INI::parseReal, nullptr, offsetof(RA3GiveProductionBonusSpecialPowerModuleData, m_harvesterBonusAllies) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3GiveProductionBonusSpecialPower::RA3GiveProductionBonusSpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialPowerModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3GiveProductionBonusSpecialPower::~RA3GiveProductionBonusSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
void RA3GiveProductionBonusSpecialPower::onTriggerSpecialPower( const Coord3D * /*location*/ )
{
	m_activated = TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3GiveProductionBonusSpecialPower::crc( Xfer *xfer )
{
	RA3SpecialPowerModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3GiveProductionBonusSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
	xfer->xferBool( &m_activated );
}

//-------------------------------------------------------------------------------------------------
void RA3GiveProductionBonusSpecialPower::loadPostProcess()
{
	RA3SpecialPowerModule::loadPostProcess();
}
