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


// RA3DamageNugget.h -- Red Alert 3's DamageNugget (0xC0F53E99, vtable 0xC1FFF8): damage where the shot lands; the base of the
// nuggets made from it.

#pragma once

#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"

/// one of its DamageScalarDetails
struct RA3DamageScalar
{
	Real scalar = 1.0f;
	Real raw = -1.0f;	///< as the data holds it (75B330 multiplies by n x 0.01f); below 0 none
	RA3ObjectFilter filter;
};

class RA3DamageNugget : public RA3WeaponEffectNugget
{
public:
	virtual const char *getTypeName() const override { return "Damage"; }
	virtual Bool fixesVictims() const override { return !m_killShooter; }
	virtual Bool recordsWhole() const override { return TRUE; }
	virtual Real estimateOnTemplate(const RA3ArmorTemplate *armor, const ThingTemplate *victim) const override;
	virtual void executeOnImpact(const RA3WeaponHitContext &hit) const override;
	virtual Real estimate(const RA3WeaponHitContext &hit, const Object *victim) const override;
	virtual void expect(const RA3WeaponHitContext &hit, const Object *victim, ObjectID shot) const override;
	
	Real m_amount = 0.0f;			///< Damage
	Real m_minRadius = 0.0f;		///< full damage this close
	Real m_taperOff = -1.0f;		///< DamageTaperOff: the damage at the edge of the radius (-1: none)
	Real m_arc = 360.0f;			///< DamageArc, degrees
	Bool m_arcInverted = FALSE;
	DamageType m_damageType = DAMAGE_EXPLOSION;
	DeathType m_deathType = DEATH_NORMAL;
	Int m_damageFXType = -1;		///< DamageFXType: the victim's DamageFX shows it
	std::vector<RA3DamageScalar> m_scalars;	///< DamageScalarDetails: the first that takes the victim
	Bool m_notifyOnKill = FALSE;	///< NotifyOwnerOnVictimDeath: the shooter's RA3KillListener hears of what it kills
	Bool m_killShooter = FALSE;		///< OnlyKillOwnerWhenTriggered: it kills the shooter instead
	Bool m_radiusAffectsBridges = FALSE;	///< RadiusAffectsBridges: its blast hurts a bridge's parts too
	Bool m_forceFXToVictim = FALSE;	///< ForceFXPositionToVictim: another victim of its blast hit at its own position
	Bool m_notifyPreDamagePos = FALSE;	///< NotifyObserversOnPreDamageEffectPosition
	AsciiString m_underAttackEva;	///< UnderAttackOverrideEvaEvent
	AsciiString m_victimRevealer;	///< VictimShroudRevealer
	Bool m_underAttackSilent = FALSE;	///< its weapon's ShouldPlayUnderAttackEvaEvent is false
	Int m_subType = 0;				///< DamageSubType
	Real m_maxHeight = -1.0f;		///< DamageMaxHeight (-1: none)
	Real m_maxHeightAboveTerrain = -1.0f;	///< DamageMaxHeightAboveTerrain (-1: none)
	RA3ObjectFilter m_invalidStatus;	///< InvalidTargetStatus: whom its blast never reaches ("ALL -STATUS:...")
	
	/// the shot's own multipliers on a damage: the shooter's bonus, a projectile's launcher's, the charge
	static Real multiplied(const RA3WeaponHitContext &hit, Real amount, DamageType damageType, Object *source, ObjectID creditID);
	/// one victim hurt, with what the victim and the watchers of the damage are told of the shot
	static void inflict(const RA3WeaponHitContext &hit, Object *victim, Real amount, DamageType damageType, DeathType deathType,
		Int damageFXType, Bool forceFXToVictim, Object *source, ObjectID creditID, DamageInfo &damageInfo);
	/// (742A60) whose shield caught the shot that goes off now: its blast is his alone; nullptr: none did
	static Object *shieldOwnerOf(const RA3WeaponHitContext &hit);
	static Bool logDamage();	///< GGC_RA3_DAMAGE=1: every hit in the log (prints only)
	static Bool isOfALandedShot(const DamageInfo *damageInfo);	///< the damage being dealt now is a projectile's where it lands

protected:
	virtual void bind(const Sage::BinaryWeaponEffectSpec &spec) override;
	virtual Bool legalAgainst(const Object *source, const Object *victim, Int depth, Bool isForced) const override;
	/// the first of DamageScalarDetails that takes the victim
	Real scaled(Real amount, const Object *victim, const Object *source) const;
	/// (0x75B330) its damage on one victim
	void deal(const RA3WeaponHitContext &hit, Object *victim, Real amount, Real dist, Object *source, ObjectID creditID, Bool spareBridges = TRUE) const;
	/// (75BBF0) VictimShroudRevealer: whoever is hit sees where the one that did it is, by an object of his there
	void revealAttacker(const RA3WeaponHitContext &hit, const Object *victim) const;
	void killShooter(const RA3WeaponHitContext &hit) const;
	/// (75B330, E1) of whom DamageScalarDetails ask when that one is hurt: who the request names then. nullptr, nobody: the first of them counts
	virtual const Object *scalarsAsk(const RA3WeaponHitContext &hit, const Object *victim) const { return victim; }
	/// (6F98D0) what the blast itself shows: the shot's own effect, or that on the ground
	void showBlast(const RA3WeaponHitContext &hit) const;
	/// (vt+92's place) before one victim's damage, whole but for its armour: the damage over time's record
	virtual void beforeDealt(Object *victim, Real amount, ObjectID creditID) const {}
	/// GGC_RA3_LEECH_AT_HIT_OLD=1: the leech nuggets heal with each victim's damage (onDealt), not at the hit (afterStrike)
	static Bool leechesAtHit();
	/// after the damage: what the shooter gets of it (the leech nuggets)
	virtual void onDealt(ObjectID creditID, Real dealt, Real victimMaxHealth) const {}
};
