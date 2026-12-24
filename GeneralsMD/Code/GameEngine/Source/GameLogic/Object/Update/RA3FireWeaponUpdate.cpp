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

// RA3FireWeaponUpdate.cpp -- see RA3FireWeaponUpdate.h.

#include "PreRTS.h"

#include "GameLogic/Module/RA3FireWeaponUpdate.h"

#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

//-------------------------------------------------------------------------------------------------
static void parseDisabled(INI *ini, void *, void *store, const void *)
{
	DisabledMaskType &mask = *static_cast<DisabledMaskType *>(store);
	for (const char *token = INI::getNextTokenOrNull(); token; token = INI::getNextTokenOrNull())
	{
		if (stricmp(token, "USER_PARALYZED") == 0)
			token = "PARALYZED";
		AsciiString name("DISABLED_");
		name.concat(token);
		Int bit = DisabledMaskType::getSingleBitFromName(name.str());
		if (bit < 0)
			bit = DisabledMaskType::getSingleBitFromName(token);
		if (bit >= 0)
			mask.set(bit);
		else
			fprintf(stderr, "[ra3ini] RA3FireWeaponUpdate: disabled type %s not known, left out\n", token);
	}
}

//-------------------------------------------------------------------------------------------------
/** Nugget = <Weapon> <InitialDelayMs> <InitialDelayR4Ms_or_-1> <IntervalMs> <OneShotYesNo> */
static void parseNugget(INI *ini, void *, void *store, const void *)
{
	std::vector<RA3FireWeaponUpdateModuleData::Nugget> &list =
		*static_cast<std::vector<RA3FireWeaponUpdateModuleData::Nugget> *>(store);
	RA3FireWeaponUpdateModuleData::Nugget n;
	n.weaponName = ini->getNextToken();
	const Int delayMs = INI::scanInt(ini->getNextToken());
	n.initialDelay = delayMs > 0 ? (UnsignedInt)ceilf(ConvertDurationFromMsecsToFrames((Real)delayMs)) : 0u;
	const Int delayR4Ms = INI::scanInt(ini->getNextToken());
	n.initialDelayR4 = delayR4Ms >= 0 ? (delayR4Ms > 0 ? (UnsignedInt)ceilf(ConvertDurationFromMsecsToFrames((Real)delayR4Ms)) : 0u) : ~0u;
	const Int intervalMs = INI::scanInt(ini->getNextToken());
	n.interval = intervalMs > 0 ? (UnsignedInt)ceilf(ConvertDurationFromMsecsToFrames((Real)intervalMs)) : 1u;
	n.oneShot = INI::scanBool(ini->getNextToken());
	list.push_back(n);
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Nugget",       parseNugget,                   nullptr, offsetof( RA3FireWeaponUpdateModuleData, m_nuggets ) },
		{ "Weapon",       INI::parseAsciiString,         nullptr, offsetof( RA3FireWeaponUpdateModuleData, m_weaponName ) },
		{ "InitialDelay", INI::parseDurationUnsignedInt, nullptr, offsetof( RA3FireWeaponUpdateModuleData, m_initialDelay ) },
		{ "InitialDelayR4", INI::parseDurationUnsignedInt, nullptr, offsetof( RA3FireWeaponUpdateModuleData, m_initialDelayR4 ) },
		{ "Interval",     INI::parseDurationUnsignedInt, nullptr, offsetof( RA3FireWeaponUpdateModuleData, m_interval ) },
		{ "OneShot",      INI::parseBool,                nullptr, offsetof( RA3FireWeaponUpdateModuleData, m_oneShot ) },
		{ "RequiredStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof( RA3FireWeaponUpdateModuleData, m_requiredStatus ) },
		{ "ForbiddenStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof( RA3FireWeaponUpdateModuleData, m_forbiddenStatus ) },
		{ "ActiveWhenDisabled", parseDisabled, nullptr, offsetof( RA3FireWeaponUpdateModuleData, m_activeWhenDisabled ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
static UnsignedInt ra3TruncTime(UnsignedInt before, UnsignedInt r4)
{
	if (r4 == ~0u || !RA3Pathfinder::ra3Rules4Game())
		return before;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TIME_TRUNC_OLD");
	return (old != nullptr && old[0] == '1') ? before : r4;
}

//-------------------------------------------------------------------------------------------------
RA3FireWeaponUpdate::RA3FireWeaponUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	const RA3FireWeaponUpdateModuleData *d = getRA3FireWeaponUpdateModuleData();
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	const size_t count = !d->m_nuggets.empty() ? d->m_nuggets.size() : (d->m_weaponName.isNotEmpty() ? 1u : 0u);
	m_nextFireFrames.resize(count, 0);
	m_fired.resize(count, FALSE);
	if (count == 0)
	{
		setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
		return;
	}
	UnsignedInt minDelay = ~0u;
	if (!d->m_nuggets.empty())
	{
		for (size_t i = 0; i < count; ++i)
		{
			const UnsignedInt delay = ra3TruncTime(d->m_nuggets[i].initialDelay, d->m_nuggets[i].initialDelayR4);
			m_nextFireFrames[i] = now + delay;
			if (delay < minDelay)
				minDelay = delay;
		}
	}
	else
	{
		const UnsignedInt delay = ra3TruncTime(d->m_initialDelay, d->m_initialDelayR4);
		m_nextFireFrames[0] = now + delay;
		minDelay = delay;
	}
	setWakeFrame(getObject(), minDelay > 0 ? UPDATE_SLEEP(minDelay) : UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3FireWeaponUpdate::~RA3FireWeaponUpdate()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3FireWeaponUpdate::update()
{
	const RA3FireWeaponUpdateModuleData *d = getRA3FireWeaponUpdateModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead() || m_nextFireFrames.empty())
		return UPDATE_SLEEP_FOREVER;
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(obj, st.str()))
			return UPDATE_SLEEP_NONE;
	for (const AsciiString &st : d->m_forbiddenStatus)
		if (RA3WeaponStatuses::isOn(obj, st.str()))
			return UPDATE_SLEEP_NONE;

	Object *parent = nullptr;
	if (Sage::currentGame() == Sage::Game::Uprising &&
	    !(GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD") && GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")[0] == '1') &&
	    !(GGC_LOGIC_ENV("GGC_RAU_STREAM_SLAVE_OLD") && GGC_LOGIC_ENV("GGC_RAU_STREAM_SLAVE_OLD")[0] == '1'))
	{
		if (const RA3AttachUpdate *att = RA3AttachUpdate::of(obj))
		{
			Object *p = att->getParentID() != INVALID_ID ? TheGameLogic->findObjectByID(att->getParentID()) : nullptr;
			if (p != nullptr && !p->isEffectivelyDead())
				parent = p;
		}
	}

	const UnsignedInt now = TheGameLogic->getFrame();
	UnsignedInt nextSleep = ~0u;
	const size_t count = m_nextFireFrames.size();
	for (size_t i = 0; i < count; ++i)
	{
		if (m_fired[i])
			continue;
		const AsciiString &wName = !d->m_nuggets.empty() ? d->m_nuggets[i].weaponName : d->m_weaponName;
		const Bool oneShot = !d->m_nuggets.empty() ? d->m_nuggets[i].oneShot : d->m_oneShot;
		const UnsignedInt interval = !d->m_nuggets.empty() ? d->m_nuggets[i].interval : d->m_interval;
		if (now >= m_nextFireFrames[i])
		{
			if (const WeaponTemplate *wt = TheWeaponStore ? TheWeaponStore->findWeaponTemplate(wName) : nullptr)
			{
				if (parent != nullptr)
					TheWeaponStore->createAndFireTempWeapon(wt, obj, parent);
				else
					TheWeaponStore->createAndFireTempWeapon(wt, obj, obj->getPosition());
			}
			if (oneShot)
			{
				m_fired[i] = TRUE;
				continue;
			}
			const UnsignedInt step = interval > 0 ? interval : 1u;
			m_nextFireFrames[i] = now + step;
		}
		const UnsignedInt rem = m_nextFireFrames[i] > now ? (m_nextFireFrames[i] - now) : 1u;
		if (rem < nextSleep)
			nextSleep = rem;
	}
	if (nextSleep == ~0u)
		return UPDATE_SLEEP_FOREVER;
	return UPDATE_SLEEP(nextSleep);
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	if (version >= 2)
	{
		UnsignedShort n = (UnsignedShort)m_nextFireFrames.size();
		xfer->xferUnsignedShort(&n);
		if (xfer->getXferMode() == XFER_LOAD)
		{
			m_nextFireFrames.resize(n, 0);
			m_fired.resize(n, FALSE);
		}
		for (UnsignedShort i = 0; i < n; ++i)
		{
			xfer->xferUnsignedInt(&m_nextFireFrames[i]);
			Bool fired = m_fired[i];
			xfer->xferBool(&fired);
			m_fired[i] = fired;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
