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

#include "PreRTS.h"

#include "GameLogic/Module/RA3SuckUpObjectsUpdate.h"
#include "Common/SageGame.h"
#include "GameLogic/Module/RA3StoreTemplateIDBehavior.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include <cmath>
#include <cstdio>	// CustomSageEngine (rules 4, E203 12-07, 8c BOMBARD_DRAW) its [drawenter] log
#include <set>
#include "WWMath/DetMath.h"	// CustomSageEngine (M1): the logic's transcendental functions
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "Common/GlobalData.h"	// CustomSageEngine (rules 4, E146 12-04) the curve's switch
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3ShapeTest.h"	// CustomSageEngine (rules 4, E212 12-08, 9-5) the chooser's SPHERE
#include "Common/StateMachine.h"	// CustomSageEngine (rules 4, E224 12-11, L1 SQUEEZE_KILL) the victim's machine reset when it is let go
#include "Common/ThingFactory.h"	// (E224) the arm objects
#include "GameLogic/Locomotor.h"	// (E224) the pull's speed factor
#include <algorithm>	// (E224) the waiting list's sort
#include "Common/Player.h"	// CustomSageEngine (rules 4, E241 12-13, BOMBARD_PLAYER_STORE) the player's store
#include "Common/RA3Player.h"
#include "Common/GameState.h"	// CustomSageEngine (rules 4, E257 12-14, STORE_CONSUME) no store taken while a save is loaded
#include "GameLogic/Module/RA3AttachUpdate.h"

namespace
{
void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

Real groundUnder(const Coord3D &p)
{
	return TheTerrainLogic->getGroundHeight(p.x, p.y);
}

Bool hasHeld(const std::vector<ObjectID> &v, ObjectID id)
{
	for (ObjectID h : v)
		if (h == id)
			return TRUE;
	return FALSE;
}

/// CustomSageEngine (rules 4, E236 12-12, the third cycle's L5 9-4 HEIGHT_DIE_AFTER_STEP: t50e G / BB = R50T-8 / R50T-9, E3) rules 4 and
/// CSE_RA3_HEIGHT_DIE_AFTER_STEP_OLD not 1 (asked only under HEIGHT_DIE's descent)
Bool ra3HdAfterStepOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_HEIGHT_DIE_AFTER_STEP_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// CustomSageEngine (rules 4, E236 12-12, L5 9-4 HEIGHT_DIE_TOP: R50-20 (1) = R50D-45, 985C70 E1) rules 4 and CSE_RA3_HEIGHT_DIE_TOP_OLD not 1 (asked
/// only under HEIGHT_DIE)
Bool ra3HdTopOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_HEIGHT_DIE_TOP_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// CustomSageEngine (rules 4, E236 12-12, L5 9-4 HEIGHT_DIE_CIRCLE: R50-20 (1) = R50D-45, E2) rules 4 and CSE_RA3_HEIGHT_DIE_CIRCLE_OLD not 1 (asked
/// only under HEIGHT_DIE)
Bool ra3HdCircleOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_HEIGHT_DIE_CIRCLE_OLD");
	return !(old != nullptr && old[0] == '1');
}
} // namespace

static Bool ra3PlayerStoreOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_BOMBARD_PLAYER_STORE_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (E241, BOMBARD_PLAYER_STORE: 6E48D0 / 6F7450, E2) the player whose store an object's module uses: its player (+0x418) when his spell
/// book object (845C50) is there and its template has a StoreTemplateIDBehavior (ThingTemplate::hasRA3StoreTemplateID, the importer's
/// RA3StoreTemplateID: Red Alert 3's PlayerSpellBook); else none (the original: no such interface)
static Player *ra3StoreOwner(const Object *obj)
{
	Player *p = obj->getControllingPlayer();
	const Object *book = p != nullptr && RA3Player::of(p)->getRA3SpellBook() != INVALID_ID ? TheGameLogic->findObjectByID(RA3Player::of(p)->getRA3SpellBook()) : nullptr;
	return book != nullptr && RA3StoreTemplateIDBehavior::of(book) != nullptr ? p : nullptr;
}

/// (E241, BOMBARD_PLAYER_STORE: 759260, E2) the sucked object's template into the store of the satellite's player, before it dies there;
/// a player without a store: nothing
static void ra3StoreSucked(const Object *satellite, const Object *victim)
{
	Player *p = ra3PlayerStoreOn() ? ra3StoreOwner(satellite) : nullptr;
	if (p == nullptr)
		return;
	RA3Player::of(p)->ra3StorePush(victim->getTemplate()->getName());
	if (getenv("CSE_RA3_DRAW_ENTER_LOG") != nullptr && getenv("CSE_RA3_DRAW_ENTER_LOG")[0] == '1')
		fprintf(stderr, "[drawenter] f%u %u %s: store of player %d takes %s (%u now)\n", TheGameLogic->getFrame(), (unsigned)satellite->getID(),
			satellite->getTemplate()->getName().str(), (int)p->getPlayerIndex(), victim->getTemplate()->getName().str(), RA3Player::of(p)->ra3StoreCount());
}

/// CustomSageEngine (rules 4, E257 12-14, the fourth cycle's no. 7 SUCK_DESTROY: R51-83 = R51E-70, 759260 75931F..75934A call 4EE150, E2 + E1;
/// DEFERRED E241-D5) a Red Alert 3 game of rules 4 with CSE_RA3_SUCK_DESTROY_OLD not 1: what the magnetic satellite lifts to DeathHeight is
/// destroyed (ra3SuckDone), not killed. =1: kill(), as before
static Bool ra3SuckDestroyOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_SUCK_DESTROY_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (E257, SUCK_DESTROY) 759260 after the store's push (ra3StoreSucked): each object of its +0x4B8 list destroyed (4EE150), then the object
/// itself (4EE150), never 79EA50: no damage, no death (its die modules: no husk, no death FX / OCL / weapon, no EVA; no score, no
/// experience to anyone), only its modules' deletion (our destroyObject: a container's riders go with it, OpenContain::onDelete; E274 12-18,
/// R52-20, 767AD0 across 9 container vtables, E2: riders ejected and destroyed via 4EE150 in the same frame, and +0x4B8 confirmed as the
/// single-level attached list -- E257-D3 promoted final). =1: o->kill(), as before
static void ra3SuckDone(Object *o)
{
	if (!ra3SuckDestroyOn())
	{
		o->kill();
		return;
	}
	std::vector<Object *> attached;
	for (Object *a = TheGameLogic->getFirstObject(); a != nullptr; a = a->getNextObject())
		if (const RA3AttachUpdate *at = RA3AttachUpdate::of(a))
			if (a != o && at->getParentID() == o->getID())
				attached.push_back(a);
	if (getenv("CSE_RA3_DRAW_ENTER_LOG") != nullptr && getenv("CSE_RA3_DRAW_ENTER_LOG")[0] == '1')
		fprintf(stderr, "[drawenter] f%u %u %s: lifted to its death height: destroyed (759260), %u attached with it\n", TheGameLogic->getFrame(),
			(unsigned)o->getID(), o->getTemplate()->getName().str(), (unsigned)attached.size());
	for (Object *a : attached)
		TheGameLogic->destroyObject(a);
	TheGameLogic->destroyObject(o);
}


// ================================================================================================
// RA3SuckUpObjectsUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3SuckUpObjectsUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "InitialDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SuckUpObjectsUpdateModuleData, m_initialDelay) },
		{ "Duration", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SuckUpObjectsUpdateModuleData, m_duration) },
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3SuckUpObjectsUpdateModuleData, m_radius) },
		{ "DeathHeight", INI::parseReal, nullptr, offsetof(RA3SuckUpObjectsUpdateModuleData, m_deathHeight) },
		{ "LiftVelocity", INI::parseReal, nullptr, offsetof(RA3SuckUpObjectsUpdateModuleData, m_liftVelocity) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3SuckUpObjectsUpdateModuleData, m_filter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
static Bool ra3SuckStepsOn();

RA3SuckUpObjectsUpdate::RA3SuckUpObjectsUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	const RA3SuckUpObjectsUpdateModuleData *d = getRA3SuckUpObjectsUpdateModuleData();
	m_start = TheGameLogic->getFrame() + d->m_initialDelay;
	m_end = m_start + d->m_duration;
	// (711190: +56 is this frame; 7D7450: Duration cut to whole seconds, counted from there, E1 + E2) it takes for InitialDelay less than Duration
	if (ra3SuckStepsOn() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_SUCK_WINDOW_OLD")))
		m_end = TheGameLogic->getFrame() + d->m_duration / LOGICFRAMES_PER_SECOND * LOGICFRAMES_PER_SECOND;
	setWakeFrame(getObject(), d->m_initialDelay ? UPDATE_SLEEP(d->m_initialDelay) : UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3SuckUpObjectsUpdate::~RA3SuckUpObjectsUpdate()
{
}

//-------------------------------------------------------------------------------------------------
/// (7CF340) what it lifts is in FREEFALL, not HELD, till it lands (7BA340) or is let go
static void suckHold(Object *o)
{
	if (!RA3PhysicsBehavior::ra3NewUpdate())
		o->setDisabled(DISABLED_HELD);
}
static void suckFall(Object *o)
{
	if (RA3PhysicsBehavior::ra3NewUpdate())
		o->setDisabled(DISABLED_FREEFALL);
}
static void suckLetGo(Object *o)
{
	o->clearDisabled(DISABLED_HELD);
	if (RA3PhysicsBehavior::ra3NewUpdate())
		o->clearDisabled(DISABLED_FREEFALL);
}

//-------------------------------------------------------------------------------------------------
void RA3SuckUpObjectsUpdate::release()
{
	for (ObjectID id : m_held)
		if (Object *o = TheGameLogic->findObjectByID(id))
		{
			// (P2) on along its curve; let go where it lands
			RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of(o);
			if (physics && physics->ra3InFlight() && !o->isEffectivelyDead())
			{
				physics->ra3SetReleaseHeldOnLand();
				continue;
			}
			suckLetGo(o);
			RA3WeaponStatuses::set(o, "LIFTED_INTO_AIR", FALSE);
			if (!o->isEffectivelyDead())
			{
				Coord3D pos = *o->getPosition();
				pos.z = groundUnder(pos);
				o->setPosition(&pos);
			}
		}
	m_held.clear();
}

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_SUCK_STEPS_OLD=1: all let go when its time is over, taken by their bounding circles, as before
static Bool ra3SuckStepsOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SUCK_STEPS_OLD");
	return RA3PhysicsBehavior::ra3NewUpdate() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

/// the ground, or a bridge over it, under a point however high
static Real highestUnder(const Coord3D &p)
{
	Coord3D sky = p;
	sky.z = 10000.0f;
	return TheTerrainLogic->getLayerHeight(p.x, p.y, TheTerrainLogic->getHighestLayerForDestination(&sky), nullptr, true);
}

/** (7CF340 E2, 759360 E1) whatever it was disabled by is over; it is SUCKED_UP_HIGH, an AIRBORNE_TARGET and falls freely, and its physics takes it,
	tumbling, along a curve to the satellite's place with its top 1.25 DeathHeight up. CSE_RA3_SUCK_STATUS_OLD=1: LIFTED_INTO_AIR, which only
	what Yuriko holds is (7CD840) */
void RA3SuckUpObjectsUpdate::take(Object *victim)
{
	const RA3SuckUpObjectsUpdateModuleData *d = getRA3SuckUpObjectsUpdateModuleData();
	m_held.push_back(victim->getID());
	for (Int type = 0; type < DISABLED_COUNT; ++type)
		if (victim->isDisabledByType((DisabledType)type))
			victim->clearDisabled((DisabledType)type);
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SUCK_STATUS_OLD");
	if (old != nullptr && old[0] == '1')
		RA3WeaponStatuses::set(victim, "LIFTED_INTO_AIR", TRUE);
	else
	{
		victim->setModelConditionState(MODELCONDITION_SUCKED_UP_HIGH);
		victim->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_AIRBORNE_TARGET));
		RA3WeaponStatuses::setByEngine(victim, "AIRBORNE_TARGET", TRUE);
	}
	victim->setDisabled(DISABLED_FREEFALL);
	if (RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of(victim))
	{
		const Coord3D to = *getObject()->getPosition();
		if (RA3PhysicsBehavior::ra3Own(CSE_LOGIC_ENV("CSE_RA3_THROWN_STUNNED_OLD")))	// (757950: it lies where it comes down) =1: not stunned
			physics->setStunned(TRUE);
		physics->ra3SetTumble(TRUE);
		physics->ra3LaunchCurve(to, highestUnder(to) + 1.25f * d->m_deathHeight, d->m_liftVelocity);
	}
}

/** (7D7450 E1) for Duration it takes who comes within Radius, centre to centre; after that it takes nobody new, but goes on with those it
	has: one that is DeathHeight over what is under it is stored and gone */
UpdateSleepTime RA3SuckUpObjectsUpdate::liftStep()
{
	const RA3SuckUpObjectsUpdateModuleData *d = getRA3SuckUpObjectsUpdateModuleData();
	Object *obj = getObject();
	if (TheGameLogic->getFrame() < m_end)
	{
		// (7D753A: the nearest first)
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_radius, FROM_CENTER_2D, nullptr,
			RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_SUCK_WINDOW_OLD")) ? ITER_SORTED_NEAR_TO_FAR : ITER_FASTEST);
		MemoryPoolObjectHolder hold(iter);
		for (Object *close = iter->first(); close != nullptr; close = iter->next())
			if (close != obj && !close->isEffectivelyDead() && close->isOffMap() == obj->isOffMap() && d->m_filter.matches(close, obj) &&
				!hasHeld(m_held, close->getID()))
				take(close);
	}
	const std::vector<ObjectID> held = m_held;
	for (const ObjectID id : held)
	{
		Object *up = TheGameLogic->findObjectByID(id);
		if (up == nullptr || up->isEffectivelyDead())
			continue;
		const Coord3D at = *up->getPosition();
		if (at.z < highestUnder(at) + d->m_deathHeight)
			continue;
		m_held.erase(std::remove(m_held.begin(), m_held.end(), id), m_held.end());
		ra3StoreSucked(obj, up);
		ra3SuckDone(up);
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SuckUpObjectsUpdate::update()
{
	const RA3SuckUpObjectsUpdateModuleData *d = getRA3SuckUpObjectsUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_start)
		return UPDATE_SLEEP(m_start - now);
	if (ra3SuckStepsOn())
		return liftStep();
	if (obj->isEffectivelyDead() || now >= m_end)
	{
		release();
		return UPDATE_SLEEP_FOREVER;
	}
	// what comes within its reach is taken
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_radius, FROM_BOUNDINGSPHERE_2D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (o == obj || o->isEffectivelyDead() || hasHeld(m_held, o->getID()) || !d->m_filter.matches(o, obj))
			continue;
		m_held.push_back(o->getID());
		suckHold(o);
		RA3WeaponStatuses::set(o, "LIFTED_INTO_AIR", TRUE);
		if (AIUpdateInterface *ai = o->getAI())
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_POWER, CMD_FROM_AI);
		suckFall(o);	// (after its order: a disabled one keeps it for later)
		// (P2, 759360) along a curve to where the satellite is, tumbling: the apex the ground there (asked from above)
		// plus 1.25 DeathHeight (the ground's height taken as a height, as the original), LiftVelocity a sample
		RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of(o);
		if (physics && RA3PhysicsBehavior::ra3Ballistic(o))
		{
			const Coord3D at = *obj->getPosition();
			Coord3D above = at;
			above.z = 10000.0f;
			const Real ground = TheTerrainLogic->getLayerHeight(at.x, at.y, TheTerrainLogic->getHighestLayerForDestination(&above),
				nullptr, true);
			physics->ra3SetTumble(TRUE);
			physics->ra3LaunchCurve(at, ground + 1.25f * d->m_deathHeight, d->m_liftVelocity, nullptr, nullptr);
		}
	}
	// up, so as to be at DeathHeight when it ends; there it dies
	const UnsignedInt left = m_end > now ? m_end - now : 1;
	for (size_t i = 0; i < m_held.size();)
	{
		Object *o = TheGameLogic->findObjectByID(m_held[i]);
		if (!o || o->isEffectivelyDead())
		{
			if (o)
			{
				suckLetGo(o);
				RA3WeaponStatuses::set(o, "LIFTED_INTO_AIR", FALSE);
			}
			m_held.erase(m_held.begin() + i);
			continue;
		}
		Coord3D pos = *o->getPosition();
		const Real top = groundUnder(pos) + d->m_deathHeight;
		RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of(o);
		if (physics && RA3PhysicsBehavior::ra3Ballistic(o))
		{
			// (P2) its physics flies it; at DeathHeight it dies. Landed (the satellite's place reached): let go
			if (pos.z >= top)
			{
				ra3StoreSucked(obj, o);	// CustomSageEngine (rules 4, E241 12-13, BOMBARD_PLAYER_STORE: 759260, E2) into its player's store
				ra3SuckDone(o);	// CustomSageEngine (rules 4, E257 12-14, SUCK_DESTROY: 759260, E2) destroyed, not killed; =1: o->kill()
				m_held.erase(m_held.begin() + i);
				continue;
			}
			if (!physics->ra3InFlight())
			{
				suckLetGo(o);
				RA3WeaponStatuses::set(o, "LIFTED_INTO_AIR", FALSE);
				m_held.erase(m_held.begin() + i);
				continue;
			}
			++i;
			continue;
		}
		pos.z += (top - pos.z) / (Real)left;
		o->setPosition(&pos);
		if (pos.z >= top - 1.0f)
		{
			ra3StoreSucked(obj, o);	// CustomSageEngine (rules 4, E241 12-13, BOMBARD_PLAYER_STORE: 759260, E2) into its player's store
			ra3SuckDone(o);	// CustomSageEngine (rules 4, E257 12-14, SUCK_DESTROY: 759260, E2) destroyed, not killed; =1: o->kill()
			m_held.erase(m_held.begin() + i);
			continue;
		}
		++i;
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/** (7753E0, 759260, E1 + E2) its destructor: each living one it still has is destroyed with what is attached to it, as one that is high enough, but goes
	* into no store (+36 is none by then). CSE_RA3_SUCK_END_OLD=1: they fly on and are let go as they land, as before */
void RA3SuckUpObjectsUpdate::onDelete()
{
	if (ra3SuckStepsOn() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_SUCK_END_OLD")))
	{
		std::vector<ObjectID> held;
		held.swap(m_held);
		for (const ObjectID id : held)
			if (Object *up = TheGameLogic->findObjectByID(id))
				if (!up->isEffectivelyDead())
					ra3SuckDone(up);
	}
	release();
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3SuckUpObjectsUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3SuckUpObjectsUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferUnsignedInt( &m_start );
	xfer->xferUnsignedInt( &m_end );
	UnsignedShort n = (UnsignedShort)m_held.size();
	xfer->xferUnsignedShort( &n );
	if (xfer->getXferMode() == XFER_LOAD)
		m_held.resize(n);
	for (ObjectID &id : m_held)
		xfer->xferObjectID( &id );
}

//-------------------------------------------------------------------------------------------------
void RA3SuckUpObjectsUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

