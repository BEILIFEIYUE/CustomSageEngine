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


// RA3InformTargetNugget.h -- Red Alert 3's InformTargetNugget (0x4280E5F8, 0x75BD90): its target, and those round where it goes, are told what
// is coming as the weapon fires.

#pragma once

#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"

class RA3InformTargetNugget : public RA3WeaponEffectNugget
{
public:
	virtual const char *getTypeName() const override { return "InformTarget"; }
	virtual Say sayAbout(const Object *, const Object *, Int) const override { return SAY_NEUTRAL; }
	virtual Bool isInformTarget() const override { return TRUE; }
	virtual void onWeaponFired(const RA3WeaponTemplate *w, const Object *source, Object *victim, const Coord3D *pos, const WeaponBonus &bonus) const override;
	
	Real m_minFudge = 0.85f;	///< MinTimeToImpactFudgeFactor
	Real m_maxFudge = 1.15f;	///< MaxTimeToImpactFudgeFactor

private:
	void tellAround(const RA3WeaponTemplate &w, const Object *source, const Object *target, const Coord3D &point, Real radius, UnsignedInt earliest,
		UnsignedInt latest, const WeaponBonus &bonus) const;
protected:
	virtual void bind(const Sage::BinaryWeaponEffectSpec &spec) override;
	virtual Bool countsAsAttack() const override { return FALSE; }
};
