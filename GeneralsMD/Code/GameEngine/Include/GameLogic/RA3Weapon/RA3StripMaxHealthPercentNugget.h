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


// RA3StripMaxHealthPercentNugget.h -- Red Alert 3's StripMaxHealthPercentNugget (0x60AF0859, vtable 0xC2DFF8): takes a part of the victim's full health
// (Yuriko's psychic crush). Not one of the damage nuggets.

#pragma once

#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"

class RA3StripMaxHealthPercentNugget : public RA3WeaponEffectNugget
{
public:
	virtual const char *getTypeName() const override { return "StripMaxHealthPercent"; }
	virtual Bool fixesVictims() const override { return TRUE; }
	virtual void executeOnImpact(const RA3WeaponHitContext &hit) const override;
	virtual void strikeObject(const RA3WeaponHitContext &hit, Object *victim) const override;
	/// (5B8550) nothing
	virtual void strikePlace(const RA3WeaponHitContext &hit) const override {}
	
	Real m_amountToStrip = 0.5f;	///< AmountToStrip, a fraction
	DamageType m_damageType = DAMAGE_EXPLOSION;
	DeathType m_deathType = DEATH_NORMAL;
	Int m_damageFXType = -1;

protected:
	virtual void bind(const Sage::BinaryWeaponEffectSpec &spec) override;
};
