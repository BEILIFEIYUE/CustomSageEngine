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


// RA3LineDamageNugget.cpp -- see RA3LineDamageNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "GameLogic/RA3Weapon/RA3LineDamageNugget.h"

#include "Common/GlobalData.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Weapon.h"

#include <cmath>
#include "WWMath/DetMath.h"	// the logic's transcendental functions
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

using namespace RA3WeaponVictims;

void RA3LineDamageNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	RA3DamageNugget::bind(spec);
	m_width = SageBinaryBinder::iniQuantizeNum(spec.width);
	m_dynamic = spec.dynamic ? TRUE : FALSE;
	if (spec.overShoot != 0.0f)
		m_overShoot = SageBinaryBinder::iniQuantizeNum(spec.overShoot);
	if (spec.offsetAngleDeg != 0.0f)
		m_offsetAngle = SageBinaryBinder::iniQuantizeNum(spec.offsetAngleDeg);
	if (spec.leadIn != 0.0f)
		m_leadIn = SageBinaryBinder::iniQuantizeNum(spec.leadIn);
	if (spec.leadOut != 0.0f)
		m_leadOut = SageBinaryBinder::iniQuantizeNum(spec.leadOut);
}

void RA3LineDamageNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	if (m_killShooter)
	{
		RA3DamageNugget::executeOnImpact(hit);
		return;
	}
	// the original's, its dynamic length (all three of Red Alert 3's): CSE_RA3_LINEDMG_OLD=0, rules 4; the fixed length (7262D0) no data
	// uses: as before
	if (m_dynamic && ra3DamageRules4() && ra3LineDamageNew())
		applyExact(hit);
	else
		applyLine(hit);
}

/** 726090, 7262D0 -> 7AD680 -> 75B330 (E1 + E2): the line's walk never writes the request's victim word, so its scalars ask the one it was fired at, for
	* everybody on the line; fired at a place, nobody is asked and the first counts. The original's, kept. Uprising mended it (770D76: an argument of its
	* own, 7F1D7D, E2): each is asked. CSE_RA3_LINE_SCALAR_OLD=1: so too */
const Object *RA3LineDamageNugget::scalarsAsk(const RA3WeaponHitContext &hit, const Object *victim) const
{
	return !Sage::isUprisingData() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_LINE_SCALAR_OLD")) ? TheGameLogic->findObjectByID(hit.namedVictimID()) : victim;
}

/** (rules 4, e13_dmgc; IDA round 31 C p1 4 / 4.1, E2: 742CE0 / 726090 / 9974A0 / 994920 / 996D30; CSE_RA3_LINEDMG_OLD=0)
	* the original's LineDamage of a dynamic length: a segment in 3-D from the shooter's position (no shooter: nothing) to
	* the target point (a target: its position, 6F9EB0), OverShoot further along it when OverShoot > 0 and the two are
	* more than 1 apart; each object about it measured at its projection on the segment (clamped to its ends; a segment
	* shorter than 1: its start) by the nugget's PartitionFilterTestType within Width / 2 (ra3BlastReaches); left out:
	* the shooter (whatever SELF), KindOf UNATTACKABLE and INERT; then 79C150 (RadiusDamageAffects with no target let
	* through, the filter, what the weapon can target), the heights (ra3HeightsAllow), MinRadius from the original target
	* point (XY); each one's damage 75B330's, its point the original target point (ra3TaperedDamage: no TaperOff in the
	* data, so in full). Not used: OffsetAngle, LeadIn / LeadOut, DamageArc, InvalidTargetStatus; bridge parts not spared;
	* no "the target always", no "what flies only when targeted". Unsorted, as the partition gives them */
void RA3LineDamageNugget::applyExact(const RA3WeaponHitContext &hit) const
{
	Object *source = TheGameLogic->findObjectByID(hit.sourceID);
	if (source == nullptr)
		return;
	Object *primaryVictim = hit.primaryVictimID ? TheGameLogic->findObjectByID(hit.primaryVictimID) : nullptr;
	if (primaryVictim == nullptr && (hit.primaryVictimID != INVALID_ID || hit.impactPos == nullptr))
		return;
	const Coord3D target = primaryVictim ? *primaryVictim->getPosition() : *hit.impactPos;
	const Coord3D start = *source->getPosition();
	Coord3D end = target;
	{
		const Real dx = end.x - start.x, dy = end.y - start.y, dz = end.z - start.z;
		const Real len2 = dx * dx + dy * dy + dz * dz;
		if (m_overShoot > 0.0f && len2 > 1.0f)
		{
			const Real k = m_overShoot / (Real)sqrt(len2);
			end.x += dx * k;
			end.y += dy * k;
			end.z += dz * k;
		}
	}
	const Real dx = end.x - start.x, dy = end.y - start.y, dz = end.z - start.z;
	const Real len2 = dx * dx + dy * dy + dz * dz;
	// (72614E - 726171, E2) half its LineWidth, whatever the charge: that is the damage's alone (7AD680). CSE_RA3_LINE_CHARGE_WIDTH_OLD=1: the
	// width too, as before
	const char *widthOld = CSE_LOGIC_ENV("CSE_RA3_LINE_CHARGE_WIDTH_OLD");
	const Bool chargedWidth = !Sage::isRedAlert3Family() || (widthOld != nullptr && widthOld[0] == '1');
	const Real chargeWidthScale = chargedWidth && RA3Weapon::ra3ChargeScalarOn() && m_damageType != DAMAGE_HEALING ? RA3Weapon::ra3FireScalarNow() : 1.0f;
	const Real w2 = m_width * 0.5f * chargeWidthScale;
	const ObjectID creditID = creditOf(source, hit.sourceID);
	const Bool areaAntiOld = CSE_LOGIC_ENV("CSE_RA3_AREAANTI_OLD") && CSE_LOGIC_ENV("CSE_RA3_AREAANTI_OLD")[0] == '1';
	const Bool byAnti = !areaAntiOld && hit.weapon  && TheGlobalData->m_ra3Only;
	const Real blastRadius = ra3BlastRadius(hit, m_radius);
	static const bool logVictims = getenv("CSE_RA3_EFFECTS") && getenv("CSE_RA3_EFFECTS")[0] == '2';
	Coord3D mid;
	mid.x = (start.x + end.x) * 0.5f;
	mid.y = (start.y + end.y) * 0.5f;
	mid.z = (start.z + end.z) * 0.5f;
	const Real SEARCH_MARGIN = 100.0f;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&mid, (Real)sqrt(len2) * 0.5f + w2 + SEARCH_MARGIN, FROM_BOUNDINGSPHERE_2D);
	MemoryPoolObjectHolder hold(iter);
	if (logVictims)
		fprintf(stderr, "[ra3effects] %s: line from %.1f %.1f %.1f to %.1f %.1f %.1f, width %.1f (test %d)\n", hit.weapon ? hit.weapon->getName().str() : "?",
		        start.x, start.y, start.z, end.x, end.y, end.z, m_width, m_partitionFilterTestType);
	for (Object *victim = iter->first(); victim; victim = iter->next())
	{
		if (victim == source)
			continue;
		const char *why = nullptr;
		if (victim->isKindOf(KINDOF_UNATTACKABLE) || victim->isKindOf(KINDOF_INERT))
			why = "UNATTACKABLE / INERT";
		else
		{
			// 994920: its position's projection on the segment
			const Coord3D *v = victim->getPosition();
			Coord3D at = start;
			if (len2 >= 1.0f)
			{
				Real u = ((v->x - start.x) * dx + (v->y - start.y) * dy + (v->z - start.z) * dz) / len2;
				u = u < 0.0f ? 0.0f : u > 1.0f ? 1.0f : u;
				at.x = start.x + dx * u;
				at.y = start.y + dy * u;
				at.z = start.z + dz * u;
			}
			if (!ra3BlastReaches(m_partitionFilterTestType, victim, at, w2))
				why = "out of reach";
			else if (landsOwn())	// (79C150 whole)
				why = !takes(hit, victim) ? "not taken" : nullptr;
			else if (!weaponAffects(hit, source, victim, nullptr))
				why = "not affected (RadiusDamageAffects)";
			else if (!m_specialObjectFilter.matches(victim, source))
				why = "filtered out";
			else if (byAnti && !antiMaskTakes(hit.weapon, victim))
				why = "not what it can target";
			if (why != nullptr)
				;
			else if (!ra3HeightsAllow(m_maxHeight, m_maxHeightAboveTerrain, source, victim))
				why = "too high";
			else if (m_minRadius > 0.0f)
			{
				const Real mx = v->x - target.x, my = v->y - target.y;
				if (mx * mx + my * my < m_minRadius * m_minRadius)
					why = "within MinRadius";
			}
		}
		if (logVictims)
			fprintf(stderr, "[ra3effects]   %s %u: %s\n", victim->getTemplate()->getName().str(), (unsigned)victim->getID(), why ? why : "reached");
		if (why != nullptr)
			continue;
		const Real amount = ra3TaperedDamage(m_amount, m_taperOff, m_minRadius, blastRadius, victim, &target, FALSE);
		deal(hit, victim, amount, 0.0f, source, creditID, FALSE);
	}
}

/// everything within Width / 2 of a line from the shooter towards the target (by its bounding circle, on the ground: what flies is hit
/// only when targeted), by the weapon's RadiusDamageAffects and the filter
void RA3LineDamageNugget::applyLine(const RA3WeaponHitContext &hit) const
{
	Object *source = TheGameLogic->findObjectByID(hit.sourceID);
	Object *primaryVictim = hit.primaryVictimID ? TheGameLogic->findObjectByID(hit.primaryVictimID) : nullptr;
	const Coord3D *end = primaryVictim ? primaryVictim->getPosition() : hit.impactPos;
	if (!source || !end)
		return;
	const ObjectID creditID = creditOf(source, hit.sourceID);
	const Coord3D *start = source->getPosition();
	Real dx = end->x - start->x, dy = end->y - start->y;
	const Real toTarget = sqrtf(dx * dx + dy * dy);
	if (toTarget > 0.01f)
	{
		dx /= toTarget;
		dy /= toTarget;
	}
	else
	{
		dx = source->getUnitDirectionVector2D()->x;
		dy = source->getUnitDirectionVector2D()->y;
	}
	if (m_offsetAngle != 0.0f)
	{
		const Real a = m_offsetAngle * PI / 180.0f, c = DETMATH_cosf(a), s = DETMATH_sinf(a);
		const Real rx = dx * c - dy * s;
		dy = dx * s + dy * c;
		dx = rx;
	}
	const Real from = -m_leadIn;
	const Real to = (m_dynamic ? toTarget + m_overShoot : m_radius) + m_leadOut;
	if (to <= from)
		return;
	Coord3D mid;
	mid.x = start->x + dx * (from + to) * 0.5f;
	mid.y = start->y + dy * (from + to) * 0.5f;
	mid.z = start->z;
	const Real halfWidth = m_width * 0.5f;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&mid, (to - from) * 0.5f + halfWidth, FROM_BOUNDINGSPHERE_2D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *victim = iter->first(); victim; victim = iter->next())
	{
		if (victim != primaryVictim && (victim == source || victim->isAirborneTarget()))
			continue;
		if (!weaponAffects(hit, source, victim, primaryVictim) || !m_specialObjectFilter.matches(victim, source))
			continue;
		// the distance of its centre from the line, less its size
		const Real px = victim->getPosition()->x - start->x, py = victim->getPosition()->y - start->y;
		Real along = px * dx + py * dy;
		along = along < from ? from : along > to ? to : along;
		const Real ox = px - dx * along, oy = py - dy * along;
		const Real off = sqrtf(ox * ox + oy * oy) - victim->getGeometryInfo().getBoundingCircleRadius();
		if (victim != primaryVictim && off > halfWidth)
			continue;
		deal(hit, victim, m_amount, along, source, creditID);
	}
}
