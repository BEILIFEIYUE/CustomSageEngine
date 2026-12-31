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

#include "GameLogic/Module/RA3InvalidTargetsDeathUpdate.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"

static RA3InvalidTargetsDeathUpdate *findInvalidTargetsModule(const Object *obj)
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3InvalidTargetsDeathUpdate");
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			return static_cast<RA3InvalidTargetsDeathUpdate *>(*m);
	return nullptr;
}

void RA3InvalidTargetsDeathUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "RA3InvalidStatus", INI::parseAsciiStringVector, nullptr, offsetof(RA3InvalidTargetsDeathUpdateModuleData, m_invalidStatus) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3InvalidTargetsDeathUpdate::RA3InvalidTargetsDeathUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

RA3InvalidTargetsDeathUpdate::~RA3InvalidTargetsDeathUpdate() {}

Bool RA3InvalidTargetsDeathUpdate::ra3BeaconDeathOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_PP_BEACONDEATH_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

void RA3InvalidTargetsDeathUpdate::ra3BeaconTake(Object *beacon, const std::vector<ObjectID> &targets)
{
	RA3InvalidTargetsDeathUpdate *mod = findInvalidTargetsModule(beacon);
	if (mod == nullptr || !ra3BeaconDeathOn())
		return;
	mod->m_beaconTargets = targets;
	const UnsignedInt now = TheGameLogic->getFrame();
	mod->m_beaconDue = now + 1;
	TheGameLogic->friend_awakenUpdateModule(beacon, mod, now + 1);
}

UnsignedInt RA3InvalidTargetsDeathUpdate::beaconStep()
{
	Object *beacon = getObject();
	const RA3InvalidTargetsDeathUpdateModuleData *d = getRA3InvalidTargetsDeathUpdateModuleData();
	if (!ra3BeaconDeathOn())
		return 0;
	for (ObjectID id : m_beaconTargets)
	{
		const Object *o = id != INVALID_ID ? TheGameLogic->findObjectByID(id) : nullptr;
		if (o == nullptr || o->isEffectivelyDead())
			continue;
		Bool invalid = FALSE;
		for (const AsciiString &s : d->m_invalidStatus)
			invalid = invalid || RA3WeaponStatuses::isOn(o, s.str());
		if (!invalid)
			return TheGameLogic->getFrame() + 15;
	}
	if (!beacon->isEffectivelyDead())
		beacon->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
	return 0;
}

UpdateSleepTime RA3InvalidTargetsDeathUpdate::update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_beaconDue != 0 && m_beaconDue <= now)
		m_beaconDue = beaconStep();
	if (m_beaconDue == 0)
		return UPDATE_SLEEP_FOREVER;
	return m_beaconDue > now ? UPDATE_SLEEP(m_beaconDue - now) : UPDATE_SLEEP_NONE;
}

void RA3InvalidTargetsDeathUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

void RA3InvalidTargetsDeathUpdate::xfer( Xfer *xfer )
{
	XferVersion v = 1;
	xfer->xferVersion( &v, 1 );
	UpdateModule::xfer( xfer );
	UnsignedShort count = (UnsignedShort)m_beaconTargets.size();
	xfer->xferUnsignedShort( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		m_beaconTargets.assign(count, INVALID_ID);
	for (ObjectID &id : m_beaconTargets)
		xfer->xferObjectID( &id );
	xfer->xferUnsignedInt( &m_beaconDue );
}

void RA3InvalidTargetsDeathUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
