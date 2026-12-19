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
#include "GameLogic/AI.h"	// OpenCNC (rules 4, E269 12-16, the fifth cycle's no. 5) TheAI->pathfinder (RAM_BOUNCE's landing cell)
#include "GameLogic/Module/PhysicsUpdate.h"	// (E269) PhysicsBehavior::ra3LaunchCurve
#include "GameLogic/PartitionManager.h"	// (E269) isColliding (RAM_CONTACT_PAIR)
#include "GameLogic/RA3PushGame.h"	// (E269) RA3Push::contactBound
#include "GameLogic/WeaponEffect.h"	// (E269) RA3StraightShot (SHOCK_TARGET_GATE)
#include <algorithm>
#include <cmath>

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
		// OpenCNC (rules 4, E269 12-16, RAM_BOUNCE: R52A-9) the importer writes them when the data has them
		{ "CollisionBounceHeight", INI::parseReal, nullptr, offsetof(RA3MovementAbilityUpdateModuleData, m_ra3BounceHeight) },
		{ "CollisionBounceDistance", INI::parseReal, nullptr, offsetof(RA3MovementAbilityUpdateModuleData, m_ra3BounceDistance) },
		{ "CollisionBounceSpeedScalar", INI::parseReal, nullptr, offsetof(RA3MovementAbilityUpdateModuleData, m_ra3BounceSpeedScalar) },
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
/** OpenCNC (rules 4, E269 12-16, the fifth cycle's no. 5 "the King Oni's ram and the bridge parts"): see the header */
std::vector<ObjectID> RA3MovementAbilityUpdate::s_ra3RamIDs;

Bool RA3MovementAbilityUpdate::ra3RamMoveObjectOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_RAM_MOVE_OBJECT_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool RA3MovementAbilityUpdate::ra3RamBounceOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_RAM_BOUNCE_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool RA3MovementAbilityUpdate::ra3RamContactPairOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_RAM_CONTACT_PAIR_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E269 12-16, RAM_MOVE_OBJECT: R52A-5, 7C8380 mode 2 -> 73B320 (AI+0x180 = the target) and 71B320 command 1 with the
	target object, E2) a ram armed for contacts at a living unit, the new way. A STRUCTURE target (7C8380's other branch: 717190 draws a
	contact point, one logic draw, and the move goes to that place, E2) is not done: STAND-IN, the HEAD's move to its place (E269-D4) */
Bool RA3MovementAbilityUpdate::ra3MovesToObject() const
{
	if (!m_ra3Counted || !ra3RamMoveObjectOn())
		return FALSE;
	const Object *t = TheGameLogic->findObjectByID(m_target);
	return t != nullptr && !t->isEffectivelyDead() && !t->isKindOf(KINDOF_STRUCTURE);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E269 12-16, RAM_CONTACT_PAIR; R52A-7: the collision manager 999000 -> 9980E0 tests each pair once a frame by
	6FBE70(other, 2), both shapes carried two frames on along their velocities, E2; t52e's first contacts at 44.8 / 43.7 / 36.5, all
	over 25 + v and up to 25 + 2v, E3) the ram's shape and its target's meet now (the partition's own test), else the contact bound holds
	(RA3Push::contactBound: the shapes swept a step back and ahead, E258-D1's reading, the same STAND-IN). The pair is asked here because
	the partition's cells bring it late or never (D0_result 3-B: a CYLINDER of radius 20 covers its centre cell alone, doCircleFill with
	cellRadius 1; a BOX is sampled from one corner in steps of 20 and stops short of its far edges, doRectFill; cells of 40) */
Bool RA3MovementAbilityUpdate::ra3PairMeets( Object *target )
{
	Object *obj = getObject();
	if (target == nullptr || ThePartitionManager == nullptr)
		return FALSE;
	if (obj->getStatusBits().test( OBJECT_STATUS_NO_COLLISIONS ) || target->getStatusBits().test( OBJECT_STATUS_NO_COLLISIONS ))
		return FALSE;
	if (ThePartitionManager->isColliding( obj, target ))
		return TRUE;
	return RA3Push::contactBound( obj, target );
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E269 12-16, RAM_CONTACT_PAIR): see the header. The IDs copied first: a contact may end a ram (ra3Arm) */
void RA3MovementAbilityUpdate::ra3SweepRams()
{
	if (s_ra3Rams <= 0 || s_ra3RamIDs.empty() || !ra3RamContactPairOn())
		return;
	static const NameKeyType key = NAMEKEY("RA3MovementAbilityUpdate");
	const std::vector<ObjectID> ids = s_ra3RamIDs;
	const UnsignedInt now = TheGameLogic->getFrame();
	for (ObjectID id : ids)
	{
		Object *obj = TheGameLogic->findObjectByID(id);
		if (obj == nullptr || obj->isEffectivelyDead())
			continue;
		RA3MovementAbilityUpdate *ram = static_cast<RA3MovementAbilityUpdate *>(obj->findUpdateModule(key));
		if (ram == nullptr || !ram->m_ra3Counted || ram->m_state != STATE_MOVING || ram->m_ra3ContactFrame == now)
			continue;
		Object *t = TheGameLogic->findObjectByID(ram->m_target);
		if (t == nullptr || t->isEffectivelyDead() || !ram->ra3PairMeets(t))
			continue;
		if (ra3RamLog())
		{
			const Real dx = t->getPosition()->x - obj->getPosition()->x, dy = t->getPosition()->y - obj->getPosition()->y;
			fprintf(stderr, "[ra3ability] frame %u %s %u: its own pair with %u meets at %.1f (not in the partition's contacts this frame)\n", now,
				obj->getTemplate()->getName().str(), (unsigned)id, (unsigned)t->getID(), sqrt((double)(dx * dx + dy * dy)));
		}
		ram->ra3Contact(t);
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E269 12-16, RAM_BOUNCE; R52A-9, 7C8A46-7C8B50, E2) the 4th contact's back-off, before its idle order and the end:
	the landing = its place less its facing x CollisionBounceDistance (+0x1E0, 50), through 691120 (-> 690F20: the nearest cell it may
	stand on, Pathfinder::adjustGoalNearestRA3 without the pick, as the carpet bomber's); 757840(the landing, CollisionBounceHeight
	+0x1DC (20), speed) with speed = clamp(CollisionBounceSpeedScalar +0x1E4 (0.5) x the locomotor's +0x20, 5, 20); the locomotor's +0x20
	is 99999 from its constructor (71514C; another writer at run time: E1, E269-D5), so 20 a frame: the King Oni's 50 in about 3 frames.
	STAND-INs: the landing's height the ground there, or its own height while it is off the ground (a ship; 757840's own z E0); an
	object our ballistic flight does not serve stays where it is (the HEAD's). GGC_RA3_RAM_BOUNCE_OLD=1: none (the HEAD's: it stops
	where it is) */
void RA3MovementAbilityUpdate::ra3Bounce()
{
	if (!ra3RamBounceOn())
		return;
	const RA3MovementAbilityUpdateModuleData *d = getRA3MovementAbilityUpdateModuleData();
	Object *obj = getObject();
	PhysicsBehavior *phys = obj->getPhysics();
	AIUpdateInterface *ai = obj->getAI();
	if (phys == nullptr || ai == nullptr || !PhysicsBehavior::ra3Ballistic(obj) || obj->isEffectivelyDead())
		return;
	const Coord3D here = *obj->getPosition();
	const Real ang = obj->getOrientation();
	Coord3D to = here;
	to.x -= (Real)cos((double)ang) * d->m_ra3BounceDistance;
	to.y -= (Real)sin((double)ang) * d->m_ra3BounceDistance;
	if (TheAI != nullptr && TheAI->pathfinder() != nullptr)
		TheAI->pathfinder()->adjustGoalNearestRA3(obj, ai->getLocomotorSet(), &to, FALSE);
	const Real groundHere = TheTerrainLogic->getGroundHeight(here.x, here.y);
	to.z = here.z - groundHere > 1.0f ? here.z : TheTerrainLogic->getGroundHeight(to.x, to.y);
	Real speed = d->m_ra3BounceSpeedScalar * 99999.0f;
	speed = speed < 5.0f ? 5.0f : (speed > 20.0f ? 20.0f : speed);
	const Bool thrown = phys->ra3LaunchCurve(to, d->m_ra3BounceHeight, speed, nullptr, nullptr);
	if (ra3RamLog())
		fprintf(stderr, "[ra3ability] frame %u %s %u: the 4th contact's back-off (757840): from %.1f %.1f %.1f to %.1f %.1f %.1f, apex %.1f, "
			"speed %.1f%s\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), (unsigned)obj->getID(), here.x, here.y, here.z,
			to.x, to.y, to.z, d->m_ra3BounceHeight, speed, thrown ? "" : " (not thrown: contained)");
}

//-------------------------------------------------------------------------------------------------
void RA3MovementAbilityUpdate::ra3Arm( Bool on )
{
	if (on == m_ra3Counted)
		return;
	m_ra3Counted = on;
	s_ra3Rams += on ? 1 : -1;
	// OpenCNC (rules 4, E269 12-16, RAM_CONTACT_PAIR) the armed rams' objects by ID, for ra3SweepRams (its ID kept: the destructor disarms)
	if (on)
	{
		m_ra3ArmedID = getObject()->getID();
		s_ra3RamIDs.insert(std::lower_bound(s_ra3RamIDs.begin(), s_ra3RamIDs.end(), m_ra3ArmedID), m_ra3ArmedID);
	}
	else
	{
		std::vector<ObjectID>::iterator it = std::find(s_ra3RamIDs.begin(), s_ra3RamIDs.end(), m_ra3ArmedID);
		if (it != s_ra3RamIDs.end())
			s_ra3RamIDs.erase(it);
		m_ra3ArmedID = INVALID_ID;
	}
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
	// OpenCNC (rules 4, E269 12-16, RAM_CONTACT_PAIR: R52A-7, 9980E0: each pair once a frame, E2) one contact with its target a frame,
	// whoever reports it (the partition's contacts, each way, or ra3SweepRams). GGC_RA3_RAM_CONTACT_PAIR_OLD=1: every report, as before
	if (ra3RamContactPairOn())
	{
		if (m_ra3ContactFrame == TheGameLogic->getFrame())
			return;
		m_ra3ContactFrame = TheGameLogic->getFrame();
	}
	if (m_ra3Fire)
	{
		m_ra3Fire = FALSE;
		Weapon *w = obj->getCurrentWeapon();
		if (ra3RamLog())
			fprintf(stderr, "[ra3ability] frame %u %s %u rams %s %u: its first contact, %s fired straight at it (7C8940)\n", TheGameLogic->getFrame(),
				obj->getTemplate()->getName().str(), (unsigned)obj->getID(), other->getTemplate()->getName().str(), (unsigned)other->getID(),
				w != nullptr ? w->getName().str() : "(no weapon)");
		// OpenCNC (rules 4, E269 12-16, SHOCK_TARGET_GATE: R52TC-4, 714170 / 7141CC, E3 + E2) the straight shot's direct target, for
		// WeaponTemplate::applyEffects: an effect that refuses it is not run (while this lives; nothing with the switch =1)
		RA3StraightShot ra3Straight(other->getID());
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
		ra3Bounce();	// OpenCNC (rules 4, E269 12-16, RAM_BOUNCE: R52A-9) thrown back first (757840), then the idle order and the end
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
	// OpenCNC (rules 4, E269 12-16, RAM_MOVE_OBJECT: R52A-10, 7C8870 / 7B58F0 / 7C8B60, E2) the ram's end takes its modifiers, statuses and
	// locomotor set back and clears AI+0x180 (the ignored object); only the 4th contact (and a cancel) give the idle order: at the time's
	// end or its target's death it goes on to where it was going, at its own speed (the original's oddity, r52_result_A 17 no. 3: kept).
	// GGC_RA3_RAM_MOVE_OBJECT_OLD=1: always idle, nothing ignored (the HEAD's)
	const Bool ra3NoIdle = m_ra3EndNoIdle;
	m_ra3EndNoIdle = FALSE;
	if (m_target != INVALID_ID && ra3RamMoveObjectOn())
		if (AIUpdateInterface *ra3Ai = getObject()->getAI())
			if (ra3Ai->getIgnoredObstacleID() == m_target)
				ra3Ai->ignoreObstacle(nullptr);
	if (!ra3NoIdle)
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
		// OpenCNC (rules 4, E269 12-16, the fifth cycle's no. 5: RAM_MOVE_OBJECT; R52A-5 / -8 / -10; D0_result 3-A: the HEAD's move to the
		// place ended 39 short of the Apocalypse, "ign 0") a ram at a unit: 73B320 makes the target the AI's ignored object and 71B320
		// orders the move to the object (command 1 -> state 1; 6114D0: the goal object is the ignored one, so its place as it is, 61150F,
		// E2: RA3CreatePathState's rule, not adjusted). Ignored both ways by the physics' collide (7B78D0: other == AI+0x180 -> return;
		// ours also keeps the target's own response off: Generals' rule, STAND-IN). No "there" and no "stopped short: over" (7C8870 has
		// neither): its contacts, its time or its target's death end it. STAND-IN: ordered again when the target has moved over 40 from
		// where the last order saw it, not in the last 2 s (the HEAD's rule; state 1's own following of a moving goal object not read).
		// GGC_RA3_RAM_MOVE_OBJECT_OLD=1: the move to the place (below, the HEAD's)
		const Bool ra3ToObject = !done && ai != nullptr && ra3MovesToObject();
		if (ra3ToObject)
		{
			Object *t = TheGameLogic->findObjectByID(m_target);
			const Real mx = t->getPosition()->x - m_targetPos.x, my = t->getPosition()->y - m_targetPos.y;
			if (!m_ordered || (mx * mx + my * my > 40.0f * 40.0f && now + 2 * LOGICFRAMES_PER_SECOND < m_stateEnd))
			{
				m_targetPos = *t->getPosition();
				ai->ignoreObstacle(t);
				RA3Orders::aiMoveToObject(ai, RA3Orders::ORIGIN_ABILITY, t, CMD_FROM_AI);
				m_ordered = TRUE;
				if (ra3RamLog())
					fprintf(stderr, "[ra3ability] frame %u %s %u: the ram moves to the object %s %u at %.1f %.1f, ignored (7C8380 mode 2)\n", now,
						obj->getTemplate()->getName().str(), (unsigned)obj->getID(), t->getTemplate()->getName().str(), (unsigned)t->getID(),
						m_targetPos.x, m_targetPos.y);
			}
		}
		if (!ra3ToObject)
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
		// OpenCNC (rules 4, E269 12-16, RAM_MOVE_OBJECT: R52A-10) a ram at an object ended here (its time, its target gone or dead; the
		// HEAD's "stopped short" for a STRUCTURE target): no idle order (endMovement)
		if (done && m_ra3Counted && ra3RamMoveObjectOn())
			m_ra3EndNoIdle = TRUE;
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
