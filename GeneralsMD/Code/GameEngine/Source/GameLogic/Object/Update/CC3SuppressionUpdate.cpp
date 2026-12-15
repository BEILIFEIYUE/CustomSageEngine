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
// CC3SuppressionUpdate.cpp -- infantry pinned down by fire (CC3SuppressionUpdate.h, multi-game 1.3.14)
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/CC3Horde.h"
#include "GameLogic/Module/CC3SuppressionUpdate.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
#include "GameLogic/Object.h"

#include <algorithm>
#include <cmath>	// OpenCNC (rules 4, E138 12-01) RA3Suppression
#include <cstdio>
#include <cstdlib>
#include <map>

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SageAssetManager.h"
#include "Common/SageTokenized.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AIPathfind.h"

//-------------------------------------------------------------------------------------------------
void CC3SuppressionUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Suppressability", INI::parseReal, nullptr, offsetof(CC3SuppressionUpdateModuleData, m_suppressability) },
		{ "UpdateDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(CC3SuppressionUpdateModuleData, m_updateDelay) },
		{ "SuppressionDuration", INI::parseDurationUnsignedInt, nullptr, offsetof(CC3SuppressionUpdateModuleData, m_suppressionDuration) },
		{ "AttributeModifierSuppressed", INI::parseAsciiString, nullptr, offsetof(CC3SuppressionUpdateModuleData, m_suppressedModifier) },
		{ "AttributeModifierForceMove", INI::parseAsciiString, nullptr, offsetof(CC3SuppressionUpdateModuleData, m_forceMoveModifier) },
		{ "IgnoreSuppressionObjectStatus", ObjectStatusMaskType::parseFromINI, nullptr, offsetof(CC3SuppressionUpdateModuleData, m_ignoreStatus) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
CC3SuppressionUpdate::CC3SuppressionUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData ), m_suppressedUntil(0), m_suppressedOn(FALSE), m_forceMoveOn(FALSE), m_looking(FALSE)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
CC3SuppressionUpdate::~CC3SuppressionUpdate()
{
}

//-------------------------------------------------------------------------------------------------
CC3SuppressionUpdate *CC3SuppressionUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("CC3SuppressionUpdate");
	return obj ? static_cast<CC3SuppressionUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool CC3SuppressionUpdate::ignores() const
{
	const CC3SuppressionUpdateModuleData *d = getCC3SuppressionUpdateModuleData();
	return d->m_ignoreStatus.any() && getObject()->getStatusBits().testForAny(d->m_ignoreStatus);
}

//-------------------------------------------------------------------------------------------------
void CC3SuppressionUpdate::suppress(Real amount, UnsignedInt frames)
{
	if (amount <= 0.0f || frames == 0 || getObject()->isEffectivelyDead() || ignores())
		return;
	Given g;
	g.amount = amount;
	g.until = TheGameLogic->getFrame() + frames;
	m_given.push_back(g);
	// (looked at at once when it had none; then every UpdateDelay)
	if (!m_looking)
	{
		m_looking = TRUE;
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
	}
}

//-------------------------------------------------------------------------------------------------
void CC3SuppressionUpdate::setModifier(const AsciiString &name, Bool &on, Bool want)
{
	if (on == want || name.isEmpty())
		return;
	RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(getObject());
	if (pool == nullptr)
		return;
	if (want)
		pool->add(name);
	else
		pool->remove(name);
	on = want;
}

//-------------------------------------------------------------------------------------------------
/** Every UpdateDelay while it has any: what it was given and still lasts against what it takes; suppressed for a while
	* when that is more; its modifiers */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime CC3SuppressionUpdate::update()
{
	const CC3SuppressionUpdateModuleData *d = getCC3SuppressionUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (obj->isEffectivelyDead())
	{
		m_looking = FALSE;
		return UPDATE_SLEEP_FOREVER;
	}
	Real total = 0.0f;
	for (size_t i = 0; i < m_given.size();)
		if (m_given[i].until <= now)
			m_given.erase(m_given.begin() + i);
		else
			total += m_given[i++].amount;
	if (ignores())
	{
		m_given.clear();
		m_suppressedUntil = 0;
	}
	else
	{
		Real takes = d->m_suppressability;
		if (const RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(obj))
			takes *= pool->multiplier(RA3AttributeModifierPool::SUPPRESSABILITY);
		if (!m_given.empty() && total > takes)
			m_suppressedUntil = now + std::max(d->m_suppressionDuration, 1u);
	}
	const Bool suppressed = m_suppressedUntil > now;
	// moved by its player (or a script): a move command it carries out (its squad's, for a member), not its own AI's
	Bool forceMove = FALSE;
	if (suppressed)
	{
		const Object *mover = CC3HordeMemberUpdate::squadOf(obj);
		const AIUpdateInterface *ai = (mover ? mover : obj)->getAI();
		const CommandSourceType source = ai ? ai->getLastCommandSource() : CMD_FROM_AI;
		forceMove = (source == CMD_FROM_PLAYER || source == CMD_FROM_SCRIPT) && ai->isMoving() && !ai->isAttacking();
	}
	setModifier(d->m_suppressedModifier, m_suppressedOn, suppressed);
	setModifier(d->m_forceMoveModifier, m_forceMoveOn, forceMove);
	if (!suppressed)
		m_suppressedUntil = 0;
	if (!suppressed && m_given.empty())
	{
		m_looking = FALSE;
		return UPDATE_SLEEP_FOREVER;
	}
	UnsignedInt sleep = std::max(d->m_updateDelay, 1u);
	if (suppressed)
		sleep = std::min(sleep, m_suppressedUntil - now);
	return UPDATE_SLEEP(sleep);
}

//-------------------------------------------------------------------------------------------------
void CC3SuppressionUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferUnsignedInt( &m_suppressedUntil );
	xfer->xferBool( &m_suppressedOn );
	xfer->xferBool( &m_forceMoveOn );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: what it was given, till when it is suppressed, its modifiers */
//-------------------------------------------------------------------------------------------------
void CC3SuppressionUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	UnsignedShort count = (UnsignedShort)m_given.size();
	xfer->xferUnsignedShort( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		m_given.resize(count);
	for (Given &g : m_given)
	{
		xfer->xferReal( &g.amount );
		xfer->xferUnsignedInt( &g.until );
	}
	xfer->xferUnsignedInt( &m_suppressedUntil );
	xfer->xferBool( &m_suppressedOn );
	xfer->xferBool( &m_forceMoveOn );
	xfer->xferBool( &m_looking );
}

//-------------------------------------------------------------------------------------------------
void CC3SuppressionUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, E138 12-01, NBM-3 / NUG-1) Red Alert 3's suppression (RA3Suppression in the header)
//-------------------------------------------------------------------------------------------------
namespace
{
struct RA3SuppressionEntry
{
	Coord3D at;
	Real radius;
	Real amount;
	Int frames;					///< left (4D99C0: one less each frame, gone at 0)
	ObjectID source;
};
struct RA3SuppressionData
{
	AsciiString name;			///< the template's (kept by its pointer)
	Bool has = FALSE;			///< its GameObject has a SuppressionUpdate
	UnsignedInt delay = 15;		///< trunc(15 x UpdateDelay)
	Real suppressability = 0.0f;
	UnsignedInt duration = 0;	///< trunc(15 x SuppressionDuration)
	AsciiString modifier;		///< AttributeModifierSuppressed (an AttributeModifier asset)
};
struct RA3SuppressionState
{
	UnsignedInt next = 0;		///< the frame of its next look
	UnsignedInt until = 0;		///< the module's +0x24
	Bool on = FALSE;			///< +0x28
	Bool modifierOn = FALSE;	///< +0x2A
};
std::map<Int, std::vector<RA3SuppressionEntry> > s_ra3Entries;		///< by the firer's player's index
std::map<ObjectID, RA3SuppressionState> s_ra3Objects;
std::map<const ThingTemplate *, RA3SuppressionData> s_ra3Data;

/// GGC_RA3_SUPPRESSION_LOG=1 (diagnosis, prints only): the entries and the looks
Bool ra3SuppressionLog()
{
	static const Bool on = getenv("GGC_RA3_SUPPRESSION_LOG") != nullptr;
	return on;
}

/// the template's SuppressionUpdate, from its Red Alert 3 GameObject (once a template)
const RA3SuppressionData &ra3SuppressionData(const ThingTemplate *t)
{
	std::map<const ThingTemplate *, RA3SuppressionData>::iterator it = s_ra3Data.find(t);
	if (it != s_ra3Data.end() && it->second.name == t->getName())
		return it->second;
	RA3SuppressionData &d = s_ra3Data[t];
	d = RA3SuppressionData();
	d.name = t->getName();
	SageAssetManager *mgr = SageAssetManager::forEngineName(t->getName().str());
	if (mgr == nullptr)
		return d;
	Sage::ScopedGame sg(mgr->game());
	Sage::AssetDatabase &db = mgr->database();
	const Sage::Asset *listed = mgr->find("GameObject", Sage::dataObjectName(t->getName().str()).c_str());
	const Sage::Asset *go = listed != nullptr ? db.find(listed->typeId, listed->instanceId) : nullptr;
	if (go == nullptr || !db.ensureData(go))
		return d;
	for (const Sage::TokenObject &m : Sage::TokenObject::root(*go).list("Behaviors"))
		if (m.isType("SuppressionUpdate"))
		{
			// (7112B0, E2: the data's +0x8 / +0xC / +0x10; the seconds x 15, truncated, G 1)
			d.has = TRUE;
			d.delay = (UnsignedInt)(Int)(m.getFloat("UpdateDelay", 1.0f) * 15.0f);
			d.suppressability = m.getFloat("Suppressability", 0.0f);
			d.duration = (UnsignedInt)(Int)(m.getFloat("SuppressionDuration", 3.0f) * 15.0f);
			if (const Sage::Asset *am = m.getRef("AttributeModifierSuppressed"))
				d.modifier = Sage::modifierName(am->instanceName()).c_str();
			break;
		}
	return d;
}

/// (7112B0) one look
void ra3SuppressionLook(Object *obj, RA3SuppressionState &s, const RA3SuppressionData &d, UnsignedInt now)
{
	// (4E1270 -> 4E1110 with 839170(its player, 4): the entries of the players it has as enemies)
	Real sum = 0.0f;
	const Player *mine = obj->getControllingPlayer();
	const Coord3D *pos = obj->getPosition();
	if (mine != nullptr)
		for (std::map<Int, std::vector<RA3SuppressionEntry> >::const_iterator pv = s_ra3Entries.begin(); pv != s_ra3Entries.end(); ++pv)
		{
			Player *theirs = ThePlayerList->getNthPlayer(pv->first);
			const Team *team = theirs != nullptr ? theirs->getDefaultTeam() : nullptr;
			if (team == nullptr || mine->getRelationship(team) != ENEMIES)
				continue;
			for (const RA3SuppressionEntry &e : pv->second)
			{
				// (4E0EC0) in its 2-D circle; the data's Arc 360: no direction test; TaperOff -1: the whole amount
				const Real dx = pos->x - e.at.x, dy = pos->y - e.at.y;
				if (dx * dx + dy * dy < e.radius * e.radius)
					sum += e.amount;
			}
		}
	RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(obj);
	const Real limit = d.suppressability * (pool != nullptr ? pool->multiplier(RA3AttributeModifierPool::SUPPRESSABILITY) : 1.0f);
	const Bool hit = sum >= limit;
	const Bool state = hit || s.until >= now;
	if (state == s.on)
	{
		if (hit)
			s.until = now + d.duration;
	}
	else
		s.on = state;	// (the original's: no end frame the first time)
	// (6F75C0 / 6F7530) its AttributeModifierSuppressed while suppressed
	if (pool != nullptr && d.modifier.isNotEmpty())
	{
		if (s.on && !s.modifierOn)
			s.modifierOn = pool->add(d.modifier);
		else if (!s.on && s.modifierOn)
		{
			pool->remove(d.modifier);
			s.modifierOn = FALSE;
		}
	}
	s.next = now + (d.delay > 0 ? d.delay : 1);
	if (ra3SuppressionLog())
		fprintf(stderr, "[ra3suppress] f%u %u %s: %.1f of %.1f%s, %s, until %u, next %u\n", now, (unsigned)obj->getID(),
			obj->getTemplate()->getName().str(), sum, limit, hit ? " (hit)" : "", s.on ? "suppressed" : "not", s.until, s.next);
}
} // namespace

Bool RA3Suppression::on()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SUPPRESSION_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

void RA3Suppression::addEntry(const Object *firer, const Coord3D &at, Real radius, Real amount, Real seconds)
{
	if (firer == nullptr || firer->getControllingPlayer() == nullptr || !on())
		return;
	// (6F9D90, E2: 6F9E08-6F9E45 trunc(ceil(G x 15 x seconds)), G 1; the radius the nugget's vt+0x38: times AREA_OF_EFFECT)
	RA3SuppressionEntry e;
	e.at = at;
	e.radius = radius;
	if (const RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(firer))
		e.radius *= pool->multiplier(RA3AttributeModifierPool::AREA_OF_EFFECT);
	e.amount = amount;
	e.frames = (Int)ceilf(15.0f * seconds);
	e.source = firer->getID();
	s_ra3Entries[(Int)firer->getControllingPlayer()->getPlayerIndex()].push_back(e);
	if (ra3SuppressionLog())
		fprintf(stderr, "[ra3suppress] f%u entry of player %d by %u at %.1f %.1f: %.1f within %.1f, %d frames\n", TheGameLogic->getFrame(),
			(int)firer->getControllingPlayer()->getPlayerIndex(), (unsigned)e.source, at.x, at.y, amount, e.radius, (int)e.frames);
}

void RA3Suppression::created(const Object *obj)
{
	if (obj == nullptr || !on() || !ra3SuppressionData(obj->getTemplate()).has)
		return;
	RA3SuppressionState &s = s_ra3Objects[obj->getID()];
	s = RA3SuppressionState();
	s.next = TheGameLogic->getFrame() + 1;
}

void RA3Suppression::update()
{
	if (!on())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	// (4D99C0) each entry a frame less, at 0 gone (the last one put in its place)
	for (std::map<Int, std::vector<RA3SuppressionEntry> >::iterator pv = s_ra3Entries.begin(); pv != s_ra3Entries.end(); ++pv)
	{
		std::vector<RA3SuppressionEntry> &v = pv->second;
		for (size_t i = 0; i < v.size();)
		{
			if (--v[i].frames == 0)
			{
				v[i] = v.back();
				v.pop_back();
			}
			else
				++i;
		}
	}
	// (7112B0) the looks due
	for (std::map<ObjectID, RA3SuppressionState>::iterator it = s_ra3Objects.begin(); it != s_ra3Objects.end();)
	{
		Object *obj = TheGameLogic->findObjectByID(it->first);
		if (obj == nullptr)
		{
			it = s_ra3Objects.erase(it);
			continue;
		}
		RA3SuppressionState &s = it->second;
		++it;
		if (now < s.next || obj->isEffectivelyDead())
			continue;
		if (obj->isDisabled())
		{
			s.next = now + 1;
			continue;
		}
		ra3SuppressionLook(obj, s, ra3SuppressionData(obj->getTemplate()), now);
	}
}

void RA3Suppression::reset()
{
	s_ra3Entries.clear();
	s_ra3Objects.clear();
}

Bool RA3Suppression::isSuppressed(const Object *obj)
{
	if (obj == nullptr)
		return FALSE;
	std::map<ObjectID, RA3SuppressionState>::const_iterator it = s_ra3Objects.find(obj->getID());
	return it != s_ra3Objects.end() && it->second.on;
}
