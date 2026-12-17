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

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/Module/RA3FireWeaponUpdate.h"

#include "Common/LogicSwitch.h"	// (S-A3) GGC_RA3_TIME_TRUNC_OLD
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include "GameLogic/AIPathfind.h"	// (S-A3) Pathfinder::ra3Rules4Game
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"

//-------------------------------------------------------------------------------------------------
/** (R5.13) disabled types by Red Alert 3's names (HELD) or the engine's (DISABLED_HELD) */
static void parseDisabled(INI *ini, void *, void *store, const void *)
{
	DisabledMaskType &mask = *static_cast<DisabledMaskType *>(store);
	for (const char *token = INI::getNextTokenOrNull(); token; token = INI::getNextTokenOrNull())
	{
		// (11-02 audit) Red Alert 3's USER_PARALYZED is the engine's PARALYZED (as the importer's AutoHeal has it); a name
		// the engine has not (TEMPORARILY_BUSY, INFILTRATED) is said, not left out silently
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
void RA3FireWeaponUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Weapon",       INI::parseAsciiString,         nullptr, offsetof( RA3FireWeaponUpdateModuleData, m_weaponName ) },
		{ "InitialDelay", INI::parseDurationUnsignedInt, nullptr, offsetof( RA3FireWeaponUpdateModuleData, m_initialDelay ) },
		{ "InitialDelayR4", INI::parseDurationUnsignedInt, nullptr, offsetof( RA3FireWeaponUpdateModuleData, m_initialDelayR4 ) },	// (S-A3)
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
/// (S-A3; Red Alert 3, rules 4) FireDelay as the original's frames, truncated (InitialDelayR4, the import's; IDA R34-06,
/// E2: 7AA700 fires when now - its start >= trunc(G x 15 x FireDelay); G, the game speed factor, STAND-IN 1), unless
/// GGC_RA3_TIME_TRUNC_OLD=1; not given (~0u): InitialDelay as before
static UnsignedInt ra3TruncTime(UnsignedInt before, UnsignedInt r4)
{
	if (r4 == ~0u || !Pathfinder::ra3Rules4Game())
		return before;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TIME_TRUNC_OLD");
	return (old != nullptr && old[0] == '1') ? before : r4;
}

//-------------------------------------------------------------------------------------------------
RA3FireWeaponUpdate::RA3FireWeaponUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	const RA3FireWeaponUpdateModuleData *d = getRA3FireWeaponUpdateModuleData();
	const UnsignedInt delay = ra3TruncTime(d->m_initialDelay, d->m_initialDelayR4);	// (S-A3)
	setWakeFrame(getObject(), delay > 0 ? UPDATE_SLEEP(delay) : UPDATE_SLEEP_NONE);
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
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	// (R5.13) only while it has the statuses it needs (looked at every frame till then)
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(obj, st.str()))
			return UPDATE_SLEEP_NONE;
	for (const AsciiString &st : d->m_forbiddenStatus)
		if (RA3WeaponStatuses::isOn(obj, st.str()))
			return UPDATE_SLEEP_NONE;
	if (const WeaponTemplate *wt = TheWeaponStore ? TheWeaponStore->findWeaponTemplate(d->m_weaponName) : nullptr)
	{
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
		if (parent != nullptr)
			TheWeaponStore->createAndFireTempWeapon(wt, obj, parent);
		else
			TheWeaponStore->createAndFireTempWeapon(wt, obj, obj->getPosition());
	}
	if (d->m_oneShot)
		return UPDATE_SLEEP_FOREVER;
	return UPDATE_SLEEP(d->m_interval > 0 ? d->m_interval : 1);
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3FireWeaponUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
