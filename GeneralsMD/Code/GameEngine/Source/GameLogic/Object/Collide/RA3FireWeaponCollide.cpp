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


// RA3FireWeaponCollide.cpp -- a weapon going off when the object runs into another (RA3FireWeaponCollide.h, R5.10)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"

#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3FireWeaponCollide.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"

#include <cstdio>
#include <cstdlib>

//-------------------------------------------------------------------------------------------------
static void parseWhere(INI *ini, void *, void *store, const void *)
{
	const char *t = ini->getNextToken();
	*static_cast<Int *>(store) = stricmp(t, "POSITION") == 0 ? RA3FireWeaponCollideModuleData::AT_POSITION :
	                             stricmp(t, "SELF") == 0 ? RA3FireWeaponCollideModuleData::AT_SELF : RA3FireWeaponCollideModuleData::AT_OBJECT;
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponCollideModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	CollideModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Weapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_weapon) },
		{ "Where", parseWhere, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_where) },
		{ "FireOnce", INI::parseBool, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_fireOnce) },
		{ "DestroySelf", INI::parseBool, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_destroySelf) },
		{ "NotProducer", INI::parseBool, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_notProducer) },
		{ "RequiredStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_requiredStatus) },
		{ "ForbiddenStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3FireWeaponCollideModuleData, m_forbiddenStatus) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3FireWeaponCollide::RA3FireWeaponCollide( Thing *thing, const ModuleData *moduleData ) : CollideModule( thing, moduleData ),
	m_fired(FALSE)
{
}

//-------------------------------------------------------------------------------------------------
RA3FireWeaponCollide::~RA3FireWeaponCollide()
{
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponCollide::onCollide( Object *other, const Coord3D *, const Coord3D * )
{
	const RA3FireWeaponCollideModuleData *d = getRA3FireWeaponCollideModuleData();
	Object *me = getObject();
	if (!other || !d->m_weapon || me->isEffectivelyDead() || other->isEffectivelyDead() || other->isKindOf(KINDOF_PROJECTILE))
		return;
	if (m_fired && d->m_fireOnce)
		return;
	Object *producer = TheGameLogic->findObjectByID(me->getProducerID());
	if (d->m_notProducer && other == producer)
		return;
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(me, st.str()))
			return;
	for (const AsciiString &st : d->m_forbiddenStatus)
		if (RA3WeaponStatuses::isOn(me, st.str()))
			return;
	m_fired = TRUE;
	// (GGC_RA3_EFFECTS=1: what it ran into, in the log)
	static const bool logEffects = getenv("GGC_RA3_EFFECTS") && getenv("GGC_RA3_EFFECTS")[0] == '1';
	if (logEffects)
		fprintf(stderr, "[ra3effects] frame %u %s %u ran into %s %u\n", TheGameLogic->getFrame(), me->getTemplate()->getName().str(),
			(unsigned)me->getID(), other->getTemplate()->getName().str(), (unsigned)other->getID());
	const Object *source = producer && !producer->isEffectivelyDead() ? producer : me;
	if (d->m_where == RA3FireWeaponCollideModuleData::AT_OBJECT)
		TheWeaponStore->createAndForceFireTempWeapon(d->m_weapon, source, other);
	else
		TheWeaponStore->handleProjectileDetonation(d->m_weapon, source,
			d->m_where == RA3FireWeaponCollideModuleData::AT_POSITION ? other->getPosition() : me->getPosition(), WeaponBonusConditionFlags());
	// (2026-10-30, test5 f11156) it dies there, so what it does when it dies happens (the torpedo spread's
	// FX_WaterTorpedoExplosion, the white column of water: before, it was taken away without a death).
	// GGC_RA3_COLLIDE_KILL_OLD=1: taken away, as before
	const Bool killOld = GGC_LOGIC_ENV("GGC_RA3_COLLIDE_KILL_OLD") && GGC_LOGIC_ENV("GGC_RA3_COLLIDE_KILL_OLD")[0] == '1';
	if (d->m_destroySelf)
	{
		if (killOld)
			TheGameLogic->destroyObject(me);
		else
			me->kill();
	}
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponCollide::crc( Xfer *xfer )
{
	CollideModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: whether it has gone off */
//-------------------------------------------------------------------------------------------------
void RA3FireWeaponCollide::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	CollideModule::xfer( xfer );
	xfer->xferBool( &m_fired );
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponCollide::loadPostProcess()
{
	CollideModule::loadPostProcess();
}
