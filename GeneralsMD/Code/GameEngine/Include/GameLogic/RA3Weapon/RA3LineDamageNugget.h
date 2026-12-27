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


// RA3LineDamageNugget.h -- Red Alert 3's LineDamageNugget (0xEFAF6340): damage on everything within LineWidth / 2 of a line from the
// shooter towards the target.

#pragma once

#include "GameLogic/RA3Weapon/RA3DamageNugget.h"

class RA3LineDamageNugget : public RA3DamageNugget
{
public:
	virtual const char *getTypeName() const override { return "LineDamage"; }
	virtual Bool fixesVictims() const override { return FALSE; }
	virtual void executeOnImpact(const RA3WeaponHitContext &hit) const override;
	virtual const Object *scalarsAsk(const RA3WeaponHitContext &hit, const Object *victim) const override;
	
	Real m_width = 0.0f;		///< LineWidth
	Bool m_dynamic = FALSE;	///< UseDynamicLineLength: as long as the distance to the target (and OverShoot beyond); else Radius long
	Real m_overShoot = 0.0f;	///< OverShootDistance
	Real m_offsetAngle = 0.0f;	///< degrees, turning the line away from the target
	Real m_leadIn = 0.0f;		///< LineLengthLeadIn: how far behind the shooter it starts
	Real m_leadOut = 0.0f;	///< LineLengthLeadOut: how much longer it is

protected:
	virtual void bind(const Sage::BinaryWeaponEffectSpec &spec) override;

private:
	void applyExact(const RA3WeaponHitContext &hit) const;
	void applyLine(const RA3WeaponHitContext &hit) const;
};
