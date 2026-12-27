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


// RA3SpecialPowerNugget.h -- Red Alert 3's SpecialPowerNugget (0x5BE957A9; 0x726AB0 / 0x726AF0 -> 0x7176C0): the shooter uses its power at what
// it hits.

#pragma once

#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"

class SpecialPowerTemplate;
class RA3SpecialPowerTemplate;

class RA3SpecialPowerNugget : public RA3WeaponEffectNugget
{
public:
	virtual const char *getTypeName() const override { return "SpecialPower"; }
	virtual Say sayAbout(const Object *victim, const Object *source, Int) const override { return m_nuggetPower ? SAY_NEUTRAL : byFilter(m_powerFilter, victim, source); }
	virtual void executeOnImpact(const RA3WeaponHitContext &hit) const override;
	/// 7DB120 (E1): a place its power can be used at, as takes below
	virtual Bool takesPlace(const RA3WeaponHitContext &hit) const override;
	
	AsciiString m_powerName;		///< SpecialPowerTemplate
	RA3ObjectFilter m_powerFilter;	///< the power's targets (its template's ObjectFilter)
	Bool m_nuggetPower = FALSE;	///< the shooter's own power, used as the nugget says (its module's checks alone)

protected:
	virtual void bind(const Sage::BinaryWeaponEffectSpec &spec) override;
	/// 79C690 (E1): and the shooter's power, charged, may be used on that object (7D9C50). GGC_RA3_POWER_NUGGET_ASKS_OLD=1: not asked
	virtual Bool legalAgainst(const Object *source, const Object *victim, Int depth, Bool isForced) const override;
	void look() const;
	Bool powerAllows(const Object *shooter, const Object *victim, const Coord3D *place) const;

private:
	mutable const SpecialPowerTemplate *m_power = nullptr;
	mutable const RA3SpecialPowerTemplate *m_ra3Power = nullptr;
	mutable Bool m_looked = FALSE;
};
