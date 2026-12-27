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

// RA3ActivateModuleSpecialPower.cpp -- 1:1 module for ActivateModuleSpecialPower.xsd

#include "PreRTS.h"
#include "Common/LogicSwitch.h"

#include "Common/INI.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3ActivateModuleSpecialPower.h"
#include "GameLogic/Module/RA3AutoHealBehavior.h"
#include "GameLogic/Module/RA3TimedOpacityUpdate.h"
#include "GameLogic/Object.h"

namespace
{
void parseActivateModuleEntry( INI *ini, void *, void *store, const void * )
{
	RA3ActivateModuleSpecialPowerModuleData::ActivateModuleEntry entry;
	const char *idTok = ini->getNextTokenOrNull();
	if (idTok != nullptr)
	{
		entry.moduleId = idTok;
		const char *deactTok = ini->getNextTokenOrNull();
		if (deactTok != nullptr)
			entry.deactivate = (stricmp(deactTok, "Yes") == 0 || stricmp(deactTok, "true") == 0 || strcmp(deactTok, "1") == 0) ? TRUE : FALSE;
		static_cast<std::vector<RA3ActivateModuleSpecialPowerModuleData::ActivateModuleEntry> *>(store)->push_back(entry);
	}
}
}

//-------------------------------------------------------------------------------------------------
void RA3ActivateModuleSpecialPowerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SpecialPowerModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "ActivateModule", parseActivateModuleEntry, nullptr, offsetof( RA3ActivateModuleSpecialPowerModuleData, m_modules ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3ActivateModuleSpecialPower::RA3ActivateModuleSpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialPowerModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3ActivateModuleSpecialPower::~RA3ActivateModuleSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
/** (7C6670, 7098A0, E1) each module its data names, by id: its next update is the next frame, or never with Deactivate. The
	* data names three: a TimedOpacityUpdate, an AutoHealBehavior, a ShieldSphereUpdate (the importer gives that one the power itself) */
void RA3ActivateModuleSpecialPower::onTriggerSpecialPower( const Coord3D * )
{
	Object *obj = getObject();
	for (const RA3ActivateModuleSpecialPowerModuleData::ActivateModuleEntry &named : getRA3ActivateModuleSpecialPowerModuleData()->m_modules)
	{
		RA3TimedOpacityUpdate::triggerByModuleId( obj, named.moduleId, named.deactivate );
		RA3AutoHealBehavior::activate( obj, named.moduleId, named.deactivate );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ActivateModuleSpecialPower::crc( Xfer *xfer )
{
	RA3SpecialPowerModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3ActivateModuleSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3ActivateModuleSpecialPower::loadPostProcess()
{
	RA3SpecialPowerModule::loadPostProcess();
}
