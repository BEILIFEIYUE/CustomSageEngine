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

#include "GameLogic/Module/RA3ConvergingLaserStateModule.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "Common/Xfer.h"

//-------------------------------------------------------------------------------------------------
void RA3ConvergingLaserStateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3LaserStateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "ConvergingAngle", INI::parseAngleReal, nullptr, offsetof(RA3ConvergingLaserStateModuleData, m_convergingAngle) },
		{ "AngleRotation", INI::parseAngleReal, nullptr, offsetof(RA3ConvergingLaserStateModuleData, m_angleRotation) },
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3ConvergingLaserStateModuleData, m_radius) },
		{ "SweepFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3ConvergingLaserStateModuleData, m_sweepFX) },
		{ "VeteranSweepFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3ConvergingLaserStateModuleData, m_veteranSweepFX) },
		{ "FXTimeout", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3ConvergingLaserStateModuleData, m_sweepFXTimeout) },
		{ "SweepWeapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3ConvergingLaserStateModuleData, m_sweepWeapon) },
		{ "ModelConditions", ModelConditionFlags::parseFromINI, nullptr, offsetof(RA3ConvergingLaserStateModuleData, m_modelConditions) },
		{ "Lifetime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3ConvergingLaserStateModuleData, m_lifetime) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3ConvergingLaserStateModule::RA3ConvergingLaserStateModule( Thing *thing, const ModuleData *moduleData )
	: RA3LaserStateModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3ConvergingLaserStateModule::~RA3ConvergingLaserStateModule()
{
}

//-------------------------------------------------------------------------------------------------
void RA3ConvergingLaserStateModule::crc( Xfer *xfer )
{
	RA3LaserStateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3ConvergingLaserStateModule::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3LaserStateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3ConvergingLaserStateModule::loadPostProcess()
{
	RA3LaserStateModule::loadPostProcess();
}
