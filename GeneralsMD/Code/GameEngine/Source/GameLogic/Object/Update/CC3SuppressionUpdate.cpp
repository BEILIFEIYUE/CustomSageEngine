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
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Object.h"

#include <algorithm>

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
		if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj))
			takes *= pool->multiplier(SageAttributeModifierPool::SUPPRESSABILITY);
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
