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


// RA3SecondaryDamageNugget.h -- Red Alert 3's SecondaryDamageNugget (0x938727A3, 0x7DADD0 / 0x7DACC0): cold into what it hits
// (RA3SecondaryDamageTracker; the Cryocopter's beam).

#pragma once

#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"

class RA3SecondaryDamageNugget : public RA3WeaponEffectNugget
{
public:
	virtual const char *getTypeName() const override { return "SecondaryDamage"; }
	virtual void executeOnImpact(const RA3WeaponHitContext &hit) const override;
	
	Real m_amount = 0.0f;			///< Amount
	Real m_taperOff = -1.0f;		///< DamageTaperOff: at the edge of the radius; < 0 none
	Real m_arc = 360.0f;			///< (Uprising) Arc, degrees (the full cone; 0x7F9A5E: cos(0.5 x Arc))
	Bool m_arcInverted = FALSE;
	RA3ObjectFilter m_invalidStatus;	///< 7DADD0's fixed statuses

protected:
	virtual void bind(const Sage::BinaryWeaponEffectSpec &spec) override;

private:
	/// (778D00 with the Amount and no damage) its owner hears that it is under attack
	static void noteAttack(const RA3WeaponHitContext &hit, Object *victim, Real amount);
	void reachExact(const RA3WeaponHitContext &hit, Real rr, Bool taperNew) const;
};
