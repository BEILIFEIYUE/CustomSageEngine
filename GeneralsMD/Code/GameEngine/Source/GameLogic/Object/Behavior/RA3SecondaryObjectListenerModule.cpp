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

// RA3SecondaryObjectListenerModule.cpp -- see RA3SecondaryObjectListenerModule.h.

#include "PreRTS.h"

#include "GameLogic/Module/RA3SecondaryObjectListenerModule.h"

#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/WeaponEffect.h"
#include "Common/LogicSwitch.h"
#include <algorithm>
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

//-------------------------------------------------------------------------------------------------
static void parseEntry(INI *ini, void *, void *store, const void *)
{
	RA3SecondaryObjectListenerModuleData::Entry e;
	e.upgrade = ini->getNextToken();
	e.filter = WeaponEffect::parseFilter(ini);
	static_cast<std::vector<RA3SecondaryObjectListenerModuleData::Entry> *>(store)->push_back(e);
}

//-------------------------------------------------------------------------------------------------
void RA3SecondaryObjectListenerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Upgrade", parseEntry, nullptr, offsetof(RA3SecondaryObjectListenerModuleData, m_entries) },
		{ "RequiredStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SecondaryObjectListenerModuleData, m_requiredStatus) },
		{ "ForbiddenStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SecondaryObjectListenerModuleData, m_forbiddenStatus) },
		{ "Flags", INI::parseUnsignedInt, nullptr, offsetof(RA3SecondaryObjectListenerModuleData, m_flags) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SecondaryObjectListenerModule::RA3SecondaryObjectListenerModule( Thing *thing, const ModuleData *moduleData )
	: BehaviorModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3SecondaryObjectListenerModule::~RA3SecondaryObjectListenerModule()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3SecondaryObjectListenerModule::passesSelfValidation() const
{
	const RA3SecondaryObjectListenerModuleData *d = getRA3SecondaryObjectListenerModuleData();
	const Object *obj = getObject();
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(obj, st.str()))
			return FALSE;
	for (const AsciiString &st : d->m_forbiddenStatus)
		if (RA3WeaponStatuses::isOn(obj, st.str()))
			return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3SecondaryObjectListenerModule::notifyKill( Object *shooter, const Object *victim )
{
	if (!shooter || !victim)
		return;
	static const NameKeyType key = NAMEKEY("RA3SecondaryObjectListenerModule");
	for (BehaviorModule **m = shooter->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			static_cast<RA3SecondaryObjectListenerModule *>(*m)->onKill(victim);
}

//-------------------------------------------------------------------------------------------------
void RA3SecondaryObjectListenerModule::notifyPassengerChanged( Object *container, Object *rider, Bool entered, const ContainedItemsList &containList )
{
	if (!container || !rider)
		return;
	static const NameKeyType key = NAMEKEY("RA3SecondaryObjectListenerModule");
	for (BehaviorModule **m = container->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			static_cast<RA3SecondaryObjectListenerModule *>(*m)->onPassengerChanged(rider, entered, containList);
}

//-------------------------------------------------------------------------------------------------
Bool RA3SecondaryObjectListenerModule::knows( const Object *victim ) const
{
	for (const RA3SecondaryObjectListenerModuleData::Entry &e : getRA3SecondaryObjectListenerModuleData()->m_entries)
		if (e.filter && e.filter->matches(victim, getObject()))
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3SecondaryObjectListenerModule::onKill( const Object *victim )
{
	if (!passesSelfValidation())
		return;
	const RA3SecondaryObjectListenerModuleData *d = getRA3SecondaryObjectListenerModuleData();
	Object *obj = getObject();
	const RA3SecondaryObjectListenerModuleData::Entry *chosen = nullptr;
	for (const RA3SecondaryObjectListenerModuleData::Entry &e : d->m_entries)
		if (e.filter && e.filter->matches(victim, obj))
		{
			chosen = &e;
			break;
		}
	if (!chosen)
		return;
	if (!TheRA3UpgradeCenter)
		return;
	const RA3UpgradeTemplate *give = TheRA3UpgradeCenter->findUpgrade(chosen->upgrade);
	if (!give || RA3ObjectExtension::hasUpgrade(obj, give))
		return;
	for (const RA3SecondaryObjectListenerModuleData::Entry &e : d->m_entries)
		if (e.upgrade != chosen->upgrade)
			if (const RA3UpgradeTemplate *other = TheRA3UpgradeCenter->findUpgrade(e.upgrade))
				if (RA3ObjectExtension::hasUpgrade(obj, other))
					RA3ObjectExtension::removeUpgrade(obj, other);
	RA3ObjectExtension::giveUpgrade(obj, give);
}

//-------------------------------------------------------------------------------------------------
/** (7B19C0, 792DE0, E1) in: with its SelfValidation met the upgrade of the first entry that takes the rider. Out, whatever its statuses: that
	* upgrade goes, but not while another one inside is one of that entry's. GGC_RA3_LISTENER_FIRST_OLD=1: every entry that takes him, without the
	* SelfValidation */
void RA3SecondaryObjectListenerModule::onPassengerChanged( Object *rider, Bool entered, const ContainedItemsList &containList )
{
	if (!RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_LISTENER_FIRST_OLD")))
	{
		onPassengerChangedOld(rider, entered, containList);
		return;
	}
	if (TheRA3UpgradeCenter == nullptr || (entered && !passesSelfValidation()))
		return;
	Object *us = getObject();
	const std::vector<RA3SecondaryObjectListenerModuleData::Entry> &entries = getRA3SecondaryObjectListenerModuleData()->m_entries;
	const auto his = std::find_if(entries.begin(), entries.end(),
		[&]( const RA3SecondaryObjectListenerModuleData::Entry &entry ) { return entry.filter != nullptr && entry.filter->matches(rider, us); });
	const RA3UpgradeTemplate *upgrade = his != entries.end() ? TheRA3UpgradeCenter->findUpgrade(his->upgrade) : nullptr;
	if (upgrade == nullptr)
		return;
	if (entered)
	{
		if (!RA3ObjectExtension::hasUpgrade(us, upgrade))
			RA3ObjectExtension::giveUpgrade(us, upgrade);
		return;
	}
	for (const Object *other : containList)
		if (other != rider && his->filter->matches(other, us))
			return;
	if (RA3ObjectExtension::hasUpgrade(us, upgrade))
		RA3ObjectExtension::removeUpgrade(us, upgrade);
}

//-------------------------------------------------------------------------------------------------
void RA3SecondaryObjectListenerModule::onPassengerChangedOld( Object *rider, Bool entered, const ContainedItemsList &containList )
{
	if (!TheRA3UpgradeCenter)
		return;
	const RA3SecondaryObjectListenerModuleData *d = getRA3SecondaryObjectListenerModuleData();
	Object *us = getObject();
	for (const RA3SecondaryObjectListenerModuleData::Entry &e : d->m_entries)
	{
		if (!e.filter || !e.filter->matches(rider, us))
			continue;
		const RA3UpgradeTemplate *u = TheRA3UpgradeCenter->findUpgrade(e.upgrade);
		if (!u)
			continue;
		if (entered)
		{
			if (!RA3ObjectExtension::hasUpgrade(us, u))
				RA3ObjectExtension::giveUpgrade(us, u);
			continue;
		}
		Bool still = FALSE;
		for (ContainedItemsList::const_iterator it = containList.begin(); it != containList.end(); ++it)
			if (*it != rider && e.filter->matches(*it, us))
				still = TRUE;
		if (!still && RA3ObjectExtension::hasUpgrade(us, u))
			RA3ObjectExtension::removeUpgrade(us, u);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SecondaryObjectListenerModule::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3SecondaryObjectListenerModule::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	BehaviorModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3SecondaryObjectListenerModule::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
