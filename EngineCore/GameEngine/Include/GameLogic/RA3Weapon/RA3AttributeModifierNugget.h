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


// RA3AttributeModifierNugget.h -- Red Alert 3's AttributeModifierNugget (0xE3C2D15B): modifiers for a while.

#pragma once

#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"

class RA3AttributeModifierNugget : public RA3WeaponEffectNugget
{
public:
	virtual const char *getTypeName() const override { return "AttributeModifier"; }
	virtual void executeOnImpact(const RA3WeaponHitContext &hit) const override;
	virtual void strikeObject(const RA3WeaponHitContext &hit, Object *victim) const override;
	virtual void strikePlace(const RA3WeaponHitContext &hit) const override;
	
	AsciiString m_modifier;		///< AttributeModifierName: on each object it reaches (SageAttributeModifierPool)
	AsciiString m_ownerModifier;	///< AttributeModifierOwnerName: on the shooter, once a hit
	Real m_arc = 360.0f;			///< DamageArc, degrees
	Int m_damageFXType = -1;		///< DamageFXType

private:
	void give(const RA3WeaponHitContext &hit, Object *victim) const;	///< 725E20
	void giveOwner(const RA3WeaponHitContext &hit) const;		///< 7429D0

protected:
	virtual void bind(const Sage::BinaryWeaponEffectSpec &spec) override;
};
