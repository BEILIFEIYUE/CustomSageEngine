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

// RA3MetaImpactNuggetOld.inl -- the shock wave before 7BEEF0, 7BEF50, 79C240, 7ADC50, 742E30 and 778D00 were gone through step by step:
// CSE_RA3_SHOCK_WAVE_OLD=1 and Command & Conquer 3. Included by RA3MetaImpactNugget.cpp.

#pragma once

/// (DELAY_RECORD) a throw fixed at the hit, at its frame
void RA3MetaImpactNugget::throwRecorded(Object *victim, const RA3FixedVictim &r) const
{
	RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of(victim);
	const Bool ra3ThrowAll = ra3DelayThrowGateOn();	// (E252 12-14, DELAY_THROWGATE)
	if (physics == nullptr || victim->getContainedBy() != nullptr || (!ra3ThrowAll && victim->isEffectivelyDead()))
		return;
	if (ra3DelayRecordLog() && victim->isEffectivelyDead())	// (E252: prints only)
		fprintf(stderr, "[delayrec] f%u throw %s %u: dead, thrown all the same (DELAY_THROWGATE)\n", TheGameLogic->getFrame(),
			victim->getTemplate()->getName().str(), (unsigned)victim->getID());
	if (victim->isKindOf(KINDOF_INFANTRY) && ra3ShockFaceOn())
		victim->setOrientation(atan2f(-r.wayY, -r.wayX));
	const Coord3D v = r.vel;
	physics->ra3LaunchWithVelocity(v, nullptr, nullptr, FALSE);
	const UnsignedInt flight = physics->ra3FlightFramesLeft();
	// (apply's tail: flailing, then StunTime lying and StandTime getting up)
	physics->setStunned(TRUE);
	victim->clearModelConditionState(MODELCONDITION_STUNNED);
	victim->clearModelConditionState(MODELCONDITION_STUNNED_STANDING_UP);
	victim->setModelConditionState(MODELCONDITION_STUNNED_FLAILING);
	const UnsignedInt until = TheGameLogic->getFrame() + flight + m_stunTime + m_standTime;
	const Bool wasDisabled = victim->isDisabled();
	if (!RA3ObjectExtension::knockNoDisableOn() && victim->getDisabledUntil(DISABLED_PARALYZED) < until)
		victim->setDisabledUntil(DISABLED_PARALYZED, until);
	if (!RA3PhysicsBehavior::ra3NewUpdate())	// (else its physics counts, by its own data: setStunned)
	{
		RA3ObjectExtension::setStandUpFrame(victim, until > m_standTime ? until - m_standTime : until);
		RA3ObjectExtension::setKnockdownUntil(victim, until);
	}
	if (ra3DelayRecordLog())
		fprintf(stderr, "[delayrec] f%u throw %s %u: velocity %.3f %.3f %.3f (fixed at the hit), in the air %u, up at %u\n",
			TheGameLogic->getFrame(), victim->getTemplate()->getName().str(), (unsigned)victim->getID(), v.x, v.y, v.z,
			flight, until);
	if (!wasDisabled && victim->getDrawable())
		victim->getDrawable()->clearTintStatus(TINT_STATUS_DISABLED);
}

void RA3MetaImpactNugget::executeOnImpactOld(const RA3WeaponHitContext &hit) const
{
	// CustomSageEngine (rules 4, E154 12-05, the package 10 B4: NUG-11) the arc as the original's (ra3ArcTakes) under CSE_RA3_SHOCK_ARC_OLD's
	// new way: none asked of forEachVictim then
	const Bool ra3ArcOn = ra3ShockArcOn();
	// CustomSageEngine (rules 4, E244 12-13, the third cycle's group 2 no. 19 SHOCK_CENTRE: t50e K = R50T-1 / R50T-2, E3: the King Oni's three rushes
	// threw the 10 within 68.9 of it, not the 17 within 75 of the target but 79-116 from it; 7BEF50 queries about one centre, the record's
	// +8, E1) the victims about the place of the shooter firing straight at a unit (the King Oni's rush weapon: the data's one in
	// skirmish), not about where it hit (forEachVictim, RA3VictimCentreScope: only where the two differ); a projectile's warhead (its
	// source the projectile there), a weapon centred on its shooter and a shot at a place as before. STAND-IN: why the record's +8 is
	// the shooter's place E0 (R51); a shot at a place (none in the data: Yuriko's blast is fired at her own place) left as it was.
	// CSE_RA3_SHOCK_CENTRE_OLD=1: about where it hit, as before
	const Object *ra3Shooter = ra3ShockCentreOn() && !hit.isProjectileDetonation && hit.primaryVictimID != INVALID_ID
		? TheGameLogic->findObjectByID(hit.sourceID) : nullptr;
	// CustomSageEngine (rules 4, E258 12-14, the fourth cycle's no. 8 SHOCK_QUERY: R51-68 = R51C-68-3, E2: 790F30 leaves +8 0, 7BEEF0 puts the target's
	// place there and 7BEF50 queries about it (kind 3, ShockWaveRadius), each candidate then through 79C240: its centre within
	// ShockWaveRadius of the record's +0xC projectile, else its +4 shooter, in 3-D (79C29D-79C2CA); t50e K's E3 = the two circles' meet,
	// the overview's section 6) the victims about where it hit by SPHERE (RA3VictimQueryScope), each then within the radius of the
	// shooter's centre in 3-D (the callback): E244-D1's "about the shooter" made the two circles, E244-D2's CENTER_3D (the shooter's
	// circle) final. STAND-IN: kind 3's dz with the geometry's +0x20 as our sphere's centre (R51-44, its name E0); the shooter's place as
	// it is now (790F30's +4 the shooter itself). CSE_RA3_SHOCK_QUERY_OLD=1: about the shooter alone, as SHOCK_CENTRE before
	const Bool ra3Query = ra3Shooter != nullptr && !ra3Shooter->isKindOf(KINDOF_PROJECTILE) && ra3ShockQueryOn();
	const RA3VictimCentreScope ra3Centre(!ra3Query && ra3Shooter != nullptr && !ra3Shooter->isKindOf(KINDOF_PROJECTILE) ? ra3Shooter->getPosition() : nullptr);
	const RA3VictimQueryScope ra3QueryScope(ra3Query);
	Coord3D ra3ShooterAt;
	ra3ShooterAt.zero();
	if (ra3Query)
		ra3ShooterAt = *ra3Shooter->getPosition();
	forEachVictim(hit, m_radius, m_specialObjectFilter, ra3ArcOn ? 360.0f : m_arc, ra3ArcOn ? FALSE : m_arcInverted,
	              [&](Object *victim, Real dist, Object *source, ObjectID, const Coord3D *pos)
	{
		// CustomSageEngine (rules 4, E222 12-12, 10'-b DELAY_RECORD: R49-14, 742E30 fills the throw at the hit, 778D00 throws at the frame, E1) a
		// record handed on: only its throw now (refused or killed at the hit: nothing)
		if (const RA3FixedVictim *play = ra3TakePlaying())
		{
			if (play->rec == RA3FixedVictim::REC_THROW)
				throwRecorded(victim, *play);
			return;
		}
		if (landsOwn() && !takes(hit, victim))	// (79C240: 78CDE0's part)
			return;
		// CustomSageEngine (rules 4, E258 12-14, SHOCK_QUERY: 79C240, E2) within ShockWaveRadius of the shooter's centre in 3-D, or not taken
		if (ra3Query)
		{
			const Real qx = victim->getPosition()->x - ra3ShooterAt.x, qy = victim->getPosition()->y - ra3ShooterAt.y;
			const Real qz = victim->getPosition()->z - ra3ShooterAt.z;
			const Bool ra3Out = qx * qx + qy * qy + qz * qz > m_radius * m_radius;
			if (ra3ShockCentreLog())
				fprintf(stderr, "[shockcentre] f%u %s %u: %.1f from its shooter: %s (SHOCK_QUERY)\n", TheGameLogic->getFrame(),
					victim->getTemplate()->getName().str(), (unsigned)victim->getID(), sqrtf(qx * qx + qy * qy + qz * qz), ra3Out ? "out" : "in");
			if (ra3Out)
				return;
		}
		if (ra3ArcOn && !arcTakes(victim, source, pos))	// (rules 4, E154 12-05, B4: NUG-11; 7BEF50)
			return;
		// CustomSageEngine (rules 4, E145 12-04, the weapon package one: K-3; R46B-7, r44 C 8.11: 7ADC50 E1) first its KillObjectFilter (the
		// data: none): one that passes it (against the source's player) is killed (79EA50: UNRESISTABLE, NORMAL), not thrown; then
		// RESIST_KNOCKBACK (attribute 10; the data: none) on it draws Rand(0, 0.999) (600B10): r or less, not thrown.
		// CSE_RA3_SHOCK_RESIST_OLD=1: neither
		const Bool ra3ResistOn = ra3ShockResistOn();
		Real ra3Resist = 0.0f;
		if (ra3ResistOn)
		{
			if (m_killFilter.isSet() && source != nullptr && m_killFilter.matches(victim, source))
			{
				// CustomSageEngine (rules 4, E222 12-12, 10'-b DELAY_RECORD: R49-14, 7ADC50 kills it at the hit, not delayed, E1) being recorded: killed
				// at the hit, after the records (DelayedEffect::ra3FixVictimsNow; STAND-IN: 7ADC50 in its loop)
				if (RA3FixedVictim *rec = ra3RecordingNow())
				{
					rec->rec = RA3FixedVictim::REC_KILL;
					return;
				}
				if (!victim->isEffectivelyDead())
					victim->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
				return;
			}
			Real fold = 0.0f;
			if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(victim))
				if (pool->fold(RA3_RESIST_KNOCKBACK, fold))
				{
					ra3Resist = fold;
					if (GameLogicRandomValueReal(0.0f, 0.999f) <= ra3Resist)
						return;
				}
		}
		// infantry is thrown; vehicles and buildings stand (what flies, the dead and projectiles too)
		// CustomSageEngine (rules 4, E145 12-04, the weapon package one: K-1; R46B-6: 778D00 / 771420 do not look at INFANTRY, E1; the user's
		// test in the original 12-01, E3: vehicles are thrown) any kind it reaches (its filters say whom: the King Oni's blows only
		// infantry, the magnetic singularity no infantry nor aircraft) is thrown the same way: only an aircraft off the ground and
		// one inside something stand (and, ours, projectiles and the dead). Nor (STAND-IN, round 47's question) a building (ours
		// have physics: the shotguns' blasts threw the barracks and the power plant of debris_t22g2; the original's t22g-2, E3: the
		// buildings broke and their debris lay as with infantry only thrown) nor KindOf UNATTACKABLE / INERT (the query's, E0 for
		// MetaImpact's own 7BEF50: as the DamageNugget's blast 7BE8D0 / 9970F0, E1). CSE_RA3_SHOCK_KINDS_OLD=1: infantry only
		if (ra3ShockKindsOn())
		{
			if ((victim->isKindOf(KINDOF_AIRCRAFT) && (victim->isAirborneTarget() || victim->isSignificantlyAboveTerrain())) ||
				victim->getContainedBy() != nullptr || victim->isKindOf(KINDOF_PROJECTILE) || victim->isEffectivelyDead() ||
				victim->isKindOf(KINDOF_STRUCTURE) || victim->isKindOf(KINDOF_UNATTACKABLE) || victim->isKindOf(KINDOF_INERT))
				return;
		}
		else if (!victim->isKindOf(KINDOF_INFANTRY) || victim->isAirborneTarget() || victim->isKindOf(KINDOF_PROJECTILE) ||
			victim->isEffectivelyDead())
			return;
		RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of(victim);
		if (!physics)
			return;
		// ForbiddenTargetModelCondition STUNNED_FLAILING (the Peacekeeper's shotgun, the King Oni): not one in the air,
		// being thrown. (test9) The original throws one lying down or getting up again (test9.3: hit again 21 frames
		// after the first, while getting up); CSE_RA3_SHOCK_RESTUN_OLD=1: none already down, as before
		const Bool restunOld = CSE_LOGIC_ENV("CSE_RA3_SHOCK_RESTUN_OLD") && CSE_LOGIC_ENV("CSE_RA3_SHOCK_RESTUN_OLD")[0] == '1';
		if (m_skipStunned && restunOld && (physics->getIsStunned() || victim->isDisabledByType(DISABLED_PARALYZED)))
			return;
		if (m_skipStunned && !restunOld &&
		    (physics->ra3InFlight() || (physics->getIsStunned() && victim->isSignificantlyAboveTerrain())))
			return;
		// CustomSageEngine (rules 4, E145 12-04: K-3; r45 C 8.3-2 / 3: 778D00 E1, the GameObject's +0xE0) ShockwaveResistance 100 or more
		// (its own or its container's: the repair drones' 120) not thrown; RESIST_KNOCKBACK r 1 or more: not either.
		// (Playtest-19 #38, CSE_RA3_SHOCK_RESIST_THRESHOLD_OLD: IDA 0x0079C240 line 37, E1 + E2) MetaImpactWeaponNugget::testTarget
		// also rejects any victim whose ShockwaveResistance (+224) > ShockWaveAmount (+40) (e.g. BaseVehicle 90 > Bomb 50..89).
		if (ra3ResistOn && (shockResistanceOf(victim) >= 100.0f || ra3Resist >= 1.0f ||
			(victim->getContainedBy() != nullptr && shockResistanceOf(victim->getContainedBy()) >= 100.0f)))
			return;
		const char *shockThreshOld = CSE_LOGIC_ENV("CSE_RA3_SHOCK_RESIST_THRESHOLD_OLD");
		if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		    !(shockThreshOld != nullptr && shockThreshOld[0] == '1') &&
		    (shockResistanceOf(victim) > m_amount ||
		     (victim->getContainedBy() != nullptr && shockResistanceOf(victim->getContainedBy()) > m_amount)))
			return;
		// CustomSageEngine (rules 4, E145 12-04, the weapon package one: K-2; R46B-5: 7ADC50 / 742E30 E1) the taper's distance and the
		// push's way from its source (the firing Weapon's owner: a weapon of the shooter's own its shooter as it is now, a
		// projectile's warhead the projectile at its detonation, a death / collision / ability weapon's its object), not from where
		// it hit: they differ for a weapon fired straight that does not hit at the shooter (the King Oni's rush, Yuriko's blast at
		// a target), the distance then the positions' (778D00) and the taper without its lower bound (push <= 0: nothing; (E244 12-13,
		// R50T-1, t50e K, E3) made final: no pull in the original, its victims within ShockWaveRadius of the source (SHOCK_CENTRE), the
		// taper TaperOff or more; ours meets push <= 0 only about where it hit, CSE_RA3_SHOCK_CENTRE_OLD=1). Where the source is
		// where it hit (shotguns, warheads, death weapons) as before. Without the source (gone): from the hit (STAND-IN: the
		// original's 7ADC50 throws none then, but ours runs a delayed throw later, the source maybe gone by then).
		// CSE_RA3_SHOCK_SOURCE_OLD=1: from the hit, as before
		const Coord3D *from = pos;
		Bool fromSource = FALSE;
		if (source != nullptr && source != victim && ra3ShockSourceOn())
		{
			const Coord3D *sp = source->getPosition();
			if (sp->x != pos->x || sp->y != pos->y || sp->z != pos->z)
			{
				const Real sx = victim->getPosition()->x - sp->x, sy = victim->getPosition()->y - sp->y, sz = victim->getPosition()->z - sp->z;
				dist = sqrtf(sx * sx + sy * sy + sz * sz);
				from = sp;
				fromSource = TRUE;
			}
		}
		// weaker towards the edge, down to TaperOff (778D00's min(1, 1 - dist / Radius + TaperOff))
		Real f = m_radius > 0.0f ? dist / m_radius : 0.0f;
		f = f > 1.0f ? 1.0f : f;
		Real taper = 1.0f - f + m_taperOff;
		if (fromSource)	// (E145 12-04, K-2: 778D00's min(1, 1 - dist / Radius + TaperOff), no lower bound)
			taper = 1.0f - (m_radius > 0.0f ? dist / m_radius : 0.0f) + m_taperOff;
		taper = taper > 1.0f ? 1.0f : taper;
		if (ra3ResistOn && ra3Resist > 0.0f)
			taper *= 1.0f - ra3Resist;	// (E145 12-04, K-3: 778D00's (1 - r) x strength x taper)
		const Real push = m_amount * taper / LOGICFRAMES_PER_SECOND;
		if (push <= 0.0f)
			return;
		// away from where it hit (from the shooter when it hit there: shotguns), else the way the shooter faces
		Real dx = victim->getPosition()->x - pos->x, dy = victim->getPosition()->y - pos->y;
		if (fromSource)	// (E145 12-04, K-2) away from its source
		{
			dx = victim->getPosition()->x - from->x;
			dy = victim->getPosition()->y - from->y;
		}
		Real len = sqrtf(dx * dx + dy * dy);
		if (len < 0.01f && source && source != victim)
		{
			dx = victim->getPosition()->x - source->getPosition()->x;
			dy = victim->getPosition()->y - source->getPosition()->y;
			len = sqrtf(dx * dx + dy * dy);
		}
		if (len < 0.01f)
		{
			const Coord3D *facing = source ? source->getUnitDirectionVector2D() : victim->getUnitDirectionVector2D();
			dx = facing->x;
			dy = facing->y;
			len = 1.0f;
		}
		// CustomSageEngine (rules 4, E145 12-04, the weapon package one: K-4; r45 C 8.3-4: 778D00 E1) infantry turns to face where it is
		// thrown from before it is thrown (atan2 of the way back); a vehicle does not. CSE_RA3_SHOCK_FACE_OLD=1: not
		// CustomSageEngine (rules 4, E222 12-12, 10'-b DELAY_RECORD) not while recorded at the hit (its way kept: it turns when thrown)
		if (victim->isKindOf(KINDOF_INFANTRY) && ra3ShockFaceOn() && ra3RecordingNow() == nullptr)
			victim->setOrientation(atan2f(-dy, -dx));
		if (ra3ShockLog())
			fprintf(stderr, "[ra3effects]   shock %s %u from %s %u%s: dist %.2f taper %.3f push %.3f r %.2f\n", victim->getTemplate()->getName().str(),
			  (unsigned)victim->getID(), source ? source->getTemplate()->getName().str() : "(none)", source ? (unsigned)source->getID() : 0u,
			  fromSource ? " (its place)" : "", dist, taper, push, ra3Resist);
		Coord3D v;
		// (778D00 -> 771420) along the curve its velocity makes: v the push along the
		// way from where it hit to its middle (742E30: half its height up), the upward part times ZMult; no random
		// heading. Its flight's length is known: down for that, then lying and getting up
		const Real mid = victim->getPosition()->z + victim->getGeometryInfo().getMaxHeightAbovePosition() * 0.5f;
		Real fromZ = pos->z;
		const Real hx = victim->getPosition()->x - pos->x, hy = victim->getPosition()->y - pos->y;
		if (hx * hx + hy * hy < 0.0001f)
			fromZ = source && source != victim ? source->getPosition()->z + source->getGeometryInfo().getMaxHeightAbovePosition() * 0.5f : mid;
		if (fromSource)
			fromZ = from->z;	// (E145 12-04, K-2: its middle less the source's position)
		const Real dz = mid - fromZ;
		const Real len3 = sqrtf(len * len + dz * dz);
		v.x = dx / len3 * push;
		v.y = dy / len3 * push;
		v.z = m_zMult * (dz / len3 * push);
		// CustomSageEngine (rules 4, E222 12-12, 10'-b DELAY_RECORD: R49-14, 742E30's way, height and speed at the hit, E1) being recorded: the
		// throw kept (throwRecorded at the frame)
		if (RA3FixedVictim *rec = ra3RecordingNow())
		{
			rec->rec = RA3FixedVictim::REC_THROW;
			rec->vel = v;
			rec->wayX = dx;
			rec->wayY = dy;
			rec->ballistic = TRUE;
			return;
		}
		physics->ra3LaunchWithVelocity(v, nullptr, nullptr, FALSE);
		const UnsignedInt flight = physics->ra3FlightFramesLeft();
		physics->setStunned(TRUE);
		// (test9) thrown again while lying or getting up: flailing again, the rest of before gone
		victim->clearModelConditionState(MODELCONDITION_STUNNED);
		victim->clearModelConditionState(MODELCONDITION_STUNNED_STANDING_UP);
		victim->setModelConditionState(MODELCONDITION_STUNNED_FLAILING);
		// down for the flight, StunTime lying and StandTime getting up: it does nothing (moves, fights) meanwhile
		const UnsignedInt until = TheGameLogic->getFrame() + flight + m_stunTime + m_standTime;
		const Bool wasDisabled = victim->isDisabled();
		// CustomSageEngine (rules 4, E226 12-11, the third cycle's L2: KNOCKDOWN_NODISABLE; R49-10: the original's knock-down puts no disable,
		// its look only, E1 + E2 + E3) no PARALYZED: its commands run meanwhile, its AI runs once it is down (not in the air:
		// ra3InFlightNow), its powers are not paused, no status 145; the look on its own frames (Object::checkDisabledStatus).
		// CSE_RA3_KNOCKDOWN_NODISABLE_OLD=1: PARALYZED till it is up, as before
		// (E252 12-14, R51-05 = R51A-17 / -18, 759DF0 / 7A9870, E2: but no fire request while it is thrown or lies, and its AI's machine not
		// updated once it is down: Object::ra3KnockHoldsFire / ra3KnockFreezesAi, CSE_RA3_KNOCK_NOFIRE_OLD / CSE_RA3_KNOCK_AI_FREEZE_OLD)
		if (!RA3ObjectExtension::knockNoDisableOn() && victim->getDisabledUntil(DISABLED_PARALYZED) < until)
			victim->setDisabledUntil(DISABLED_PARALYZED, until);
		// (R5.7) it lies there until it gets up for StandTime (STUNNED, then STUNNED_STANDING_UP)
		if (!RA3PhysicsBehavior::ra3NewUpdate())	// (else its physics counts, by its own data: setStunned)
		{
			RA3ObjectExtension::setStandUpFrame(victim, until > m_standTime ? until - m_standTime : until);
			RA3ObjectExtension::setKnockdownUntil(victim, until);
		}
		if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(victim))
			ai->ra3KnockWake();	// (E274 12-18, KNOCK_AI_WAKE: R52A-14 = R52-06, 778D00 -> 6EF560, E2)
		if (getenv("CSE_RA3_KNOCK_LOG") != nullptr && getenv("CSE_RA3_KNOCK_LOG")[0] == '1')	// (E226 12-11: prints only)
			fprintf(stderr, "[ra3knock] frame %u %s %u: knocked down: in the air %u, standing up from %u, up at %u%s\n",
				TheGameLogic->getFrame(), victim->getTemplate()->getName().str(), (unsigned)victim->getID(), flight,
				RA3ObjectExtension::standUpFrame(victim), until, RA3ObjectExtension::knockNoDisableOn() ? " (no disable)" : " (PARALYZED)");
		// (not darkened as when paralysed by other means)
		if (!wasDisabled && victim->getDrawable())
			victim->getDrawable()->clearTintStatus(TINT_STATUS_DISABLED);
	});
}
