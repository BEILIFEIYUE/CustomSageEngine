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


// RA3KillListener.cpp -- what an object gets for what its weapon killed (RA3KillListener.h, R5.10)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/NameKeyGenerator.h"
#include "Common/Upgrade.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3KillListener.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/WeaponEffect.h"

//-------------------------------------------------------------------------------------------------
/** "Upgrade = <upgrade> <filter>" */
//-------------------------------------------------------------------------------------------------
static void parseEntry(INI *ini, void *, void *store, const void *)
{
	RA3KillListenerModuleData::Entry e;
	e.upgrade = ini->getNextToken();
	e.filter = WeaponEffect::parseFilter(ini);
	static_cast<std::vector<RA3KillListenerModuleData::Entry> *>(store)->push_back(e);
}

//-------------------------------------------------------------------------------------------------
void RA3KillListenerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Upgrade", parseEntry, nullptr, offsetof(RA3KillListenerModuleData, m_entries) },
		{ "RequiredStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3KillListenerModuleData, m_requiredStatus) },
		{ "ForbiddenStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3KillListenerModuleData, m_forbiddenStatus) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3KillListener::RA3KillListener( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3KillListener::~RA3KillListener()
{
}

//-------------------------------------------------------------------------------------------------
void RA3KillListener::heardOfKill(Object *shooter, const Object *victim)
{
	if (!shooter || !victim)
		return;
	static const NameKeyType key = NAMEKEY("RA3KillListener");
	for (BehaviorModule **m = shooter->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			static_cast<RA3KillListener *>(*m)->onKill(victim);
}

//-------------------------------------------------------------------------------------------------
/** The upgrade of the first entry that takes the victim; the others' go */
//-------------------------------------------------------------------------------------------------
void RA3KillListener::onKill(const Object *victim)
{
	const RA3KillListenerModuleData *d = getRA3KillListenerModuleData();
	Object *obj = getObject();
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(obj, st.str()))
			return;
	for (const AsciiString &st : d->m_forbiddenStatus)
		if (RA3WeaponStatuses::isOn(obj, st.str()))
			return;
	const RA3KillListenerModuleData::Entry *chosen = nullptr;
	for (const RA3KillListenerModuleData::Entry &e : d->m_entries)
		if (e.filter && e.filter->matches(victim, obj))
		{
			chosen = &e;
			break;
		}
	if (!chosen)
		return;
	const UpgradeTemplate *give = TheUpgradeCenter->findUpgrade(chosen->upgrade);
	if (!give || obj->hasUpgrade(give))
		return;
	for (const RA3KillListenerModuleData::Entry &e : d->m_entries)
		if (e.upgrade != chosen->upgrade)
			if (const UpgradeTemplate *other = TheUpgradeCenter->findUpgrade(e.upgrade))
				if (obj->hasUpgrade(other))
					obj->removeUpgrade(other);
	obj->giveUpgrade(give);
}

//-------------------------------------------------------------------------------------------------
void RA3KillListener::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3KillListener::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3KillListener::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
