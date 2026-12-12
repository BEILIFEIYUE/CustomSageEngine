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

// RA3ScatterUpdate.cpp -- see RA3ScatterUpdate.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/Module/RA3ScatterUpdate.h"

#include "Common/DrawModule.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Weapon.h"
#include "Common/GlobalData.h"	// OpenCNC (rules 4, E212 12-08, 9-5 SCATTER_PICK)
#include "Common/LogicSwitch.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/RA3ShapeTest.h"
#include "GameLogic/TerrainLogic.h"
#include <cmath>

#include <cstdio>
#include <cstdlib>

namespace
{

void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

bool logScatter()
{
	// GGC_RA3_SCATTER=1: what each node fires at
	static const bool on = getenv("GGC_RA3_SCATTER") && getenv("GGC_RA3_SCATTER")[0] == '1';
	return on;
}

} // namespace

//-------------------------------------------------------------------------------------------------
void RA3ScatterUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Weapon",        INI::parseAsciiString,         nullptr, offsetof( RA3ScatterUpdateModuleData, m_weaponName ) },
		{ "Amount",        INI::parseInt,                 nullptr, offsetof( RA3ScatterUpdateModuleData, m_amount ) },
		{ "Delay",         INI::parseDurationUnsignedInt, nullptr, offsetof( RA3ScatterUpdateModuleData, m_delay ) },
		{ "LaserLifetime", INI::parseDurationUnsignedInt, nullptr, offsetof( RA3ScatterUpdateModuleData, m_laserLifetime ) },
		{ "Filter",        parseFilter,                   nullptr, offsetof( RA3ScatterUpdateModuleData, m_filter ) },
		{ "RA3Scatter3D",  INI::parseBool,                nullptr, offsetof( RA3ScatterUpdateModuleData, m_ra3Scatter3D ) },	// (rules 4, E212 12-08)
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3ScatterUpdate::RA3ScatterUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_excluded(INVALID_ID), m_endFrame(0)
{
	const UnsignedInt delay = getRA3ScatterUpdateModuleData()->m_delay;
	setWakeFrame(getObject(), delay > 0 ? UPDATE_SLEEP(delay) : UPDATE_SLEEP_NONE);
	// OpenCNC (rules 4, E212 12-08, 9-5 SCATTER_PICK: 78A7C0 / 7757E0, E1) made while a node fires (79F9F0 with [CE58A0] set): that
	// node's picks are its "fired at" table and the one it fires at its main target (the shot's victim is set again by WeaponEffect
	// when there is one)
	if (s_ra3Firing != nullptr && ra3PickOn())
	{
		m_ra3Taken = s_ra3Firing->m_ra3Picks;
		m_excluded = s_ra3Firing->m_ra3FiringID;
	}
}

//-------------------------------------------------------------------------------------------------
RA3ScatterUpdate::~RA3ScatterUpdate()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ScatterUpdate::update()
{
	const RA3ScatterUpdateModuleData *d = getRA3ScatterUpdateModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_endFrame == 0)
	{
		scatter();
		m_endFrame = now + (d->m_laserLifetime > 0 ? d->m_laserLifetime : 1);
		return UPDATE_SLEEP(m_endFrame - now);
	}
	if (now < m_endFrame)
		return UPDATE_SLEEP(m_endFrame - now);
	TheGameLogic->destroyObject(getObject());
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3ScatterUpdate::scatter()
{
	// OpenCNC (rules 4, E212 12-08, 9-5 SCATTER_PICK) the original's way
	if (ra3PickOn())
	{
		ra3Scatter();
		return;
	}
	const RA3ScatterUpdateModuleData *d = getRA3ScatterUpdateModuleData();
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
		// the beam from the node (for the eye)
		if (Drawable *draw = self->getDrawable())
		{
			Coord3D to;
			target->getGeometryInfo().getCenterPosition(*target->getPosition(), to);
			for (DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
				if (LaserBeamDrawInterface *li = (*dm)->getLaserBeamDrawInterface())
					li->activateLaser(-1, PRIMARY_WEAPON, target->getID(), to, d->m_laserLifetime, 0);
		}
		if (logScatter())
		{
			fprintf(stderr, "[ra3scatter] frame %u %s: %s at %s (%.0f %.0f)\n", TheGameLogic->getFrame(), self->getTemplate()->getName().str(),
			        wt->getName().str(), target->getTemplate()->getName().str(), target->getPosition()->x, target->getPosition()->y);
			fflush(stderr);
		}
	}
}

RA3ScatterUpdate *RA3ScatterUpdate::s_ra3Firing = nullptr;

//-------------------------------------------------------------------------------------------------
Bool RA3ScatterUpdate::ra3PickOn()
{
	// OpenCNC (rules 4, E212 12-08, the 12-07 order's 9-5: R48B-5 sct48, E1)
	const char *v = GGC_LOGIC_ENV("GGC_RA3_SCATTER_PICK_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

namespace
{
/// (E212) 6DC2A0(weapon, 0): AttackRange less 5, with its height bonus at a height of 0 (Weapon::getRA3Reach's arithmetic)
Real ra3NodeReach(const WeaponTemplate *w)
{
	const Real minHeight = w->getRA3RangeBonusMinHeight();
	Real reach = w->getUnmodifiedAttackRange() - 5.0f;
	if (0.0f >= minHeight)
		reach += w->getRA3RangeBonus() - minHeight * w->getRA3RangeBonusPerFoot();
	return reach < 0.0f ? 0.0f : reach;
}

/// (E212) C1CBFC (719630, r32 R32-04 (2), E2) for a node (no AI, no weapons: 7195A0 gives 0): the terrain's line, then 6A3DB0 -> 69FED0's
/// cells. STAND-IN: ours PartitionManager::isClearLineOfSightTerrain and RA3AI::attackViewBlocked (RA3FsmTable.cpp's attackViewBlocker)
Bool ra3NodeSees(Object *node, Object *o)
{
	if (!ThePartitionManager->isClearLineOfSightTerrain(node, *node->getPosition(), o, *o->getPosition()))
		return FALSE;
	ObjectID blocker = INVALID_ID;
	return !RA3AI::attackViewBlocked(node, *node->getPosition(), o, *o->getPosition(), &blocker);
}

/// OpenCNC (rules 4, E236 12-12, the third cycle's L5 9-5 SCATTER_LINE: R50-19 (3) = R50D-43; 724DB0, sct50.c E1) rules 4 and
/// GGC_RA3_SCATTER_LINE_OLD not 1 (only asked under SCATTER_PICK's pass 3)
Bool ra3ScatterLineOn()
{
	if (!TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SCATTER_LINE_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// (E236) the part [t0, t1] of a segment's t that p + t d keeps within lo .. hi; FALSE when none is left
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

/// (E236, 724DB0 -> 986670, E1) the segment a .. b against one shape where it is (RA3ShapeTest::Placed: its z interval, then a turned
/// box's two half extents or a circle's radius): any point of it inside. STAND-IN: 986670's own test (the segment in the object's local
/// frame by 99A0B0, all its shapes) by ours: a sphere as our upright cylinder (9881D0's reading), the shapes turned by the facing only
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

/// (E236, 724DB0's first call, [CE3578] vt+44, E1) the terrain's ray from a to b: where it first goes under the ground, b is moved there
/// (written back: the point taken is that one); the ground itself does not block. STAND-IN: the original's ray (its terrain's triangles)
/// by ours: the line sampled every 2.5 (a quarter of a height-map cell) against TerrainLogic::getGroundHeight, more than 0.01 under it,
/// then 12 halvings. TRUE: moved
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
/** OpenCNC (rules 4, E212 12-08, the 12-07 order's 9-5 SCATTER_PICK: R48B-5 sct48 2, 7BCD70, E1) the scatter:
	*  - its main target (m_excluded: the shot's victim, or its maker node's target; STAND-IN for 775560's query at the node, its
	*    DEFLECT_INCOMING_FIRE not asked) gone: nothing; else the node is put on its place; a STRUCTURE (its template's +192 0x200: KindOf
	*    9) or no weapon: nothing more;
	*  - r the weapon's reach (6DC2A0), Amount a byte; pass 1 the enemies, pass 2 (fewer than Amount) the neutrals (ra3Collect);
	*  - pass 3 (still fewer): the objects about it (SPHERE within r: alive, on the map, not the main target nor the node), then random
	*    ground points (ra3Point) till Amount;
	*  - each fired at in that order: an object found at it, else at its place ([CE58A0] = this node while it fires, +76 the id) */
//-------------------------------------------------------------------------------------------------
void RA3ScatterUpdate::ra3Scatter()
{
	const RA3ScatterUpdateModuleData *d = getRA3ScatterUpdateModuleData();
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
		// the beam from the node (for the eye)
		if (Drawable *draw = self->getDrawable())
		{
			Coord3D to = p.pos;
			if (target)
				target->getGeometryInfo().getCenterPosition(*target->getPosition(), to);
			for (DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
				if (LaserBeamDrawInterface *li = (*dm)->getLaserBeamDrawInterface())
					li->activateLaser(-1, PRIMARY_WEAPON, target ? target->getID() : INVALID_ID, to, d->m_laserLifetime, 0);
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E212 12-08, 9-5 SCATTER_PICK: 7BCD70's passes 1 / 2, E1) the objects within r of c (SPHERE, 994770): not the node
	* nor the main target (BE8FEC), alive (BE8FCC), on the map (BEC210: STAND-IN Generals' OFF_MAP), in the node's view (C1CBFC:
	* ra3NodeSees, STAND-IN), of the relationship (BE8FAC: mask 1 the enemies, mask 2 the neutrals), that Filter takes (ObjectFilter with
	* the node's player); not a projectile nor INERT (STAND-IN: the HEAD's; whether the original's query holds them E0); in the query's
	* order (STAND-IN: the partition's) while fewer than `amount`; one the table holds with the same id at the same place (6F7AB0: all
	* four numbers equal) taken out again */
//-------------------------------------------------------------------------------------------------
void RA3ScatterUpdate::ra3Collect(Object *mainTarget, const Coord3D &c, Real r, UnsignedInt amount, Int rel)
{
	const RA3ScatterUpdateModuleData *d = getRA3ScatterUpdateModuleData();
	Object *self = getObject();
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&c, r + 100.0f, FROM_BOUNDINGSPHERE_2D, nullptr, ITER_FASTEST);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (m_ra3Picks.size() >= amount)
			break;
		if (o == self || o == mainTarget || o->isEffectivelyDead() || o->isOffMap() || o->isKindOf(KINDOF_PROJECTILE) || o->isKindOf(KINDOF_INERT) ||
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

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E212 12-08, 9-5 SCATTER_PICK: 741450, E1) up to 20 tries: x, y each Random(-r, r) (x first; with RA3Scatter3D z
	* Random(-r / 4, r / 4), else 0), pulled in to the sphere of r when beyond it, about c; not 3D: z the ground's, and a place found
	* about it within r (866350: ours PartitionManager::findPositionAround with the default options, its random start angle), else the
	* next try; the first not behind any of `around` (724DB0: STAND-IN, the line from c within an object's bounding circle in XY; its
	* terrain ray's clamp not made) is taken; none of the 20: the last */
//-------------------------------------------------------------------------------------------------
Coord3D RA3ScatterUpdate::ra3Point(const Coord3D &c, Real r, const std::vector<Object *> &around, Int *tries)
{
	const RA3ScatterUpdateModuleData *d = getRA3ScatterUpdateModuleData();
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
		// OpenCNC (rules 4, E236 12-12, the third cycle's L5 9-5 SCATTER_LINE: R50-19 (3) = R50D-43; 724DB0 (sct50.c), E1) the original's
		// test from the main target's place c: the terrain's ray first (a point under the ground there becomes that place, kept even when
		// the try fails: the last try's point is the one taken), then every object about it (the pass's list) with all its shapes
		// against the segment in 3D; one met: the next try. GGC_RA3_SCATTER_LINE_OLD=1: the bounding circles in XY below, as before
		if (ra3ScatterLineOn())
		{
			const Bool clamped = ra3TerrainClamp(c, p);
			const Object *met = nullptr;
			for (const Object *o : around)
			{
				for (Int k = 0, n = RA3ShapeTest::shapeCount(o); k < n && met == nullptr; ++k)
				{
					RA3ShapeTest::Placed s;
					RA3ShapeTest::placeShape(o, k, s);
					if (ra3SegmentMeets(s, c, p))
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

//-------------------------------------------------------------------------------------------------
void RA3ScatterUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: (rules 4, E212 12-08, 9-5 SCATTER_PICK) m_ra3Picks, m_ra3Taken */
//-------------------------------------------------------------------------------------------------
void RA3ScatterUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferObjectID( &m_excluded );
	xfer->xferUnsignedInt( &m_endFrame );
	if( version >= 2 )
	{
		for( std::vector<RA3Pick> *v : { &m_ra3Picks, &m_ra3Taken } )
		{
			UnsignedShort n = (UnsignedShort)v->size();
			xfer->xferUnsignedShort( &n );
			if( xfer->getXferMode() == XFER_LOAD )
				v->resize( n );
			for( UnsignedShort k = 0; k < n; ++k )
			{
				xfer->xferObjectID( &(*v)[k].id );
				xfer->xferCoord3D( &(*v)[k].pos );
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ScatterUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
