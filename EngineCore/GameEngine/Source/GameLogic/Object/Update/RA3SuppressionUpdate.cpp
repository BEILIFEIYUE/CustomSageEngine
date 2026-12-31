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
// RA3SuppressionUpdate.cpp -- 1:1 Red Alert 3 / SAGE 2.0 SuppressionUpdate
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/KindOf.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/RA3ActiveBody.h"
#include "GameLogic/Module/RA3SuppressionUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Pathfinder.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>

//-------------------------------------------------------------------------------------------------
void RA3SuppressionUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Suppressability", INI::parseReal, nullptr, offsetof(RA3SuppressionUpdateModuleData, m_suppressability) },
		{ "UpdateDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SuppressionUpdateModuleData, m_updateDelay) },
		{ "SuppressionDuration", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SuppressionUpdateModuleData, m_suppressionDuration) },
		{ "AttributeModifierSuppressed", INI::parseAsciiString, nullptr, offsetof(RA3SuppressionUpdateModuleData, m_suppressedModifier) },
		{ "AttributeModifierForceMove", INI::parseAsciiString, nullptr, offsetof(RA3SuppressionUpdateModuleData, m_forceMoveModifier) },
		{ "IgnoreSuppressionObjectStatus", ObjectStatusMaskType::parseFromINI, nullptr, offsetof(RA3SuppressionUpdateModuleData, m_ignoreStatus) },
		{ "IgnoreSuppressionStatusNames", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SuppressionUpdateModuleData, m_ignoreStatusNames) },
		{ "RA3UpdateDelayR4", INI::parseUnsignedInt, nullptr, offsetof(RA3SuppressionUpdateModuleData, m_ra3UpdateDelayR4) },
		{ "RA3SuppressionDurationR4", INI::parseUnsignedInt, nullptr, offsetof(RA3SuppressionUpdateModuleData, m_ra3SuppressionDurationR4) },
		{ "RA3SuppressedModifier", INI::parseAsciiString, nullptr, offsetof(RA3SuppressionUpdateModuleData, m_ra3SuppressedModifier) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SuppressionUpdate::RA3SuppressionUpdate(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData), m_suppressedUntil(0), m_suppressedOn(FALSE), m_forceMoveOn(FALSE), m_looking(FALSE)
{
	if (!RA3Suppression::byModule() || !RA3ObjectExtension::looksWhenMade())		// (6F74B0, E2: no frame; 4EE040: awake as it is made, in its place)
		setWakeFrame(getObject(), RA3Suppression::byModule() ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3SuppressionUpdate::~RA3SuppressionUpdate()
{
}

//-------------------------------------------------------------------------------------------------
RA3SuppressionUpdate *RA3SuppressionUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3SuppressionUpdate");
	return obj ? static_cast<RA3SuppressionUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SuppressionUpdate::isSuppressed() const
{
	if (RA3Suppression::on())
		return RA3Suppression::isSuppressed(getObject());
	return m_suppressedOn;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SuppressionUpdate::ignores() const
{
	const RA3SuppressionUpdateModuleData *d = getRA3SuppressionUpdateModuleData();
	const Object *obj = getObject();
	if (obj == nullptr)
		return FALSE;
	if (d->m_ignoreStatus.any() && obj->getStatusBits().testForAny(d->m_ignoreStatus))
		return TRUE;
	for (const AsciiString &st : d->m_ignoreStatusNames)
	{
		if (st.compareNoCase("AIRBORNE_TARGET") == 0 && obj->isAirborneTarget())
			return TRUE;
		if (RA3WeaponStatuses::has(obj, st.str()))
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3SuppressionUpdate::suppress(Real amount, UnsignedInt frames)
{
	if (amount <= 0.0f || frames == 0 || getObject()->isEffectivelyDead() || ignores())
		return;
	Given g;
	g.amount = amount;
	g.until = TheGameLogic->getFrame() + frames;
	m_given.push_back(g);
	if (!m_looking)
	{
		m_looking = TRUE;
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SuppressionUpdate::setModifier(const AsciiString &name, Bool &on, Bool want)
{
	if (on == want || name.isEmpty())
		return;
	SageAttributeModifierPool *pool = SageAttributeModifierPool::of(getObject());
	if (pool == nullptr)
		return;
	if (want)
		pool->add(name);
	else
		pool->remove(name);
	on = want;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SuppressionUpdate::update()
{
	if (RA3Suppression::byModule())
		return RA3Suppression::look(this);
	const RA3SuppressionUpdateModuleData *d = getRA3SuppressionUpdateModuleData();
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
		if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj))
			takes *= pool->multiplier(SageAttributeModifierPool::SUPPRESSABILITY);
		if (!m_given.empty() && total > takes)
			m_suppressedUntil = now + std::max(d->m_suppressionDuration, 1u);
	}
	const Bool suppressed = m_suppressedUntil > now;
	Bool forceMove = FALSE;
	if (suppressed)
	{
		const Object *mover = Sage::tiberiumGame() ? RA3HordeMemberUpdate::squadOf(obj) : nullptr;
		const AIUpdateInterface *ai = (mover ? mover : obj)->getAI();
		const CommandSourceType source = ai ? ai->getLastCommandSource() : CMD_FROM_AI;
		forceMove = ai && (source == CMD_FROM_PLAYER || source == CMD_FROM_SCRIPT) && ai->isMoving() && !ai->isAttacking();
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
void RA3SuppressionUpdate::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
	xfer->xferUnsignedInt(&m_suppressedUntil);
	xfer->xferBool(&m_suppressedOn);
	xfer->xferBool(&m_forceMoveOn);
}

//-------------------------------------------------------------------------------------------------
void RA3SuppressionUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);
	UnsignedShort count = static_cast<UnsignedShort>(m_given.size());
	xfer->xferUnsignedShort(&count);
	if (xfer->getXferMode() == XFER_LOAD)
		m_given.resize(count);
	for (Given &g : m_given)
	{
		xfer->xferReal(&g.amount);
		xfer->xferUnsignedInt(&g.until);
	}
	xfer->xferUnsignedInt(&m_suppressedUntil);
	xfer->xferBool(&m_suppressedOn);
	xfer->xferBool(&m_forceMoveOn);
	xfer->xferBool(&m_looking);
}

//-------------------------------------------------------------------------------------------------
void RA3SuppressionUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
// Retail TheSuppressionManager (RA3 1.12 [0x00CD8D10], CC3 1.9 [0x00BE5368])
//-------------------------------------------------------------------------------------------------
namespace
{
struct RA3SuppressionEntry
{
	Coord3D at;
	Real radius;
	Real amount;
	Int frames;
	ObjectID source;
};

struct RA3SuppressionState
{
	UnsignedInt next = 0;
	UnsignedInt until = 0;
	Bool on = FALSE;
	Bool modifierOn = FALSE;
	Bool forceMoveOn = FALSE;
};

std::map<Int, std::vector<RA3SuppressionEntry> > s_ra3Entries;
std::map<ObjectID, RA3SuppressionState> s_ra3Objects;

Bool ra3SuppressionLog()
{
	static const Bool on = getenv("CSE_RA3_SUPPRESSION_LOG") != nullptr;
	return on;
}

/// CC3 1.9 0x5DC737 + 0x5DC6D2: ForceMove activates when suppressed, moving under player/script move order,
/// and not KINDOF_IGNORE_FORCE_MOVE. While ForceMove or IgnoreSuppressionObjectStatus is active,
/// AttributeModifierSuppressed is removed (unit stands up and runs with ForceMove armor vulnerability).
void cc3SyncSuppressionModifiers(const RA3SuppressionUpdate *module, Object *obj, RA3SuppressionState &s, const RA3SuppressionUpdateModuleData &d)
{
	SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj);
	if (pool == nullptr)
		return;
	const Object *mover = RA3HordeMemberUpdate::squadOf(obj);
	const AIUpdateInterface *ai = (mover ? mover : obj)->getAI();
	const CommandSourceType source = ai ? ai->getLastCommandSource() : CMD_FROM_AI;
	const Bool movingByOrder = ai != nullptr && (source == CMD_FROM_PLAYER || source == CMD_FROM_SCRIPT) &&
		ai->isMoving() && !ai->isAttacking();
	const Bool wantForceMove = s.on && movingByOrder && !obj->isKindOf(KINDOF_IGNORE_FORCE_MOVE);

	if (wantForceMove != s.forceMoveOn)
	{
		s.forceMoveOn = wantForceMove;
		if (d.m_forceMoveModifier.isNotEmpty())
		{
			if (wantForceMove)
				pool->add(d.m_forceMoveModifier);
			else
				pool->remove(d.m_forceMoveModifier);
		}
	}

	const AsciiString &suppressedMod = d.m_ra3SuppressedModifier.isNotEmpty() ? d.m_ra3SuppressedModifier : d.m_suppressedModifier;
	const Bool wantSuppressed = s.on && !s.forceMoveOn && (module == nullptr || !module->ignores());
	if (suppressedMod.isNotEmpty())
	{
		if (wantSuppressed && !s.modifierOn)
		{
			s.modifierOn = pool->add(suppressedMod);
		}
		else if (!wantSuppressed && s.modifierOn)
		{
			pool->remove(suppressedMod);
			s.modifierOn = FALSE;
		}
	}
}

void ra3SuppressionLook(const RA3SuppressionUpdate *module, Object *obj, RA3SuppressionState &s, const RA3SuppressionUpdateModuleData &d, UnsignedInt now)
{
	Real sum = 0.0f;
	const Player *mine = obj->getControllingPlayer();
	const Coord3D *pos = obj->getPosition();
	if (mine != nullptr)
	{
		for (std::map<Int, std::vector<RA3SuppressionEntry> >::const_iterator pv = s_ra3Entries.begin(); pv != s_ra3Entries.end(); ++pv)
		{
			Player *theirs = ThePlayerList->getNthPlayer(pv->first);
			const Team *team = theirs != nullptr ? theirs->getDefaultTeam() : nullptr;
			if (team == nullptr || mine->getRelationship(team) != ENEMIES)
				continue;
			for (const RA3SuppressionEntry &e : pv->second)
			{
				const Real dx = pos->x - e.at.x, dy = pos->y - e.at.y;
				if (dx * dx + dy * dy < e.radius * e.radius)
					sum += e.amount;
			}
		}
	}
	SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj);
	const Real limit = d.m_suppressability * (pool != nullptr ? pool->multiplier(SageAttributeModifierPool::SUPPRESSABILITY) : 1.0f);
	const Bool hit = sum >= limit;
	const Bool state = hit || s.until >= now;
	if (state == s.on)
	{
		if (hit)
			s.until = now + d.m_ra3SuppressionDurationR4;
	}
	else
	{
		s.on = state;
	}

	if (Sage::tiberiumGame())
	{
		cc3SyncSuppressionModifiers(module, obj, s, d);
	}
	else if (pool != nullptr && d.m_ra3SuppressedModifier.isNotEmpty())
	{
		if (s.on && !s.modifierOn)
		{
			s.modifierOn = pool->add(d.m_ra3SuppressedModifier);
			// (6F7530, E1 + E2) the shots counted as on their way to it no more: it is shot at again. CSE_RA3_SUPPRESS_FORGETS_OLD=1: still counted
			RA3ActiveBody *body = RA3ActiveBody::ra3Of(obj);
			if (body != nullptr && !Sage::isUprisingData() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_SUPPRESS_FORGETS_OLD")))
				body->ra3ForgetAllHits();
		}
		else if (!s.on && s.modifierOn)
		{
			pool->remove(d.m_ra3SuppressedModifier);
			s.modifierOn = FALSE;
		}
	}
	s.next = now + (d.m_ra3UpdateDelayR4 > 0 ? d.m_ra3UpdateDelayR4 : 1);
	if (ra3SuppressionLog())
		fprintf(stderr, "[ra3suppress] f%u %u %s: %.1f of %.1f%s, %s, until %u, next %u\n", now, static_cast<unsigned>(obj->getID()),
			obj->getTemplate()->getName().str(), sum, limit, hit ? " (hit)" : "", s.on ? "suppressed" : "not", s.until, s.next);
}
} // namespace

Bool RA3Suppression::on()
{
	if (Sage::tiberiumGame())
	{
		const char *cc3Old = CSE_LOGIC_ENV("CSE_CC3_SUPPRESSION_UPDATE_OLD");
		return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(cc3Old != nullptr && cc3Old[0] == '1');
	}
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SUPPRESSION_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

void RA3Suppression::addEntry(const Object *firer, const Coord3D &at, Real radius, Real amount, Real seconds)
{
	if (firer == nullptr || firer->getControllingPlayer() == nullptr || !on())
		return;
	RA3SuppressionEntry e;
	e.at = at;
	e.radius = radius;
	if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(firer))
		e.radius *= pool->multiplier(SageAttributeModifierPool::AREA_OF_EFFECT);
	e.amount = amount;
	e.frames = static_cast<Int>(ceilf(15.0f * seconds));
	e.source = firer->getID();
	s_ra3Entries[static_cast<Int>(firer->getControllingPlayer()->getPlayerIndex())].push_back(e);
	if (ra3SuppressionLog())
		fprintf(stderr, "[ra3suppress] f%u entry of player %d by %u at %.1f %.1f: %.1f within %.1f, %d frames\n", TheGameLogic->getFrame(),
			static_cast<int>(firer->getControllingPlayer()->getPlayerIndex()), static_cast<unsigned>(e.source), at.x, at.y, amount, e.radius, static_cast<int>(e.frames));
}

/// CSE_RA3_SUPPRESS_LOOK_OLD=1: all are looked at together, before the frame's commands, the first time in the frame after they were made
Bool RA3Suppression::byModule()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SUPPRESS_LOOK_OLD");
	return on() && !(old != nullptr && old[0] == '1');
}

/// (4D7200, 6F74B0, 4EE040; E1) its first look is in the frame it is made in, frame 1 for what is made in frame 0
void RA3Suppression::created(const Object *obj)
{
	RA3SuppressionUpdate *module = obj != nullptr && on() ? RA3SuppressionUpdate::of(obj) : nullptr;
	if (module == nullptr)
		return;
	RA3SuppressionState &s = s_ra3Objects[obj->getID()];
	s = RA3SuppressionState();
	s.next = TheGameLogic->getFrame() + (byModule() && TheGameLogic->getFrame() > 0 ? 0 : 1);
	if (byModule())
		TheGameLogic->friend_awakenUpdateModule(module->getObject(), module, s.next);
}

/// 7112B0 / 5EB6C9 (E1 + E2), the module's update
UpdateSleepTime RA3Suppression::look(RA3SuppressionUpdate *module)
{
	Object *obj = module->getObject();
	const std::map<ObjectID, RA3SuppressionState>::iterator it = s_ra3Objects.find(obj->getID());
	if (it == s_ra3Objects.end() || obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	const UnsignedInt now = TheGameLogic->getFrame();
	const RA3SuppressionUpdateModuleData &d = *module->getRA3SuppressionUpdateModuleData();
	if (Sage::tiberiumGame())
	{
		if (now >= it->second.next)
			ra3SuppressionLook(module, obj, it->second, d, now);
		else
			cc3SyncSuppressionModifiers(module, obj, it->second, d);
		if (it->second.on)
			return UPDATE_SLEEP(1);
		return UPDATE_SLEEP(it->second.next > now ? it->second.next - now : 1);
	}
	ra3SuppressionLook(module, obj, it->second, d, now);
	return UPDATE_SLEEP(it->second.next - now);
}

void RA3Suppression::update()
{
	if (!on())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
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
			{
				++i;
			}
		}
	}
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
		if (byModule())
		{
			// (a save from before: its module sleeps)
			RA3SuppressionUpdate *module = now > s.next && !obj->isDisabled() ? RA3SuppressionUpdate::of(obj) : nullptr;
			if (module != nullptr)
				TheGameLogic->friend_awakenUpdateModule(obj, module, now);
			continue;
		}
		if (obj->isDisabled())
		{
			s.next = now + 1;
			continue;
		}
		RA3SuppressionUpdate *mod = RA3SuppressionUpdate::of(obj);
		if (mod == nullptr)
			continue;
		ra3SuppressionLook(mod, obj, s, *mod->getRA3SuppressionUpdateModuleData(), now);
	}
}

void RA3Suppression::reset()
{
	s_ra3Entries.clear();
	s_ra3Objects.clear();
}

void RA3Suppression::xferAll(Xfer *xfer)
{
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	if (loading)
		reset();
	UnsignedInt players = (UnsignedInt)s_ra3Entries.size();
	xfer->xferUnsignedInt(&players);
	auto xferPlayer = [xfer, loading](Int player, std::vector<RA3SuppressionEntry> *entries)
	{
		xfer->xferInt(&player);
		UnsignedInt count = entries != nullptr ? (UnsignedInt)entries->size() : 0;
		xfer->xferUnsignedInt(&count);
		if (loading)
		{
			entries = &s_ra3Entries[player];
			entries->resize(count);
		}
		for (RA3SuppressionEntry &e : *entries)
		{
			xfer->xferCoord3D(&e.at);
			xfer->xferReal(&e.radius);
			xfer->xferReal(&e.amount);
			xfer->xferInt(&e.frames);
			xfer->xferObjectID(&e.source);
		}
	};
	if (loading)
		for (UnsignedInt i = 0; i < players; ++i)
			xferPlayer(0, nullptr);
	else
		for (auto &player : s_ra3Entries)
			xferPlayer(player.first, &player.second);

	UnsignedInt objects = (UnsignedInt)s_ra3Objects.size();
	xfer->xferUnsignedInt(&objects);
	auto xferObject = [xfer](ObjectID id, RA3SuppressionState state)
	{
		xfer->xferObjectID(&id);
		xfer->xferUnsignedInt(&state.next);
		xfer->xferUnsignedInt(&state.until);
		xfer->xferBool(&state.on);
		xfer->xferBool(&state.modifierOn);
		if (Sage::tiberiumGame())
			xfer->xferBool(&state.forceMoveOn);
		if (xfer->getXferMode() == XFER_LOAD)
			s_ra3Objects[id] = state;
	};
	if (loading)
		for (UnsignedInt i = 0; i < objects; ++i)
			xferObject(INVALID_ID, RA3SuppressionState());
	else
		for (const auto &object : s_ra3Objects)
			xferObject(object.first, object.second);
}

//-------------------------------------------------------------------------------------------------
Bool RA3Suppression::isSuppressed(const Object *obj)
{
	if (obj == nullptr)
		return FALSE;
	if (!on())
	{
		const RA3SuppressionUpdate *mod = RA3SuppressionUpdate::of(obj);
		return mod != nullptr && mod->m_suppressedOn;
	}
	std::map<ObjectID, RA3SuppressionState>::const_iterator it = s_ra3Objects.find(obj->getID());
	return it != s_ra3Objects.end() && it->second.on;
}
