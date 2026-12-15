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

// RA3MovementAbilityUpdate.cpp -- Red Alert 3's MovementSpecialPower (RA3MovementAbilityUpdate.h, R5.9)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine


#define DEFINE_LOCOMOTORSET_NAMES

#include "Common/BitFlagsIO.h"
#include "Common/SpecialPower.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3MovementAbilityUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "Common/GlobalData.h"	// OpenCNC (rules 4, E235 12-12, P2 MOVE_EXIT_PARALYZE)
#include "Common/LogicSwitch.h"	// (E235) GGC_LOGIC_ENV
#include "GameLogic/AIPathfind.h"	// (E235) Pathfinder::ra3Rules4Game
#include "Common/NameKeyGenerator.h"	// (rules 4, E258 12-14, RAM_COLLIDE_FIRE) ra3OnContact's module key
#include "Common/ThingTemplate.h"	// (E258) the log's names
#include "GameLogic/Weapon.h"	// (E258) Weapon::ra3FireStraight
#include <cstdio>	// (E258) the log
#include <cstdlib>

namespace
{
// LocomotorSet = SET_<name>
void parseLocomotorSet(INI *ini, void *, void *store, const void *)
{
	const char *token = INI::getNextToken();
	Int *set = static_cast<Int *>(store);
	*set = -1;
	for (Int i = 0; TheLocomotorSetNames[i]; ++i)
		if (stricmp(token, TheLocomotorSetNames[i]) == 0)
			*set = i;
}

/// OpenCNC (rules 4, E235 12-12, the third cycle's P2 MOVE_EXIT_PARALYZE: R50-59 / R50C-15) rules 4 and GGC_RA3_MOVE_EXIT_PARALYZE_OLD not 1
Bool ra3ExitParalyzeOn()
{
	if (!TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_MOVE_EXIT_PARALYZE_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// (rules 4, E258 12-14, RAM_COLLIDE_FIRE) GGC_RA3_ABILITY=1: the ram's shot, contacts and end in the log (prints only, an existing name)
bool ra3RamLog()
{
	static const bool on = getenv("GGC_RA3_ABILITY") != nullptr && getenv("GGC_RA3_ABILITY")[0] == '1';
	return on;
}

// a status on or off: Red Alert 3's (RA3WeaponStatuses) and the engine's of that name
void setStatus(Object *obj, const AsciiString &status, Bool on)
{
	RA3WeaponStatuses::set(obj, status.str(), on);
	const Int bit = ObjectStatusMaskType::getSingleBitFromName(status.str());
	if (bit >= 0)
		obj->setStatus(MAKE_OBJECT_STATUS_MASK((ObjectStatusTypes)bit), on);
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3MovementAbilityUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate", INI::parseSpecialPowerTemplate, nullptr, offsetof(RA3MovementAbilityUpdateModuleData, m_specialPowerTemplate) },
		{ "Targeted", INI::parseBool, nullptr, offsetof(RA3MovementAbilityUpdateModuleData, m_targeted) },
		{ "Duration", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3MovementAbilityUpdateModuleData, m_duration) },
		{ "BusyDurationOnExit", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3MovementAbilityUpdateModuleData, m_busyOnExit) },
		{ "Conditions", ModelConditionFlags::parseFromINI, nullptr, offsetof(RA3MovementAbilityUpdateModuleData, m_conditions) },
		{ "Status", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3MovementAbilityUpdateModuleData, m_statuses) },
		{ "LocomotorSet", parseLocomotorSet, nullptr, offsetof(RA3MovementAbilityUpdateModuleData, m_locomotorSet) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3MovementAbilityUpdate::RA3MovementAbilityUpdate( Thing *thing, const ModuleData *moduleData )
	: SpecialPowerUpdateModule( thing, moduleData ), m_state(STATE_IDLE), m_target(INVALID_ID), m_stateEnd(0),
	  m_nextOrder(0), m_ordered(FALSE)
{
	m_targetPos.zero();
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3MovementAbilityUpdate::~RA3MovementAbilityUpdate()
{
	ra3Arm(FALSE);	// (rules 4, E258 12-14, RAM_COLLIDE_FIRE) no longer counted
}

//-------------------------------------------------------------------------------------------------
Int RA3MovementAbilityUpdate::s_ra3Rams = 0;	// (rules 4, E258 12-14, RAM_COLLIDE_FIRE)

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E258 12-14, RAM_COLLIDE_FIRE): see the header */
Bool RA3MovementAbilityUpdate::ra3RamCollideFireOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_RAM_COLLIDE_FIRE_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void RA3MovementAbilityUpdate::ra3Arm( Bool on )
{
	if (on == m_ra3Counted)
		return;
	m_ra3Counted = on;
	s_ra3Rams += on ? 1 : -1;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E258 12-14, RAM_COLLIDE_FIRE): see the header */
void RA3MovementAbilityUpdate::ra3OnContact( Object *obj, Object *other )
{
	if (s_ra3Rams <= 0 || obj == nullptr || other == nullptr || obj == other)
		return;
	static const NameKeyType key = NAMEKEY("RA3MovementAbilityUpdate");
	RA3MovementAbilityUpdate *ram = static_cast<RA3MovementAbilityUpdate *>(obj->findUpdateModule(key));
	if (ram != nullptr && ram->m_ra3Counted)
		ram->ra3Contact(other);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E258 12-14, the fourth cycle's no. 8 RAM_COLLIDE_FIRE: WP16; R51-68 = R51C-68-1 / -2, 7C8940 (7C89E9-7C8A34, this the
	module +0x60), E2) a contact with its target while it rams: the first one fires its current weapon straight at it (7C8A1F push -1 /
	6FB720: the current one, the ability's RushAttackWeapon while SPECIALABILITY_ACTIVE (its ObjectStatus, E103's slots); +0x7E true ->
	790F30(the weapon, it, the target) -> 790D80: no weapon state machine, no clip, no range, no CanFireWhileMoving; +0x7E = 0: once); then
	++ its contacts (+0x80), the 4th ends it (> 3 -> 757840, 71FF00, 7B58F0, E1). STAND-IN: the back-off before that end (757840: a point
	back by the data's +0x1E0, E1) not done: it stops where it is; the frozen one's branch (UNDER_FROZEN -> 79EA50(it, 1, 2), the target:
	the end) and the shrunk one's (SHRUNK vs a STRUCTURE) not done */
void RA3MovementAbilityUpdate::ra3Contact( Object *other )
{
	Object *obj = getObject();
	if (m_state != STATE_MOVING || other->getID() != m_target || obj->isEffectivelyDead())
		return;
	if (m_ra3Fire)
	{
		m_ra3Fire = FALSE;
		Weapon *w = obj->getCurrentWeapon();
		if (ra3RamLog())
			fprintf(stderr, "[ra3ability] frame %u %s %u rams %s %u: its first contact, %s fired straight at it (7C8940)\n", TheGameLogic->getFrame(),
				obj->getTemplate()->getName().str(), (unsigned)obj->getID(), other->getTemplate()->getName().str(), (unsigned)other->getID(),
				w != nullptr ? w->getName().str() : "(no weapon)");
		if (w != nullptr && !other->isEffectivelyDead())
			w->ra3FireStraight(obj, obj->getID(), other->getID(), other->getPosition());
	}
	++m_ra3Hits;
	if (ra3RamLog())
		fprintf(stderr, "[ra3ability] frame %u %s %u: contact %d with its target\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
			(unsigned)obj->getID(), (int)m_ra3Hits);
	if (m_ra3Hits > 3)
	{
		if (ra3RamLog())
			fprintf(stderr, "[ra3ability] frame %u %s %u: the ram ends at its 4th contact\n", TheGameLogic->getFrame(),
				obj->getTemplate()->getName().str(), (unsigned)obj->getID());
		endMovement();
	}
}

//-------------------------------------------------------------------------------------------------
/** Its conditions, statuses and locomotor set on (or back off) */
//-------------------------------------------------------------------------------------------------
void RA3MovementAbilityUpdate::apply( Bool on )
{
	const RA3MovementAbilityUpdateModuleData *d = getRA3MovementAbilityUpdateModuleData();
	Object *obj = getObject();
	if (d->m_conditions.any())
	{
		if (on)
			obj->setModelConditionFlags(d->m_conditions);
		else
			obj->clearModelConditionFlags(d->m_conditions);
	}
	for (const AsciiString &st : d->m_statuses)
		setStatus(obj, st, on);
	if (d->m_locomotorSet >= 0)
		if (AIUpdateInterface *ai = obj->getAI())
		{
			ai->chooseLocomotorSet(on ? (LocomotorSetType)d->m_locomotorSet : LOCOMOTORSET_NORMAL);
			ai->ra3WakeUpNow();
		}
}

//-------------------------------------------------------------------------------------------------
/** Its special power: at a unit, a place (a targeted one), or none. It triggers at once. */
//-------------------------------------------------------------------------------------------------
Bool RA3MovementAbilityUpdate::initiateIntentToDoSpecialPower( const SpecialPowerTemplate *specialPowerTemplate,
	const Object *targetObj, const Coord3D *targetPos, const Waypoint *, UnsignedInt )
{
	const RA3MovementAbilityUpdateModuleData *d = getRA3MovementAbilityUpdateModuleData();
	if (!specialPowerTemplate || specialPowerTemplate != d->m_specialPowerTemplate || m_state != STATE_IDLE)
		return FALSE;
	if (d->m_targeted && !targetObj && !targetPos)
		return FALSE;
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	m_target = targetObj ? targetObj->getID() : INVALID_ID;
	m_targetPos = targetObj ? *targetObj->getPosition() : targetPos ? *targetPos : *obj->getPosition();
	m_state = STATE_MOVING;
	m_stateEnd = now + d->m_duration;
	m_nextOrder = now;
	m_ordered = FALSE;
	// OpenCNC (rules 4, E258 12-14, RAM_COLLIDE_FIRE: R51-68, 7C8380 mode 2 keeps the target's ID (+0x78) for 7C8940, E1 + E2) a targeted
	// one at a unit armed for contacts: its one shot to come, no contact yet. GGC_RA3_RAM_COLLIDE_FIRE_OLD=1: none (the HEAD's)
	m_ra3Hits = 0;
	ra3Arm(d->m_targeted && targetObj != nullptr && ra3RamCollideFireOn());
	m_ra3Fire = m_ra3Counted;
	apply(TRUE);
	if (SpecialPowerModuleInterface *spm = obj->getSpecialPowerModule(d->m_specialPowerTemplate))
		spm->markSpecialPowerTriggered(&m_targetPos);
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3MovementAbilityUpdate::endMovement()
{
	const RA3MovementAbilityUpdateModuleData *d = getRA3MovementAbilityUpdateModuleData();
	ra3Arm(FALSE);	// (rules 4, E258 12-14, RAM_COLLIDE_FIRE)
	apply(FALSE);
	if (d->m_targeted)
		if (AIUpdateInterface *ai = getObject()->getAI())
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
	m_target = INVALID_ID;
	m_state = STATE_BUSY;
	m_stateEnd = TheGameLogic->getFrame() + d->m_busyOnExit;
	// OpenCNC (rules 4, E235 12-12, the third cycle's P2 MOVE_EXIT_PARALYZE: R50-59 / R50C-15, the playtest's item 47; 7B58F0, E2:
	// 7B59D5-7B5A6A, the analysis session's check of 7B5A49-7B5A53) after the modifiers, statuses and locomotor set are back (apply), n =
	// BusyDurationOnExit's frames, only when over 0 (7B5A45): PARALYZED till now + n (7AE860(obj, 4, now + n): with it, as every disable,
	// the goal claim where it stands and its powers paused, Object::setDisabledUntil) and the model condition 202 PACKING_TYPE_1 for n
	// frames (734FC0(0xCA, n): the Imperial engineer's pant, JUEngineer_SPCA / JUSegway_PANT). The busy time kept as before (E260 12-14, the
	// 51st round's: R51-58 = R51E-87, 7B58F0 writes no frame to wait for and returns 0x3FFFFFFF: the original has no busy time; ours, inside
	// the PARALYZED n, acts the same: E235-D8 noted, kept). STAND-IN: n
	// our frames of the data's time (the original trunc(seconds x 15 x its rate); the one datum, the engineer's 5 s, 75 both).
	// GGC_RA3_MOVE_EXIT_PARALYZE_OLD=1 (and rules 2 / 3): only busy, as before
	if (d->m_busyOnExit > 0 && ra3ExitParalyzeOn() && !getObject()->isEffectivelyDead())
	{
		const UnsignedInt until = TheGameLogic->getFrame() + d->m_busyOnExit;
		getObject()->setDisabledUntil(DISABLED_PARALYZED, until);
		RA3WeaponStatuses::setTimedCondition(getObject(), MODELCONDITION_PACKING_TYPE_1, until);
	}
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3MovementAbilityUpdate::update()
{
	const RA3MovementAbilityUpdateModuleData *d = getRA3MovementAbilityUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_state == STATE_IDLE)
		return UPDATE_SLEEP_FOREVER;
	if (obj->isEffectivelyDead())
	{
		if (m_state == STATE_MOVING)
			apply(FALSE);
		ra3Arm(FALSE);	// (rules 4, E258 12-14, RAM_COLLIDE_FIRE)
		m_state = STATE_IDLE;
		return UPDATE_SLEEP_FOREVER;
	}
	if (m_state == STATE_MOVING)
	{
		AIUpdateInterface *ai = obj->getAI();
		Bool done = now >= m_stateEnd;
		// OpenCNC (rules 4, E258 12-14, RAM_COLLIDE_FIRE: R51C-68-2, 7C8870: the duration, or its target gone / dead, E1) a ram at a unit ends
		// when its unit is gone or dead (and at its 4th contact, ra3Contact), not where it gets to (below)
		if (!done && m_ra3Counted)
		{
			const Object *t = TheGameLogic->findObjectByID(m_target);
			if (t == nullptr || t->isEffectivelyDead())
				done = TRUE;
		}
		if (!done && d->m_targeted && ai)
		{
			// where to go: the place, or the unit where it is now (while it lives)
			Coord3D goal = m_targetPos;
			if (m_target != INVALID_ID)
				if (const Object *t = TheGameLogic->findObjectByID(m_target))
					if (!t->isEffectivelyDead())
						goal = *t->getPosition();
			const Real dx = goal.x - obj->getPosition()->x, dy = goal.y - obj->getPosition()->y;
			const Real r = obj->getGeometryInfo().getBoundingCircleRadius() + 5.0f;
			const Real mx = goal.x - m_targetPos.x, my = goal.y - m_targetPos.y;
			if (dx * dx + dy * dy <= r * r)
				done = done || !m_ra3Counted;	// there (E258 12-14, RAM_COLLIDE_FIRE: a ram at a unit goes on, its contacts end it)
			else if (!m_ordered || (mx * mx + my * my > 40.0f * 40.0f && now + 2 * LOGICFRAMES_PER_SECOND < m_stateEnd))
			{
				// told once; again only when the unit it goes for has moved, and not near the end (a path asked
				// for then would come after the end and take it on: AIUpdateInterface::doPathfind)
				m_targetPos = goal;
				goal.z = TheTerrainLogic->getGroundHeight(goal.x, goal.y);
				RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_ABILITY, &goal, CMD_FROM_AI);
				m_ordered = TRUE;
				m_nextOrder = now + LOGICFRAMES_PER_SECOND;
			}
			else if (now >= m_nextOrder && !ai->isMoving() && !ai->isWaitingForPath())
				done = TRUE;	// stopped short (blocked)
		}
		if (done)
			endMovement();
		else
			return UPDATE_SLEEP_NONE;
	}
	if (m_state == STATE_BUSY)
	{
		if (now < m_stateEnd)
			return UPDATE_SLEEP(m_stateEnd - now);
		m_state = STATE_IDLE;
	}
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3MovementAbilityUpdate::crc( Xfer *xfer )
{
	SpecialPowerUpdateModule::crc( xfer );
	xfer->xferInt( &m_state );
	xfer->xferUnsignedInt( &m_stateEnd );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the state, the target, when the movement or the busy time ends
	* 2: (rules 4, E258 12-14, RAM_COLLIDE_FIRE) armed for contacts, its shot to come, its contacts; in a rules-4 game's save, the switch on */
//-------------------------------------------------------------------------------------------------
void RA3MovementAbilityUpdate::xfer( Xfer *xfer )
{
	// (rules 4, E258 12-14, RAM_COLLIDE_FIRE) version 2 saved in a rules-4 game with the switch's new way only, read back from any; the
	// HEAD's 1 saved elsewhere (rules 3, GGC_RA3_RAM_COLLIDE_FIRE_OLD=1: the HEAD's save)
	XferVersion currentVersion = (XferVersion)((xfer->getXferMode() == XFER_LOAD || ra3RamCollideFireOn()) ? 2 : 1);
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	SpecialPowerUpdateModule::xfer( xfer );
	xfer->xferInt( &m_state );
	xfer->xferObjectID( &m_target );
	xfer->xferCoord3D( &m_targetPos );
	xfer->xferUnsignedInt( &m_stateEnd );
	xfer->xferUnsignedInt( &m_nextOrder );
	xfer->xferBool( &m_ordered );
	if (version >= 2)
	{
		// (E258, RAM_COLLIDE_FIRE) loaded armed: counted again
		Bool counted = m_ra3Counted;
		xfer->xferBool( &counted );
		xfer->xferBool( &m_ra3Fire );
		xfer->xferInt( &m_ra3Hits );
		if (xfer->getXferMode() == XFER_LOAD)
			ra3Arm(counted);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3MovementAbilityUpdate::loadPostProcess()
{
	SpecialPowerUpdateModule::loadPostProcess();
}
