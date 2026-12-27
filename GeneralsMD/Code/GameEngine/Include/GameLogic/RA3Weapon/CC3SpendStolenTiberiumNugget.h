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

// ---------------------------------------------------------------------------
// CC3SpendStolenTiberiumNugget.h -- Command & Conquer 3 1.9
// SpendStolenTiberiumNugget (TypeId = 0xFF7B0869, vtable 0xA8A324,
// onWeaponFired = 0x60409A: deducts AmountToSpend from shooter's
// CC3TiberiumThiefSpecialAbilityUpdate when AlienDevourerBeamLaser_TiberiumEnhanced
// fires).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"

class CC3SpendStolenTiberiumNugget : public RA3WeaponEffectNugget
{
public:
	virtual const char *getTypeName() const override { return "SpendStolenTiberium"; }
	virtual Say sayAbout(const Object *, const Object *, Int) const override { return SAY_NEUTRAL; }
	virtual void onWeaponFired(const RA3WeaponTemplate *weapon, const Object *source, Object *victim,
		const Coord3D *targetPos, const WeaponBonus &bonus) const override;

protected:
	virtual void bind(const Sage::BinaryWeaponEffectSpec &spec) override;
	virtual Bool countsAsAttack() const override { return FALSE; }

private:
	UnsignedInt m_amountToSpend = 0;
};
