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
#include "Common/LogicSwitch.h"

#include "GameLogic/Module/RA3ChargeWeaponUpdate.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include <algorithm>

static Bool ra3ChargeOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_CHARGE_WEAPON_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

static RA3ChargeWeaponUpdate *findChargeModule(const Object *obj)
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3ChargeWeaponUpdate");
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			return static_cast<RA3ChargeWeaponUpdate *>(*m);
	return nullptr;
}

void RA3ChargeWeaponUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "RA3ChargeFrames", INI::parseInt, nullptr, offsetof(RA3ChargeWeaponUpdateModuleData, m_chargeFrames) },
		{ "RA3OverChargeFrames", INI::parseInt, nullptr, offsetof(RA3ChargeWeaponUpdateModuleData, m_overChargeFrames) },
		{ "RA3OverChargePercent", INI::parseReal, nullptr, offsetof(RA3ChargeWeaponUpdateModuleData, m_overChargePercent) },
		{ "RA3ChargeRequired", INI::parseAsciiStringVector, nullptr, offsetof(RA3ChargeWeaponUpdateModuleData, m_requiredStatus) },
		{ "RA3ChargeForbidden", INI::parseAsciiStringVector, nullptr, offsetof(RA3ChargeWeaponUpdateModuleData, m_forbiddenStatus) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3ChargeWeaponUpdate::RA3ChargeWeaponUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

RA3ChargeWeaponUpdate::~RA3ChargeWeaponUpdate() {}

void RA3ChargeWeaponUpdate::onObjectCreated()
{
	if (hasCharge(getObject()))
		chargeReset(getObject());
}

Bool RA3ChargeWeaponUpdate::hasCharge(const Object *obj)
{
	const RA3ChargeWeaponUpdate *mod = findChargeModule(obj);
	if (!mod || !ra3ChargeOn())
		return FALSE;
	const RA3ChargeWeaponUpdateModuleData *d = mod->getRA3ChargeWeaponUpdateModuleData();
	return d->m_chargeFrames > 0 || d->m_overChargeFrames > 0;
}

Real RA3ChargeWeaponUpdate::chargeOf(const Object *obj)
{
	const RA3ChargeWeaponUpdate *mod = findChargeModule(obj);
	return mod ? mod->m_charge : 0.0f;
}

void RA3ChargeWeaponUpdate::chargeReset(Object *obj)
{
	RA3ChargeWeaponUpdate *mod = findChargeModule(obj);
	if (!mod)
		return;
	RA3WeaponStatuses::set(obj, "CHARGING_WEAPON", FALSE);
	RA3WeaponStatuses::set(obj, "OVERCHARGING_WEAPON", FALSE);
	const UnsignedInt now = TheGameLogic->getFrame();
	mod->m_charge = 0.0f;
	mod->m_chargeStart = now;
	mod->m_chargeDue = now + 1;
	TheGameLogic->friend_awakenUpdateModule(obj, mod, now + 1);
}

UnsignedInt RA3ChargeWeaponUpdate::chargeStep()
{
	Object *obj = getObject();
	const RA3ChargeWeaponUpdateModuleData *d = getRA3ChargeWeaponUpdateModuleData();
	if (!hasCharge(obj))
		return 0;
	const UnsignedInt now = TheGameLogic->getFrame();
	for (const AsciiString &s : d->m_forbiddenStatus)
		if (RA3WeaponStatuses::isOn(obj, s.str()))
			return now + 15;
	for (const AsciiString &s : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(obj, s.str()))
			return now + 15;
	const Real ocp = d->m_overChargePercent;
	const Bool charging = RA3WeaponStatuses::isOn(obj, "CHARGING_WEAPON");
	if (charging)
		m_charge = std::min(1.0f, std::max(0.0f, (Real)(now - m_chargeStart) / (Real)std::max(d->m_chargeFrames, 1)));
	else if (RA3WeaponStatuses::isOn(obj, "OVERCHARGING_WEAPON"))
		m_charge = std::min(1.0f, std::max(0.0f, (Real)(now - m_chargeStart) / (Real)std::max(d->m_overChargeFrames, 1))) * ocp + 1.0f;
	else
	{
		m_chargeStart = now;
		RA3WeaponStatuses::set(obj, "CHARGING_WEAPON", TRUE);
	}
	if (m_charge >= 1.0f && charging)
	{
		m_chargeStart = now;
		RA3WeaponStatuses::set(obj, "CHARGING_WEAPON", FALSE);
		RA3WeaponStatuses::set(obj, "OVERCHARGING_WEAPON", TRUE);
		return now + 1;
	}
	if (m_charge >= ocp + 1.0f)
		return 0;
	return now + 1;
}

UpdateSleepTime RA3ChargeWeaponUpdate::update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_chargeDue != 0 && m_chargeDue <= now)
		m_chargeDue = chargeStep();
	if (m_chargeDue == 0)
		return UPDATE_SLEEP_FOREVER;
	return m_chargeDue > now ? UPDATE_SLEEP(m_chargeDue - now) : UPDATE_SLEEP_NONE;
}

void RA3ChargeWeaponUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

void RA3ChargeWeaponUpdate::xfer( Xfer *xfer )
{
	XferVersion v = 1;
	xfer->xferVersion( &v, 1 );
	UpdateModule::xfer( xfer );
	xfer->xferReal( &m_charge );
	xfer->xferUnsignedInt( &m_chargeStart );
	xfer->xferUnsignedInt( &m_chargeDue );
}

void RA3ChargeWeaponUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
