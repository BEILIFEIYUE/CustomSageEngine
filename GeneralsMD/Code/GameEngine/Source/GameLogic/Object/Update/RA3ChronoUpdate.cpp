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

#include "GameLogic/Module/RA3ChronoUpdate.h"
#include "GameLogic/Module/SageChronoSpecialPower.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CC3Horde.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include <algorithm>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "Common/GlobalData.h"	// OpenCNC (rules 4, E146 12-04) the chrono package
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "Common/SageAssetManager.h"	// OpenCNC (E260 12-14, RIFT_SHADER) the ShaderOverride by name
#include "GameClient/RA3DrawableExtension.h"

namespace
{
const char *const ChronoModeNames[] = {"STORE", "TELEPORT", nullptr};
const char *const TelefragNames[] = {"NONE", "HEALTH_SUBTRACTION", "INSTANT_DEATH_TELEPORTER_ONLY", "SWAP", nullptr};

/// GGC_RA3_ABILITY=1: what arrives and what it lands on, in the log
bool logArrivals()
{
	static const bool on = getenv("GGC_RA3_ABILITY") && getenv("GGC_RA3_ABILITY")[0] == '1';
	return on;
}

/// OpenCNC (rules 4, E238 12-12, the third cycle's group 2 no. 11 L5b RIFT_CRUSH: t50a r-b = r50_t50a_result_C 6-3 / 6-4 (R50TC-16), E2:
/// 7D4740's damage info (BE9508) +0x1C = 1 CRUSH, +0x34 = 2 CRUSHED (7D4DC7 / 7D4DD2); E3: dt = 1 on the three rifts) under the chrono's
/// time (PP_CHRONOTIME) the HEALTH_SUBTRACTION telefrag's two hits are CRUSH / CRUSHED, as ra3Kill's: the armor counts them (the data's
/// CRUSH 100 %, but MechaKingArmor 0 %, a frozen unit's CryoBeamFrozenArmor 90000 %, the side / rear scalars), the death modules see
/// CRUSHED. The amounts as before (each side's health taken before either hit: E3). GGC_RA3_RIFT_CRUSH_OLD=1: UNRESISTABLE / NORMAL
/// (R6.8 (3)) damage nothing resists, from `by`
void hurt(Object *victim, const Object *by, Real amount)
{
	if (amount <= 0.0f || victim->isEffectivelyDead())
		return;
	DamageInfo di;
	const char *crushOld = GGC_LOGIC_ENV("GGC_RA3_RIFT_CRUSH_OLD");	// (E238 RIFT_CRUSH)
	const Bool crush = SageChronoSpecialPower::ra3TimeOn() && !(crushOld != nullptr && crushOld[0] == '1');
	di.in.m_damageType = crush ? DAMAGE_CRUSH : DAMAGE_UNRESISTABLE;
	di.in.m_deathType = crush ? DEATH_CRUSHED : DEATH_NORMAL;
	di.in.m_sourceID = by ? by->getID() : INVALID_ID;
	di.in.m_amount = amount;
	victim->attemptDamage(&di);
}

void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

/// OpenCNC (rules 4, E146 12-04) a Red Alert 3 game of rules 4, the switch (its value: GGC_LOGIC_ENV) not 1
Bool ra3ChronoSwitch(const char *v)
{
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (rules 4, E146 12-04: 7D4740 / 6F3F00) where it stands: the water's top there, else the ground
Real ra3SurfaceZ(const Coord3D &p)
{
	Real water = 0.0f, ground = 0.0f;
	if (TheTerrainLogic->isUnderwater(p.x, p.y, &water, &ground))
		return water;
	return TheTerrainLogic->getGroundHeight(p.x, p.y);
}

/// (rules 4, E146 12-04: 79EA50(victim, 1, 2, its owner), the chrono's death at once) CRUSH / CRUSHED from `by`, its whole health,
/// killed whatever (the kill flag)
void ra3Kill(Object *victim, const Object *by)
{
	BodyModuleInterface *body = victim->getBodyModule();
	if (!body || victim->isEffectivelyDead())
		return;
	DamageInfo di;
	di.in.m_damageType = DAMAGE_CRUSH;
	di.in.m_deathType = DEATH_CRUSHED;
	di.in.m_sourceID = by ? by->getID() : INVALID_ID;
	di.in.m_amount = body->getMaxHealth();
	di.in.m_kill = TRUE;
	victim->attemptDamage(&di);
}
} // namespace

// ================================================================================================
// RA3ChronoUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
RA3ChronoUpdate::RA3ChronoUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3ChronoUpdate::~RA3ChronoUpdate()
{
}

//-------------------------------------------------------------------------------------------------
RA3ChronoUpdate *RA3ChronoUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3ChronoUpdate");
	return obj ? static_cast<RA3ChronoUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
/** Out of time: hidden, held, not to be targeted, chosen, bumped into or hurt */
//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::setOutOfTime(Object *o, Bool on)
{
	o->setStatus(MAKE_OBJECT_STATUS_MASK3(OBJECT_STATUS_MASKED, OBJECT_STATUS_UNSELECTABLE, OBJECT_STATUS_NO_COLLISIONS), on);
	if (on)
	{
		o->setDisabled(DISABLED_HELD);
		TheGameLogic->deselectObject(o, PLAYERMASK_ALL, TRUE);
		if (AIUpdateInterface *ai = o->getAI())
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
	}
	else
		o->clearDisabled(DISABLED_HELD);
	if (Drawable *draw = o->getDrawable())
		draw->setDrawableHidden(on);
}

//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::startRift(const std::vector<ObjectID> &ids, UnsignedInt delay, UnsignedInt duration, const SageChronoSpecialPower *by)
{
	Job j;
	j.kind = RIFT_LEAVE;
	j.link = by ? by->linkID() : 0;
	j.mode = by ? by->mode() : 0;
	j.frame = TheGameLogic->getFrame() + delay;
	j.duration = duration;
	j.ids = ids;
	j.to.zero();
	m_jobs.push_back(j);
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::startSwap(ObjectID a, ObjectID b, UnsignedInt delay, const SageChronoSpecialPower *by)
{
	Job j;
	j.kind = SWAP;
	j.link = by ? by->linkID() : 0;
	j.mode = by ? by->mode() : 0;
	j.frame = TheGameLogic->getFrame() + delay;
	j.ids.push_back(a);
	j.ids.push_back(b);
	j.to.zero();
	m_jobs.push_back(j);
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::startMove(ObjectID a, const Coord3D &to, UnsignedInt delay, const SageChronoSpecialPower *by)
{
	Job j;
	j.kind = MOVE;
	j.link = by ? by->linkID() : 0;
	j.mode = by ? by->mode() : 0;
	j.frame = TheGameLogic->getFrame() + delay;
	j.ids.push_back(a);
	j.to = to;
	m_jobs.push_back(j);
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ChronoUpdate::update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	// OpenCNC (rules 4, E146 12-04, r45 2.2: 4F81F0, the zero mask) the original's teleports wait a frame while its object is disabled
	const Bool ra3Held = getObject()->isDisabled();
	m_ra3InUpdate = TRUE;
	std::vector<Job> later;
	// (R6.8 (3)) what arrives now, together by the power that sends it (and whether sent or back from out of time)
	struct Arrival
	{
		Int link;
		Int mode;
		Bool sent;
		std::vector<ObjectID> ids;
	};
	std::vector<Arrival> arrivals;
	auto arrive = [&](const Job &job, Bool sent, ObjectID id)
	{
		for (Arrival &a : arrivals)
			if (a.link == job.link && a.mode == job.mode && a.sent == sent)
			{
				a.ids.push_back(id);
				return;
			}
		Arrival a;
		a.link = job.link;
		a.mode = job.mode;
		a.sent = sent;
		a.ids.push_back(id);
		arrivals.push_back(a);
	};
	for (size_t i = 0; i < m_jobs.size(); ++i)
	{
		Job j = m_jobs[i];
		if (now < j.frame)
		{
			later.push_back(j);
			continue;
		}
		// OpenCNC (rules 4, E146 12-04, r45 2.2) the original's teleport: its first wake (7D4ED0), its second (7D4740)
		if (j.kind == RA3_TELEPORT)
		{
			if (ra3Held)
				j.frame = now + 1;
			else if (j.stage == 0)
			{
				if (!ra3FirstWake(j, now))
					continue;
			}
			else
			{
				ra3SecondWake(j);
				continue;
			}
			later.push_back(j);
			continue;
		}
		if (j.kind == RIFT_LEAVE)
		{
			// out of time, unhurt, till they come back where they were
			Job back = j;
			back.kind = RIFT_RETURN;
			back.frame = now + j.duration;
			back.ids.clear();
			for (ObjectID id : j.ids)
			{
				Object *o = TheGameLogic->findObjectByID(id);
				if (!o || o->isEffectivelyDead())
					continue;
				BodyModuleInterface *body = o->getBodyModule();
				back.ids.push_back(id);
				back.wasIndestructible.push_back(body ? body->isIndestructible() : FALSE);
				if (body)
					body->setIndestructible(TRUE);
				setOutOfTime(o, TRUE);
			}
			if (!back.ids.empty())
				later.push_back(back);
		}
		else if (j.kind == RIFT_RETURN)
		{
			for (size_t k = 0; k < j.ids.size(); ++k)
			{
				Object *o = TheGameLogic->findObjectByID(j.ids[k]);
				if (!o)
					continue;
				setOutOfTime(o, FALSE);
				if (BodyModuleInterface *body = o->getBodyModule())
					body->setIndestructible(k < j.wasIndestructible.size() ? j.wasIndestructible[k] : FALSE);
				arrive(j, FALSE, j.ids[k]);
			}
		}
		else if (j.kind == SWAP && j.ids.size() == 2)
		{
			Object *a = TheGameLogic->findObjectByID(j.ids[0]);
			Object *b = TheGameLogic->findObjectByID(j.ids[1]);
			if (a && b && !a->isEffectivelyDead() && !b->isEffectivelyDead())
			{
				const Coord3D pa = *a->getPosition(), pb = *b->getPosition();
				a->setPosition(&pb);
				b->setPosition(&pa);
				if (AIUpdateInterface *ai = a->getAI())
					RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
				if (AIUpdateInterface *ai = b->getAI())
					RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
			}
		}
		else if (j.kind == MOVE && !j.ids.empty())
		{
			Object *a = TheGameLogic->findObjectByID(j.ids[0]);
			if (a && !a->isEffectivelyDead())
			{
				Coord3D to = j.to;
				to.z = TheTerrainLogic->getGroundHeight(to.x, to.y);
				a->setPosition(&to);
				if (AIUpdateInterface *ai = a->getAI())
					RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
				// (multi-game 1.3.17b) a squad: its members there too, in formation
				if (CC3HordeContain *squad = CC3HordeContain::of(a))
					squad->membersTeleport(to, a->getOrientation());
				arrive(j, TRUE, j.ids[0]);
			}
		}
	}
	m_jobs.swap(later);
	for (const Arrival &a : arrivals)
		arrived(a.ids, a.link, a.mode, a.sent);
	// OpenCNC (rules 4, E146 12-04, r45 2.1 / spec D) the stores' markers kept on their objects (killed when theirs are gone) each frame
	// while there are any (SageChronoSpecialPower::ra3TendMarkers; none unless GGC_RA3_PP_CHRONOMARKER_OLD is not 1)
	Bool tend = FALSE;
	if (SageChronoSpecialPower::ra3MarkerOn())
	{
		static const NameKeyType powerKey = NAMEKEY("SageChronoSpecialPower");
		for (BehaviorModule **m = getObject()->getBehaviorModules(); *m; ++m)
			if ((*m)->getModuleNameKey() == powerKey && static_cast<SageChronoSpecialPower *>(*m)->ra3TendMarkers())
				tend = TRUE;
	}
	m_ra3InUpdate = FALSE;
	if (m_jobs.empty())
		return tend ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER;
	UnsignedInt next = m_jobs.front().frame;
	for (const Job &j : m_jobs)
		if (j.frame < next)
			next = j.frame;
	return next > now && !tend ? UPDATE_SLEEP(next - now) : UPDATE_SLEEP_NONE;	// (rules 4, E146 12-04: tend)
}

//-------------------------------------------------------------------------------------------------
/** (R6.8 (3)) What arrived together (sent there, or back from out of time) and what is there: what the power's
	* InstaKillFilter takes dies on the way (sent); on something its CollidesWith takes (not one that came with it), by its
	* Telefrag: what arrives dies, or each loses as much health as the other had */
//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::arrived(const std::vector<ObjectID> &ids, Int link, Int mode, Bool sent)
{
	const SageChronoSpecialPower *by = SageChronoSpecialPower::find(getObject(), link, mode);
	if (!by)
		return;
	const RA3ChronoSpecialPowerModuleData *d = by->data();
	if (sent && d->m_instaKill.isSet())
		for (ObjectID id : ids)
		{
			Object *o = TheGameLogic->findObjectByID(id);
			if (o && !o->isEffectivelyDead() && d->m_instaKill.matches(o, getObject()))
			{
				if (logArrivals())
					fprintf(stderr, "[ra3chrono] frame %u %s %u dies on the way\n", TheGameLogic->getFrame(),
					        o->getTemplate()->getName().str(), (unsigned)o->getID());
				o->kill();
			}
		}
	if ((d->m_telefrag != RA3_TELEFRAG_HEALTH_SUBTRACTION && d->m_telefrag != RA3_TELEFRAG_INSTANT_DEATH_TELEPORTER_ONLY) ||
	    !d->m_collidesWith.isSet())
		return;
	for (ObjectID id : ids)
	{
		Object *a = TheGameLogic->findObjectByID(id);
		if (!a || a->isEffectivelyDead())
			continue;
		const Real reach = a->getGeometryInfo().getBoundingCircleRadius() + 250.0f;
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(a->getPosition(), reach, FROM_CENTER_2D, nullptr, ITER_SORTED_NEAR_TO_FAR);
		MemoryPoolObjectHolder hold(iter);
		for (Object *b = iter->first(); b && !a->isEffectivelyDead(); b = iter->next())
		{
			if (b == a || b == getObject() || b->isEffectivelyDead() || b->testStatus(OBJECT_STATUS_MASKED))
				continue;
			if (std::find(ids.begin(), ids.end(), b->getID()) != ids.end() || !d->m_collidesWith.matches(b, getObject()))
				continue;
			// (R8.7) on its footprint, whatever the heights (a building's ground levelled under it, the unit's not)
			Coord3D at = *a->getPosition();
			at.z = b->getPosition()->z;
			if (!ThePartitionManager->geomCollidesWithGeom(&at, a->getGeometryInfo(), a->getOrientation(),
			                                               b->getPosition(), b->getGeometryInfo(), b->getOrientation()))
				continue;
			if (logArrivals())
				fprintf(stderr, "[ra3chrono] frame %u %s %u at %.1f %.1f lands on %s %u at %.1f %.1f\n", TheGameLogic->getFrame(),
				        a->getTemplate()->getName().str(), (unsigned)a->getID(), a->getPosition()->x, a->getPosition()->y,
				        b->getTemplate()->getName().str(), (unsigned)b->getID(), b->getPosition()->x, b->getPosition()->y);
			if (d->m_telefrag == RA3_TELEFRAG_INSTANT_DEATH_TELEPORTER_ONLY)
			{
				// (rules 4, E146 12-04, r45 2-(a): 7D4740's 79EA50(it, 1, 2, its owner)) CRUSH / CRUSHED from the power's object
				if (SageChronoSpecialPower::ra3TimeOn())
					ra3Kill(a, getObject());
				else
					a->kill();
				break;
			}
			BodyModuleInterface *ba = a->getBodyModule();
			BodyModuleInterface *bb = b->getBodyModule();
			if (!ba || !bb)
				continue;
			const Real ha = ba->getHealth(), hb = bb->getHealth();
			hurt(a, b, hb);
			hurt(b, a, ha);
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E146 12-04, the chrono package: claude_docs/chronopkg_1204.md; r45_result_A 2-(a), r46_result_A 2-(c); t26a_decode
	5: the Chrono Swap's two gone at T, back at T + 15) the original's teleport (76BD10 / 7B62D0 -> 6ED260; 7D9E50 -> 7D4ED0 / 7D4740) */
//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::ra3StartTeleport(const Coord3D &a, const Coord3D &b, const SageChronoSpecialPower *by)
{
	Job j;
	j.kind = RA3_TELEPORT;
	j.link = by->linkID();
	j.mode = by->mode();
	// 6ED260: now + trunc(15 x InitialDelayTime) (0: this frame, after the command)
	j.frame = TheGameLogic->getFrame() + (UnsignedInt)(Int)(15.0f * by->data()->m_ra3InitialDelay);
	j.from = a;
	j.to = b;
	j.stage = 0;
	j.partner = INVALID_ID;
	m_jobs.push_back(j);
	// its first wake this frame when that is now (its update after the command; UPDATE_SLEEP_NONE would be the next frame when it
	// sleeps), else as soon as it can (its update works out the frame)
	setWakeFrame(getObject(), j.frame <= TheGameLogic->getFrame() ? UPDATE_SLEEP(0) : UPDATE_SLEEP_NONE);
}

void RA3ChronoUpdate::ra3WakeNow()
{
	if (!m_ra3InUpdate)	// (its update keeps itself awake while there are markers)
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

/// OpenCNC (rules 4, E260 12-14, the fourth cycle's no. 10 RIFT_SHADER) a Red Alert 3 game of rules 4 with GGC_RA3_RIFT_SHADER_OLD unset
static Bool ra3RiftShaderOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_RIFT_SHADER_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

static Bool ra3ChronoRiftPhaseCollideOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_CHRONO_RIFT_PHASE_COLLIDE_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (E260, RIFT_SHADER: R51-87 = R51C-87; 7CAA70 7CABC7-7CABE1, E2: with its data's Shader the drawable 75D0B0 has just hidden is shown again
/// (529280(0)) and drawn with that ShaderOverride (539060)) what the teleport has just taken out of time drawn with it: shown, its look the
/// ShaderOverride of that name (the client's: RA3DrawableExtension::setRiftShader; RA3ModelDraw's lookOf). Not saved (a game loaded in the rift:
/// drawn plain). STAND-IN: the shader's place among an attribute modifier's (frozen, the Iron Curtain): by Priority, as the pool's
static void ra3ShowInRift(const std::vector<ObjectID> &ids, const AsciiString &shader)
{
	const Sage::Asset *look = TheSageAssetManager ? TheSageAssetManager->find("ShaderOverride", shader.str()) : nullptr;
	for (ObjectID id : ids)
	{
		Object *o = TheGameLogic->findObjectByID(id);
		Drawable *draw = o ? o->getDrawable() : nullptr;
		if (!draw)
			continue;
		draw->setDrawableHidden(FALSE);
		RA3DrawableExtension::setRiftShader(draw, look);
	}
}

Bool RA3ChronoUpdate::ra3FirstWake(Job &j, UnsignedInt now)
{
	SageChronoSpecialPower *by = const_cast<SageChronoSpecialPower *>(SageChronoSpecialPower::find(getObject(), j.link, j.mode));
	SageChronoSpecialPower *store = j.mode == 0 ? by : const_cast<SageChronoSpecialPower *>(SageChronoSpecialPower::find(getObject(), j.link, 0));
	if (!by || !store)
		return FALSE;	// (7D4ED0's 1, no store: STAND-IN, nothing)
	const RA3ChronoSpecialPowerModuleData *d = by->data();
	// 7B6110 (GetObjectsCurrentlyAtStorePosition): spec C first (7B5F30: the store used again, its timer from now: the Chronosphere's
	// public timer; not the rift's, whose store is its button), then its list made anew at A
	if (d->m_ra3GetObjectsAtStore)
	{
		if (store != by && SageChronoSpecialPower::ra3RestoreOn())
			store->ra3UseAgain();
		store->ra3StoreAt(j.from);
	}
	const std::vector<ObjectID> ids = store->ra3Stored();
	Object *owner = getObject();
	j.ids.clear();
	j.wasIndestructible.clear();
	j.partner = INVALID_ID;
	// 7D4ED0's return: trunc(15 x DelayTime), 0 as 1 (4F81F0)
	Int delay = (Int)(15.0f * d->m_ra3DelayTime);
	if (delay < 1)
		delay = 1;
	for (size_t k = 0; k < ids.size(); ++k)
	{
		Object *o = TheGameLogic->findObjectByID(ids[k]);
		if (!o || o->isEffectivelyDead())
			continue;	// (STAND-IN: the original's with one dead, E0)
		if (d->m_instaKill.isSet() && d->m_instaKill.matches(o, owner))
		{
			// InstaKillObjectFilter: dead on the spot (79EA50(it, 1, 2, its owner)), not sent
			if (logArrivals())
				fprintf(stderr, "[ra3chrono] frame %u %s %u dies at once\n", now, o->getTemplate()->getName().str(), (unsigned)o->getID());
			ra3Kill(o, owner);
			continue;
		}
		if (d->m_telefrag == RA3_TELEFRAG_SWAP)
		{
			// the swap: the next one its partner; both standing: A, B their places, both gone (the partner first); else both steps'
			// recharges back now (6EBD40, 7B6240), nothing sent
			Object *partner = k + 1 < ids.size() ? TheGameLogic->findObjectByID(ids[k + 1]) : nullptr;
			if (!partner || partner->isEffectivelyDead())
			{
				if (logArrivals())
					fprintf(stderr, "[ra3chrono] frame %u swap without its pair: both recharges back\n", now);
				by->ra3ReadyNow();
				store->ra3Refund();
				return FALSE;
			}
			j.from = *o->getPosition();
			j.to = *partner->getPosition();
			j.partner = partner->getID();
			if (ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONOSWAP_FX_OLD")) && d->m_ra3TriggerFX)
			{
				SageFXList::doFXPos(d->m_ra3TriggerFX, partner->getPosition());
				SageFXList::doFXPos(d->m_ra3TriggerFX, o->getPosition());
			}
			ra3Vanish(j, partner);
			ra3Vanish(j, o);
			break;
		}
		if (ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONOSWAP_FX_OLD")) && d->m_ra3TriggerFX)
			SageFXList::doFXPos(d->m_ra3TriggerFX, o->getPosition());
		ra3Vanish(j, o);
	}
	// OpenCNC (rules 4, E260 12-14, the fourth cycle's no. 10 RIFT_SHADER: R51-87 = R51C-87, 7CAA70, E2 + E1; the rift's data
	// ShaderOverride_ObjectsChronoRift, PlayerSpellBook.xml 136 / 181 / 225, E2) what the rift took is seen, with its shader, not hidden (the
	// user's 12-13 playtest no. 5); the swap's and the Chronosphere's (no Shader) hidden as before. The client's look only (our out of time:
	// MASKED, UNSELECTABLE, NO_COLLISIONS, unhurt, as before). GGC_RA3_RIFT_SHADER_OLD=1 (and rules 2 / 3): hidden, as before
	if (ra3RiftShaderOn() && d->m_ra3RiftShader.isNotEmpty())
		ra3ShowInRift(j.ids, d->m_ra3RiftShader);
	if (logArrivals())
		fprintf(stderr, "[ra3chrono] frame %u first wake: %u gone, back at %u\n", now, (unsigned)j.ids.size(), now + (UnsignedInt)delay);
	j.stage = 1;
	j.frame = now + (UnsignedInt)delay;
	return TRUE;
}

void RA3ChronoUpdate::ra3SecondWake(Job &j)
{
	const SageChronoSpecialPower *by = SageChronoSpecialPower::find(getObject(), j.link, j.mode);
	SageChronoSpecialPower *store = const_cast<SageChronoSpecialPower *>(j.mode == 0 ? by : SageChronoSpecialPower::find(getObject(), j.link, 0));
	// 7D4740: their fade-in (PARALYZED that long): FadeInTime, times ceil(|A - B| / Scale) with a Scale; cut to frames
	Real secs = by ? by->data()->m_ra3FadeInTime : 0.0f;
	if (by && by->data()->m_ra3FadeScale != 0.0f)
	{
		const Real dx = j.to.x - j.from.x, dy = j.to.y - j.from.y, dz = j.to.z - j.from.z;
		const Real dist = sqrtf(dx * dx + dy * dy + dz * dz);
		secs = ceilf(dist / by->data()->m_ra3FadeScale) * secs;
	}
	const UnsignedInt frames = (UnsignedInt)(Int)(15.0f * secs);
	std::vector<ObjectID> back;
	// OpenCNC (rules 4, E219 12-08, 10'-d CHRONO_APPEAR_ORDER: R47T-15, t46q f12076 E3: 7D4740 -> 7CABF0 1063 first (caller 7D4C52), 1064
	// after (7D4CF7)) the swap's: the store's one (its first pick) back first, its partner (gone first) after; the others in their order.
	// =1: as they vanished (the loop head below kept as the order's: no line taken out, E219 12-09)
	std::vector<size_t> order;
	for (size_t k = 0; k < j.ids.size(); ++k)
		order.push_back(k);
	if (j.partner != INVALID_ID && SageChronoSpecialPower::ra3AppearOrderOn())
		std::stable_partition(order.begin(), order.end(), [&j](size_t k) { return j.ids[k] != j.partner; });
	for (size_t n = 0; n < order.size(); ++n)
	{
		const size_t k = order[n];
		Object *o = TheGameLogic->findObjectByID(j.ids[k]);
		if (!o)
			continue;
		// where it goes: its place - A + B (the swap's partner: A), on the water or the ground
		Coord3D to = *o->getPosition();
		if (o->getID() == j.partner)
			to = j.from;
		else
		{
			to.x += j.to.x - j.from.x;
			to.y += j.to.y - j.from.y;
		}
		to.z = ra3SurfaceZ(to);
		ra3Appear(o, to, frames, k < j.wasIndestructible.size() ? j.wasIndestructible[k] : FALSE);
		if (by && by->data()->m_ra3TargetFX && ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONOSWAP_FX_OLD")))
			SageFXList::doFXPos(by->data()->m_ra3TargetFX, &to);
		if (logArrivals())	// (E219) the order they come back in
			fprintf(stderr, "[ra3chrono] frame %u appears %s %u\n", TheGameLogic->getFrame(), o->getTemplate()->getName().str(), (unsigned)o->getID());
		// (multi-game 1.3.17b) a squad: its members there too, in formation
		if (CC3HordeContain *squad = CC3HordeContain::of(o))
			squad->membersTeleport(to, o->getOrientation());
		back.push_back(j.ids[k]);
	}
	if (logArrivals())
		fprintf(stderr, "[ra3chrono] frame %u second wake: %u back, paralysed %u frames\n", TheGameLogic->getFrame(), (unsigned)back.size(), frames);
	// what lands on what (Telefrag: R6.8 (3)'s look round, STAND-IN for 7D4740's query by the store's Radius)
	if (!back.empty())
		arrived(back, j.link, j.mode, FALSE);
	// OpenCNC (rules 4, IDA displacement package 1: 0x7D4740 tel45.c 497-515 -> 0x7A7FC0, E1 + E2): after Telefrag / Swap
	// placement, each arrived unit runs 0x7A7FC0 (Pack_call440 cell gate on its 20-unit cell, KINDOF_HARVESTER exempted on
	// ground cell type 4; for Swap, partner first at 500 then first pick at 514), dying by 0x79EA50(o, 1, 2, ownerID)
	// (CRUSH / CRUSHED) when its destination terrain/water/obstacle is illegal. GGC_RA3_CHRONO_TERRAIN_KILL_OLD=1: HEAD.
	if (!back.empty() && RA3Pathfinder::ra3ChronoTerrainKillOn())
	{
		std::vector<ObjectID> checkOrder = back;
		if (j.partner != INVALID_ID)
			std::stable_partition(checkOrder.begin(), checkOrder.end(), [&j](ObjectID id) { return id == j.partner; });
		for (ObjectID id : checkOrder)
		{
			Object *o = TheGameLogic->findObjectByID(id);
			if (o && !o->isEffectivelyDead() && !RA3Pathfinder::get()->ra3ChronoArrivalLegal(o))
			{
				if (logArrivals())
					fprintf(stderr, "[ra3chrono] frame %u %s %u crushed by illegal arrival terrain at %.1f %.1f\n",
					        TheGameLogic->getFrame(), o->getTemplate()->getName().str(), (unsigned)o->getID(),
					        o->getPosition()->x, o->getPosition()->y);
				ra3Kill(o, getObject());
			}
		}
	}
	// 7D9E50's end: the store's list and markers gone (754060), its place forgotten, its persistent object killed (7A7CA0)
	if (store)
	{
		store->ra3ClearStore();
		store->ra3ForgetPlace();
		store->ra3KillFx();
	}
}

void RA3ChronoUpdate::ra3Vanish(Job &j, Object *o)
{
	// 7CAA70: out of the world (ours: masked, not to be chosen nor bumped into, hidden, unhurt: STAND-IN for NOT_IN_WORLD), PARALYZED
	// for ever (the original's PARALYZED and USER_PARALYZED: one type of ours), its AI stopped
	BodyModuleInterface *body = o->getBodyModule();
	j.ids.push_back(o->getID());
	j.wasIndestructible.push_back(body ? body->isIndestructible() : FALSE);
	if (body)
		body->setIndestructible(TRUE);
	o->setStatus(MAKE_OBJECT_STATUS_MASK3(OBJECT_STATUS_MASKED, OBJECT_STATUS_UNSELECTABLE, OBJECT_STATUS_NO_COLLISIONS), TRUE);
	if (ra3ChronoRiftPhaseCollideOn())
	{
		// Retail 0x007CAA70 -> 0x0075D0B0: sets NOT_IN_WORLD (bit 55) + NO_COLLISIONS and removes pathfind footprint & unit cell claims.
		RA3WeaponStatuses::setByEngine(o, "NOT_IN_WORLD", TRUE);
		if (TheAI && TheAI->pathfinder())
		{
			TheAI->pathfinder()->removeObjectFromPathfindMap(o);
			TheAI->pathfinder()->removePos(o);
			TheAI->pathfinder()->removeGoal(o);
		}
	}
	o->setDisabled(DISABLED_PARALYZED);
	TheGameLogic->deselectObject(o, PLAYERMASK_ALL, TRUE);
	if (AIUpdateInterface *ai = o->getAI())
		RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
	if (Drawable *draw = o->getDrawable())
		draw->setDrawableHidden(TRUE);
}

void RA3ChronoUpdate::ra3Appear(Object *o, const Coord3D &to, UnsignedInt frames, Bool wasIndestructible)
{
	// 7CABF0: back in the world there, PARALYZED again till now + its fade-in (745A50, then 7AE860 with that frame)
	const Bool phaseCollide = ra3ChronoRiftPhaseCollideOn() && RA3WeaponStatuses::isOn(o, "NOT_IN_WORLD");
	if (ra3ChronoRiftPhaseCollideOn())
		RA3WeaponStatuses::setByEngine(o, "NOT_IN_WORLD", FALSE);
	o->setStatus(MAKE_OBJECT_STATUS_MASK3(OBJECT_STATUS_MASKED, OBJECT_STATUS_UNSELECTABLE, OBJECT_STATUS_NO_COLLISIONS), FALSE);
	if (Drawable *draw = o->getDrawable())
		draw->setDrawableHidden(FALSE);
	// (E260 12-14, RIFT_SHADER: 7CABF0's 535FE0 takes the shader off, E1) its rift look gone (none set: nothing)
	if (Drawable *draw = o->getDrawable())
		RA3DrawableExtension::setRiftShader(draw, nullptr);
	if (BodyModuleInterface *body = o->getBodyModule())
		body->setIndestructible(wasIndestructible);
	o->setPosition(&to);
	if (phaseCollide && TheAI && TheAI->pathfinder())
	{
		TheAI->pathfinder()->addObjectToPathfindMap(o);
		TheAI->pathfinder()->updatePos(o, o->getPosition());
	}
	o->clearDisabled(DISABLED_PARALYZED);
	if (frames > 0 && !o->isEffectivelyDead())
		o->setDisabledUntil(DISABLED_PARALYZED, TheGameLogic->getFrame() + frames);
}

//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::onDelete()
{
	// what is out of time when it goes comes back
	for (const Job &j : m_jobs)
		if (j.kind == RIFT_RETURN)
			for (size_t k = 0; k < j.ids.size(); ++k)
				if (Object *o = TheGameLogic->findObjectByID(j.ids[k]))
				{
					setOutOfTime(o, FALSE);
					if (BodyModuleInterface *body = o->getBodyModule())
						body->setIndestructible(k < j.wasIndestructible.size() ? j.wasIndestructible[k] : FALSE);
				}
	// (rules 4, E146 12-04) the original's teleport's vanished ones back where they are, not paralysed (STAND-IN: its object gone in
	// between, E0)
	for (const Job &j : m_jobs)
		if (j.kind == RA3_TELEPORT && j.stage == 1)
			for (size_t k = 0; k < j.ids.size(); ++k)
				if (Object *o = TheGameLogic->findObjectByID(j.ids[k]))
					ra3Appear(o, *o->getPosition(), 0, k < j.wasIndestructible.size() ? j.wasIndestructible[k] : FALSE);
	m_jobs.clear();
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: (R6.8 (3)) each job's power
	* 3: (rules 4, E146 12-04) each job's A, stage, partner */
//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 3;	// (rules 4, E146 12-04: 3)
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	UnsignedShort n = (UnsignedShort)m_jobs.size();
	xfer->xferUnsignedShort( &n );
	if (xfer->getXferMode() == XFER_LOAD)
		m_jobs.resize(n);
	for (Job &j : m_jobs)
	{
		xfer->xferInt( &j.kind );
		xfer->xferUnsignedInt( &j.frame );
		xfer->xferUnsignedInt( &j.duration );
		UnsignedShort c = (UnsignedShort)j.ids.size();
		xfer->xferUnsignedShort( &c );
		if (xfer->getXferMode() == XFER_LOAD)
			j.ids.resize(c);
		for (ObjectID &id : j.ids)
			xfer->xferObjectID( &id );
		UnsignedShort w = (UnsignedShort)j.wasIndestructible.size();
		xfer->xferUnsignedShort( &w );
		if (xfer->getXferMode() == XFER_LOAD)
			j.wasIndestructible.resize(w);
		for (size_t k = 0; k < j.wasIndestructible.size(); ++k)
		{
			Bool b = j.wasIndestructible[k];
			xfer->xferBool( &b );
			j.wasIndestructible[k] = b;
		}
		xfer->xferCoord3D( &j.to );
		if (version >= 2)
		{
			xfer->xferInt( &j.link );
			xfer->xferInt( &j.mode );
		}
		if (version >= 3)
		{
			xfer->xferCoord3D( &j.from );
			xfer->xferInt( &j.stage );
			xfer->xferObjectID( &j.partner );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
