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

// CC3Horde.cpp -- infantry squads of Command & Conquer 3 and Kane's Wrath (CC3Horde.h, multi-game 1.3)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CC3Horde.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>

namespace
{
// how often a squad looks at its members, a member at its squad
const UnsignedInt SQUAD_FRAMES = 15;
const UnsignedInt MEMBER_FRAMES = 15;
// where the ones the ranks have no place for stand: on a ring this far from the middle
const Real SPARE_RADIUS = 15.0f;
} // namespace

// ================================================================================================
// CC3HordeContain
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void CC3HordeContainModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Member", CC3HordeContainModuleData::parseMember, nullptr, offsetof(CC3HordeContainModuleData, m_members) },
		{ "Rank", CC3HordeContainModuleData::parseRank, nullptr, offsetof(CC3HordeContainModuleData, m_ranks) },
		{ "ReleaseRanks", CC3HordeContainModuleData::parseInts, nullptr, offsetof(CC3HordeContainModuleData, m_releaseRanks) },
		{ "SlowHordeMovement", INI::parseBool, nullptr, offsetof(CC3HordeContainModuleData, m_slowHordeMovement) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
/** "<object> <count>" */
void CC3HordeContainModuleData::parseMember(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	Member m;
	m.thing = ini->getNextToken();
	m.count = INI::scanInt(ini->getNextToken());
	static_cast<std::vector<Member> *>(store)->push_back(m);
}

//-------------------------------------------------------------------------------------------------
/** "<rank id> <object> <x> <y> <x> <y> ..." */
void CC3HordeContainModuleData::parseRank(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	Rank r;
	r.id = INI::scanInt(ini->getNextToken());
	r.thing = ini->getNextToken();
	for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
	{
		Coord2D place;
		place.x = INI::scanReal(token);
		place.y = INI::scanReal(ini->getNextToken());
		r.places.push_back(place);
	}
	static_cast<std::vector<Rank> *>(store)->push_back(r);
}

//-------------------------------------------------------------------------------------------------
/** "<n> <n> ..." */
void CC3HordeContainModuleData::parseInts(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
		static_cast<std::vector<Int> *>(store)->push_back(INI::scanInt(token));
}

//-------------------------------------------------------------------------------------------------
CC3HordeContain::CC3HordeContain( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_made(FALSE)
{
	// (its first update: once the factory has let it out, or a script has put it down, where it stands is known)
	setWakeFrame(getObject(), UPDATE_SLEEP(1));
}

//-------------------------------------------------------------------------------------------------
CC3HordeContain::~CC3HordeContain()
{
}

//-------------------------------------------------------------------------------------------------
CC3HordeContain *CC3HordeContain::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("CC3HordeContain");
	return obj ? static_cast<CC3HordeContain *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
void CC3HordeContain::makeMembers()
{
	const CC3HordeContainModuleData *d = getCC3HordeContainModuleData();
	Object *squad = getObject();
	m_made = TRUE;
	// the places of the ranks not yet taken
	std::vector<std::vector<Bool> > taken(d->m_ranks.size());
	for (size_t r = 0; r < d->m_ranks.size(); ++r)
		taken[r].assign(d->m_ranks[r].places.size(), FALSE);
	// a place for one of `thing`: in a rank of its own kind, else in any rank (the first not taken), else none
	auto takePlace = [&](const AsciiString &thing, Int &rank, Coord2D &place) -> Bool
	{
		for (int pass = 0; pass < 2; ++pass)
			for (size_t r = 0; r < d->m_ranks.size(); ++r)
			{
				if (pass == 0 && d->m_ranks[r].thing.compareNoCase(thing) != 0)
					continue;
				for (size_t i = 0; i < taken[r].size(); ++i)
					if (!taken[r][i])
					{
						taken[r][i] = TRUE;
						rank = d->m_ranks[r].id;
						place = d->m_ranks[r].places[i];
						return TRUE;
					}
			}
		return FALSE;
	};
	Int total = 0;
	for (const CC3HordeContainModuleData::Member &m : d->m_members)
		total += m.count;
	const Real angle = squad->getOrientation();
	const Real c = Cos(angle), s = Sin(angle);
	Int spare = 0;
	std::string made;	// (the report below)
	for (const CC3HordeContainModuleData::Member &m : d->m_members)
	{
		const ThingTemplate *tt = TheThingFactory->findTemplate(m.thing);
		if (tt == nullptr)
		{
			made += std::string(" ") + m.thing.str() + " (no such object)";
			continue;
		}
		const size_t before = m_members.size();
		for (Int k = 0; k < m.count; ++k)
		{
			Slot slot;
			if (!takePlace(m.thing, slot.rank, slot.place))
			{
				// (around the middle, evenly)
				const Real a = 2 * PI * (Real)spare++ / (Real)std::max(1, total);
				slot.rank = 0;
				slot.place.x = SPARE_RADIUS * Cos(a);
				slot.place.y = SPARE_RADIUS * Sin(a);
			}
			Object *member = TheThingFactory->newObject(tt, squad->getTeam());
			if (member == nullptr)
				continue;
			Coord3D pos = *squad->getPosition();
			pos.x += slot.place.x * c - slot.place.y * s;
			pos.y += slot.place.x * s + slot.place.y * c;
			pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
			member->setOrientation(angle);
			member->setPosition(&pos);
			member->setProducer(squad);
			if (CC3HordeMemberUpdate *mu = CC3HordeMemberUpdate::of(member))
				mu->onEnslave(squad);
			// (as a factory's unit: its create modules' build-complete work)
			for (BehaviorModule **bm = member->getBehaviorModules(); *bm; ++bm)
				if (CreateModuleInterface *create = (*bm)->getCreate())
					create->onBuildComplete();
			slot.id = member->getID();
			m_members.push_back(slot);
		}
		made += std::string(" ") + m.thing.str() + " x" + std::to_string((int)(m_members.size() - before));
	}
	// (GGC_RA3_DRAWREPORT=1: tools/sage/drawcheck.py counts a squad drawn when its members are) what each kind of squad
	// is made of, once
	static const bool report = getenv("GGC_RA3_DRAWREPORT") && getenv("GGC_RA3_DRAWREPORT")[0] == '1';
	static std::set<const ThingTemplate *> told;
	if (report && told.insert(squad->getTemplate()).second)
		fprintf(stderr, "[ra3horde] %s: %d members:%s\n", squad->getTemplate()->getName().str(), (int)m_members.size(), made.c_str());
}

//-------------------------------------------------------------------------------------------------
void CC3HordeContain::onMemberDeath( ObjectID member, const DamageInfo *damageInfo )
{
	for (size_t i = 0; i < m_members.size(); ++i)
		if (m_members[i].id == member)
		{
			m_members.erase(m_members.begin() + i);
			break;
		}
	Object *squad = getObject();
	if (!m_made || !m_members.empty() || squad->isDestroyed())
		return;
	// (the last one: the squad goes, its killer scores it)
	Object *killer = damageInfo ? TheGameLogic->findObjectByID(damageInfo->in.m_sourceID) : nullptr;
	if (killer != nullptr)
		killer->scoreTheKill(squad);
	TheGameLogic->destroyObject(squad);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime CC3HordeContain::update()
{
	Object *squad = getObject();
	if (squad->isEffectivelyDead() || squad->isDestroyed())
		return UPDATE_SLEEP_FOREVER;
	if (!m_made)
		makeMembers();
	// (a member taken away without dying: a script's remove)
	for (size_t i = 0; i < m_members.size();)
	{
		const Object *member = TheGameLogic->findObjectByID(m_members[i].id);
		if (member == nullptr || member->isDestroyed())
			m_members.erase(m_members.begin() + i);
		else
			++i;
	}
	if (m_members.empty())
	{
		TheGameLogic->destroyObject(squad);
		return UPDATE_SLEEP_FOREVER;
	}
	return UPDATE_SLEEP(SQUAD_FRAMES);
}

//-------------------------------------------------------------------------------------------------
void CC3HordeContain::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferBool( &m_made );
	Int count = (Int)m_members.size();
	xfer->xferInt( &count );
	for (Slot &slot : m_members)
		xfer->xferObjectID( &slot.id );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: whether its members are made; each member, its rank and place */
//-------------------------------------------------------------------------------------------------
void CC3HordeContain::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_made );
	UnsignedShort count = (UnsignedShort)m_members.size();
	xfer->xferUnsignedShort( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		m_members.assign(count, Slot());
	for (Slot &slot : m_members)
	{
		xfer->xferObjectID( &slot.id );
		xfer->xferInt( &slot.rank );
		xfer->xferReal( &slot.place.x );
		xfer->xferReal( &slot.place.y );
	}
}

//-------------------------------------------------------------------------------------------------
void CC3HordeContain::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

// ================================================================================================
// CC3HordeMemberUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void CC3HordeMemberUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
}

//-------------------------------------------------------------------------------------------------
CC3HordeMemberUpdate::CC3HordeMemberUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_squad(INVALID_ID)
{
	// (a squad that makes it tells it at once; one made otherwise is a unit of its own)
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
CC3HordeMemberUpdate::~CC3HordeMemberUpdate()
{
}

//-------------------------------------------------------------------------------------------------
CC3HordeMemberUpdate *CC3HordeMemberUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("CC3HordeMemberUpdate");
	return obj ? static_cast<CC3HordeMemberUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
void CC3HordeMemberUpdate::onEnslave( const Object *slaver )
{
	m_squad = slaver ? slaver->getID() : INVALID_ID;
	setWakeFrame(getObject(), m_squad != INVALID_ID ? UPDATE_SLEEP(MEMBER_FRAMES) : UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
void CC3HordeMemberUpdate::onDie( const DamageInfo *damageInfo )
{
	if (m_squad == INVALID_ID)
		return;
	if (Object *squad = TheGameLogic->findObjectByID(m_squad))
		if (CC3HordeContain *horde = CC3HordeContain::of(squad))
			horde->onMemberDeath(getObject()->getID(), damageInfo);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime CC3HordeMemberUpdate::update()
{
	Object *me = getObject();
	if (me->isEffectivelyDead() || m_squad == INVALID_ID)
		return UPDATE_SLEEP_FOREVER;
	// (its squad is gone: it goes with it)
	const Object *squad = TheGameLogic->findObjectByID(m_squad);
	if (squad == nullptr || squad->isDestroyed() || squad->isEffectivelyDead())
	{
		me->kill();
		return UPDATE_SLEEP_FOREVER;
	}
	return UPDATE_SLEEP(MEMBER_FRAMES);
}

//-------------------------------------------------------------------------------------------------
void CC3HordeMemberUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferObjectID( &m_squad );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: its squad */
//-------------------------------------------------------------------------------------------------
void CC3HordeMemberUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferObjectID( &m_squad );
}

//-------------------------------------------------------------------------------------------------
void CC3HordeMemberUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
