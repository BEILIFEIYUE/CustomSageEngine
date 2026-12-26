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


// RA3MetaImpactNugget.h -- Red Alert 3's MetaImpactNugget (0xAF4289FB, 0x7BEEF0 / 0x7BEF50 / 0x778D00): the shock wave: those within its radius
// thrown away from the hit, down for the flight and then getting up.

#pragma once

#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"

class RA3MetaImpactNugget : public RA3WeaponEffectNugget
{
public:
	virtual const char *getTypeName() const override { return "MetaImpact"; }
	virtual Bool fixesVictims() const override { return TRUE; }
	virtual Bool recordsWhole() const override { return TRUE; }
	virtual void executeOnImpact(const RA3WeaponHitContext &hit) const override;
	virtual Bool takes(const RA3WeaponHitContext &hit, const Object *victim) const override;
	/// (6B5920, E1: the nugget's own Radius, which no data gives a wave; not ShockWaveRadius)
	virtual Real reachAround(const RA3WeaponTemplate &weapon, const Object *owner) const override
	{ return widthByOwner() ? 0.0f : RA3WeaponEffectNugget::reachAround(weapon, owner); }
	
	/// (the GameObject's +224) its ShockwaveResistance; none: 0
	static Real shockResistanceOf(const Object *obj);
	/// (778D00) a push that was kept (RA3ObjectExtension::keepsShock)
	static void pushBy(Object *victim, const RA3ObjectExtension::Shock &shock);

	Real m_amount = 0.0f;		///< ShockWaveAmount: the push at the centre, distance a second
	Real m_taperOff = 0.0f;	///< ShockWaveTaperOff: what is left of the push at the edge, a fraction
	Real m_arc = 360.0f;		///< ShockWaveArc, degrees
	Bool m_arcInverted = FALSE;
	Real m_zMult = 1.0f;		///< ShockWaveZMult: the upward push, times the outward one
	Bool m_skipStunned = FALSE;	///< not those already thrown down (ForbiddenTargetModelCondition STUNNED...)
	UnsignedInt m_stunTime = LOGICFRAMES_PER_SECOND;			///< lying, once landed (ShockStunnedTime: 1 s)
	UnsignedInt m_standTime = LOGICFRAMES_PER_SECOND * 3 / 2;	///< getting up (ShockStandingTime: 1.5 s)
	Int m_forbidStunned = 0;	///< (its ForbiddenTargetModelCondition) not one STUNNED (1), STUNNED_STANDING_UP (2), STUNNED_FLAILING (4)
	Bool m_inverted = FALSE;	///< InvertShockWave: drawn to it, not pushed away
	RA3ObjectFilter m_killFilter;	///< KillObjectFilter: those it kills, not throws

protected:
	virtual void bind(const Sage::BinaryWeaponEffectSpec &spec) override;
	/// 747260, 79C3D0 -> 79C240 (E1): a weapon is fired at nobody for the sake of its wave whom the wave would not take, from where the shooter stands: no
	/// STRUCTURE, nobody further than ShockWaveRadius. GGC_RA3_SHOCK_LEGAL_OLD=1: whoever its filter takes
	virtual Bool targetsFrom(const Object *source, const Object *victim) const override;

private:
	Bool arcTakes(const Object *victim, const Object *source, const Coord3D *at) const;
	/// (79C240) what it asks before any nugget's own: about, the projectile or whose shot it is
	Bool waveTakes(const Object *about, const Object *victim) const;
	/// (7ADC50, 742E30) one it reaches: killed, unmoved, or pushed
	void hitBy(const Object *owner, Object *victim) const;
	void push(Object *victim, const Coord3D &way, const Coord3D &from) const;	///< (778D00) the way it is pushed, and where from
	void fallDown(Object *victim, class RA3PhysicsBehavior *physics) const;
	// as before GGC_RA3_SHOCK_WAVE_OLD
	void executeOnImpactOld(const RA3WeaponHitContext &hit) const;
	void throwRecorded(Object *victim, const RA3FixedVictim &r) const;
};
