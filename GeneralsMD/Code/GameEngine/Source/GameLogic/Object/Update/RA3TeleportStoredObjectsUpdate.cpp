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

#include "GameLogic/Module/RA3TeleportStoredObjectsUpdate.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3StoreObjectsSpecialPower.h"
#include "GameLogic/Module/RA3TeleportStoredObjectsSpecialPower.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/TerrainLogic.h"
#include "GameClient/RA3DrawableExtension.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace
{
const char *const TelefragNames[] = {"NONE", "HEALTH_SUBTRACTION", "INSTANT_DEATH_TELEPORTER_ONLY", "SWAP", nullptr};

bool logTpArrivals()
{
	static const bool on = getenv("CSE_RA3_ABILITY") && getenv("CSE_RA3_ABILITY")[0] == '1';
	return on;
}

void parseTpUpdFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

Bool ra3TpUpdSwitch(const char *v)
{
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

void hurtTelefrag(Object *victim, const Object *by, Real amount)
{
	if (amount <= 0.0f || victim->isEffectivelyDead())
		return;
	DamageInfo di;
	const char *crushOld = CSE_LOGIC_ENV("CSE_RA3_RIFT_CRUSH_OLD");
	const Bool crush = RA3StoreObjectsSpecialPower::ra3TimeOn() && !(crushOld != nullptr && crushOld[0] == '1');
	di.in.m_damageType = crush ? DAMAGE_CRUSH : DAMAGE_UNRESISTABLE;
	di.in.m_deathType = crush ? DEATH_CRUSHED : DEATH_NORMAL;
	di.in.m_sourceID = by ? by->getID() : INVALID_ID;
	di.in.m_amount = amount;
	victim->attemptDamage(&di);
}

Real ra3TpSurfaceZ(const Coord3D &p)
{
	Real water = 0.0f, ground = 0.0f;
	if (TheTerrainLogic->isUnderwater(p.x, p.y, &water, &ground))
		return water;
	return TheTerrainLogic->getGroundHeight(p.x, p.y);
}

/// CSE_RA3_TELEPORT_LAND_OLD=1: all within 250 of each arrival, levelled to its height; the ground's or the water's height, as before
Bool ra3TpLandOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TELEPORT_LAND_OLD");
	return ra3TpUpdSwitch(old) && !Sage::tiberiumGame();
}

/// CSE_RA3_TELEPORT_KILLED_OLD=1: what InstaKillObjectFilter kills stays where it died, as before
Bool ra3TpKilledGoToo()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TELEPORT_KILLED_OLD");
	return ra3TpUpdSwitch(old) && !Sage::tiberiumGame();
}

/// CSE_RA3_SWAP_REFUND_OLD=1: a swap that finds one of its two dead gives the power back too, as before
Bool ra3TpSwapSpent()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SWAP_REFUND_OLD");
	return ra3TpUpdSwitch(old) && !Sage::tiberiumGame();
}

/// (7D4740 E1) the water's top, else that of the bridge or the ground the point is on
Real ra3TpStandZ(const Coord3D &p, PathfindLayerEnum &layer)
{
	Real water = 0.0f;
	layer = LAYER_GROUND;
	if (TheTerrainLogic->isUnderwater(p.x, p.y, &water))
		return water;
	layer = TheTerrainLogic->getLayerForDestination(&p);
	return TheTerrainLogic->getLayerHeight(p.x, p.y, layer);
}

void ra3TpKill(Object *victim, const Object *by)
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

Bool ra3TpRiftShaderOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_RIFT_SHADER_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Bool ra3TpRiftPhaseCollideOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_CHRONO_RIFT_PHASE_COLLIDE_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

void ra3TpShowInRift(const std::vector<ObjectID> &ids, const AsciiString &shader)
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
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3TeleportStoredObjectsUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate", RA3SpecialPowerStore::parseRA3SpecialPowerTemplateINI, nullptr, offsetof(RA3TeleportStoredObjectsUpdateModuleData, m_specialPowerTemplate) },
		{ "RA3InitialDelay", INI::parseReal, nullptr, offsetof(RA3TeleportStoredObjectsUpdateModuleData, m_ra3InitialDelay) },
		{ "RA3DelayTime", INI::parseReal, nullptr, offsetof(RA3TeleportStoredObjectsUpdateModuleData, m_ra3DelayTime) },
		{ "RA3FadeInTime", INI::parseReal, nullptr, offsetof(RA3TeleportStoredObjectsUpdateModuleData, m_ra3FadeInTime) },
		{ "RA3FadeScale", INI::parseReal, nullptr, offsetof(RA3TeleportStoredObjectsUpdateModuleData, m_ra3FadeScale) },
		{ "RA3GetObjectsAtStore", INI::parseBool, nullptr, offsetof(RA3TeleportStoredObjectsUpdateModuleData, m_ra3GetObjectsAtStore) },
		{ "Telefrag", INI::parseIndexList, TelefragNames, offsetof(RA3TeleportStoredObjectsUpdateModuleData, m_telefrag) },
		{ "InstaKillFilter", parseTpUpdFilter, nullptr, offsetof(RA3TeleportStoredObjectsUpdateModuleData, m_instaKill) },
		{ "CollidesWith", parseTpUpdFilter, nullptr, offsetof(RA3TeleportStoredObjectsUpdateModuleData, m_collidesWith) },
		{ "RA3RiftShader", INI::parseAsciiString, nullptr, offsetof(RA3TeleportStoredObjectsUpdateModuleData, m_ra3RiftShader) },
		{ "RA3TriggerFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3TeleportStoredObjectsUpdateModuleData, m_ra3TriggerFX) },
		{ "RA3TargetFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3TeleportStoredObjectsUpdateModuleData, m_ra3TargetFX) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3TeleportStoredObjectsUpdate::RA3TeleportStoredObjectsUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

RA3TeleportStoredObjectsUpdate::~RA3TeleportStoredObjectsUpdate() {}

RA3TeleportStoredObjectsUpdate *RA3TeleportStoredObjectsUpdate::findForPower(const Object *obj, const RA3SpecialPowerTemplate *sp)
{
	if (!obj || !sp)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3TeleportStoredObjectsUpdate");
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
	{
		if ((*m)->getModuleNameKey() == key)
		{
			RA3TeleportStoredObjectsUpdate *u = static_cast<RA3TeleportStoredObjectsUpdate *>(*m);
			if (u->data()->m_specialPowerTemplate == sp)
				return u;
		}
	}
	return nullptr;
}

RA3TeleportStoredObjectsUpdate *RA3TeleportStoredObjectsUpdate::findByLink(const Object *obj, Int link)
{
	const RA3TeleportStoredObjectsSpecialPower *tp = RA3TeleportStoredObjectsSpecialPower::findByLink(obj, link);
	return tp ? findForPower(obj, tp->getSpecialPowerTemplate()) : nullptr;
}

RA3TeleportStoredObjectsSpecialPower *RA3TeleportStoredObjectsUpdate::linkedTeleportForUpdate() const
{
	const Object *obj = getObject();
	const RA3SpecialPowerTemplate *sp = data()->m_specialPowerTemplate;
	if (!obj || !sp)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3TeleportStoredObjectsSpecialPower");
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
	{
		if ((*m)->getModuleNameKey() == key)
		{
			RA3TeleportStoredObjectsSpecialPower *tp = static_cast<RA3TeleportStoredObjectsSpecialPower *>(*m);
			if (tp->getSpecialPowerTemplate() == sp)
				return tp;
		}
	}
	return nullptr;
}

RA3StoreObjectsSpecialPower *RA3TeleportStoredObjectsUpdate::linkedStoreForUpdate() const
{
	RA3TeleportStoredObjectsSpecialPower *tp = linkedTeleportForUpdate();
	return tp ? tp->linkedStore() : nullptr;
}

void RA3TeleportStoredObjectsUpdate::setOutOfTime(Object *o, Bool on)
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

void RA3TeleportStoredObjectsUpdate::startRift(const std::vector<ObjectID> &ids, UnsignedInt delay, UnsignedInt duration, Int link)
{
	Job j;
	j.kind = RIFT_LEAVE;
	j.link = link;
	j.frame = TheGameLogic->getFrame() + delay;
	j.duration = duration;
	j.ids = ids;
	j.to.zero();
	m_jobs.push_back(j);
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

void RA3TeleportStoredObjectsUpdate::startSwap(ObjectID a, ObjectID b, UnsignedInt delay, Int link)
{
	Job j;
	j.kind = SWAP;
	j.link = link;
	j.frame = TheGameLogic->getFrame() + delay;
	j.ids.push_back(a);
	j.ids.push_back(b);
	j.to.zero();
	m_jobs.push_back(j);
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

void RA3TeleportStoredObjectsUpdate::startMove(ObjectID a, const Coord3D &to, UnsignedInt delay, Int link)
{
	Job j;
	j.kind = MOVE;
	j.link = link;
	j.frame = TheGameLogic->getFrame() + delay;
	j.ids.push_back(a);
	j.to = to;
	m_jobs.push_back(j);
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

void RA3TeleportStoredObjectsUpdate::ra3StartTeleport(const Coord3D &a, const Coord3D &b, Int link, Bool fromStoreModule)
{
	Job j;
	j.kind = RA3_TELEPORT;
	j.link = link;
	j.fromStoreModule = fromStoreModule;
	j.frame = TheGameLogic->getFrame() + (UnsignedInt)(Int)(15.0f * data()->m_ra3InitialDelay);
	j.from = a;
	j.to = b;
	j.stage = 0;
	j.partner = INVALID_ID;
	m_jobs.push_back(j);
	setWakeFrame(getObject(), j.frame <= TheGameLogic->getFrame() ? UPDATE_SLEEP(0) : UPDATE_SLEEP_NONE);
}

void RA3TeleportStoredObjectsUpdate::ra3WakeNow()
{
	if (!m_ra3InUpdate)
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

UpdateSleepTime RA3TeleportStoredObjectsUpdate::update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool ra3Held = getObject()->isDisabled();
	m_ra3InUpdate = TRUE;
	std::vector<Job> later;
	struct Arrival
	{
		Bool sent;
		std::vector<ObjectID> ids;
	};
	std::vector<Arrival> arrivals;
	auto arrive = [&](Bool sent, ObjectID id)
	{
		for (Arrival &a : arrivals)
			if (a.sent == sent)
			{
				a.ids.push_back(id);
				return;
			}
		Arrival a;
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
				arrive(FALSE, j.ids[k]);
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
				RA3AttachUpdate::placedAtOnce(a);
				RA3AttachUpdate::placedAtOnce(b);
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
				if (RA3HordeContain *squad = RA3HordeContain::of(a))
					squad->membersTeleport(to, a->getOrientation());
				arrive(TRUE, j.ids[0]);
			}
		}
	}
	m_jobs.swap(later);
	for (const Arrival &a : arrivals)
		arrived(a.ids, a.sent);

	Bool tend = FALSE;
	if (RA3StoreObjectsSpecialPower::ra3MarkerOn())
		if (RA3StoreObjectsSpecialPower *store = linkedStoreForUpdate())
			if (store->ra3TendMarkers())
				tend = TRUE;

	m_ra3InUpdate = FALSE;
	if (m_jobs.empty())
		return tend ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER;
	UnsignedInt next = m_jobs.front().frame;
	for (const Job &j : m_jobs)
		if (j.frame < next)
			next = j.frame;
	return next > now && !tend ? UPDATE_SLEEP(next - now) : UPDATE_SLEEP_NONE;
}

void RA3TeleportStoredObjectsUpdate::arrived(const std::vector<ObjectID> &ids, Bool sent)
{
	const RA3TeleportStoredObjectsUpdateModuleData *d = data();
	if (sent && d->m_instaKill.isSet())
		for (ObjectID id : ids)
		{
			Object *o = TheGameLogic->findObjectByID(id);
			if (o && !o->isEffectivelyDead() && d->m_instaKill.matches(o, getObject()))
			{
				if (logTpArrivals())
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
			Coord3D at = *a->getPosition();
			at.z = b->getPosition()->z;
			if (!ThePartitionManager->geomCollidesWithGeom(&at, a->getGeometryInfo(), a->getOrientation(),
			                                               b->getPosition(), b->getGeometryInfo(), b->getOrientation()))
				continue;
			if (logTpArrivals())
				fprintf(stderr, "[ra3chrono] frame %u %s %u at %.1f %.1f lands on %s %u at %.1f %.1f\n", TheGameLogic->getFrame(),
				        a->getTemplate()->getName().str(), (unsigned)a->getID(), a->getPosition()->x, a->getPosition()->y,
				        b->getTemplate()->getName().str(), (unsigned)b->getID(), b->getPosition()->x, b->getPosition()->y);
			if (d->m_telefrag == RA3_TELEFRAG_INSTANT_DEATH_TELEPORTER_ONLY)
			{
				if (RA3StoreObjectsSpecialPower::ra3TimeOn())
					ra3TpKill(a, getObject());
				else
					a->kill();
				break;
			}
			BodyModuleInterface *ba = a->getBodyModule();
			BodyModuleInterface *bb = b->getBodyModule();
			if (!ba || !bb)
				continue;
			const Real ha = ba->getHealth(), hb = bb->getHealth();
			hurtTelefrag(a, b, hb);
			hurtTelefrag(b, a, ha);
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** (7D4740 E1) those an arrival can hit: their centres within the power's radius of the place, the nearest first, looked for once, before
	anyone is back */
//-------------------------------------------------------------------------------------------------
std::vector<ObjectID> RA3TeleportStoredObjectsUpdate::standingAt(const Coord3D &place, Real radius) const
{
	std::vector<ObjectID> there;
	const WeaponObjectFilter &takes = data()->m_collidesWith;
	const Int inert = RA3GameObjectTemplate::kindOfBit("INERT");
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&place, radius, FROM_CENTER_2D, nullptr, ITER_SORTED_NEAR_TO_FAR);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o != nullptr; o = iter->next())
		if (!o->isEffectivelyDead() && !o->testStatus(OBJECT_STATUS_MASKED) &&
			(takes.isSet() ? takes.matches(o, getObject()) : !arrivesInTurn()) &&		// (6DEB90, E2: without a filter none)
			(inert < 0 || !RA3GameObjectTemplate::of(o->getTemplate()).hasKindOfBit(inert)))
			there.push_back(o->getID());
	return there;
}

//-------------------------------------------------------------------------------------------------
/** (7D4740 E1) each arrival with each of those its shape touches where both really are: the two take each other's health from each other, or
	(INSTANT_DEATH_TELEPORTER_ONLY) the arrival alone is crushed */
//-------------------------------------------------------------------------------------------------
void RA3TeleportStoredObjectsUpdate::landOn(const std::vector<ObjectID> &arrivals, const std::vector<ObjectID> &there)
{
	const Int rule = data()->m_telefrag;
	if (rule != RA3_TELEFRAG_HEALTH_SUBTRACTION && rule != RA3_TELEFRAG_INSTANT_DEATH_TELEPORTER_ONLY)
		return;
	for (const ObjectID id : arrivals)
		for (const ObjectID other : there)
		{
			Object *comer = TheGameLogic->findObjectByID(id), *stander = TheGameLogic->findObjectByID(other);
			if (comer == nullptr || stander == nullptr || std::find(arrivals.begin(), arrivals.end(), other) != arrivals.end())
				continue;
			BodyModuleInterface *comers = comer->getBodyModule(), *standers = stander->getBodyModule();
			if (comers == nullptr || standers == nullptr || !ThePartitionManager->geomCollidesWithGeom(comer->getPosition(),
				comer->getGeometryInfo(), comer->getOrientation(), stander->getPosition(), stander->getGeometryInfo(), stander->getOrientation()))
				continue;
			if (logTpArrivals())
				fprintf(stderr, "[ra3chrono] frame %u %u lands on %s %u\n", TheGameLogic->getFrame(), (unsigned)id,
					stander->getTemplate()->getName().str(), (unsigned)other);
			if (rule == RA3_TELEFRAG_INSTANT_DEATH_TELEPORTER_ONLY)
			{
				ra3TpKill(comer, getObject());
				continue;
			}
			const Real mine = comers->getHealth(), its = standers->getHealth();
			hurtTelefrag(comer, stander, its);
			hurtTelefrag(stander, comer, mine);
		}
}

/// (7D4FE4, 7D512F, E2: the data's +12) the same effect where one goes as where it comes back, TargetFX, once it is gone; TriggerFX is not read there.
/// CSE_RA3_CHRONO_GONE_FX_OLD=1: TriggerFX, before it goes
static Bool goneShowsTargetFX()
{
	return ra3TpUpdSwitch(CSE_LOGIC_ENV("CSE_RA3_CHRONO_GONE_FX_OLD")) && !Sage::tiberiumGame();
}

Bool RA3TeleportStoredObjectsUpdate::ra3FirstWake(Job &j, UnsignedInt now)
{
	RA3StoreObjectsSpecialPower *store = RA3StoreObjectsSpecialPower::findByLink(getObject(), j.link);
	RA3TeleportStoredObjectsSpecialPower *tp = RA3TeleportStoredObjectsSpecialPower::findByLink(getObject(), j.link);
	if (!store)
		return FALSE;
	const RA3TeleportStoredObjectsUpdateModuleData *d = data();
	if (d->m_ra3GetObjectsAtStore)
	{
		if (RA3StoreObjectsSpecialPower::ownSteps())
			store->doSpecialPowerAtLocation(&j.from, INVALID_ANGLE, 0);		// (the store is used once more: its recharge from now, its sounds)
		else
		{
			if (!j.fromStoreModule && RA3StoreObjectsSpecialPower::ra3RestoreOn())
				store->ra3UseAgain();
			store->ra3StoreAt(j.from);
		}
	}
	const std::vector<ObjectID> ids = store->ra3Stored();
	Object *owner = getObject();
	j.ids.clear();
	j.wasIndestructible.clear();
	j.partner = INVALID_ID;
	Int delay = (Int)(15.0f * d->m_ra3DelayTime);
	if (delay < 1)
		delay = 1;
	for (size_t k = 0; k < ids.size(); ++k)
	{
		Object *o = TheGameLogic->findObjectByID(ids[k]);
		// (7D4ED0, 7D50EA E1 + E2) the swap: only a second one never chosen gives the power back; one of the two dead or gone, it is spent
		if (d->m_telefrag == RA3_TELEFRAG_SWAP && o != nullptr && k + 1 < ids.size() && ra3TpSwapSpent())
		{
			const Object *other = TheGameLogic->findObjectByID(ids[k + 1]);
			if (o->isEffectivelyDead() || other == nullptr || other->isEffectivelyDead())
				break;
		}
		if (!o || o->isEffectivelyDead())
			continue;
		if (d->m_instaKill.isSet() && d->m_instaKill.matches(o, owner))
		{
			if (logTpArrivals())
				fprintf(stderr, "[ra3chrono] frame %u %s %u dies at once\n", now, o->getTemplate()->getName().str(), (unsigned)o->getID());
			ra3TpKill(o, owner);
			// (7D4FCD, 7D4FDF E1 + E2) dead, it goes with the others: its body is put down where they land
			if (!ra3TpKilledGoToo() || TheGameLogic->findObjectByID(ids[k]) == nullptr || o->isDestroyed())
				continue;
		}
		if (d->m_telefrag == RA3_TELEFRAG_SWAP)
		{
			Object *partner = k + 1 < ids.size() ? TheGameLogic->findObjectByID(ids[k + 1]) : nullptr;
			if (!partner || partner->isEffectivelyDead())
			{
				if (logTpArrivals())
					fprintf(stderr, "[ra3chrono] frame %u swap without its pair: both recharges back\n", now);
				if (tp)
				{
					const RA3SpecialPowerTemplate *sp = tp->getSpecialPowerTemplate();
					if (sp && !sp->ra3SharedSync() && !sp->isSharedNSync())
						tp->setReadyFrame(TheGameLogic->getFrame());
				}
				store->ra3Refund();
				// (7D51A2, 7D51B1, E2: 745940 with FALSE) it stays, but stops
				if (AIUpdateInterface *ai = arrivesInTurn() ? o->getAI() : nullptr)
				{
					const RA3Orders::AsCommand asCommand;
					RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
				}
				return FALSE;
			}
			j.from = *o->getPosition();
			j.to = *partner->getPosition();
			j.partner = partner->getID();
			const Bool after = goneShowsTargetFX();
			if (!after && ra3TpUpdSwitch(CSE_LOGIC_ENV("CSE_RA3_CHRONOSWAP_FX_OLD")) && d->m_ra3TriggerFX)
			{
				SageFXList::doFXPos(d->m_ra3TriggerFX, partner->getPosition());
				SageFXList::doFXPos(d->m_ra3TriggerFX, o->getPosition());
			}
			ra3Vanish(j, partner);
			if (after && d->m_ra3TargetFX)
				SageFXList::doFXPos(d->m_ra3TargetFX, partner->getPosition());
			ra3Vanish(j, o);
			if (after && d->m_ra3TargetFX)
				SageFXList::doFXPos(d->m_ra3TargetFX, o->getPosition());
			break;
		}
		if (!goneShowsTargetFX() && ra3TpUpdSwitch(CSE_LOGIC_ENV("CSE_RA3_CHRONOSWAP_FX_OLD")) && d->m_ra3TriggerFX)
			SageFXList::doFXPos(d->m_ra3TriggerFX, o->getPosition());
		ra3Vanish(j, o);
		if (goneShowsTargetFX() && d->m_ra3TargetFX)
			SageFXList::doFXPos(d->m_ra3TargetFX, o->getPosition());
	}
	if (ra3TpRiftShaderOn() && d->m_ra3RiftShader.isNotEmpty())
		ra3TpShowInRift(j.ids, d->m_ra3RiftShader);
	if (logTpArrivals())
		fprintf(stderr, "[ra3chrono] frame %u first wake: %u gone, back at %u\n", now, (unsigned)j.ids.size(), now + (UnsignedInt)delay);
	j.stage = 1;
	j.frame = now + (UnsignedInt)delay;
	return TRUE;
}

/// CSE_RA3_TELEPORT_ARRIVE_OLD=1: all are put back, then all hit what they touch, then all are looked at; bridges and shots as the rest
Bool RA3TeleportStoredObjectsUpdate::arrivesInTurn()
{
	return ra3TpLandOn() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_TELEPORT_ARRIVE_OLD"));
}

/// (7A7FC0) one that cannot stand where it came down is crushed
void RA3TeleportStoredObjectsUpdate::ra3CrushedByGround(Object *o) const
{
	if (!RA3Pathfinder::ra3ChronoTerrainKillOn() || o->isEffectivelyDead() || RA3Pathfinder::get()->ra3ChronoArrivalLegal(o))
		return;
	if (logTpArrivals())
		fprintf(stderr, "[ra3chrono] frame %u %s %u crushed by illegal arrival terrain at %.1f %.1f\n", TheGameLogic->getFrame(),
			o->getTemplate()->getName().str(), (unsigned)o->getID(), o->getPosition()->x, o->getPosition()->y);
	ra3TpKill(o, getObject());
}

static Bool isBridgePart(const Object *o)
{
	static const Int bits[] = { RA3GameObjectTemplate::kindOfBit("BRIDGE"), RA3GameObjectTemplate::kindOfBit("BRIDGE_SEGMENT"),
		RA3GameObjectTemplate::kindOfBit("BRIDGE_ENDCAP") };
	const RA3GameObjectTemplate &kinds = RA3GameObjectTemplate::of(o->getTemplate());
	for (const Int bit : bits)
		if (bit >= 0 && kinds.hasKindOfBit(bit))
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (7D4740, E1) who stands there is looked for once. A bridge and its parts come back where they are, and no more. Then the others in the order they were
	* stored: each is put back, as far from the place it goes to as it was from the other, hits what its shape touches, and is crushed if it cannot stand
	* there; the second of a swap comes back, where the first was, and is looked at in the first one's turn. A shot goes down where it comes back (7CABF0) */
//-------------------------------------------------------------------------------------------------
void RA3TeleportStoredObjectsUpdate::ra3ComeBack(Job &j, RA3StoreObjectsSpecialPower *store, UnsignedInt frames)
{
	const RA3TeleportStoredObjectsUpdateModuleData *d = data();
	const std::vector<ObjectID> there = store != nullptr ? standingAt(j.to, store->ra3Radius()) : std::vector<ObjectID>();
	auto putBack = [&](size_t k, Coord3D to, Bool stays) -> Object *		// (stays: to is where it comes, its height too)
	{
		Object *o = TheGameLogic->findObjectByID(j.ids[k]);
		if (o == nullptr)
			return nullptr;
		PathfindLayerEnum layer = LAYER_GROUND;
		if (!stays)
			to.z = ra3TpStandZ(to, layer);
		layer = TheTerrainLogic->getHighestLayerForDestination(&to);		// (7CABF0: 85FA40)
		ra3Appear(o, to, frames, k < j.wasIndestructible.size() ? j.wasIndestructible[k] : FALSE);
		o->setLayer(layer);
		if (d->m_ra3TargetFX && ra3TpUpdSwitch(CSE_LOGIC_ENV("CSE_RA3_CHRONOSWAP_FX_OLD")))
			SageFXList::doFXPos(d->m_ra3TargetFX, &to);
		if (RA3BezierProjectileUpdate *shot = o->isKindOf(KINDOF_PROJECTILE) || o->isKindOf(KINDOF_SMALL_MISSILE) ? RA3BezierProjectileUpdate::of(o) : nullptr)
		{
			Coord3D below = to;
			below.z = TheTerrainLogic->getLayerHeight(to.x, to.y, TheTerrainLogic->getHighestLayerForDestination(&to), nullptr, true);
			shot->ra3ComesDown(below);
		}
		if (logTpArrivals())
			fprintf(stderr, "[ra3chrono] frame %u appears %s %u\n", TheGameLogic->getFrame(), o->getTemplate()->getName().str(), (unsigned)o->getID());
		if (RA3HordeContain *squad = RA3HordeContain::of(o))
			squad->membersTeleport(to, o->getOrientation());
		return o;
	};
	std::vector<Bool> bridge(j.ids.size(), FALSE);
	for (size_t k = 0; k < j.ids.size(); ++k)
		if (const Object *o = TheGameLogic->findObjectByID(j.ids[k]))
			if (isBridgePart(o))
			{
				bridge[k] = TRUE;
				putBack(k, *o->getPosition(), TRUE);
			}
	for (size_t k = 0; k < j.ids.size(); ++k)
	{
		const Object *was = TheGameLogic->findObjectByID(j.ids[k]);
		if (was == nullptr || bridge[k] || j.ids[k] == j.partner)
			continue;
		Coord3D to = *was->getPosition();
		to.x += j.to.x - j.from.x;
		to.y += j.to.y - j.from.y;
		to.z += j.to.z - j.from.z;
		Object *o = putBack(k, to, FALSE);
		if (j.partner != INVALID_ID)
		{
			for (size_t other = 0; other < j.ids.size(); ++other)
				if (j.ids[other] == j.partner)
					if (Object *second = putBack(other, j.from, TRUE))		// (case 3: 7CABF0 is given +36, as it was: no height is looked for)
						ra3CrushedByGround(second);
		}
		else
			landOn(std::vector<ObjectID>(1, j.ids[k]), there);
		if (o == TheGameLogic->findObjectByID(j.ids[k]))
			ra3CrushedByGround(o);
	}
	if (logTpArrivals())
		fprintf(stderr, "[ra3chrono] frame %u second wake: %u back, paralysed %u frames\n", TheGameLogic->getFrame(), (unsigned)j.ids.size(), frames);
}

void RA3TeleportStoredObjectsUpdate::ra3SecondWake(Job &j)
{
	const RA3TeleportStoredObjectsUpdateModuleData *d = data();
	RA3StoreObjectsSpecialPower *store = RA3StoreObjectsSpecialPower::findByLink(getObject(), j.link);
	Real secs = d->m_ra3FadeInTime;
	if (d->m_ra3FadeScale != 0.0f)
	{
		const Real dx = j.to.x - j.from.x, dy = j.to.y - j.from.y, dz = j.to.z - j.from.z;
		const Real dist = sqrtf(dx * dx + dy * dy + dz * dz);
		secs = ceilf(dist / d->m_ra3FadeScale) * secs;
	}
	const UnsignedInt frames = (UnsignedInt)(Int)(15.0f * secs);
	if (arrivesInTurn())
	{
		ra3ComeBack(j, store, frames);
		if (store)
		{
			store->ra3ClearStore();
			store->ra3ForgetPlace();
			store->ra3KillFx();
		}
		return;
	}
	const Bool lands = ra3TpLandOn();
	const std::vector<ObjectID> there = lands && store != nullptr ? standingAt(j.to, store->ra3Radius()) : std::vector<ObjectID>();
	std::vector<ObjectID> back;
	std::vector<size_t> order;
	for (size_t k = 0; k < j.ids.size(); ++k)
		order.push_back(k);
	if (j.partner != INVALID_ID && RA3StoreObjectsSpecialPower::ra3AppearOrderOn())
		std::stable_partition(order.begin(), order.end(), [&j](size_t k) { return j.ids[k] != j.partner; });
	for (size_t n = 0; n < order.size(); ++n)
	{
		const size_t k = order[n];
		Object *o = TheGameLogic->findObjectByID(j.ids[k]);
		if (!o)
			continue;
		Coord3D to = *o->getPosition();
		if (o->getID() == j.partner)
			to = j.from;
		else
		{
			to.x += j.to.x - j.from.x;
			to.y += j.to.y - j.from.y;
		}
		PathfindLayerEnum layer = LAYER_GROUND;
		if (lands)
		{
			if (o->getID() != j.partner)
				to.z += j.to.z - j.from.z;
			to.z = ra3TpStandZ(to, layer);
		}
		else
			to.z = ra3TpSurfaceZ(to);
		ra3Appear(o, to, frames, k < j.wasIndestructible.size() ? j.wasIndestructible[k] : FALSE);
		if (lands)
			o->setLayer(layer);
		if (d->m_ra3TargetFX && ra3TpUpdSwitch(CSE_LOGIC_ENV("CSE_RA3_CHRONOSWAP_FX_OLD")))
			SageFXList::doFXPos(d->m_ra3TargetFX, &to);
		if (logTpArrivals())
			fprintf(stderr, "[ra3chrono] frame %u appears %s %u\n", TheGameLogic->getFrame(), o->getTemplate()->getName().str(), (unsigned)o->getID());
		if (RA3HordeContain *squad = RA3HordeContain::of(o))
			squad->membersTeleport(to, o->getOrientation());
		back.push_back(j.ids[k]);
	}
	if (logTpArrivals())
		fprintf(stderr, "[ra3chrono] frame %u second wake: %u back, paralysed %u frames\n", TheGameLogic->getFrame(), (unsigned)back.size(), frames);
	if (lands)
		landOn(back, there);
	else if (!back.empty())
		arrived(back, FALSE);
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
				if (logTpArrivals())
					fprintf(stderr, "[ra3chrono] frame %u %s %u crushed by illegal arrival terrain at %.1f %.1f\n",
					        TheGameLogic->getFrame(), o->getTemplate()->getName().str(), (unsigned)o->getID(),
					        o->getPosition()->x, o->getPosition()->y);
				ra3TpKill(o, getObject());
			}
		}
	}
	if (store)
	{
		store->ra3ClearStore();
		store->ra3ForgetPlace();
		store->ra3KillFx();
	}
}

void RA3TeleportStoredObjectsUpdate::ra3Vanish(Job &j, Object *o)
{
	BodyModuleInterface *body = o->getBodyModule();
	j.ids.push_back(o->getID());
	j.wasIndestructible.push_back(body ? body->isIndestructible() : FALSE);
	if (body)
		body->setIndestructible(TRUE);
	o->setStatus(MAKE_OBJECT_STATUS_MASK3(OBJECT_STATUS_MASKED, OBJECT_STATUS_UNSELECTABLE, OBJECT_STATUS_NO_COLLISIONS), TRUE);
	if (ra3TpRiftPhaseCollideOn())
	{
		RA3WeaponStatuses::setByEngine(o, "NOT_IN_WORLD", TRUE);
		if (TheAI && TheAI->pathfinder())
		{
			TheAI->pathfinder()->removeObjectFromPathfindMap(o);
			TheAI->pathfinder()->removePos(o);
			TheAI->pathfinder()->removeGoal(o);
		}
	}
	const Bool lives = !o->isEffectivelyDead();		// (7CAA70 E1: the dead are only taken out of the world)
	if (lives)
		o->setDisabled(DISABLED_PARALYZED);
	if (lives && RA3ObjectExtension::userParalyzed() != DISABLED_PARALYZED)	// (7CAA70, E1: 4, then 1)
		o->setDisabled(RA3ObjectExtension::userParalyzed());
	TheGameLogic->deselectObject(o, PLAYERMASK_ALL, TRUE);
	if (AIUpdateInterface *ai = lives ? o->getAI() : nullptr)
		{
			const RA3Orders::AsCommand asCommand;	// (7CAA70 -> 787500)
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
		}
	if (Drawable *draw = o->getDrawable())
		draw->setDrawableHidden(TRUE);
}

void RA3TeleportStoredObjectsUpdate::ra3Appear(Object *o, const Coord3D &to, UnsignedInt frames, Bool wasIndestructible)
{
	const Bool phaseCollide = ra3TpRiftPhaseCollideOn() && RA3WeaponStatuses::isOn(o, "NOT_IN_WORLD");
	if (ra3TpRiftPhaseCollideOn())
		RA3WeaponStatuses::setByEngine(o, "NOT_IN_WORLD", FALSE);
	o->setStatus(MAKE_OBJECT_STATUS_MASK3(OBJECT_STATUS_MASKED, OBJECT_STATUS_UNSELECTABLE, OBJECT_STATUS_NO_COLLISIONS), FALSE);
	if (Drawable *draw = o->getDrawable())
	{
		draw->setDrawableHidden(FALSE);
		RA3DrawableExtension::setRiftShader(draw, nullptr);
		// (7CABF0 -> 51A170, E1) from nothing to all of it in the frames it is paralyzed. CSE_RA3_CHRONO_FADE_IN_OLD=1: there at once
		if (frames > 0 && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_CHRONO_FADE_IN_OLD")))
			draw->fadeIn(frames);
	}
	if (BodyModuleInterface *body = o->getBodyModule())
		body->setIndestructible(wasIndestructible);
	o->setPosition(&to);
	RA3AttachUpdate::placedAtOnce(o);		// (7CABF0 -> 745940)
	if (phaseCollide && TheAI && TheAI->pathfinder() && !o->isEffectivelyDead())		// (a body holds no place)
	{
		TheAI->pathfinder()->addObjectToPathfindMap(o);
		TheAI->pathfinder()->updatePos(o, o->getPosition());
	}
	o->clearDisabled(DISABLED_PARALYZED);
	const DisabledType user = RA3ObjectExtension::userParalyzed();
	if (user != DISABLED_PARALYZED)
		o->clearDisabled(user);
	if (frames > 0 && !o->isEffectivelyDead())
	{
		o->setDisabledUntil(DISABLED_PARALYZED, TheGameLogic->getFrame() + frames);
		if (user != DISABLED_PARALYZED)		// (7CABF0, E1: 4, then 1)
			o->setDisabledUntil(user, TheGameLogic->getFrame() + frames);
	}
}

void RA3TeleportStoredObjectsUpdate::onDelete()
{
	for (const Job &j : m_jobs)
		if (j.kind == RIFT_RETURN)
			for (size_t k = 0; k < j.ids.size(); ++k)
				if (Object *o = TheGameLogic->findObjectByID(j.ids[k]))
				{
					setOutOfTime(o, FALSE);
					if (BodyModuleInterface *body = o->getBodyModule())
						body->setIndestructible(k < j.wasIndestructible.size() ? j.wasIndestructible[k] : FALSE);
				}
	// (E1: the original's bug, kept) those on their way are lost with this module: nothing of its own runs as it is deleted (its tables C278B0, C27780;
	// 6EA260 only frees it), and only its update brings anyone back (7D9E50 -> 7D4740 -> 7CABF0). CSE_RA3_CHRONO_RESCUE_OLD=1: they are put back
	const char *rescueOld = CSE_LOGIC_ENV("CSE_RA3_CHRONO_RESCUE_OLD");
	const Bool rescues = Sage::tiberiumGame() || !RA3Pathfinder::ra3Rules4Game() || TheGameLogic->isClearingGameData() ||
		(rescueOld != nullptr && rescueOld[0] == '1');
	for (const Job &j : m_jobs)
		if (rescues && j.kind == RA3_TELEPORT && j.stage == 1)
			for (size_t k = 0; k < j.ids.size(); ++k)
				if (Object *o = TheGameLogic->findObjectByID(j.ids[k]))
					ra3Appear(o, *o->getPosition(), 0, k < j.wasIndestructible.size() ? j.wasIndestructible[k] : FALSE);
	m_jobs.clear();
	UpdateModule::onDelete();
}

void RA3TeleportStoredObjectsUpdate::crc( Xfer *xfer ) { UpdateModule::crc( xfer ); }

void RA3TeleportStoredObjectsUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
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
		xfer->xferInt( &j.link );
		xfer->xferBool( &j.fromStoreModule );
		xfer->xferCoord3D( &j.from );
		xfer->xferInt( &j.stage );
		xfer->xferObjectID( &j.partner );
	}
}

void RA3TeleportStoredObjectsUpdate::loadPostProcess() { UpdateModule::loadPostProcess(); }
