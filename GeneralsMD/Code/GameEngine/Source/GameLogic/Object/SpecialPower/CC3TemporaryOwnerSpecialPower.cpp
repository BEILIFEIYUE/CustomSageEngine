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
// CC3TemporaryOwnerSpecialPower.cpp -- mind control (CC3TemporaryOwnerSpecialPower.h, multi-game 1.3.17b)
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine


#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/CC3Horde.h"
#include "GameLogic/Module/CC3TemporaryOwnerSpecialPower.h"
#include "GameLogic/Object.h"

#include <cstdio>
#include <cstdlib>
#include <vector>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here

namespace
{
void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

/// GGC_RA3_ABILITY=1: who takes whom, in the log
bool logControl()
{
	static const bool on = getenv("GGC_RA3_ABILITY") && getenv("GGC_RA3_ABILITY")[0] == '1';
	return on;
}

/// what changes hands together: a squad and its living members (the squad first), else the object alone
std::vector<Object *> together(Object *obj)
{
	std::vector<Object *> out;
	out.push_back(obj);
	if (const CC3HordeContain *squad = CC3HordeContain::of(obj))
		for (Int i = 0; i < squad->getMemberCount(); ++i)
		{
			Object *m = TheGameLogic->findObjectByID(squad->getMember(i));
			if (m && !m->isEffectivelyDead())
				out.push_back(m);
		}
	return out;
}
} // namespace

//-------------------------------------------------------------------------------------------------
void CC3TemporaryOwnerSpecialPowerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	SpecialPowerModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Filter", parseFilter, nullptr, offsetof(CC3TemporaryOwnerSpecialPowerModuleData, m_filter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
CC3TemporaryOwnerSpecialPower::CC3TemporaryOwnerSpecialPower( Thing *thing, const ModuleData *moduleData )
	: SpecialPowerModule( thing, moduleData ), m_controlled(INVALID_ID)
{
}

//-------------------------------------------------------------------------------------------------
CC3TemporaryOwnerSpecialPower::~CC3TemporaryOwnerSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
/** The unit (a member: its squad) is its user's player's for now; the one it held goes back first */
//-------------------------------------------------------------------------------------------------
void CC3TemporaryOwnerSpecialPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	const CC3TemporaryOwnerSpecialPowerModuleData *d = getCC3TemporaryOwnerSpecialPowerModuleData();
	Object *user = getObject();
	// (as the base class would not go on: paused, disabled)
	DisabledMaskType dis = user ? user->getDisabledFlags() : DisabledMaskType();
	dis.set(DISABLED_HELD, 0);
	if (obj == nullptr || obj == user || obj->isEffectivelyDead() || user->isEffectivelyDead() || m_pausedCount > 0 ||
	    dis.any())
		return;
	if (d->m_filter.isSet() && !d->m_filter.matches(obj, user))
	{
		if (logControl())
			fprintf(stderr, "[cc3control] frame %u %s: %s %u is not to be taken\n", TheGameLogic->getFrame(),
			        user->getTemplate()->getName().str(), obj->getTemplate()->getName().str(), (unsigned)obj->getID());
		return;
	}
	Player *player = user->getControllingPlayer();
	Team *team = player ? player->getDefaultTeam() : nullptr;
	// a squad's member: the squad
	Object *target = obj;
	if (Object *squad = CC3HordeMemberUpdate::squadOf(obj))
		target = squad;
	if (team == nullptr || target->isEffectivelyDead() || target->getControllingPlayer() == player)
		return;
	SpecialPowerModule::doSpecialPowerAtObject( obj, commandOptions );
	release();
	for (Object *o : together(target))
	{
		o->setTemporaryTeam(team);
		if (AIUpdateInterface *ai = o->getAI())
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
	}
	m_controlled = target->getID();
	if (logControl())
		fprintf(stderr, "[cc3control] frame %u %s %u takes %s %u\n", TheGameLogic->getFrame(), user->getTemplate()->getName().str(),
		        (unsigned)user->getID(), target->getTemplate()->getName().str(), (unsigned)target->getID());
}

//-------------------------------------------------------------------------------------------------
void CC3TemporaryOwnerSpecialPower::release()
{
	Object *held = m_controlled != INVALID_ID ? TheGameLogic->findObjectByID(m_controlled) : nullptr;
	m_controlled = INVALID_ID;
	if (held == nullptr || held->isEffectivelyDead())
		return;
	// (not if someone has taken it since)
	Player *player = getObject()->getControllingPlayer();
	if (held->getControllingPlayer() != player)
		return;
	for (Object *o : together(held))
	{
		if (o->getControllingPlayer() != player)
			continue;
		o->restoreOriginalTeam();
		if (AIUpdateInterface *ai = o->getAI())
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
	}
	if (logControl())
		fprintf(stderr, "[cc3control] frame %u %s %u lets %s %u go\n", TheGameLogic->getFrame(),
		        getObject()->getTemplate()->getName().str(), (unsigned)getObject()->getID(), held->getTemplate()->getName().str(),
		        (unsigned)held->getID());
}

//-------------------------------------------------------------------------------------------------
void CC3TemporaryOwnerSpecialPower::onDie( const DamageInfo * )
{
	release();
}

//-------------------------------------------------------------------------------------------------
void CC3TemporaryOwnerSpecialPower::crc( Xfer *xfer )
{
	SpecialPowerModule::crc( xfer );
	xfer->xferObjectID( &m_controlled );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void CC3TemporaryOwnerSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	SpecialPowerModule::xfer( xfer );
	xfer->xferObjectID( &m_controlled );
}

//-------------------------------------------------------------------------------------------------
void CC3TemporaryOwnerSpecialPower::loadPostProcess()
{
	SpecialPowerModule::loadPostProcess();
}
