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


// RA3ProjectileNugget.h -- Red Alert 3's ProjectileNugget (0x87C7BDCC): its warhead's nuggets where the shot lands. What it launches
// (ProjectileTemplate, AttackOffset, VeterancyProjectiles, SpecificBarrelOverride) is the weapon's list of projectiles.

#pragma once

#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"

class RA3ProjectileNugget : public RA3WeaponEffectNugget
{
public:
	virtual const char *getTypeName() const override { return "Projectile"; }
	virtual Bool isProjectile() const override { return TRUE; }
	virtual Real reachAround(const RA3WeaponTemplate &weapon, const Object *owner) const override;	///< (78CDB0) its warhead's, by nobody's
	virtual Real estimateOnTemplate(const RA3ArmorTemplate *armor, const ThingTemplate *victim) const override;
	virtual Say sayAbout(const Object *victim, const Object *source, Int depth) const override;
	virtual void executeOnImpact(const RA3WeaponHitContext &hit) const override;
	virtual Real estimate(const RA3WeaponHitContext &hit, const Object *victim) const override;
	virtual void expect(const RA3WeaponHitContext &hit, const Object *victim, ObjectID shot) const override;	///< its warhead's do
	
	AsciiString m_weaponName;	///< WarheadTemplate

	const RA3WeaponTemplate *warhead() const;	///< nullptr: none

protected:
	virtual void bind(const Sage::BinaryWeaponEffectSpec &spec) override;
	virtual Bool legalAgainst(const Object *source, const Object *victim, Int depth, Bool isForced) const override;

private:
	mutable const RA3WeaponTemplate *m_weapon = nullptr;
};
