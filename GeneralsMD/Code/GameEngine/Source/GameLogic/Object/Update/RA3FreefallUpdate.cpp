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
// RA3FreefallUpdate.cpp -- 1:1 module for FreefallUpdate.xsd
// (retail FreefallUpdate ctor 0x006F1C20, hash 0xFC222F04).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/ModelState.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3FreefallUpdate.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3FreefallUpdateModuleData::parseConditions(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	std::vector<Int> *conds = static_cast<std::vector<Int> *>(store);
	conds->clear();
	for (const char *tok = ini->getNextTokenOrNull(); tok != nullptr; tok = ini->getNextTokenOrNull())
	{
		const Int bit = ModelConditionFlags::getSingleBitFromName(tok);
		if (bit >= 0)
			conds->push_back(bit);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3FreefallUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "InitialVelocity",      INI::parseReal,                            nullptr, offsetof(RA3FreefallUpdateModuleData, m_initialVelocity) },
		{ "Acceleration",         INI::parseReal,                            nullptr, offsetof(RA3FreefallUpdateModuleData, m_acceleration) },
		{ "TerminalVelocity",     INI::parseReal,                            nullptr, offsetof(RA3FreefallUpdateModuleData, m_terminalVelocity) },
		{ "ModelConditionsToSet", RA3FreefallUpdateModuleData::parseConditions, nullptr, offsetof(RA3FreefallUpdateModuleData, m_conditions) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3FreefallUpdate::RA3FreefallUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	setWakeFrame( getObject(), UPDATE_SLEEP_FOREVER );
}

//-------------------------------------------------------------------------------------------------
RA3FreefallUpdate::~RA3FreefallUpdate()
{
}

//-------------------------------------------------------------------------------------------------
RA3FreefallUpdate *RA3FreefallUpdate::of( const Object *obj )
{
	static const NameKeyType key = NAMEKEY("RA3FreefallUpdate");
	return obj ? static_cast<RA3FreefallUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3FreefallUpdateModuleData *RA3FreefallUpdate::dataOf( const ThingTemplate *t )
{
	if (!t)
		return nullptr;
	const ModuleInfo &mi = t->getBehaviorModuleInfo();
	for (Int i = 0; i < mi.getCount(); ++i)
		if (mi.getNthName(i).compareNoCase("RA3FreefallUpdate") == 0)
			return static_cast<const RA3FreefallUpdateModuleData *>(mi.getNthData(i));
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3FreefallUpdate::update()
{
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3FreefallUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3FreefallUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3FreefallUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
