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

#include "GameLogic/Module/RA3WeaponScatterEffectUpdate.h"
#include "GameLogic/Module/RA3LaserScatterUpdate.h"
#include "Common/DrawModule.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/RA3ShapeTest.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace
{
void parseScatterFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

bool logScatter()
{
	static const bool on = getenv("GGC_RA3_SCATTER") && getenv("GGC_RA3_SCATTER")[0] == '1';
	return on;
}

Real ra3NodeReach(const WeaponTemplate *w)
{
	const Real minHeight = RA3WeaponTemplate::of(w).getRA3RangeBonusMinHeight();
	Real reach = w->getUnmodifiedAttackRange() - 5.0f;
	if (0.0f >= minHeight)
		reach += RA3WeaponTemplate::of(w).getRA3RangeBonus() - minHeight * RA3WeaponTemplate::of(w).getRA3RangeBonusPerFoot();
	return reach < 0.0f ? 0.0f : reach;
}

Bool ra3NodeSees(Object *node, Object *o)
{
	// (719630, E1) a SUBMARINE is looked for where it is, not at its top
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SCATTER_BORN_OLD");
	const Bool low = !(old != nullptr && old[0] == '1') && Sage::isRedAlert3Family() && RA3GameObjectTemplate::isNamedKindOf(o->getTemplate(), "SUBMARINE");
	if (!ThePartitionManager->isClearLineOfSightTerrain(node, *node->getPosition(), low ? nullptr : o, *o->getPosition()))
		return FALSE;
	ObjectID blocker = INVALID_ID;
	return !RA3AI::attackViewBlocked(node, *node->getPosition(), o, *o->getPosition(), &blocker);
}

Bool ra3ScatterLineOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SCATTER_LINE_OLD");
	return !(old != nullptr && old[0] == '1');
}

Bool ra3Slab(Real p, Real d, Real lo, Real hi, Real &t0, Real &t1)
{
	if (d == 0.0f)
		return p >= lo && p <= hi;
	Real u0 = (lo - p) / d, u1 = (hi - p) / d;
	if (u0 > u1)
	{
		const Real u = u0;
		u0 = u1;
		u1 = u;
	}
	if (u0 > t0)
		t0 = u0;
	if (u1 < t1)
		t1 = u1;
	return t0 <= t1;
}

Bool ra3SegmentMeets(const RA3ShapeTest::Placed &s, const Coord3D &a, const Coord3D &b)
{
	Real t0 = 0.0f, t1 = 1.0f;
	if (!ra3Slab(a.z, b.z - a.z, s.zLo, s.zHi, t0, t1))
		return FALSE;
	const Real ax = a.x - s.x, ay = a.y - s.y, dx = b.x - a.x, dy = b.y - a.y;
	if (s.type == GEOMETRY_BOX)
	{
		const Real lu = ax * s.c + ay * s.s, lv = ay * s.c - ax * s.s;
		const Real du = dx * s.c + dy * s.s, dv = dy * s.c - dx * s.s;
		return ra3Slab(lu, du, -s.major, s.major, t0, t1) && ra3Slab(lv, dv, -s.minor, s.minor, t0, t1);
	}
	const Real qa = dx * dx + dy * dy, qb = 2.0f * (ax * dx + ay * dy), qc = ax * ax + ay * ay - s.major * s.major;
	if (qa == 0.0f)
		return qc <= 0.0f;
	const Real disc = qb * qb - 4.0f * qa * qc;
	if (disc < 0.0f)
		return FALSE;
	const Real root = sqrtf(disc);
	const Real u0 = (-qb - root) / (2.0f * qa), u1 = (-qb + root) / (2.0f * qa);
	return (u0 > t0 ? u0 : t0) <= (u1 < t1 ? u1 : t1);
}

/** 986130, 9386E0 (E1) the line against one shape's surface: a sphere is a ball; a round one that has the whole line within it does not stop
	* it, nor one the line leaves through its top or bottom. Whether it comes in by one of these is asked round the object's own middle, not the shape's:
	* the original's oddity. A box as ra3SegmentMeets has it. GGC_RA3_SCATTER_SHAPE_OLD=1: a sphere is an upright
	* cylinder, and being within counts */
Bool ra3LineStops(const RA3ShapeTest::Placed &s, const Coord3D &a, const Coord3D &b, const Coord3D &middle)
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SCATTER_SHAPE_OLD");
	if (s.type == GEOMETRY_BOX || !Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1'))
		return ra3SegmentMeets(s, a, b);
	const Bool ball = s.type == GEOMETRY_SPHERE;
	const Coord3D way = { b.x - a.x, b.y - a.y, b.z - a.z };
	const Coord3D from = { a.x - s.x, a.y - s.y, a.z - (ball ? 0.5f * (s.zLo + s.zHi) : s.zLo) };
	const Real height = s.zHi - s.zLo, r2 = s.major * s.major;
	if (!ball)
	{
		// into its top from above, its bottom from below
		const Real LEVEL = 0.001f;
		const Bool above = from.z > height && way.z < -LEVEL, below = from.z < 0.0f && way.z > LEVEL;
		if (above || below)
		{
			const Real t = ((above ? height : 0.0f) - from.z) / way.z;
			const Real x = a.x - middle.x + way.x * t, y = a.y - middle.y + way.y * t;
			if (t <= 1.0f && x * x + y * y < r2)
				return TRUE;
		}
	}
	const Real wz = ball ? way.z : 0.0f, fz = ball ? from.z : 0.0f;
	const Real len2 = way.x * way.x + way.y * way.y + wz * wz;
	const Real along = from.x * way.x + from.y * way.y + fz * wz;
	const Real under = along * along - (from.x * from.x + from.y * from.y + fz * fz - r2) * len2;
	if (len2 == 0.0f || under < 0.0f)
		return FALSE;
	const Real root = sqrtf(under);
	for (const Real t : { (-along - root) / len2, (-along + root) / len2 })
	{
		if (t < 0.0f || (!ball && t == 0.0f))
			continue;
		if (ball)
			return t < 1.0f;
		const Real z = from.z + way.z * t;
		if (z >= 0.0f && z <= height)
			return t <= 1.0f;
	}
	return FALSE;
}

Bool ra3TerrainClamp(const Coord3D &a, Coord3D &b)
{
	const Real dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
	const Real len = sqrtf(dx * dx + dy * dy);
	Int n = (Int)ceilf(len / 2.5f);
	if (n < 1)
		n = 1;
	Real before = 0.0f;
	for (Int k = 1; k <= n; ++k)
	{
		const Real t = (Real)k / (Real)n;
		if (a.z + t * dz >= TheTerrainLogic->getGroundHeight(a.x + t * dx, a.y + t * dy) - 0.01f)
		{
			before = t;
			continue;
		}
		Real lo = before, hi = t;
		for (Int h = 0; h < 12; ++h)
		{
			const Real mid = (lo + hi) * 0.5f;
			if (a.z + mid * dz < TheTerrainLogic->getGroundHeight(a.x + mid * dx, a.y + mid * dy) - 0.01f)
				hi = mid;
			else
				lo = mid;
		}
		b.x = a.x + hi * dx;
		b.y = a.y + hi * dy;
		b.z = a.z + hi * dz;
		return TRUE;
	}
	return FALSE;
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3WeaponScatterEffectUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Weapon",        INI::parseAsciiString,         nullptr, offsetof( RA3WeaponScatterEffectUpdateModuleData, m_weaponName ) },
		{ "Amount",        INI::parseInt,                 nullptr, offsetof( RA3WeaponScatterEffectUpdateModuleData, m_amount ) },
		{ "Delay",         INI::parseDurationUnsignedInt, nullptr, offsetof( RA3WeaponScatterEffectUpdateModuleData, m_delay ) },
		{ "Filter",        parseScatterFilter,            nullptr, offsetof( RA3WeaponScatterEffectUpdateModuleData, m_filter ) },
		{ "RA3Scatter3D",  INI::parseBool,                nullptr, offsetof( RA3WeaponScatterEffectUpdateModuleData, m_ra3Scatter3D ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3WeaponScatterEffectUpdate *RA3WeaponScatterEffectUpdate::s_ra3Firing = nullptr;

RA3WeaponScatterEffectUpdate::RA3WeaponScatterEffectUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData ), m_excluded(INVALID_ID), m_endFrame(0)
{
	const UnsignedInt delay = getRA3WeaponScatterEffectUpdateModuleData()->m_delay;
	setWakeFrame(getObject(), delay > 0 ? UPDATE_SLEEP(delay) : UPDATE_SLEEP_NONE);
	if (s_ra3Firing != nullptr && ra3PickOn())
	{
		m_ra3Taken = s_ra3Firing->m_ra3Picks;
		m_excluded = s_ra3Firing->m_ra3FiringID;
	}
}

RA3WeaponScatterEffectUpdate::~RA3WeaponScatterEffectUpdate() {}

static Bool bornAsOriginal()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SCATTER_BORN_OLD");
	return Sage::isRedAlert3Family() && RA3WeaponScatterEffectUpdate::ra3PickOn() && !(old != nullptr && old[0] == '1');
}

/** (775560, E1) its main target is the first there whose circle it stands in (reach 0, 2D), an enemy or a neutral, on the map, that its filter takes; when
	* that one deflects what comes at it, there is none, nor when the shot hit a friend. One another node's shot made has that shot's target (78A7C0), none
	* when it was at a place. Then, with no ScatterDelay, it scatters at once (727270 -> 7BD5D0) */
void RA3WeaponScatterEffectUpdate::ra3Made(const Object *victim)
{
	if (!bornAsOriginal())
	{
		if (victim != nullptr)
			setExcluded(victim->getID());
		return;
	}
	const RA3WeaponScatterEffectUpdateModuleData *d = getRA3WeaponScatterEffectUpdateModuleData();
	Object *self = getObject();
	if (s_ra3Firing == nullptr)
	{
		m_excluded = INVALID_ID;
		const Coord3D at = *self->getPosition();
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&at, 100.0f, FROM_BOUNDINGSPHERE_2D, nullptr, ITER_FASTEST);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o; o = iter->next())
		{
			Coord3D middle;
			Real radius;
			RA3ShapeTest::boundingSphere(o, middle, radius);
			const Real dx = middle.x - at.x, dy = middle.y - at.y;
			// (6FC830: of the projectiles only a small missile is in the grid)
			if (o == self || o->isOffMap() || (o->isKindOf(KINDOF_PROJECTILE) && !o->isKindOf(KINDOF_SMALL_MISSILE)) || o->isKindOf(KINDOF_INERT) ||
				dx * dx + dy * dy > radius * radius || self->getRelationship(o) == ALLIES || !d->m_filter.matches(o, self))
				continue;
			if (!RA3WeaponStatuses::isOn(o, "DEFLECT_INCOMING_FIRE"))
				m_excluded = o->getID();
			break;
		}
		if (logScatter())
			fprintf(stderr, "[ra3scatter] frame %u node %u made: main %u (the shot hit %u)\n", TheGameLogic->getFrame(), (unsigned)self->getID(),
					(unsigned)m_excluded, victim != nullptr ? (unsigned)victim->getID() : 0u);
	}
	else if (RA3LaserScatterUpdate *beam = RA3LaserScatterUpdate::of(self))
	{
		// (78A7C0, 6F2F00, E1) its beam is from what the other one scattered from, or, with that gone, from the other one
		const Object *scattered = s_ra3Firing->getObject();
		const Object *from = s_ra3Firing->m_excluded != INVALID_ID ? TheGameLogic->findObjectByID(s_ra3Firing->m_excluded) : nullptr;
		if (from == nullptr)
			from = scattered;
		Coord3D there;
		from->getGeometryInfo().getCenterPosition(*from->getPosition(), there);
		beam->activateScatterLaser(from->getID(), there);
		beam->scheduleDestroyAfterLifetime();
		m_lit = TRUE;
	}
	if (d->m_delay == 0 && m_endFrame == 0)
	{
		const UpdateSleepTime sleep = update();
		setWakeFrame(self, sleep);
	}
}

RA3WeaponScatterEffectUpdate *RA3WeaponScatterEffectUpdate::of( const Object *obj )
{
	static const NameKeyType key = NAMEKEY("RA3WeaponScatterEffectUpdate");
	return obj ? static_cast<RA3WeaponScatterEffectUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

Bool RA3WeaponScatterEffectUpdate::ra3PickOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_SCATTER_PICK_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

void RA3WeaponScatterEffectUpdate::activateBeamTo(Object *target, const Coord3D &fallbackPos)
{
	Coord3D to = fallbackPos;
	if (target)
		target->getGeometryInfo().getCenterPosition(*target->getPosition(), to);
	if (RA3LaserScatterUpdate *ls = RA3LaserScatterUpdate::of(getObject()))
	{
		ls->activateScatterLaser(target ? target->getID() : INVALID_ID, to);
		return;
	}
	if (Drawable *draw = getObject()->getDrawable())
	{
		for (DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
			if (LaserBeamDrawInterface *li = (*dm)->getLaserBeamDrawInterface())
				li->activateLaser(-1, PRIMARY_WEAPON, target ? target->getID() : INVALID_ID, to, LOGICFRAMES_PER_SECOND, 0);
	}
}

UpdateSleepTime RA3WeaponScatterEffectUpdate::update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_endFrame == 0)
	{
		scatter();
		if (bornAsOriginal())
		{
			// (7BCD70's end, E1) no beam ends here: it is gone at once
			m_endFrame = ~0u;
			if (!m_lit)
				getObject()->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
			return UPDATE_SLEEP_FOREVER;
		}
		if (RA3LaserScatterUpdate *ls = RA3LaserScatterUpdate::of(getObject()))
		{
			ls->scheduleDestroyAfterLifetime();
			m_endFrame = ~0u;
			return UPDATE_SLEEP_FOREVER;
		}
		m_endFrame = now + LOGICFRAMES_PER_SECOND;
		return UPDATE_SLEEP(m_endFrame - now);
	}
	if (m_endFrame == ~0u)
		return UPDATE_SLEEP_FOREVER;
	if (now < m_endFrame)
		return UPDATE_SLEEP(m_endFrame - now);
	TheGameLogic->destroyObject(getObject());
	return UPDATE_SLEEP_FOREVER;
}

void RA3WeaponScatterEffectUpdate::scatter()
{
	if (ra3PickOn())
	{
		ra3Scatter();
		return;
	}
	const RA3WeaponScatterEffectUpdateModuleData *d = getRA3WeaponScatterEffectUpdateModuleData();
	if (d->m_amount <= 0 || d->m_weaponName.isEmpty() || !TheWeaponStore)
		return;
	const WeaponTemplate *wt = TheWeaponStore->findWeaponTemplate(d->m_weaponName);
	if (!wt)
		return;
	Object *self = getObject();
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(self->getPosition(), wt->getUnmodifiedAttackRange(),
	                                                                        FROM_BOUNDINGSPHERE_2D, nullptr, ITER_SORTED_NEAR_TO_FAR);
	MemoryPoolObjectHolder hold(iter);
	Int count = 0;
	for (Object *target = iter->first(); target && count < d->m_amount; target = iter->next())
	{
		if (target == self || target->getID() == m_excluded || target->isEffectivelyDead() ||
		    target->isKindOf(KINDOF_PROJECTILE) || target->isKindOf(KINDOF_INERT) || self->getRelationship(target) != ENEMIES ||
		    !d->m_filter.matches(target, self))
			continue;
		TheWeaponStore->createAndFireTempWeapon(wt, self, target);
		++count;
		activateBeamTo(target, *target->getPosition());
		if (logScatter())
		{
			fprintf(stderr, "[ra3scatter] frame %u %s: %s at %s (%.0f %.0f)\n", TheGameLogic->getFrame(), self->getTemplate()->getName().str(),
			        wt->getName().str(), target->getTemplate()->getName().str(), target->getPosition()->x, target->getPosition()->y);
			fflush(stderr);
		}
	}
}

void RA3WeaponScatterEffectUpdate::ra3Scatter()
{
	const RA3WeaponScatterEffectUpdateModuleData *d = getRA3WeaponScatterEffectUpdateModuleData();
	Object *self = getObject();
	Object *mainTarget = m_excluded != INVALID_ID ? TheGameLogic->findObjectByID(m_excluded) : nullptr;
	const WeaponTemplate *wt = d->m_weaponName.isEmpty() || !TheWeaponStore ? nullptr : TheWeaponStore->findWeaponTemplate(d->m_weaponName);
	if (mainTarget != nullptr)
		self->setPosition(mainTarget->getPosition());
	if (mainTarget == nullptr || mainTarget->isKindOf(KINDOF_STRUCTURE) || wt == nullptr)
	{
		if (logScatter())
		{
			fprintf(stderr, "[ra3scatter] frame %u node %u none: %s\n", TheGameLogic->getFrame(), (unsigned)self->getID(),
					mainTarget == nullptr ? "no main target" : wt == nullptr ? "no weapon" : "a structure");
			fflush(stderr);
		}
		return;
	}
	const Coord3D c = *mainTarget->getPosition();
	const Real r = ra3NodeReach(wt);
	const UnsignedInt amount = (UnsignedByte)d->m_amount;
	m_ra3Picks.clear();
	if (logScatter())
		fprintf(stderr, "[ra3scatter] frame %u node %u main %u at %.3f %.3f %.3f reach %.3f amount %u taken %u 3d %d\n", TheGameLogic->getFrame(),
				(unsigned)self->getID(), (unsigned)mainTarget->getID(), c.x, c.y, c.z, r, amount, (unsigned)m_ra3Taken.size(), d->m_ra3Scatter3D ? 1 : 0);
	ra3Collect(mainTarget, c, r, amount, ENEMIES);
	const size_t first = m_ra3Picks.size();
	if (m_ra3Picks.size() < amount)
		ra3Collect(mainTarget, c, r, amount, NEUTRAL);
	const size_t objects = m_ra3Picks.size();
	if (m_ra3Picks.size() < amount)
	{
		std::vector<Object *> around;
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&c, r + 100.0f, FROM_BOUNDINGSPHERE_2D, nullptr, ITER_FASTEST);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o; o = iter->next())
			if (o != self && o != mainTarget && !o->isEffectivelyDead() && !o->isOffMap() && RA3ShapeTest::sphereTest(o, c, r))
				around.push_back(o);
		while (m_ra3Picks.size() < amount)
		{
			Int tries = 0;
			RA3Pick p;
			p.id = INVALID_ID;
			p.pos = ra3Point(c, r, around, &tries);
			m_ra3Picks.push_back(p);
			if (logScatter())
				fprintf(stderr, "[ra3scatter] frame %u node %u point %.3f %.3f %.3f tries %d\n", TheGameLogic->getFrame(), (unsigned)self->getID(),
						p.pos.x, p.pos.y, p.pos.z, tries);
		}
	}
	for (size_t k = 0; k < m_ra3Picks.size(); ++k)
	{
		const RA3Pick p = m_ra3Picks[k];
		Object *target = p.id != INVALID_ID ? TheGameLogic->findObjectByID(p.id) : nullptr;
		if (logScatter())
		{
			fprintf(stderr, "[ra3scatter] frame %u node %u fires %u pass %d at %u %s (%.3f %.3f %.3f)\n", TheGameLogic->getFrame(),
					(unsigned)self->getID(), (unsigned)k, k < first ? 1 : k < objects ? 2 : 3, (unsigned)p.id,
					target ? target->getTemplate()->getName().str() : "-", p.pos.x, p.pos.y, p.pos.z);
			fflush(stderr);
		}
		s_ra3Firing = this;
		m_ra3FiringID = p.id;
		if (target)
			TheWeaponStore->createAndFireTempWeapon(wt, self, target);
		else
			TheWeaponStore->createAndFireTempWeapon(wt, self, &p.pos);
		s_ra3Firing = nullptr;
		m_ra3FiringID = INVALID_ID;
		if (!bornAsOriginal())
			activateBeamTo(target, p.pos);
	}
}

void RA3WeaponScatterEffectUpdate::ra3Collect(Object *mainTarget, const Coord3D &c, Real r, UnsignedInt amount, Int rel)
{
	const RA3WeaponScatterEffectUpdateModuleData *d = getRA3WeaponScatterEffectUpdateModuleData();
	Object *self = getObject();
	// (6FC830, 7BCD70, E1) a small missile can be picked, no other projectile. GGC_RA3_SCATTER_KINDS_OLD=1: none
	const char *kindsOld = GGC_LOGIC_ENV("GGC_RA3_SCATTER_KINDS_OLD");
	const Bool missiles = Sage::isRedAlert3Family() && !(kindsOld != nullptr && kindsOld[0] == '1');
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&c, r + 100.0f, FROM_BOUNDINGSPHERE_2D, nullptr, ITER_FASTEST);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (m_ra3Picks.size() >= amount)
			break;
		if (o == self || o == mainTarget || o->isEffectivelyDead() || o->isOffMap() ||
			(o->isKindOf(KINDOF_PROJECTILE) && !(missiles && o->isKindOf(KINDOF_SMALL_MISSILE))) || o->isKindOf(KINDOF_INERT) ||
			(Int)self->getRelationship(o) != rel || !RA3ShapeTest::sphereTest(o, c, r) || !d->m_filter.matches(o, self) || !ra3NodeSees(self, o))
			continue;
		RA3Pick p;
		p.id = o->getID();
		p.pos = *o->getPosition();
		Bool taken = FALSE;
		for (const RA3Pick &t : m_ra3Taken)
			if (t.id == p.id && t.pos.x == p.pos.x && t.pos.y == p.pos.y && t.pos.z == p.pos.z)
				taken = TRUE;
		if (taken)
		{
			if (logScatter())
				fprintf(stderr, "[ra3scatter] frame %u node %u skips %u (fired at there)\n", TheGameLogic->getFrame(), (unsigned)self->getID(),
						(unsigned)p.id);
			continue;
		}
		m_ra3Picks.push_back(p);
	}
}

Coord3D RA3WeaponScatterEffectUpdate::ra3Point(const Coord3D &c, Real r, const std::vector<Object *> &around, Int *tries)
{
	const RA3WeaponScatterEffectUpdateModuleData *d = getRA3WeaponScatterEffectUpdateModuleData();
	Coord3D p = c;
	for (Int left = 20; left > 0; )
	{
		--left;
		++*tries;
		p.x = GameLogicRandomValueReal(-r, r);
		p.y = GameLogicRandomValueReal(-r, r);
		p.z = d->m_ra3Scatter3D ? GameLogicRandomValueReal(-r * 0.25f, r * 0.25f) : 0.0f;
		const Real l2 = p.x * p.x + p.y * p.y + p.z * p.z;
		if (l2 > r * r)
		{
			const Real inv = l2 == 0.0f ? 0.0f : 1.0f / sqrtf(l2);
			p.x = r * (inv * p.x);
			p.y = r * (inv * p.y);
			p.z = r * (inv * p.z);
		}
		p.x += c.x;
		p.y += c.y;
		p.z += c.z;
		if (!d->m_ra3Scatter3D)
		{
			p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
			FindPositionOptions fpo;
			fpo.minRadius = 0.0f;
			fpo.maxRadius = r;
			Coord3D found;
			if (!ThePartitionManager->findPositionAround(&p, &fpo, &found))
				continue;
			p = found;
		}
		if (ra3ScatterLineOn())
		{
			const Bool clamped = ra3TerrainClamp(c, p);
			const Object *met = nullptr;
			for (const Object *o : around)
			{
				for (Int k = 0, n = RA3ShapeTest::shapeCount(o); k < n && met == nullptr; ++k)
				{
					RA3ShapeTest::Placed s;
					RA3ShapeTest::placeForLine(o, k, s);
					if (ra3LineStops(s, c, p, *o->getPosition()))
						met = o;
				}
				if (met != nullptr)
					break;
			}
			if (logScatter())
				fprintf(stderr, "[ra3scatter] frame %u line try %d to %.3f %.3f %.3f ground %s met %u\n", TheGameLogic->getFrame(), *tries,
						p.x, p.y, p.z, clamped ? "clamped" : "clear", met != nullptr ? (unsigned)met->getID() : 0u);
			if (met == nullptr)
				return p;
			continue;
		}
		Bool behind = FALSE;
		const Real sx = p.x - c.x, sy = p.y - c.y, s2 = sx * sx + sy * sy;
		for (const Object *o : around)
		{
			const Real ox = o->getPosition()->x - c.x, oy = o->getPosition()->y - c.y;
			Real t = s2 > 0.0f ? (ox * sx + oy * sy) / s2 : 0.0f;
			t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
			const Real ex = ox - t * sx, ey = oy - t * sy, br = o->getGeometryInfo().getBoundingCircleRadius();
			if (ex * ex + ey * ey <= br * br)
			{
				behind = TRUE;
				break;
			}
		}
		if (!behind)
			return p;
	}
	return p;
}

void RA3WeaponScatterEffectUpdate::crc( Xfer *xfer ) { UpdateModule::crc( xfer ); }

void RA3WeaponScatterEffectUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferObjectID( &m_excluded );
	xfer->xferUnsignedInt( &m_endFrame );
	for ( std::vector<RA3Pick> *v : { &m_ra3Picks, &m_ra3Taken } )
	{
		UnsignedShort n = (UnsignedShort)v->size();
		xfer->xferUnsignedShort( &n );
		if ( xfer->getXferMode() == XFER_LOAD )
			v->resize( n );
		for ( UnsignedShort k = 0; k < n; ++k )
		{
			xfer->xferObjectID( &(*v)[k].id );
			xfer->xferCoord3D( &(*v)[k].pos );
		}
	}
}

void RA3WeaponScatterEffectUpdate::loadPostProcess() { UpdateModule::loadPostProcess(); }
