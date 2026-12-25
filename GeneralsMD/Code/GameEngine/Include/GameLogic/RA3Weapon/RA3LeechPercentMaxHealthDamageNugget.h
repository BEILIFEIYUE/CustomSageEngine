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


// RA3LeechPercentMaxHealthDamageNugget.h -- Red Alert 3's LeechPercentMaxHealthDamageNugget (0x36EFB80F, 0x7BEEB0): damage, and the shooter
// gets a part of the victim's full health (Crush Puppies' crush).

#pragma once

#include "GameLogic/RA3Weapon/RA3DamageNugget.h"

class RA3LeechPercentMaxHealthDamageNugget : public RA3DamageNugget
{
public:
	virtual const char *getTypeName() const override { return "LeechPercentMaxHealthDamage"; }
	virtual void executeOnImpact(const RA3WeaponHitContext &hit) const override;
	
	Real m_percentMaxHealthToTake = 0.0f;	///< PercentMaxHealthToTake

protected:
	virtual void bind(const Sage::BinaryWeaponEffectSpec &spec) override;
	virtual void afterStrike(const RA3WeaponHitContext &hit, Object *victim) const override;
	virtual void onDealt(ObjectID creditID, Real dealt, Real victimMaxHealth) const override;
};
