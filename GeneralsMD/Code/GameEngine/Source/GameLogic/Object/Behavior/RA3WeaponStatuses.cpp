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

// RA3WeaponStatuses.cpp -- the statuses an object's weapons depend on (RA3WeaponStatuses.h, R5.9)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/SageEnums.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/WeaponSet.h"

//-------------------------------------------------------------------------------------------------
void RA3WeaponStatusesModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Statuses", INI::parseAsciiStringVector, nullptr, offsetof(RA3WeaponStatusesModuleData, m_statuses) },
		{ "Initial", INI::parseAsciiStringVector, nullptr, offsetof(RA3WeaponStatusesModuleData, m_initial) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3WeaponStatuses::RA3WeaponStatuses( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	for (Int i = 0; i < STATUS_WORDS; ++i)
		m_on[i] = 0;
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3WeaponStatuses::~RA3WeaponStatuses()
{
	if (getObject() && getObject()->getRA3WeaponStatuses() == this)
		getObject()->setRA3WeaponStatuses(nullptr);
}

//-------------------------------------------------------------------------------------------------
Int RA3WeaponStatuses::slotOf(const char *status) const
{
	const std::vector<AsciiString> &list = getRA3WeaponStatusesModuleData()->m_statuses;
	const Int slots = WEAPONSET_RA3_STATUS_8 - WEAPONSET_RA3_STATUS_1 + 1;
	for (Int i = 0; i < (Int)list.size() && i < slots; ++i)
		if (list[i].compareNoCase(status) == 0)
			return i;
	return -1;
}

//-------------------------------------------------------------------------------------------------
Int RA3WeaponStatuses::statusIndex(const char *status)
{
	if (!status)
		return -1;
	for (const Sage::EnumName *e = Sage::ObjectStatusNames; e->name; ++e)
		if (stricmp(e->name, status) == 0)
			return e->value;
	return -1;
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponStatuses::set(Object *obj, const char *status, Bool on)
{
	RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr;
	if (!ws)
		return FALSE;
	const Int index = statusIndex(status);
	if (index >= 0 && index < STATUS_WORDS * 32)
	{
		if (on)
			ws->m_on[index >> 5] |= 1u << (index & 31);
		else
			ws->m_on[index >> 5] &= ~(1u << (index & 31));
	}
	const Int slot = ws->slotOf(status);
	if (slot >= 0)
		obj->setRA3WeaponSetFlag((WeaponSetType)(WEAPONSET_RA3_STATUS_1 + slot), on);
	return index >= 0 || slot >= 0;
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponStatuses::isOn(const Object *obj, const char *status)
{
	const RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr;
	if (!ws)
		return FALSE;
	const Int index = statusIndex(status);
	if (index >= 0 && index < STATUS_WORDS * 32)
		return (ws->m_on[index >> 5] >> (index & 31) & 1) != 0;
	const Int slot = ws->slotOf(status);
	return slot >= 0 && obj->testWeaponSetFlag((WeaponSetType)(WEAPONSET_RA3_STATUS_1 + slot));
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponStatuses::onObjectCreated()
{
	getObject()->setRA3WeaponStatuses(this);
	for (const AsciiString &s : getRA3WeaponStatusesModuleData()->m_initial)
		set(getObject(), s.str(), TRUE);
	// (R11.1) its locomotor's statuses (a water locomotor's WATER_LOCOMOTOR_ACTIVE), if its AI chose one before this
	if (AIUpdateInterface *ai = getObject()->getAI())
		ai->applyRA3LocomotorState();
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponStatuses::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version (the flags are saved with the object)
	* 2: every status on (R5.9 (4)) */
//-------------------------------------------------------------------------------------------------
void RA3WeaponStatuses::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	if (version >= 2)
		for (Int i = 0; i < STATUS_WORDS; ++i)
			xfer->xferUnsignedInt( &m_on[i] );
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponStatuses::loadPostProcess()
{
	UpdateModule::loadPostProcess();
	getObject()->setRA3WeaponStatuses(this);
}
