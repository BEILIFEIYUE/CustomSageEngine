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
// RA3SpecialPowerAssistResponseBehavior.cpp -- 1:1 module for
// SpecialPowerAssistResponseBehavior in AssistResponseBehavior.xsd
// (retail SpecialPowerAssistResponseBehavior ctor 0x006E0830, hash 0xC82CB0CC).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3SpecialPowerAssistResponseBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerAssistResponseBehaviorModuleData::parseAssistStatus(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	std::vector<AsciiString> *list = static_cast<std::vector<AsciiString> *>(store);
	for (const char *tok = ini->getNextTokenOrNull(); tok != nullptr; tok = ini->getNextTokenOrNull())
		list->push_back(AsciiString(tok));
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerAssistResponseBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate", RA3SpecialPowerStore::parseRA3SpecialPowerTemplateINI,               nullptr, offsetof(RA3SpecialPowerAssistResponseBehaviorModuleData, m_specialPowerTemplate) },
		{ "ObjectStatus",         RA3SpecialPowerAssistResponseBehaviorModuleData::parseAssistStatus, nullptr, offsetof(RA3SpecialPowerAssistResponseBehaviorModuleData, m_assistStatus) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SpecialPowerAssistResponseBehavior::RA3SpecialPowerAssistResponseBehavior( Thing *thing, const ModuleData *moduleData )
	: BehaviorModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3SpecialPowerAssistResponseBehavior::~RA3SpecialPowerAssistResponseBehavior()
{
}

//-------------------------------------------------------------------------------------------------
RA3SpecialPowerAssistResponseBehavior *RA3SpecialPowerAssistResponseBehavior::of( const Object *obj )
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3SpecialPowerAssistResponseBehavior");
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			return static_cast<RA3SpecialPowerAssistResponseBehavior *>(*m);
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerAssistResponseBehavior::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerAssistResponseBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	BehaviorModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerAssistResponseBehavior::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
