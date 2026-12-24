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
// RA3PlayerUpgradeSpecialPower.cpp -- 1:1 module for PlayerUpgradeSpecialPower.xsd
// (retail PlayerUpgradeSpecialPower ctor 0x00736FD0, hash 0x005B408E).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3PlayerUpgradeSpecialPower.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3UpgradeTemplate.h"

//-------------------------------------------------------------------------------------------------
void RA3PlayerUpgradeSpecialPowerModuleData::parseUpgrades(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	std::vector<AsciiString> *list = static_cast<std::vector<AsciiString> *>(store);
	for (const char *tok = ini->getNextTokenOrNull(); tok != nullptr; tok = ini->getNextTokenOrNull())
		list->push_back(AsciiString(tok));
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerUpgradeSpecialPowerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SpecialPowerModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "UpgradeNames", RA3PlayerUpgradeSpecialPowerModuleData::parseUpgrades, nullptr, offsetof(RA3PlayerUpgradeSpecialPowerModuleData, m_upgradeNames) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3PlayerUpgradeSpecialPower::RA3PlayerUpgradeSpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialPowerModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3PlayerUpgradeSpecialPower::~RA3PlayerUpgradeSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerUpgradeSpecialPower::onTriggerSpecialPower( const Coord3D * /*location*/ )
{
	Player *p = getObject()->getControllingPlayer();
	if (p == nullptr || TheRA3UpgradeCenter == nullptr)
		return;
	const RA3PlayerUpgradeSpecialPowerModuleData *md = getRA3PlayerUpgradeSpecialPowerModuleData();
	for (const AsciiString &uName : md->m_upgradeNames)
	{
		const RA3UpgradeTemplate *ut = TheRA3UpgradeCenter->findUpgrade(uName);
		if (ut != nullptr && !RA3Player::of(p)->hasRA3UpgradeComplete(ut))
			RA3Player::of(p)->addRA3Upgrade(ut, RA3_UPGRADE_STATUS_COMPLETE);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerUpgradeSpecialPower::crc( Xfer *xfer )
{
	RA3SpecialPowerModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerUpgradeSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerUpgradeSpecialPower::loadPostProcess()
{
	RA3SpecialPowerModule::loadPostProcess();
}
